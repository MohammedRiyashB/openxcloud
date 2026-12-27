// Host tests for Android pure logic and debug loopback bridge:
//  - API-level & TV/touch capability rules (minSdk 21..36)
//  - Android TV remote / SDL scancode / KeyEvent input mapping
//  - MediaCodec Annex-B SPS/PPS CSD extraction, PiP clamping and keyframe/epoch/error recovery
//  - Debug loopback bridge auto-detection (raw NDJSON + HTTP/1.1 GET /state)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "adapters/diagnostics/local/diagnostics_local.hpp"
#include "android/adapters/android_debug_bridge.hpp"
#include "android/adapters/android_input_map.hpp"
#include "android/adapters/android_platform_info.hpp"
#include "android/adapters/mediacodec_media_sink_policy.hpp"

using namespace xs;
using namespace xs::android;

static int g_fail = 0, g_checks = 0;

#define CHECK(cond)                                                                          \
    do {                                                                                     \
        g_checks++;                                                                          \
        if (!(cond)) {                                                                       \
            g_fail++;                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                  \
        }                                                                                    \
    } while (0)

#define CHECK_EQ(a, b)                                                                        \
    do {                                                                                      \
        g_checks++;                                                                           \
        auto _a = (a);                                                                        \
        auto _b = (b);                                                                        \
        if (!(_a == _b)) {                                                                    \
            g_fail++;                                                                         \
            fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b);            \
        }                                                                                     \
    } while (0)

static void test_platform_info() {
    CHECK(!android_api_supported(19));
    CHECK(!android_api_supported(20));
    CHECK(android_api_supported(21));
    CHECK(android_api_supported(28));
    CHECK(android_api_supported(35));
    CHECK(android_api_supported(36));

    const AndroidDeviceInfo tv21{21, true, false};
    CHECK(android_is_tv_mode(tv21));
    CHECK(!android_is_touch_mode(tv21));
    const auto c21 = android_capabilities(tv21);
    CHECK(c21.modern_decoder);
    CHECK(c21.supports_fluid_motion);
    CHECK(c21.supports_rumble);
    CHECK(c21.supports_browser_open);
    CHECK(c21.supports_remote_exit_menu);
    CHECK(!c21.in_app_bluetooth_pairing);
    CHECK(!c21.list_paired_bluetooth);
    CHECK(!c21.exclusive_gamepad_hint);
    CHECK_EQ(format_android_release(tv21), std::string("Android TV API 21"));

    const AndroidDeviceInfo phone36{36, false, true};
    CHECK(!android_is_tv_mode(phone36));
    CHECK(android_is_touch_mode(phone36));
    const auto c36 = android_capabilities(phone36);
    CHECK(c36.modern_decoder);
    CHECK(c36.supports_rumble);
    CHECK(c36.supports_browser_open);
    CHECK_EQ(format_android_release(phone36), std::string("Android API 36"));

    const AndroidDeviceInfo unsupported{19, true, false};
    const auto c19 = android_capabilities(unsupported);
    CHECK(!c19.modern_decoder);
    CHECK(!c19.supports_fluid_motion);
    CHECK(!c19.supports_rumble);
    CHECK(!c19.supports_browser_open);
}

static void test_input_map() {
    // SDL scancode & keycode mapping for Android TV remotes.
    CHECK(map_key(kSdlScancodeUp, 0) == UiAction::Up);
    CHECK(map_key(kSdlScancodeDown, 0) == UiAction::Down);
    CHECK(map_key(kSdlScancodeLeft, 0) == UiAction::Left);
    CHECK(map_key(kSdlScancodeRight, 0) == UiAction::Right);
    CHECK(map_key(kSdlScancodeSelect, 0) == UiAction::Confirm);
    CHECK(map_key(kSdlScancodeReturn, 0) == UiAction::Confirm);
    CHECK(map_key(kSdlScancodeKpEnter, 0) == UiAction::Confirm);
    CHECK(map_key(kSdlScancodeAcBack, 0) == UiAction::Back);
    CHECK(map_key(kSdlScancodeEscape, 0) == UiAction::Back);
    CHECK(map_key(kSdlScancodeBackspace, 0) == UiAction::Back);
    CHECK(map_key(kSdlScancodeMenu, 0) == UiAction::Menu);
    CHECK(map_key(kSdlScancodeApplication, 0) == UiAction::Menu);
    CHECK(map_key(kSdlScancodePageUp, 0) == UiAction::PageUp);
    CHECK(map_key(kSdlScancodePageDown, 0) == UiAction::PageDown);
    CHECK(map_key(kSdlScancodeUnknown, kSdlKeyAcBack) == UiAction::Back);
    CHECK(map_key(kSdlScancodeUnknown, kSdlKeySelect) == UiAction::Confirm);
    CHECK(map_key(kSdlScancodeUnknown, kSdlKeyMenu) == UiAction::Menu);
    CHECK(map_key(kSdlScancodeUnknown, 0) == UiAction::None);

    // Streaming remote-to-gamepad mapping.
    CHECK_EQ(map_stream_pad_key(kSdlScancodeSelect, 0), GamepadButton::kA);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeReturn, 0), GamepadButton::kA);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeAcBack, 0), GamepadButton::kB);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeAudioPlay, 0), GamepadButton::kMenu);
    CHECK_EQ(map_stream_pad_key(kSdlScancodePageUp, 0), GamepadButton::kLB);
    CHECK_EQ(map_stream_pad_key(kSdlScancodePageDown, 0), GamepadButton::kRB);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeUp, 0), GamepadButton::kUp);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeDown, 0), GamepadButton::kDown);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeLeft, 0), GamepadButton::kLeft);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeRight, 0), GamepadButton::kRight);
    CHECK_EQ(map_stream_pad_key(kSdlScancodeMenu, 0), uint16_t{0});

    CHECK(is_stream_menu_key(kSdlScancodeMenu, 0));
    CHECK(is_stream_menu_key(kSdlScancodeApplication, 0));
    CHECK(is_stream_menu_key(kSdlScancodeAcHome, 0));
    CHECK(is_stream_menu_key(kSdlScancodeUnknown, kSdlKeyMenu));
    CHECK(!is_stream_menu_key(kSdlScancodeAcBack, kSdlKeyAcBack));
    CHECK(!is_stream_menu_key(kSdlScancodeSelect, kSdlKeySelect));

    // Direct Android KeyEvent.KEYCODE_* mapping.
    CHECK(map_android_keycode(kAndroidKeyDpadUp) == UiAction::Up);
    CHECK(map_android_keycode(kAndroidKeyDpadDown) == UiAction::Down);
    CHECK(map_android_keycode(kAndroidKeyDpadLeft) == UiAction::Left);
    CHECK(map_android_keycode(kAndroidKeyDpadRight) == UiAction::Right);
    CHECK(map_android_keycode(kAndroidKeyDpadCenter) == UiAction::Confirm);
    CHECK(map_android_keycode(kAndroidKeyEnter) == UiAction::Confirm);
    CHECK(map_android_keycode(kAndroidKeyButtonA) == UiAction::Confirm);
    CHECK(map_android_keycode(kAndroidKeyBack) == UiAction::Back);
    CHECK(map_android_keycode(kAndroidKeyButtonB) == UiAction::Back);
    CHECK(map_android_keycode(kAndroidKeyMenu) == UiAction::Menu);
    CHECK(map_android_keycode(kAndroidKeyGuide) == UiAction::Menu);
    CHECK(map_android_keycode(kAndroidKeyChannelUp) == UiAction::PageUp);
    CHECK(map_android_keycode(kAndroidKeyChannelDown) == UiAction::PageDown);

    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyButtonA), GamepadButton::kA);
    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyButtonB), GamepadButton::kB);
    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyButtonX), GamepadButton::kX);
    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyButtonY), GamepadButton::kY);
    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyMediaPlayPause), GamepadButton::kMenu);
    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyChannelUp), GamepadButton::kLB);
    CHECK_EQ(map_android_stream_pad_keycode(kAndroidKeyChannelDown), GamepadButton::kRB);
    CHECK(is_android_stream_menu_keycode(kAndroidKeyMenu));
    CHECK(is_android_stream_menu_keycode(kAndroidKeyGuide));
    CHECK(is_android_stream_menu_keycode(kAndroidKeyInfo));
    CHECK(!is_android_stream_menu_keycode(kAndroidKeyBack));

    CHECK(looks_playstation("Sony Interactive Entertainment Wireless Controller"));
    CHECK(looks_playstation("DualSense Wireless Controller"));
    CHECK(looks_playstation("DualShock 4"));
    CHECK(!looks_playstation("Xbox Wireless Controller"));
    CHECK(!looks_playstation("NVIDIA Controller v01.04"));
}

static void test_mediacodec_policy() {
    // Annex-B SPS + PPS + IDR extraction with mixed 3-byte and 4-byte start codes.
    const std::vector<uint8_t> keyframe_au = {
        0x00, 0x00, 0x01, 0x67, 0x42, 0xC0, 0x1F,        // 3-byte start code + SPS (NAL 7)
        0x00, 0x00, 0x00, 0x01, 0x68, 0xCE, 0x3C, 0x80,  // 4-byte start code + PPS (NAL 8)
        0x00, 0x00, 0x01, 0x65, 0x88, 0x84               // 3-byte start code + IDR (NAL 5)
    };
    const H264Csd csd = extract_h264_csd(keyframe_au.data(), keyframe_au.size());
    CHECK(csd.valid());
    CHECK_EQ(csd.sps, (std::vector<uint8_t>{0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xC0, 0x1F}));
    CHECK_EQ(csd.pps, (std::vector<uint8_t>{0x00, 0x00, 0x00, 0x01, 0x68, 0xCE, 0x3C, 0x80}));
    CHECK(annex_b_has_idr(keyframe_au.data(), keyframe_au.size()));

    const std::vector<uint8_t> delta_au = {0x00, 0x00, 0x00, 0x01, 0x41, 0x9A, 0x22};
    CHECK(!extract_h264_csd(delta_au.data(), delta_au.size()).valid());
    CHECK(!annex_b_has_idr(delta_au.data(), delta_au.size()));
    CHECK(!extract_h264_csd(nullptr, 0).valid());

    // PiP display-area clamping (16:9 TV, 4K TV, 20:9 phone, out-of-bounds clamping).
    const auto full_1080 = clamp_display_rect(0, 0, 1920, 1080, 1920, 1080);
    CHECK(full_1080.fullscreen);
    CHECK_EQ(full_1080.w, 1920);
    CHECK_EQ(full_1080.h, 1080);

    const auto pip_4k = clamp_display_rect(1440, 810, 440, 248, 3840, 2160);
    CHECK(!pip_4k.fullscreen);
    CHECK_EQ(pip_4k.x, 2880);
    CHECK_EQ(pip_4k.y, 1620);
    CHECK_EQ(pip_4k.w, 880);
    CHECK_EQ(pip_4k.h, 496);

    // 2400x1080 phone: 16:9 logical viewport is 1920x1080 centered with 240 px horizontal offset.
    const auto pip_phone = clamp_display_rect(100, 50, 480, 270, 2400, 1080);
    CHECK(!pip_phone.fullscreen);
    CHECK_EQ(pip_phone.x, 340);
    CHECK_EQ(pip_phone.y, 50);
    CHECK_EQ(pip_phone.w, 480);
    CHECK_EQ(pip_phone.h, 270);

    const auto clamped = clamp_display_rect(-50, 1000, 500, 300, 1920, 1080);
    CHECK(clamped.x >= 0 && clamped.y >= 0);
    CHECK(clamped.x + clamped.w <= 1920);
    CHECK(clamped.y + clamped.h <= 1080);

    // Policy state machine: surface gating, CSD configure, epoch drop, background, recovery.
    MediaCodecSinkPolicy p;
    p.set_video_info(1920, 1080, 60);
    CHECK(!p.surface_ready());
    CHECK(p.offer_video(0, true, 1000, csd).decision == MediaCodecVideoDecision::DropNoSurface);
    CHECK_EQ(p.video_dropped_no_surface(), uint64_t{1});

    p.set_surface_ready(true);
    CHECK(p.take_keyframe_request());

    // Delta before first configured keyframe is dropped and re-arms keyframe request.
    CHECK(p.offer_video(0, false, 1000, {}).decision == MediaCodecVideoDecision::DropGate);
    CHECK_EQ(p.video_dropped_gate(), uint64_t{1});
    CHECK(p.take_keyframe_request());

    // Keyframe without CSD cannot configure decoder yet.
    CHECK(p.offer_video(0, true, 1000, {}).decision == MediaCodecVideoDecision::DropGate);

    // Keyframe with valid CSD triggers NeedConfigure.
    const auto first = p.offer_video(0, true, 1000, csd);
    CHECK(first.decision == MediaCodecVideoDecision::NeedConfigure);
    CHECK_EQ(first.pts_us, int64_t{0});
    p.note_decoder_configured(csd);
    CHECK(p.decoder_configured());

    // Subsequent delta accepted with RTP-derived monotonic PTS (1500 ticks @ 90kHz = 16667 us).
    const auto second = p.offer_video(0, false, 2500, {});
    CHECK(second.decision == MediaCodecVideoDecision::Accept);
    CHECK_EQ(second.pts_us, int64_t{16667});

    // Changed SPS/PPS on a new keyframe requests reconfiguration.
    H264Csd csd2 = csd;
    csd2.sps.back() ^= 0x01;
    const auto reconf = p.offer_video(0, true, 4000, csd2);
    CHECK(reconf.decision == MediaCodecVideoDecision::NeedConfigure);
    CHECK(reconf.csd_changed);
    p.note_decoder_configured(csd2);

    // Stale pause epoch is rejected and requires a fresh keyframe on the new epoch.
    p.set_feed_epoch(4);
    CHECK(p.offer_video(0, true, 5500, csd2).decision == MediaCodecVideoDecision::DropEpoch);
    CHECK_EQ(p.video_dropped_epoch(), uint64_t{1});
    CHECK(p.offer_video(4, false, 5500, {}).decision == MediaCodecVideoDecision::DropGate);
    CHECK(p.offer_video(4, true, 5500, csd2).decision == MediaCodecVideoDecision::Accept);

    // Surface replacement without surfaceDestroyed forces decoder reconfigure + keyframe request.
    p.note_surface_replaced();
    CHECK(p.surface_ready());
    CHECK(!p.decoder_configured());
    CHECK(p.awaiting_keyframe());
    CHECK(p.take_keyframe_request());
    CHECK(p.offer_video(4, false, 6000, {}).decision == MediaCodecVideoDecision::DropGate);
    CHECK(p.offer_video(4, true, 6500, csd2).decision == MediaCodecVideoDecision::NeedConfigure);
    p.note_decoder_configured(csd2);

    // Background stop + unconfigure drops frames and reconfigures cleanly on resume.
    p.set_background(true);
    p.note_decoder_unconfigured();
    CHECK(!p.decoder_configured());
    CHECK(p.offer_video(4, true, 7000, csd2).decision == MediaCodecVideoDecision::DropBackground);
    CHECK(!p.take_keyframe_request());
    p.set_background(false);
    CHECK(p.take_keyframe_request());
    CHECK(p.offer_video(4, false, 7500, {}).decision == MediaCodecVideoDecision::DropGate);
    CHECK(p.offer_video(4, true, 8000, csd2).decision == MediaCodecVideoDecision::NeedConfigure);
    p.note_decoder_configured(csd2);

    // Transient output-error recovery resets consecutive errors only after a rendered frame.
    CHECK(p.note_decoder_error());
    CHECK_EQ(p.consecutive_errors(), 1);
    CHECK(p.take_keyframe_request());
    CHECK(p.offer_video(4, true, 9000, csd2).decision == MediaCodecVideoDecision::NeedConfigure);
    p.note_decoder_configured(csd2);
    CHECK_EQ(p.consecutive_errors(), 1);
    p.note_video_success();
    CHECK_EQ(p.consecutive_errors(), 0);

    // Repeated output errors across reconfigures without rendered frames reach fatal cleanly.
    for (int i = 0; i < MediaCodecSinkPolicy::kMaxConsecutiveErrors - 1; ++i) {
        CHECK(p.note_decoder_error());
        CHECK(!p.fatal());
        CHECK(p.take_keyframe_request());
        CHECK(p.offer_video(4, true, static_cast<uint32_t>(10000 + i * 1500), csd2).decision ==
              MediaCodecVideoDecision::NeedConfigure);
        p.note_decoder_configured(csd2);
    }
    CHECK(!p.note_decoder_error());
    CHECK(p.fatal());
    CHECK(!p.take_keyframe_request());

    // Staged AMediaCodec_configure() fallback tiers by API level.
    const auto tiers36 = mediacodec_configure_attempts(36);
    CHECK_EQ(tiers36.size(), size_t{3});
    CHECK(tiers36[0].set_max_input_size && tiers36[0].set_low_latency);
    CHECK(tiers36[1].set_max_input_size && !tiers36[1].set_low_latency);
    CHECK(!tiers36[2].set_max_input_size && !tiers36[2].set_low_latency);

    const auto tiers30 = mediacodec_configure_attempts(30);
    CHECK_EQ(tiers30.size(), size_t{3});
    CHECK(tiers30[0].set_low_latency);

    const auto tiers29 = mediacodec_configure_attempts(29);
    CHECK_EQ(tiers29.size(), size_t{2});
    CHECK(tiers29[0].set_max_input_size && !tiers29[0].set_low_latency);
    CHECK(!tiers29[1].set_max_input_size && !tiers29[1].set_low_latency);

    const auto tiers21 = mediacodec_configure_attempts(21);
    CHECK_EQ(tiers21.size(), size_t{2});
    CHECK(!tiers21[0].set_low_latency && !tiers21[1].set_low_latency);

    // AMediaCodec_dequeueInputBuffer() error classification: only TRY_AGAIN_LATER is transient.
    CHECK(classify_dequeue_input_result(0) == DequeueInputResult::BufferReady);
    CHECK(classify_dequeue_input_result(7) == DequeueInputResult::BufferReady);
    CHECK(classify_dequeue_input_result(-1) == DequeueInputResult::TryAgainLater);
    CHECK(classify_dequeue_input_result(-2) == DequeueInputResult::Error);
    CHECK(classify_dequeue_input_result(-10000) == DequeueInputResult::Error);
    CHECK(classify_dequeue_input_result(-10003) == DequeueInputResult::Error);
}

static std::string tcp_exchange(uint16_t port, const std::string &payload) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return {};
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return {};
    }
    size_t sent = 0;
    while (sent < payload.size()) {
        const ssize_t w = ::send(fd, payload.data() + sent, payload.size() - sent, 0);
        if (w <= 0) break;
        sent += static_cast<size_t>(w);
    }
    const bool is_http = payload.rfind("GET ", 0) == 0 || payload.rfind("POST ", 0) == 0 ||
                         payload.rfind("HEAD ", 0) == 0 || payload.rfind("OPTIONS ", 0) == 0;
    std::string out;
    char buf[4096];
    while (true) {
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        out.append(buf, static_cast<size_t>(n));
        if (!is_http && out.find('\n') != std::string::npos) break;
    }
    ::close(fd);
    return out;
}

static void test_debug_bridge() {
    const std::string sock = "/tmp/xc-android-bridge-test-" + std::to_string(getpid()) + ".sock";
    diagnostics::LocalDiagnosticsOptions opts;
    opts.socket_path = sock;
    diagnostics::DiagnosticHooks hooks;
    hooks.get_state = []() {
        ports::DiagnosticState st;
        st.screen = "home";
        st.webos_release = "Android TV API 34";
        return st;
    };
    diagnostics::LocalDiagnostics diag(opts, hooks);
    std::string err;
    CHECK(diag.start(&err));

    // Pick a high port unlikely to collide in parallel host test runs.
    const uint16_t port = static_cast<uint16_t>(29847 + (getpid() % 1000));
    AndroidDebugBridge bridge(sock, port);
    CHECK(bridge.start(&err));

    // 1. Raw LocalDiagnostics NDJSON line protocol.
    const std::string ndjson_reply = tcp_exchange(port, "{\"id\":7,\"cmd\":\"ping\"}\n");
    CHECK(ndjson_reply.find("\"id\":7") != std::string::npos);
    CHECK(ndjson_reply.find("\"ok\":true") != std::string::npos);
    CHECK(ndjson_reply.find("\"pong\":true") != std::string::npos);

    // 2. HTTP/1.1 GET /ping -> 200 OK JSON.
    const std::string http_ping = tcp_exchange(port, "GET /ping HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    CHECK(http_ping.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(http_ping.find("Content-Type: application/json\r\n") != std::string::npos);
    CHECK(http_ping.find("\"pong\":true") != std::string::npos);

    // 3. HTTP/1.1 GET /state served while main thread pumps LocalDiagnostics::poll().
    std::atomic<bool> done{false};
    std::string http_state;
    std::thread client([&] {
        http_state = tcp_exchange(port, "GET /state HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        done.store(true);
    });
    while (!done.load()) {
        diag.poll();
        usleep(5000);
    }
    client.join();
    CHECK(http_state.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(http_state.find("\"screen\":\"home\"") != std::string::npos);
    CHECK(http_state.find("\"ok\":true") != std::string::npos);

    // 4. POST /act and POST /marker with empty {} bodies produce valid JSON (no trailing comma).
    auto post_with_pump = [&](const std::string &req) {
        std::atomic<bool> req_done{false};
        std::string resp;
        std::thread t([&] {
            resp = tcp_exchange(port, req);
            req_done.store(true);
        });
        while (!req_done.load()) {
            diag.poll();
            usleep(5000);
        }
        t.join();
        return resp;
    };

    const std::string empty_act =
        post_with_pump("POST /act HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 2\r\n\r\n{}");
    CHECK(empty_act.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(empty_act.find("\"invalid_json\"") == std::string::npos);

    const std::string ws_marker =
        post_with_pump("POST /marker HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 5\r\n\r\n{   }");
    CHECK(ws_marker.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    CHECK(ws_marker.find("\"invalid_json\"") == std::string::npos);

    // 5. Oversized HTTP request returns 413 Payload Too Large.
    const std::string big_hdr = "GET /state HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Pad: " +
                                std::string(17000, 'a') + "\r\n\r\n";
    const std::string too_large = tcp_exchange(port, big_hdr);
    CHECK(too_large.rfind("HTTP/1.1 413 Payload Too Large\r\n", 0) == 0);
    CHECK(too_large.find("\"frame_too_large\"") != std::string::npos);

    bridge.stop();
    diag.stop();
    ::unlink(sock.c_str());
}

int main() {
    test_platform_info();
    test_input_map();
    test_mediacodec_policy();
    test_debug_bridge();
    printf("android-platform: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
