// Host tests for Auth external JSON parsing and profile recovery. Uses a deterministic fake
// HTTP transport so no network, curl or libdatachannel is required.
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "adapters/fake/fake_ports.hpp"
#include "adapters/protocol/xbox/auth.hpp"
#include "adapters/storage/file/scoped_storage.hpp"
#include "adapters/protocol/xbox/http.hpp"
#include "adapters/protocol/xbox/xbox_protocol.hpp"

using namespace xs;

static int g_fail = 0, g_checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        g_checks++;                                                              \
        if (!(cond)) {                                                           \
            g_fail++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                           \
    do {                                                                         \
        g_checks++;                                                              \
        auto _a = (a);                                                           \
        auto _b = (b);                                                           \
        if (!(_a == _b)) {                                                       \
            g_fail++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); \
        }                                                                        \
    } while (0)

namespace {

struct FakeHttp {
    std::string profile_body =
        R"({"profileUsers":[{"settings":[
            {"id":"ModernGamertag","value":"Modern"},
            {"id":"ModernGamertagSuffix","value":"1234"},
            {"id":"Gamertag","value":"OldTag"},
            {"id":"GameDisplayName","value":"Display"},
            {"id":"GameDisplayPicRaw","value":"https://img"}]}]})";
    std::string device_code_body =
        R"({"device_code":"dev","user_code":"ABCD","verification_uri":"https://microsoft.com/link",
            "expires_in":1,"interval":0})";
    long profile_status = 200;
    long xboxlive_xsts_status = 200;
    std::string xboxlive_xsts_error;
    std::string xboxlive_xsts_body =
        R"({"Token":"xbl-token","DisplayClaims":{"xui":[
            {"uhs":"UHS","xid":"2535410551663423","gtg":"Fallback"}]}})";
    bool cloud_denied = false;
    std::string cloud_duration = "14400";
    std::string xhome_duration = "14400";
    std::string xhome_regions =
        R"([{"name":"weu","baseUri":"https://weu.core.gssv-play-prodxhome.xboxlive.com","isDefault":true}])";
    std::vector<std::string> requested_urls;

    Response handle(const std::string &, const std::string &url, const std::string &body) {
        requested_urls.push_back(url);
        const auto ok = [](const std::string &payload) {
            Response r;
            r.status = 200;
            r.body = payload;
            return r;
        };
        if (url.find("login.microsoftonline.com/consumers/oauth2/v2.0/devicecode") != std::string::npos) {
            return ok(device_code_body);
        }
        if (url.find("login.microsoftonline.com/consumers/oauth2/v2.0/token") != std::string::npos) {
            if (body.find("grant_type=refresh_token") != std::string::npos)
                return ok(R"({"access_token":"msa2","refresh_token":"ref2","expires_in":3600})");
            return ok(R"({"access_token":"msa","refresh_token":"ref1","expires_in":3600})");
        }
        if (url == "https://user.auth.xboxlive.com/user/authenticate")
            return ok(R"({"Token":"user-token"})");
        if (url == "https://xsts.auth.xboxlive.com/xsts/authorize") {
            if (body.find("gssv.xboxlive.com") != std::string::npos)
                return ok(R"({"Token":"gssv-token","DisplayClaims":{"xui":[{"uhs":"UHS"}]}})");
            Response r;
            r.status = xboxlive_xsts_status;
            r.body = xboxlive_xsts_body;
            r.error = xboxlive_xsts_error;
            return r;
        }
        if (url == "https://xgpuweb.gssv-play-prod.xboxlive.com/v2/login/user" ||
            url == "https://xgpuwebf2p.gssv-play-prod.xboxlive.com/v2/login/user") {
            if (cloud_denied) {
                Response r;
                r.status = 403;
                r.body = R"({"code":"OfferingAccessDenied"})";
                return r;
            }
            return ok(R"({"gsToken":"cloud-gs","durationInSeconds":)" + cloud_duration +
                      R"(,"offeringSettings":{"regions":[
                          {"name":"weu","baseUri":"https://weu.core.gssv-play-prod.xboxlive.com","isDefault":true}]}})");
        }
        if (url == "https://xhome.gssv-play-prod.xboxlive.com/v2/login/user") {
            return ok(R"({"gsToken":"xhome-gs","durationInSeconds":)" + xhome_duration +
                      R"(,"offeringSettings":{"regions":)" + xhome_regions + "}}");
        }
        if (url.find("profile.xboxlive.com") != std::string::npos) {
            Response r;
            r.status = profile_status;
            r.body = profile_body;
            return r;
        }
        if (url == "https://login.live.com/oauth20_token.srf")
            return ok(R"({"access_token":"lpt"})");
        Response r;
        r.status = 404;
        r.body = "{}";
        return r;
    }
};

FakeHttp g_http;

bool login_auth(Auth &auth, std::string &error, int *expires_out = nullptr) {
    bool code_shown = false;
    try {
        auth.login(
            [&](const std::string &, const std::string &, int expires_in) {
                code_shown = true;
                if (expires_out) *expires_out = expires_in;
            },
            {});
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
    return code_shown;
}

}  // namespace

namespace xs {
json Response::json_body() const {
    if (body.empty()) return nullptr;
    return json::parse(body, nullptr, false);
}
namespace http {
Response request(const std::string &method, const std::string &url, const Headers &,
                 const std::string &body, const RequestOptions &) {
    return g_http.handle(method, url, body);
}
Response post_form(const std::string &url, const std::map<std::string, std::string> &fields,
                   Headers, const RequestOptions &) {
    std::string body;
    for (const auto &[k, v] : fields) {
        if (!body.empty()) body += '&';
        body += k + "=" + v;
    }
    return g_http.handle("POST", url, body);
}
Response post_json(const std::string &url, const json &body, Headers headers, const RequestOptions &options) {
    headers.emplace("Content-Type", "application/json");
    return request("POST", url, headers, body.is_null() ? std::string() : body.dump(), options);
}
Response get(const std::string &url, const Headers &headers, const RequestOptions &options) {
    return request("GET", url, headers, {}, options);
}
}  // namespace http
}  // namespace xs

static void test_valid_profile_and_malformed_settings() {
    g_http = FakeHttp{};
    fake::StoragePort storage;
    Auth auth(storage, "tokens.json");
    std::string error;
    CHECK(login_auth(auth, error));
    CHECK_EQ(error, std::string());
    CHECK(auth.cloud_available());

    PlayerProfile p = auth.profile();
    CHECK_EQ(p.gamertag, std::string("Modern#1234"));
    CHECK_EQ(p.display_name, std::string("Display"));
    CHECK_EQ(p.picture_url, std::string("https://img"));

    XboxAuthClient client(auth);
    // Null/number/object setting values used to throw nlohmann type_error and turn into the
    // generic profile.failed fallback ("Couldn't load your profile. Check your connection...").
    g_http.profile_body =
        R"({"profileUsers":[{"settings":[
            {"id":"ModernGamertag","value":null},
            {"id":"ModernGamertagSuffix","value":1234},
            {"id":"Gamertag","value":"FallbackGamertag"},
            {"id":"GameDisplayName","value":null},
            {"id":"GameDisplayPicRaw","value":{"nested":1}}]}]})";
    auto result = client.profile();
    CHECK(result.ok());
    if (result) {
        CHECK_EQ(result->gamertag, std::string("FallbackGamertag"));
        CHECK_EQ(result->display_name, std::string("FallbackGamertag"));
        CHECK(result->picture_url.empty());
    }

    // Malformed profileUsers / settings containers must not kill profile loading either.
    const char *malformed_profiles[] = {
        R"({"profileUsers":{}})",
        R"({"profileUsers":"bad"})",
        R"({"profileUsers":[{"settings":{"id":"x"}}]})",
        R"({"profileUsers":[]})",
        "null",
    };
    for (const char *body : malformed_profiles) {
        g_http.profile_body = body;
        auto partial = client.profile();
        CHECK(partial.ok());
        if (partial) CHECK_EQ(partial->gamertag, std::string("Fallback"));
    }
}

static void test_malformed_xsts_does_not_fail_profile() {
    g_http = FakeHttp{};
    fake::StoragePort storage;
    Auth auth(storage, "tokens.json");
    std::string error;
    CHECK(login_auth(auth, error));

    XboxAuthClient client(auth);
    // HTTP 200 with non-object / malformed DisplayClaims used to throw type_error from
    // xj["DisplayClaims"]["xui"][0].value(...) and surface as profile.failed.
    const char *malformed_xsts[] = {
        "null",
        R"({"Token":"xbl-token","DisplayClaims":{"xui":"bad"}})",
        R"({"Token":123,"DisplayClaims":[]})",
        R"({"DisplayClaims":{"xui":[]}})",
    };
    for (const char *body : malformed_xsts) {
        g_http.xboxlive_xsts_body = body;
        auto result = client.profile();
        CHECK(result.ok());
    }

    // A real XSTS account error stays classified instead of being swallowed.
    g_http.xboxlive_xsts_status = 401;
    g_http.xboxlive_xsts_body = R"({"XErr":2148916233})";
    auto denied = client.profile();
    CHECK(!denied.ok());
    CHECK_EQ(denied.error().code, std::string("no_xbox_profile"));
    CHECK(denied.error().message_key.find("Xbox profile") != std::string::npos);

    // Status 0 XSTS transport errors keep their sanitized Tizen transport tag without leaking URLs.
    g_http.xboxlive_xsts_status = 0;
    g_http.xboxlive_xsts_body.clear();
    g_http.xboxlive_xsts_error =
        "[tizen:sock=0 via=fetch->xhr] Failed to fetch https://xsts.auth.xboxlive.com/xsts/authorize?token=secret123";
    auto net_err = client.profile();
    CHECK(!net_err.ok());
    CHECK_EQ(net_err.error().code, std::string("network"));
    CHECK(net_err.error().message_key.find("Couldn't reach Xbox Live.") != std::string::npos);
    CHECK(net_err.error().message_key.find("[tizen:sock=0 via=fetch->xhr] Failed to fetch [redacted]") !=
          std::string::npos);
    CHECK(net_err.error().message_key.find("xboxlive") == std::string::npos);
    CHECK(net_err.error().message_key.find("secret123") == std::string::npos);
}

static void test_nonfinite_and_huge_device_code_numbers() {
    struct ExpiresCase {
        const char *json_value;
        int expected;
    };
    const ExpiresCase cases[] = {
        {R"("nan")", 900},    {R"("inf")", 900},    {R"("-inf")", 900},
        {R"("1e999")", 900},  {R"("1e300")", 86400}, {R"(1e300)", 86400},
        {R"("-5")", 1},
    };
    for (const auto &c : cases) {
        g_http = FakeHttp{};
        g_http.device_code_body =
            std::string(R"({"device_code":"dev","user_code":"ABCD","verification_uri":"https://microsoft.com/link","expires_in":)") +
            c.json_value + R"(,"interval":0})";
        fake::StoragePort storage;
        Auth auth(storage, "tokens.json");
        std::string error;
        int seen = -1;
        CHECK(login_auth(auth, error, &seen));
        CHECK_EQ(seen, c.expected);
    }

    const char *intervals[] = {R"("nan")", R"("inf")", R"("1e300")", R"(1e300)"};
    for (const char *interval : intervals) {
        g_http = FakeHttp{};
        g_http.device_code_body =
            std::string(R"({"device_code":"dev","user_code":"ABCD","verification_uri":"https://microsoft.com/link","expires_in":60,"interval":)") +
            interval + "}";
        fake::StoragePort storage;
        Auth auth(storage, "tokens.json");
        int seen = -1;
        bool cancelled = false;
        try {
            auth.login(
                [&](const std::string &, const std::string &, int expires_in) { seen = expires_in; },
                []() { return true; });
        } catch (const Auth::Cancelled &) {
            cancelled = true;
        }
        CHECK(cancelled);
        CHECK_EQ(seen, 60);
    }
}

static void test_remote_play_only_login_with_numeric_string_duration() {
    g_http = FakeHttp{};
    g_http.cloud_denied = true;
    // The xHome login reply carries durationInSeconds as a numeric string; value<int>() used to
    // throw type_error and fail the Remote Play-only login (then startup showed the profile
    // fallback on every launch).
    g_http.xhome_duration = R"("14400")";
    fake::StoragePort storage;
    Auth auth(storage, "tokens.json");
    std::string error;
    CHECK(login_auth(auth, error));
    CHECK_EQ(error, std::string());
    CHECK(!auth.cloud_available());
    CHECK(auth.cloud_region_unavailable());

    XboxAuthClient client(auth);
    auto session = client.sign_in({}, {});
    CHECK(session.ok());
    auto profile = client.profile();
    CHECK(profile.ok());
    if (profile) CHECK_EQ(profile->gamertag, std::string("Modern#1234"));

    // The same tolerance applies to cloud offering duration and malformed saved tokens.
    const std::string saved = storage.files["tokens.json"];
    CHECK(saved.find("\"refresh_token\": \"ref1\"") != std::string::npos);
    storage.files["tokens.json"] = R"({"msa":{"refresh_token":123},"xhome":{"expires":"bad"}})";
    Auth malformed(storage, "tokens.json");
    CHECK(!malformed.has_refresh_token());
}

static void test_auth_reload_switches_scoped_accounts() {
    fake::StoragePort root;
    storage::ScopedStoragePort scoped(root, "alice");
    root.save("accounts/alice/tokens.json",
              R"({"msa":{"refresh_token":"alice-refresh"},"cloud":{"tokens":[{"offering":"xgpuweb","gsToken":"alice-gs","baseUri":"https://weu.example","region":"weu","expires":9999999999}]},"regions":["weu"]})");
    root.save("accounts/bob/tokens.json",
              R"({"msa":{"refresh_token":"bob-refresh"},"cloud":{"tokens":[{"offering":"xgpuweb","gsToken":"bob-gs","baseUri":"https://eus.example","region":"eus","expires":9999999999}]},"regions":["eus"]})");

    Auth auth(scoped, "tokens.json");
    CHECK(auth.has_refresh_token());
    CHECK_EQ(auth.selected_cloud_region(), std::string("weu"));

    // Switch scope to Bob and reload: in-memory tokens and regions must switch with zero leakage.
    scoped.set_account_id("bob");
    auth.reload();
    CHECK(auth.has_refresh_token());
    CHECK_EQ(auth.selected_cloud_region(), std::string("eus"));

    // Switch to an empty slot: has_refresh_token() becomes false cleanly without touching Alice or Bob.
    scoped.set_account_id("empty-slot");
    auth.reload();
    CHECK(!auth.has_refresh_token());
    CHECK(auth.cloud_regions().empty());

    // Switch back to Alice: Alice's tokens are still intact.
    scoped.set_account_id("alice");
    auth.reload();
    CHECK(auth.has_refresh_token());
    CHECK_EQ(auth.selected_cloud_region(), std::string("weu"));
}

int main() {
    test_valid_profile_and_malformed_settings();
    test_malformed_xsts_does_not_fail_profile();
    test_nonfinite_and_huge_device_code_numbers();
    test_remote_play_only_login_with_numeric_string_duration();
    test_auth_reload_switches_scoped_accounts();
    printf("auth: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
