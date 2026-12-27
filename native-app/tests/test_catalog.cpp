// Host tests for XboxCatalogClient::home_catalog() partial-offering survival.
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "adapters/protocol/xbox/catalog.hpp"
#include "adapters/protocol/xbox/http.hpp"
#include "core/application/catalog_use_case.hpp"

using namespace xs;

namespace xs::http {
namespace {
thread_local std::function<bool()> g_cancel_check;
}
CancelScope::CancelScope(std::function<bool()> cancelled)
    : previous_(std::move(g_cancel_check)) {
    g_cancel_check = std::move(cancelled);
}
CancelScope::~CancelScope() { g_cancel_check = std::move(previous_); }
std::function<bool()> current_cancel_check() { return g_cancel_check; }
}  // namespace xs::http

static int g_fail = 0, g_checks = 0;

#define CHECK(cond)                                                                          \
    do {                                                                                     \
        g_checks++;                                                                          \
        if (!(cond)) {                                                                       \
            g_fail++;                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                  \
        }                                                                                    \
    } while (0)

#define CHECK_EQ(a, b)                                                                        \
    do {                                                                                      \
        g_checks++;                                                                           \
        auto _a = (a);                                                                        \
        auto _b = (b);                                                                        \
        if (!(_a == _b)) {                                                                    \
            g_fail++;                                                                         \
            fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b);            \
        }                                                                                     \
    } while (0)

namespace {

class StubAuth : public ports::SessionAuthPort {
public:
    std::vector<ports::CloudCredential> creds;
    std::vector<ports::CloudCredential> cloud_credentials() override { return creds; }
    ports::CloudCredential cloud_credential() override { return creds.front(); }
    ports::XhomeCredential xhome_credential() override { return {}; }
    std::string transfer_token() override { return {}; }
};

class StubHttp : public ports::HttpPort {
public:
    std::function<Result<ports::HttpResponse>(const ports::HttpRequest &)> handler;
    Result<ports::HttpResponse> send(const ports::HttpRequest &request) override {
        return handler(request);
    }
};

}  // namespace

static void test_home_catalog_survives_game_pass_failure() {
    StubAuth auth;
    auth.creds = {
        {CatalogOffering::GamePass, "tok-gp", "https://gp.test", "us", 9999999999.0},
        {CatalogOffering::OwnedAndFree, "tok-f2p", "https://f2p.test", "us", 9999999999.0},
    };
    StubHttp http;
    http.handler = [](const ports::HttpRequest &req) -> Result<ports::HttpResponse> {
        ports::HttpResponse r;
        if (req.url == "https://gp.test/v2/titles") {
            r.status = 403;
            r.body = R"({"error":"denied"})";
            return r;
        }
        if (req.url == "https://f2p.test/v2/titles") {
            r.status = 200;
            r.body = R"({"results":[
                {"titleId":"FORTNITE","details":{"name":"Fortnite","userPrograms":["F2P"]}},
                {"titleId":"BYOGGAME","details":{"name":"My Owned Game","userPrograms":["BYOG"]}}
            ]})";
            return r;
        }
        if (req.url.find("/v2/titles/mru") != std::string::npos) {
            r.status = 200;
            r.body = R"({"results":[{"titleId":"FORTNITE"}]})";
            return r;
        }
        r.status = 404;
        return r;
    };

    XboxCatalogClient client(http, auth);
    auto data = client.home_catalog(10);
    CHECK(!data.game_pass_ok);
    CHECK(data.owned_and_free_ok);
    CHECK_EQ(data.owned_and_free.size(), 2u);
    CHECK_EQ(data.recent.size(), 1u);
    CHECK_EQ(data.recent[0].game_id, std::string("FORTNITE"));

    application::CatalogUseCase use_case(client);
    auto loaded = use_case.load_home(10);
    CHECK(loaded.ok());
    CHECK_EQ(loaded->size(), 2u);
    bool saw_f2p = false, saw_owned = false;
    for (const auto &g : *loaded) {
        if (g.id == "FORTNITE") {
            saw_f2p = true;
            CHECK(g.entitlement.free_to_play);
            CHECK(g.cloud_playable);
            CHECK(g.recent);
        }
        if (g.id == "BYOGGAME") {
            saw_owned = true;
            CHECK(g.entitlement.owned);
            CHECK(g.cloud_playable);
            CHECK(!g.recent);
        }
    }
    CHECK(saw_f2p);
    CHECK(saw_owned);
}

static void test_home_catalog_fails_when_both_offerings_fail() {
    StubAuth auth;
    auth.creds = {
        {CatalogOffering::GamePass, "tok-gp", "https://gp.test", "us", 9999999999.0},
        {CatalogOffering::OwnedAndFree, "tok-f2p", "https://f2p.test", "us", 9999999999.0},
    };
    StubHttp http;
    http.handler = [](const ports::HttpRequest &) -> Result<ports::HttpResponse> {
        ports::HttpResponse r;
        r.status = 500;
        r.body = "server error";
        return r;
    };
    XboxCatalogClient client(http, auth);
    auto data = client.home_catalog(10);
    CHECK(!data.game_pass_ok);
    CHECK(!data.owned_and_free_ok);
    application::CatalogUseCase use_case(client);
    auto loaded = use_case.load_home(10);
    CHECK(!loaded.ok());
}

int main() {
    test_home_catalog_survives_game_pass_failure();
    test_home_catalog_fails_when_both_offerings_fail();
    printf("catalog: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
