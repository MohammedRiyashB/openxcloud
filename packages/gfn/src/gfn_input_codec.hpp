// GeForce NOW Remote Input (RI) gamepad packet and channel handshake codec.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace xs::gfn {

struct GfnInputHandshake {
    bool detected = false;
    int version = 2;
    bool legacy = false;
};

GfnInputHandshake parse_input_handshake(const uint8_t *data, size_t size);
std::vector<uint8_t> build_gamepad_payload(uint64_t timestamp_us, uint8_t controller_id,
                                           uint16_t controller_bitmap, uint16_t buttons,
                                           uint8_t left_trigger, uint8_t right_trigger,
                                           int16_t lx, int16_t ly, int16_t rx, int16_t ry);
std::vector<uint8_t> wrap_gamepad_payload(int protocol_version, uint64_t timestamp_us,
                                          uint8_t controller_id, uint16_t sequence,
                                          const std::vector<uint8_t> &payload,
                                          bool partially_reliable);
std::vector<uint8_t> make_input_heartbeat(int protocol_version, uint64_t timestamp_us);

}  // namespace xs::gfn
