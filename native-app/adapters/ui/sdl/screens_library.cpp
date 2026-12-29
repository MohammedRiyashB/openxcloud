// 1:1 Xbox TV (XDS) Library & Search screens:
// - Library: L2 pill tabs ("Recently played" | "My games"), glass filter pills ("Last played on" /
//   "Filter by"), chronological Today/Yesterday 6-column 280x280 groups, shimmer skeleton.
// - Search: Centered [480,129,960,65] capsule, "Most popular on cloud" with exact 280x420 2:3
//   portrait poster cards, floating TV OSK [440,214,1040,320] r=32 with live filtered results,
//   and shimmer loading skeleton.
#include "adapters/ui/sdl/design_system.hpp"
#include "adapters/ui/sdl/screens_internal.hpp"
#include "core/application/art_lookahead.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace xs::screens {

using namespace ui;
using namespace ui::tok;

int library_visible_rows(int screen_h, bool keyboard_open) {
    if (keyboard_open) return 1;
    const int bottom = screen_h - kLibraryFooterSafe;
    const int usable = bottom - kLibraryGridY + kLibraryGapY;
    return std::max(1, usable / kLibraryRowPitch);
}

application::LibraryGridLayout library_grid_layout(const LibraryState &l, int screen_h,
                                                   int64_t now_epoch_override,
                                                   int screen_w,
                                                   SafeInsets safe) {
    const int64_t now_epoch = now_epoch_override > 0 ? now_epoch_override : l.now_epoch;
    std::vector<int64_t> epochs;
    epochs.reserve(l.titles.size());
    for (const auto &tile : l.titles) epochs.push_back(tile.last_played_epoch);

    const int eff_w = screen_w > 0 ? screen_w : 1920;
    const int m_l = kMargin + safe.left;
    const int m_r = kMargin + safe.right;
    const int avail_w = std::max(320, eff_w - m_l - m_r);
    constexpr int kBaseGridW = kLibraryColumns * kLibraryCardW + (kLibraryColumns - 1) * kLibraryGapX;
    const int grid_w = std::min(avail_w, kBaseGridW);
    const int origin_x = (avail_w > kBaseGridW) ? (m_l + (avail_w - kBaseGridW) / 2) : m_l;
    const int card_w = (grid_w >= kBaseGridW)
                           ? kLibraryCardW
                           : std::max(120, (grid_w - (kLibraryColumns - 1) * kLibraryGapX) / kLibraryColumns);

    application::LibraryGridMetrics m;
    m.origin_x = origin_x;
    m.columns = kLibraryColumns;
    m.gap_x = kLibraryGapX;
    m.gap_y = kLibraryGapY;
    if (l.search_mode) {
        const int poster_w = (grid_w >= kBaseGridW) ? kSearchPosterW : card_w;
        const int poster_h = (grid_w >= kBaseGridW) ? kSearchPosterH : (poster_w * 3 / 2);
        m.grouped = false;
        m.section_y = l.keyboard_open ? 560 : kSearchHeadingY;
        m.header_h = l.keyboard_open ? 56 : (kSearchGridY - kSearchHeadingY);
        m.card_w = poster_w;
        m.card_h = poster_h;
        m.group_gap_y = 0;
        m.viewport_bottom = l.keyboard_open ? (560 + 56 + poster_h)
                                            : std::max(screen_h, kSearchGridY + 2 * poster_h + kLibraryGapY);
    } else {
        const bool is_recent = (l.filters & catalog_filter::kRecent) != 0;
        m.grouped = is_recent && l.sort == LibrarySort::Default && now_epoch > 0;
        m.section_y = kLibrarySectionY;
        m.header_h = kLibraryGridY - kLibrarySectionY;  // 48
        m.card_w = card_w;
        m.card_h = card_w;
        m.group_gap_y = 20;
        m.viewport_bottom = screen_h - kLibraryFooterSafe - safe.bottom;
    }
    return application::build_library_grid_layout(epochs, now_epoch, m);
}

namespace {

const char *recency_bucket_heading(application::RecencyBucket b) {
    switch (b) {
        case application::RecencyBucket::Today: return T("Today");
        case application::RecencyBucket::Yesterday: return T("Yesterday");
        case application::RecencyBucket::PastWeek: return T("Past week");
        case application::RecencyBucket::PastMonth: return T("Past month");
        case application::RecencyBucket::Older: return T("Older");
        default: return T("Recently played");
    }
}

const char *library_filter_name(int f) {
    static const char *const names[] = {"Recently played", "My games", "Game Pass", "Cloud gaming",
                                        "Free to play", "Owned", "Favorites"};
    return T(names[std::clamp(f, 0, 6)]);
}

int library_active_facet_count(CatalogFilterMask filters) {
    static constexpr int kFacets[4] = {2, 3, 4, 6};
    int count = 0;
    for (int facet : kFacets)
        if (catalog_filter_selected(filters, facet)) ++count;
    return count;
}

// Exact xbox-tv-ui-port 280x420 (2:3) portrait poster card for Search discovery & results.
void draw_search_poster_tile(Ui &ui, const TitleTile &t, int x, int y, int w, int h,
                             bool focused, bool hovered, Color base_bg,
                             MotionState *motion, double time_s) {
    const bool fluid = motion && motion->allows_displacement(time_s);
    const float fp = focused ? (motion ? motion->focus_progress(time_s) : 1.0f) : 0.0f;
    const ds::FocusBox fb =
        ds::focus_frame(ui, x, y, w, h, kRadiusTile, fp, kFocusRing, fluid, hovered, base_bg);
    const int cx = fb.x, cy = fb.y, cw = fb.w, ch = fb.h, r = fb.radius;

    ui.rounded(cx, cy, cw, ch, r, kCard);
    art_rounded(ui, t.art, cx, cy, cw, ch, r, base_bg, Icon::Cloud, motion, time_s);

    // Subtle resting bottom scrim for monochrome badge readability
    ui.vertical_scrim(cx, cy, cw, ch, 0.65f, 0.88f, 1.0f, 0, 155, 185);

    const bool has_badge =
        t.badges.game_pass || t.badges.ea_play || t.badges.ubisoft_plus || !t.badges.cloud_playable;
    const float badge_alpha = 1.0f - motion::clamp01(fp * 1.6f);
    if (badge_alpha > 0.05f && has_badge) {
        draw_tile_badge(ui, t.badges, cx + 16, cy + ch - 42, 26, false);
    }

    // Focused poster reveals 26px Bold title + 20px Regular publisher
    if (focused && fp > 0.02f) {
        ui.vertical_scrim(cx, cy, cw, ch, 0.42f, 0.78f, 1.0f, 0,
                          static_cast<uint8_t>(std::lround(165.0f * fp)),
                          static_cast<uint8_t>(std::lround(235.0f * fp)));
        const int slide_y = fluid ? static_cast<int>(std::lround((1.0f - fp) * 6.0f)) : 0;
        const std::string name = t.name.empty() ? std::string(T("Cloud game")) : t.name;
        const int text_w = cw - 32;
        auto lines = wrap_lines(ui, name, kTypeTitle, text_w, Weight::Bold);
        const int shown_lines = std::min<int>(2, lines ? static_cast<int>(lines->size()) : 1);
        const int title_lh = ui.line_height(kTypeTitle, Weight::Bold);
        const bool has_pub = !t.publisher.empty();
        const int pub_y = cy + ch - 40 + slide_y;
        const int title_y = (has_pub ? (pub_y - 4) : (cy + ch - 16 + slide_y)) - shown_lines * title_lh;
        draw_wrapped(ui, name, cx + 16, title_y, kTypeTitle, text_w, 2,
                     alpha(kText, static_cast<int>(std::lround(255.0f * fp))), Weight::Bold, Align::Left, 2);
        if (has_pub) {
            fit_text_raw(ui, t.publisher, cx + 16, pub_y, kTypeMeta, 14, text_w,
                         alpha(muted_color(ui), static_cast<int>(std::lround(166.0f * fp))),
                         Weight::Regular);
        }
    } else if (!t.art) {
        const std::string name = t.name.empty() ? std::string(T("Cloud game")) : t.name;
        const int bottom_y = has_badge ? (cy + ch - 52) : (cy + ch - 16);
        draw_wrapped(ui, name, cx + 16, bottom_y - ui.line_height(kTypeTitle, Weight::Bold) * 2,
                     kTypeTitle, cw - 32, 2, kText, Weight::Bold, Align::Left, 2);
    }

    if (t.favorite) draw_favorite_badge(ui, cx, cy, cw);
    ui.mask_corners(cx, cy, cw, ch, r, base_bg);
    if (focused) ds::focus_ring(ui, cx, cy, cw, ch, r, fp, kFocusRing);
}

// Floating TV On-Screen Keyboard (centered, clamped to W - 2*M - safe).
void draw_osk_panel(Ui &ui, int key_focus) {
    const int W = ui.width();
    const SafeInsets safe = ui.safe_insets();
    const int avail_w = std::max(320, W - safe.left - safe.right - 2 * kMargin);
    const int pw = std::min(1040, avail_w);
    const int ph = 320;
    const int px = safe.left + (W - safe.left - safe.right - pw) / 2;
    const int py = 214;
    ds::sheet_panel(ui, px, py, pw, ph, kRadiusSheet, kElevation2Translucent, 180, kHairline);

    const auto rows = keyboard_rows();
    const int pad_x = 24, pad_y = 20, key_gap = 10, key_h = 62;
    const int row_w = pw - pad_x * 2;
    int flat = 0;
    int focus_x = 0, focus_y = 0, focus_w = 0, focus_h = 0;
    bool have_focus = false;

    for (int r = 0; r < static_cast<int>(rows.size()); r++) {
        const int y = py + pad_y + r * (key_h + key_gap);
        const int cols = static_cast<int>(rows[static_cast<size_t>(r)].size());
        if (r < 3) {
            const float kw = static_cast<float>(row_w - key_gap * (cols - 1)) / static_cast<float>(cols);
            for (int c = 0; c < cols; c++) {
                const std::string &key = rows[static_cast<size_t>(r)][static_cast<size_t>(c)];
                const int kx = px + pad_x + static_cast<int>(std::lround(static_cast<float>(c) * (kw + key_gap)));
                const int ikw = static_cast<int>(std::lround(kw));
                const bool focused = (flat == key_focus);
                const bool hov = ui.hover(hit::kKeyboardBase + flat, kx, y, ikw, key_h);
                const bool is_bksp = (key == "BKSP" || key == "DEL");
                const Color bg = focused ? kGlassButtonHover : (hov ? kGlassButtonHover : (is_bksp ? kGlassButton : kSurfaceRaised));
                ui.rounded(kx, y, ikw, key_h, kRadiusIcon, bg);
                if (is_bksp) {
                    ui.icon(Icon::Backspace, kx + ikw / 2, y + key_h / 2, 30, kText);
                } else {
                    ui.text_raw(key, kx + ikw / 2, vcenter(ui, y, key_h, 24, Weight::Bold), 24, kText,
                                Weight::Bold, Align::Center);
                }
                if (focused) {
                    focus_x = kx; focus_y = y; focus_w = ikw; focus_h = key_h;
                    have_focus = true;
                }
                flat++;
            }
        } else {
            const float base_kw = static_cast<float>(row_w - key_gap * 9) / 11.2f;
            float cur_x = static_cast<float>(px + pad_x);
            for (int c = 0; c < cols; c++) {
                const std::string &key = rows[static_cast<size_t>(r)][static_cast<size_t>(c)];
                float kw = base_kw;
                if (key == "SPACE") kw = base_kw * 1.6f;
                else if (key == "CLEAR" || key == "DONE" || key == "SEARCH") kw = base_kw * 1.3f;
                const int kx = static_cast<int>(std::lround(cur_x));
                const int ikw = static_cast<int>(std::lround(kw));
                const bool focused = (flat == key_focus);
                const bool hov = ui.hover(hit::kKeyboardBase + flat, kx, y, ikw, key_h);
                const bool is_done = (key == "DONE" || key == "SEARCH");
                const bool is_special = (key.size() > 1);
                Color bg = kSurfaceRaised;
                if (is_done) bg = (focused || hov) ? kAccentCtaHover : kAccentCta;
                else if (focused || hov) bg = kGlassButtonHover;
                else if (is_special) bg = kGlassButton;
                ui.rounded(kx, y, ikw, key_h, kRadiusIcon, bg);
                const std::string label = (key == "SPACE") ? std::string(T("Space"))
                                          : ((key == "CLEAR") ? std::string(T("Clear"))
                                                              : (is_done ? std::string(T("Done")) : key));
                const int fs = is_special ? kTypeMeta : 24;
                fit_text_raw(ui, label, kx + ikw / 2, vcenter(ui, y, key_h, fs, Weight::Bold), fs, 14,
                             ikw - 10, kText, Weight::Bold, Align::Center);
                if (focused) {
                    focus_x = kx; focus_y = y; focus_w = ikw; focus_h = key_h;
                    have_focus = true;
                }
                cur_x += kw + static_cast<float>(key_gap);
                flat++;
            }
        }
    }

    if (have_focus) {
        ds::focus_ring(ui, focus_x, focus_y, focus_w, focus_h, kRadiusIcon, 1.0f, kFocusRing);
    }
}

}  // namespace

void library_contents(Ui &ui, const LibraryState &l, const Shell &sh, bool draw_hints,
                      MotionState *motion, double t) {
    (void)draw_hints;
    const int W = ui.width(), H = ui.height();
    const SafeInsets safe = ui.safe_insets();
    const int m_l = kMargin + safe.left;
    const int m_r = kMargin + safe.right;
    const int avail_w = std::max(320, W - m_l - m_r);
    constexpr int kBaseGridW = kLibraryColumns * kLibraryCardW + (kLibraryColumns - 1) * kLibraryGapX;
    const int M = (avail_w > kBaseGridW) ? (m_l + (avail_w - kBaseGridW) / 2) : m_l;
    const int cw = std::min(avail_w, kBaseGridW);
    const int right = M + cw;
    const int card_w = (cw >= kBaseGridW)
                           ? kLibraryCardW
                           : std::max(120, (cw - (kLibraryColumns - 1) * kLibraryGapX) / kLibraryColumns);
    const int poster_w = (cw >= kBaseGridW) ? kSearchPosterW : card_w;
    const int poster_h = (cw >= kBaseGridW) ? kSearchPosterH : (poster_w * 3 / 2);
    stage_bg(ui);

    // Subtle atmospheric top radial wash
    ui.radial_wash(-32, 0, W + 64, 920,
                   l.search_mode ? 0.50f : 0.48f, 0.0f, 0.44f, 0.56f,
                   l.search_mode ? Color{60, 74, 86, 120} : Color{64, 78, 72, 125});

    const int n = static_cast<int>(l.titles.size());
    const float shimmer = motion::shimmer_phase(t, motion ? motion->tier : MotionTier::Fluid);

    // ---- SEARCH SCREEN (/en-us/search) -------------------------------------------------------
    if (l.search_mode) {
        const int sw = std::min(kLibrarySearchW, avail_w);
        const int sx = safe.left + (W - safe.left - safe.right - sw) / 2;
        const int sy = kLibrarySearchY;  // 129
        const int shh = kLibrarySearchH; // 65
        const bool search_focused = !sh.header_focused && l.focus == kLibraryFocusSearch && !l.keyboard_open;
        const bool editing = l.keyboard_open;

        if (l.loading) {
            ui.shimmer_rect(M, 228, std::min(340, cw), 30, 8, shimmer, kStage);
            for (int i = 0; i < 6; i++) {
                const int px = M + i * (poster_w + kLibraryGapX);
                ui.rounded(px, 292, poster_w, poster_h, kRadiusTile, kCard);
                ui.shimmer_rect(px, 292, poster_w, poster_h, kRadiusTile,
                                shimmer - static_cast<float>(i) * 0.05f, kStage);
            }
            ui.shimmer_rect(M, 772, std::min(260, cw), 30, 8, shimmer - 0.10f, kStage);
            for (int i = 0; i < 6; i++) {
                const int px = M + i * (poster_w + kLibraryGapX);
                ui.rounded(px, 836, poster_w, poster_h, kRadiusTile, kCard);
                ui.shimmer_rect(px, 836, poster_w, poster_h, kRadiusTile,
                                shimmer - 0.12f - static_cast<float>(i) * 0.05f, kStage);
            }
        } else {
            const int head_y = editing ? 560 : kSearchHeadingY;
            const int grid_y = editing ? 616 : kSearchGridY;
            std::string primary_heading;
            if (l.query.empty()) {
                primary_heading = T("Most popular on cloud");
            } else {
                primary_heading = std::string(T("Results for \"")) + l.query + "\" (" +
                                  std::to_string(n) + ")";
            }
            fit_text_raw(ui, primary_heading, M, head_y, kTypeSection, 20, cw, kText, Weight::Bold);

            if (n == 0) {
                draw_wrapped(ui, T("No matching games found. Try a different title or press Back to clear."),
                             M, head_y + 64, kTypeTitle, cw, 6, muted_color(ui), Weight::Regular,
                             Align::Left, 3);
            } else {
                const int focus_idx = (l.focus >= 1 && l.focus <= n && !editing) ? (l.focus - 1) : -1;
                const int row_pitch = poster_h + kLibraryGapY;
                const int vis_rows = editing ? 1 : 2;
                const int scroll_row =
                    editing ? 0
                            : application::grid_scroll_row_for_focus(
                                  l.scroll_row, focus_idx >= 0 ? focus_idx : 0, n, kLibraryColumns, vis_rows);
                const int start = scroll_row * kLibraryColumns;
                const int end = std::min(n, start + vis_rows * kLibraryColumns);
                int focus_draw = -1;

                // Show "Recently added" heading above row 2 when browsing discovery without a query
                const bool show_secondary_heading = !editing && l.query.empty() && scroll_row == 0 && n > kLibraryColumns;
                for (int i = start; i < end; i++) {
                    const int row = (i / kLibraryColumns) - scroll_row;
                    const int col = i % kLibraryColumns;
                    const int px = M + col * (poster_w + kLibraryGapX);
                    const int py = grid_y + row * (show_secondary_heading ? (row_pitch + 108) : row_pitch);
                    if (row == 1 && col == 0 && show_secondary_heading) {
                        ui.text(T("Recently added"), M, py - 68, kTypeSection, kText, Weight::Bold);
                    }
                    if (i == focus_idx) {
                        focus_draw = i;
                        continue;
                    }
                    const bool hov = !editing && ui.hover(hit::kTitleBase + i, px, py, poster_w, poster_h);
                    draw_search_poster_tile(ui, l.titles[static_cast<size_t>(i)], px, py,
                                            poster_w, poster_h, false, hov, kStage, motion, t);
                }
                if (focus_draw >= 0) {
                    const int row = (focus_draw / kLibraryColumns) - scroll_row;
                    const int col = focus_draw % kLibraryColumns;
                    const int px = M + col * (poster_w + kLibraryGapX);
                    const int py = grid_y + row * (show_secondary_heading ? (row_pitch + 108) : row_pitch);
                    ui.hover(hit::kTitleBase + focus_draw, px, py, poster_w, poster_h);
                    draw_search_poster_tile(ui, l.titles[static_cast<size_t>(focus_draw)], px, py,
                                            poster_w, poster_h, true, false, kStage, motion, t);
                }
            }
        }

        // TV On-Screen Keyboard floating directly under Search capsule
        if (editing) {
            draw_osk_panel(ui, l.key_focus);
        }

        draw_header(ui, sh, 4);

        // Centered Search capsule [480, 129, 960, 65] r=pill
        const bool hov_search = ui.hover(hit::kSearchField, sx, sy, sw, shh);
        const Color cap_bg = (search_focused || editing || hov_search) ? Color{36, 40, 46, 210} : kField;
        ui.rounded(sx, sy, sw, shh, kRadiusPill, cap_bg);
        ui.rounded_outline(sx, sy, sw, shh, kRadiusPill, 1,
                           editing ? kGlassBorderBright : Color{107, 117, 132, 64});
        ui.icon(Icon::Search, sx + 42, sy + shh / 2, 28, kText);
        const int qx = sx + 68;
        const int clear_s = 36, clear_x = sx + sw - 52, clear_y = sy + (shh - clear_s) / 2;
        const int qmax = std::max(120, clear_x - 14 - qx);
        if (l.query.empty()) {
            fit_text(ui, T("Search for games, people, and more"), qx,
                     vcenter(ui, sy, shh, kTypeTitle, Weight::Bold), kTypeTitle, 18, qmax,
                     Color{255, 255, 255, 148}, Weight::Bold);
        } else {
            const int qw = fit_text_raw(ui, l.query, qx, vcenter(ui, sy, shh, kTypeTitle, Weight::Bold),
                                        kTypeTitle, 18, qmax, kText, Weight::Bold);
            if (editing) {
                const float pf = motion::pulse_factor(t, motion ? motion->tier : MotionTier::Fluid);
                const uint8_t ca = static_cast<uint8_t>(std::lround(110.0f + 145.0f * pf));
                ui.rounded(std::min(qx + qw + 4, clear_x - 10), sy + 16, 3, 32, 2, Color{255, 255, 255, ca});
            }
            const bool hov_clear = ui.hover(hit::kSearchClear, clear_x, clear_y, clear_s, clear_s);
            if (hov_clear) ui.rounded(clear_x, clear_y, clear_s, clear_s, clear_s / 2, kGlassButtonHover);
            ui.icon(Icon::Close, clear_x + clear_s / 2, clear_y + clear_s / 2, 24, muted_color(ui));
        }
        if (search_focused) ds::focus_ring(ui, sx, sy, sw, shh, kRadiusPill, 1.0f, kFocusRing);
        return;
    }

    // ---- LIBRARY SCREEN (/en-us/library) -----------------------------------------------------
    if (l.loading) {
        ui.shimmer_rect(M + 16, 140, 256, 63, kRadiusPill, shimmer, kStage);
        ui.shimmer_rect(M + 288, 140, 189, 63, kRadiusPill, shimmer - 0.06f, kStage);
        ui.shimmer_rect(M + 180, 259, 168, 63, kRadiusPill, shimmer - 0.10f, kStage);
        for (int g = 0; g < 2; g++) {
            const int gy = 355 + g * (48 + card_w + 40);
            ui.shimmer_rect(M, gy + 4, 160, 24, 6, shimmer - 0.05f * static_cast<float>(g), kStage);
            for (int i = 0; i < 6; i++) {
                const int tx = M + i * (card_w + kLibraryGapX);
                ui.rounded(tx, gy + 48, card_w, card_w, kRadiusTile, kCard);
                ui.shimmer_rect(tx, gy + 48, card_w, card_w, kRadiusTile,
                                shimmer - static_cast<float>(i) * 0.05f - static_cast<float>(g) * 0.08f, kStage);
            }
        }
        draw_header(ui, sh, 3);
        return;
    }

    const bool hc = ui.high_contrast();
    const Color active_fill_rest = hc ? Color{28, 56, 34, 245} : Color{24, 42, 28, 225};
    const Color active_fill_focus = hc ? Color{40, 74, 48, 250} : Color{34, 60, 40, 242};
    const Color active_border = alpha(kBrandLime, hc ? 235 : 185);
    const Color inactive_border = hc ? kHairlineHighContrast : Color{107, 117, 132, 64};
    const int active_border_w = hc ? 2 : 1;

    // 1. Standalone XDS L2 Pill Tabs at y=140: "Recently played" | "My games" | "Owned" + count
    const int tab_y = kLibraryTabsY, tab_h = kLibraryTabsH;
    const int tab_pad_x = 32, tab_gap = 16;
    const int tab_facets[3] = {0, 1, 5};
    int tx = M + 16;
    for (int i : tab_facets) {
        const bool sel = catalog_filter_selected(l.filters, i);
        const bool focused = !sh.header_focused && l.focus == kLibraryFocusFilters && l.filter_cursor == i;
        const char *label = library_filter_name(i);
        const int lw = ui.measure(label, kTypeTitle, Weight::Bold);
        const int w = lw + 2 * tab_pad_x;
        const bool hov = ui.hover(hit::kFilterBase + i, tx, tab_y, w, tab_h);
        if (sel) {
            ui.rounded(tx, tab_y, w, tab_h, kRadiusPill,
                       (focused || hov) ? active_fill_focus : active_fill_rest);
            ui.rounded_outline(tx, tab_y, w, tab_h, kRadiusPill, active_border_w, active_border);
        } else if (focused) {
            ui.rounded(tx, tab_y, w, tab_h, kRadiusPill, kGlassButtonFocus);
        } else if (hov) {
            ui.rounded(tx, tab_y, w, tab_h, kRadiusPill, kGlassButtonHover);
        }
        ui.text(label, tx + w / 2, vcenter(ui, tab_y, tab_h, kTypeTitle, Weight::Bold), kTypeTitle,
                (sel || focused || hov) ? kText : muted_color(ui), Weight::Bold, Align::Center);
        if (sel) {
            const int bar_h = 3;
            const int bar_w = std::max(28, w - 2 * tab_pad_x);
            ui.rounded(tx + (w - bar_w) / 2, tab_y + tab_h - bar_h - 4, bar_w, bar_h, 2, kBrandLime);
        }
        if (focused) ds::focus_ring(ui, tx, tab_y, w, tab_h, kRadiusPill, 1.0f, kFocusRing);
        tx += w + tab_gap;
    }
    {
        char count_buf[64];
        snprintf(count_buf, sizeof count_buf, "%d %s", n, T("games"));
        ui.text_raw(count_buf, right, vcenter(ui, tab_y, tab_h, kTypeBody, Weight::Regular), kTypeBody,
                    muted_color(ui), Weight::Regular, Align::Right);
    }

    // 2. Filter & Sort bar at y=259 ("Filter by" + optional active count badge + 4 filter pills + Sort pill)
    const int fy = kLibraryFilterY, fh = kLibraryFilterH;
    const bool is_recent = (l.filters & catalog_filter::kRecent) != 0;
    const char *row_lbl = is_recent ? T("Last played on") : T("Filter by");
    const int filter_facets[4] = {2, 3, 4, 6};  // Game Pass, Cloud gaming, Free to play, Favorites
    const int active_filter_count = library_active_facet_count(l.filters);
    const std::string count_badge_lbl =
        active_filter_count > 0 ? std::to_string(active_filter_count) : std::string();
    const int badge_gap = 10;
    const int badge_fs = kTypeCaption;
    const int badge_h = std::max(28, ui.line_height(badge_fs, Weight::Bold) + 8);
    const int badge_w =
        active_filter_count > 0
            ? std::max(badge_h, ui.measure_raw(count_badge_lbl, badge_fs, Weight::Bold) + 16)
            : 0;
    const char *sort_lbl = library_sort_pill_label(l.sort);
    const bool sort_active = l.sort != LibrarySort::Default;
    const Weight sort_weight = sort_active ? Weight::Bold : Weight::Regular;

    // Fit all 4 filter pills + Sort pill within [M, right] without overlap in any locale/text scale.
    int pill_fs = kTypeBody;
    int fgap = 12;
    int fpad = 22;
    int lbl_gap = 16;
    bool show_row_lbl = true;
    int row_lbl_w = 0;
    int pill_w[4] = {0, 0, 0, 0};
    int sort_w = 0;
    const int icon_sz = 20;
    const int icon_gap = 8;

    auto measure_bar = [&](int fs, int pad, int gap, bool with_lbl) {
        row_lbl_w = with_lbl ? ui.measure_raw(row_lbl, fs, Weight::Regular) : 0;
        const int lbl_badge_w = (with_lbl && badge_w > 0) ? (badge_gap + badge_w) : 0;
        int total = with_lbl ? (row_lbl_w + lbl_badge_w + lbl_gap) : 0;
        for (int idx = 0; idx < 4; ++idx) {
            const int facet = filter_facets[idx];
            const bool sel = catalog_filter_selected(l.filters, facet);
            const Weight wgt = sel ? Weight::Bold : Weight::Regular;
            const int lw = ui.measure_raw(library_filter_name(facet), fs, wgt);
            const int extra_icon = (facet == 6 || sel) ? (icon_sz + icon_gap) : 0;
            pill_w[idx] = pad + extra_icon + lw + pad;
            total += pill_w[idx] + gap;
        }
        const int sw = ui.measure_raw(sort_lbl, fs, sort_weight);
        sort_w = pad + icon_sz + icon_gap + sw + pad;
        total += sort_w;
        return total;
    };

    static constexpr int kTryFs[4] = {kTypeBody, 22, 19, 17};
    bool fitted = false;
    for (int fs : kTryFs) {
        if (measure_bar(fs, 22, 12, true) <= cw) {
            pill_fs = fs;
            fpad = 22;
            fgap = 12;
            show_row_lbl = true;
            fitted = true;
            break;
        }
        if (measure_bar(fs, 16, 8, true) <= cw) {
            pill_fs = fs;
            fpad = 16;
            fgap = 8;
            show_row_lbl = true;
            fitted = true;
            break;
        }
    }
    if (!fitted) {
        pill_fs = 17;
        fpad = 14;
        fgap = 8;
        show_row_lbl = false;
        const int total = measure_bar(pill_fs, fpad, fgap, false);
        if (total > cw) {
            // Proportioned clamp so extreme locales + Large text never overflow right margin.
            const int avail = std::max(300, cw - 4 * fgap);
            const int sum_w = pill_w[0] + pill_w[1] + pill_w[2] + pill_w[3] + sort_w;
            if (sum_w > avail) {
                for (int idx = 0; idx < 4; ++idx) pill_w[idx] = std::max(72, pill_w[idx] * avail / sum_w);
                sort_w = std::max(96, avail - (pill_w[0] + pill_w[1] + pill_w[2] + pill_w[3]));
            }
        }
    }

    int fx = M;
    if (show_row_lbl) {
        ui.text_raw(row_lbl, fx, vcenter(ui, fy, fh, pill_fs, Weight::Regular), pill_fs,
                    muted_color(ui), Weight::Regular);
        fx += row_lbl_w;
        if (badge_w > 0) {
            fx += badge_gap;
            const int by = fy + (fh - badge_h) / 2;
            ui.rounded(fx, by, badge_w, badge_h, badge_h / 2, active_fill_rest);
            ui.rounded_outline(fx, by, badge_w, badge_h, badge_h / 2, active_border_w, active_border);
            ui.text_raw(count_badge_lbl, fx + badge_w / 2, vcenter(ui, by, badge_h, badge_fs, Weight::Bold),
                        badge_fs, kBrandLime, Weight::Bold, Align::Center);
            fx += badge_w;
        }
        fx += lbl_gap;
    }
    for (int idx = 0; idx < 4; ++idx) {
        const int i = filter_facets[idx];
        const bool sel = catalog_filter_selected(l.filters, i);
        const bool is_fav = (i == 6);
        const bool focused = !sh.header_focused && l.focus == kLibraryFocusFilters && l.filter_cursor == i;
        const char *label = library_filter_name(i);
        const int w = pill_w[idx];
        const bool hov = ui.hover(hit::kFilterBase + i, fx, fy, w, fh);
        const Color pill_fill =
            sel ? ((focused || hov) ? active_fill_focus : active_fill_rest)
                : ((focused || hov) ? kGlassButtonHover : kGlassButton);
        const Color pill_border = sel ? active_border : inactive_border;
        ui.rounded(fx, fy, w, fh, kRadiusPill, pill_fill);
        ui.rounded_outline(fx, fy, w, fh, kRadiusPill, sel ? active_border_w : 1, pill_border);
        int tx_pill = fx + fpad;
        if (is_fav) {
            ui.icon(sel ? Icon::Star : Icon::StarOutline, tx_pill + icon_sz / 2, fy + fh / 2, icon_sz,
                    sel ? kBrandLime : kText);
            tx_pill += icon_sz + icon_gap;
        } else if (sel) {
            ui.icon(Icon::Check, tx_pill + icon_sz / 2, fy + fh / 2, icon_sz, kBrandLime);
            tx_pill += icon_sz + icon_gap;
        }
        const int max_tw = std::max(24, fx + w - fpad - tx_pill);
        const Weight wgt = sel ? Weight::Bold : Weight::Regular;
        fit_text_raw(ui, label, tx_pill, vcenter(ui, fy, fh, pill_fs, wgt), pill_fs, 14, max_tw, kText, wgt);
        if (focused) ds::focus_ring(ui, fx, fy, w, fh, kRadiusPill, 1.0f, kFocusRing);
        fx += w + fgap;
    }
    {
        const int sort_x = std::max(fx, right - sort_w);
        const int clamped_sort_w = std::min(sort_w, std::max(80, right - sort_x));
        const bool focused = !sh.header_focused && l.focus == kLibraryFocusFilters && l.filter_cursor == 7;
        const bool hov = ui.hover(hit::kLibrarySort, sort_x, fy, clamped_sort_w, fh);
        const Color pill_fill =
            sort_active ? ((focused || hov) ? active_fill_focus : active_fill_rest)
                        : ((focused || hov) ? kGlassButtonHover : kGlassButton);
        const Color pill_border = sort_active ? active_border : inactive_border;
        ui.rounded(sort_x, fy, clamped_sort_w, fh, kRadiusPill, pill_fill);
        ui.rounded_outline(sort_x, fy, clamped_sort_w, fh, kRadiusPill, sort_active ? active_border_w : 1,
                           pill_border);
        const int sx_icon = sort_x + fpad;
        ui.icon(Icon::Sort, sx_icon + icon_sz / 2, fy + fh / 2, icon_sz, sort_active ? kBrandLime : kText);
        const int sx_txt = sx_icon + icon_sz + icon_gap;
        const int max_sw = std::max(24, sort_x + clamped_sort_w - fpad - sx_txt);
        fit_text_raw(ui, sort_lbl, sx_txt, vcenter(ui, fy, fh, pill_fs, sort_weight), pill_fs, 14, max_sw,
                     kText, sort_weight);
        if (focused) ds::focus_ring(ui, sort_x, fy, clamped_sort_w, fh, kRadiusPill, 1.0f, kFocusRing);
    }

    // 3. Tile Grid powered by single-source LibraryGridLayout (chronological groups never reflow to flat).
    const int focus_idx = (l.focus >= 1 && l.focus <= n) ? (l.focus - 1) : -1;
    const int saved = std::clamp(std::max(1, l.saved_focus) - 1, 0, std::max(0, n - 1));
    if (n == 0) {
        if ((l.filters & catalog_filter::kFavorites) != 0 && l.query.empty()) {
            empty_panel(ui, Icon::StarOutline, "No favorite games yet",
                        "Open any game and select Favorite to pin it here.", M, kLibraryGridY, cw, 320);
        } else {
            empty_panel(ui, Icon::Cloud, "No games match this filter", "Try another filter.", M, kLibraryGridY,
                        cw, 320);
        }
    } else {
        const application::LibraryGridLayout layout = library_grid_layout(l, H, -1, W, safe);
        const int scroll_row = layout.scroll_row_for_focus(l.scroll_row, focus_idx >= 0 ? focus_idx : saved);
        const int64_t meta_now = is_recent ? l.now_epoch : 0;

        auto heading_for_group = [&](int grp_idx) -> const char * {
            if (!layout.metrics.grouped) {
                if ((l.filters & catalog_filter::kFavorites) != 0) return T("Favorites");
                if (is_recent) {
                    if (l.sort == LibrarySort::Default && l.now_epoch > 0) {
                        const char *b = recency_bucket_label(l.titles.front().last_played_epoch, l.now_epoch);
                        return (b && *b) ? b : T("Recently played");
                    }
                    return T("Recently played");
                }
                if ((l.filters & catalog_filter::kOwned) != 0) return T("Owned");
                return T("My games");
            }
            return recency_bucket_heading(layout.groups[static_cast<size_t>(grp_idx)].bucket);
        };

        // Sticky section heading when scrolled onto a continuation row inside a group.
        if (scroll_row < layout.row_count() && !layout.rows[static_cast<size_t>(scroll_row)].starts_group) {
            const int g = layout.rows[static_cast<size_t>(scroll_row)].group_index;
            ui.text_raw(heading_for_group(g), M, kLibrarySectionY, kTypeTitle, muted_color(ui), Weight::Bold);
        }

        int focus_draw = -1;
        application::LibraryGridCell focus_cell{};
        for (int r = scroll_row; r < layout.row_count(); ++r) {
            const auto &row = layout.rows[static_cast<size_t>(r)];
            const int row_y = layout.row_y(r, scroll_row);
            if (row_y >= H + 24) break;
            if (row.starts_group) {
                const int hy = layout.row_header_y(r, scroll_row);
                if (hy >= kLibrarySectionY - 4 && hy < H) {
                    ui.text_raw(heading_for_group(row.group_index), M, hy, kTypeTitle, muted_color(ui),
                                Weight::Bold);
                }
            }
            for (int c = 0; c < row.count; ++c) {
                const int idx = row.start_index + c;
                const auto cell = layout.cell_for_index(idx, scroll_row);
                if (idx == focus_idx) {
                    focus_draw = idx;
                    focus_cell = cell;
                    continue;
                }
                const bool hov = ui.hover(hit::kTitleBase + idx, cell.x, cell.y, cell.w, cell.h);
                home_jump_card_meta(ui, l.titles[static_cast<size_t>(idx)], cell.x, cell.y, cell.w, cell.h,
                                    false, hov, kStage, meta_now, motion, t);
            }
        }
        if (focus_draw >= 0) {
            ui.hover(hit::kTitleBase + focus_draw, focus_cell.x, focus_cell.y, focus_cell.w, focus_cell.h);
            home_jump_card_meta(ui, l.titles[static_cast<size_t>(focus_draw)], focus_cell.x, focus_cell.y,
                                focus_cell.w, focus_cell.h, true, false, kStage, meta_now, motion, t);
        }
    }

    if (l.scroll_row > 0) {
        ui.vertical_scrim(0, 0, W, kHeaderGradientH, 0.0f, 0.65f, 1.0f, 220, 140, 0);
    }
    draw_header(ui, sh, 3);
}

uint64_t library_backdrop_key(Ui &ui, const LibraryState &l, const Shell &sh) {
    uint64_t k = backdrop_base_key(ui);
    hash_shell_header(k, sh);
    const int n = static_cast<int>(l.titles.size());
    hash_mix(k, l.loading ? 1u : 0u);
    hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(l.focus)));
    hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(l.saved_focus)));
    hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(l.scroll_row)));
    hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(l.filter_cursor)));
    hash_mix(k, l.search_mode ? 1u : 0u);
    hash_mix(k, l.keyboard_open ? 1u : 0u);
    hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(l.key_focus)));
    hash_mix(k, static_cast<uint64_t>(l.filters));
    hash_mix(k, static_cast<uint64_t>(l.sort));
    hash_mix(k, static_cast<uint64_t>(l.now_epoch / 60));
    hash_mix(k, static_cast<uint64_t>(n));
    for (int i = 0; i < 7; i++)
        hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(l.facet_counts[i])));
    hash_text(k, l.query);
    const application::LibraryGridLayout layout =
        library_grid_layout(l, ui.height(), -1, ui.width(), ui.safe_insets());
    const int focus_idx = (l.focus >= 1 && l.focus <= n) ? l.focus - 1 : -1;
    const int saved = std::clamp(std::max(1, l.saved_focus) - 1, 0, std::max(0, n - 1));
    const int scroll_row =
        l.keyboard_open ? 0 : layout.scroll_row_for_focus(l.scroll_row, focus_idx >= 0 ? focus_idx : saved);
    hash_mix(k, static_cast<uint64_t>(static_cast<int64_t>(scroll_row)));
    const auto vis = layout.visible_index_range(scroll_row);
    for (int i = vis.start; i < vis.end; i++) hash_title_tile(k, l.titles[static_cast<size_t>(i)]);
    return k;
}

void library(Ui &ui, const LibraryState &l, const Shell &sh, bool pip, MotionState *motion, double t) {
    (void)pip;
    const bool modal = sh.overlay != Overlay::None || sh.confirm != kConfirmNone;
    if (!modal) {
        ui.release_cached_layer();
        library_contents(ui, l, sh, !sh.suppress_hints, motion, t);
        return;
    }
    ui.set_hover_enabled(false);
    const uint64_t key = library_backdrop_key(ui, l, sh);
    bool drawn = ui.draw_cached_layer(key);
    if (!drawn) {
        if (ui.begin_cached_layer(key)) {
            library_contents(ui, l, sh, false, nullptr, 0.0);
            ui.end_cached_layer();
            drawn = ui.draw_cached_layer(key);
        }
        if (!drawn) library_contents(ui, l, sh, false, nullptr, 0.0);
    }
    ui.set_hover_enabled(true);
    const float op = (motion && sh.confirm == kConfirmNone) ? motion->overlay_progress(t) : 1.0f;
    draw_shell_overlay(ui, sh, t, op);
}

// Exact xbox-tv-ui-port 4-row TV OSK layout (40 keys: 1..0, Q..P, A..L + BKSP, Z..M + SPACE + CLEAR + DONE).
std::vector<std::vector<std::string>> keyboard_rows() {
    return {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
            {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
            {"A", "S", "D", "F", "G", "H", "J", "K", "L", "BKSP"},
            {"Z", "X", "C", "V", "B", "N", "M", "SPACE", "CLEAR", "DONE"}};
}

}  // namespace xs::screens
