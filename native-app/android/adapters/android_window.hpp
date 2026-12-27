// Android WindowPort: translucent GLES2 fullscreen SDL2 window layered over the video SurfaceView.
#pragma once

#include <SDL2/SDL.h>

#include "core/ports/window_port.hpp"

namespace xs::android {

class AndroidWindow : public ports::WindowPort {
public:
    AndroidWindow() = default;
    ~AndroidWindow() override { close(); }

    AndroidWindow(const AndroidWindow &) = delete;
    AndroidWindow &operator=(const AndroidWindow &) = delete;

    Result<void> open(const ports::WindowConfig &config) override;
    void close() override;
    void set_gamepad_exclusive(bool enabled) override;
    void pump_events() override;

    SDL_Window *window() const { return window_; }
    SDL_Renderer *renderer() const { return renderer_; }

private:
    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
};

}  // namespace xs::android
