// Deterministic tests for GFN GraphQL catalog parsing and launch identity persistence.
#include <cstdio>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfn_catalog_client.hpp"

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

class FakeAuth final : public ports::SessionAuthPort {
public:
    ports::CloudCredential cloud_credential() override {
        ports::CloudCredential credential;
        credential.token = "signed-gfn-jwt";
        credential.base_uri = "https://stream.example/";
        return credential;
    }
    std::vector<ports::CloudCredential> cloud_credentials() override {
        return {cloud_credential()};
    }
    ports::XhomeCredential xhome_credential() override { return {}; }
    std::string transfer_token() override { return {}; }
};

const char *catalog_body() {
    return R"({
      "data":{"apps":{
        "pageInfo":{"hasNextPage":false,"endCursor":"cursor-1","totalCount":1},
        "items":[{
          "id":"cms-777",
          "title":"Example Game",
          "longDescription":"An example GFN game",
          "publisherName":"Example Publisher",
          "images":{"KEY_ART":"https://img.nvidiagrid.net/example.jpg"},
          "gfn":{"playabilityState":"PLAYABLE","minimumMembershipTierLabel":"Free"},
          "variants":[
            {"id":"123456","appStore":"STEAM",
             "gfn":{"status":"AVAILABLE",
               "library":{"status":"IN_LIBRARY","selected":true,"lastPlayedDate":"2026-12-30T10:00:00Z"}}}
          ]
        }]
      }}
    })";
}

void test_catalog_maps_game_and_cms_identity() {
    FakeHttp http;
    FakeStorage storage;
    FakeAuth auth;
    http.replies.push_back({200,
        R"({"requestStatus":{"statusCode":1,"serverId":"GFN-PC"}})", {}});
    http.replies.push_back({200, catalog_body(), {}});

    GfnCatalogClient catalog(http, auth, storage);
    auto games = catalog.list_games(CatalogOffering::GamePass);
    CHECK(games.ok());
    CHECK(games->size() == 1);
    if (games && !games->empty()) {
        const Game &game = games->front();
        CHECK(game.id == "123456");
        CHECK(game.product_id == "cms-777");
        CHECK(game.name == "Example Game");
        CHECK(game.publisher == "Example Publisher");
        CHECK(game.cloud_playable);
        CHECK(game.entitlement.owned);
        CHECK(game.entitlement.free_to_play);
        CHECK(game.artwork == "https://img.nvidiagrid.net/example.jpg;w=272");
    }
    CHECK(storage.values.at("gfn.game.cms.123456") == "cms-777");
    CHECK(storage.values.at("gfn.artwork.tile.cms-777") == "https://img.nvidiagrid.net/example.jpg;w=272");
    CHECK(storage.values.at("gfn.artwork.hero.cms-777") == "https://img.nvidiagrid.net/example.jpg;w=272");
    CHECK(http.requests.size() == 2);
    CHECK(http.requests[1].url == "https://games.geforce.com/graphql");
    CHECK(http.requests[1].headers.at("Authorization") == "GFNJWT signed-gfn-jwt");
    CHECK(http.requests[1].body.find("itemMetadata.relevance:DESC") != std::string::npos);
}

void test_recently_played_and_owned_filter() {
    FakeHttp http;
    FakeStorage storage;
    FakeAuth auth;
    http.replies.push_back({200,
        R"({"requestStatus":{"statusCode":1,"serverId":"GFN-PC"}})", {}});
    http.replies.push_back({200, catalog_body(), {}});
    GfnCatalogClient catalog(http, auth, storage);
    auto games = catalog.list_games(CatalogOffering::OwnedAndFree);
    CHECK(games.ok());
    CHECK(games->size() == 1);
    CHECK(http.requests[1].body.find("NOT_OWNED") != std::string::npos);

    FakeHttp recent_http;
    recent_http.replies.push_back({200,
        R"({"requestStatus":{"statusCode":1,"serverId":"GFN-PC"}})", {}});
    recent_http.replies.push_back({200, catalog_body(), {}});
    GfnCatalogClient recent_catalog(recent_http, auth, storage);
    auto recent = recent_catalog.recently_played(10);
    CHECK(recent.ok());
    CHECK(recent_http.requests[1].body.find("variants.gfn.library.lastPlayedDate:DESC") != std::string::npos);
    CHECK(recent->entries.size() == 1);
    if (recent && !recent->entries.empty()) {
        CHECK(recent->entries[0].game_id == "123456");
        CHECK(recent->entries[0].rank == 0);
    }
}

}  // namespace

int main() {
    test_catalog_maps_game_and_cms_identity();
    test_recently_played_and_owned_filter();
    std::fprintf(stderr, "GFN catalog client: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
