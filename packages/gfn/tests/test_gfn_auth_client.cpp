// Host tests for GFN device-code sign-in, profile mapping and persisted-session restoration.
#include <cstdio>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "gfn_auth_client.hpp"

using namespace xs;
using namespace xs::gfn;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(condition) do { ++checks; if (!(condition)) {     ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (false)

class FakeHttp final : public ports::HttpPort {
public:
    std::deque<ports::HttpResponse> replies;
    std::vector<ports::HttpRequest> requests;
    Result<ports::HttpResponse> send(const ports::HttpRequest &request) override {
        requests.push_back(request);
        if (replies.empty()) return Result<ports::HttpResponse>::failure({"test.no_reply", "No response"});
        auto response = replies.front();
        replies.pop_front();
        return response;
    }
};

class FakeStorage final : public ports::StoragePort {
public:
    std::map<std::string, std::string> values;
    Result<std::optional<std::string>> load(const std::string &key) override {
        const auto it = values.find(key);
        if (it == values.end()) return std::optional<std::string>{};
        return std::optional<std::string>{it->second};
    }
    Result<void> save(const std::string &key, const std::string &value) override {
        values[key] = value;
        return {};
    }
    Result<void> remove(const std::string &key) override {
        values.erase(key);
        return {};
    }
    std::string cache_path(const std::string &) override { return {}; }
};

class FakeClock final : public ports::ClockPort {
public:
    int64_t mono = 0;
    double unix_time = 1800000000.0;
    int64_t monotonic_ms() override { return mono; }
    double unix_seconds() override { return unix_time; }
    void sleep_ms(int ms) override { mono += ms; }
};

void test_device_code_login_and_restore() {
    FakeHttp http;
    FakeStorage storage;
    FakeClock clock;
    http.replies.push_back({200,
        R"({"gfnServiceInfo":{"gfnServiceEndpoints":[{"idpId":"idp-test","loginProviderCode":"TEST","streamingServiceUrl":"https://region.example/","loginProviderPriority":1}]}})", {}});
    http.replies.push_back({200,
        R"({"device_code":"device-code","user_code":"ABCD-EFGH","verification_uri":"https://login.example/","verification_uri_complete":"https://login.example/activate?code=ABCD-EFGH","expires_in":300,"interval":1})", {}});
    http.replies.push_back({200,
        R"({"access_token":"access-token","id_token":"signed-id-token","refresh_token":"refresh-token","expires_in":3600})", {}});
    http.replies.push_back({200,
        R"({"sub":"user-123","preferred_username":"Player One","picture":"https://images.example/avatar.png"})", {}});
    http.replies.push_back({200,
        R"({"sub":"user-123","preferred_username":"Player One","picture":"https://images.example/avatar.png"})", {}});

    GfnAuthClient auth(http, storage, clock);
    bool challenge_seen = false;
    auto result = auth.sign_in([&](const SignInRequest &challenge) {
        challenge_seen = true;
        CHECK(challenge.uri == "https://login.example/activate?code=ABCD-EFGH");
        CHECK(challenge.code == "ABCD-EFGH");
        CHECK(challenge.expires_in_seconds == 300);
    }, {});
    CHECK(result.ok());
    CHECK(challenge_seen);
    CHECK(result->account_id == "user-123");
    CHECK(result->token.value == "signed-id-token");
    CHECK(auth.has_session());
    CHECK(http.requests.size() == 4);
    CHECK(http.requests[1].url == "https://login.nvidia.com/device/authorize");
    CHECK(http.requests[1].headers.at("x-device-id").size() == 36);
    CHECK(storage.values.at("gfn.device.id.v1") == http.requests[1].headers.at("x-device-id"));
    CHECK(http.requests[2].body.find("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code") != std::string::npos);
    CHECK(storage.values.find("gfn.account.v1") != storage.values.end());

    auto profile = auth.profile();
    CHECK(profile.ok());
    if (profile) {
        CHECK(profile->gamertag == "Player One");
        CHECK(profile->picture_url == "https://images.example/avatar.png");
    }

    FakeHttp restore_http;
    FakeStorage restore_storage;
    FakeClock restore_clock;
    restore_storage.values = storage.values;
    GfnAuthClient restored(restore_http, restore_storage, restore_clock);
    auto restored_session = restored.restore_session();
    CHECK(restored_session.ok());
    if (restored_session) {
        CHECK(restored_session->account_id == "user-123");
        CHECK(restored_session->token.value == "signed-id-token");
    }
    auto credentials = restored.cloud_credentials();
    CHECK(credentials.size() == 1);
    if (!credentials.empty()) {
        CHECK(credentials[0].token == "signed-id-token");
        CHECK(credentials[0].base_uri == "https://region.example/");
    }
    restored.sign_out();
    CHECK(!restored.has_session());
}

}  // namespace

int main() {
    test_device_code_login_and_restore();
    std::fprintf(stderr, "GFN auth client: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
