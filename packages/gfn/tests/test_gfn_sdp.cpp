#include <cstdio>
#include <string>

#include "gfn_sdp.hpp"

using namespace xs::gfn;
namespace {
int checks=0, failures=0;
#define CHECK(c) do {++checks;if(!(c)){++failures;std::fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);}}while(false)
void test_prepare_offer() {
    const std::string offer="v=0\r\nc=IN IP4 0.0.0.0\r\nm=video 9 UDP/TLS/RTP/SAVPF 96\r\n";
    const auto result=prepare_offer_sdp(offer,"wss://192-168-1-2.example/sign_in","10.0.0.2");
    CHECK(result.find("c=IN IP4 10.0.0.2")!=std::string::npos);
}
void test_answer_and_nvst() {
    const std::string offer=
        "v=0\r\na=group:BUNDLE 0 1 2\r\nm=video 9 UDP/TLS/RTP/SAVPF 96\r\na=mid:1\r\na=sendonly\r\n"
        "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:0\r\na=sendonly\r\n"
        "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\na=mid:2\r\n";
    const std::string answer=
        "v=0\r\na=ice-ufrag:local\r\na=ice-pwd:password\r\na=fingerprint:sha-256 ABCD\r\n"
        "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:0\r\n"
        "m=video 9 UDP/TLS/RTP/SAVPF 96\r\na=mid:1\r\na=sendrecv\r\n"
        "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\na=mid:2\r\n";
    const auto adapted=adapt_answer_sdp(answer,offer,{1280,720,60,15000});
    CHECK(adapted.find("a=mid:1")!=std::string::npos);
    CHECK(adapted.find("a=recvonly")!=std::string::npos);
    CHECK(adapted.find("b=AS:15000")!=std::string::npos);
    const auto nvst=build_nvst_sdp(adapted,{1280,720,60,15000});
    CHECK(nvst.find("a=general.iceUserNameFragment:local")!=std::string::npos);
    CHECK(nvst.find("a=general.icePassword:password")!=std::string::npos);
    CHECK(nvst.find("a=general.dtlsFingerprint:ABCD")!=std::string::npos);
    CHECK(nvst.find("a=ri.hidDeviceMask:")!=std::string::npos);
}
}
int main(){test_prepare_offer();test_answer_and_nvst();std::fprintf(stderr,"GFN SDP: %d checks, %d failures\n",checks,failures);return failures?1:0;}
