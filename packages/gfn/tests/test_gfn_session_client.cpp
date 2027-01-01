// Deterministic tests for the GFN CloudMatch session adapter.
#include <cstdio>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfn_session_client.hpp"

using namespace xs;
using namespace xs::gfn;

namespace {

int failures = 0;
int checks = 0;
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
} } while (false)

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
    std::int64_t mono = 123456;
    double unix_time = 1800000000.0;
    std::int64_t monotonic_ms() override { return mono; }
    double unix_seconds() override { return unix_time; }
    void sleep_ms(int ms) override { mono += ms; }
};

class FakeAuth final : public ports::SessionAuthPort {
public:
    ports::CloudCredential cloud_credential() override {
        ports::CloudCredential credential;
        credential.token = "fake-signed-jwt";
        credential.base_uri = "https://stream.example/";
        return credential;
    }
    std::vector<ports::CloudCredential> cloud_credentials() override {
        return {cloud_credential()};
    }
    ports::XhomeCredential xhome_credential() override { return {}; }
    std::string transfer_token() override { return {}; }
};

void test_session_start_poll_stop() {
    FakeHttp http;
    FakeStorage storage;
    FakeClock clock;
    FakeAuth auth;
    http.replies.push_back({200,
        R"({"requestStatus":{"statusCode":1},"session":{"sessionId":"sess_123","status":"queued","queuePosition":4,"connectionInfo":[{"usage":2,"ip":"10.0.0.2","port":5000},{"usage":14,"ip":"signal.example","port":443,"appLevelProtocol":1,"resourcePath":"/nvst/sign_in"}]}})", {}});

    http.replies.push_back({200,
        R"({"requestStatus":{"statusCode":1},"session":{"sessionId":"sess_123","status":"streaming","queuePosition":0}})", {}});
    http.replies.push_back({204, "", {}});

    GfnSessionClient client(http, auth, storage, clock);
    auto started = client.start_cloud("123456");
    CHECK(started.ok());
    if (started) {
        CHECK(started->id == "sess_123");
        CHECK(started->state == SessionState::Queued);
        CHECK(started->queue.position == 4);
        CHECK(started->game_id.has_value());
        CHECK(*started->game_id == "123456");
    }
    auto details = client.session_details("sess_123");
    CHECK(details.ok());
    if (details) {
        CHECK(details->signaling_url == "wss://signal.example:443/nvst/sign_in");
        CHECK(details->media_ip == "10.0.0.2");
        CHECK(details->media_port == 5000);
    }
    CHECK(http.requests.size() == 1);
    if (!http.requests.empty()) {
        CHECK(http.requests[0].method == "POST");
        CHECK(http.requests[0].url.find("v2/session?") != std::string::npos);
        CHECK(http.requests[0].headers.at("Authorization") == "GFNJWT fake-signed-jwt");
        CHECK(http.requests[0].body.find("\"appId\":123456") != std::string::npos);
    }

    auto polled = client.poll_state("sess_123");
    CHECK(polled.ok());
    if (polled) CHECK(polled->state == SessionState::Streaming);

    auto stopped = client.stop("sess_123");
    CHECK(stopped.ok());
    CHECK(http.requests.size() == 3);
    CHECK(http.requests[2].method == "DELETE");
    CHECK(http.requests[2].url == "https://stream.example/v2/session/sess_123");
}


void test_queue_ad_requirement_is_rejected() {
    FakeHttp http;
    FakeStorage storage;
    FakeClock clock;
    FakeAuth auth;
    http.replies.push_back({200,
        R"({"requestStatus":{"statusCode":1},"session":{"sessionId":"sess_ads","status":"queued","sessionAdsRequired":true}})", {}});
    http.replies.push_back({204, "", {}});
    GfnSessionClient client(http, auth, storage, clock);
    auto started = client.start_cloud("123456");
    CHECK(!started);
    if (!started && started.error().code != "gfn.session_ads")
        std::fprintf(stderr, "unexpected GFN ad-gate error key: %s\\n", started.error().code.c_str());
    CHECK(started.error().code == "gfn.session_ads");
    CHECK(http.requests.size() == 2);
    CHECK(http.requests[1].method == "DELETE");
    CHECK(http.requests[1].url == "https://stream.example/v2/session/sess_ads");
}

void test_root_ad_gate_precedes_request_status() {
    FakeHttp http;
    FakeStorage storage;
    FakeClock clock;
    FakeAuth auth;
    http.replies.push_back({200,
        R"({"sessionAdsRequired":true,"requestStatus":{"statusCode":0},"session":{"sessionId":"sess_ads_root","status":"queued"}})", {}});
    http.replies.push_back({204, "", {}});
    GfnSessionClient client(http, auth, storage, clock);
    auto started = client.start_cloud("123456");
    CHECK(!started);
    CHECK(started.error().code == "gfn.session_ads");
    CHECK(http.requests.size() == 2);
    CHECK(http.requests[1].method == "DELETE");
}

void test_invalid_game_or_session_fails_closed() {
    FakeHttp http;
    FakeStorage storage;
    FakeClock clock;
    FakeAuth auth;
    GfnSessionClient client(http, auth, storage, clock);
    auto invalid_game = client.start_cloud("");
    CHECK(!invalid_game);
    auto invalid_session = client.poll_state("../bad");
    CHECK(!invalid_session);
    CHECK(http.requests.empty());
}

}  // namespace

int main() {
    test_session_start_poll_stop();
    test_queue_ad_requirement_is_rejected();
    test_root_ad_gate_precedes_request_status();
    test_invalid_game_or_session_fails_closed();
    std::fprintf(stderr, "GFN session client: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
