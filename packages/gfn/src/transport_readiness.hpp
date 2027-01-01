// Fail-closed capability contract for a GeForce NOW NVST transport.
#pragma once

namespace xs::gfn {

// These are independent runtime capabilities. A future NVST adapter must set a field only
// after it has initialized and verified that exact transport or media path.
struct RuntimeCapabilities {
    bool udp_datagrams = false;
    bool mjolnir_video_srtp = false;
    bool ice = false;
    bool dtls = false;
    bool sctp = false;
    bool video_decoder = false;
    bool audio_decoder = false;
    bool controller_input = false;
};

enum class TransportBlocker {
    None,
    UdpDatagramsUnavailable,
    MjolnirVideoSrtpUnavailable,
    IceUnavailable,
    DtlsUnavailable,
    SctpUnavailable,
    VideoDecoderUnavailable,
    AudioDecoderUnavailable,
    ControllerInputUnavailable
};

struct TransportReadiness {
    bool ready = false;
    TransportBlocker blocker = TransportBlocker::UdpDatagramsUnavailable;
};

// Returns the first unmet NVST requirement in connection order. The function deliberately
// defaults to unavailable; an app must never expose Play as ready on assumed capabilities.
TransportReadiness assess_transport(const RuntimeCapabilities &capabilities) noexcept;

// Stable diagnostic key. This is not a user-facing sentence and contains no provider response.
const char *blocker_key(TransportBlocker blocker) noexcept;

}  // namespace xs::gfn
