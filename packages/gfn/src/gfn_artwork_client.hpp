// GeForce NOW artwork adapter. Uses image URLs supplied by NVIDIA's GFN catalog.
#pragma once

#include <utility>

#include "ports/artwork_port.hpp"
#include "ports/http_port.hpp"
#include "ports/storage_port.hpp"

namespace xs::gfn {

class GfnArtworkClient final : public ports::ArtworkPort {
public:
    GfnArtworkClient(ports::HttpPort &http, ports::StoragePort &storage)
        : http_(http), storage_(storage) {}

    void set_cancel_check(CancelCheck cancelled) override {
        cancelled_ = std::move(cancelled);
    }
    Result<std::vector<ports::ArtworkMeta>> fetch_meta(const std::vector<ProductId> &ids) override;
    Result<ports::ImageBytes> fetch_image(const std::string &key, const std::string &url) override;

private:
    ports::HttpPort &http_;
    ports::StoragePort &storage_;
    CancelCheck cancelled_;
};

}  // namespace xs::gfn
