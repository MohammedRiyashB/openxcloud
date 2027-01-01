#include "transport_readiness.hpp"

namespace xs::gfn {

TransportReadiness assess_transport(const RuntimeCapabilities &capabilities) noexcept {
    if (!capabilities.secure_websocket)
        return {false, TransportBlocker::SecureWebSocketUnavailable};
    if (!capabilities.webrtc_peer_connection)
        return {false, TransportBlocker::WebRtcPeerConnectionUnavailable};
    if (!capabilities.ice)
        return {false, TransportBlocker::IceUnavailable};
    if (!capabilities.dtls_srtp)
        return {false, TransportBlocker::DtlsSrtpUnavailable};
    if (!capabilities.data_channel)
        return {false, TransportBlocker::DataChannelUnavailable};
    if (!capabilities.h264_video_decoder)
        return {false, TransportBlocker::H264DecoderUnavailable};
    if (!capabilities.opus_audio_decoder)
        return {false, TransportBlocker::OpusDecoderUnavailable};
    if (!capabilities.media_sink)
        return {false, TransportBlocker::MediaSinkUnavailable};
    if (!capabilities.controller_input)
        return {false, TransportBlocker::ControllerInputUnavailable};
    return {true, TransportBlocker::None};
}

const char *blocker_key(TransportBlocker blocker) noexcept {
    switch (blocker) {
        case TransportBlocker::None:
            return "gfn.transport.ready";
        case TransportBlocker::SecureWebSocketUnavailable:
            return "gfn.transport.secure_websocket_unavailable";
        case TransportBlocker::WebRtcPeerConnectionUnavailable:
            return "gfn.transport.peer_connection_unavailable";
        case TransportBlocker::IceUnavailable:
            return "gfn.transport.ice_unavailable";
        case TransportBlocker::DtlsSrtpUnavailable:
            return "gfn.transport.dtls_srtp_unavailable";
        case TransportBlocker::DataChannelUnavailable:
            return "gfn.transport.data_channel_unavailable";
        case TransportBlocker::H264DecoderUnavailable:
            return "gfn.transport.h264_decoder_unavailable";
        case TransportBlocker::OpusDecoderUnavailable:
            return "gfn.transport.opus_decoder_unavailable";
        case TransportBlocker::MediaSinkUnavailable:
            return "gfn.transport.media_sink_unavailable";
        case TransportBlocker::ControllerInputUnavailable:
            return "gfn.transport.input_unavailable";
    }
    return "gfn.transport.unknown";
}

}  // namespace xs::gfn
