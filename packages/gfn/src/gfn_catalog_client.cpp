#include "gfn_catalog_client.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <initializer_list>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace xs::gfn {
namespace {

using Json = nlohmann::json;

constexpr const char *kGraphQlEndpoint = "https://games.geforce.com/graphql";
constexpr const char *kLcarsClientId = "ec7e38d4-03af-4b58-b131-cfb0495903ab";
constexpr const char *kClientVersion = "2.0.80.173";
constexpr const char *kUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/152.0.0.0 Safari/537.36";
constexpr int kPageSize = 60;
constexpr int kMaxPages = 50;
constexpr const char *kBrowseQuery = R"GRAPHQL(
query GetFilterBrowseResults($vpcId: String!, $locale: String!, $sortString: String!, $fetchCount: Int!, $cursor: String!, $filters: AppFilterFields!) {
  apps(vpcId: $vpcId, language: $locale, orderBy: $sortString, first: $fetchCount, after: $cursor, filters: $filters) {
    pageInfo { hasNextPage endCursor totalCount }
    items {
      id title longDescription shortDescription publisherName
      images { KEY_ART GAME_BOX_ART TV_BANNER HERO_IMAGE }
      variants { id appStore gfn { status library { status selected lastPlayedDate lastPlayedAt } } }
      gfn { playabilityState minimumMembershipTierLabel }
    }
  }
})GRAPHQL";

constexpr const char *kOwnedStatuses[] = {"MANUAL", "PLATFORM_SYNC", "IN_LIBRARY"};

Json object_field(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_object() ? *it : Json::object();
}

Json array_field(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_array() ? *it : Json::array();
}

std::string string_field(const Json &value, const char *key) {
    const auto it = value.find(key);
    return it != value.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool bool_field(const Json &value, const char *key) {
    const auto it = value.find(key);
    if (it == value.end()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number_integer()) return it->get<int>() != 0;
    return false;
}

bool numeric_id(const std::string &value) {
    return !value.empty() &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return std::isdigit(ch) != 0;
        });
}

std::string pick_image(const Json &images, std::initializer_list<const char *> preference) {
    for (const char *key : preference) {
        const std::string value = string_field(images, key);
        if (!value.empty()) {
            if (value.find("img.nvidiagrid.net") != std::string::npos)
                return value + ";w=272";
            return value;
        }
    }
    return {};
}


bool owned_status(const std::string &status) {
    for (const char *candidate : kOwnedStatuses)
        if (status == candidate) return true;
    return false;
}

bool playable_state(const std::string &state) {
    std::string normalized = state;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return normalized == "PLAYABLE" || normalized == "AVAILABLE" ||
           normalized == "PLAYABLE_WITH_MEMBERSHIP";
}



GfnCatalogClient::CatalogItem parse_catalog_item(const Json &item) {
    GfnCatalogClient::CatalogItem parsed;
    const std::string catalog_id = string_field(item, "id");
    const std::string title = string_field(item, "title");
    if (catalog_id.empty() || title.empty()) return parsed;

    const Json gfn = object_field(item, "gfn");
    const Json images = object_field(item, "images");
    const Json variants = array_field(item, "variants");
    std::string launch_id;
    bool owned = false;
    std::string selected_store;
    std::string most_recent_date;

    if (variants.is_array()) {
        for (const auto &variant : variants) {
            const std::string variant_id = string_field(variant, "id");
            const std::string store = string_field(variant, "appStore");
            const Json variant_gfn = object_field(variant, "gfn");
            const Json library = object_field(variant_gfn, "library");
            const std::string status = string_field(library, "status");
            owned = owned || owned_status(status);
            std::string variant_date = string_field(library, "lastPlayedDate");
            if (variant_date.empty()) variant_date = string_field(library, "lastPlayedAt");
            if (variant_date.empty()) variant_date = string_field(library, "lastPlayed");
            if (variant_date > most_recent_date) most_recent_date = variant_date;
            if (bool_field(library, "selected") && numeric_id(variant_id)) {
                launch_id = variant_id;
                selected_store = store;
            } else if (launch_id.empty() && numeric_id(variant_id)) {
                launch_id = variant_id;
                selected_store = store;
            }
        }
    }
    if (launch_id.empty() && numeric_id(catalog_id)) launch_id = catalog_id;
    if (launch_id.empty()) return parsed;

    parsed.game.id = launch_id;
    parsed.game.product_id = catalog_id;
    parsed.game.name = title;
    parsed.game.publisher = string_field(item, "publisherName");
    parsed.game.description = string_field(item, "longDescription");
    if (parsed.game.description.empty())
        parsed.game.description = string_field(item, "shortDescription");
    parsed.tile_url = pick_image(images, {"GAME_BOX_ART", "KEY_ART", "TV_BANNER", "HERO_IMAGE"});
    parsed.hero_url = pick_image(images, {"HERO_IMAGE", "TV_BANNER", "KEY_ART", "GAME_BOX_ART"});
    parsed.game.artwork = parsed.tile_url;
    parsed.game.entitlement.owned = owned;
    const std::string tier = string_field(gfn, "minimumMembershipTierLabel");
    parsed.game.entitlement.free_to_play =
        tier == "Free" || tier == "free" || tier == "FREE";
    parsed.game.cloud_playable = playable_state(string_field(gfn, "playabilityState"));
    parsed.game.meta_loaded = true;
    parsed.game.programs.push_back("GEFORCE_NOW");
    if (!selected_store.empty()) parsed.game.programs.push_back(selected_store);
    parsed.last_played = most_recent_date;
    return parsed;
}

std::string normalized_base(std::string value) {
    if (value.compare(0, 8, "https://") != 0 ||
        value.find_first_of("\r\n\\?#") != std::string::npos)
        return {};
    const size_t authority_end = value.find_first_of("/:?#", 8);
    if (value.substr(8, authority_end == std::string::npos
                           ? std::string::npos : authority_end - 8).empty())
        return {};
    while (value.size() > 8 && value.back() == '/') value.pop_back();
    return value + "/";
}

}  // namespace

GfnCatalogClient::GfnCatalogClient(ports::HttpPort &http, ports::SessionAuthPort &auth,
                                   ports::StoragePort &storage)
    : http_(http), auth_(auth), storage_(storage) {}

ports::HttpHeaders GfnCatalogClient::graph_headers(
    const ports::CloudCredential &credential) const {
    return {
        {"Accept", "application/json, text/plain, */*"},
        {"Authorization", "GFNJWT " + credential.token},
        {"Content-Type", "application/json"},
        {"Origin", "https://play.geforcenow.com"},
        {"Referer", "https://play.geforcenow.com/"},
        {"User-Agent", kUserAgent},
        {"nv-client-id", kLcarsClientId},
        {"nv-client-type", "NATIVE"},
        {"nv-client-version", kClientVersion},
        {"nv-client-streamer", "NVIDIA-CLASSIC"},
        {"nv-device-os", "WINDOWS"},
        {"nv-device-type", "DESKTOP"},
        {"nv-device-make", "UNKNOWN"},
        {"nv-device-model", "UNKNOWN"},
        {"nv-browser-type", "CHROME"}
    };
}

Result<std::string> GfnCatalogClient::resolve_vpc_id(
    const ports::CloudCredential &credential) {
    const std::string base = normalized_base(credential.base_uri);
    if (base.empty()) return std::string("GFN-PC");
    ports::HttpRequest request;
    request.method = "GET";
    request.url = base + "v2/serverInfo";
    request.headers = graph_headers(credential);
    auto response = http_.send(request);
    if (!response || !response->ok()) return std::string("GFN-PC");
    try {
        const Json root = Json::parse(response->body);
        const Json status = root.value("requestStatus", Json::object());
        const std::string server_id = string_field(status, "serverId");
        return server_id.empty() ? std::string("GFN-PC") : server_id;
    } catch (...) {
        return std::string("GFN-PC");
    }
}

void GfnCatalogClient::save_launch_mapping(const CatalogItem &item) {
    const Game &game = item.game;
    if (game.id.empty() || game.product_id.empty()) return;
    // CloudMatch needs both the numeric launch variant and the CMS identity.
    (void)storage_.save("gfn.game.cms." + game.id, game.product_id);
    if (!item.tile_url.empty())
        (void)storage_.save("gfn.artwork.tile." + game.product_id, item.tile_url);
    if (!item.hero_url.empty())
        (void)storage_.save("gfn.artwork.hero." + game.product_id, item.hero_url);
}

Result<std::vector<GfnCatalogClient::CatalogItem>> GfnCatalogClient::fetch_catalog(
    bool library_only, bool recent_first) {
    const ports::CloudCredential credential = auth_.cloud_credential();
    if (credential.token.empty())
        return Result<std::vector<CatalogItem>>::failure(
            {"gfn.not_signed_in", "Sign in to GeForce NOW to load the game catalog"});

    auto vpc_result = resolve_vpc_id(credential);
    if (!vpc_result)
        return Result<std::vector<CatalogItem>>::failure(vpc_result.error());
    const std::string vpc_id = *vpc_result;

    std::vector<CatalogItem> games;
    std::string cursor;
    for (int page_index = 0; page_index < kMaxPages; ++page_index) {
        Json variables = {
            {"vpcId", vpc_id},
            {"locale", "en_US"},
            {"sortString", recent_first
                ? "variants.gfn.library.lastPlayedDate:DESC,computedValues.libraryAddedDate:DESC,sortName:ASC"
                : "itemMetadata.relevance:DESC,sortName:ASC"},
            {"fetchCount", kPageSize},
            {"cursor", cursor},
            {"filters", library_only
                ? Json{{"variants", {{"gfn", {{"library", {{"status", {{"notEquals", "NOT_OWNED"}}}}}}}}}}
                : Json::object()}
        };
        Json body = {
            {"query", kBrowseQuery},
            {"variables", std::move(variables)}
        };
        ports::HttpRequest request;
        request.method = "POST";
        request.url = kGraphQlEndpoint;
        request.headers = graph_headers(credential);
        request.body = body.dump();
        auto response = http_.send(request);
        if (!response)
            return Result<std::vector<CatalogItem>>::failure(response.error());
        if (!response->ok())
            return Result<std::vector<CatalogItem>>::failure(
                {"gfn.catalog_http", "GeForce NOW catalog request failed"});
        try {
            const Json root = Json::parse(response->body);
            if (root.contains("errors") && root["errors"].is_array() &&
                !root["errors"].empty())
                return Result<std::vector<CatalogItem>>::failure(
                    {"gfn.catalog_graphql", "GeForce NOW catalog returned an error"});
            const Json data = object_field(root, "data");
            const Json apps = object_field(data, "apps");
            const Json items = array_field(apps, "items");
            if (!items.is_array())
                return Result<std::vector<CatalogItem>>::failure(
                    {"gfn.catalog_shape", "GeForce NOW catalog response was invalid"});
            for (const auto &item : items) {
                CatalogItem parsed = parse_catalog_item(item);
                if (parsed.game.id.empty()) continue;
                save_launch_mapping(parsed);
                games.push_back(std::move(parsed));
            }

            const Json page_info = object_field(apps, "pageInfo");
            if (!bool_field(page_info, "hasNextPage")) break;
            const std::string next_cursor = string_field(page_info, "endCursor");
            if (next_cursor.empty() || next_cursor == cursor)
                return Result<std::vector<CatalogItem>>::failure(
                    {"gfn.catalog_cursor", "GeForce NOW catalog pagination did not advance"});
            cursor = next_cursor;
            if (page_index + 1 == kMaxPages)
                return Result<std::vector<CatalogItem>>::failure(
                    {"gfn.catalog_limit", "GeForce NOW catalog exceeded the page limit"});
        } catch (...) {
            return Result<std::vector<CatalogItem>>::failure(
                {"gfn.catalog_json", "GeForce NOW catalog response could not be parsed"});
        }
    }

    return games;
}

Result<std::vector<Game>> GfnCatalogClient::list_games(CatalogOffering offering) {
    auto fetched = fetch_catalog(offering == CatalogOffering::OwnedAndFree, false);
    if (!fetched) return Result<std::vector<Game>>::failure(fetched.error());
    std::vector<Game> games;
    games.reserve(fetched->size());
    for (auto &item : *fetched) {
        if (offering == CatalogOffering::OwnedAndFree && !item.game.entitlement.owned && !item.game.entitlement.free_to_play)
            continue;
        games.push_back(std::move(item.game));
    }
    return games;
}

Result<RecentlyPlayed> GfnCatalogClient::recently_played(int max) {
    if (max <= 0) return RecentlyPlayed{};
    auto fetched = fetch_catalog(true, true);
    if (!fetched) return Result<RecentlyPlayed>::failure(fetched.error());
    RecentlyPlayed result;
    for (const auto &item : *fetched) {
        if (item.last_played.empty()) continue;
        RecentlyPlayedEntry entry;
        entry.game_id = item.game.id;
        entry.rank = static_cast<int>(result.entries.size());
        entry.last_played_epoch = 0;
        result.entries.push_back(std::move(entry));
        if (static_cast<int>(result.entries.size()) >= max) break;
    }
    return result;
}

Result<std::vector<Console>> GfnCatalogClient::list_consoles() {
    return std::vector<Console>{};
}

Result<std::string> GfnCatalogClient::wait_text(const GameId &game_id) {
    (void)game_id;
    return std::string();
}

}  // namespace xs::gfn
