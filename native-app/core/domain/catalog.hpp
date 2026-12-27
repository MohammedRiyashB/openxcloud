// Catalog scope, multi-select filter facets and query vocabulary.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "domain/game.hpp"

namespace xs {

enum class CatalogOffering { GamePass = 0, OwnedAndFree = 1 };

enum class LibrarySort : uint8_t {
    Default = 0,
    Alphabetical = 1,
    RecentlyAdded = 2,
    FavoritesFirst = 3,
};

inline constexpr int kLibrarySortCount = 4;

inline LibrarySort clamp_library_sort(int value) {
    if (value < 0 || value >= kLibrarySortCount) return LibrarySort::Default;
    return static_cast<LibrarySort>(value);
}

inline LibrarySort next_library_sort(LibrarySort sort) {
    const int idx = static_cast<int>(clamp_library_sort(static_cast<int>(sort)));
    return static_cast<LibrarySort>((idx + 1) % kLibrarySortCount);
}

using CatalogFilterMask = uint32_t;
namespace catalog_filter {
inline constexpr CatalogFilterMask kRecent = 1u << 0;
inline constexpr CatalogFilterMask kGamePass = 1u << 1;
inline constexpr CatalogFilterMask kCloudPlayable = 1u << 2;
inline constexpr CatalogFilterMask kFreeToPlay = 1u << 3;
inline constexpr CatalogFilterMask kOwned = 1u << 4;
inline constexpr CatalogFilterMask kFavorites = 1u << 5;
inline constexpr CatalogFilterMask kAll = 0u;
}  // namespace catalog_filter

struct CatalogQuery {
    std::string text;
    CatalogFilterMask filters = catalog_filter::kAll;
    bool favorites_only = false;
    LibrarySort sort = LibrarySort::Default;
};

struct GameCatalog {
    std::vector<Game> games;
};

}  // namespace xs
