// Platform-agnostic GamepadBackendPort compositor giving physical hardware controllers strict
// slot-0 priority while injecting a paired wireless companion phone controller into slot 0
// when free or dynamically shifting it to the first free slot 1..3 on physical hotplug.
// Zero 64-bit atomics; never holds any lock while invoking EventCallback or primary_.
#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>

#include "core/ports/platform_port.hpp"

namespace xs {

class CompositeGamepadPort : public ports::GamepadBackendPort {
public:
    explicit CompositeGamepadPort(ports::GamepadBackendPort &primary);
    ~CompositeGamepadPort() override;

    CompositeGamepadPort(const CompositeGamepadPort &) = delete;
    CompositeGamepadPort &operator=(const CompositeGamepadPort &) = delete;

    void start(EventCallback cb) override;
    void stop() override;
    void set_deadzone(int percent) override;
    void set_rumble(int index, const RumbleState &rumble) override;
    void poll() override;
    bool is_virtual_pad(int index) const override;
    bool has_free_companion_slot() const override;

    // Called from PosixCompanionService's UDP receiver thread on input, deadman, or unbind.
    void on_companion_input(const GamepadState &state, bool present, const std::string &name);

    int companion_slot() const { return companion_slot_atomic_.load(std::memory_order_acquire); }

private:
    struct PendingEmit {
        int slot = -1;
        GamepadState state{};
        bool present = false;
        std::string name;
        bool playstation = false;
    };

    int find_first_free_slot_locked() const;
    void on_primary_event(int index, const GamepadState &raw, bool present, const std::string &name,
                          bool playstation);
    void emit_batch(EventCallback cb, const std::array<PendingEmit, 2> &batch, size_t count);

    ports::GamepadBackendPort &primary_;

    mutable std::mutex mutex_;
    std::condition_variable inflight_cv_;
    bool started_ = false;
    int inflight_ = 0;
    EventCallback cb_;

    std::array<bool, 4> phys_present_{};
    bool companion_present_ = false;
    int companion_slot_ = -1;
    GamepadState companion_state_{};
    std::string companion_name_;
    std::atomic<int> companion_slot_atomic_{-1};
};

}  // namespace xs
