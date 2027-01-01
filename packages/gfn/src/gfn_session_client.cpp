#include "gfn_session_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace xs::gfn {
namespace {

using Json = nlohmann::json;

constexpr const char *kDeviceIdKey = "gfn.device.id";
constexpr const char *kClientId = "q61ddeJrVt7O90Nl-P-N7I36yctih4Ml6FyXLrb6j-U";
constexpr const char *kClientVersion = "2.0.89.154";
constexpr const char *kUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/152.0.0.0 Safari/537.36";

std::string string_field(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_string() ? it->get<std::string>() : std::string();
}

int integer_value(const Json &value, int fallback = -1) {
    if (value.is_number_integer()) {
        const auto number = value.get<long long>();
        if (number >= -2147483647LL && number <= 2147483647LL)
            return static_cast<int>(number);
        return fallback;
    }
    if (value.is_string()) {
        try {
            size_t used = 0;
            const std::string raw = value.get<std::string>();
            const int number = std::stoi(raw, &used);
            return used == raw.size() ? number : fallback;
        } catch (...) {}
    }
    return fallback;
}

int field_integer(const Json &value, const char *key, int fallback = -1) {
    const auto it = value.find(key);
    return it == value.end() ? fallback : integer_value(*it, fallback);
}

bool valid_session_id(const std::string &id) {
    if (id.empty() || id.size() > 256) return false;
    for (unsigned char ch : id) {
        if (!(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.')) return false;
    }
    return true;
}

bool valid_https_base(const std::string &url) {
    return url.compare(0, 8, "https://") == 0 &&
           url.find_first_of("\r\n\\?#") == std::string::npos;
}

std::string normalized_base(std::string url) {
    if (!valid_https_base(url)) return {};
    while (url.size() > 8 && url.back() == '/') url.pop_back();
    url.push_back('/');
    return url;
}

std::string host_from_url(const std::string &url) {
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos) return {};
    const size_t start = scheme + 3;
    const size_t end = url.find_first_of("/:?#", start);
    return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string encode_hex(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << value;
    return out.str();
}

std::string randomish_id(std::uint64_t seed) {
    std::string id;
    id.reserve(32);
    for (int i = 0; i < 4; ++i) {
        seed += 0x9e3779b97f4a7c15ULL;
        std::uint64_t value = seed;
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        value ^= value >> 31;
        id += encode_hex(value);
    }
    return id;
}

std::string make_uuid(std::uint64_t seed) {
    std::string id = randomish_id(seed);
    id.insert(8, "-");
    id.insert(13, "-");
    id.insert(18, "-");
    id.insert(23, "-");
    return id;
}

Json build_session_body(const std::string &app_id, const std::string &device_id,
                        const std::string &sub_session_id) {
    long long numeric_app_id = 0;
    try {
        size_t used = 0;
        numeric_app_id = std::stoll(app_id, &used);
        if (used != app_id.size() || numeric_app_id <= 0) numeric_app_id = 0;
    } catch (...) {}

    Json request = {
        {"appId", numeric_app_id},
        {"cmsId", app_id},
        {"internalTitle", nullptr},
        {"networkTestSessionId", nullptr},
        {"parentSessionId", nullptr},
        {"clientIdentification", "GFN-PC"},
        {"deviceHashId", device_id},
        {"clientVersion", "30.0"},
        {"clientPlatformName", "browser"},
        {"availableSupportedControllers", Json::array()},
        {"sdkVersion", "1.0"},
        {"streamerVersion", 1},
        {"useOps", true},
        {"audioMode", 2},
        {"sdrHdrMode", 0},
        {"clientDisplayHdrCapabilities", nullptr},
        {"surroundAudioInfo", 0},
        {"remoteControllersBitmap", 1},
        {"enhancedStreamMode", 1},
        {"secureRTSPSupported", false},
        {"partnerCustomData", ""},
        {"accountLinked", true},
        {"enablePersistingInGameSettings", false},
        {"requestedStreamingFeatures", {
            {"reflex", false}, {"bitDepth", 0}, {"cloudGsync", false}, {"enabledL4S", false},
            {"mouseMovementFlags", 0}, {"trueHdr", false}, {"supportedHidDevices", 0},
            {"profile", 0}, {"fallbackToLogicalResolution", false}, {"hidDevices", nullptr},
            {"chromaFormat", 0}, {"prefilterMode", 0}, {"prefilterSharpness", 0},
            {"prefilterNoiseReduction", 0}, {"hudStreamingMode", 0}, {"sdrColorSpace", 2},
            {"hdrColorSpace", 0}, {"maxBitrateKbps", 15000}, {"codec", 1},
            {"vsync", false}, {"audioChannelCount", 2}
        }},
        {"metaData", Json::array({
            Json{{"key", "SubSessionId"}, {"value", sub_session_id}},
            Json{{"key", "wssignaling"}, {"value", "1"}},
            Json{{"key", "GSStreamerType"}, {"value", "WebRTC"}}
        })},
        {"clientRequestMonitorSettings", Json::array({
            Json{{"monitorId", 0}, {"positionX", 0}, {"positionY", 0},
                 {"widthInPixels", 1280}, {"heightInPixels", 720},
                 {"framesPerSecond", 60}, {"sdrHdrMode", 0}, {"displayData", nullptr},
                 {"hdr10PlusGamingData", nullptr}, {"dpi", 100}}
        })}
    };
    return Json{{"sessionRequestData", std::move(request)}};
}

SessionState map_state(int status) {
    switch (status) {
        case 0: return SessionState::Queued;
        case 1: return SessionState::Starting;
        case 2: return SessionState::Connecting;
        case 3: return SessionState::Streaming;
        default: return SessionState::Failed;
    }
}

}  // namespace

GfnSessionClient::GfnSessionClient(ports::HttpPort &http, ports::SessionAuthPort &auth,
                                   ports::StoragePort &storage, ports::ClockPort &clock)
    : http_(http), auth_(auth), storage_(storage), clock_(clock) {}

std::string GfnSessionClient::device_id() {
    if (!device_id_.empty()) return device_id_;
    auto stored = storage_.load(kDeviceIdKey);
    if (stored && stored->has_value()) {
        const std::string candidate = **stored;
        if (candidate.size() == 32 &&
            std::all_of(candidate.begin(), candidate.end(), [](unsigned char ch) {
                return std::isxdigit(ch) != 0;
            })) {
            device_id_ = candidate;
            return device_id_;
        }
    }
    const auto seed = static_cast<std::uint64_t>(clock_.monotonic_ms()) ^
        static_cast<std::uint64_t>(clock_.unix_seconds());
    device_id_ = randomish_id(seed);
    (void)storage_.save(kDeviceIdKey, device_id_);
    return device_id_;
}

ports::HttpHeaders GfnSessionClient::cloud_headers(const CloudCredential &credential) {
    return {
        {"Accept", "application/json, text/plain, */*"},
        {"Authorization", "GFNJWT " + credential.token},
        {"Content-Type", "application/json"},
        {"Origin", "https://play.geforcenow.com"},
        {"Referer", "https://play.geforcenow.com/"},
        {"User-Agent", kUserAgent},
        {"nv-client-id", kClientId},
        {"nv-browser-type", "CHROME"},
        {"nv-client-streamer", "WEBRTC"},
        {"nv-client-type", "BROWSER"},
        {"nv-client-version", kClientVersion},
        {"nv-device-make", "UNKNOWN"},
        {"nv-device-model", "UNKNOWN"},
        {"nv-device-os", "WINDOWS"},
        {"nv-device-type", "DESKTOP"},
        {"x-device-id", device_id()}
    };
}

std::string GfnSessionClient::session_url(const std::string &base_url,
                                         const std::string &session_id) const {
    return base_url + "v2/session/" + session_id;
}

Result<Session> GfnSessionClient::parse_session(const ports::HttpResponse &response,
                                                const std::string &expected_id,
                                                const std::string &base_url,
                                                const std::optional<GameId> &game_id) {
    if (response.status < 200 || response.status >= 300)
        return Result<Session>::failure({"gfn.session_http", "GeForce NOW session request failed"});
    try {
        const Json root = Json::parse(response.body);
        const Json request_status = root.value("requestStatus", Json::object());
        if (field_integer(request_status, "statusCode", -1) != 1)
            return Result<Session>::failure({"gfn.session_rejected", "GeForce NOW did not accept the session request"});
        const Json session_json = root.value("session", Json::object());
        const std::string id = string_field(session_json, "sessionId");
        if (!valid_session_id(id) || (!expected_id.empty() && id != expected_id))
            return Result<Session>::failure({"gfn.session_invalid", "GeForce NOW returned an invalid session ID"});
        const int status = field_integer(session_json, "status", -1);
        if (status < 0 || status > 8 || status == 6)
            return Result<Session>::failure({"gfn.session_status", "GeForce NOW returned an unsupported session state"});
        if (session_json.value("sessionAdsRequired", false) ||
            session_json.value("isAdsRequired", false) ||
            session_json.contains("sessionAds"))
            return Result<Session>::failure({"gfn.session_ads", "This GFN queue requires an ad flow that this client does not support"});
        Session parsed;
        parsed.id = id;
        parsed.host = host_from_url(string_field(session_json, "signalingUrl"));
        parsed.source = PlaySource::Cloud;
        parsed.game_id = game_id;
        parsed.state = map_state(status);
        parsed.queue.position = std::max(0, field_integer(session_json, "queuePosition", 0));
        parsed.queue.wait_seconds = 0;
        const Json record_json = session_json;
        SessionRecord record;
        record.base_url = normalized_base(base_url);
        record.signaling_url = string_field(record_json, "signalingUrl");
        record.session_token = string_field(record_json, "sessionToken");
        const Json connections = record_json.value("connectionInfo", Json::array());
        if (connections.is_array()) {
            for (const auto &connection : connections) {
                const int usage = field_integer(connection, "usage", -1);
                if (usage == 2 || usage == 17 || usage == 14) {
                    record.media_ip = string_field(connection, "ip");
                    record.media_port = field_integer(connection, "port", 0);
                    if (!record.media_ip.empty() && record.media_port > 0) break;
                }
            }
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            sessions_[id] = std::move(record);
        }
        return parsed;
    } catch (...) {
        return Result<Session>::failure({"gfn.session_json", "GeForce NOW returned an invalid session response"});
    }
}

Result<Session> GfnSessionClient::request_session(const std::string &method, const std::string &url,
                                                  const CloudCredential &credential,
                                                  const std::string &body) {
    ports::HttpRequest request;
    request.method = method;
    request.url = url;
    request.headers = cloud_headers(credential);
    request.body = body;
    auto response = http_.send(request);
    if (!response) return Result<Session>::failure(response.error());
    if (!response->error.empty() && response->status == 0)
        return Result<Session>::failure({"gfn.network", "Could not contact GeForce NOW"});
    return parse_session(*response, {}, credential.base_uri, std::nullopt);
}

Result<Session> GfnSessionClient::start_cloud(const GameId &game_id) {
    const CloudCredential credential = auth_.cloud_credential();
    const std::string base_url = normalized_base(credential.base_uri);
    if (credential.token.empty() || base_url.empty())
        return Result<Session>::failure({"gfn.not_signed_in", "Sign in to GeForce NOW before starting a game"});
    if (game_id.empty())
        return Result<Session>::failure({"gfn.game_id", "The selected GeForce NOW game has no launch ID"});
    const std::string id = device_id();
    const std::uint64_t seed = static_cast<std::uint64_t>(clock_.monotonic_ms()) ^
        static_cast<std::uint64_t>(clock_.unix_seconds());
    const std::string sub_session_id = make_uuid(seed);
    Json body = build_session_body(game_id, id, sub_session_id);
    ports::HttpRequest request;
    request.method = "POST";
    request.url = base_url + "v2/session?keyboardLayout=en-US_qwerty&languageCode=en-US";
    request.headers = cloud_headers(credential);
    request.body = body.dump();
    auto response = http_.send(request);
    if (!response) return Result<Session>::failure(response.error());
    if (!response->error.empty() && response->status == 0)
        return Result<Session>::failure({"gfn.network", "Could not contact GeForce NOW"});
    return parse_session(*response, {}, base_url, game_id);
}

Result<Session> GfnSessionClient::start_console(const ConsoleId &console_id) {
    (void)console_id;
    return Result<Session>::failure({"gfn.console_unsupported", "GeForce NOW does not use Xbox console remote play"});
}

Result<Session> GfnSessionClient::poll_state(const SessionId &id) {
    if (!valid_session_id(id))
        return Result<Session>::failure({"gfn.session_invalid", "Invalid GeForce NOW session ID"});
    const CloudCredential credential = auth_.cloud_credential();
    if (credential.token.empty())
        return Result<Session>::failure({"gfn.not_signed_in", "Sign in to GeForce NOW before polling a session"});
    std::string base_url;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = sessions_.find(id);
        if (it != sessions_.end()) base_url = it->second.base_url;
    }
    if (base_url.empty()) base_url = normalized_base(credential.base_uri);
    if (base_url.empty())
        return Result<Session>::failure({"gfn.session_base", "GeForce NOW session server is unavailable"});
    ports::HttpRequest request;
    request.method = "GET";
    request.url = session_url(base_url, id);
    request.headers = cloud_headers(credential);
    auto response = http_.send(request);
    if (!response) return Result<Session>::failure(response.error());
    if (!response->error.empty() && response->status == 0)
        return Result<Session>::failure({"gfn.network", "Could not contact GeForce NOW"});
    return parse_session(*response, id, base_url, std::nullopt);
}

Result<void> GfnSessionClient::authorize_transfer(const SessionId &id, const AuthToken &transfer_token) {
    (void)id;
    (void)transfer_token;
    return Result<void>::failure({"gfn.transfer_unsupported", "GeForce NOW does not use Xbox session transfer"});
}

Result<void> GfnSessionClient::keep_alive(const SessionId &id) {
    auto current = poll_state(id);
    if (!current) return Result<void>::failure(current.error());
    return {};
}

Result<void> GfnSessionClient::stop(const SessionId &id, bool delete_session) {
    if (!delete_session) return {};
    if (!valid_session_id(id))
        return Result<void>::failure({"gfn.session_invalid", "Invalid GeForce NOW session ID"});
    const CloudCredential credential = auth_.cloud_credential();
    if (credential.token.empty())
        return Result<void>::failure({"gfn.not_signed_in", "Sign in to GeForce NOW before stopping a session"});
    std::string base_url;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = sessions_.find(id);
        if (it != sessions_.end()) base_url = it->second.base_url;
    }
    if (base_url.empty()) base_url = normalized_base(credential.base_uri);
    if (base_url.empty())
        return Result<void>::failure({"gfn.session_base", "GeForce NOW session server is unavailable"});
    ports::HttpRequest request;
    request.method = "DELETE";
    request.url = session_url(base_url, id);
    request.headers = cloud_headers(credential);
    auto response = http_.send(request);
    if (!response) return Result<void>::failure(response.error());
    if (!response->error.empty() && response->status == 0)
        return Result<void>::failure({"gfn.network", "Could not contact GeForce NOW"});
    if ((response->status < 200 || response->status >= 300) && response->status != 404)
        return Result<void>::failure({"gfn.session_stop", "GeForce NOW could not stop the session"});
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_.erase(id);
    return {};
}

}  // namespace xs::gfn
