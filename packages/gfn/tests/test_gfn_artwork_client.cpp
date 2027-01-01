#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfn_artwork_client.hpp"

using namespace xs;
using namespace xs::gfn;
namespace {
int checks=0, failures=0;
#define CHECK(c) do { ++checks; if (!(c)) { std::fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); ++failures; } } while(false)

class FakeStorage final : public ports::StoragePort {
public:
    std::map<std::string,std::string> values;
    Result<std::optional<std::string>> load(const std::string &key) override {
        auto it=values.find(key);
        if(it==values.end()) return std::optional<std::string>{};
        return std::optional<std::string>{it->second};
    }
    Result<void> save(const std::string &key,const std::string &value) override {
        values[key]=value; return {};
    }
    Result<void> remove(const std::string &key) override { values.erase(key); return {}; }
    std::string cache_path(const std::string &) override { return {}; }
};
class FakeHttp final : public ports::HttpPort {
public:
    std::vector<ports::HttpRequest> requests;
    Result<ports::HttpResponse> send(const ports::HttpRequest &request) override {
        requests.push_back(request);
        return ports::HttpResponse{200,"image-bytes",{}};
    }
};
void test_catalog_artwork_metadata_and_download() {
    FakeHttp http;
    FakeStorage storage;
    storage.values["gfn.artwork.tile.cms-1"]="https://img.example/tile.jpg";
    storage.values["gfn.artwork.hero.cms-1"]="https://img.example/hero.jpg";
    GfnArtworkClient client(http,storage);
    auto meta=client.fetch_meta({"cms-1"});
    CHECK(meta.ok());
    CHECK(meta->size()==1);
    if(meta && !meta->empty()) {
        CHECK(meta->front().id=="cms-1");
        CHECK(meta->front().tile_url=="https://img.example/tile.jpg");
        CHECK(meta->front().hero_url=="https://img.example/hero.jpg");
    }
    auto image=client.fetch_image("cms-1","https://img.example/tile.jpg");
    CHECK(image.ok() && image->ok && image->bytes=="image-bytes");
    CHECK(http.requests.size()==1);
    CHECK(http.requests.front().url=="https://img.example/tile.jpg");
}
}
int main() {
    test_catalog_artwork_metadata_and_download();
    std::fprintf(stderr,"GFN artwork: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
