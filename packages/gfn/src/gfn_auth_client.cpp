#include "gfn_auth_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <string>
#include <stdexcept>
#include <vector>
#include <utility>

#include <nlohmann/json.hpp>

namespace xs::gfn {
namespace {

using Json = nlohmann::json;

constexpr const char *kStateKey = "gfn.account.v1";
constexpr const char *kDeviceIdKey = "gfn.device.id.v1";
constexpr const char *kServiceUrls = "https://pcs.geforcenow.com/v1/serviceUrls";
constexpr const char *kDeviceAuthorize = "https://login.nvidia.com/device/authorize";
constexpr const char *kTokenEndpoint = "https://login.nvidia.com/token";
constexpr const char *kUserInfo = "https://login.nvidia.com/userinfo";
constexpr const char *kDeviceClientId = "q61ddeJrVt7O90Nl-P-N7I36yctih4Ml6FyXLrb6j-U";
constexpr const char *kScopes = "openid consent email tk_client age";
constexpr const char *kDeviceUserAgent =
    "Mozilla/5.0 (X11; Linux x86_64; Steam Deck) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/128.0.0.0 Safari/537.36";
constexpr const char *kUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/128.0.0.0 Safari/537.36 NVIDIACEFClient/HEAD GFN-PC";

std::string string_field(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_string() ? it->get<std::string>() : std::string();
}

int integer_field(const Json &value, const char *key, int fallback) {
    const auto it = value.find(key);
    if (it == value.end()) return fallback;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_string()) {
        try { return std::stoi(it->get<std::string>()); } catch (...) {}
    }
    return fallback;
}

std::string form_encode(const std::string &value) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '*') {
            out.push_back(static_cast<char>(ch));
        } else if (ch == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(hex[ch >> 4]);
            out.push_back(hex[ch & 0x0f]);
        }
    }
    return out;
}

std::string make_device_id(std::uint64_t seed) {
    static const char digits[] = "0123456789abcdef";
    std::string id;
    id.reserve(36);
    for (int i = 0; i < 4; ++i) {
        seed += 0x9e3779b97f4a7c15ULL;
        std::uint64_t value = seed;
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        value ^= value >> 31;
        for (int n = 0; n < 8; ++n) {
            id.push_back(digits[(value >> 60) & 0x0f]);
            value = (value << 4) | (value >> 60);
        }
    }
    id[12] = '4';
    id[16] = "89ab"[seed & 3U];
    id.insert(8, "-");
    id.insert(13, "-");
    id.insert(18, "-");
    id.insert(23, "-");
    return id;
}

std::string load_or_create_device_id(ports::StoragePort &storage, ports::ClockPort &clock) {
    auto stored = storage.load(kDeviceIdKey);
    if (stored && stored->has_value()) {
        const std::string candidate = **stored;
        if (candidate.size() == 36 && candidate[8] == '-' && candidate[13] == '-' &&
            candidate[18] == '-' && candidate[23] == '-' &&
            std::all_of(candidate.begin(), candidate.end(), [](unsigned char ch) {
                return ch == '-' || std::isxdigit(ch) != 0;
            }))
            return candidate;
    }
    const std::uint64_t seed = static_cast<std::uint64_t>(clock.monotonic_ms()) ^
        (static_cast<std::uint64_t>(clock.unix_seconds()) + 0x510e527fade682d1ULL);
    const std::string generated = make_device_id(seed);
    (void)storage.save(kDeviceIdKey, generated);
    return generated;
}

std::string make_form_body(const std::map<std::string, std::string> &fields) {
    std::string body;
    for (const auto &field : fields) {
        if (!body.empty()) body.push_back('&');
        body += form_encode(field.first);
        body.push_back('=');
        body += form_encode(field.second);
    }
    return body;
}

ports::HttpResponse send_request(ports::HttpPort &http, const std::string &method,
                                 const std::string &url, const ports::HttpHeaders &headers,
                                 const std::string &body = {},
                                 const std::function<bool()> &cancelled = {}) {
    ports::HttpRequest request;
    request.method = method;
    request.url = url;
    request.headers = headers;
    request.body = body;
    request.cancelled = cancelled;
    auto response = http.send(request);
    if (!response) throw std::runtime_error(response.error().message_key.empty()
                                                 ? "Network request failed"
                                                 : response.error().message_key);
    if (!response->error.empty() && response->status == 0)
        throw std::runtime_error("Network request failed");
    return *response;
}

Json parse_json(const std::string &body, const char *context) {
    try {
        return Json::parse(body);
    } catch (...) {
        throw std::runtime_error(std::string(context) + " returned invalid JSON");
    }
}

std::string require_string(const Json &root, const char *key, const char *context) {
    const std::string value = string_field(root, key);
    if (value.empty()) throw std::runtime_error(std::string(context) + " response is incomplete");
    return value;
}

ports::HttpHeaders device_headers(bool with_device, const std::string &device_id) {
    ports::HttpHeaders headers{
        {"Accept", "application/json, text/plain, */*"},
        {"Content-Type", "application/x-www-form-urlencoded; charset=UTF-8"},
        {"Origin", "https://play.geforcenow.com"},
        {"Referer", "https://play.geforcenow.com/"},
        {"User-Agent", kDeviceUserAgent}
    };
    if (with_device) {
        headers["x-device-id"] = device_id;
        headers["nv-client-id"] = kDeviceClientId;
        headers["nv-client-streamer"] = "WEBRTC";
        headers["nv-client-type"] = "BROWSER";
        headers["nv-client-platform-name"] = "browser";
        headers["nv-browser-type"] = "CHROME";
        headers["nv-device-os"] = "STEAMOS";
        headers["nv-device-type"] = "CONSOLE";
        headers["nv-device-model"] = "STEAMDECK";
        headers["nv-device-make"] = "VALVE";
    }
    return headers;
}

double expires_at(const Json &root, const char *key, double now_seconds,
                  double fallback_seconds = 86400.0) {
    const int seconds = integer_field(root, key, static_cast<int>(fallback_seconds));
    const int bounded = std::max(1, std::min(seconds, 60 * 60 * 24 * 90));
    return now_seconds + static_cast<double>(bounded);
}

}  // namespace

GfnAuthClient::GfnAuthClient(ports::HttpPort &http, ports::StoragePort &storage,
                             ports::ClockPort &clock)
    : http_(http), storage_(storage), clock_(clock) {}

bool GfnAuthClient::has_session() const {
    auto stored = storage_.load(kStateKey);
    if (!stored || !stored->has_value()) return false;
    try {
        const Json root = Json::parse(**stored);
        return !string_field(root, "access_token").empty() &&
               !string_field(root, "user_id").empty();
    } catch (...) {
        return false;
    }
}

AuthSession GfnAuthClient::domain_session(const State &state) const {
    AuthSession session;
    session.token.value = state.id_token.empty() ? state.access_token : state.id_token;
    session.token.expires_at = state.expires_at;
    session.account_id = state.user_id;
    return session;
}

Result<void> GfnAuthClient::persist_state(const State &state) {
    Json root = {
        {"idp_id", state.idp_id},
        {"provider_code", state.provider_code},
        {"streaming_service_url", state.streaming_service_url},
        {"access_token", state.access_token},
        {"id_token", state.id_token},
        {"refresh_token", state.refresh_token},
        {"user_id", state.user_id},
        {"display_name", state.display_name},
        {"picture_url", state.picture_url},
        {"expires_at", state.expires_at}
    };
    return storage_.save(kStateKey, root.dump());
}

Result<GfnAuthClient::State> GfnAuthClient::read_state() {
    auto loaded = storage_.load(kStateKey);
    if (!loaded) return Result<State>::failure(loaded.error());
    if (!loaded->has_value()) return Result<State>::failure({"auth.missing", "GFN account not signed in"});
    try {
        const Json root = Json::parse(**loaded);
        State state;
        state.idp_id = string_field(root, "idp_id");
        state.provider_code = string_field(root, "provider_code");
        state.streaming_service_url = string_field(root, "streaming_service_url");
        state.access_token = string_field(root, "access_token");
        state.id_token = string_field(root, "id_token");
        state.refresh_token = string_field(root, "refresh_token");
        state.user_id = string_field(root, "user_id");
        state.display_name = string_field(root, "display_name");
        state.picture_url = string_field(root, "picture_url");
        const auto expiry = root.find("expires_at");
        state.expires_at = expiry != root.end() && expiry->is_number()
            ? expiry->get<double>() : 0.0;
        if (state.access_token.empty() || state.user_id.empty() ||
            state.idp_id.empty() || state.streaming_service_url.empty())
            return Result<State>::failure({"auth.invalid_saved_session", "Saved GFN account is incomplete"});
        return state;
    } catch (...) {
        return Result<State>::failure({"auth.invalid_saved_session", "Saved GFN account is invalid"});
    }
}

Result<GfnAuthClient::State> GfnAuthClient::refresh_state(const State &state) {
    if (state.refresh_token.empty())
        return Result<State>::failure({"auth.reauthentication_required", "Reconnect your GeForce NOW account"});
    const std::string body = make_form_body({
        {"grant_type", "refresh_token"},
        {"refresh_token", state.refresh_token},
        {"client_id", kDeviceClientId}
    });
    const auto headers = device_headers(false, {});
    auto response = send_request(http_, "POST", kTokenEndpoint, headers, body);
    if (response.status != 200)
        return Result<State>::failure({"auth.refresh_failed", "GeForce NOW sign-in expired. Sign in again"});
    try {
        const Json root = parse_json(response.body, "Token refresh");
        State refreshed = state;
        refreshed.access_token = require_string(root, "access_token", "Token refresh");
        const std::string id_token = string_field(root, "id_token");
        if (!id_token.empty()) refreshed.id_token = id_token;
        const std::string refresh_token = string_field(root, "refresh_token");
        if (!refresh_token.empty()) refreshed.refresh_token = refresh_token;
        refreshed.expires_at = expires_at(root, "expires_in", clock_.unix_seconds());
        return refreshed;
    } catch (...) {
        return Result<State>::failure({"auth.refresh_failed", "Could not refresh GeForce NOW sign-in"});
    }
}

Result<AuthSession> GfnAuthClient::load_or_refresh() {
    auto loaded = read_state();
    if (!loaded) return Result<AuthSession>::failure(loaded.error());
    State state = *loaded;
    if (state.expires_at <= clock_.unix_seconds() + 60.0) {
        auto refreshed = refresh_state(state);
        if (!refreshed) return Result<AuthSession>::failure(refreshed.error());
        state = *refreshed;
        auto saved = persist_state(state);
        if (!saved) return Result<AuthSession>::failure(saved.error());
    }
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_ = state;
    }
    return domain_session(state);
}

Result<AuthSession> GfnAuthClient::restore_session() {
    return load_or_refresh();
}

Result<AuthSession> GfnAuthClient::sign_in(const CodeCallback &on_code,
                                           const CancelCheck &cancelled) {
    try {
        const auto service_response = send_request(
            http_, "GET", kServiceUrls, {{"Accept", "application/json"}, {"User-Agent", kUserAgent}},
            {}, cancelled);
        if (service_response.status != 200)
            return Result<AuthSession>::failure({"gfn.provider_discovery", "Could not load GeForce NOW login providers"});
        const Json services = parse_json(service_response.body, "Provider discovery");
        const auto service_info = services.find("gfnServiceInfo");
        if (service_info == services.end() || !service_info->is_object())
            return Result<AuthSession>::failure({"gfn.provider_discovery", "GeForce NOW login providers were not returned"});
        const auto endpoints = service_info->find("gfnServiceEndpoints");
        if (endpoints == service_info->end() || !endpoints->is_array())
            return Result<AuthSession>::failure({"gfn.provider_discovery", "GeForce NOW login providers were not returned"});

        struct Provider {
            std::string id;
            std::string code;
            std::string url;
            int priority = 0;
        };
        std::vector<Provider> providers;
        for (const auto &entry : *endpoints) {
            Provider provider;
            provider.id = string_field(entry, "idpId");
            provider.code = string_field(entry, "loginProviderCode");
            provider.url = string_field(entry, "streamingServiceUrl");
            if (!provider.url.empty() && provider.url.back() != '/') provider.url.push_back('/');
            provider.priority = integer_field(entry, "loginProviderPriority", 0);
            if (!provider.id.empty() && provider.url.compare(0, 8, "https://") == 0)
                providers.push_back(provider);
        }
        if (providers.empty())
            return Result<AuthSession>::failure({"gfn.provider_discovery", "No usable GeForce NOW login provider was found"});
        std::stable_sort(providers.begin(), providers.end(),
                         [](const Provider &a, const Provider &b) { return a.priority < b.priority; });
        const Provider provider = providers.front();

        const std::string device_id = load_or_create_device_id(storage_, clock_);
        const std::string authorize_body = make_form_body({
            {"client_id", kDeviceClientId},
            {"scope", kScopes},
            {"device_id", device_id},
            {"display_name", "OpenXCloud"},
            {"idp_id", provider.id}
        });
        const auto authorize = send_request(
            http_, "POST", kDeviceAuthorize, device_headers(true, device_id), authorize_body, cancelled);
        if (authorize.status != 200)
            return Result<AuthSession>::failure({"gfn.device_authorize", "GeForce NOW could not create a device login"});
        const Json challenge_json = parse_json(authorize.body, "Device authorization");
        const std::string device_code = require_string(challenge_json, "device_code", "Device authorization");
        const std::string user_code = require_string(challenge_json, "user_code", "Device authorization");
        std::string verification_uri = string_field(challenge_json, "verification_uri_complete");
        if (verification_uri.empty()) verification_uri = require_string(challenge_json, "verification_uri", "Device authorization");
        const int expiry_seconds = std::max(30, std::min(1800, integer_field(challenge_json, "expires_in", 300)));
        const int interval_seconds = std::max(1, std::min(30, integer_field(challenge_json, "interval", 5)));
        if (on_code) on_code({verification_uri, user_code, expiry_seconds});

        const int64_t deadline = clock_.monotonic_ms() + static_cast<int64_t>(expiry_seconds) * 1000;
        int poll_interval = interval_seconds;
        Json token_json;
        for (;;) {
            if (cancelled && cancelled())
                return Result<AuthSession>::failure({"auth.cancelled", "GeForce NOW sign-in was cancelled"});
            if (clock_.monotonic_ms() >= deadline)
                return Result<AuthSession>::failure({"auth.code_expired", "GeForce NOW login code expired"});
            int remaining_ms = poll_interval * 1000;
            while (remaining_ms > 0) {
                if (cancelled && cancelled())
                    return Result<AuthSession>::failure({"auth.cancelled", "GeForce NOW sign-in was cancelled"});
                const int step = std::min(remaining_ms, 100);
                clock_.sleep_ms(step);
                remaining_ms -= step;
                if (clock_.monotonic_ms() >= deadline)
                    return Result<AuthSession>::failure({"auth.code_expired", "GeForce NOW login code expired"});
            }
            const std::string token_body = make_form_body({
                {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"},
                {"device_code", device_code},
                {"client_id", kDeviceClientId}
            });
            const auto token_response = send_request(
                http_, "POST", kTokenEndpoint, device_headers(false, {}), token_body, cancelled);
            token_json = parse_json(token_response.body, "Device token");
            if (token_response.status == 200) break;
            const std::string error = string_field(token_json, "error");
            if (error == "authorization_pending") continue;
            if (error == "slow_down") { poll_interval = std::min(60, poll_interval + 5); continue; }
            if (error == "expired_token")
                return Result<AuthSession>::failure({"auth.code_expired", "GeForce NOW login code expired"});
            if (error == "access_denied")
                return Result<AuthSession>::failure({"auth.denied", "GeForce NOW login was denied"});
            return Result<AuthSession>::failure({"auth.token_exchange", "GeForce NOW did not complete device sign-in"});
        }

        State state;
        state.idp_id = provider.id;
        state.provider_code = provider.code;
        state.streaming_service_url = provider.url;
        state.access_token = require_string(token_json, "access_token", "Device token");
        state.id_token = string_field(token_json, "id_token");
        state.refresh_token = string_field(token_json, "refresh_token");
        state.expires_at = expires_at(token_json, "expires_in", clock_.unix_seconds());

        auto response = send_request(
            http_, "GET", kUserInfo,
            {{"Accept", "application/json"},
             {"Authorization", "Bearer " + state.access_token},
             {"Origin", "https://play.geforcenow.com"},
             {"Referer", "https://play.geforcenow.com/"},
             {"User-Agent", kDeviceUserAgent}},
            {}, cancelled);
        if (response.status != 200)
            return Result<AuthSession>::failure({"gfn.user_info", "GeForce NOW account profile could not be loaded"});
        const Json user = parse_json(response.body, "User info");
        state.user_id = require_string(user, "sub", "User info");
        state.display_name = string_field(user, "preferred_username");
        if (state.display_name.empty()) state.display_name = "GeForce NOW user";
        state.picture_url = string_field(user, "picture");

        auto saved = persist_state(state);
        if (!saved)
            return Result<AuthSession>::failure(saved.error());
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            state_ = state;
        }
        return domain_session(state);
    } catch (const std::exception &) {
        return Result<AuthSession>::failure({"gfn.sign_in_failed", "GeForce NOW sign-in failed. Check the connection and try again"});
    }
}

Result<PlayerProfile> GfnAuthClient::fetch_profile(const State &state) {
    try {
        const auto response = send_request(
            http_, "GET", kUserInfo,
            {{"Accept", "application/json"},
             {"Authorization", "Bearer " + state.access_token},
             {"Origin", "https://play.geforcenow.com"},
             {"Referer", "https://play.geforcenow.com/"},
             {"User-Agent", kDeviceUserAgent}});
        if (response.status != 200)
            return Result<PlayerProfile>::failure({"gfn.user_info", "GeForce NOW account profile could not be loaded"});
        const Json user = parse_json(response.body, "User info");
        PlayerProfile profile;
        profile.gamertag = string_field(user, "preferred_username");
        if (profile.gamertag.empty()) profile.gamertag = "GeForce NOW user";
        profile.display_name = profile.gamertag;
        profile.picture_url = string_field(user, "picture");
        return profile;
    } catch (...) {
        return Result<PlayerProfile>::failure({"gfn.user_info", "GeForce NOW account profile could not be loaded"});
    }
}

Result<PlayerProfile> GfnAuthClient::profile() {
    auto restored = load_or_refresh();
    if (!restored) return Result<PlayerProfile>::failure(restored.error());
    State state;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state = state_;
    }
    auto result = fetch_profile(state);
    if (result) {
        state.display_name = result->display_name;
        state.picture_url = result->picture_url;
        (void)persist_state(state);
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_ = state;
    }
    return result;
}

void GfnAuthClient::sign_out() {
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state_ = {};
    }
    (void)storage_.remove(kStateKey);
}

void GfnAuthClient::reload_session() {
    std::lock_guard<std::mutex> lock(state_mutex_);
    state_ = {};
}

std::vector<ports::CloudCredential> GfnAuthClient::cloud_credentials() {
    auto restored = load_or_refresh();
    if (!restored) return {};
    State state;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        state = state_;
    }
    ports::CloudCredential credential;
    credential.offering = CatalogOffering::GamePass;
    credential.token = state.id_token;
    credential.base_uri = state.streaming_service_url;
    credential.expires = state.expires_at;
    if (credential.token.empty()) return {};
    return {credential};
}

ports::CloudCredential GfnAuthClient::cloud_credential() {
    auto credentials = cloud_credentials();
    return credentials.empty() ? ports::CloudCredential{} : credentials.front();
}

ports::XhomeCredential GfnAuthClient::xhome_credential() { return {}; }
std::string GfnAuthClient::transfer_token() { return {}; }

Result<void> GfnAuthClient::restart_console(const ConsoleId &console_id) {
    (void)console_id;
    return Result<void>::failure(
        {"gfn.console_unsupported", "GeForce NOW does not support console remote play"});
}

}  // namespace xs::gfn
