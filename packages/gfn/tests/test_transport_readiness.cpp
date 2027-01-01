// Deterministic tests for fail-closed GFN WebRTC readiness.
#include <cstdio>
#include <string>

#include "transport_readiness.hpp"

using namespace xs::gfn;

namespace {

int g_fail = 0;
int g_checks = 0;

#define CHECK(condition)                                                            \
    do {                                                                            \
        ++g_checks;                                                                 \
        if (!(condition)) {                                                         \
            ++g_fail;                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                           \
    } while (false)

void test_default_is_not_ready() {
    const RuntimeCapabilities capabilities;
    const TransportReadiness readiness = assess_transport(capabilities);
    CHECK(!readiness.ready);
    CHECK(readiness.blocker == TransportBlocker::SecureWebSocketUnavailable);
}

void test_all_requirements_are_ready() {
    RuntimeCapabilities capabilities;
    capabilities.secure_websocket = true;
    capabilities.webrtc_peer_connection = true;
    capabilities.ice = true;
    capabilities.dtls_srtp = true;
    capabilities.data_channel = true;
    capabilities.h264_video_decoder = true;
    capabilities.opus_audio_decoder = true;
    capabilities.media_sink = true;
    capabilities.controller_input = true;

    const TransportReadiness readiness = assess_transport(capabilities);
    CHECK(readiness.ready);
    CHECK(readiness.blocker == TransportBlocker::None);
    CHECK(std::string(blocker_key(readiness.blocker)) == "gfn.transport.ready");
}

void test_every_missing_component_blocks_play() {
    RuntimeCapabilities capabilities;
    capabilities.secure_websocket = true;
    capabilities.webrtc_peer_connection = true;
    capabilities.ice = true;
    capabilities.dtls_srtp = true;
    capabilities.data_channel = true;
    capabilities.h264_video_decoder = true;
    capabilities.opus_audio_decoder = true;
    capabilities.media_sink = true;
    capabilities.controller_input = true;

    struct Requirement {
        bool RuntimeCapabilities::*field;
        TransportBlocker blocker;
        const char *key;
    };
    const Requirement requirements[] = {
        {&RuntimeCapabilities::secure_websocket, TransportBlocker::SecureWebSocketUnavailable,
         "gfn.transport.secure_websocket_unavailable"},
        {&RuntimeCapabilities::webrtc_peer_connection, TransportBlocker::WebRtcPeerConnectionUnavailable,
         "gfn.transport.peer_connection_unavailable"},
        {&RuntimeCapabilities::ice, TransportBlocker::IceUnavailable, "gfn.transport.ice_unavailable"},
        {&RuntimeCapabilities::dtls_srtp, TransportBlocker::DtlsSrtpUnavailable,
         "gfn.transport.dtls_srtp_unavailable"},
        {&RuntimeCapabilities::data_channel, TransportBlocker::DataChannelUnavailable,
         "gfn.transport.data_channel_unavailable"},
        {&RuntimeCapabilities::h264_video_decoder, TransportBlocker::H264DecoderUnavailable,
         "gfn.transport.h264_decoder_unavailable"},
        {&RuntimeCapabilities::opus_audio_decoder, TransportBlocker::OpusDecoderUnavailable,
         "gfn.transport.opus_decoder_unavailable"},
        {&RuntimeCapabilities::media_sink, TransportBlocker::MediaSinkUnavailable,
         "gfn.transport.media_sink_unavailable"},
        {&RuntimeCapabilities::controller_input, TransportBlocker::ControllerInputUnavailable,
         "gfn.transport.input_unavailable"},
    };

    for (const Requirement &requirement : requirements) {
        RuntimeCapabilities incomplete = capabilities;
        incomplete.*(requirement.field) = false;
        const TransportReadiness readiness = assess_transport(incomplete);
        CHECK(!readiness.ready);
        CHECK(readiness.blocker == requirement.blocker);
        CHECK(std::string(blocker_key(readiness.blocker)) == requirement.key);
    }
}

}  // namespace

int main() {
    test_default_is_not_ready();
    test_all_requirements_are_ready();
    test_every_missing_component_blocks_play();
    std::fprintf(stderr, "GFN WebRTC readiness: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
