#include <cstdio>
#include <vector>

#include "gfn_input_codec.hpp"

using namespace xs::gfn;
namespace {int checks=0,failures=0;
#define CHECK(c) do{++checks;if(!(c)){++failures;std::fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);}}while(false)
void tests(){
    const uint8_t v3[]={0x0e,0x02,0x03,0x00};
    auto handshake=parse_input_handshake(v3,sizeof(v3));
    CHECK(handshake.detected&&handshake.version==3&&!handshake.legacy);
    const uint8_t legacy[]={0x0e};
    auto legacy_handshake=parse_input_handshake(legacy,sizeof(legacy));
    CHECK(legacy_handshake.detected&&legacy_handshake.legacy);
    auto payload=build_gamepad_payload(0x0102030405060708ULL,2,0x000f,0x1234,0x56,0x78,1,-2,3,-4);
    CHECK(payload.size()==38);
    CHECK(payload[0]==12&&payload[4]==26&&payload[6]==2&&payload[8]==0x0f);
    auto reliable=wrap_gamepad_payload(3,0x0102030405060708ULL,2,1,payload,false);
    CHECK(reliable.size()==50&&reliable[0]==0x23&&reliable[9]==0x21&&reliable[11]==38);
    auto partial=wrap_gamepad_payload(3,0x0102030405060708ULL,2,1,payload,true);
    CHECK(partial.size()==54&&partial[9]==0x26&&partial[10]==2&&partial[13]==0x21);
}
}
int main(){tests();std::fprintf(stderr,"GFN input codec: %d checks, %d failures\n",checks,failures);return failures?1:0;}
