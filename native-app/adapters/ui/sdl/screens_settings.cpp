// XDS Full-Screen Two-Pane Settings: 456px #17191B left rail + #060709 right pane with
// grouped r=20 XDS setting cards, smooth toggles/steppers, contextual right-side help card
// positioned clear of live PiP, and notify-only Update Available QR modal.
#include "adapters/ui/sdl/screens_internal.hpp"
#include "adapters/ui/sdl/design_system.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>
#include "adapters/ui/sdl/i18n.hpp"
#include "core/application/update_check.hpp"

namespace xs::screens {

using namespace ui;
using namespace ui::tok;

const char *setting_group_label(int group) {
    static const char *const names[] = {"Audio & video", "Streaming", "Input", "Account"};
    return T(names[std::clamp(group, 0, 3)]);
}

namespace {

Icon setting_group_icon(int group) {
    switch (std::clamp(group, 0, 3)) {
        case 0: return Icon::Audio;
        case 1: return Icon::Wifi;
        case 2: return Icon::Controller;
        case 3: return Icon::Info;
        default: return Icon::Settings;
    }
}

void draw_stepper_slider(Ui &ui, int x, int y, int w, int h, float norm, const std::string &value,
                         bool focused, bool editing) {
    const float p = std::clamp(norm, 0.0f, 1.0f);
    const int label_w = 124;
    const int arrow_pad = editing ? 24 : 0;
    const int track_x = x + arrow_pad;
    const int track_w = std::max(72, w - label_w - 14 - arrow_pad * 2);
    const int track_h = editing ? kSettingsSliderH + 2 : kSettingsSliderH;
    const int track_y = y + (h - track_h) / 2;
    if (editing) {
        ui.icon(Icon::ChevronLeft, x + 10, y + h / 2, 18, kAccentHighlight);
        ui.icon(Icon::ChevronRight, track_x + track_w + 14, y + h / 2, 18, kAccentHighlight);
    }
    ui.progress_bar(track_x, track_y, track_w, track_h, p,
                    editing ? Color{255, 255, 255, 64} : Color{255, 255, 255, 36},
                    editing ? kAccentHighlight : (focused ? kAccentCtaHover : kAccentCta));
    const int knob = editing ? kSettingsSliderThumb + 4 : kSettingsSliderThumb;
    const int kx = std::clamp(track_x + static_cast<int>(std::lround(track_w * p)) - knob / 2,
                              track_x, track_x + track_w - knob);
    const int ky = y + (h - knob) / 2;
    ui.rounded(kx, ky, knob, knob, knob / 2, kText);
    if (editing) ui.rounded_outline(kx, ky, knob, knob, knob / 2, 2, kAccentCta);
    fit_text_raw(ui, value, x + w, vcenter(ui, y, h, kTypeCaption, Weight::Bold), kTypeCaption, 14,
                 label_w, editing ? kAccentHighlight : (focused ? kText : kTextSoft), Weight::Bold,
                 Align::Right);
}

}  // namespace

void draw_toggle(Ui &ui, int x, int y, bool on) {
    const int sw = kSettingsToggleW, sh = kSettingsToggleH;
    ui.rounded(x, y, sw, sh, sh / 2, on ? kAccentCta : Color{58, 62, 70, 255});
    const int knob = sh - 8;
    const int margin = 4;
    const int kx = on ? x + sw - knob - margin : x + margin;
    ui.rounded(kx, y + margin, knob, knob, knob / 2, kText);
}

struct SettingRowLayout {
    int index = -1;
    int y = 0;
    int h = 0;
    bool toggle = false;
    bool slider = false;
    WrappedLines label_lines;
};

void settings_window(Ui &ui, const std::vector<SettingRow> &rows, const SettingsState &v, bool interactive,
                     float progress = 1.0f) {
    const int W = ui.width(), H = ui.height();
    const SafeInsets safe = ui.safe_insets();
    const float p = motion::clamp01(progress);
    const int slide_y = static_cast<int>(std::lround((1.0f - p) * 20.0f));
    const int usable_w = std::max(320, W - safe.left - safe.right);
    // Keep help card hidden below 1720px usable width so list_w >= 676 always separates label & slider.
    const bool show_help = usable_w >= 1720;
    const int lw = (show_help ? kSettingsLeftW : std::max(280, usable_w * 28 / 100)) + safe.left;

    // 1. Base surface + left navigation rail.
    ui.fill(0, 0, W, H, kStage);
    ui.fill(0, slide_y, lw, H, kSidebar);
    ui.fill(lw - 1, slide_y, 1, H, kHairline);

    ui.text(T("Settings"), safe.left + 44, slide_y + 56, kTypePageTitle, kText, Weight::Bold);

    const int cat_y0 = slide_y + 152;
    const int cat_h = 64, cat_gap = 12;
    for (int g = 0; g < kSettingCategories; g++) {
        const int rx = safe.left + 36, ry = cat_y0 + g * (cat_h + cat_gap), rw = lw - safe.left - 72;
        const bool selected = v.category == g;
        const bool focused = v.category_focus && selected;
        const bool hov = interactive && ui.hover(hit::kSettingCategoryBase + g, rx, ry, rw, cat_h);
        if (focused) {
            ui.rounded(rx, ry, rw, cat_h, kRadiusIcon, kGlassButtonHover);
        } else if (selected) {
            ui.rounded(rx, ry, rw, cat_h, kRadiusIcon, Color{255, 255, 255, 20});
        } else if (hov) {
            ui.rounded(rx, ry, rw, cat_h, kRadiusIcon, Color{255, 255, 255, 10});
        }
        if (selected) {
            ui.rounded(rx + 4, ry + 16, 4, 32, 2, kAccentHighlight);
        }
        const Color col = (focused || selected || hov) ? kText : muted_color(ui);
        ui.icon(setting_group_icon(g), rx + 36, ry + cat_h / 2, 26, col);
        fit_text(ui, setting_group_label(g), rx + 66,
                 vcenter(ui, ry, cat_h, kTypeBody, selected ? Weight::Bold : Weight::Regular), kTypeBody,
                 16, rw - 82, col, selected ? Weight::Bold : Weight::Regular);
        if (focused) ds::focus_ring(ui, rx, ry, rw, cat_h, kRadiusIcon, 1.0f, kFocusRing);
    }

    // 2. Right Detail Pane heading + Close X.
    const int right_pad = 52 + safe.right;
    const int list_x = lw + 64;
    const int hx = W - right_pad - 424;
    const int list_w = show_help ? std::max(360, hx - 48 - list_x)
                                 : std::max(360, W - right_pad - list_x);
    const int close_s = 56, close_x = W - right_pad - close_s, close_y = slide_y + 52;
    const bool hov_close = interactive && ui.hover(hit::kSettingClose, close_x, close_y, close_s, close_s);
    if (hov_close) ui.rounded(close_x, close_y, close_s, close_s, kRadiusPill, kGlassButtonHover);
    ui.icon(Icon::Close, close_x + close_s / 2, close_y + close_s / 2, 24, hov_close ? kText : kTextSoft);

    fit_text(ui, setting_group_label(v.category), list_x, slide_y + 60, kTypePageTitle, 28,
             close_x - list_x - 24, kText, Weight::Bold);

    // 3. Grouped XDS setting cards (r=20, #1E2023 rest / #25282C focused + 1px hairline).
    std::vector<SettingRowLayout> layout;
    layout.reserve(rows.size());
    int row_y = slide_y + 156;
    const int row_gap = 14;
    for (int i = 0; i < static_cast<int>(rows.size()); i++) {
        const SettingRow &row = rows[static_cast<size_t>(i)];
        if (row.group != v.category) continue;
        SettingRowLayout item;
        item.index = i;
        item.toggle = row.toggle;
        item.slider = !row.action && !row.toggle && row.value_index >= 0 && row.value_count > 1;
        const int control_reserve = item.slider ? 344 : (item.toggle ? 120 : 210);
        const int label_w = std::max(240, list_w - 56 - control_reserve);
        item.label_lines = wrap_lines(ui, T(row.label.c_str()), kTypeTitle, label_w, Weight::Bold);
        const int label_h = wrap_height(ui, item.label_lines, kTypeTitle, 4, Weight::Bold);
        item.h = std::max(84, label_h + 36);
        item.y = row_y;
        row_y += item.h + row_gap;
        layout.push_back(std::move(item));
    }

    for (const auto &item : layout) {
        const SettingRow &row = rows[static_cast<size_t>(item.index)];
        const bool focused = !v.category_focus && v.focus == item.index;
        const bool editing_row = focused && v.editing && !row.action && !row.toggle;
        const bool hov =
            interactive && ui.hover(hit::kSettingRowBase + item.index, list_x, item.y, list_w, item.h);
        const bool danger = row.label == "Sign out";

        ui.rounded(list_x, item.y, list_w, item.h, 20, focused || hov ? kSurfaceRaised : kCard);
        ui.rounded_outline(list_x, item.y, list_w, item.h, 20, 1,
                           editing_row ? alpha(kAccentHighlight, 160) : kHairline);

        const int label_h = wrap_height(ui, item.label_lines, kTypeTitle, 4, Weight::Bold);
        draw_text_lines(ui, item.label_lines, list_x + 28, item.y + (item.h - label_h) / 2, kTypeTitle, 4,
                        danger ? kDangerText : kText, Weight::Bold);

        const int cy = item.y + item.h / 2;
        if (item.toggle) {
            draw_toggle(ui, list_x + list_w - 88, cy - kSettingsToggleH / 2, row.value == "On");
        } else if (item.slider) {
            const int count = std::max(2, row.value_count);
            const int idx = std::clamp(row.value_index, 0, count - 1);
            const float norm = static_cast<float>(idx) / static_cast<float>(count - 1);
            draw_stepper_slider(ui, list_x + list_w - 328, cy - 18, 300, 36, norm, T(row.value.c_str()),
                                focused, editing_row);
        } else {
            const std::string val = row.value.empty() ? std::string(T("Open")) : std::string(T(row.value.c_str()));
            const int arrow_room = editing_row ? 44 : 0;
            const int cw = std::clamp(ui.measure_raw(val, kTypeCaption, Weight::Bold) + 40 + arrow_room,
                                      116 + arrow_room, 260);
            const int chip_x = list_x + list_w - 28 - cw;
            const int chip_y = cy - 22;
            const Color chip_bg =
                editing_row ? kAccentCta
                            : (focused ? (danger ? kDanger : kAccentCta)
                                       : (hov ? kGlassButtonHover : kGlassButton));
            ui.rounded(chip_x, chip_y, cw, 44, kRadiusPill, chip_bg);
            if (editing_row) {
                ui.rounded_outline(chip_x, chip_y, cw, 44, kRadiusPill, 2, kAccentHighlight);
                ui.icon(Icon::ChevronLeft, chip_x + 18, cy, 18, kText);
                ui.icon(Icon::ChevronRight, chip_x + cw - 18, cy, 18, kText);
            }
            fit_text_raw(ui, val, chip_x + cw / 2, vcenter(ui, chip_y, 44, kTypeCaption, Weight::Bold),
                         kTypeCaption, 14, cw - 20 - arrow_room, kText, Weight::Bold, Align::Center);
        }

        if (focused) {
            ds::focus_ring(ui, list_x, item.y, list_w, item.h, 20, 1.0f,
                           editing_row ? kAccentHighlight : kFocusRing);
        }
    }

    // 4. Right-side contextual Help Card (exact [1444,156,424,384] at W=1920), hidden on narrow tablets.
    const int sel = std::clamp(v.focus, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    if (show_help && !rows.empty()) {
        const int hy = slide_y + 156, hw = W - right_pad - hx, hh = 384;
        ui.rounded(hx, hy, hw, hh, 24, kSidebar);
        ui.rounded_outline(hx, hy, hw, hh, 24, 1, kHairline);
        ui.icon(Icon::Info, hx + 38, hy + 42, 26, kAccentHighlight);
        fit_text(ui, T(rows[static_cast<size_t>(sel)].label.c_str()), hx + 62, hy + 28, kTypeBody, 16,
                 hw - 86, kText, Weight::Bold);
        draw_wrapped(ui, T(rows[static_cast<size_t>(sel)].help.c_str()), hx + 28, hy + 82, kTypeBody,
                     hw - 56, 8, muted_color(ui), Weight::Regular, Align::Left, 8);
    }
}

namespace update_dialog {
bool two_buttons(int kind) {
    return kind == kAvailable || kind == kNetworkError || kind == kServerError;
}

const char *primary_action_label(int kind, bool supports_store_update) {
    switch (kind) {
        case kAvailable: return supports_store_update ? "Open Homebrew Channel" : "Open releases";
        case kNetworkError:
        case kServerError: return "Try again";
        default: return "Close";
    }
}
}  // namespace update_dialog

ModalDialogSpec update_dialog_spec(const SettingsState &v) {
    ModalDialogSpec spec;
    const std::string version =
        v.update_latest_version.empty() ? std::string(app_version()) : v.update_latest_version;
    spec.primary = T(update_dialog::primary_action_label(v.update_dialog, v.supports_store_update));
    if (update_dialog::two_buttons(v.update_dialog)) spec.secondary = T("Close");
    switch (v.update_dialog) {
        case update_dialog::kChecking:
            spec.title = T("Checking for updates");
            spec.body = T("Checking the latest published release.");
            spec.icon = Icon::Info;
            spec.icon_color = kAccentHighlight;
            spec.spinner = true;
            break;
        case update_dialog::kUpToDate:
            spec.title = T("Up to date");
            spec.body = i18n::tr_format("You have the latest version, {version}.", version);
            spec.icon = Icon::Check;
            spec.icon_color = kAccentHighlight;
            break;
        case update_dialog::kAvailable:
            spec.title = T("Update available");
            spec.body = i18n::tr_format("Update {version} available", version);
            spec.icon = Icon::Info;
            spec.icon_color = kAccentHighlight;
            if (!v.update_release_notes.empty()) {
                spec.details_title = T("What's new");
                spec.details = v.update_release_notes;
            }
            if (application::is_release_page_url(v.update_dialog_url)) spec.qr_url = v.update_dialog_url;
            spec.qr_note = T(v.supports_store_update
                                 ? "Scan the QR code or open Homebrew Channel to update."
                                 : "Scan the QR code or install the new .wgt from your PC.");
            break;
        case update_dialog::kNetworkError:
            spec.title = T("Couldn\xE2\x80\x99t check for updates");
            spec.body = T("Check your internet connection and try again.");
            spec.icon = Icon::Warning;
            spec.icon_color = kWarning;
            break;
        case update_dialog::kServerError:
            spec.title = T("Couldn\xE2\x80\x99t check for updates");
            spec.body = T("The update server returned an unexpected response. Try again later.");
            spec.icon = Icon::Warning;
            spec.icon_color = kWarning;
            break;
        case update_dialog::kBrowserError:
            spec.title = T("Couldn\xE2\x80\x99t open the browser");
            spec.body = T("Update through Homebrew Channel on your TV instead.");
            spec.icon = Icon::Warning;
            spec.icon_color = kWarning;
            if (application::is_release_page_url(v.update_dialog_url)) spec.qr_url = v.update_dialog_url;
            spec.qr_note = T(v.supports_store_update
                                 ? "Scan the QR code or open Homebrew Channel to update."
                                 : "Scan the QR code or install the new .wgt from your PC.");
            break;
        default: break;
    }
    return spec;
}

const char *rollback_instruction_key(std::string_view platform_id) {
    if (platform_id == "android") {
        return "Uninstall OpenXCloud first (Android blocks downgrades), then install an older APK from Releases.";
    }
    if (platform_id == "webos") {
        return "Install an older IPK from Releases via Homebrew Channel or webOS Dev Manager.";
    }
    if (platform_id == "tizen") {
        return "Sideload an older WGT package from Releases.";
    }
    return "Download an older package from Releases and follow your platform's install steps.";
}

ModalDialogSpec rollback_dialog_spec(const SettingsState &v) {
    ModalDialogSpec spec;
    const std::string raw_ver = v.rollback_version.empty() ? std::string(app_version()) : v.rollback_version;
    const std::string display_ver = (!raw_ver.empty() && raw_ver[0] != 'v' && raw_ver[0] != 'V' &&
                                     raw_ver != "dev")
                                        ? ("v" + raw_ver)
                                        : raw_ver;
    spec.title = T("Previous versions");
    spec.body = i18n::tr_format("Current version: {version}", display_ver);
    spec.icon = v.rollback_browser_error ? Icon::Warning : Icon::Reset;
    spec.icon_color = v.rollback_browser_error ? kWarning : kAccentHighlight;
    if (application::is_releases_list_url(application::kReleasesListUrl)) {
        spec.qr_url = application::kReleasesListUrl;
    }
    spec.qr_note = v.rollback_browser_error
                       ? std::string(T("Couldn't open browser. Scan the QR code instead."))
                       : std::string(T(rollback_instruction_key(v.rollback_platform)));
    if (v.supports_browser_open) {
        spec.primary = T("Open Releases");
        spec.secondary = T("Close");
    } else {
        spec.primary = T("Close");
    }
    return spec;
}

void settings(Ui &ui, const std::vector<SettingRow> &rows, const SettingsState &v, const Home *backdrop,
              const Shell *backdrop_shell, double t, MotionState *motion) {
    (void)backdrop;
    (void)backdrop_shell;
    const bool confirm = v.confirm_action != 0;
    const bool update_modal = v.update_dialog != update_dialog::kNone;
    const bool rollback_modal = v.rollback_dialog;
    const bool diag_modal = v.diagnostics_dialog;
    const bool modal = confirm || update_modal || rollback_modal || diag_modal;
    const float op = (motion && !modal) ? motion->overlay_progress(t) : 1.0f;

    ui.set_hover_enabled(!modal);
    settings_window(ui, rows, v, !modal, op);

    if (confirm) {
        ui.set_hover_enabled(true);
        const bool signout = v.confirm_action == 1;
        if (signout)
            draw_confirm_modal(ui, "Sign out?", "This TV will forget your account.", "Sign out",
                               v.dialog_focus, Icon::SignOut, true);
        else
            draw_confirm_modal(ui, "Restore defaults?",
                               "Resets video, audio, controller, and UI settings to defaults. Your Xbox sign-in stays intact.",
                               "Reset", v.dialog_focus, Icon::Reset, false);
    } else if (update_modal) {
        ui.set_hover_enabled(true);
        ModalDialogSpec spec = update_dialog_spec(v);
        const int focus = update_dialog::two_buttons(v.update_dialog) ? (v.update_dialog_focus == 1 ? 1 : 0) : 0;
        draw_modal_dialog(ui, spec, focus, t);
    } else if (rollback_modal) {
        ui.set_hover_enabled(true);
        ModalDialogSpec spec = rollback_dialog_spec(v);
        const int focus = v.supports_browser_open ? (v.rollback_dialog_focus == 1 ? 1 : 0) : 0;
        draw_modal_dialog(ui, spec, focus, t);
    } else if (diag_modal) {
        ui.set_hover_enabled(true);
        ModalDialogSpec spec;
        spec.title = T("Diagnostics");
        spec.primary = T("Close");
        spec.icon = Icon::Info;
        spec.icon_color = kAccentHighlight;
        spec.footer_note = T("No personal or account data is shown.");
        size_t pos = 0;
        while (pos <= v.diagnostics_text.size() && spec.body_lines.size() < 12) {
            const size_t nl = v.diagnostics_text.find('\n', pos);
            const std::string line = nl == std::string::npos ? v.diagnostics_text.substr(pos)
                                                             : v.diagnostics_text.substr(pos, nl - pos);
            if (!line.empty()) spec.body_lines.push_back(line);
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
        draw_modal_dialog(ui, spec, 0, t);
    }
}

}  // namespace xs::screens
