// GeForce NOW WebRTC signaling wire helpers (OpenNOW-Switch-compatible envelope).
#pragma once

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "domain/errors.hpp"

namespace xs::gfn {

using Json = nlohmann::json;

struct GfnPeerInfo {
    int id = -1;
    std::string name;
    bool connected = false;
};

struct GfnPeerMessage {
    int from = -1;
    int to = -1;
    Json payload;
};

struct GfnSignalingEnvelope {
    std::optional<int> ack_id;
    std::optional<GfnPeerInfo> peer_info;
    std::optional<GfnPeerMessage> peer_message;
    bool heartbeat = false;
    bool server_error = false;
    std::string error_message;
};

std::string build_sign_in_url(const std::string &signaling_url,
                              const std::string &peer_name,
                              const std::string &session_id,
                              bool reconnect = false);
Json build_peer_info_message(int ack_id, int peer_id, const std::string &peer_name,
                             int width, int height, int version = 2);
Json build_heartbeat_message();
Json build_ack_message(int ack_id);
Json build_peer_message(int from, int to, int ack_id, const Json &payload);
Json build_answer_payload(const std::string &sdp, const std::string &nvst_sdp);
Json build_candidate_payload(const std::string &candidate, const std::string &mid,
                             int mline_index);
Result<GfnSignalingEnvelope> parse_signaling_message(const std::string &message);
std::string encode_query_value(const std::string &value);

}  // namespace xs::gfn
