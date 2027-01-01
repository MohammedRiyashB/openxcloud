#include "gfn_input_codec.hpp"

#include <algorithm>

namespace xs::gfn {
namespace {

void put_u16_le(std::vector<uint8_t> &out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xff));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
}

void put_i16_le(std::vector<uint8_t> &out, int16_t value) {
    put_u16_le(out, static_cast<uint16_t>(value));
}

void put_u16_be(std::vector<uint8_t> &out, uint16_t value) {
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
    out.push_back(static_cast<uint8_t>(value & 0xff));
}

void put_u64_le(std::vector<uint8_t> &out, uint64_t value) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<uint8_t>((value >> (i * 8)) & 0xff));
}

void put_u64_be(std::vector<uint8_t> &out, uint64_t value) {
    for (int i = 7; i >= 0; --i)
        out.push_back(static_cast<uint8_t>((value >> (i * 8)) & 0xff));
}

}  // namespace

GfnInputHandshake parse_input_handshake(const uint8_t *data, size_t size) {
    if (!data || size < 1) return {};
    if (size >= 4 && data[0] == 0x0e && data[1] == 0x02) {
        const int version = static_cast<int>(data[2]) |
                            (static_cast<int>(data[3]) << 8);
        return {true, version > 0 && version <= 8 ? version : 2, false};
    }
    if (data[0] == 0x0e)
        return {true, 2, true};
    return {};
}

std::vector<uint8_t> build_gamepad_payload(uint64_t timestamp_us, uint8_t controller_id,
                                           uint16_t controller_bitmap, uint16_t buttons,
                                           uint8_t left_trigger, uint8_t right_trigger,
                                           int16_t lx, int16_t ly, int16_t rx, int16_t ry) {
    std::vector<uint8_t> payload;
    payload.reserve(38);
    put_u32_le: ;
    payload.push_back(12);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);
    put_u16_le(payload, 26);
    put_u16_le(payload, controller_id);
    put_u16_le(payload, controller_bitmap);
    put_u16_le(payload, 20);
    put_u16_le(payload, buttons);
    put_u16_le(payload, static_cast<uint16_t>(left_trigger | (right_trigger << 8)));
    put_i16_le(payload, lx);
    put_i16_le(payload, ly);
    put_i16_le(payload, rx);
    put_i16_le(payload, ry);
    put_u16_le(payload, 0);
    put_u16_le(payload, 85);
    put_u16_le(payload, 0);
    put_u64_le(payload, timestamp_us);
    return payload;
}

std::vector<uint8_t> wrap_gamepad_payload(int protocol_version, uint64_t timestamp_us,
                                          uint8_t controller_id, uint16_t sequence,
                                          const std::vector<uint8_t> &payload,
                                          bool partially_reliable) {
    if (protocol_version <= 2) return payload;
    std::vector<uint8_t> out;
    out.reserve((partially_reliable ? 16u : 12u) + payload.size());
    out.push_back(0x23);
    put_u64_be(out, timestamp_us);
    if (partially_reliable) {
        out.push_back(0x26);
        out.push_back(controller_id);
        put_u16_be(out, sequence);
    }
    out.push_back(0x21);
    put_u16_be(out, static_cast<uint16_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::vector<uint8_t> make_input_heartbeat(int protocol_version, uint64_t timestamp_us) {
    const std::vector<uint8_t> payload{0x01, 0x00, 0x00, 0x00};
    if (protocol_version <= 2) return payload;
    std::vector<uint8_t> out;
    out.reserve(14);
    out.push_back(0x23);
    put_u64_be(out, timestamp_us);
    out.push_back(0x22);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

}  // namespace xs::gfn
