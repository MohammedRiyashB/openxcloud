// Pure logical viewport sizing and physical-to-logical safe-area inset conversion.
// Pure C++17: zero SDL or platform headers; host-testable.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/ports/platform_port.hpp"

namespace xs::ui {

struct SafeInsets {
    int top = 0;
    int right = 0;
    int bottom = 0;
    int left = 0;

    bool operator==(const SafeInsets &o) const {
        return top == o.top && right == o.right && bottom == o.bottom && left == o.left;
    }
    bool operator!=(const SafeInsets &o) const { return !(*this == o); }
};

struct LogicalViewport {
    int width = 1920;
    int height = 1080;
    bool portrait = false;
    bool compact = false;
};

// Computes the SDL logical canvas size for the active form factor and physical output dimensions.
// TV always stays on the exact 1920x1080 contract. Non-TV devices use short_edge = 1080 in PR A
// (eliminating pillarbox bars while keeping landscape shell geometry unclipped).
inline LogicalViewport compute_logical_viewport(ports::FormFactor ff, int out_w, int out_h) {
    if (ff == ports::FormFactor::Tv || out_w <= 0 || out_h <= 0) {
        return {1920, 1080, false, false};
    }
    const bool portrait = out_h > out_w;
    constexpr int kShortEdge = 1080;
    auto even_round = [](double v) {
        const int n = std::max(320, static_cast<int>(std::lround(v)));
        return n + (n & 1);
    };
    if (portrait) {
        const double aspect = std::clamp(static_cast<double>(out_h) / static_cast<double>(out_w), 1.0, 2.6);
        return {kShortEdge, even_round(static_cast<double>(kShortEdge) * aspect), true,
                ff == ports::FormFactor::Phone};
    }
    const double aspect = std::clamp(static_cast<double>(out_w) / static_cast<double>(out_h), 1.0, 2.6);
    return {even_round(static_cast<double>(kShortEdge) * aspect), kShortEdge, false,
            ff == ports::FormFactor::Phone};
}

// Converts physical pixel safe-area insets into logical canvas units using ceil() so content
// never clips under rounded cutouts or notches, clamped per edge to prevent collapsing the UI.
inline SafeInsets physical_to_logical_insets(SafeInsets px, int out_w, int out_h, int logical_w,
                                             int logical_h) {
    if (out_w <= 0 || out_h <= 0 || logical_w <= 0 || logical_h <= 0) return {};
    auto convert = [](int edge_px, int out_dim, int logical_dim) {
        if (edge_px <= 0) return 0;
        const int scaled = static_cast<int>(std::ceil(
            static_cast<double>(edge_px) * static_cast<double>(logical_dim) / static_cast<double>(out_dim)));
        return std::clamp(scaled, 0, logical_dim / 3);
    };
    return {
        convert(px.top, out_h, logical_h),
        convert(px.right, out_w, logical_w),
        convert(px.bottom, out_h, logical_h),
        convert(px.left, out_w, logical_w),
    };
}

}  // namespace xs::ui
