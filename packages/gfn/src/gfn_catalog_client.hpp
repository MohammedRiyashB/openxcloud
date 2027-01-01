// GeForce NOW catalog adapter over NVIDIA's browse/library GraphQL API.
#pragma once

#include <string>
#include <vector>

#include "ports/catalog_port.hpp"
#include "ports/http_port.hpp"
#include "ports/session_auth_port.hpp"
#include "ports/storage_port.hpp"

namespace xs::gfn {

class GfnCatalogClient final : public ports::CatalogPort {
public:
    GfnCatalogClient(ports::HttpPort &http, ports::SessionAuthPort &auth,
                     ports::StoragePort &storage);

    Result<std::vector<Game>> list_games(CatalogOffering offering) override;
    Result<RecentlyPlayed> recently_played(int max) override;
    Result<std::vector<Console>> list_consoles() override;
    Result<std::string> wait_text(const GameId &game_id) override;

public:
    struct CatalogItem {
        Game game;
        std::string last_played;
        std::string tile_url;
        std::string hero_url;
    };

private:
    Result<std::vector<CatalogItem>> fetch_catalog(bool library_only, bool recent_first);
    Result<std::string> resolve_vpc_id(const ports::CloudCredential &credential);
    ports::HttpHeaders graph_headers(const ports::CloudCredential &credential) const;
    void save_launch_mapping(const CatalogItem &item);

    ports::HttpPort &http_;
    ports::SessionAuthPort &auth_;
    ports::StoragePort &storage_;
};

}  // namespace xs::gfn
