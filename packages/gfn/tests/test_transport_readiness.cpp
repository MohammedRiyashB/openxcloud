// Deterministic tests for the fail-closed NVST transport readiness contract.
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
    CHECK(readiness.blocker == TransportBlocker::UdpDatagramsUnavailable);
}

void test_all_requirements_are_ready() {
    RuntimeCapabilities capabilities;
    capabilities.udp_datagrams = true;
    capabilities.mjolnir_video_srtp = true;
    capabilities.ice = true;
    capabilities.dtls = true;
    capabilities.sctp = true;
    capabilities.video_decoder = true;
    capabilities.audio_decoder = true;
    capabilities.controller_input = true;

    const TransportReadiness readiness = assess_transport(capabilities);
    CHECK(readiness.ready);
    CHECK(readiness.blocker == TransportBlocker::None);
    CHECK(std::string(blocker_key(readiness.blocker)) == "gfn.transport.ready");
}

void test_each_missing_requirement_blocks_play() {
    RuntimeCapabilities capabilities;
    capabilities.udp_datagrams = true;
    capabilities.mjolnir_video_srtp = true;
    capabilities.ice = true;
    capabilities.dtls = true;
    capabilities.sctp = true;
    capabilities.video_decoder = true;
    capabilities.audio_decoder = true;
    capabilities.controller_input = true;

    struct Requirement {
        bool RuntimeCapabilities::*field;
        TransportBlocker blocker;
        const char *key;
    };
    const Requirement requirements[] = {
        {&RuntimeCapabilities::udp_datagrams, TransportBlocker::UdpDatagramsUnavailable,
         "gfn.transport.udp_unavailable"},
        {&RuntimeCapabilities::mjolnir_video_srtp, TransportBlocker::MjolnirVideoSrtpUnavailable,
         "gfn.transport.video_srtp_unavailable"},
        {&RuntimeCapabilities::ice, TransportBlocker::IceUnavailable, "gfn.transport.ice_unavailable"},
        {&RuntimeCapabilities::dtls, TransportBlocker::DtlsUnavailable, "gfn.transport.dtls_unavailable"},
        {&RuntimeCapabilities::sctp, TransportBlocker::SctpUnavailable, "gfn.transport.sctp_unavailable"},
        {&RuntimeCapabilities::video_decoder, TransportBlocker::VideoDecoderUnavailable,
         "gfn.transport.video_decoder_unavailable"},
        {&RuntimeCapabilities::audio_decoder, TransportBlocker::AudioDecoderUnavailable,
         "gfn.transport.audio_decoder_unavailable"},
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
    test_each_missing_requirement_blocks_play();
    std::fprintf(stderr, "GFN transport readiness: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
