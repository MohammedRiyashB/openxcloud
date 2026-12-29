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

enum class LayoutMode { Tv, TabletLandscape, TabletPortrait, PhoneLandscape, PhonePortrait };

// Computes the SDL logical canvas size for the active form factor and physical output dimensions.
// TV always stays on the exact 1920x1080 contract. Phone uses short_edge = 720 and Tablet/Desktop
// use short_edge = 1080 in both portrait and landscape for comfortable physical touch/text density.
inline LogicalViewport compute_logical_viewport(ports::FormFactor ff, int out_w, int out_h) {
    if (ff == ports::FormFactor::Tv || out_w <= 0 || out_h <= 0) {
        return {1920, 1080, false, false};
    }
    const bool portrait = out_h > out_w;
    const bool is_phone = (ff == ports::FormFactor::Phone);
    const int short_edge = is_phone ? 720 : 1080;
    auto even_round = [](double v) {
        const int n = std::max(320, static_cast<int>(std::lround(v)));
        return n + (n & 1);
    };
    if (portrait) {
        const double aspect = std::clamp(static_cast<double>(out_h) / static_cast<double>(out_w), 1.0, 2.6);
        return {short_edge, even_round(static_cast<double>(short_edge) * aspect), true, is_phone};
    }
    const double aspect = std::clamp(static_cast<double>(out_w) / static_cast<double>(out_h), 1.0, 2.6);
    return {even_round(static_cast<double>(short_edge) * aspect), short_edge, false, is_phone};
}

// Single-source layout classification derived from form factor and active logical canvas size.
inline LayoutMode compute_layout_mode(ports::FormFactor ff, int logical_w, int logical_h) {
    if (ff == ports::FormFactor::Tv) return LayoutMode::Tv;
    const bool portrait = logical_h > logical_w;
    if (ff == ports::FormFactor::Phone) {
        return portrait ? LayoutMode::PhonePortrait : LayoutMode::PhoneLandscape;
    }
    return portrait ? LayoutMode::TabletPortrait : LayoutMode::TabletLandscape;
}

// Single-source Library/Search grid column count shared across draw, hit-testing, scroll, and D-pad.
inline int library_columns_for_viewport(LayoutMode mode, int usable_w) {
    switch (mode) {
        case LayoutMode::Tv: return 6;
        case LayoutMode::PhonePortrait: return 2;
        case LayoutMode::TabletPortrait: return usable_w >= 1200 ? 4 : 3;
        case LayoutMode::PhoneLandscape: return usable_w >= 1100 ? 4 : 3;
        case LayoutMode::TabletLandscape:
            if (usable_w >= 1640) return 6;
            if (usable_w >= 1320) return 5;
            if (usable_w >= 960) return 4;
            return 3;
    }
    return 6;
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
