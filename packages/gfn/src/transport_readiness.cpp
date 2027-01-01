#include "transport_readiness.hpp"

namespace xs::gfn {

TransportReadiness assess_transport(const RuntimeCapabilities &capabilities) noexcept {
    if (!capabilities.udp_datagrams)
        return {false, TransportBlocker::UdpDatagramsUnavailable};
    if (!capabilities.mjolnir_video_srtp)
        return {false, TransportBlocker::MjolnirVideoSrtpUnavailable};
    if (!capabilities.ice)
        return {false, TransportBlocker::IceUnavailable};
    if (!capabilities.dtls)
        return {false, TransportBlocker::DtlsUnavailable};
    if (!capabilities.sctp)
        return {false, TransportBlocker::SctpUnavailable};
    if (!capabilities.video_decoder)
        return {false, TransportBlocker::VideoDecoderUnavailable};
    if (!capabilities.audio_decoder)
        return {false, TransportBlocker::AudioDecoderUnavailable};
    if (!capabilities.controller_input)
        return {false, TransportBlocker::ControllerInputUnavailable};
    return {true, TransportBlocker::None};
}

const char *blocker_key(TransportBlocker blocker) noexcept {
    switch (blocker) {
        case TransportBlocker::None:
            return "gfn.transport.ready";
        case TransportBlocker::UdpDatagramsUnavailable:
            return "gfn.transport.udp_unavailable";
        case TransportBlocker::MjolnirVideoSrtpUnavailable:
            return "gfn.transport.video_srtp_unavailable";
        case TransportBlocker::IceUnavailable:
            return "gfn.transport.ice_unavailable";
        case TransportBlocker::DtlsUnavailable:
            return "gfn.transport.dtls_unavailable";
        case TransportBlocker::SctpUnavailable:
            return "gfn.transport.sctp_unavailable";
        case TransportBlocker::VideoDecoderUnavailable:
            return "gfn.transport.video_decoder_unavailable";
        case TransportBlocker::AudioDecoderUnavailable:
            return "gfn.transport.audio_decoder_unavailable";
        case TransportBlocker::ControllerInputUnavailable:
            return "gfn.transport.input_unavailable";
    }
    return "gfn.transport.unknown";
}

}  // namespace xs::gfn
