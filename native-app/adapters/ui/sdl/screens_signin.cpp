// XDS Sign-In, Cloud/Remote Play Provisioning Launch (exact play.xbox.com
// provisioning-screen-container with white comet-glow progress bar), and Error screen.
#include "adapters/ui/sdl/screens_internal.hpp"
#include "adapters/ui/sdl/design_system.hpp"
#include "adapters/ui/sdl/i18n.hpp"
#include "adapters/ui/sdl/launch_guards.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace xs::screens {

using namespace ui;
using namespace ui::tok;

// ---------------------------------------------------------------------------------------------
// Sign in (1:1 XDS Device Pairing sheet with Arched Cloud X mark + real scannable QR code)
// ---------------------------------------------------------------------------------------------
std::string display_uri(std::string uri) {
    for (const char *p : {"https://", "http://", "www."})
        if (uri.rfind(p, 0) == 0) uri.erase(0, std::strlen(p));
    return uri;
}

void sign_in(Ui &ui, const SignIn &s, double t) {
    const int W = ui.width(), H = ui.height();
    const SafeInsets safe = ui.safe_insets();
    const int usable_w = std::max(320, W - safe.left - safe.right);
    stage_bg(ui);
    ui.radial_wash(0, 0, W, H, 0.50f, 0.16f, 0.45f, 0.58f, Color{0, 135, 70, 96});

    // Centered 136x136 monochrome white Arched Cloud X mark.
    brand_mark(ui, W / 2 - 68, 96 + safe.top, 136);

    const char *page_title =
        s.portable_form_factor ? T("Sign in to Xbox") : T("Sign in on another device");
    fit_text(ui, page_title, W / 2, 240 + safe.top, kTypePageTitle, 32, usable_w - 80, kText, Weight::Bold,
             Align::Center);

    // Centered elevated sheet; grows slightly when one-tap browser sign-in button is shown.
    const bool show_browser_btn = s.can_open_browser && !s.code.empty();
    const int pw = std::min(960, usable_w - 96);
    const int ph = show_browser_btn ? 500 : 464;
    const int px = safe.left + (usable_w - pw) / 2;
    const int py = 336 + safe.top;
    ds::sheet_panel(ui, px, py, pw, ph, kRadiusDialog, kOverlay, 160, kHairline);

    const std::string base_uri = s.uri.empty() ? "https://www.microsoft.com/link" : s.uri;
    const std::string url = display_uri(base_uri);
    const int lx = px + 60;
    const int qr_size = std::min(256, std::max(180, pw / 3 - 20));
    const int left_w = std::max(240, pw - 120 - qr_size - 84);
    const int line1_y = py + (show_browser_btn ? 52 : 58);
    const int line2_y = py + (show_browser_btn ? 98 : 110);

    fit_text_raw(ui, std::string(T("1. Go to ")) + url, lx, line1_y, kTypeTitle, 18, left_w, kTextSoft,
                 Weight::Regular);
    fit_text(ui, T("2. Enter this code on your phone or PC:"), lx, line2_y, kTypeTitle, 18, left_w,
             muted_color(ui), Weight::Regular);

    // High-contrast device pairing code box r=16.
    const int code_x = lx, code_y = py + (show_browser_btn ? 150 : 170);
    const int code_w = std::min(440, left_w), code_h = show_browser_btn ? 104 : 108;
    ui.rounded(code_x, code_y, code_w, code_h, kRadiusCard, kSurfaceRaised);
    ui.rounded_outline(code_x, code_y, code_w, code_h, kRadiusCard, 2, kAccentCta);
    if (s.code.empty()) {
        ui.spinner(code_x + 48, code_y + code_h / 2, 18, t, kAccentHighlight);
        fit_text(ui, T("Requesting code\xE2\x80\xA6"), code_x + 84,
                 vcenter(ui, code_y, code_h, kTypeBody, Weight::Regular), kTypeBody, 16, code_w - 104,
                 kTextSoft, Weight::Regular);
    } else {
        fit_text_raw(ui, s.code, code_x + code_w / 2, vcenter(ui, code_y, code_h, 48, Weight::Bold), 48,
                     28, code_w - 32, kAccentHighlight, Weight::Bold, Align::Center);
    }

    if (show_browser_btn) {
        const int btn_x = lx, btn_y = py + 278, btn_w = code_w, btn_h = 66;
        const bool hov = ui.hover(hit::kSignInOpenBrowser, btn_x, btn_y, btn_w, btn_h);
        const bool focused = (!s.can_cancel || s.focus == 0);
        ui.rounded(btn_x, btn_y, btn_w, btn_h, kRadiusCard,
                   (focused || hov) ? kAccentCtaHover : kAccentCta);
        ui.icon(Icon::Globe, btn_x + 36, btn_y + btn_h / 2, 24, kText);
        fit_text(ui, T("Sign in in browser"), btn_x + btn_w / 2 + 12,
                 vcenter(ui, btn_y, btn_h, kTypeTitle, Weight::Bold), kTypeTitle, 16, btn_w - 88, kText,
                 Weight::Bold, Align::Center);
        if (focused || hov) {
            ds::focus_ring(ui, btn_x, btn_y, btn_w, btn_h, kRadiusCard, 1.0f, kFocusRing);
        }
    }

    // Waiting status / browser feedback / expiry timer / error below code (and button).
    const int sy = py + (show_browser_btn ? 372 : 312);
    if (!s.error.empty()) {
        ui.icon(Icon::Warning, lx + 16, sy + 20, 24, kDangerText);
        draw_wrapped(ui, s.error, lx + 44, sy + 4, kTypeBody, left_w - 44, 4, kDangerText, Weight::Regular,
                     Align::Left, 3);
    } else if (!s.code.empty()) {
        ui.spinner(lx + 16, sy + 20, 14, t, kAccentHighlight);
        const char *msg = s.browser_opened
                              ? (s.code_copied ? T("Code copied, finish sign-in in browser")
                                               : T("Opened in browser"))
                              : T("Waiting for approval");
        const int secs = std::max(0, static_cast<int>(s.seconds_left));
        char time_buf[32];
        snprintf(time_buf, sizeof time_buf, "%d:%02d", secs / 60, secs % 60);
        const int tw = ui.measure_raw(time_buf, kTypeCaption, Weight::Bold) + 26;
        const int chip_x = lx + left_w - tw;
        const int msg_w = std::max(120, chip_x - (lx + 42) - 12);
        fit_text(ui, msg, lx + 42, sy + 6, kTypeBody, 13, msg_w, kText, Weight::Regular);
        ui.rounded(chip_x, sy + 2, tw, 36, kRadiusPill, kSurfaceRaised);
        ui.text_raw(time_buf, chip_x + tw / 2, vcenter(ui, sy + 2, 36, kTypeCaption, Weight::Bold),
                    kTypeCaption, kText, Weight::Bold, Align::Center);
    } else {
        ui.spinner(lx + 16, sy + 20, 14, t, kAccentHighlight);
        fit_text(ui, T("Preparing your sign-in code\xE2\x80\xA6"), lx + 42, sy + 6, kTypeBody, 16,
                 left_w - 42, muted_color(ui), Weight::Regular);
    }

    // Right column: real scannable QR code + "Or scan QR code".
    const int qr_x = px + pw - 60 - qr_size;
    const int qr_y = py + (show_browser_btn ? 88 : 76);
    if (!s.code.empty()) {
        if (!ui.qr(signin_qr_url(base_uri, s.code), qr_x, qr_y, qr_size)) {
            ui.rounded(qr_x, qr_y, qr_size, qr_size, kRadiusCard, kStage);
            ui.text(T("QR unavailable"), qr_x + qr_size / 2, qr_y + qr_size / 2 - 12, kTypeBody,
                    muted_color(ui), Weight::Regular, Align::Center);
        }
    } else {
        ui.rounded(qr_x, qr_y, qr_size, qr_size, kRadiusCard, kSurfaceRaised);
        ui.spinner(qr_x + qr_size / 2, qr_y + qr_size / 2, 28, t, kAccentHighlight);
    }
    fit_text(ui, T("Or scan QR code"), qr_x + qr_size / 2, qr_y + qr_size + 18, kTypeCaption, 14,
             qr_size + 40, muted_color(ui), Weight::Regular, Align::Center);

    if (s.can_cancel) {
        const char *back_hint =
            (s.portable_form_factor && !s.hint_pad) ? T("Cancel") : T("Press Back to return");
        const int bh = 48;
        const int tw = ui.measure_raw(back_hint, kTypeMeta, Weight::Regular);
        const int bw = std::clamp(tw + 76, 260, pw);
        const int bx = (W - bw) / 2;
        const int by = py + ph + 32;
        const bool hov = ui.hover(hit::kSignInCancel, bx, by, bw, bh);
        const bool focused = (!show_browser_btn || s.focus == 1);
        ui.rounded(bx, by, bw, bh, kRadiusPill, (focused || hov) ? kGlassButtonHover : kGlassButton);
        ui.rounded_outline(bx, by, bw, bh, kRadiusPill, 1, kHairline);
        ui.icon(Icon::ChevronLeft, bx + 28, by + bh / 2, 20, kTextSoft);
        fit_text_raw(ui, back_hint, bx + 48, vcenter(ui, by, bh, kTypeMeta, Weight::Regular), kTypeMeta,
                     15, bw - 68, kTextSoft, Weight::Regular);
        if (focused && show_browser_btn) {
            ds::focus_ring(ui, bx, by, bw, bh, kRadiusPill, 1.0f, kFocusRing);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Busy (Exact play.xbox.com provisioning-screen-container) & Error
// ---------------------------------------------------------------------------------------------
void log_panel(Ui &ui, const std::vector<std::string> &lines, int x, int y, int w, int max_lines) {
    const int n = std::min<int>(static_cast<int>(lines.size()), max_lines);
    if (n <= 0) return;
    const int lh = scaled(28);
    const int h = scaled(46) + n * lh + scaled(14);
    const int pad_x = scaled(20);
    ui.rounded(x, y, w, h, kRadiusCard, kCard);
    ui.rounded_outline(x, y, w, h, kRadiusCard, 1, kHairline);
    ui.text(T("Activity"), x + pad_x, y + scaled(12), scaled(16), muted_color(ui), Weight::Bold);
    int ly = y + scaled(44);
    for (int i = static_cast<int>(lines.size()) - n; i < static_cast<int>(lines.size()); i++) {
        fit_text_raw(ui, lines[static_cast<size_t>(i)], x + pad_x, ly, scaled(16), scaled(13), w - 2 * pad_x,
                     kTextSoft, Weight::Regular, Align::Left);
        ly += lh;
    }
}

void busy(Ui &ui, const std::string &title, const std::string &detail, double t,
          const std::vector<std::string> &log_lines, const BusyContext *ctx) {
    (void)log_lines;
    const int W = ui.width(), H = ui.height(), CX = W / 2;
    const bool fluid = ctx ? ctx->fluid : true;
    const bool remote = ctx && ctx->is_remote_play;
    const bool cloud_launch = !remote && ctx && (!ctx->display_name.empty() || ctx->hero_art);
    const bool launch = cloud_launch || remote;
    stage_bg(ui);

    const char *head = title.empty() ? T("One moment") : T(title.c_str());
    const std::string translated_detail =
        detail.empty() ? std::string{} : std::string(T(detail.c_str()));

    if (!launch) {
        // Generic non-launch Busy (sign-in / profile fetch): Arched Cloud X mark + comet progress bar.
        ui.radial_wash(0, 0, W, H, 0.50f, 0.25f, 0.45f, 0.50f, Color{0, 135, 70, 72});
        brand_mark(ui, CX - 68, 300, 136);
        fit_text(ui, head, CX, 468, kTypePageTitle, 28, W - 240, kText, Weight::Bold, Align::Center);
        if (!translated_detail.empty() && translated_detail != head) {
            fit_text_raw(ui, translated_detail, CX, 532, kTypeTitle, 18, W - 320, muted_color(ui),
                         Weight::Regular, Align::Center);
        }
        const ui::IndeterminateSweepSegment seg = ui::evaluate_indeterminate_sweep(t, fluid);
        ui.indeterminate_comet_bar(CX - 340, 608, 680, 12, seg.start, seg.end);
        return;
    }

    // Exact play.xbox.com provisioning-screen-container:
    // 1. Unobstructed full-bleed 16:9 hero art (Cloud) or subtle green top wash + faint console silhouette.
    if (!remote && ctx->hero_art) {
        ui.image_cover(ctx->hero_art, 0, 0, W, H);
    } else if (!remote) {
        ui.radial_wash(-32, 0, W + 64, H + 36, 0.50f, 0.08f, 0.65f, 0.55f, Color{0, 135, 70, 92});
    } else {
        ui.radial_wash(-32, 0, W + 64, H + 36, 0.50f, 0.08f, 0.65f, 0.55f, Color{86, 106, 87, 118});
        ui.icon(console_type_icon(ctx->console_type), CX, 328, 136, Color{255, 255, 255, 24});
    }

    // 2. Bottom-only fade starting at y=594 (55%) to solid #060709 by y=857..1080.
    ui.vertical_fade(0, 0, W, H, kStage, 594.0f / 1080.0f, 772.0f / 1080.0f, 857.0f / 1080.0f, 0, 178, 255);

    // 3. Top-left focusable frosted glass OpenXCloud Guide button [32+safe.left, 32+safe.top, 65, 65] r=12.
    const SafeInsets safe = ui.safe_insets();
    const int bx = 32 + safe.left, by = 32 + safe.top, bs = 65;
    const bool guide_hov = ui.hover(hit::kBusyGuide, bx, by, bs, bs);
    ui.vertical_gradient_rounded(bx, by, bs, bs, kRadiusIcon, Color{72, 78, 88, 228},
                                 Color{37, 40, 44, 238});
    ui.rounded_outline(bx, by, bs, bs, kRadiusIcon, 1, kGlassBorderBright);
    brand_mark(ui, bx + (bs - 38) / 2, by + (bs - 38) / 2, 38);
    if (ctx->guide_focused || guide_hov) {
        ds::focus_ring(ui, bx, by, bs, bs, kRadiusIcon, 1.0f, kFocusRing);
    }

    // 4. Bottom-anchored loader container relative to H and safe margins.
    const int m_l = 80 + safe.left;
    const int m_r = 80 + safe.right;
    const int cw = std::max(320, W - m_l - m_r);
    const int y_primary = H - 224 - safe.bottom;
    const int y_secondary = H - 178 - safe.bottom;
    const int y_bar = H - 128 - safe.bottom;
    const int y_queue = H - 96 - safe.bottom;
    const std::string raw_queue = ctx->queue_detail;
    const std::string queue_detail = !raw_queue.empty() ? std::string(T(raw_queue.c_str())) : std::string{};
    std::string primary_status;
    std::string secondary_status;
    if (remote) {
        const std::string target =
            ctx->display_name.empty() ? std::string(T("Xbox console")) : ctx->display_name;
        const bool waking = title.find("Waking") != std::string::npos ||
                            detail.find("Waking") != std::string::npos ||
                            detail.find("Standby") != std::string::npos;
        primary_status = std::string(T(waking ? "Waking up " : "Connecting to ")) + target + "...";
        secondary_status = !translated_detail.empty()
                               ? translated_detail
                               : std::string(T(waking ? "Connecting to your console in Connected Standby..."
                                                      : "Establishing direct stream..."));
    } else {
        primary_status = ctx->display_name.empty()
                             ? (!queue_detail.empty() ? std::string(T("Waiting in cloud queue...")) : std::string(head))
                             : (std::string(T("Launching ")) + ctx->display_name + "...");
        if (!queue_detail.empty()) {
            secondary_status = T("Finding an available cloud server...");
        } else {
            secondary_status = !translated_detail.empty() && translated_detail != primary_status
                                   ? translated_detail
                                   : std::string(T("Preparing your cloud gaming session..."));
        }
    }

    int secondary_max_w = cw;
    if (!remote && ctx->remaining_playtime_seconds > 0) {
        const std::string playtime = format_remaining_ui(ctx->remaining_playtime_seconds);
        if (!playtime.empty()) {
            const int pw = ui.measure_raw(playtime, kTypeTitle, Weight::Bold);
            ui.text_raw(playtime, W - m_r, y_secondary, kTypeTitle, kText, Weight::Bold, Align::Right);
            secondary_max_w = std::max(240, cw - pw - 48);
        }
    }

    fit_text_raw(ui, primary_status, m_l, y_primary, kTypeSection, 22, cw, kText, Weight::Bold);
    fit_text_raw(ui, secondary_status, m_l, y_secondary, kTypeTitle, 18, secondary_max_w, muted_color(ui),
                 Weight::Regular);

    // 5. Full-width pure-white pill progress bar with soft leading comet glow.
    ui::LaunchProgress progress =
        ui::evaluate_launch_progress(ctx->is_remote_play, title, detail, ctx->queue_detail);
    float bar_p = (ctx->progress >= 0.0f) ? ctx->progress : progress.progress;
    bar_p = std::clamp(bar_p, 0.06f, 1.0f);
    ui.comet_progress_bar(m_l, y_bar, cw, 16, bar_p);

    // 6. Live cloud queue wait-time indicator cleanly below the monotonic progress bar.
    if (!remote && !queue_detail.empty()) {
        std::string wait_line;
        if (raw_queue.rfind("Estimated wait", 0) == 0 || raw_queue.rfind("Queue position", 0) == 0 ||
            raw_queue.rfind("Waiting in cloud queue", 0) == 0) {
            wait_line = queue_detail;
        } else {
            wait_line = std::string(T("Waiting in cloud queue")) + " (" + queue_detail + ")";
        }
        ui.icon(Icon::Clock, m_l + 12, y_queue + 12, 20, kAccentHighlight);
        fit_text_raw(ui, wait_line, m_l + 32, y_queue, kTypeMeta, 15, cw - 32, kTextSoft, Weight::Bold);
    }
}

void error(Ui &ui, const std::string &title, const std::string &message,
           const std::vector<std::string> &log_lines, const char *ok_label, const char *alt_label,
           int focus) {
    const int W = ui.width(), H = ui.height(), CX = W / 2;
    const SafeInsets safe = ui.safe_insets();
    stage_bg(ui);
    const bool logs = !log_lines.empty();

    const int sw = std::min(logs ? 1160 : 780, std::max(320, W - safe.left - safe.right - 64));
    const int sh = std::min(logs ? 780 : 480, std::max(320, H - safe.top - safe.bottom - 64));
    const int sx = safe.left + (W - safe.left - safe.right - sw) / 2;
    const int sy = safe.top + (H - safe.top - safe.bottom - sh) / 2;
    ds::sheet_panel(ui, sx, sy, sw, sh, kRadiusDialog, kOverlay, 200, kGlassBorderBright);

    const int pad = 48;
    ui.icon(Icon::Warning, sx + pad + 20, sy + 64, 38, kDanger);
    fit_text(ui, title.empty() ? T("Something went wrong") : T(title.c_str()), sx + pad + 56, sy + 44,
             kTypeSection, 24, sw - 2 * pad - 60, kText, Weight::Bold);

    const int after = draw_wrapped(ui, T(message.c_str()), sx + pad, sy + 116, kTypeTitle, sw - 2 * pad, 6,
                                   muted_color(ui), Weight::Regular, Align::Left, logs ? 3 : 4);
    if (logs) {
        log_panel(ui, log_lines, sx + pad, after + 24, sw - 2 * pad, 7);
    }

    const char *ok = ok_label && *ok_label ? ok_label : "Try again";
    const char *alt = alt_label && *alt_label ? alt_label : nullptr;
    const int bh = 63;
    if (!alt) {
        const int bw = sw - 2 * pad;
        const int by = sy + sh - pad - bh;
        const bool hov = ui.hover(hit::kErrorOk, sx + pad, by, bw, bh);
        ui.rounded(sx + pad, by, bw, bh, kRadiusIcon, hov ? kAccentCtaHover : kAccentCta);
        fit_text(ui, T(ok), CX, vcenter(ui, by, bh, kTypeTitle, Weight::Bold), kTypeTitle, 18, bw - 32,
                 kText, Weight::Bold, Align::Center);
        ds::focus_ring(ui, sx + pad, by, bw, bh, kRadiusIcon, 1.0f, kFocusRing);
        return;
    }

    const int gap = 16;
    const int by2 = sy + sh - pad - bh;
    const int by1 = by2 - gap - bh;
    const int bw = sw - 2 * pad;
    const bool f_ok = focus == 0;
    const bool hov_ok = ui.hover(hit::kErrorOk, sx + pad, by1, bw, bh);
    ui.rounded(sx + pad, by1, bw, bh, kRadiusIcon, f_ok || hov_ok ? kAccentCtaHover : kAccentCta);
    fit_text(ui, T(ok), CX, vcenter(ui, by1, bh, kTypeTitle, Weight::Bold), kTypeTitle, 18, bw - 32, kText,
             Weight::Bold, Align::Center);
    if (f_ok) ds::focus_ring(ui, sx + pad, by1, bw, bh, kRadiusIcon, 1.0f, kFocusRing);

    const bool f_alt = focus == 1;
    const bool hov_alt = ui.hover(hit::kErrorAlt, sx + pad, by2, bw, bh);
    ui.rounded(sx + pad, by2, bw, bh, kRadiusIcon, f_alt || hov_alt ? kGlassButtonHover : kGlassButton);
    ui.rounded_outline(sx + pad, by2, bw, bh, kRadiusIcon, 1, Color{107, 117, 132, 64});
    fit_text(ui, T(alt), CX, vcenter(ui, by2, bh, kTypeTitle, Weight::Bold), kTypeTitle, 18, bw - 32, kText,
             Weight::Bold, Align::Center);
    if (f_alt) ds::focus_ring(ui, sx + pad, by2, bw, bh, kRadiusIcon, 1.0f, kFocusRing);
}

}  // namespace xs::screens
