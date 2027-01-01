#include "gfn_signaling_protocol.hpp"

#include <cctype>
#include <utility>

namespace xs::gfn {
namespace {

bool valid_session_id(const std::string &value) {
    if (value.empty() || value.size() > 256) return false;
    for (unsigned char ch : value) {
        if (!(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.')) return false;
    }
    return true;
}

std::string as_string(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_string() ? it->get<std::string>() : std::string();
}

int as_integer(const Json &value, const char *key, int fallback = -1) {
    const auto it = value.find(key);
    if (it == value.end() || !it->is_number_integer()) return fallback;
    const auto number = it->get<long long>();
    return number < -2147483647LL || number > 2147483647LL
        ? fallback : static_cast<int>(number);
}

bool as_bool(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_boolean() && it->get<bool>();
}

std::string normalize_ws_scheme(std::string url) {
    const size_t query = url.find_first_of("?#");
    if (query != std::string::npos) url.erase(query);
    if (url.compare(0, 8, "https://") == 0) url.replace(0, 5, "wss");
    else if (url.compare(0, 7, "http://") == 0) url.replace(0, 4, "ws");
    if (url.compare(0, 6, "wss://") != 0 && url.compare(0, 5, "ws://") != 0)
        return {};
    if (url.find_first_of("\r\n\\ ") != std::string::npos) return {};
    const size_t authority_start = url.find("://") + 3;
    const size_t authority_end = url.find('/', authority_start);
    const std::string authority = url.substr(
        authority_start, authority_end == std::string::npos ? std::string::npos
                                                            : authority_end - authority_start);
    if (authority.empty() || authority.find('@') != std::string::npos) return {};
    while (url.size() > authority_start && url.back() == '/') url.pop_back();
    if (url.size() < 8) return {};
    const std::string suffix = "/sign_in";
    if (url.size() < suffix.size() ||
        url.compare(url.size() - suffix.size(), suffix.size(), suffix) != 0)
        url += suffix;
    return url;
}

}  // namespace

std::string encode_query_value(const std::string &value) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(hex[ch >> 4]);
            out.push_back(hex[ch & 0x0f]);
        }
    }
    return out;
}

std::string build_sign_in_url(const std::string &signaling_url,
                              const std::string &peer_name,
                              const std::string &session_id,
                              bool reconnect) {
    if (!valid_session_id(session_id) || peer_name.empty() || peer_name.size() > 128)
        return {};
    const std::string base = normalize_ws_scheme(signaling_url);
    if (base.empty()) return {};
    return base + "?peer_id=" + encode_query_value(peer_name) +
           (reconnect ? "&version=3.0" : "&version=2") +
           "&peer_role=1&pairing_id=" + encode_query_value(session_id) +
           (reconnect ? "&reconnect=1" : "");
}

Json build_peer_info_message(int ack_id, int peer_id, const std::string &peer_name,
                             int width, int height, int version) {
    const std::string resolution = std::to_string(width) + "x" + std::to_string(height);
    return Json{
        {"ackid", ack_id},
        {"peer_info", {
            {"browser", "Chrome"},
            {"browserVersion", "131"},
            {"connected", true},
            {"id", peer_id},
            {"name", peer_name},
            {"peerRole", 0},
            {"resolution", resolution},
            {"version", version}
        }}
    };
}

Json build_heartbeat_message() {
    return Json{{"hb", 1}};
}

Json build_ack_message(int ack_id) {
    return Json{{"ack", ack_id}};
}

Json build_peer_message(int from, int to, int ack_id, const Json &payload) {
    return Json{
        {"peer_msg", {
            {"from", from},
            {"to", to},
            {"msg", payload.dump()}
        }},
        {"ackid", ack_id}
    };
}

Json build_answer_payload(const std::string &sdp, const std::string &nvst_sdp) {
    return Json{{"type", "answer"}, {"sdp", sdp}, {"nvstSdp", nvst_sdp}};
}

Json build_candidate_payload(const std::string &candidate, const std::string &mid,
                             int mline_index) {
    std::string value = candidate;
    if (value.compare(0, 2, "a=") == 0) value.erase(0, 2);
    return Json{
        {"candidate", std::move(value)},
        {"sdpMid", mid.empty() ? "0" : mid},
        {"sdpMLineIndex", mline_index < 0 ? 0 : mline_index}
    };
}

Result<GfnSignalingEnvelope> parse_signaling_message(const std::string &message) {
    try {
        const Json root = Json::parse(message);
        if (!root.is_object())
            return Result<GfnSignalingEnvelope>::failure(
                {"gfn.signal_shape", "GeForce NOW signaling message was not an object"});
        GfnSignalingEnvelope envelope;
        const int ack_id = as_integer(root, "ackid");
        if (ack_id >= 0) envelope.ack_id = ack_id;
        envelope.heartbeat = root.contains("hb");
        envelope.server_error = root.contains("error") || root.contains("err");
        envelope.error_message = as_string(root, "error");
        if (envelope.error_message.empty()) envelope.error_message = as_string(root, "err");

        const auto peer_info = root.find("peer_info");
        if (peer_info != root.end() && peer_info->is_object()) {
            GfnPeerInfo info;
            info.id = as_integer(*peer_info, "id");
            info.name = as_string(*peer_info, "name");
            info.connected = as_bool(*peer_info, "connected");
            envelope.peer_info = std::move(info);
        }

        const auto peer_msg = root.find("peer_msg");
        if (peer_msg != root.end() && peer_msg->is_object()) {
            GfnPeerMessage peer;
            peer.from = as_integer(*peer_msg, "from");
            peer.to = as_integer(*peer_msg, "to");
            const auto raw = peer_msg->find("msg");
            if (raw != peer_msg->end() && raw->is_string()) {
                peer.payload = Json::parse(raw->get<std::string>());
            } else if (raw != peer_msg->end() && raw->is_object()) {
                peer.payload = *raw;
            } else {
                return Result<GfnSignalingEnvelope>::failure(
                    {"gfn.signal_payload", "GeForce NOW peer message did not contain a payload"});
            }
            envelope.peer_message = std::move(peer);
        }
        return envelope;
    } catch (...) {
        return Result<GfnSignalingEnvelope>::failure(
            {"gfn.signal_json", "GeForce NOW signaling message was invalid JSON"});
    }
}

}  // namespace xs::gfn
