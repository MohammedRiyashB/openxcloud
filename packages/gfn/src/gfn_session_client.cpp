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

constexpr const char *kDeviceIdKey = "gfn.device.id.v1";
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
    if (url.compare(0, 8, "https://") != 0 ||
        url.find_first_of("\r\n\\?#") != std::string::npos)
        return false;
    const size_t end = url.find_first_of("/:?#", 8);
    const std::string authority =
        url.substr(8, end == std::string::npos ? std::string::npos : end - 8);
    return !authority.empty() && authority.find('@') == std::string::npos;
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
    id[12] = '4';
    const char variant[] = "89ab";
    id[16] = variant[seed & 3U];
    id.insert(8, "-");
    id.insert(13, "-");
    id.insert(18, "-");
    id.insert(23, "-");
    return id;
}

Json build_session_body(const std::string &app_id, const std::string &device_id,
                        const std::string &sub_session_id,
                        const GfnSessionSettings &settings) {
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
            {"hdrColorSpace", 0}, {"maxBitrateKbps", settings.bitrate_kbps}, {"codec", 1},
            {"vsync", false}, {"audioChannelCount", 2}
        }},
        {"metaData", Json::array({
            Json{{"key", "SubSessionId"}, {"value", sub_session_id}},
            Json{{"key", "wssignaling"}, {"value", "1"}},
            Json{{"key", "GSStreamerType"}, {"value", "WebRTC"}}
        })},
        {"clientRequestMonitorSettings", Json::array({
            Json{{"monitorId", 0}, {"positionX", 0}, {"positionY", 0},
                 {"widthInPixels", settings.width}, {"heightInPixels", settings.height},
                 {"framesPerSecond", settings.fps}, {"sdrHdrMode", 0}, {"displayData", nullptr},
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

std::string websocket_url(std::string value) {
    if (value.compare(0, 8, "https://") == 0) value.replace(0, 5, "wss");
    if (value.compare(0, 6, "wss://") != 0 ||
        value.find_first_of("\r\n\\?# ") != std::string::npos)
        return {};
    const size_t start = 6;
    const size_t end = value.find_first_of("/:?#", start);
    const std::string authority = value.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    if (authority.empty() || authority.find('@') != std::string::npos) return {};
    return value;
}

std::string connection_ip(const Json &connection) {
    const auto ip = connection.find("ip");
    if (ip != connection.end() && ip->is_string()) return ip->get<std::string>();
    if (ip != connection.end() && ip->is_array()) {
        for (const auto &value : *ip)
            if (value.is_string() && !value.get<std::string>().empty())
                return value.get<std::string>();
    }
    const std::string resource = string_field(connection, "resourcePath");
    const std::string host = host_from_url(resource);
    return host;
}

int connection_port(const Json &connection) {
    const int direct = field_integer(connection, "port", 0);
    if (direct > 0 && direct <= 65535) return direct;
    const std::string resource = string_field(connection, "resourcePath");
    const size_t scheme = resource.find("://");
    if (scheme == std::string::npos) return 0;
    const size_t start = scheme + 3;
    const size_t end = resource.find_first_of("/?", start);
    const std::string authority = resource.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    const size_t colon = authority.rfind(':');
    if (colon == std::string::npos) return 443;
    try {
        const int port = std::stoi(authority.substr(colon + 1));
        return port > 0 && port <= 65535 ? port : 0;
    } catch (...) { return 0; }
}

std::string signaling_url_from_connection(const Json &connection) {
    const int usage = field_integer(connection, "usage", -1);
    if (usage != 14 && usage != 16) return {};
    const std::string resource = string_field(connection, "resourcePath");
    if (resource.compare(0, 6, "wss://") == 0 ||
        resource.compare(0, 8, "https://") == 0)
        return websocket_url(resource);
    if (!resource.empty() && resource.front() != '/') return {};
    std::string host = connection_ip(connection);
    if (host.empty()) return {};
    if (host.find(':') != std::string::npos &&
        !(host.front() == '[' && host.back() == ']'))
        host = "[" + host + "]";
    int port = 443;
    if (field_integer(connection, "appLevelProtocol", 0) == 4 &&
        connection.contains("port")) {
        port = connection_port(connection);
        if (port <= 0) return {};
    }
    const std::string path = resource.empty() ? "/nvst/" : resource;
    return websocket_url("wss://" + host + ":" + std::to_string(port) + path);
}

}  // namespace

GfnSessionClient::GfnSessionClient(ports::HttpPort &http, ports::SessionAuthPort &auth,
                                   ports::StoragePort &storage, ports::ClockPort &clock,
                                   GfnSessionSettings settings)
    : http_(http), auth_(auth), storage_(storage), clock_(clock), settings_(std::move(settings)) {
    if (settings_.width < 320 || settings_.width > 3840) settings_.width = 1280;
    if (settings_.height < 240 || settings_.height > 2160) settings_.height = 720;
    if (settings_.fps < 24 || settings_.fps > 60) settings_.fps = 60;
    if (settings_.bitrate_kbps < 1000 || settings_.bitrate_kbps > 50000)
        settings_.bitrate_kbps = 12000;
    const bool language_valid = !settings_.language.empty() &&
        std::all_of(settings_.language.begin(), settings_.language.end(), [](unsigned char ch) {
            return std::isalnum(ch) || ch == '-' || ch == '_';
        });
    if (!language_valid) settings_.language = "en-US";
}

std::string GfnSessionClient::device_id() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!device_id_.empty()) return device_id_;
    auto stored = storage_.load(kDeviceIdKey);
    if (stored && stored->has_value()) {
        const std::string candidate = **stored;
        if (candidate.size() == 36 && candidate[8] == '-' && candidate[13] == '-' &&
            candidate[18] == '-' && candidate[23] == '-' &&
            std::all_of(candidate.begin(), candidate.end(), [](unsigned char ch) {
                return ch == '-' || std::isxdigit(ch) != 0;
            })) {
            device_id_ = candidate;
            return device_id_;
        }
    }
    const auto seed = static_cast<std::uint64_t>(clock_.monotonic_ms()) ^
        static_cast<std::uint64_t>(clock_.unix_seconds());
    device_id_ = make_uuid(seed);
    (void)storage_.save(kDeviceIdKey, device_id_);
    return device_id_;
}

std::string GfnSessionClient::client_id() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (client_id_.empty()) {
        const auto seed = static_cast<std::uint64_t>(clock_.monotonic_ms()) ^
            (static_cast<std::uint64_t>(clock_.unix_seconds()) + 0x6a09e667f3bcc909ULL);
        client_id_ = make_uuid(seed);
    }
    return client_id_;
}

ports::HttpHeaders GfnSessionClient::cloud_headers(const ports::CloudCredential &credential) {
    return {
        {"Accept", "application/json, text/plain, */*"},
        {"Authorization", "GFNJWT " + credential.token},
        {"Content-Type", "application/json"},
        {"Origin", "https://play.geforcenow.com"},
        {"Referer", "https://play.geforcenow.com/"},
        {"User-Agent", kUserAgent},
        {"nv-client-id", client_id()},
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
        const Json session_json = root.value("session", Json::object());
        const auto truthy = [](const Json &value) {
            if (value.is_boolean()) return value.get<bool>();
            if (value.is_number()) return value.get<double>() != 0.0;
            if (value.is_string()) {
                std::string text = value.get<std::string>();
                std::transform(text.begin(), text.end(), text.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                return text == "true" || text == "1" || text == "yes" || text == "required";
            }
            return false;
        };
        const auto has_ad_items = [](const Json &value) {
            return (value.is_array() && !value.empty()) || (value.is_object() && !value.empty());
        };
        const Json root_progress = root.value("sessionProgress", Json::object());
        const Json progress = session_json.value("sessionProgress", Json::object());
        if (truthy(root.value("sessionAdsRequired", Json(false))) ||
            truthy(root.value("isAdsRequired", Json(false))) ||
            truthy(session_json.value("sessionAdsRequired", Json(false))) ||
            truthy(session_json.value("isAdsRequired", Json(false))) ||
            truthy(root_progress.value("isAdsRequired", Json(false))) ||
            truthy(progress.value("isAdsRequired", Json(false))) ||
            has_ad_items(root.value("sessionAds", Json())) ||
            has_ad_items(session_json.value("sessionAds", Json())))
            return Result<Session>::failure({"gfn.session_ads", "This GFN queue requires an ad flow that this client does not support"});

        // Reject ad-required responses before request-status/session-ID mapping: GFN can
        // return an ad gate with incomplete setup metadata, and this client has no ad flow.
        const Json request_status = root.value("requestStatus", Json::object());
        if (field_integer(request_status, "statusCode", -1) != 1)
            return Result<Session>::failure({"gfn.session_rejected", "GeForce NOW did not accept the session request"});
        const std::string id = string_field(session_json, "sessionId");
        if (!valid_session_id(id) || (!expected_id.empty() && id != expected_id))
            return Result<Session>::failure({"gfn.session_invalid", "GeForce NOW returned an invalid session ID"});
        int status = field_integer(session_json, "status", -1);
        if (status < 0) {
            std::string label = string_field(session_json, "status");
            std::transform(label.begin(), label.end(), label.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (label == "queued") status = 0;
            else if (label == "provisioning" || label == "initializing" || label == "setup" ||
                     label == "setting_up" || label == "launching" || label == "launching_game")
                status = 1;
            else if (label == "active" || label == "ready" || label == "paused") status = 2;
            else if (label == "streaming" || label == "playing" || label == "connected") status = 3;
            else if (label.find("ad") != std::string::npos) status = 6;
            else if (label.find("fail") != std::string::npos || label.find("error") != std::string::npos ||
                     label.find("closed") != std::string::npos || label.find("terminated") != std::string::npos ||
                     label.find("cancel") != std::string::npos) status = 4;
        }
        if (status < 0 || status > 8 || status == 6)
            return Result<Session>::failure({"gfn.session_status", "GeForce NOW returned an unsupported session state"});

        Session parsed;
        parsed.id = id;
        parsed.host = host_from_url(string_field(session_json, "signalingUrl"));
        parsed.source = PlaySource::Cloud;
        parsed.game_id = game_id;
        parsed.state = map_state(status);
        const Json seat_setup = session_json.value("seatSetupInfo", Json::object());
        parsed.queue.position = std::max(
            0, field_integer(session_json, "queuePosition",
                             field_integer(seat_setup, "queuePosition", 0)));
        parsed.queue.wait_seconds = std::max(0, field_integer(session_json, "queueWaitSeconds", 0));
        SessionRecord record;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto previous = sessions_.find(id);
            if (previous != sessions_.end()) record = previous->second;
        }
        const std::string resolved_base = normalized_base(base_url);
        if (!resolved_base.empty()) record.base_url = resolved_base;
        const std::string signaling = websocket_url(string_field(session_json, "signalingUrl"));
        if (!signaling.empty()) record.signaling_url = signaling;

        const Json connections = session_json.value("connectionInfo", Json::array());
        if (connections.is_array()) {
            if (record.signaling_url.empty()) {
                for (const auto &connection : connections) {
                    record.signaling_url = signaling_url_from_connection(connection);
                    if (!record.signaling_url.empty()) break;
                }
            }
            const int priorities[] = {2, 17, 14};
            for (const int priority : priorities) {
                for (const auto &connection : connections) {
                    if (field_integer(connection, "usage", -1) != priority) continue;
                    const std::string ip = connection_ip(connection);
                    const int port = connection_port(connection);
                    if (!ip.empty() && port > 0) {
                        record.media_ip = ip;
                        record.media_port = port;
                        break;
                    }
                }
                if (!record.media_ip.empty() && record.media_port > 0) break;
            }
        }
        parsed.host = host_from_url(record.signaling_url);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            sessions_[id] = std::move(record);
        }
        return parsed;
    } catch (...) {
        return Result<Session>::failure({"gfn.session_json", "GeForce NOW returned an invalid session response"});
    }
}


Result<Session> GfnSessionClient::start_cloud(const GameId &game_id) {
    const ports::CloudCredential credential = auth_.cloud_credential();
    const std::string base_url = normalized_base(credential.base_uri);
    if (credential.token.empty() || base_url.empty())
        return Result<Session>::failure({"gfn.not_signed_in", "Sign in to GeForce NOW before starting a game"});
    if (game_id.empty())
        return Result<Session>::failure({"gfn.game_id", "The selected GeForce NOW game has no launch ID"});
    const std::string id = device_id();
    const std::uint64_t seed = static_cast<std::uint64_t>(clock_.monotonic_ms()) ^
        static_cast<std::uint64_t>(clock_.unix_seconds());
    const std::string sub_session_id = make_uuid(seed);
    // CloudMatch uses the selected numeric variant ID for both appId and cmsId.
    Json body = build_session_body(game_id, id, sub_session_id, settings_);
    ports::HttpRequest request;
    request.method = "POST";
    request.url = base_url + "v2/session?keyboardLayout=en-US_qwerty&languageCode=" + settings_.language;
    request.headers = cloud_headers(credential);
    request.body = body.dump();
    auto response = http_.send(request);
    if (!response) return Result<Session>::failure(response.error());
    if (!response->error.empty() && response->status == 0)
        return Result<Session>::failure({"gfn.network", "Could not contact GeForce NOW"});
    auto parsed = parse_session(*response, {}, base_url, game_id);
    if (!parsed) {
        try {
            const Json root = Json::parse(response->body);
            const Json session_json = root.value("session", Json::object());
            const std::string orphan_id = string_field(session_json, "sessionId");
            if (valid_session_id(orphan_id)) {
                ports::HttpRequest cleanup;
                cleanup.method = "DELETE";
                cleanup.url = session_url(base_url, orphan_id);
                cleanup.headers = cloud_headers(credential);
                (void)http_.send(cleanup);
            }
        } catch (...) {}
    }
    return parsed;
}

Result<Session> GfnSessionClient::start_console(const ConsoleId &console_id) {
    (void)console_id;
    return Result<Session>::failure({"gfn.console_unsupported", "GeForce NOW does not use Xbox console remote play"});
}

Result<Session> GfnSessionClient::poll_state(const SessionId &id) {
    if (!valid_session_id(id))
        return Result<Session>::failure({"gfn.session_invalid", "Invalid GeForce NOW session ID"});
    const ports::CloudCredential credential = auth_.cloud_credential();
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
    if (current->state == SessionState::Failed)
        return Result<void>::failure({"gfn.session_failed", "GeForce NOW session is no longer active"});
    return {};
}

Result<GfnSessionDetails> GfnSessionClient::session_details(const SessionId &id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = sessions_.find(id);
    if (it == sessions_.end())
        return Result<GfnSessionDetails>::failure(
            {"gfn.session_missing", "GeForce NOW session details are unavailable"});
    GfnSessionDetails details;
    details.session_id = id;
    details.base_url = it->second.base_url;
    details.signaling_url = it->second.signaling_url;
    details.media_ip = it->second.media_ip;
    details.media_port = it->second.media_port;
    if (details.signaling_url.empty())
        return Result<GfnSessionDetails>::failure(
            {"gfn.session_incomplete", "GeForce NOW did not return streaming connection details"});
    return details;
}

Result<void> GfnSessionClient::stop(const SessionId &id, bool delete_session) {
    if (!delete_session) return {};
    if (!valid_session_id(id))
        return Result<void>::failure({"gfn.session_invalid", "Invalid GeForce NOW session ID"});
    const ports::CloudCredential credential = auth_.cloud_credential();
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
