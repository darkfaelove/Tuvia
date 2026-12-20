/* GPL-3.0-only. The bottom-corner "..." popup and the firmware-style
 * settings it opens: app preferences (language, region, video and thumbnail
 * quality), About, notification choices, quality and speed pickers. */
#include "paf_ui/probe_internal.h"

namespace vt_probe {

void close_player_options() {
    if (!player_options) return;
    if (quality_picker_pending && job == PB_QUALITY_LIST) { pb_cancel(); discard_result = true; }
    quality_picker_pending = false;
    player_options->FindChild("popup_panel")->Hide(common::transition::Type_Popup4);
    player_options = nullptr;
    Plugin::PageCloseParam params;
    params.fade = true;
    params.fade_time_ms = 160;
    plugin->PageClose("player_options", params);
    if (home_options) home->SetActivate(true);
    else if (media_page()) media_page()->SetActivate(true);
    home_options = false;
}

void open_player_options() {
    auto *watch=media_page() ? media_page() : home;
    if (!watch || player_options || vt_settings_active()) return;
    home_options = media_page() == nullptr;
    if (shorts_visible) reset_short_pager();
    Plugin::PageOpenParam params;
    params.overwrite_draw_priority = 8;
    params.graphics_flag = 0x80;
    player_options = plugin->PageOpen("player_options", params);
    if (!player_options) return;
    watch->SetActivate(false);
    auto *popup = player_options->FindChild("popup_panel");
    const bool left_corner = !shorts_portrait && (home_options || shorts_visible);
    // Turn only the bubble artwork around its vertical axis for the left corner.
    set_widget_rotation(popup->FindChild("popup_background"),
        {0, left_corner ? 1.0f : 0.0f, 0, left_corner ? 0.0f : 1.0f});
    if (shorts_portrait) {
        auto *dimmer = player_options->FindChild("popup_dismiss");
        dimmer->SetSize(VT_SHORTS_PORTRAIT_WIDTH, VT_SHORTS_PORTRAIT_HEIGHT, 0);
        rotate_shorts_canvas(dimmer, true);
        popup->SetPos(112, -340, 0);
    } else popup->SetPos(left_corner ? -252 : 252, 43, 0);
    player_options->SetEventCallback(ui::Scene::CB_SCENE_ONCANCEL, back);
    bind(player_options, "popup_dismiss", 507);
    bind(player_options, "popup_quality", home_options ? 540 : 505);
    bind(player_options, "popup_speed", home_options ? 542 : 506);
    label(player_options, "popup_quality", vt_str(home_options ? S_SETTINGS : S_QUALITY_TITLE));
    label(player_options, "popup_speed", vt_str(home_options ? (logged_in ? S_SIGN_OUT : S_SIGN_IN) : S_PLAYBACK_SPEED));
    indicator(player_options, "popup_quality_busy", false);
    if (!home_options && watch_local_itag) {
        player_options->FindChild("popup_quality")->SetActivate(false);
        player_options->FindChild("popup_quality")->Hide();
        player_options->FindChild("popup_speed")->SetPos(0, 0, 0);
        popup->SetSize(252, 76, 0);
    }
    player_options->FindChild("popup_panel")->Show(common::transition::Type_Popup4);
}

void show_settings_error() {
    if (search_box) label(info, "search_status", vt_settings_error());
    else if (info) {
        label(info, "info_title", vt_str(S_SETTINGS));
        label(info, "info_body", vt_settings_error());
    } else show_info(vt_str(S_SETTINGS), vt_settings_error());
}

void settings_closed(int command) {
    if (settings_parent) settings_parent->SetActivate(true);
    settings_parent = nullptr;
    if (watch) set_controls_visible(controls_before_settings);
    set_infobar(!fullscreen);
    if (command == confirm_unsubscribe_action)
        queue_subscription_change(unsubscribe_channel_id, PB_SUBSCRIPTION_REMOVE);
    unsubscribe_channel_id[0] = 0;
    if (command == confirm_unsubscribe_action) return;
    if (command == VT_SETTINGS_FAILED) show_settings_error();
    else if (command > 0) action(0, nullptr, nullptr, reinterpret_cast<void *>(static_cast<intptr_t>(command)));
}

void show_native_settings(const char *title, const char *description,
                          const VtSettingChoice *choices, unsigned count,
                          const VtSettingList *lists, unsigned list_count, VtSettingsClosed changed = nullptr,
                          const VtSettingsAbout *about = nullptr) {
    if (vt_settings_active()) return;
    if (search_box && search_box->IsEditing()) search_box->EndEdit();
    if (shorts_visible && (shorts_motion.active || shorts_swipe.dragging || shorts_waiting)) reset_short_pager();
    if (!watch && !info && (home_settle.active || home_swipe.dragging)) cancel_home_pager();
    settings_parent = info ? info : watch ? watch : home;
    controls_before_settings = controls_visible;
    if (vt_settings_open(title, description, choices, count, settings_closed, lists, list_count, changed, about)) {
        settings_parent->SetActivate(false);
        if (watch && !info) set_controls_visible(false);
    } else {
        settings_parent = nullptr;
        vt_paf_log("Firmware settings could not be opened");
        show_settings_error();
    }
}

void native_choices(const char *title, const char *description, const VtSettingChoice *choices, unsigned count) {
    show_native_settings(title, description, choices, count, nullptr, 0);
}

void native_picker(const char *title, const char *description, const char *row,
                   const VtSettingChoice *choices, unsigned count, int selected) {
    const VtSettingList list = {row, choices, count, selected};
    show_native_settings(title, description, nullptr, 0, &list, 1);
}

const char *preference_title(int setting) {
    switch (setting) {
    case PB_PREF_LANGUAGE: return vt_str(S_ROW_LANGUAGE);
    case PB_PREF_REGION: return vt_str(S_ROW_REGION);
    case PB_PREF_VIDEO: return vt_str(S_PREF_VIDEO_QUALITY);
    case PB_PREF_THEME: return vt_str(S_PREF_THEME);
    default: return vt_str(S_PREF_THUMBNAIL_QUALITY);
    }
}

constexpr int thumbnail_widths[] = {120, 320, 480};

// The language list offers Automatic and the languages whose catalogue is
// complete; rows map to VtLangChoice through this list, not by position.
unsigned language_rows(VtLangChoice *rows) {
    unsigned count = 0;
    for (int lang = VT_LANG_AUTO; lang < VT_LANG_CHOICE_COUNT; ++lang) {
        if (!vt_lang_available(static_cast<VtLangChoice>(lang))) continue;
        if (rows) rows[count] = static_cast<VtLangChoice>(lang);
        ++count;
    }
    return count;
}

unsigned preference_option_count(int setting) {
    switch (setting) {
    case PB_PREF_LANGUAGE: return language_rows(nullptr);
    case PB_PREF_REGION: return yt_region_count();
    case PB_PREF_VIDEO: return PB_QUALITY_COUNT + 1;
    case PB_PREF_THEME: return VT_THEME_COUNT;
    default: return sizeof thumbnail_widths / sizeof *thumbnail_widths;
    }
}

VtSettingList preference_list(int setting, VtSettingChoice *options, char (&resolution)[PB_QUALITY_COUNT][8]) {
    const int command = preference_choice + setting * preference_choice_stride;
    const int current = pb_preference(setting);
    const unsigned count = preference_option_count(setting);
    int selected = -1;
    if (setting == PB_PREF_LANGUAGE) {
        VtLangChoice rows[VT_LANG_CHOICE_COUNT];
        language_rows(rows);
        for (unsigned i = 0; i < count; ++i) {
            options[i] = {vt_lang_label(rows[i]), command + static_cast<int>(i)};
            if (rows[i] == current) selected = static_cast<int>(i);
        }
    } else if (setting == PB_PREF_REGION) {
        for (unsigned i = 0; i < count; ++i) options[i] = {yt_region_at(i)->label, command + static_cast<int>(i)};
        selected = current;
    } else if (setting == PB_PREF_VIDEO) {
        options[0] = {vt_str(S_LANG_AUTOMATIC), command};
        selected = current == 0 ? 0 : -1;
        for (int i = 0; i < PB_QUALITY_COUNT; ++i) {
            snprintf(resolution[i], sizeof resolution[i], "%dp", pb_quality_levels[i]);
            options[i + 1] = {resolution[i], command + i + 1};
            if (current == pb_quality_levels[i]) selected = i + 1;
        }
    } else if (setting == PB_PREF_THEME) {
        const char *labels[] = {vt_str(S_THEME_LIGHT), vt_str(S_THEME_DARK)};
        for (unsigned i = 0; i < count; ++i) {
            options[i] = {labels[i], command + static_cast<int>(i)};
            if (current == static_cast<int>(i)) selected = static_cast<int>(i);
        }
    } else {
        const char *labels[] = {vt_str(S_THUMB_LOW),
            vt_str(S_THUMB_STANDARD), vt_str(S_THUMB_HIGH)};
        for (unsigned i = 0; i < count; ++i) {
            options[i] = {labels[i], command + static_cast<int>(i)};
            if (current == thumbnail_widths[i]) selected = static_cast<int>(i);
        }
    }
    return {preference_title(setting), options, count, selected};
}

void choose_preference(int command) {
    const int setting = (command - preference_choice) / preference_choice_stride;
    const int index = (command - preference_choice) % preference_choice_stride;
    if (setting < PB_PREF_LANGUAGE || setting > PB_PREF_THEME || index < 0 ||
        static_cast<unsigned>(index) >= preference_option_count(setting)) return;
    int value = index;
    if (setting == PB_PREF_LANGUAGE) {
        VtLangChoice rows[VT_LANG_CHOICE_COUNT];
        language_rows(rows);
        value = rows[index];
    } else if (setting == PB_PREF_VIDEO) {
        value = index ? pb_quality_levels[index - 1] : 0;
    } else if (setting == PB_PREF_THUMBNAIL) {
        value = thumbnail_widths[index];
    }
    pending_preference_values[setting] = value;
    pending_preferences |= 1u << setting;
}

void show_app_settings() {
    if (pending_preferences || job == PB_PREFERENCE) return;
    VtSettingChoice options[preference_rows][preference_choice_stride];
    VtSettingList lists[preference_rows];
    char resolution[PB_QUALITY_COUNT][8];
    for (unsigned row = 0; row < preference_rows; ++row) {
        const int setting = PB_PREF_LANGUAGE + static_cast<int>(row);
        if (preference_option_count(setting) > preference_choice_stride) return;
        lists[row] = preference_list(setting, options[row], resolution);
    }
    // "Version 01.xx" above the credits. Tapping this text 20 times opens the
    // hidden Debug menu.
    static char version[64], about_body[256];
    snprintf(version, sizeof version, vt_str(S_ABOUT_VERSION), "01.00 b1");
    snprintf(about_body, sizeof about_body, "%s\n%s", version, vt_str(S_ABOUT_VIDEO_COUNTS));
    const VtSettingsAbout about = {vt_str(S_ABOUT_TITLE), about_body, debug_unlock_taps, debug_menu_action};
    // Leaving is the PS button; Settings offers a reset instead (confirmed first).
    const VtSettingChoice clear = {vt_str(S_CLEAR_DATA), clear_data_action};
    show_native_settings(vt_str(S_SETTINGS), "", &clear, 1,
                         lists, preference_rows, choose_preference, &about);
}

void show_debug_menu() {
    const VtSettingChoice choices[] = {{vt_str(S_OFF), demo_mode_off_action}, {vt_str(S_ON), demo_mode_on_action}};
    native_picker(vt_str(S_DEBUG_MENU), "", vt_str(S_DEMO_MODE), choices, 2,
                  pb_demo_mode() ? 1 : 0);
}

void show_notification_choices(const SubscriptionView &view) {
    if (!logged_in || view.state != YT_SUBSCRIPTION_ACTIVE || !view.channel_id[0] ||
        pending_subscription_change.channel_id[0] || job == PB_SUBSCRIBE || vt_settings_active()) return;
    snprintf(notification_channel_id, sizeof notification_channel_id, "%s", view.channel_id);
    const VtSettingChoice choices[] = {
        {vt_str(S_NOTIFY_ALL), notification_choice + YT_NOTIFY_ALL},
        {vt_str(S_NOTIFY_PERSONALIZED), notification_choice + YT_NOTIFY_PERSONALIZED},
        {vt_str(S_NOTIFY_NONE), notification_choice + YT_NOTIFY_NONE}
    };
    const int selected = view.notification == YT_NOTIFY_ALL ? 0 : view.notification == YT_NOTIFY_PERSONALIZED ? 1 :
        view.notification == YT_NOTIFY_NONE ? 2 : -1;
    native_picker(vt_str(S_NOTIFICATIONS), "", vt_str(S_NOTIFY_FREQUENCY), choices, 3, selected);
}

void show_quality_rows() {
    VtSettingChoice choices[PB_QUALITY_COUNT];
    char names[PB_QUALITY_COUNT][16];
    unsigned count = 0;
    int selected = -1;
    for (int i = 0; i < PB_QUALITY_COUNT; ++i) {
        const int resolution = pb_quality_levels[i];
        if (!(quality_list_mask & (1u << i))) continue;
        snprintf(names[count], sizeof names[count], "%dp", resolution);
        if (pb_quality() == resolution) selected = count;
        choices[count] = {names[count], 600 + i};
        ++count;
    }
    if (count) native_picker(vt_str(S_QUALITY_TITLE), "", vt_str(S_ROW_QUALITY), choices, count, selected);
    else menu(vt_str(S_QUALITY_TITLE), vt_str(S_NO_MORE_RESOLUTIONS), vt_str(S_DONE), 499);
}

void quality_options() {
    if (!player_options || !media_page() || watch_local_itag || media_busy() || video_pending() || !pb_player()) return;
    if (pb_stream_info()->is_live) {
        close_player_options();
        menu(vt_str(S_QUALITY_TITLE), vt_str(S_LIVE_QUALITY), vt_str(S_DONE), 499);
    } else if (quality_list_ready) {
        close_player_options();
        show_quality_rows();
    } else if (!quality_picker_pending) {
        quality_picker_pending = true;
        player_options->FindChild("popup_quality")->SetActivate(false);
        label(player_options, "popup_quality", "");
        indicator(player_options, "popup_quality_busy", true);
    }
}

void speed_options() {
    auto *watch=media_page();
    if (!watch || media_busy() || !pb_player()) return;
    static const int rates[] = {50, 75, 100, 125, 150, 175, 200};
    VtSettingChoice choices[7];
    char names[7][48];
    unsigned count = 0;
    bool live = pb_stream_info()->is_live;
    int selected = 0;
    for (int i = 0; i < 7; ++i) {
        if (live && rates[i] != 100) continue;
        snprintf(names[count], sizeof names[count], "%.2fx", rates[i] / 100.0);
        if ((live ? 100 : playback_speed) == rates[i]) selected = count;
        choices[count] = {names[count], 700 + i};
        ++count;
    }
    native_picker(vt_str(S_PLAYBACK), live ? vt_str(S_LIVE_NORMAL_SPEED) : "",
                  vt_str(S_PLAYBACK_SPEED), choices, count, selected);
}

} // namespace vt_probe
