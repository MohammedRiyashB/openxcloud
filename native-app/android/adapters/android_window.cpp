#include "android/adapters/android_window.hpp"

#include <string>

#include "core/ports/log_port.hpp"

namespace xs::android {

Result<void> AndroidWindow::open(const ports::WindowConfig &config) {
    if (window_) return Result<void>{};

    // Keep alpha channel intact on the GLES2 overlay surface so alpha=0 clears reveal the
    // dedicated MediaCodec SurfaceView behind SDL (fullscreen video and PiP hole).
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    // Android touch input is handled explicitly via SDL_FINGER* events for both gameplay
    // virtual controls and shell tap/swipe navigation.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    const Uint32 flags = (config.fullscreen ? SDL_WINDOW_FULLSCREEN : 0) | SDL_WINDOW_OPENGL;
    window_ = SDL_CreateWindow("OpenXCloud", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, config.width,
                               config.height, flags);
    if (!window_) {
        const std::string err = std::string("SDL_CreateWindow: ") + SDL_GetError();
        LOGE("main", "%s", err.c_str());
        return Result<void>::failure({"window.open", err});
    }
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    }
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, 0);
    }
    if (!renderer_) {
        const std::string err = std::string("SDL_CreateRenderer: ") + SDL_GetError();
        LOGE("main", "%s", err.c_str());
        close();
        return Result<void>::failure({"window.open", err});
    }
    SDL_RenderSetLogicalSize(renderer_, 1920, 1080);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

    SDL_RendererInfo info{};
    SDL_GetRendererInfo(renderer_, &info);
    int out_w = 0, out_h = 0, win_w = 0, win_h = 0;
    SDL_GetRendererOutputSize(renderer_, &out_w, &out_h);
    SDL_GetWindowSize(window_, &win_w, &win_h);
    LOGI("main", "Android renderer %s, output %dx%d, window %dx%d", info.name ? info.name : "?", out_w, out_h,
         win_w, win_h);
    return Result<void>{};
}

void AndroidWindow::close() {
    if (renderer_) SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
    if (window_) SDL_DestroyWindow(window_);
    window_ = nullptr;
}

void AndroidWindow::set_gamepad_exclusive(bool enabled) {
    if (streaming_cb_) streaming_cb_(enabled);
}

void AndroidWindow::set_streaming_change_callback(std::function<void(bool)> cb) {
    streaming_cb_ = std::move(cb);
}

void AndroidWindow::pump_events() { SDL_PumpEvents(); }

}  // namespace xs::android
