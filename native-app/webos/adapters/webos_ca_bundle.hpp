// Selects the CA bundle used for TLS: the IPK's bundled Mozilla store first (legacy webOS
// 3.5-3.9 system stores can lack current Microsoft roots), then the TV system store.
#pragma once

#include <string>
#include <unistd.h>
#include <vector>

namespace xs::webos {

inline std::string select_ca_bundle(const std::vector<std::string> &candidates) {
    for (const auto &path : candidates)
        if (!path.empty() && access(path.c_str(), R_OK) == 0) return path;
    return {};
}

}  // namespace xs::webos
