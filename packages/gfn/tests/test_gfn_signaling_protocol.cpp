#include <cstdio>
#include <string>

#include "gfn_signaling_protocol.hpp"

using namespace xs::gfn;

namespace {
int checks = 0;
int failures = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (false)

void test_sign_in_url() {
    CHECK(build_sign_in_url("https://signal.example/nvst", "Open XCloud", "sess_123") ==
          "wss://signal.example/nvst/sign_in?peer_id=Open%20XCloud&version=2&peer_role=1&pairing_id=sess_123");
    CHECK(build_sign_in_url("wss://signal.example/sign_in", "client", "sess_123", true) ==
          "wss://signal.example/sign_in?peer_id=client&version=3.0&peer_role=1&pairing_id=sess_123&reconnect=1");
    CHECK(build_sign_in_url("https://user@signal.example", "client", "sess") .empty());
    CHECK(build_sign_in_url("ftp://signal.example", "client", "sess").empty());
}

void test_peer_messages() {
    const Json peer = build_peer_info_message(7, 0, "OpenXCloud", 1280, 720);
    CHECK(peer["ackid"] == 7);
    CHECK(peer["peer_info"]["resolution"] == "1280x720");
    CHECK(peer["peer_info"]["peerRole"] == 0);
    const Json payload = build_answer_payload("v=0\r\n", "a=general.dtlsFingerprint:AB");
    const Json outer = build_peer_message(0, 1, 8, payload);
    CHECK(outer["peer_msg"]["from"] == 0);
    CHECK(outer["peer_msg"]["to"] == 1);
    CHECK(Json::parse(outer["peer_msg"]["msg"].get<std::string>())["type"] == "answer");
    CHECK(build_ack_message(8)["ack"] == 8);
    CHECK(build_heartbeat_message()["hb"] == 1);
    CHECK(build_candidate_payload("a=candidate:1 1 UDP", "0", 0)["candidate"] == "candidate:1 1 UDP");
}

void test_parse_messages() {
    const std::string message =
        R"({"ackid":9,"peer_info":{"id":1,"name":"server","connected":true}})";
    auto parsed = parse_signaling_message(message);
    CHECK(parsed.ok());
    CHECK(parsed->ack_id.has_value() && *parsed->ack_id == 9);
    CHECK(parsed->peer_info.has_value());
    CHECK(parsed->peer_info->id == 1);
    CHECK(parsed->peer_info->name == "server");
    const std::string peer =
        R"({"peer_msg":{"from":1,"to":0,"msg":"{\"type\":\"offer\",\"sdp\":\"v=0\"}"}})";
    auto parsed_peer = parse_signaling_message(peer);
    CHECK(parsed_peer.ok());
    CHECK(parsed_peer->peer_message.has_value());
    CHECK(parsed_peer->peer_message->payload["type"] == "offer");
    CHECK(parse_signaling_message("{").ok() == false);
}
}

int main() {
    test_sign_in_url();
    test_peer_messages();
    test_parse_messages();
    std::fprintf(stderr, "GFN signaling protocol: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
