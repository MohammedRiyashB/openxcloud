#include "gfn_artwork_client.hpp"

#include <utility>

namespace xs::gfn {

Result<std::vector<ports::ArtworkMeta>> GfnArtworkClient::fetch_meta(
    const std::vector<ProductId> &ids) {
    std::vector<ports::ArtworkMeta> result;
    result.reserve(ids.size());
    for (const auto &id : ids) {
        if (id.empty()) continue;
        auto tile = storage_.load("gfn.artwork.tile." + id);
        auto hero = storage_.load("gfn.artwork.hero." + id);
        if (!tile && !hero)
            return Result<std::vector<ports::ArtworkMeta>>::failure(
                {"gfn.artwork_storage", "Could not load GeForce NOW artwork metadata"});
        ports::ArtworkMeta meta;
        meta.id = id;
        if (tile && tile->has_value()) meta.tile_url = **tile;
        if (hero && hero->has_value()) meta.hero_url = **hero;
        if (meta.tile_url.empty()) meta.tile_url = meta.hero_url;
        if (meta.hero_url.empty()) meta.hero_url = meta.tile_url;
        if (!meta.tile_url.empty() || !meta.hero_url.empty())
            result.push_back(std::move(meta));
    }
    return result;
}

Result<ports::ImageBytes> GfnArtworkClient::fetch_image(
    const std::string &, const std::string &url) {
    if (url.empty())
        return Result<ports::ImageBytes>::failure(
            {"gfn.artwork_url", "GeForce NOW artwork URL is empty"});
    ports::HttpRequest request;
    request.method = "GET";
    request.url = url;
    request.headers["Accept"] = "image/*";
    request.cancelled = cancelled_;
    auto response = http_.send(request);
    if (!response) return Result<ports::ImageBytes>::failure(response.error());
    ports::ImageBytes image;
    if (response->ok()) image.bytes = response->body;
    image.ok = response->ok() && !response->body.empty();
    return image;
}

}  // namespace xs::gfn
