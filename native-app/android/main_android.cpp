// Android & Android TV composition root (SDL_main): wires ports/adapters and runs the shared TV shell.
#include "app/tv/tv_app.hpp"

#if defined(__ANDROID__)

#include <SDL2/SDL.h>
#include <android/log.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "adapters/audio/boot_chime_player.hpp"
#include "adapters/diagnostics/local/diagnostics_local.hpp"
#include "adapters/input/virtual/virtual_input.hpp"
#include "adapters/platform/posix/clock.hpp"
#include "adapters/platform/posix/log.hpp"
#include "adapters/protocol/update/update_client.hpp"
#include "adapters/protocol/xbox/artwork_client.hpp"
#include "adapters/protocol/xbox/auth.hpp"
#include "adapters/protocol/xbox/catalog.hpp"
#include "adapters/protocol/xbox/http.hpp"
#include "adapters/protocol/xbox/social_client.hpp"
#include "adapters/storage/file/file_storage.hpp"
#include "adapters/transport/webrtc/audio_decoder.hpp"
#include "adapters/transport/webrtc/stream_session_adapter.hpp"
#include "adapters/ui/sdl/screens.hpp"
#include "adapters/ui/sdl/ui.hpp"
#include "android/adapters/android_debug_bridge.hpp"
#include "android/adapters/android_gamepad_port.hpp"
#include "android/adapters/android_jni_bridge.hpp"
#include "android/adapters/android_platform_port.hpp"
#include "android/adapters/android_window.hpp"
#include "android/adapters/mediacodec_media_sink.hpp"
#include "core/application/catalog_use_case.hpp"
#include "core/application/session_use_case.hpp"
#include "core/application/sign_in_use_case.hpp"
#include "core/application/ui_automation.hpp"

#ifndef XC_APP_VERSION
#define XC_APP_VERSION "dev"
#endif

using namespace xs;
using namespace xs::android;
using namespace xs::tv::app_detail;

namespace {

android_LogPriority to_android_prio(ports::LogLevel level) {
    switch (level) {
        case ports::LogLevel::Debug: return ANDROID_LOG_DEBUG;
        case ports::LogLevel::Info: return ANDROID_LOG_INFO;
        case ports::LogLevel::Warn: return ANDROID_LOG_WARN;
        case ports::LogLevel::Error: return ANDROID_LOG_ERROR;
    }
    return ANDROID_LOG_INFO;
}

class AndroidLogSink : public ports::LogPort {
public:
    AndroidLogSink(PosixLog &posix, diagnostics::LocalDiagnostics *diag)
        : posix_(posix), diag_(diag),
          queue_(log_detail::LogQueueLimits{},
                 [this](const log_detail::LogRecord &record) { write_record(record); }) {
        queue_.start();
    }

    ~AndroidLogSink() override {
        if (ports::log_port() == this) ports::set_log_port(&posix_);
        queue_.stop();
    }

    void log(ports::LogLevel level, const char *tag, const std::string &message) override {
        queue_.log(level, tag, message);
    }

    std::vector<std::string> tail(size_t n) const override { return posix_.tail(n); }

    void stop() { queue_.stop(); }

private:
    void write_record(const log_detail::LogRecord &record) {
        __android_log_print(to_android_prio(record.level), "OpenXCloud", "[%s] %s",
                            record.tag.empty() ? "app" : record.tag.c_str(), record.message.c_str());
        posix_.log(record.level, record.tag.c_str(), record.message);
        if (diag_) diag_->record_log(record.level, record.tag.c_str(), record.message);
    }

    PosixLog &posix_;
    diagnostics::LocalDiagnostics *diag_;
    log_detail::AsyncLogQueue queue_;
};

std::string read_file_bytes(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    std::string out;
    char buf[16384];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

}  // namespace

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    jni::init();
    const std::string files_dir = jni::get_files_dir();
    const std::string conf_dir = files_dir + "/conf";
    ::mkdir(conf_dir.c_str(), 0700);

    // Strictly gated on BuildConfig.DEBUG == true AND intent boolean extra xc_debug == true.
    // Release builds always return false from is_debug_build() and never start diagnostics.
    const bool debug_build = jni::is_debug_build();
    const bool debug_diag = debug_build && jni::is_debug_diagnostics_requested();

    std::unique_ptr<VirtualInputSource> virtual_input;
    std::unique_ptr<diagnostics::LocalDiagnostics> diagnostics;
    std::unique_ptr<AndroidDebugBridge> debug_bridge;
    App *app_ptr = nullptr;

    if (debug_diag) {
        virtual_input = std::make_unique<VirtualInputSource>();
        VirtualInputSource *vi = virtual_input.get();
        diagnostics::LocalDiagnosticsOptions opts;
        opts.socket_path = conf_dir + "/diagnostics.sock";
        diagnostics::DiagnosticHooks hooks;
        hooks.get_state = [&app_ptr]() -> ports::DiagnosticState {
            return app_ptr ? app_ptr->build_diagnostics_state() : ports::DiagnosticState{};
        };
        hooks.request_ui_screenshot =
            [&app_ptr](std::function<void(diagnostics::DiagnosticImage, std::string)> done) {
                if (!app_ptr) {
                    done({}, "app is not ready");
                    return;
                }
                app_ptr->request_ui_screenshot(std::move(done));
            };
        hooks.capture_full_screenshot = [&app_ptr](std::string &error) -> diagnostics::DiagnosticImage {
            if (!app_ptr) {
                error = "app is not ready";
                return {};
            }
            return app_ptr->capture_full_screenshot(error);
        };
        hooks.panic = [&app_ptr]() {
            if (app_ptr) app_ptr->panic();
        };
        hooks.inject = [vi](const application::UiAct &act) -> bool {
            bool queued = false;
            switch (act.kind) {
                case application::UiActKind::Tab:
                    queued = vi->enqueue_semantic_click(screens::hit::kTabBase + act.index);
                    break;
                case application::UiActKind::Filter:
                    queued = vi->enqueue_semantic_click(screens::hit::kFilterBase + act.index);
                    break;
                case application::UiActKind::PointerMove:
                    queued = vi->enqueue_pointer_move(act.x, act.y);
                    break;
                case application::UiActKind::PointerClick:
                    queued = vi->enqueue_pointer_click(act.x, act.y);
                    break;
                default:
                    queued = vi->enqueue_remote(application::to_ui_action(act.kind));
                    break;
            }
            if (queued) {
                SDL_Event wake{};
                wake.type = SDL_USEREVENT;
                SDL_PushEvent(&wake);
            }
            return queued;
        };
        hooks.clear_input = [vi]() { vi->clear(); };
        diagnostics = std::make_unique<diagnostics::LocalDiagnostics>(std::move(opts), std::move(hooks));
    }

    auto log_sink = std::make_unique<AndroidLogSink>(posix_log(), diagnostics.get());
    ports::set_log_port(log_sink.get());
    ports::set_log_debug(debug_diag);

    AndroidPlatformPort platform_port;
    LOGI("main", "OpenXCloud Android starting (%s, version=%s, debug_diag=%s)", platform_port.release().c_str(),
         XC_APP_VERSION, debug_diag ? "on" : "off");

    http::global_init();
    std::string ca_bundle = files_dir + "/ca-certificates.crt";
    if (::access(ca_bundle.c_str(), R_OK) == 0) {
        http::set_ca_bundle(ca_bundle);
        LOGI("main", "Bundled CA store ready: %s", ca_bundle.c_str());
    } else {
        ca_bundle.clear();
        LOGW("main", "Bundled CA store missing; using system default");
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        LOGE("main", "SDL_Init failed: %s", SDL_GetError());
        install_posix_log();
        log_sink->stop();
        return 1;
    }

    AndroidWindow window;
    if (!window.open({1920, 1080, true})) {
        LOGE("main", "Unable to open Android SDL window");
        SDL_Quit();
        install_posix_log();
        log_sink->stop();
        return 1;
    }

    int ret = 0;
    {
        storage::FileStorage storage(conf_dir);
        Auth auth(storage, "tokens.json");
        XboxAuthClient auth_client(auth);
        CurlHttpClient http_client;
        XboxCatalogClient catalog_client(http_client, auth_client);
        XboxSocialClient social_client(http_client, auth_client,
                                       [&auth_client] { return auth_client.xbl_credential(); });
        application::CatalogUseCase catalog_use_case(catalog_client);
        application::SignInUseCase sign_in_use_case(auth_client);

        AudioDecoder decoder;
        MediaCodecMediaSink sink(decoder, platform_port.device_info().api_level);
        XboxArtworkClient artwork_client(http_client);
        StreamSessionAdapter stream_adapter(auth_client, sink);
        application::SessionUseCase session_use_case(stream_adapter, stream_adapter, stream_adapter);
        update::HomebrewUpdateClient update_client(ca_bundle, update_channel());
        PosixClock clock;

        std::unique_ptr<ui::Ui> ui;
        try {
            ui = std::make_unique<ui::Ui>(window.renderer(),
                                          std::vector<std::string>{files_dir + "/fonts", "/system/fonts"});
        } catch (const std::exception &e) {
            LOGE("main", "UI font load failed: %s", e.what());
            ret = 1;
        }

        if (ret == 0 && ui) {
            SDL_Texture *logo = nullptr;
            const std::string logo_bytes = read_file_bytes(files_dir + "/logo.png");
            if (!logo_bytes.empty()) {
                logo = ui->load_image_white(logo_bytes, false);
            }
            screens::set_logo(logo);
            screens::set_logo_mask(logo);

            audio::BootChimePlayer boot_chime;
            AndroidGamepadPort gamepads;
            App app(platform_port, gamepads, auth_client, auth_client, sign_in_use_case, catalog_use_case,
                    session_use_case, stream_adapter, storage, clock, window, http_client, artwork_client, sink,
                    update_client, *ui, diagnostics.get(), virtual_input.get(), platform_port.release(),
                    std::string(XC_APP_VERSION), &social_client);
            app_ptr = &app;
            app.set_boot_chime_hooks([&boot_chime] { boot_chime.prepare(); },
                                     [&boot_chime] { return boot_chime.try_play(); },
                                     [&boot_chime] { boot_chime.stop(); });
            app.set_render_reset_hook([&ui, &logo, &logo_bytes] {
                screens::set_logo_mask(nullptr);
                screens::set_logo(nullptr);
                if (logo) {
                    SDL_DestroyTexture(logo);
                    logo = nullptr;
                }
                if (!logo_bytes.empty()) {
                    logo = ui->load_image_white(logo_bytes, false);
                }
                screens::set_logo(logo);
                screens::set_logo_mask(logo);
            });

            if (diagnostics) {
                std::string diag_error;
                if (diagnostics->start(&diag_error)) {
                    LOGI("diag", "Local diagnostics bridge ready at %s", diagnostics->socket_path().c_str());
                    debug_bridge =
                        std::make_unique<AndroidDebugBridge>(diagnostics->socket_path(), kDebugDiagnosticsPort);
                    std::string tcp_error;
                    if (debug_bridge->start(&tcp_error)) {
                        LOGI("diag", "Debug loopback bridge listening on 127.0.0.1:%u",
                             static_cast<unsigned>(debug_bridge->port()));
                    } else {
                        LOGW("diag", "Debug loopback bridge unavailable: %s", tcp_error.c_str());
                        debug_bridge.reset();
                    }
                } else {
                    LOGW("diag", "Local diagnostics bridge unavailable: %s", diag_error.c_str());
                }
            }

            app.start_gamepads();
            app.load_home();
            const auto t0 = std::chrono::steady_clock::now();
            while (true) {
                const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                if (!app.tick(t)) break;
                boot_chime.poll();
            }
            boot_chime.stop();
            app.shutdown();
            app_ptr = nullptr;

            if (debug_bridge) {
                debug_bridge->stop();
                debug_bridge.reset();
            }
            install_posix_log();
            log_sink->stop();
            if (diagnostics) diagnostics->stop();

            screens::set_logo_mask(nullptr);
            screens::set_logo(nullptr);
            if (logo) SDL_DestroyTexture(logo);
        }
        sink.close();
    }

    window.close();
    SDL_Quit();
    if (ports::log_port() == log_sink.get()) {
        install_posix_log();
        log_sink->stop();
    }
    LOGI("main", "Exit %d", ret);
    return ret;
}

#endif  // defined(__ANDROID__)
