// Fail-closed readiness contract for the selected GFN WebRTC client path.
#pragma once

namespace xs::gfn {

// Capabilities are false until the corresponding Tizen/runtime component is initialized and
// verified. This is the browser-style GFN WebRTC path, not the separate native NVST streamer.
struct RuntimeCapabilities {
    bool secure_websocket = false;
    bool webrtc_peer_connection = false;
    bool ice = false;
    bool dtls_srtp = false;
    bool data_channel = false;
    bool h264_video_decoder = false;
    bool opus_audio_decoder = false;
    bool media_sink = false;
    bool controller_input = false;
};

enum class TransportBlocker {
    None,
    SecureWebSocketUnavailable,
    WebRtcPeerConnectionUnavailable,
    IceUnavailable,
    DtlsSrtpUnavailable,
    DataChannelUnavailable,
    H264DecoderUnavailable,
    OpusDecoderUnavailable,
    MediaSinkUnavailable,
    ControllerInputUnavailable
};

struct TransportReadiness {
    bool ready = false;
    TransportBlocker blocker = TransportBlocker::SecureWebSocketUnavailable;
};

// Returns the first unmet GFN WebRTC requirement. Defaults always fail closed.
TransportReadiness assess_transport(const RuntimeCapabilities &capabilities) noexcept;
const char *blocker_key(TransportBlocker blocker) noexcept;

}  // namespace xs::gfn
