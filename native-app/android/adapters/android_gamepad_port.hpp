// Android GamepadBackendPort using SDL2 SDL_GameController (multi-pad, rumble, PS/Xbox glyphs).
#pragma once

#include <SDL2/SDL.h>

#include <array>
#include <atomic>
#include <mutex>
#include <string>

#include "core/ports/platform_port.hpp"

namespace xs::android {

class AndroidGamepadPort : public ports::GamepadBackendPort {
public:
    static constexpr int kMaxPads = 4;

    AndroidGamepadPort() = default;
    ~AndroidGamepadPort() override { stop(); }

    AndroidGamepadPort(const AndroidGamepadPort &) = delete;
    AndroidGamepadPort &operator=(const AndroidGamepadPort &) = delete;

    void start(EventCallback cb) override;
    void stop() override;
    void set_deadzone(int percent) override;
    void set_rumble(int index, const RumbleState &rumble) override;
    void poll() override;

private:
    struct Slot {
        SDL_GameController *controller = nullptr;
        SDL_JoystickID instance_id = -1;
        std::string name;
        bool playstation = false;
        bool present = false;
        GamepadState last_state{};
    };

    void sync_devices_locked(EventCallback &cb);
    static GamepadState read_controller(SDL_GameController *ctrl, int deadzone_percent);
    static bool is_playstation_controller(SDL_GameController *ctrl, const std::string &name);

    std::mutex mutex_;
    std::array<Slot, kMaxPads> slots_{};
    EventCallback callback_;
    std::atomic<int> deadzone_{0};
    bool started_ = false;
    bool subsystem_init_ = false;
};

}  // namespace xs::android
