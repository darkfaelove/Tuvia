/* GPL-3.0-only. Native PAF frontend.
 * RCO describes layout/styles; PAF owns focus, touch, scrolling and list cells.
 * No nontrivial static objects: weak PAF imports become valid only after load.
 */
#include "paf_ui/probe_internal.h"
#include "app.h"
#include "data_reset.h"

// Sony PAF uses 32-bit enums. VitaSDK defaults to short enums, which moves
// Surface's stride field onto a texture scale float and undersizes the object.
static_assert(sizeof(ImageMode) == 4, "PAF requires -fno-short-enums");
static_assert(sizeof(ImageOrder) == 4, "PAF requires 32-bit image-order enums");
static_assert(sizeof(paf::graph::Surface::SurfaceType) == 4, "PAF Surface ABI mismatch");
static_assert(sizeof(paf::graph::Surface::MemClass) == 4, "PAF Surface ABI mismatch");

static_assert(sizeof(paf::Plugin::InitParam) == 0x94, "PAF plugin InitParam ABI mismatch");
static_assert(offsetof(paf::Plugin::InitParam, module_file) == 0x68, "PAF module_file offset mismatch");
static_assert(sizeof(paf::Plugin::PageOpenParam) == 0x2c, "PAF page animation parameter ABI mismatch");
static_assert(offsetof(paf::Plugin::PageOpenParam, transition_type) == 0x1c, "PAF page transition offset mismatch");
static_assert(sizeof(paf::Plugin::PageCloseParam) == 0x10, "PAF page close parameter ABI mismatch");

extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 256 * 1024;
}

// PAF classes use its allocator. C backend/newlib allocation stays separate.
void *operator new(size_t size) { return sce_paf_malloc(size); }
void *operator new[](size_t size) { return sce_paf_malloc(size); }
void operator delete(void *ptr) noexcept { sce_paf_free(ptr); }
void operator delete[](void *ptr) noexcept { sce_paf_free(ptr); }

namespace vt_probe {
Plugin *plugin;
ui::Scene *home;
ui::Scene *watch;
yt_video_t watch_open_video;
PlaybackBookmark watch_open_bookmark, shorts_open_bookmark;
bool watch_open_pending, watch_open_remember_source, watch_return_previous;
uint64_t watch_entry_until;
bool watch_close_pending;
uint64_t home_return_until;
ui::Scene *info;
ui::Scene *player_options;
bool home_options;
ui::Scene *post_image_viewer;
uint64_t post_image_generation;
constexpr int post_image_action = 65000, post_image_back_action = 543;
VtPullRefresh pull_refresh;
int refresh_kind;
bool refresh_busy;
ui::Widget *refresh_canvas;
ui::ListView *refresh_viewport;
VtLiveBadge live_badge;
VtLiveClock live_clock;
bool live_controls_dvr;
VtLiveWindow live_drag_window;
int live_badge_kind;
uint64_t broadcast_retry_at;
bool quality_picker_pending, quality_list_ready;
unsigned quality_list_mask;
ui::Scene *settings_parent;
bool controls_visible = true, controls_before_settings;
ui::Scene *auth_parent;
bool auth_dialog, controls_before_auth;
bool share_dialog, controls_before_share;
bool video_rating_written;
ui::Scene *share_parent;
yt_video_actions_t video_actions;
char notice_title[64], notice_body[512];
int observed_download_state;
uint64_t observed_download_generation;
uint64_t actions_next;
int playback_speed = 100;
ui::ListView *grid;
ui::ScrollBar *home_scrollbar;
int home_destination, home_category;
int home_category_pending = -1;
HomePane home_panes[2];
uint64_t feed_generation, page_job_generation;
int home_front, pager_target = -1;
float pager_offset;
VtHomeSettle home_settle;
VtHomeFlight home_flight;
VtVideoFeed category_cache[5];
const yt_video_list_t empty_home_feed = {};
bool category_valid[5], category_error[5], category_busy[5];
char category_errors[5][256];
int category_error_pending = -1;
int job_category = -1;
VtHomeSwipe home_swipe;
uint64_t home_swipe_click_until;
unsigned watch_layout_check;
unsigned watch_layout_trace;
bool watch_details_failed;
bool watch_details_touched, watch_restore_top;
HeaderFade home_header_fade, account_header_fade, channel_header_fade;
HeaderFade *active_header_fade;
ui::Widget *header_gradient;
bool fullscreen;
int fullscreen_request;
bool comments;
VtWatchPager watch_pager;
int watch_tab_pending = -1;

yt_comment_t *comment_items[2];
int comment_count[2];
unsigned comment_lines[2][comment_limit], comment_measure[2][comment_limit];
char comment_tokens[2][YT_COMMENT_TOKEN_MAX];
bool comment_loaded[2], comment_replies, comments_newest, comment_loading, comment_error;
bool comment_requested, comment_busy_visible, comment_page_busy, related_attempted, related_failed, watch_info_needed;
bool watch_details_needed;
PbRequest comment_request, comment_retry;
uint64_t comment_generation;
ui::Scene *comment_dialog_parent;
bool controls_before_comment;
VtVideoFeed feeds[first_channel_group];
yt_video_t selected_video;
ui::ListItem *cells[feed_groups][VT_PAGED_VIDEO_LIMIT];
intrusive_ptr<graph::Surface> *thumbs;
intrusive_ptr<graph::Surface> *video_surface;
FrameTexture *frame_textures;
unsigned frame_slot;
uint64_t video_pts;
bool video_uploaded;
bool video_failed, video_busy_visible;
uint64_t last_video_frame_at;
bool video_logged;
int job;
bool shorts_visible, shorts_portrait, shorts_rotate_pending;
VtShortsLoad shorts_load;
bool thumb_failed[feed_groups][VT_PAGED_VIDEO_LIMIT];
bool image_worker;
bool media_busy() { return (shorts_visible && shorts_load.pending) || job == PB_OPEN || job == PB_STOP || job == PB_SEEK || job == PB_QUALITY || job == PB_LIVE_EDGE; }
bool mutation(int kind) { return kind == PB_RATE || kind == PB_DOWNLOAD || kind == PB_SUBSCRIBE || kind == PB_PREFERENCE; }
bool logged_in, seeking, leaving, quitting, auth_wait, discard_result;
uint64_t cancel_download_generation;
ui::Widget *cancel_download_parent;
bool controls_before_download_dialog;
ui::Widget *account_page;
ui::ListView *account_history_strip;
ui::Widget *account_history_right_fade;
int account_history_fade_alpha;
ui::ListItem *account_preview_cards[PB_HISTORY_PREVIEW_COUNT];
intrusive_ptr<graph::Surface> *account_preview_textures;
AccountRow account_rows[account_row_count];
SavedLibrary *saved_library;
SavedPage saved_page;
size_t SavedLibrary::count() const { return saved_page == SavedPage::Playlists ? playlists.size() : rows.size(); }
int watch_local_itag, watch_open_local_itag;
yt_account_profile_t account_profile;
HistoryPreview history_preview;
yt_video_t account_history[PB_HISTORY_PREVIEW_COUNT];
int account_history_count;
bool account_profile_needed, account_history_needed, account_rows_native, account_open_channel;
bool account_banner_info_needed, account_banner_image_needed, account_overlay_visible = true;
char account_banner_url[YT_AVATAR_URL_MAX];
uint64_t account_banner_generation;
bool account_preview_pending[PB_HISTORY_PREVIEW_COUNT];
uint64_t account_history_revision;
struct WatchHistoryProgress {
    char id[YT_VIDEO_ID_LEN];
    uint64_t start, end, sampled_at, next_report, duration;
};
WatchHistoryProgress watch_history_progress;
PbRequest pending_watch_report;
uint64_t watch_history_session, watch_report_retry_after;
int watch_report_failures;
uint64_t auth_next, auth_deadline, status_next;
int auth_interval;
PbRequest queued, last_feed;
bool has_queued;
PbStartupQueue startup;
bool shorts_stop_pending, shorts_stop_started, shorts_has_deferred;
PbRequest shorts_deferred;
yt_video_list_t shorts_feed;
int shorts_index=-1, shorts_pending=-1, shorts_comment_rows[2];
bool shorts_fetching, shorts_more_needed;
unsigned shorts_description_measure;
bool shorts_title_expanded, shorts_title_measuring, shorts_info_touched;
char shorts_full_title[512];
char shorts_description_text[YT_DESCRIPTION_MAX];
ui::ListItem *shorts_info_widget;
float shorts_info_height=444;
char shorts_sequence[YT_CONTINUATION_MAX];
VtShortsSwipe shorts_swipe;
VtHomeSettle shorts_motion;
int shorts_motion_target=-1, shorts_preview_index=-2;
float shorts_page_offset;
bool shorts_waiting, shorts_wait_was_playing, shorts_preview_busy;
char shorts_preview_video_id[YT_VIDEO_ID_LEN];
uint64_t shorts_tap_until;
yt_channel_list_t subscription_channels;
bool subscription_channels_needed, subscription_channels_loaded;
int subscription_selected=-1, subscription_pending=-2, subscription_cells;
constexpr int home_card_avatar_action = 12000;
ui::Widget *channel_page, *channel_hero, *channel_hero_parent;
float channel_hero_scroll;
yt_channel_profile_t channel_profile;
ChannelTab channel_tabs[channel_tab_count + 1];
yt_channel_row_t channel_rows[YT_CHANNEL_INFO - YT_CHANNEL_PLAYLISTS + 1][channel_row_limit];
ChannelPane channel_panes[2];
int channel_front, channel_tab_pending = -1, channel_row_pending = -1;
int channel_target = -1, channel_preview = -1, channel_job_tab = -1;
bool channel_visible, channel_banner_needed;
bool channel_profile_visible;
uint64_t channel_session, channel_generation, channel_click_until;
VtHomeSwipe channel_swipe;
VtHomeSettle channel_settle;
VtHomeFlight channel_flight;
int channel_flight_origin;
char channel_id[YT_CHANNEL_ID_LEN], channel_playlist_id[YT_PLAYLIST_ID_MAX], channel_playlist_title[YT_CHANNEL_POST_MAX];
ChannelLocation channel_open_pending;
PreviousPageEntry previous_pages[24];
size_t previous_page_count;
yt_video_t home_card_author;
uint64_t home_card_author_generation;
bool home_card_author_lookup_needed;
SubscriptionView channel_subscription, media_subscription;
char unsubscribe_channel_id[YT_CHANNEL_ID_LEN];
char notification_channel_id[YT_CHANNEL_ID_LEN];
unsigned pending_preferences;
int pending_preference_values[PB_PREF_THEME + 1];
bool preferences_need_refresh;
SubscriptionChange pending_subscription_change;
SearchView *search_view;
bool shorts_result_pending;
yt_video_t shorts_result_video;
ui::TextBox *search_box;
PbSearchHistory search_history;
char search_text[VT_SEARCH_QUERY_CAPACITY];
constexpr int search_submit_action = 240;
constexpr int search_history_action = 9000;
constexpr int back_action = 201;
int search_pending = -1;
uint64_t search_entry_until;

void set_infobar(bool visible) {
    visible = visible && !shorts_portrait;
    int result = sceAppMgrSetInfobarState(
        visible ? SCE_APPMGR_INFOBAR_VISIBILITY_VISIBLE : SCE_APPMGR_INFOBAR_VISIBILITY_INVISIBLE,
        SCE_APPMGR_INFOBAR_COLOR_BLACK, SCE_APPMGR_INFOBAR_TRANSPARENCY_OPAQUE);
    if (result < 0) {
        char trace[96];
        snprintf(trace, sizeof trace, "System infobar visibility=%d failed 0x%08x", visible, static_cast<unsigned>(result));
        vt_paf_log(trace);
    }
}

void tick(void *);
void update_comment_panel();
void replace_feed(int group, const yt_video_list_t &videos);
void replace_feed(int group, const VtVideoFeed &videos);
void ensure_category(int index, bool force = false);
void open_watch(const yt_video_t &video, bool remember_source = false, PlaybackBookmark bookmark = {}, int local_itag = 0);
void action_icon(const char *, const char *, bool);
void rebuild_channel_strip();
void reset_watch_pager();
void draw_watch_pager();
void poll_watch_pager();
void draw_pull_refresh();

void select_subscription(int index);
ui::Scene *media_page() { return watch ? watch : shorts_visible ? home : nullptr; }
int home_group() { return home_panes[home_front].group; }
VtVideoFeed &home_videos() { return feeds[home_group()]; }
HomePane &pane_for_group(int group) { return home_panes[group == 2 ? 1 : 0]; }

void details_drag(int32_t, ui::Handler *, ui::Event *, void *) {
    watch_details_touched = true;
    watch_restore_top = false;
}


paf::wstring wide(const char *text) {
    // UTF-8 -> UTF-16 without newlib wchar APIs (-fshort-wchar).
    wchar_t out[512]; size_t length = 0;
    const unsigned char *p = reinterpret_cast<const unsigned char *>(text);
    while (*p && length + 2 < 512) {
        unsigned cp = *p++, need = 0;
        if (cp >= 0xF0 && cp <= 0xF4) { cp &= 7; need = 3; }
        else if (cp >= 0xE0 && cp <= 0xEF) { cp &= 15; need = 2; }
        else if (cp >= 0xC2 && cp <= 0xDF) { cp &= 31; need = 1; }
        else if (cp >= 0x80) { out[length++] = wchar_t(0xFFFD); continue; }
        bool valid = true;
        for (unsigned i = 0; i < need; ++i) {
            if ((*p & 0xC0) != 0x80) { valid = false; break; }
            cp = (cp << 6) | (*p++ & 63);
        }
        // Invisible format characters common in titles (the U+FE0F after an
        // emoji, zero-width joiners and spaces, bidi marks, BOM) have no glyph
        // in the console fonts and would draw as "_".
        if (valid && ((cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0x200B && cp <= 0x200F) ||
                      (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x2064) || cp == 0xFEFF))
            continue;
        if (!valid || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            out[length++] = wchar_t(0xFFFD);
        else if (cp > 0xFFFF) {
            cp -= 0x10000;
            out[length++] = wchar_t(0xD800 + (cp >> 10));
            out[length++] = wchar_t(0xDC00 + (cp & 1023));
        } else out[length++] = wchar_t(cp);
    }
    out[length] = 0;
    return paf::wstring(out);
}

void label(ui::Widget *page, const char *id, const char *value) {
    auto *w = page->FindChild(id);
    if (w) w->SetString(wide(value));
}

void indicator(ui::Widget *page, const char *id, bool visible) {
    auto *widget = static_cast<ui::BusyIndicator *>(page->FindChild(id));
    if (!widget) return;
    widget->SetActivate(false);
    if (visible) { widget->Show(); widget->Start(); }
    else { widget->Stop(); widget->Hide(); }
}

void loading(ui::Widget *page, const char *id, bool &current, bool visible) {
    if (page && current != visible) {
        current = visible;
        indicator(page, id, visible);
    }
}

bool feed_request(int kind) {
    return kind == PB_INIT || kind == PB_HOME || kind == PB_SEARCH ||
        kind == PB_SUBS || kind == PB_HISTORY || kind == PB_CHANNEL_VIDEOS;
}

bool typed_search_request(int kind, int option) {
    return kind == PB_SEARCH && option >= YT_SEARCH_ALL && option < YT_SEARCH_FILTER_COUNT;
}

bool video_request(int kind) {
    return kind == PB_OPEN || kind == PB_SEEK || kind == PB_QUALITY || kind == PB_LIVE_EDGE;
}

bool video_pending() {
    return video_request(job) || (has_queued && video_request(queued.kind));
}

void update_loading() {
    draw_pull_refresh();
    for (auto &pane : home_panes) if (pane.root) {
        bool busy = pane.category >= 0 ? category_busy[pane.category] :
            (&pane == &home_panes[home_front] && (feed_request(job) || (has_queued && feed_request(queued.kind))));
        if (&pane==&home_panes[home_front] && (job==PB_INIT || (has_queued && queued.kind==PB_INIT))) busy=true;
        if (&pane == &home_panes[home_front] && home_card_author.video_id[0] && job == PB_HOME_CARD_AUTHOR)
            busy = true;
        loading(pane.root, "home_pager_busy", pane.busy, busy);
        loading(pane.root, "home_more_busy", pane.page_busy,
                job == PB_MORE && page_job_generation == pane.generation);
    }
    // Once a frame exists, the renderer owns stall/pause visibility below.
    // Do not stop/restart an active buffering animation on every update.
    if (video_pending() || (!video_uploaded && !video_failed))
        loading(media_page(), "video_busy", video_busy_visible, true);
    else if (video_failed) loading(media_page(), "video_busy", video_busy_visible, false);
}

const VtThemePalette *current_theme() {
    return vt_theme_palette(pb_preference(PB_PREF_THEME));
}

intrusive_ptr<graph::Surface> make_solid_surface(const VtThemeColor &c) {
    intrusive_ptr<graph::Surface> surface;
    surface = new graph::Surface(gutil::GetDefaultSurfacePool(),
        4, 4, ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
    if (!surface.get()) return surface;
    auto *pixels = static_cast<uint8_t *>(surface->Lock());
    if (!pixels) return surface;
    const uint8_t r = static_cast<uint8_t>(c.r * 255.0f + 0.5f);
    const uint8_t g = static_cast<uint8_t>(c.g * 255.0f + 0.5f);
    const uint8_t b = static_cast<uint8_t>(c.b * 255.0f + 0.5f);
    const uint8_t a = static_cast<uint8_t>(c.a * 255.0f + 0.5f);
    const int stride = surface->GetStride(0);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            auto *p = pixels + y * stride + x * 4;
            p[0] = r; p[1] = g; p[2] = b; p[3] = a;
        }
    }
    surface->Unlock();
    surface->TexFlush();
    return surface;
}

void tint_plane(ui::Widget *page, const char *id, const intrusive_ptr<graph::Surface> &tex) {
    if (!page || !tex.get()) return;
    if (auto *w = page->FindChild(id)) w->SetTexture(tex);
}

void tint_text(ui::Widget *page, const char *id, const VtThemeColor &c) {
    if (!page) return;
    if (auto *w = static_cast<ui::Text *>(page->FindChild(id)))
        w->SetStyleAttribute(graph::TextStyleAttribute_Color, 0, 0, math::v4(c.r, c.g, c.b, c.a));
}

void apply_theme_to_card(ui::Widget *item, bool suggested) {
    if (!item) return;
    const VtThemePalette *theme = current_theme();
    tint_text(item, "card_title", theme->text_primary);
    tint_text(item, "card_meta", theme->text_secondary);
    if (!suggested) tint_text(item, "card_channel", theme->text_secondary);
}

void paint_category(int index);
bool attach_header_gradient(HeaderFade &fade);

void apply_theme_to_home() {
    if (!home) return;
    const VtThemePalette *theme = current_theme();
    auto bg_tex = make_solid_surface(theme->background);
    auto surface_tex = make_solid_surface(theme->surface);
    auto divider_tex = make_solid_surface(theme->divider);
    tint_plane(home, "root", bg_tex);
    tint_plane(home, "rail", surface_tex);
    tint_plane(home, "rail_divider", divider_tex);
    tint_plane(home, "home_header_solid", bg_tex);
    tint_text(home, "home_status", theme->text_secondary);
    tint_text(home, "home_empty", theme->text_secondary);
    tint_text(home, "search_result_term", theme->text_primary);
    const char *captions[] = {"label_nav_home", "label_nav_shorts", "label_nav_subs", "label_nav_account"};
    for (int i = 0; i < 4; ++i)
        tint_text(home, captions[i], i + 1 == home_destination ? theme->accent : theme->nav_caption);
    paint_category(home_category);
    if (active_header_fade) {
        HeaderFade *prev = active_header_fade;
        active_header_fade = nullptr;
        attach_header_gradient(*prev);
    }
    for (int g = 0; g < first_channel_group; ++g) {
        for (int i = 0; i < feeds[g].count && i < VT_PAGED_VIDEO_LIMIT; ++i) {
            if (cells[g][i]) apply_theme_to_card(cells[g][i], g == 1);
        }
    }
}

void apply_theme_to_watch() {
    if (!watch) return;
    const VtThemePalette *theme = current_theme();
    auto bg_tex = make_solid_surface(theme->background);
    auto surface_tex = make_solid_surface(theme->surface);
    auto divider_tex = make_solid_surface(theme->divider);
    tint_plane(watch, "watch_root", bg_tex);
    tint_plane(watch, "watch_info_bg", surface_tex);
    tint_plane(watch, "watch_divider", divider_tex);
    tint_text(watch, "watch_title", theme->text_primary);
    tint_text(watch, "watch_channel", theme->text_primary);
    tint_text(watch, "watch_meta", theme->text_secondary);
    tint_text(watch, "watch_description", theme->text_secondary);
}

void text_color(ui::Widget *page, const char *id, bool selected) {
    auto *w = static_cast<ui::Text *>(page->FindChild(id));
    const VtThemePalette *theme = current_theme();
    const VtThemeColor &c = selected ? theme->text_primary : theme->text_secondary;
    // Native text range (0, 0), as used by NetStream. Font size lives in RCO.
    if (w) w->SetStyleAttribute(graph::TextStyleAttribute_Color, 0, 0,
                                math::v4(c.r, c.g, c.b, c.a));
}

void paint_category(int index) {
    const char *labels[] = {"label_all", "label_news", "label_podcasts", "label_music", "label_live"};
    home_category = index;
    for (int i = 0; i < 5; ++i) text_color(home, labels[i], i == index);
}

void show_search_result_query(bool visible) {
    auto *button = home->FindChild("search_result_query");
    button->SetActivate(visible);
    if (visible) {
        label(button, "search_result_term", search_text);
        button->Show();
    } else button->Hide();
    auto *filter = home->FindChild("search_result_filter");
    filter->SetActivate(visible);
    if (visible) filter->Show(); else filter->Hide();
}

void select_navigation(int destination, bool clear_history) {
    finish_subpage_push();
    // Personal page <-> History pushes like a Settings sub-page.
    const bool account_push = account_subpage_motion &&
        (destination == account_destination || destination == history_destination);
    vt_pull_refresh_reset(&pull_refresh);
    refresh_kind = 0;
    if (clear_history && search_view && destination != 0) {
        search_view->active = false;
        ++search_view->generation;
        shorts_result_pending = false;
    }
    close_saved_library();
    clear_home_card_author();
    if (clear_history) {
        previous_page_count = 0;
        watch_return_previous = false;
        channel_open_pending = {};
    }
    if (channel_visible) close_channel_view();
    if (shorts_visible && destination!=2) leave_shorts();
    home_destination = destination;
    if (destination == account_destination) {
        if (logged_in && !account_profile.name[0]) account_profile_needed = true;
        account_history_needed = logged_in;
    } else account_open_channel = false;
    show_search_result_query(false);
    auto *history_heading = home->FindChild("history_heading");
    if (destination == history_destination) history_heading->Show(); else history_heading->Hide();
    if (destination != 1) {
        home_category_pending = -1;
        category_error_pending = -1;
        cancel_home_pager();
    }
    const char *categories[] = {"tab_all", "tab_news", "tab_podcasts", "tab_music", "tab_live"};
    for (const char *id : categories) {
        auto *category = home->FindChild(id);
        category->SetActivate(destination == 1);
        if (destination == 1) category->Show(); else category->Hide();
    }
    const char *icons[] = {"icon_nav_home", "icon_nav_shorts", "icon_nav_subs", "icon_nav_account"};
    const char *captions[] = {"label_nav_home", "label_nav_shorts", "label_nav_subs", "label_nav_account"};
    const char *textures[] = {"icon_home", "icon_shorts", "icon_subscriptions", "icon_account"};
    for (int i = 0; i < 4; ++i) {
        bool selected = destination == i + 1 || (destination == history_destination && i == 3);
        char texture_id[48];
        snprintf(texture_id, sizeof texture_id, "%s%s", textures[i], selected ? "_selected" : "");
        home->FindChild(icons[i])->SetTexture(plugin->GetTexture(texture_id));
        text_color(home, captions[i], selected);
    }
    bool shorts=destination==2;
    if (shorts) {
        home->FindChild("home_header")->Hide();
        if (home_panes[home_front].root) home_panes[home_front].root->Hide();
    } else {
        home->FindChild("home_header")->Show();
        if (home_panes[home_front].root) {
            auto *pane = home_panes[home_front].root;
            if (destination == account_destination) {
                // Back from History: the push hides the pane when it ends.
                if (!account_push) pane->Hide();
                pane->SetActivate(false);
            } else { pane->Show(); pane->SetActivate(true); }
        }
    }
    auto *strip=home->FindChild("subscription_strip");
    strip->SetActivate(destination==3);
    if (destination==3) strip->Show(); else strip->Hide();
    auto *brand_cover=home->FindChild("subscription_brand_cover");
    brand_cover->SetActivate(destination==3);
    if (destination==3) brand_cover->Show(); else brand_cover->Hide();
    if (destination==3) home->FindChild("brand")->Hide(); else home->FindChild("brand")->Show();
    auto *panel=home->FindChild("shorts_root");
    if (shorts) { shorts_visible=true; panel->Show(); panel->SetActivate(true); home_footer(false); }
    else { panel->Hide(); panel->SetActivate(false); }
    if (destination == account_destination) {
        hold_header_fade();
        home->FindChild("home_header")->Hide();
        home->FindChild("home_status")->Hide();
    }
    update_account_page();
    if (account_push) start_subpage_push(nullptr, account_page, destination == history_destination,
        destination == account_destination ? home_panes[home_front].root : nullptr);
    update_search_visibility(true);
    show_main_bottom_corner(!home_return_until);
}

void record_category_request(int index) {
    const char *queries[] = {"", "news", "podcast", "music", "live"};
    last_feed = {}; last_feed.kind = index ? PB_SEARCH : PB_HOME; last_feed.option = 100 + index;
    snprintf(last_feed.text, sizeof last_feed.text, "%s", queries[index]);
}

void ensure_category(int index, bool force) {
    if (!startup.ready) return;
    if (has_queued && mutation(queued.kind)) return;
    if (index < 0 || index >= 5 || (!force && (category_valid[index] || category_error[index]))) return;
    if ((job && job_category == index) || (has_queued && queued.option == 100 + index && feed_request(queued.kind))) return;
    const char *queries[] = {"", "news", "podcast", "music", "live"};
    category_error[index] = false; category_busy[index] = true;
    fetch(index ? PB_SEARCH : PB_HOME, queries[index], 100 + index);
    if (index == home_category) record_category_request(index);
}

void set_home_front(int index) {
    home_front = index; grid = home_panes[index].list; home_scrollbar = home_panes[index].bar;
    if (home_scrollbar) { place_home_scrollbar(); scrollbar_check = 2; }
}

void bind_home_pane(int index, int category) {
    auto &pane = home_panes[index];
    if (pane.category == category) return;
    pane.category = category;
    if (category_valid[category]) replace_feed(pane.group, category_cache[category]);
    else replace_feed(pane.group, empty_home_feed);
    pane.list->FocusRect(math::v4(0, 0, 1, 1), nullptr);
}

void clear_home_transit(int index) {
    auto &pane = home_panes[index];
    pane.category=-1;
    // Dispose hidden transit bindings before avatar scheduling resumes.
    replace_feed(pane.group,empty_home_feed);
}

void draw_home_pager(float offset) {
    pager_offset = offset;
    if (home_flight.active) {
        VtHomeFlightFrame frame;
        vt_home_flight_frame(&home_flight,offset,category_page_width,&frame);
        for (int i=0; i<2; ++i) {
            // Transit pages use existing metadata only; no API/image requests.
            bind_home_pane(i,frame.category[i]);
            home_panes[i].root->SetPos(frame.x[i],0,0);
            home_panes[i].root->Show(); home_panes[i].root->SetActivate(false);
        }
        return;
    }
    auto &front = home_panes[home_front]; auto &back = home_panes[1-home_front];
    front.root->SetPos(offset, 0, 0);
    if (offset != 0) {
        back.root->Show(); back.root->SetActivate(false);
        back.root->SetPos(offset + (offset < 0 ? category_page_width : -category_page_width), 0, 0);
    } else back.root->Hide();
}

void prepare_neighbor(int target) {
    bind_home_pane(1-home_front,target);
    ensure_category(target);
}

void finish_home_settle() {
    bool flight=home_flight.active;
    if (home_flight.active) {
        set_home_front(vt_home_flight_destination(&home_flight));
        home_flight.active=0;
    } else if (pager_target >= 0) set_home_front(1-home_front);
    auto &front = home_panes[home_front]; auto &back = home_panes[1-home_front];
    const bool visible = !channel_visible && !shorts_visible && saved_page == SavedPage::Closed &&
        home_destination != account_destination && !search_results_active();
    front.root->SetPos(0,0,0);
    front.root->SetActivate(visible);
    if (visible) front.root->Show(); else front.root->Hide();
    back.root->Hide(); back.root->SetActivate(false);
    if (flight) clear_home_transit(1-home_front);
    pager_offset = 0; pager_target = -1;
    auto &videos = home_videos();
    bool error = front.category >= 0 && category_error[front.category];
    if (error) category_error_pending=front.category;
    label(home, "home_status", videos.count ? "" : error ? vt_str(S_ERR_LOAD_VIDEOS) : "");
    home_footer(visible && error);
}

void cancel_home_pager() {
    if (home_flight.active) {
        bind_home_pane(home_flight.origin_pane,home_flight.from);
        set_home_front(home_flight.origin_pane);
        home_flight.active=0;
        clear_home_transit(1-home_front);
    }
    home_settle.active = 0; pager_target = -1; pager_offset = 0;
    vt_home_swipe_reset(&home_swipe);
    if (!home_panes[home_front].root) return;
    if (home_panes[home_front].category >= 0) paint_category(home_panes[home_front].category);
    finish_home_settle();
}

void settle_home_pager(int target, float offset) {
    pager_target = target;
    if (target >= 0) { paint_category(target); record_category_request(target); }
    home_panes[home_front].root->SetActivate(false);
    home->FindChild("home_status")->Hide();
    float to = target < 0 ? 0 : offset < 0 ? -category_page_width : category_page_width;
    vt_home_settle_begin(&home_settle, offset, to, sceKernelGetProcessTimeWide());
    if (offset == to) { home_settle.active = 0; finish_home_settle(); }
}

void select_category(int index) {
    if (index < 0 || index >= 5) return;
    clear_home_card_author();
    if (index == home_category) { ensure_category(index, true); return; }
    if (!vt_home_flight_begin(&home_flight,&home_settle,home_category,index,
            home_front,category_page_width,sceKernelGetProcessTimeWide())) return;
    pager_target=index;
    paint_category(index); record_category_request(index);
    home->FindChild("home_status")->Hide();
    draw_home_pager(0);
    ensure_category(index);
}


SwipeTouch read_swipe_touch(const VtHomeSwipe &swipe) {
    namespace touch = inputdevice::touchscreen;
    SwipeTouch sample{0, swipe.pointer, false, false, swipe.last_x, swipe.last_y};
    for (int i=0; i<touch::MAX_REGION_NUM; ++i) {
        const touch::Data *point = nullptr; touch::GetData(touch::PORT_FRONT,i,&point);
        if (point && i == swipe.pointer && point->state == touch::Data::STATE_RELEASE) sample.released = true;
        if (point && (point->state == touch::Data::STATE_PRESS || point->state == touch::Data::STATE_MOVE)) {
            if (!sample.contacts) { sample.pointer=i; sample.pressed=point->state==touch::Data::STATE_PRESS; }
            ++sample.contacts;
        }
    }
    if (sample.contacts == 1 || (!sample.contacts && swipe.tracking)) {
        float x=sample.x, y=sample.y;
        if (touch::GetPointFromTopleft(touch::PORT_FRONT,sample.pointer,x,y)>=0) { sample.x=x; sample.y=y; }
    }
    return sample;
}

void poll_home_swipe() {
    if (vt_pull_refresh_owns(&pull_refresh)) { vt_home_swipe_reset(&home_swipe); return; }
    if (!home || !home->IsActivated() || home_destination != 1 || channel_visible || watch || info ||
        watch_close_pending || watch_return_previous || home_return_until || player_options || vt_dialog_active() ||
        vt_settings_active() || quitting || home_settle.active || job == PB_INIT || (has_queued && queued.kind == PB_INIT)) {
        if (home_swipe.dragging && !home_settle.active) cancel_home_pager();
        vt_home_swipe_reset(&home_swipe); return;
    }
    const auto touch = read_swipe_touch(home_swipe);
    bool was_dragging=home_swipe.dragging;
    uint64_t now=sceKernelGetProcessTimeWide();
    int step=vt_home_swipe_update(&home_swipe,touch.contacts,touch.pointer,touch.pressed,touch.x,touch.y,now,home_category,category_page_width);
    if (home_swipe.dragging || was_dragging) {
        home_swipe_click_until=now+120000; watch_open_pending=false;
        clear_home_card_author();
        float offset=home_swipe.offset;
        int target=home_category+(offset<0?1:-1);
        if (offset!=0 && target>=0 && target<5) prepare_neighbor(target);
        home_panes[home_front].root->SetActivate(false);
        home->FindChild("home_status")->Hide();
        draw_home_pager(offset);
        if (!touch.contacts || home_swipe.blocked) {
            if (step) play_page_swipe_sound();
            settle_home_pager(step ? home_category+step : -1,offset);
        }
    }
}

void rect(ui::Widget *w, float x, float y, float width, float height, float parent_w, float parent_h) {
    w->SetSize(width, height, 0);
    w->SetPos(x + width / 2 - parent_w / 2,
              parent_h / 2 - y - height / 2, 0);
}

// The video plane's style is plain white so a texture shows in its own
// colors; without one PAF fills the plane white. While nothing is decoded yet
// (loading, after a seek or stop) the plane is hidden so the black page shows.
void show_video_texture(ui::Widget *plane, const intrusive_ptr<graph::Surface> &texture) {
    if (!plane) return;
    plane->SetTexture(texture);
    if (texture.get()) plane->Show();
    else plane->Hide();
}

void fit_video_frame(ui::Widget *plane, float source_w, float source_h, float width, float height) {
    float scale = width / source_w;
    if (scale * source_h > height) scale = height / source_h;
    rect(plane, (width - source_w * scale) / 2, (height - source_h * scale) / 2,
         source_w * scale, source_h * scale, width, height);
}

void set_widget_rotation(ui::Widget *widget, const SceFQuaternion &components) {
    // The SDK shim exposes the native quaternion as an opaque SceFQuaternion.
    math::quaternion rotation;
    static_assert(sizeof rotation == sizeof components, "PAF quaternion ABI mismatch");
    memcpy(&rotation, &components, sizeof rotation);
    widget->SetQuat(rotation);
}

void rotate_shorts_canvas(ui::Widget *canvas, bool portrait) {
    // Rotate the native widget tree counterclockwise so it reads upright
    // when the handheld is held clockwise.
    constexpr float half_angle_component = 0.7071067812f;
    set_widget_rotation(canvas, {0, 0, portrait ? half_angle_component : 0,
        portrait ? half_angle_component : 1});
}

bool at_list_tail(ui::ListView *list, int count, int segment) {
    if (!count) return true;
    auto *tail = list->GetListItem(segment, count - 1);
    if (!tail) return false;
    const float view_height = vt_widget_height(list);
    const float row_height = vt_widget_height(tail);
    if (view_height <= 0 || row_height <= 0) return false;
    // PAF can generate cells beyond the viewport. Check the actual lower edge.
    return vt_widget_center_y(tail, list) - row_height / 2 >= -view_height / 2 - 8;
}

int visible_anchor(ui::ListView *list, int count) {
    const float half_view = vt_widget_height(list) / 2;
    for (int i = count - 1; i >= 0; --i) {
        auto *row = list->GetListItem(0, i);
        if (!row) continue;
        const float center = vt_widget_center_y(row, list);
        const float half_row = vt_widget_height(row) / 2;
        if (center + half_row >= -half_view && center - half_row <= half_view) return i;
    }
    return count - 1;
}

// Native bar artwork is 8px wide with a transparent pixel on each side; its
// last visible pixel belongs at screen x=959, beside the list. Attaching the
// bar to the list (SetVerticalScrollBar) moves it into a different frame, so
// placing it for the page put it 44px to the right, off the screen. The bar's
// real position is measured once laid out and the difference is kept.
float scrollbar_shift_x, scrollbar_shift_y;
unsigned scrollbar_check, scrollbar_corrections;
bool footer_status;

void place_home_scrollbar() {
    rect(home_scrollbar, 953 + scrollbar_shift_x, 32 - scrollbar_shift_y, 8, footer_status ? 472 : 512);
}

void correct_home_scrollbar() {
    auto *page = home_panes[home_front].root;
    if (!page || scrollbar_corrections >= 3) return;
    const float height = footer_status ? 472 : 512;
    // Wanted center relative to the 960x544 page's center, y up.
    const float dx = (957.0f - 480.0f) - vt_widget_center_x(home_scrollbar, page);
    const float dy = (272.0f - (32.0f + height / 2)) - vt_widget_center_y(home_scrollbar, page);
    if ((fabsf(dx) < 0.5f && fabsf(dy) < 0.5f) || fabsf(dx) > 300 || fabsf(dy) > 300) return;
    scrollbar_shift_x += dx;
    scrollbar_shift_y += dy;
    ++scrollbar_corrections;
    place_home_scrollbar();
    scrollbar_check = 2;  // confirm the correction landed
    char trace[96];
    snprintf(trace, sizeof trace, "Home scrollbar moved by (%.1f, %.1f) onto the screen edge", dx, dy);
    vt_paf_log(trace);
}

void home_footer(bool status) {
    // Content scrolls behind the pinned header. An 84px native segment
    // header keeps the first row at y=116 when the list is at its top.
    rect(grid, 119, 32, 810, status ? 472 : 512);
    footer_status = status;
    if (home_scrollbar) {
        place_home_scrollbar();
        scrollbar_check = 2;
    }
    auto *message = home->FindChild("home_status");
    message->SetActivate(false);
    if (status) message->Show(); else message->Hide();
}


bool attach_header_gradient(HeaderFade &fade) {
    if (active_header_fade == &fade) return true;
    hold_header_fade();
    if (active_header_fade && header_gradient->SetParent(fade.parent, nullptr, 0) < 0) return false;
    header_gradient->SetBehind(fade.solid);
    header_gradient->SetSize(856, fade.height, 0);
    header_gradient->SetPos(0, 0, 0);
    constexpr int width = 8;
    const int height = static_cast<int>(fade.height);
    intrusive_ptr<graph::Surface> texture;
    texture = new graph::Surface(gutil::GetDefaultSurfacePool(),
        width, height, ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
    if (!texture.get()) return false;
    auto *pixels = static_cast<unsigned char *>(texture->Lock());
    if (!pixels) return false;
    const VtThemePalette *theme = current_theme();
    const bool filled = vt_header_gradient_fill_rgb(pixels, width, height, texture->GetStride(0),
                                                    theme->header_r, theme->header_g, theme->header_b);
    texture->Unlock();
    if (!filled) return false;
    texture->TexFlush();
    header_gradient->SetTexture(texture);
    active_header_fade = &fade;
    return true;
}

void update_header_fade() {
    if (!home || !grid || !header_gradient || watch || shorts_visible || home_return_until || info ||
        vt_settings_active() || vt_dialog_active()) { hold_header_fade(); return; }
    HeaderFade *fade = &home_header_fade;
    float scroll = 0;
    if (channel_visible) {
        fade = &channel_header_fade;
        scroll = vt_widget_center_y(channel_hero, channel_page) - channel_hero_start_y;
    } else if (home_destination == account_destination) {
        if (!account_page || saved_page != SavedPage::Closed) { hold_header_fade(); return; }
        fade = &account_header_fade;
        constexpr float start_y = scroll_view_height / 2 - account_header_height - account_hero_height / 2;
        scroll = vt_widget_center_y(account_page->FindChild("account_hero"), account_page) - start_y;
    } else if (search_results_active()) {
        auto *spacer = search_view->headers[search_view->layout.first_segment()];
        const float origin = (scroll_view_height - vt_widget_height(spacer)) / 2;
        scroll = vt_widget_center_y(spacer, search_view->list) - origin;
    } else if (home_videos().count) {
        auto *first = cells[home_group()][0];
        // The first home row starts at y=116 with height 244, so its PAF center is y=34.
        scroll = first ? vt_widget_center_y(first, home) - 34.0f : 64.0f;
    }
    if (!fade->solid || !attach_header_gradient(*fade)) return;
    float target = scroll <= 0 ? 0 : scroll >= 64 ? 1 : scroll / 64;
    target = target * target * (3 - 2 * target);
    uint64_t now = sceKernelGetProcessTimeWide();
    float dt = fade->updated ? (now - fade->updated) / 1000000.0f : 1.0f / 60;
    fade->updated = now;
    if (dt > 0.05f) dt = 0.05f;
    fade->mix += (target - fade->mix) * dt / (0.09f + dt);
    float remaining = target - fade->mix;
    if (remaining > -0.002f && remaining < 0.002f) fade->mix = target;
    int alpha = int((1 - fade->mix) * 255 + 0.5f);
    if (alpha == fade->alpha) return;
    if (fade->alpha == 255) header_gradient->Show();
    if (alpha == 255) header_gradient->Hide();
    fade->solid->SetMetaAlpha(alpha / 255.0f);
    fade->alpha = alpha;
}

void header_touch(int32_t, ui::Handler *, ui::Event *event, void *) {
    if (event) event->Consume();
}

void init_header_fade(HeaderFade &fade, ui::Widget *parent, const char *solid, const char *shield, float height) {
    fade.parent = parent;
    fade.solid = parent->FindChild(solid);
    fade.height = height;
    fade.solid->SetActivate(false);
    parent->FindChild(shield)->SetEventCallback(ui::ButtonBase::CB_BTN_DECIDE, header_touch);
}

void action(int32_t, ui::Handler *, ui::Event *, void *);

void bind(ui::Widget *page, const char *id, int command) {
    auto *w = page->FindChild(id);
    if (w) w->SetEventCallback(ui::ButtonBase::CB_BTN_DECIDE, action,
                               reinterpret_cast<void *>(static_cast<intptr_t>(command)));
}

// Corner buttons are bound as NetStream and BHBB bind them: added to the
// button's own decide listeners instead of replacing them. (Their silence in
// 01.67-01.69 came from the style's sound, see corner_search in vitube.xml.)
// Call once per widget.
void bind_corner(ui::Widget *page, const char *id, int command) {
    auto *w = page->FindChild(id);
    if (w) w->AddEventCallback(ui::ButtonBase::CB_BTN_DECIDE, action,
                               reinterpret_cast<void *>(static_cast<intptr_t>(command)));
}

ui::Scene *open_page(const char *id, bool slide) {
    Plugin::PageOpenParam params;
    params.fade = false;
    if (slide) {
        // BHBB's AppViewer/TextPage native page entrance.
        params.fade_time_ms = page_transition_ms;
        params.transition_type = Plugin::TransitionType_SlideFromBottom;
    }
    auto *page = plugin->PageOpen(id, params);
    if (page) page->SetEventCallback(ui::Scene::CB_SCENE_ONCANCEL, back);
    return page;
}

void close_page(const char *id, bool fade) {
    Plugin::PageCloseParam params;
    params.fade = fade;
    if (fade) {
        // BHBB AppViewer closes with PageCloseParam(true), without sliding.
        params.fade_time_ms = page_transition_ms;
        params.transition_type = Plugin::TransitionType_None;
    }
    plugin->PageClose(id, params);
}

void hold_header_fade() {
    // Reserve the shared draw buffer during the overlap with another page.
    // Keep the scroll mix so the gradient resumes once Home regains focus.
    if (!active_header_fade) return;
    auto &fade = *active_header_fade;
    if (fade.alpha != 255) {
        header_gradient->Hide();
        fade.solid->SetMetaAlpha(1);
        fade.alpha = 255;
    }
    fade.updated = 0;
}

void show_main_bottom_corner(bool visible) {
    visible = visible && !shorts_portrait;
    auto *more = home->FindChild("nav_more");
    auto *back = home->FindChild("channel_back");
    const bool show_back = channel_visible || home_destination == history_destination || saved_page != SavedPage::Closed ||
        (shorts_visible && previous_page_count != 0);
    more->SetActivate(visible && !show_back);
    back->SetActivate(visible && show_back);
    if (visible && !show_back) more->Show(common::transition::Type_Reset);
    else more->Hide(common::transition::Type_Reset);
    if (visible && show_back) back->Show(common::transition::Type_Reset);
    else back->Hide(common::transition::Type_Reset);
}

void return_home_from_page(const char *id) {
    home->Show();
    home->SetActivate(false);
    home->FindChild("nav_search")->Hide(common::transition::Type_Reset);
    show_main_bottom_corner(false);
    close_page(id, true);
    home_return_until = sceKernelGetProcessTimeWide() + page_transition_us;
}

void show_info(const char *title, const char *body) {
    if (info) return;
    if (!watch && (home_settle.active || home_swipe.dragging)) cancel_home_pager();
    info = open_page("info");
    if (!info) { vt_paf_log("Info page creation failed"); return; }
    set_infobar(true);
    // Keep the underlying list alive, preserving its scroll position.
    plugin->PageInactivate(watch ? "watch" : "main");
    (watch ? watch : home)->Hide();
    label(info, "info_title", title);
    label(info, "info_body", body);
    label(info, "info_back", vt_str(S_BACK));
    label(info, "info_exit", vt_str(S_EXIT));
    bind(info, "info_back", 201);
    bind(info, "info_exit", 300);
    info->FindChild("info_exit")->Hide();
}

class SearchHistoryFactory : public ui::listview::ItemFactory {
public:
    ui::ListItem *Create(CreateParam &param) override {
        const int before = param.parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent, "search_history_template", params);
        auto *item = static_cast<ui::ListItem *>(param.parent->GetChild(before));
        if (item && param.cell_index >= 0 && param.cell_index < search_history.count) {
            label(item, "search_history_row", search_history.items[param.cell_index]);
            bind(item, "search_history_row", search_history_action + param.cell_index);
        }
        return item;
    }
};

void refresh_search_history() {
    auto *list = static_cast<ui::ListView *>(info->FindChild("search_history_list"));
    const int old_count = list->GetCellNum(0);
    if (old_count) list->DeleteCell(0, 0, old_count);
    if (search_history.count) list->InsertCell(0, 0, search_history.count);
    auto *empty = info->FindChild("search_empty");
    if (search_history.count) empty->Hide(); else empty->Show();
}

void search_submit_state(int32_t type, ui::Handler *, ui::Event *, void *userdata) {
    auto *icon = static_cast<ui::Widget *>(userdata);
    const char *texture = type == ui::ButtonBase::CB_BTN_PRESS ?
        "icon_search_submit_pressed" : "icon_search_submit";
    icon->SetTexture(plugin->GetTexture(texture));
}

void open_search() {
    if (info || watch || home_return_until) return;
    info = open_page("search", true);
    if (!info) { vt_paf_log("Search page creation failed"); return; }
    search_box = static_cast<ui::TextBox *>(info->FindChild("search_box"));
    if (!search_box) {
        info = nullptr;
        close_page("search");
        vt_paf_log("Search TextBox is missing");
        return;
    }
    if (shorts_visible) select_navigation(0);
    if (home_settle.active || home_swipe.dragging) cancel_home_pager();
    hold_header_fade();
    watch_open_pending = false;
    search_pending = -1;
    plugin->PageInactivate("main");
    home->Show();
    info->SetActivate(false);
    auto *corner = info->FindChild("search_back");
    corner->SetActivate(false);
    corner->Hide(common::transition::Type_Reset);
    set_infobar(true);

    label(info, "search_empty", vt_str(S_NO_RECENT_SEARCHES));
    label(info, "search_box", search_text);
    bind(info, "search_submit", search_submit_action);
    auto *submit = info->FindChild("search_submit");
    auto *icon = submit->FindChild("search_submit_icon");
    icon->SetActivate(false);
    for (int32_t event : {ui::ButtonBase::CB_BTN_PRESS, ui::ButtonBase::CB_BTN_PRESS_OUT,
                          ui::ButtonBase::CB_BTN_NORMAL})
        submit->SetEventCallback(event, search_submit_state, icon);
    bind_corner(info, "search_back", back_action);
    search_box->SetEventCallback(ui::TextBox::CB_TEXT_BOX_ENTER_PRESSED, action,
        reinterpret_cast<void *>(static_cast<intptr_t>(search_submit_action)));

    auto *list = static_cast<ui::ListView *>(info->FindChild("search_history_list"));
    list->InsertSegment(0, 1);
    list->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST);
    list->SetCellSizeDefault(0, math::v4(784, 52));
    list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
    list->SetItemFactory(new SearchHistoryFactory());
    refresh_search_history();
    search_entry_until = sceKernelGetProcessTimeWide() + page_transition_us;
}

void close_search() {
    info->SetActivate(false);
    info->FindChild("search_back")->Hide(common::transition::Type_Reset);
    search_box = nullptr;
    info = nullptr;
    search_pending = -1;
    search_entry_until = 0;
    return_home_from_page("search");
}

void process_search() {
    if (!search_box || vt_settings_active() || vt_dialog_active()) return;
    if (search_entry_until) {
        if (sceKernelGetProcessTimeWide() < search_entry_until) return;
        search_entry_until = 0;
        home->Hide();
        info->SetActivate(true);
        auto *corner = info->FindChild("search_back");
        corner->SetActivate(true);
        corner->Show(common::transition::Type_Reset);
    }
    if (search_pending < 0) return;
    const int command = search_pending;
    search_pending = -1;
    // Finish native IME work on the main tick, outside the TextBox callback.
    if (command == back_action) {
        if (search_box->IsEditing()) search_box->EndEdit();
        else close_search();
        return;
    }
    search_box->EndEdit();
    paf::string input;
    const char *query;
    if (command == search_submit_action) {
        paf::wstring text;
        if (search_box->GetString(text) < 0 || common::Utf16ToUtf8(text, &input) < 0) {
            label(info, "search_status", vt_str(S_ERR_READ_SEARCH));
            return;
        }
        query = input.c_str();
    } else {
        const int index = command - search_history_action;
        if (index < 0 || index >= search_history.count) return;
        query = search_history.items[index];
    }
    const char *spaces = " \t\r\n\v\f";
    query += strspn(query, spaces);
    size_t length = strlen(query);
    while (length && strchr(spaces, query[length - 1])) --length;
    if (!length) {
        label(info, "search_status", vt_str(S_ENTER_SEARCH));
        return;
    }
    snprintf(search_text, sizeof search_text, "%.*s", static_cast<int>(length), query);
    close_search();
    select_navigation(0);
    show_search_result_query(true);
    fetch(PB_SEARCH, search_text, PB_SEARCH_USER);
}

bool channel_text_rows(int tab) {
    return tab >= YT_CHANNEL_PLAYLISTS && tab <= YT_CHANNEL_INFO;
}

const VtVideoFeed &video_feed_for_group(int group) {
    if (group < first_channel_group) return feeds[group];
    const int tab = channel_panes[group - first_channel_group].tab;
    static const VtVideoFeed empty = {};
    return tab >= 0 ? channel_tabs[tab].videos : empty;
}

void layout_channel_row(ui::ListItem *item, const yt_channel_row_t &row, float height, float body_height) {
    const bool image = row.image[0];
    const float x = image ? 184 : 22, width = 834 - x;
    rect(item->FindChild("channel_row_open"), 0, 0, 856, height, 856, height);
    rect(item->FindChild("channel_row_image"), 22, 11, 144, 81, 856, height);
    rect(item->FindChild("channel_row_image_tap"), 22, 11, 144, 81, 856, height);
    rect(item->FindChild("channel_row_meta"), x, 10, width, 22, 856, height);
    rect(item->FindChild("channel_row_text"), x, row.meta[0] ? 35 : 12, width, body_height, 856, height);
    rect(item->FindChild("channel_row_divider"), 22, height - 1, 812, 1, 856, height);
}

ui::ListItem *create_channel_row(ui::listview::ItemFactory::CreateParam &param, const yt_channel_row_t &row, const char *text, int command) {
    const auto before = param.parent->GetChildrenNum();
    Plugin::TemplateOpenParam params;
    plugin->TemplateOpen(param.parent, "channel_row_template", params);
    if (param.parent->GetChildrenNum() <= before) return nullptr;
    auto *item = static_cast<ui::ListItem *>(param.parent->GetChild(before));
    layout_channel_row(item, row, 104, 72);
    auto *body = static_cast<ui::Text *>(item->FindChild("channel_row_text"));
    body->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap, true);
    body->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch, 24.0f);
    body->SetLayoutAttribute(graph::TextLayoutAttribute_Ellipsis, false);
    paf::wstring converted;
    common::Utf8ToUtf16(text, &converted);
    body->SetString(converted);
    label(item, "channel_row_meta", row.meta);
    auto *image = item->FindChild("channel_row_image");
    if (row.image[0]) vt_avatar_bind(image, row.image, nullptr, VT_AVATAR_HOME);
    else image->Hide();
    auto *image_tap = item->FindChild("channel_row_image_tap");
    const bool post_image = channel_visible && active_channel_tab() == YT_CHANNEL_POSTS && row.image[0];
    image_tap->SetActivate(post_image);
    if (post_image) bind(item, "channel_row_image_tap", post_image_action + param.cell_index);
    else image_tap->Hide();
    if (command) bind(item, "channel_row_open", command);
    else item->FindChild("channel_row_open")->SetActivate(false);
    return item;
}

void paint_video_card(ui::ListItem *item, const yt_video_t &video, bool suggested,
                      int command, bool details, int avatar_command, bool local) {
    bind(item, suggested ? "suggested_card" : "video_card", command);
    char meta[192];
    label(item, "card_title", video.title);
    if (suggested) {
        snprintf(meta, sizeof meta, "%s  %s", video.channel, video.duration);
        label(item, "card_meta", meta);
    } else {
        auto *details_tap = item->FindChild("card_details_tap");
        auto *avatar_tap = item->FindChild("card_avatar_tap");
        details_tap->SetActivate(details);
        avatar_tap->SetActivate(avatar_command != 0);
        if (details) bind(item, "card_details_tap", command); else details_tap->Hide();
        if (avatar_command) bind(item, "card_avatar_tap", avatar_command); else avatar_tap->Hide();
        auto *title = static_cast<ui::Text *>(item->FindChild("card_title"));
        // PAF's line pitch is separate from the widget's available height.
        // Apply the native scalar attributes too, matching NetStream's
        // explicit multiline setup rather than relying on the default pitch.
        title->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap, true);
        title->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch, 22.0f);
        title->SetLayoutAttribute(graph::TextLayoutAttribute_Ellipsis, true);
        label(item, "card_channel", video.channel);
        snprintf(meta, sizeof meta, "%s%s%s", video.views,
            video.views[0] && video.published[0] ? " \xc2\xb7 " : "", video.published);
        label(item, "card_meta", meta);
        auto *badge = item->FindChild("card_duration_bg");
        badge->SetActivate(false);
        if (video.duration[0]) {
            float width = 12 + strlen(video.duration) * 8;
            if (width < 36) width = 36;
            if (width > 112) width = 112;
            rect(badge, 256 - 6 - width, 144 - 6 - 22, width, 22, 256, 144);
            rect(item->FindChild("card_duration"), 0, 0, width, 22, width, 22);
            label(item, "card_duration", video.duration);
        } else badge->Hide();
        auto *live = item->FindChild("card_live");
        if (video.broadcast) {
            const bool premiere = video.broadcast == YT_BROADCAST_PREMIERE || video.broadcast == YT_BROADCAST_UPCOMING_PREMIERE;
            const float width = premiere ? 92 : 68;
            rect(live, 256 - 6 - width, 144 - 6 - 28, width, 28, 256, 144);
            live->SetTexture(plugin->GetTexture(premiere ? "icon_premiere0" : "icon_live0"));
            live->SetActivate(false);
            live->Show(); badge->Hide();
        } else live->Hide();
        if (!local) vt_avatar_bind(item->FindChild("card_avatar"), video.avatar_url, &video, VT_AVATAR_HOME);
    }
    apply_theme_to_card(item, suggested);
}

void apply_notification_result(SubscriptionView &view, const PbResult &result, uint64_t now) {
    if (view.state != YT_SUBSCRIPTION_ACTIVE) {
        view.notification = YT_NOTIFY_UNKNOWN;
        view.notification_confirmed_at = 0;
    } else if (result.kind == PB_SUBSCRIBE) {
        view.notification = result.notification_state;
        view.notification_confirmed_at = now;
    } else if (result.notification_state != YT_NOTIFY_UNKNOWN &&
               (!view.notification_confirmed_at || now - view.notification_confirmed_at >= 15000000)) {
        view.notification = result.notification_state;
    }
}

class CardFactory : public ui::listview::ItemFactory {
public:
    explicit CardFactory(int group) : group_(group), suggested_(group == 1) {}
    ui::ListItem *Create(CreateParam &param) override {
        if (group_ >= first_channel_group) {
            auto &pane = channel_panes[group_ - first_channel_group];
            if (channel_text_rows(pane.tab)) {
                const int i = param.cell_index;
                if (i < 0 || i >= channel_tabs[pane.tab].row_count) return nullptr;
                const auto &row = channel_rows[pane.tab - YT_CHANNEL_PLAYLISTS][i];
                const char *text = pane.tab == YT_CHANNEL_INFO ? channel_profile.description : row.text;
                auto *item = create_channel_row(param, row, text, row.playlist_id[0] ? channel_row_action + i : 0);
                if (item && text[0]) {
                    pane.row_measure[i] = 2;
                    auto *body = item->FindChild("channel_row_text");
                    body->SetSize(row.image[0] ? 650 : 812, 4096, 0);
                    body->SetMetaAlpha(0);
                }
                return item;
            }
        }
        const auto before = param.parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent,
            suggested_ ? "suggested_template" : "video_card_template", params);
        if (param.parent->GetChildrenNum() <= before) {
            vt_paf_log("Video cell template creation failed");
            return nullptr;
        }
        auto *item = static_cast<ui::ListItem *>(param.parent->GetChild(before));
        int group = group_, index = param.cell_index;
        const auto &feed = video_feed_for_group(group);
        if (index < 0 || index >= feed.count) return item;
        cells[group][index] = item;
        const int card_index = group * VT_PAGED_VIDEO_LIMIT + index;
        const bool home_card = !suggested_ && group < first_channel_group && pane_for_group(group).category >= 0;
        paint_video_card(item, feed.items[index], suggested_, suggested_ ? 1000 + index : 10000 + card_index,
            home_card, home_card ? home_card_avatar_action + card_index : 0, false);
        auto &texture = thumbs[group * VT_PAGED_VIDEO_LIMIT + index];
        if (texture.get()) item->FindChild("card_image")->SetTexture(texture);
        else item->FindChild("card_image")->Hide();
        indicator(item, "card_busy", !texture.get() && !thumb_failed[group][index]);
        return item;
    }
    void Dispose(DisposeParam &param) override {
        if (group_ >= first_channel_group && param.list_item->FindChild("channel_row_text")) {
            vt_avatar_unbind(param.list_item->FindChild("channel_row_image"));
            ui::listview::ItemFactory::Dispose(param);
            return;
        }
        if (!suggested_) vt_avatar_unbind(param.list_item->FindChild("card_avatar"));
        int i = param.cell_index;
        if (i >= 0 && i < VT_PAGED_VIDEO_LIMIT && cells[group_][i] == param.list_item)
        {
            cells[group_][i] = nullptr;
            thumbs[group_*VT_PAGED_VIDEO_LIMIT+i].clear();
        }
        ui::listview::ItemFactory::Dispose(param);
    }
private:
    int group_;
    bool suggested_;
};

void populate(ui::ListView *list, int group) {
    bool suggested = group == 1;
    list->InsertSegment(0, 1);
    list->SetSegmentLayoutType(0, suggested ? ui::ListView::LAYOUT_TYPE_LIST
                                         : ui::ListView::LAYOUT_TYPE_GRID);
    list->SetCellSizeDefault(0, suggested ? math::v4(366, 104) : math::v4(270, 244));
    list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
    list->SetItemFactory(new CardFactory(group));
    const auto &feed = video_feed_for_group(group);
    if (feed.count) list->InsertCell(0, 0, feed.count);
}

void update_channel_pane_status(ChannelPane &pane) {
    const char *message = "";
    bool busy = false, retry = false;
    if (pane.tab >= 0) {
        const auto &tab = channel_tabs[pane.tab];
        busy = tab.requested || tab.loading || tab.more;
        retry = tab.error[0];
        if (retry) message = tab.error;
        else if (tab.loaded && !tab.row_count && !tab.videos.count && !tab.videos.continuation[0]) {
            switch (pane.tab) {
            case YT_CHANNEL_SHORTS: message = vt_str(S_NO_SHORTS); break;
            case YT_CHANNEL_PLAYLISTS: message = vt_str(S_NO_PLAYLISTS); break;
            case YT_CHANNEL_POSTS: message = vt_str(S_NO_POSTS); break;
            case YT_CHANNEL_INFO: message = vt_str(S_NO_CHANNEL_DESCRIPTION); break;
            default: message = vt_str(S_NO_VIDEOS); break;
            }
        }
    }
    loading(pane.root, "channel_busy", pane.busy, busy);
    label(pane.root, "channel_empty", message);
    auto *button = pane.root->FindChild("channel_retry");
    button->SetActivate(retry);
    if (retry) button->Show(); else button->Hide();
}

void make_horizontal_scrim(ui::Widget *widget, int width, int fade_start, int fade_end, int opacity, bool reverse) {
    constexpr int height = 8;
    intrusive_ptr<graph::Surface> texture;
    texture = new graph::Surface(gutil::GetDefaultSurfacePool(),
        width, height, ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
    if (!texture.get()) return;
    auto *pixels = static_cast<uint8_t *>(texture->Lock());
    if (!pixels) return;
    const int stride = texture->GetStride(0);
    const VtThemePalette *theme = current_theme();
    // One native plane draws the continuous opacity ramp.
    for (int x = 0; x < width; ++x) {
        const float mix = x <= fade_start ? 0.0f : x >= fade_end ? 1.0f :
            float(x - fade_start) / (fade_end - fade_start);
        const float ease = mix * mix * (3.0f - 2.0f * mix);
        const uint8_t alpha = static_cast<uint8_t>(opacity * (reverse ? ease : 1.0f - ease) + 0.5f);
        for (int y = 0; y < height; ++y) {
            auto *pixel = pixels + y * stride + 4 * x;
            pixel[0] = theme->header_r;
            pixel[1] = theme->header_g;
            pixel[2] = theme->header_b;
            pixel[3] = alpha;
        }
    }
    texture->Unlock();
    texture->TexFlush();
    widget->SetTexture(texture);
}

void make_channel_scrim(ui::Widget *widget) {
    make_horizontal_scrim(widget, 856, 200, 692, 235);
}

void queue_watch_segment(bool final) {
    auto &progress = watch_history_progress;
    if (!logged_in || pending_watch_report.kind || progress.end <= progress.start ||
        progress.end - progress.start < (final ? 1000 : 3000) || (!final && progress.end < progress.next_report)) return;
    pending_watch_report.kind = PB_REPORT_WATCH;
    pending_watch_report.generation = watch_history_session;
    snprintf(pending_watch_report.text, sizeof pending_watch_report.text, "%s", progress.id);
    pending_watch_report.watch_start = progress.start;
    pending_watch_report.position = progress.end;
    pending_watch_report.watch_duration = progress.duration;
    progress.start = progress.end;
    progress.next_report = progress.end + 30000;
}

void sample_watch_history(const VtDecoderPlayerStatus &status, uint64_t now) {
    if (watch_local_itag || !logged_in || !status.frames_shown || !selected_video.video_id[0]) return;
    auto &progress = watch_history_progress;
    const uint64_t position = status.position_ms;
    if (strcmp(progress.id, selected_video.video_id) || !progress.sampled_at ||
        position < progress.end || position - progress.end > (now - progress.sampled_at) / 250 + 300) {
        queue_watch_segment(true);
        progress = {};
        snprintf(progress.id, sizeof progress.id, "%s", selected_video.video_id);
        progress.start = position;
    }
    progress.end = position;
    progress.sampled_at = now;
    progress.duration = status.duration_ms;
    queue_watch_segment(status.eof);
}

void update_subscription_channel(SubscriptionView &view, const char *id, bool refresh) {
    if (strcmp(view.channel_id, id)) {
        const auto &other = &view == &channel_subscription ? media_subscription : channel_subscription;
        view = {};
        if (id[0] && !strcmp(other.channel_id, id)) view = other;
        snprintf(view.channel_id, sizeof view.channel_id, "%s", id);
        if (logged_in && view.state == YT_SUBSCRIPTION_UNKNOWN && subscription_channels_loaded) {
            for (int i = 0; i < subscription_channels.count; ++i)
                if (!strcmp(subscription_channels.items[i].channel_id, id)) {
                    view.state = YT_SUBSCRIPTION_ACTIVE;
                    break;
                }
        }
        refresh = true;
    }
    if (refresh) {
        view.needs_check = logged_in && view.channel_id[0];
        view.failed = false;
    }
}

void paint_subscription(ui::Widget *page, const SubscriptionView &view, bool channel, bool preview) {
    const char *subscribe_id = channel ? "channel_subscribe" :
        preview ? "shorts_preview_control_subscribe" : "control_subscribe";
    const char *status_id = channel ? "channel_subscription_status" :
        preview ? "shorts_preview_subscription_status" : "control_subscription_status";
    const bool can_subscribe = !logged_in || view.state == YT_SUBSCRIPTION_INACTIVE;
    const bool retry = view.failed && view.state == YT_SUBSCRIPTION_UNKNOWN;
    const bool interactive = !preview && (!channel || page != channel_page || channel_profile_visible) &&
        !pending_subscription_change.channel_id[0] && job != PB_SUBSCRIBE;
    auto *subscribe = page->FindChild(subscribe_id);
    auto *status = page->FindChild(status_id);
    auto *bell = page->FindChild(channel ? "channel_notification" :
        preview ? "shorts_preview_control_notification" : "control_notification");
    const bool subscribed = logged_in && view.state == YT_SUBSCRIPTION_ACTIVE;
    label(page, subscribe_id, vt_str(S_SUBSCRIBE));
    label(page, status_id, subscribed ? vt_str(S_SUBSCRIBED) : retry ? vt_str(S_RETRY) : "\xe2\x80\xa6");
    subscribe->SetActivate(interactive && can_subscribe);
    status->SetActivate(interactive && logged_in && (retry || view.state == YT_SUBSCRIPTION_ACTIVE));
    if (can_subscribe) { subscribe->Show(); status->Hide(); }
    else { subscribe->Hide(); status->Show(); }
    bell->SetActivate(interactive && subscribed);
    if (subscribed) {
        auto *icon = bell->FindChild(preview ? "shorts_preview_notification_icon" : "notification_icon");
        icon->SetActivate(false);
        icon->SetTexture(plugin->GetTexture(view.notification == YT_NOTIFY_ALL ? "icon_notification_all" : "icon_notification"));
        icon->SetMetaAlpha(view.notification == YT_NOTIFY_NONE ? 0.44f : 1.0f);
        bell->Show();
    } else bell->Hide();
}

void update_subscription_widgets() {
    paint_search_subscriptions();
    if (channel_visible) paint_subscription(channel_page, channel_subscription, true);
    if ((watch && !watch_local_itag) || (shorts_visible && shorts_index >= 0))
        paint_subscription(media_page(), media_subscription, false);
}

void queue_subscription_change(const char *id, int option) {
    if (!logged_in || !id[0] || pending_subscription_change.channel_id[0] || job == PB_SUBSCRIBE) return;
    snprintf(pending_subscription_change.channel_id, sizeof pending_subscription_change.channel_id, "%s", id);
    pending_subscription_change.option = option;
    update_subscription_widgets();
}

void subscription_action(SubscriptionView &view, const char *title, bool status_button) {
    if (!logged_in) {
        if (!status_button) menu(vt_str(S_SUBSCRIBE), vt_str(S_SIGNIN_TO_SUBSCRIBE), vt_str(S_SIGN_IN), 403);
        return;
    }
    if (pending_subscription_change.channel_id[0] || job == PB_SUBSCRIBE || !view.channel_id[0]) return;
    if (!status_button) {
        if (view.state == YT_SUBSCRIPTION_INACTIVE)
            queue_subscription_change(view.channel_id, PB_SUBSCRIPTION_ADD);
        return;
    }
    if (view.state == YT_SUBSCRIPTION_ACTIVE && !vt_settings_active()) {
        snprintf(unsubscribe_channel_id, sizeof unsubscribe_channel_id, "%s", view.channel_id);
        char question[YT_CHANNEL_MAX + 32];
        if (title[0]) snprintf(question, sizeof question, vt_str(S_UNSUBSCRIBE_FROM), title);
        else snprintf(question, sizeof question, "%s", vt_str(S_UNSUBSCRIBE_THIS));
        menu(vt_str(S_UNSUBSCRIBE), question, vt_str(S_UNSUBSCRIBE), confirm_unsubscribe_action, vt_str(S_CANCEL), 499);
    } else if (view.failed) {
        update_subscription_channel(view, view.channel_id, true);
        update_subscription_widgets();
    }
}

void apply_subscription_result(const PbResult &result, bool discard) {
    const bool wrote = result.kind == PB_SUBSCRIBE;
    const uint64_t now = sceKernelGetProcessTimeWide();
    const bool preference = wrote && result.option >= PB_SUBSCRIPTION_NOTIFY;
    if (wrote && !preference && !result.result) subscription_channels_loaded = false;
    for (auto *view : {&channel_subscription, &media_subscription}) {
        if (!view->channel_id[0] || strcmp(view->channel_id, result.channel_id)) continue;
        if (discard) { view->needs_check = true; continue; }
        if (result.result != 0) {
            if (!wrote) view->failed = true;
            continue;
        }
        // Keep a just-confirmed write while YouTube's browse cache catches up.
        if (wrote) {
            view->confirmed_at = now;
            view->needs_check = false;
        } else if (view->confirmed_at && now - view->confirmed_at < 15000000 &&
                   result.subscription_state != view->state) continue;
        view->state = result.subscription_state;
        apply_notification_result(*view, result, now);
        view->failed = false;
    }
    apply_search_subscription(result, discard);
    update_subscription_widgets();
    if (wrote && !discard && result.result != 0)
        notice(vt_str(preference ? S_NOTIFICATIONS : result.option == PB_SUBSCRIPTION_ADD ? S_SUBSCRIBE : S_UNSUBSCRIBE), result.error);
}

PlaybackBookmark capture_playback() {
    if (media_busy() || video_pending() || !pb_player() ||
        strcmp(pb_stream_info()->video_id, selected_video.video_id)) return {};
    VtDecoderPlayerStatus status = {};
    vt_decoder_get_status(pb_player(), &status);
    return {status.eof ? 0 : status.position_ms, status.paused != 0 || status.eof != 0};
}

void remember_previous_page(const PreviousPageEntry &entry) {
    if (previous_page_count == sizeof previous_pages / sizeof previous_pages[0]) {
        for (size_t i = 1; i < previous_page_count; ++i)
            previous_pages[i - 1] = previous_pages[i];
        --previous_page_count;
    }
    previous_pages[previous_page_count++] = entry;
}

ChannelLocation current_channel_location() {
    ChannelLocation location = {};
    snprintf(location.id, sizeof location.id, "%s", channel_id);
    snprintf(location.title, sizeof location.title, "%s", channel_profile.title);
    snprintf(location.avatar, sizeof location.avatar, "%s", channel_profile.avatar);
    location.tab = active_channel_tab();
    location.profile_hidden = !channel_profile_visible;
    if (location.tab == YT_CHANNEL_PLAYLIST) {
        snprintf(location.playlist_id, sizeof location.playlist_id, "%s", channel_playlist_id);
        snprintf(location.playlist_title, sizeof location.playlist_title, "%s", channel_playlist_title);
    }
    return location;
}

void restore_previous_page() {
    if (!previous_page_count) return;
    const auto entry = previous_pages[--previous_page_count];
    switch (entry.page) {
    case PreviousPage::Watch:
        open_watch(entry.video, false, entry.playback, entry.local_itag);
        break;
    case PreviousPage::Channel:
        channel_open_pending = entry.channel;
        break;
    case PreviousPage::Shorts:
        select_navigation(2, false);
        select_short(entry.shorts_index, entry.playback);
        break;
    case PreviousPage::Search:
        select_navigation(0, false);
        show_search_result_query(true);
        update_search_visibility();
        break;
    case PreviousPage::Feed:
        select_navigation(entry.destination, false);
        update_search_visibility();
        break;
    }
}

void queue_channel(const char *id, const char *title, const char *avatar) {
    channel_open_pending = {};
    snprintf(channel_open_pending.id, sizeof channel_open_pending.id, "%s", id);
    snprintf(channel_open_pending.title, sizeof channel_open_pending.title, "%s", title);
    snprintf(channel_open_pending.avatar, sizeof channel_open_pending.avatar, "%s", avatar);
}

void queue_author_channel(const yt_video_t &video) {
    if (channel_visible && !strcmp(channel_id, video.channel_id) && active_channel_tab() != YT_CHANNEL_PLAYLIST) {
        channel_open_pending = current_channel_location();
        return;
    }
    queue_channel(video.channel_id, video.channel, video.avatar_url);
}

void request_author_channel() {
    if (!selected_video.channel_id[0] || fullscreen) return;
    queue_author_channel(selected_video);
    PreviousPageEntry previous = {};
    previous.page = watch ? PreviousPage::Watch : PreviousPage::Shorts;
    previous.video = selected_video;
    previous.playback = capture_playback();
    previous.shorts_index = shorts_index;
    remember_previous_page(previous);
    if (watch) {
        watch_return_previous = false;
        watch_close_pending = true;
    } else if (shorts_visible) select_navigation(1, false);
}

bool home_card_author_current() {
    return home && home->IsActivated() && home_destination == 1 && !channel_visible && !watch && !watch_open_pending && !info &&
        !home_settle.active && !home_swipe.dragging && !home_return_until && !quitting &&
        !vt_dialog_active() && !vt_settings_active();
}

void clear_home_card_author() {
    if (!home_card_author.video_id[0]) return;
    home_card_author = {};
    home_card_author_lookup_needed = false;
    if (has_queued && queued.kind == PB_HOME_CARD_AUTHOR) has_queued = false;
    if (job == PB_HOME_CARD_AUTHOR) { pb_cancel(); discard_result = true; }
}

void open_home_card_author(const yt_video_t &video) {
    clear_home_card_author();
    home_card_author = video;
    ++home_card_author_generation;
    home_card_author_lookup_needed = strlen(video.channel_id) != YT_CHANNEL_ID_LEN - 1 ||
        strncmp(video.channel_id, "UC", 2) != 0;
    if (home_card_author_lookup_needed) home_card_author.channel_id[0] = 0;
}

void apply_home_card_author(const PbResult &result, bool discarded) {
    if (result.generation != home_card_author_generation || !home_card_author.video_id[0] ||
        strcmp(result.video_id, home_card_author.video_id) || !home_card_author_current()) return;
    if (discarded) {
        home_card_author_lookup_needed = true;
        return;
    }
    if (result.result != 0 || !result.details.channel_id[0]) {
        clear_home_card_author();
        notice(vt_str(S_CHANNEL), vt_str(S_ERR_CHANNEL_FOR_VIDEO));
        return;
    }
    const auto &details = result.details;
    snprintf(home_card_author.channel_id, sizeof home_card_author.channel_id, "%s", details.channel_id);
    if (details.channel[0]) snprintf(home_card_author.channel, sizeof home_card_author.channel, "%s", details.channel);
    if (details.avatar_url[0]) snprintf(home_card_author.avatar_url, sizeof home_card_author.avatar_url, "%s", details.avatar_url);
}

void layout_subscription_item(ui::ListItem *item,int index) {
    bool more=index==subscription_channels.count;
    bool selected=index==subscription_selected && !more;
    float width=selected?164:68;
    item->SetSize(width,64,0);
    auto *button=item->FindChild("subscription_channel");
    rect(button,0,2,width-8,60,width,64);
    auto *avatar=item->FindChild("channel_avatar");
    rect(avatar,3,3,54,54,width-8,60);
    auto *selection=item->FindChild("channel_selection");
    selection->SetSize(width-8,54,0); selection->SetPos(0,0,0);
    if (selected) selection->Show(); else selection->Hide();
    auto *name=item->FindChild("channel_name");
    rect(name,64,10,86,40,width-8,60);
    auto *profile=item->FindChild("subscription_profile");
    rect(profile,60,3,96,54,width-8,60);
    profile->SetActivate(selected);
    if (selected) profile->Show(); else profile->Hide();
    if (more) {
        avatar->Hide(); name->Show(); rect(name,0,10,60,40,60,60);
        label(item,"channel_name",vt_str(S_TAB_MORE)); text_color(item,"channel_name",true);
    }
    else {
        label(item,"channel_name",subscription_channels.items[index].title);
        if (selected) name->Show(); else name->Hide();
    }
}

class SubscriptionFactory : public ui::listview::ItemFactory {
public:
    ui::ListItem *Create(CreateParam &param) override {
        int before=param.parent->GetChildrenNum(); Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent,"subscription_channel_template",params);
        if (before==param.parent->GetChildrenNum()) return nullptr;
        auto *item=static_cast<ui::ListItem *>(param.parent->GetChild(before));
        int index=param.cell_index;
        layout_subscription_item(item,index);
        bind(item,"subscription_channel",30000+index);
        bind(item,"subscription_profile",channel_profile_action+index);
        if (index<subscription_channels.count)
            vt_avatar_bind(item->FindChild("channel_avatar"),subscription_channels.items[index].avatar_url,nullptr,VT_AVATAR_HOME,true);
        return item;
    }
    void Dispose(DisposeParam &param) override {
        vt_avatar_unbind(param.list_item->FindChild("channel_avatar"));
        ui::listview::ItemFactory::Dispose(param);
    }
};

void rebuild_channel_strip() {
    auto *list=static_cast<ui::ListView *>(home->FindChild("subscription_strip"));
    list->BlockSync();
    if (subscription_cells) list->DeleteCell(0,0,subscription_cells);
    subscription_cells=subscription_channels.count+(subscription_channels.continuation[0]?1:0);
    if (subscription_cells) {
        list->InsertCell(0,0,subscription_cells);
        for (int i=0;i<subscription_cells;++i) list->SetCellSize(0,i,math::v4(i==subscription_selected?164:68,64));
    }
    list->UnblockSync();
    list->SyncViewSize();
}

void resize_channel_strip() {
    auto *list=static_cast<ui::ListView *>(home->FindChild("subscription_strip"));
    list->BlockSync();
    for (int i=0;i<subscription_cells;++i) {
        list->SetCellSize(0,i,math::v4(i==subscription_selected?164:68,64));
        auto *item=list->GetListItem(0,i);
        if (item) layout_subscription_item(item,i);
    }
    list->UnblockSync(); list->SyncViewSize();
}

void select_subscription(int index) {
    if (home_destination!=3 || !logged_in || index<0 || index>subscription_channels.count) return;
    if (index==subscription_channels.count) {
        if (subscription_channels.continuation[0]) fetch(PB_CHANNEL_MORE,subscription_channels.continuation);
        return;
    }
    subscription_selected=index==subscription_selected?-1:index;
    resize_channel_strip();
    if (subscription_selected<0) fetch(PB_SUBS);
    else fetch(PB_CHANNEL_VIDEOS,subscription_channels.items[subscription_selected].channel_id,subscription_selected);
}

void close_post_image() {
    if (!post_image_viewer) return;
    ++post_image_generation;
    if (job == PB_POST_IMAGE) { pb_cancel(); discard_result = true; }
    if (has_queued && queued.kind == PB_POST_IMAGE) has_queued = false;
    post_image_viewer = nullptr;
    Plugin::PageCloseParam params;
    params.fade = true; params.fade_time_ms = 160;
    plugin->PageClose("post_image_viewer", params);
    home->SetActivate(true);
}

void open_post_image(const char *url) {
    if (post_image_viewer || !url[0]) return;
    Plugin::PageOpenParam params;
    params.overwrite_draw_priority = 8;
    params.graphics_flag = 0x80;
    post_image_viewer = plugin->PageOpen("post_image_viewer", params);
    if (!post_image_viewer) return;
    home->SetActivate(false);
    post_image_viewer->SetEventCallback(ui::Scene::CB_SCENE_ONCANCEL, back);
    bind_corner(post_image_viewer, "post_image_back", post_image_back_action);
    post_image_viewer->FindChild("post_image_full")->Hide();
    indicator(post_image_viewer, "post_image_busy", true);
    label(post_image_viewer, "post_image_status", "");
    char canonical[YT_AVATAR_URL_MAX + 8];
    snprintf(canonical, sizeof canonical, "%s%s", !strncmp(url, "//", 2) ? "https:" : "", url);
    fetch(PB_POST_IMAGE, canonical);
    queued.generation = ++post_image_generation;
}

void apply_post_image(const PbResult &result, bool discard) {
    if (!post_image_viewer || result.generation != post_image_generation) return;
    indicator(post_image_viewer, "post_image_busy", false);
    int32_t error = 0;
    auto texture = !discard && !result.result ? load_image_surface(result, error) : intrusive_ptr<graph::Surface>();
    if (!texture.get()) { label(post_image_viewer, "post_image_status", vt_str(S_ERR_IMAGE_LOAD)); return; }
    float width = texture->GetWidth(), height = texture->GetHeight();
    const float scale = width / 920 > height / 488 ? 920 / width : 488 / height;
    auto *image = post_image_viewer->FindChild("post_image_full");
    image->SetSize(width * scale, height * scale, 0);
    image->SetTexture(texture);
    image->Show();
}

// PAF looks up ideographs by locale. Under a Japanese, English or other
// non-Chinese locale they come only from the Japanese font, so every
// Simplified-only character (and Traditional ones outside JIS) draws as "_"
// although the Chinese font is loaded. A Chinese interface therefore runs
// under the matching Chinese locale; others keep the console's.
paf::Framework *app_framework;

// Plays a sound from the firmware's common resource; nothing is bundled.
// Each sound logs its lookup once.
void play_common_sound(const paf::IDParam &id, const char *name, bool &reported) {
    if (!app_framework) return;
    void *left = nullptr, *right = nullptr;
    uint32_t left_size = 0, right_size = 0, type = 0;
    int32_t rate = 0;
    const int32_t result = app_framework->GetCommonSound(id, &left, &left_size, &right, &right_size, &rate, &type);
    if (!reported) {
        reported = true;
        char trace[128];
        snprintf(trace, sizeof trace, "%s sound: result 0x%08x type %u size %u rate %d", name,
                 static_cast<unsigned>(result), static_cast<unsigned>(type), static_cast<unsigned>(left_size),
                 static_cast<int>(rate));
        vt_paf_log(trace);
    }
    auto *output = app_framework->GetSoundInstance();
    if (result < 0 || !left || !left_size || !output) return;
    output->PlaySound(static_cast<const char *>(left), left_size, rate, 1.0f, false);
}

// The system's own page-swipe sound (the LiveArea/home screen flick).
constexpr uint32_t page_swipe_sound = 0x5cec89a1;

void play_page_swipe_sound() {
    static bool reported;
    play_common_sound(paf::IDParam(page_swipe_sound), "Page swipe", reported);
}

Locale system_font_locale = Locale_Default, applied_font_locale = Locale_Default;

Locale font_locale_for(VtLangChoice lang) {
    if (lang == VT_LANG_ZH_CN) return Locale_ZH_S;
    if (lang == VT_LANG_ZH_TW) return Locale_ZH_T;
    return system_font_locale;
}

void apply_font_locale() {
    const Locale wanted = font_locale_for(vt_lang_effective());
    if (!app_framework || wanted == applied_font_locale) return;
    char trace[64];
    snprintf(trace, sizeof trace, "Font locale %d -> %d", applied_font_locale, wanted);
    vt_paf_log(trace);
    app_framework->SetLocale(wanted);
    applied_font_locale = wanted;
}

// Every label that is set once when its page is built. ready() runs before
// the backend has loaded the language, and pages outlive a language switch,
// so this runs after startup and after each language or region change.
// The category tabs are sized to their translated labels: fixed widths made
// for "Podcasts" left wide gaps around two-character Chinese labels.
void layout_category_tabs() {
    const char *tabs[] = {"tab_all", "tab_news", "tab_podcasts", "tab_music", "tab_live"};
    const char *labels[] = {"label_all", "label_news", "label_podcasts", "label_music", "label_live"};
    const char *texts[] = {vt_str(S_CAT_ALL), vt_str(S_CAT_NEWS), vt_str(S_CAT_PODCASTS),
                           vt_str(S_CAT_MUSIC), vt_str(S_CAT_LIVE)};
    // Row span, font size (tab_label style) and height match the resource.
    float center[5], width[5];
    vt_tab_layout(texts, 5, 27.0f, -240.0f, 366.0f, 30.0f, 72.0f, 14.0f, center, width);
    for (int i = 0; i < 5; ++i) {
        auto *tab = home->FindChild(tabs[i]);
        auto *text = home->FindChild(labels[i]);
        if (!tab || !text) continue;
        tab->SetSize(width[i], 54, 0);
        tab->SetPos(center[i], 3, 0);
        text->SetSize(width[i], 54, 0);
    }
}

void update_navigation_labels() {
    apply_font_locale();
    label(home, "label_nav_home", vt_str(S_TAB_HOME));
    label(home, "label_nav_shorts", vt_str(S_NAV_SHORTS));
    label(home, "label_nav_subs", vt_str(S_TAB_SUBS));
    label(home, "label_nav_account", vt_str(S_NAV_ACCOUNT));
    const char *categories[] = {"label_all", "label_news", "label_podcasts", "label_music", "label_live"};
    const VtStringId category_names[] = {S_CAT_ALL, S_CAT_NEWS, S_CAT_PODCASTS, S_CAT_MUSIC, S_CAT_LIVE};
    for (int i = 0; i < 5; ++i) label(home, categories[i], vt_str(category_names[i]));
    layout_category_tabs();
    label(home, "history_heading", vt_str(S_HISTORY));
    // The Shorts comment panel lives on the home scene.
    label(home, "comment_back", vt_str(S_BACK_TO_COMMENTS));
    label(home, "comment_retry_button", vt_str(S_RETRY));
    paint_channel_labels();
    if (saved_library) label(saved_library->root, "saved_library_retry", vt_str(S_RETRY));
}

void notice(const char *title, const char *body) {
    snprintf(notice_title, sizeof notice_title, "%s", title);
    snprintf(notice_body, sizeof notice_body, "%s", body);
}

void auth_closed(int result) {
    auth_dialog = auth_wait = false;
    if (has_queued && (queued.kind == PB_LOGIN || queued.kind == PB_LOGIN_QR || queued.kind == PB_POLL)) has_queued = false;
    if (job == PB_LOGIN || job == PB_LOGIN_QR || job == PB_POLL) { pb_cancel(); discard_result = true; }
    if (auth_parent) auth_parent->SetActivate(true);
    auth_parent = nullptr;
    if (watch) set_controls_visible(controls_before_auth);
    set_infobar(!fullscreen);
    if (result < 0) menu(vt_str(S_SIGN_IN), vt_str(S_ERR_SIGNIN_DIALOG), vt_str(S_RETRY), 403);
}

void sign_in() {
    if (auth_dialog || vt_dialog_active()) return;
    if (!watch && !info && (home_settle.active || home_swipe.dragging)) cancel_home_pager();
    if (!vt_dialog_open(plugin, vt_str(S_SIGN_IN), "", auth_closed)) {
        menu(vt_str(S_SIGN_IN), vt_str(S_ERR_DIALOG_UNAVAILABLE), vt_str(S_DONE), 499);
        return;
    }
    auth_dialog = true;
    auth_wait = false;
    auth_parent = watch ? watch : home;
    controls_before_auth = controls_visible;
    auth_parent->SetActivate(false);
    if (watch) set_controls_visible(false);
    set_infobar(true);
    fetch(PB_LOGIN);
}

void back(int32_t, ui::Handler *, ui::Event *event, void *) {
    if (post_image_viewer) {
        close_post_image();
        if (event) event->Consume();
        return;
    }
    if (watch_close_pending || home_return_until || watch_return_previous) {
        if (event) event->Consume();
        return;
    }
    if (watch_open_pending) {
        watch_open_pending = false;
        if (event) event->Consume();
        return;
    }
    if (vt_dialog_active()) {
        vt_dialog_close();
        if (event) event->Consume();
        return;
    }
    if (vt_settings_active()) {
        vt_settings_close();
        if (event) event->Consume();
        return;
    }
    if (player_options) {
        close_player_options();
        if (event) event->Consume();
        return;
    }
    if (search_box) search_pending = back_action;
    else if (info) {
        auth_wait = false;
        info = nullptr; close_page("info");
        (watch ? watch : home)->Show(); plugin->PageActivate(watch ? "watch" : "main");
        set_infobar(!fullscreen);
    } else if (fullscreen) set_fullscreen(false);
    else if (watch) {
        watch_return_previous = previous_page_count != 0;
        watch_close_pending = !watch_return_previous ||
            previous_pages[previous_page_count - 1].page != PreviousPage::Watch;
    } else if (shorts_portrait) shorts_rotate_pending = true;
    else if (shorts_visible && previous_page_count) {
        select_navigation(0, false);
        watch_return_previous = true;
    } else if (shorts_visible) { select_navigation(1); fetch(PB_HOME); }
    else if (channel_visible) return_from_channel();
    else if (saved_page != SavedPage::Closed) back_from_saved_library();
    else if (home_destination == history_destination) { account_subpage_motion = true; select_navigation(account_destination); }
    else menu(VITUBE_APP_NAME, vt_str(S_APP_HINT),
                vt_str(S_HISTORY), 401, vt_str(S_REFRESH), 402, vt_str(S_EXIT), 300);
    if (event) event->Consume();
}

void action(int32_t, ui::Handler *, ui::Event *event, void *userdata) {
    if (watch_close_pending || home_return_until || watch_return_previous) {
        if (event) event->Consume();
        return;
    }
    const int id = static_cast<int>(reinterpret_cast<intptr_t>(userdata));
    if (id == post_image_back_action) { close_post_image(); if (event) event->Consume(); return; }
    const bool home_avatar = id >= home_card_avatar_action &&
        id < home_card_avatar_action + first_channel_group * VT_PAGED_VIDEO_LIMIT;
    const bool channel_card = id >= 10000 + first_channel_group * VT_PAGED_VIDEO_LIMIT &&
        id < 10000 + feed_groups * VT_PAGED_VIDEO_LIMIT;
    const bool post_image = id >= post_image_action && id < post_image_action + channel_row_limit;
    const bool channel_row = (id >= channel_row_action && id < channel_row_action + channel_row_limit) || post_image;
    const bool channel_tab_button = id >= channel_tab_action && id < channel_tab_action + channel_tab_count;
    if (channel_visible && !watch && (channel_card || channel_row || channel_tab_button || id == channel_retry_action) &&
        (channel_swipe.dragging || sceKernelGetProcessTimeWide() < channel_click_until ||
         (channel_settle.active && !channel_tab_button))) {
        if (event) event->Consume();
        return;
    }
    if (search_box && (id == search_submit_action ||
        (id >= search_history_action && id < search_history_action + VT_SEARCHES_MAX))) {
        search_pending = id;
        if (event) event->Consume();
        return;
    }
    bool side_action=(id==204 || id==205 || (id>=220 && id<=222) ||
        (id>=1000 && id<1000+YT_LIST_MAX) || (id>=3000 && id<3000+comment_limit) ||
        (id>=4000 && id<4000+comment_limit) || (id>=5000 && id<5000+2*comment_limit));
    if (watch && side_action && (vt_watch_pager_busy(&watch_pager) ||
        sceKernelGetProcessTimeWide()<watch_pager.click_until)) {
        if (event) event->Consume();
        return;
    }
    if (!watch && !info && !channel_visible && (home_avatar || (id >= 10 && id < 15) ||
        (id >= 10000 && id < 10000 + feed_groups*VT_PAGED_VIDEO_LIMIT)) &&
        (home_swipe.dragging || sceKernelGetProcessTimeWide() < home_swipe_click_until)) {
        if (event) event->Consume();
        return;
    }
    if ((id == 202 || id == 505 || id == 506 || (id >= 600 && id <= 706)) && (media_busy() || !pb_player())) {
        if (watch) loading(watch, "video_busy", video_busy_visible, true);
        if (event) event->Consume();
        return;
    }
    if (id >= 400 && info && !search_box) back(0, nullptr, nullptr, nullptr);
    if (id >= 1 && id <= 4) select_navigation(id);
    if (home_avatar) {
        const int card = id - home_card_avatar_action;
        const int group = card / VT_PAGED_VIDEO_LIMIT, index = card % VT_PAGED_VIDEO_LIMIT;
        if (home_card_author_current() && group == home_group() && index < home_videos().count)
            open_home_card_author(home_videos().items[index]);
    } else if (id >= 10000 && id < 10000 + feed_groups*VT_PAGED_VIDEO_LIMIT) {
        int group=(id-10000)/VT_PAGED_VIDEO_LIMIT,index=(id-10000)%VT_PAGED_VIDEO_LIMIT;
        const auto &feed = video_feed_for_group(group);
        if (!home_settle.active && group==(channel_visible ? first_channel_group + channel_front : home_group()) &&
            index<feed.count) {
            if (feed.items[index].is_short || (channel_visible && active_channel_tab() == YT_CHANNEL_SHORTS)) {
                shorts_result_video = feed.items[index];
                shorts_result_pending = true;
            } else open_watch(feed.items[index], channel_visible && !watch);
        }
    }
    else if (watch && id >= 1000 && id < 1000 + feeds[1].count) {
        open_watch(feeds[1].items[id-1000], true);
    } else if (id >= 10 && id < 15) {
        home_category_pending = id - 10;
    } else if (id >= search_channel_action && id < search_channel_action + VT_PAGED_VIDEO_LIMIT && search_results_active()) {
        const size_t index = id - search_channel_action;
        if (index < search_view->channels.size()) {
            const auto &channel = search_view->channels[index].data.channel;
            queue_channel(channel.channel_id, channel.title, channel.avatar_url);
        }
    } else if (id >= search_subscribe_action && id < search_subscribe_action + VT_PAGED_VIDEO_LIMIT && search_results_active()) {
        const size_t index = id - search_subscribe_action;
        if (index < search_view->channels.size()) {
            auto &row = search_view->channels[index];
            subscription_action(row.subscription, row.data.channel.title, false);
        }
    } else if (id >= search_subscription_action && id < search_subscription_action + VT_PAGED_VIDEO_LIMIT && search_results_active()) {
        const size_t index = id - search_subscription_action;
        if (index < search_view->channels.size()) {
            auto &row = search_view->channels[index];
            subscription_action(row.subscription, row.data.channel.title, true);
        }
    } else if (id >= search_notification_action && id < search_notification_action + VT_PAGED_VIDEO_LIMIT && search_results_active()) {
        const size_t index = id - search_notification_action;
        if (index < search_view->channels.size()) show_notification_choices(search_view->channels[index].subscription);
    } else if (id >= search_card_action && id < search_card_action + VT_PAGED_VIDEO_LIMIT && search_results_active()) {
        const size_t index = id - search_card_action;
        if (index < search_view->cards.size()) {
            const auto &row = search_view->cards[index];
            if (row.playlist_id[0]) open_saved_library(SavedPage::Playlist, row.playlist_id, row.video.title);
            else if (row.video.is_short) { shorts_result_video = row.video; shorts_result_pending = true; }
            else open_watch(row.video);
        }
    } else if (id >= search_avatar_action && id < search_avatar_action + VT_PAGED_VIDEO_LIMIT && search_results_active()) {
        const size_t index = id - search_avatar_action;
        if (index < search_view->cards.size()) {
            const auto &video = search_view->cards[index].video;
            if (video.channel_id[0]) queue_channel(video.channel_id, video.channel, video.avatar_url);
        }
    } else if (id == search_filter_action && search_results_active()) {
        VtSettingChoice choices[] = {{vt_str(S_FILTER_ALL), search_filter_choice}, {vt_str(S_FILTER_VIDEOS), search_filter_choice + 1},
            {vt_str(S_NAV_SHORTS), search_filter_choice + 2}, {vt_str(S_PLAYLISTS), search_filter_choice + 3},
            {vt_str(S_FILTER_CHANNELS), search_filter_choice + 4}, {vt_str(S_FILTER_MUSIC), search_filter_choice + 5}};
        native_picker(vt_str(S_SEARCH_FILTERS), "", vt_str(S_SEARCH_RESULT_TYPE),
                      choices, YT_SEARCH_FILTER_COUNT, search_view->filter);
    } else if (id >= search_filter_choice && id < search_filter_choice + YT_SEARCH_FILTER_COUNT && search_results_active()) {
        const int filter = id - search_filter_choice;
        if (filter != search_view->filter) fetch(PB_SEARCH, search_text, filter);
    } else if (id == search_retry_action && search_results_active()) {
        if (search_view->cards.empty() && search_view->channels.empty()) fetch(PB_SEARCH, search_text, search_view->filter);
        else {
            search_view->failed = false;
            label(search_view->root, "search_results_empty", "");
            search_view->root->FindChild("search_results_retry")->Hide();
            search_view->root->FindChild("search_results_retry")->SetActivate(false);
        }
    } else if (id == 0) {
        open_search();
    } else if (id == 1) fetch(PB_HOME);
    else if (id == 2) {
        shorts_index=-1; shorts_fetching=true;
        populate_short_info();
        fetch(PB_SHORTS);
    }
    else if (id == 3) {
        if (logged_in) { subscription_selected=-1; rebuild_channel_strip();
            subscription_channels_needed=!subscription_channels_loaded; fetch(PB_SUBS); }
        else menu(vt_str(S_SUBSCRIPTIONS), vt_str(S_SIGNIN_FOR_SUBS), vt_str(S_SIGN_IN), 403);
    } else if (id == account_banner_action && home_destination == account_destination && !channel_visible) {
        if (logged_in) show_account_overlay(!account_overlay_visible, true);
        else sign_in();
    } else if (id == account_channel_action && home_destination == account_destination && !channel_visible && logged_in) {
        if (account_profile.channel_id[0]) queue_channel(account_profile.channel_id, account_profile.name, account_profile.avatar);
        else if (account_profile.name[0] && !account_profile.handle[0]) notice(vt_str(S_MY_CHANNEL), vt_str(S_NO_CHANNEL));
        else { account_open_channel = true; account_profile_needed = job != PB_ACCOUNT; }
    } else if (id == account_session_action && home_destination == account_destination && !channel_visible) {
        if (logged_in) menu(vt_str(S_SIGN_OUT), vt_str(S_SIGN_OUT_CONFIRM), vt_str(S_SIGN_OUT), 404);
        else sign_in();
    } else if (id == account_playlists_action && home_destination == account_destination && !watch && !channel_visible) {
        if (logged_in) { account_subpage_motion = true; open_saved_library(SavedPage::Playlists); }
        else menu(vt_str(S_PLAYLISTS), vt_str(S_SIGNIN_FOR_PLAYLISTS), vt_str(S_SIGN_IN), 403);
    } else if (id == active_download_action && saved_page == SavedPage::Downloads) {
        VtDownloadStatus status;
        vt_download_status(&status);
        if (status.state == VT_DOWNLOAD_RUNNING && status.generation == saved_library->download_generation)
            download_options(false);
    } else if (id == account_downloads_action || id == 822) {
        // From the personal page itself it pushes in like its other sub-pages.
        if (home_destination == account_destination && !channel_visible && saved_page == SavedPage::Closed)
            account_subpage_motion = true;
        else if (home_destination != account_destination || channel_visible) select_navigation(account_destination);
        open_saved_library(SavedPage::Downloads);
    } else if (id == saved_retry_action && saved_page != SavedPage::Closed && !watch) {
        saved_library->failed = false;
        saved_library->pending = true;
        update_saved_library_status();
    } else if (id >= saved_row_action && saved_page != SavedPage::Closed && !watch && !watch_open_pending) {
        const auto index = static_cast<size_t>(id - saved_row_action);
        if (index < saved_library->count()) {
            if (saved_page == SavedPage::Playlists) {
                const auto &row = saved_library->playlists[index];
                open_saved_library(SavedPage::Playlist, row.playlist_id, row.text);
            } else {
                const auto &row = saved_library->rows[index];
                open_watch(row.video, false, {}, row.itag);
            }
        }
    } else if (id == open_original_action && watch && watch_local_itag) {
        open_watch(selected_video, true);
    } else if (id >= account_preview_action && id < account_preview_action + account_history_count &&
               home_destination == account_destination && !channel_visible) {
        open_watch(account_history[id - account_preview_action]);
    } else if (id>=30000 && id<=30000+YT_LIST_MAX) {
        subscription_pending=id-30000;
    } else if (id>=channel_profile_action && id<channel_profile_action+subscription_channels.count) {
        const auto &channel = subscription_channels.items[id - channel_profile_action];
        queue_channel(channel.channel_id, channel.title, channel.avatar_url);
    } else if (id == channel_open_author && media_page()) {
        request_author_channel();
    } else if (id == channel_retry_action && channel_visible) {
        channel_tab_pending = active_channel_tab();
        update_subscription_channel(channel_subscription, channel_id, true);
    } else if (id == channel_banner_action && channel_visible) {
        set_channel_profile_visible(!channel_profile_visible, true);
    } else if (id == subscription_status_action) {
        if (media_page()) subscription_action(media_subscription, selected_video.channel, true);
        else if (channel_visible && channel_profile_visible)
            subscription_action(channel_subscription, channel_profile.title, true);
    } else if (id == notification_action) {
        if (media_page() && !watch_local_itag) show_notification_choices(media_subscription);
        else if (channel_visible && channel_profile_visible) show_notification_choices(channel_subscription);
    } else if (channel_visible && channel_tab_button) {
        const int tab = id - channel_tab_action;
        if (tab != (channel_target >= 0 ? channel_target : active_channel_tab()) || channel_tabs[tab].error[0])
            channel_tab_pending = tab;
    } else if (post_image && channel_visible && active_channel_tab() == YT_CHANNEL_POSTS) {
        const int index = id - post_image_action;
        if (index < channel_tabs[YT_CHANNEL_POSTS].row_count) {
            const auto &row = channel_rows[YT_CHANNEL_POSTS - YT_CHANNEL_PLAYLISTS][index];
            open_post_image(row.image_full[0] ? row.image_full : row.image);
        }
    } else if (channel_visible && channel_row) {
        const int index = id - channel_row_action;
        if (active_channel_tab() == YT_CHANNEL_PLAYLISTS && index < channel_tabs[YT_CHANNEL_PLAYLISTS].row_count)
            channel_row_pending = index;
    } else if (id == channel_back_action) {
        if (shorts_visible) back(0, nullptr, nullptr, nullptr);
        else if (channel_visible) return_from_channel();
        else if (saved_page != SavedPage::Closed) back_from_saved_library();
        else if (home_destination == history_destination) { account_subpage_motion = true; select_navigation(account_destination); }
    } else if (id == channel_subscribe_action && channel_visible && channel_profile_visible) {
        subscription_action(channel_subscription, channel_profile.title, false);
    } else if (id==250 || id==251) {
        if (shorts_visible) shorts_pending=shorts_index+(id==250?1:-1);
    } else if (id==252 && shorts_visible) {
        if (comments) close_comment_sheet();
        else {
            comments=true;
            if (!comment_loaded[0] && !comment_loading) request_comments("",comments_newest?1:0);
            update_comment_panel();
            open_comment_sheet();
        }
    } else if (id==253 && shorts_visible) {
        if (shorts_portrait && comments) {
            comments = false;
            shorts_title_expanded = false;
            update_comment_panel();
        }
        shorts_title_expanded=!shorts_title_expanded;
        show_short_details();
        if (shorts_title_expanded) measure_short_title();
        else { shorts_title_measuring=false;layout_short_info(true);shorts_description_measure=2; }
    } else if (id == shorts_rotate_action && shorts_visible) {
        shorts_rotate_pending = true;
    } else if (id == 5 && shorts_visible) open_player_options();
    else if (id == 5) open_player_options();
    else if (id == 540) {
        close_player_options();
        show_app_settings();
    } else if (id > notification_choice && id <= notification_choice + YT_NOTIFY_NONE) {
        queue_subscription_change(notification_channel_id, PB_SUBSCRIPTION_NOTIFY + id - notification_choice);
        notification_channel_id[0] = 0;
    } else if (id == 542) {
        close_player_options();
        if (logged_in) menu(vt_str(S_SIGN_OUT), vt_str(S_SIGN_OUT_CONFIRM), vt_str(S_SIGN_OUT), 404);
        else sign_in();
    }
    else if (id == 544 && watch && !watch_local_itag && !media_busy() && !video_pending() && pb_stream_info()->is_live) {
        fetch(PB_LIVE_EDGE, selected_video.video_id);
        queued.video = selected_video;
    }
    else if (id == 200) set_fullscreen(!fullscreen);
    else if (id == 203) open_player_options();
    else if (id == 209) set_controls_visible(!controls_visible);
    else if (id == 210 || id == 211) rate_video(id == 210 ? YT_RATING_LIKE : YT_RATING_DISLIKE);
    else if (id == 212) share_video();
    else if (id == 213) download_options();
    else if (id >= 3000 && id < 3000 + comment_count[0]) comment_detail(0, id - 3000);
    else if (id >= 4000 && id < 4000 + comment_count[1]) comment_detail(1, id - 4000);
    else if (id >= 5000 && id < 5000 + 2 * comment_limit && media_page()) {
        int group = (id - 5000) / comment_limit, index = (id - 5000) % comment_limit;
        if (index < comment_count[group] && comment_items[group][index].reply_token[0]) {
            comment_replies = true;
            request_comments(comment_items[group][index].reply_token, 3);
        }
    } else if (id == 220) menu(vt_str(S_COMMENTS), "", vt_str(S_SORT_TOP), 230, vt_str(S_SORT_NEWEST), 231);
    else if (id == 221 && comment_error && !comment_loading)
        request_comments(comment_retry.text, comment_retry.option);
    else if (id == 222) {
        comment_replies = false;
        if (comment_loading) {
            ++comment_generation; comment_requested = comment_loading = false;
            if (job == PB_COMMENTS) { pb_cancel(); discard_result = true; }
        }
        comment_error = false;
        if (!comment_loaded[0]) request_comments("", comments_newest ? 1 : 0);
        update_comment_panel();
    } else if (id == 230 || id == 231) {
        comments_newest = id == 231;
        comment_replies = false;
        request_comments("", comments_newest ? 1 : 0);
    } else if (id == 236 && watch) {
        watch_details_needed = true;
        watch_details_failed = false;
        watch_layout_check = 12;
        watch->FindChild("watch_details_retry")->Hide();
        watch->FindChild("watch_details_retry")->SetActivate(false);
    }
    else if (id == 507) close_player_options();
    else if (id == 505) quality_options();
    else if (id == 506) {
        close_player_options();
        speed_options();
    }
    else if (id == 201) back(0, nullptr, nullptr, nullptr);
    else if (id == 202 && media_page() && sceKernelGetProcessTimeWide()>=shorts_tap_until && !media_busy() && !(has_queued && queued.kind != PB_THUMB)) {
        VtDecoderPlayerStatus status; vt_decoder_get_status(pb_player(), &status);
        if (status.eof) { queued = {}; queued.kind = PB_SEEK; has_queued = true; }
        else if (shorts_visible && !watch) tap_short(sceKernelGetProcessTimeWide());
        else pb_pause(!status.paused);
    } else if (id == 208 && media_page()) {
        subscription_action(media_subscription, selected_video.channel, false);
    } else if (id == 204 || id == 205) {
        watch_tab_pending=id==205?1:0;
    } else if (id == 401) {
        const bool from_account = home_destination == account_destination || home_destination == history_destination;
        fetch(PB_HISTORY, "", from_account ? PB_HISTORY_FROM_ACCOUNT : 0);
    }
    else if (id == 402) {
        if (search_results_active()) fetch(PB_SEARCH, search_text, search_view->filter);
        else fetch(PB_HOME);
    }
    else if (id == 403) sign_in();
    else if (id == 404) fetch(PB_LOGOUT);
    else if (id >= 600 && id < 600 + PB_QUALITY_COUNT && media_page() && !watch_local_itag && !video_pending()) {
        const int resolution = pb_quality_levels[id - 600];
        if (resolution != pb_quality()) fetch(PB_QUALITY, "", resolution);
    }
    else if (id >= 700 && id <= 706) {
        static const int rates[] = {50, 75, 100, 125, 150, 175, 200};
        playback_speed = rates[id - 700];
        pb_speed(playback_speed);
    } else if (id >= 800 && id < 800 + YT_FORMATS_MAX && media_page() && !video_pending()) {
        if (!mutation(job) && !(has_queued && mutation(queued.kind))) {
            fetch(PB_DOWNLOAD, selected_video.video_id, id - 800);
            queued.video = selected_video;
        }
    } else if (id == 810 && media_page() && !video_pending()) {
        if (!mutation(job) && !(has_queued && mutation(queued.kind))) {
            fetch(PB_DOWNLOAD, selected_video.video_id, PB_DOWNLOAD_MP3);
            queued.video = selected_video;
        }
    } else if (id == 820) {
        vt_download_cancel_generation(cancel_download_generation);
        cancel_download_generation = 0;
    } else if (id == 821) {
        vt_mp3_download_cancel();
    }
    else if (id == 416) { if (shorts_visible) shorts_pending=shorts_index; else open_watch(selected_video, false, {}, watch_local_itag); }
    else if (id == 417) fetch(last_feed.kind, last_feed.text, last_feed.option);
    else if (id == 418) fetch(PB_INIT);
    else if (id == 300) { quitting = true; shorts_load.pending=0; fetch(PB_STOP); }
    else if (id == clear_data_action)
        menu(vt_str(S_CLEAR_DATA), vt_str(S_CLEAR_DATA_CONFIRM), vt_str(S_CLEAR_DATA), clear_data_confirm_action);
    else if (id == debug_menu_action) show_debug_menu();
    else if (id == demo_mode_off_action || id == demo_mode_on_action) {
        const int on = id == demo_mode_on_action;
        if (pb_demo_mode() != on) {
            if (pb_set_demo_mode(on) < 0) notice(vt_str(S_DEBUG_MENU), vt_str(S_ERR_SAVE_PREF));
            else {
                vt_paf_log(on ? "Demo mode on" : "Demo mode off");
                // Reload the home rows the same way a language change does.
                for (int i = 0; i < 5; ++i) category_valid[i] = category_error[i] = false;
                preferences_need_refresh = true;
            }
        }
    }
    else if (id == clear_data_confirm_action) {
        // The next launch wipes the folder before anything opens a file in it.
        if (vt_data_reset_request() == 0) { quitting = true; shorts_load.pending=0; fetch(PB_STOP); }
        else notice(vt_str(S_CLEAR_DATA), vt_str(S_ERR_CLEAR_DATA));
    }
    if (event) event->Consume();
}

void menu(const char *title, const char *body, const char *a, int ca,
          const char *b, int cb, const char *c, int cc) {
    VtSettingChoice choices[3];
    unsigned count = 0;
    if (ca) choices[count++] = {a, ca};
    if (cb) choices[count++] = {b, cb};
    if (cc) choices[count++] = {c, cc};
    if (count) native_choices(title, body, choices, count);
}

// Showing decoded frames in place as YUV420P2 textures (as wiliwili samples
// h264_vita's NV12 output in its own GXM renderer) would let the GPU convert
// them. PAF draws such surfaces black: confirmed on the device in 01.36, after
// 00.07's attempt had been confounded by an unrelated image bug. Kept off; the
// CPU conversion below (23 ms per 360p frame, 97 ms per 720p frame) is used.
constexpr bool video_yuv_surfaces = false;
// Frames the decoder rendered as RGBA (its codec engine converts the color;
// see vita-hw-decoder's direct RGBA mode) are shown in place, the way
// NetStream shows its players' RGBA output: no CPU work per frame. The
// surface uses the visible size with the decoder's row pitch, so codec
// padding at the right and bottom edges stays out of view.
// The decoder cycles through a fixed pool of frame buffers: one wrapper per
// buffer, made once. A texture shown on screen keeps its own reference.
struct FrameSurface {
    const void *pixels;
    uint32_t width, height, pitch;
    int rgba;
    intrusive_ptr<graph::Surface> surface;
};
constexpr int frame_surface_slots = 24;
FrameSurface *frame_surfaces;
unsigned frame_surface_next;
// The frame currently shown from decoder memory, if any.
bool video_borrowed;
VtDecoderFrame borrowed_frame;

void keep_closing_frame(ui::Widget *page) {
    if (!page || !video_borrowed) return;
    auto *plane = page->FindChild("video_frame");
    if (!plane) return;
    const VtDecoderFrame &frame = borrowed_frame;
    intrusive_ptr<graph::Surface> copy;
    if (frame.rgba && frame.pixels) {
        copy = new graph::Surface(gutil::GetDefaultSurfacePool(), frame.content_width, frame.content_height,
            ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
        auto *pixels = copy.get() ? static_cast<uint8_t *>(copy->Lock()) : nullptr;
        if (pixels) {
            const auto *source = static_cast<const uint8_t *>(frame.pixels);
            const size_t row = size_t(frame.content_width) * 4, stride = copy->GetStride(0);
            for (uint32_t y = 0; y < frame.content_height; ++y)
                memcpy(pixels + y * stride, source + size_t(y) * frame.pitch * 4, row);
            copy->Unlock();
            copy->TexFlush();
        } else copy.clear();
    }
    // Without a copy the fade shows no video rather than freed memory.
    show_video_texture(plane, copy);
}

intrusive_ptr<graph::Surface> frame_surface_for(const VtDecoderFrame &frame) {
    if (!frame_surfaces) frame_surfaces = new FrameSurface[frame_surface_slots]();
    const uint32_t width = frame.rgba ? frame.content_width : frame.texture_width;
    const uint32_t height = frame.rgba ? frame.content_height : frame.texture_height;
    for (int i = 0; i < frame_surface_slots; ++i) {
        auto &slot = frame_surfaces[i];
        if (slot.surface.get() && slot.pixels == frame.pixels && slot.width == width &&
            slot.height == height && slot.pitch == frame.pitch && slot.rgba == frame.rgba)
            return slot.surface;
    }
    auto &slot = frame_surfaces[frame_surface_next++ % frame_surface_slots];
    if (frame.rgba)
        slot.surface = new graph::Surface(width, height, ImageMode_RGBA8888, ImageOrder_Linear, 1,
            const_cast<void *>(frame.pixels), frame.pitch * 4, 1, false);
    else  // The UV plane follows the 16-row-aligned luma plane (h264_vita's layout).
        slot.surface = new graph::Surface(width, height, ImageMode_YUV420P2, ImageOrder_Linear, 1,
            const_cast<void *>(frame.pixels), frame.pitch, 1, false);
    slot.pixels = frame.pixels;
    slot.width = width;
    slot.height = height;
    slot.pitch = frame.pitch;
    slot.rgba = frame.rgba;
    static bool reported;
    if (!reported) {
        reported = true;
        char line[128];
        snprintf(line, sizeof line, "Video surface %s %ux%u pitch=%u (zero copy)",
            frame.rgba ? "RGBA8888" : "YUV420P2", width, height, frame.pitch);
        vt_paf_log(line);
    }
    return slot.surface;
}

void detach_video() {
    if (!video_surface) return;
    if (media_page()) show_video_texture(media_page()->FindChild("video_frame"), intrusive_ptr<graph::Surface>());
    auto *context = graph::ScreenSurface::GetRawContext();
    if (context) sceGxmFinish(context);
    // Wrappers point into decoder memory that seek/stop frees or reuses.
    if (frame_surfaces) for (int i = 0; i < frame_surface_slots; ++i) frame_surfaces[i] = {};
    video_borrowed = false;
    video_surface->clear();
    video_logged = false;
    for (int i = 0; i < 2; ++i) frame_textures[i].texture.clear();
    video_uploaded = video_failed = false;
    last_video_frame_at = 0;
    if (!video_request(job) && job != PB_STOP) vt_decoder_render_complete(pb_player());
}

void fetch(int kind, const char *text, int option) {
    PbRequest requested = {};
    requested.kind=kind; requested.option=option;
    snprintf(requested.text,sizeof requested.text,"%s",text);
    if (pb_startup_defer(&startup,&requested)) return;
    if (search_view && has_queued && queued.generation == search_view->generation &&
        (typed_search_request(queued.kind, queued.option) || queued.kind == PB_SEARCH_MORE)) {
        search_view->loading = false;
        search_view->pending = queued.kind == PB_SEARCH;
    }
    if (shorts_visible && feed_request(kind) && kind!=PB_INIT) {
        int destination=kind==PB_SUBS || kind==PB_CHANNEL_VIDEOS ? 3 : kind==PB_HOME ? 1 : 0;
        select_navigation(destination);
    }
    if (shorts_stop_pending && kind!=PB_STOP) {
        shorts_deferred=requested; shorts_has_deferred=true; return;
    }
    if (kind==PB_SHORTS) snprintf(shorts_sequence,sizeof shorts_sequence,"%s",text);
    bool tagged = option >= 100 && option < 105 && feed_request(kind);
    if (tagged) { category_busy[option-100]=true; category_error[option-100]=false; }
    if (kind == PB_HOME && !tagged) {
        cancel_home_pager(); select_navigation(1); paint_category(0);
        auto &pane=home_panes[home_front];
        if (pane.category!=0) {
            pane.category=0;
            if (category_valid[0]) replace_feed(pane.group, category_cache[0]);
            else replace_feed(pane.group, empty_home_feed);
        }
        ensure_category(0,true); return;
    }
    if (kind == PB_HISTORY) {
        if (option && home_destination == account_destination && saved_page == SavedPage::Closed && !channel_visible)
            account_subpage_motion = true;
        select_navigation(option ? history_destination : 0);
        replace_feed(home_group(), empty_home_feed);
    }
    if (typed_search_request(kind, option) && !begin_search_results(requested.text, option)) {
        notice(vt_str(S_TAB_SEARCH), vt_str(S_ERR_SEARCH_PAGE));
        return;
    }
    if (feed_request(kind) && !tagged && kind!=PB_INIT) {
        cancel_home_pager();
        auto &pane = home_panes[home_front];
        pane.category = -1;
        pane.generation = ++feed_generation;
        home_videos().continuation[0] = '\0';
    }
    queued={}; queued.kind=kind; queued.option=option;
    snprintf(queued.text,sizeof queued.text,"%s",requested.text); has_queued=true;
    if (typed_search_request(kind, option)) queued.generation = search_view->generation;
    if (job && !mutation(job)) { pb_cancel(); discard_result=true; }
    if (feed_request(kind) && kind!=PB_INIT && !tagged) {
        last_feed=queued;
        label(home,"home_status",""); home_footer(false);
    }
    if (tagged && option-100==home_category) last_feed=queued;
}

void fill_channel_metadata(int group, int first) {
    if (group!=1 && home_destination==3 && subscription_selected>=0 && subscription_selected<subscription_channels.count) {
        const auto &channel=subscription_channels.items[subscription_selected];
        for (int i=first;i<feeds[group].count;++i) {
            auto &video=feeds[group].items[i];
            if (!video.channel[0]) snprintf(video.channel,sizeof video.channel,"%s",channel.title);
            if (!video.channel_id[0]) snprintf(video.channel_id,sizeof video.channel_id,"%s",channel.channel_id);
            if (!video.avatar_url[0]) snprintf(video.avatar_url,sizeof video.avatar_url,"%s",channel.avatar_url);
        }
    }
}

void rebuild_feed_cells(int group, int anchor) {
    auto *list = group >= first_channel_group ? channel_panes[group - first_channel_group].list : group == 1 ?
        static_cast<ui::ListView *>(watch->FindChild("suggested_list")) : pane_for_group(group).list;
    const size_t old = list->GetCellNum(0);
    if (old) list->DeleteCell(0, 0, old);
    for (int i = 0; i < VT_PAGED_VIDEO_LIMIT; ++i) {
        cells[group][i] = nullptr;
        thumbs[group*VT_PAGED_VIDEO_LIMIT+i].clear();
        thumb_failed[group][i] = false;
    }
    const auto &feed = video_feed_for_group(group);
    if (feed.count) {
        list->InsertCell(0, 0, feed.count);
        // Native home-list focus keeps the scrolling header in view initially;
        // forcing the first card to HEAD would skip that 84px inset.
        if (anchor >= 0) list->SetFocus(0, anchor, ui::ListView::FOCUS_ALIGN_TYPE_TAIL, nullptr);
        else if (group == 1) list->SetFocus(0, 0, ui::ListView::FOCUS_ALIGN_TYPE_HEAD, nullptr);
    }
}

void update_home_empty_state(int group) {
    if (search_results_active()) return;
    if (channel_visible || home_destination == account_destination || group != home_group() || home_settle.active || home_swipe.dragging) return;
    const bool empty = !feeds[group].count && !feeds[group].continuation[0];
    label(home, "home_status", empty ? vt_str(home_destination == history_destination ? S_EMPTY_HISTORY :
        S_EMPTY_HOME) : "");
    home_footer(empty);
}

void reset_feed_widgets(int group) {
    fill_channel_metadata(group, 0);
    rebuild_feed_cells(group);
    if (group != 1) {
        auto &pane=pane_for_group(group);
        pane.generation = ++feed_generation;
        pane.page_failed = false;
        rect(pane.list,119,32,810,512);
        if (pane.bar) rect(pane.bar,953,32,8,512);
        update_home_empty_state(group);
    }
}

void replace_feed(int group, const yt_video_list_t &videos) {
    vt_video_feed_replace(&feeds[group], &videos);
    reset_feed_widgets(group);
}

void replace_feed(int group, const VtVideoFeed &videos) {
    feeds[group] = videos;
    reset_feed_widgets(group);
}

void apply_video_page(const PbResult &result) {
    for (auto &pane : home_panes) {
        if (pane.generation != result.generation) continue;
        if (result.result < 0) {
            // Rearm when the reader scrolls away and reaches the bottom again.
            pane.page_failed = true;
            return;
        }
        auto &feed = feeds[pane.group];
        const int old_count = feed.count;
        int anchor = old_count - 1;
        if (old_count + result.videos.count > VT_PAGED_VIDEO_LIMIT)
            anchor = visible_anchor(pane.list, old_count);
        const int dropped = vt_video_feed_append(&feed, &result.videos);
        const int first_new = old_count - dropped;
        fill_channel_metadata(pane.group, first_new);
        if (dropped) rebuild_feed_cells(pane.group, anchor > dropped ? anchor - dropped : 0);
        else if (feed.count > first_new) pane.list->InsertCell(0, first_new, feed.count - first_new);
        if (pane.category >= 0) category_cache[pane.category] = feed;
        if (!feed.count) update_home_empty_state(pane.group);
        return;
    }
}

intrusive_ptr<graph::Surface> load_image_surface(const PbResult &result, int32_t &error) {
    auto file = MemFile::Open(result.image, result.image_size, &error);
    if (error != 0) return {};
    // The firmware's derived-to-base shared file view is the one used by BHBB/NetStream.
    auto &image_file = reinterpret_cast<common::SharedPtr<File>&>(file);
    return graph::Surface::Load(gutil::GetDefaultSurfacePool(), image_file);
}

void apply_thumb_result(const PbResult &result) {
    int group = result.option / VT_PAGED_VIDEO_LIMIT, i = result.option % VT_PAGED_VIDEO_LIMIT;
    const auto *feed = group >= 0 && group < feed_groups ? &video_feed_for_group(group) : nullptr;
    bool current_thumb = feed && i >= 0 && i < feed->count &&
        (group < first_channel_group || result.generation == channel_panes[group - first_channel_group].revision) &&
        !strcmp(result.video_id, feed->items[i].video_id);
    if (current_thumb && result.result == 0 && (group != 1 || watch) && cells[group][i]) {
        int32_t image_error = 0;
        auto tex = load_image_surface(result, image_error);
        // vt_paf_log opens, appends and closes a file on the memory card under
        // the global I/O lock, on this UI thread: only failures are logged.
        if (!tex.get()) {
            char trace[160];
            snprintf(trace, sizeof trace, "Thumbnail %d bytes=%u file=0x%08x did not decode",
                result.option, static_cast<unsigned>(result.image_size), static_cast<unsigned>(image_error));
            vt_paf_log(trace);
        }
        thumbs[result.option] = tex;
        if (!tex.get()) thumb_failed[group][i] = true;
        indicator(cells[group][i], "card_busy", false);
        if (tex.get()) {
            auto *image = cells[group][i]->FindChild("card_image");
            image->SetTexture(tex);
            image->Show();
        }
    }
    if (current_thumb && result.result != 0) {
        thumb_failed[group][i] = true;
        if ((group != 1 || watch) && cells[group][i]) indicator(cells[group][i], "card_busy", false);
        vt_paf_log("Thumbnail download failed");
    }
}

bool set_banner_image(ui::Widget *widget, const PbResult &result, float aspect) {
    if (result.result < 0) return false;
    int32_t error = 0;
    auto texture = load_image_surface(result, error);
    if (!texture.get() || !texture->GetWidth() || !texture->GetHeight()) return false;
    widget->SetTexture(texture);
    auto *plane = static_cast<graph::PlaneObj *>(widget->GetDrawObj(ui::Plane::OBJ_PLANE));
    if (plane) {
        const float source = float(texture->GetWidth()) / texture->GetHeight();
        const float w = source > aspect ? aspect / source : 1.0f;
        const float h = source < aspect ? source / aspect : 1.0f;
        plane->SetTexRegion(math::v4((1 - w) / 2, (1 - h) / 2, w, h));
    }
    widget->Show();
    return true;
}

// Images from the worker reuse the same appliers as backend results. The
// backend validated non-thumbnail images before handing them over, so the
// same checks run here before anything is decoded.
// ---- Scroll-aware image decoding and frame statistics ----
// Decoding a JPEG into a texture runs on this UI thread and costs several
// milliseconds on the Vita. Since images download almost instantly, those
// decodes landed exactly while a list scrolled new cells in, and scrolling
// stuttered. While the user is moving a list, finished downloads wait in the
// image worker; they are decoded once the list has been still for a moment.
constexpr uint64_t image_decode_quiet_us = 700000;  // covers most flick inertia
constexpr uint64_t slow_frame_us = 25000;
constexpr uint64_t frame_stats_window_us = 10000000;
uint64_t list_motion_at;
float motion_touch_x = -1, motion_touch_y = -1;
struct FrameStats {
    uint64_t window_start, last_tick, worst_us, decode_us, decode_max_us;
    unsigned frames, slow, decodes, deferred;
} frame_stats;

bool list_in_motion(uint64_t now) { return list_motion_at && now - list_motion_at < image_decode_quiet_us; }

// Long frames are logged one by one (boot.log lines carry their time), and
// the main-thread steps that can be expensive log themselves when slow, so a
// stall can be pinned on our tick work or on PAF's own layout and drawing.
constexpr uint64_t stall_frame_us = 150000, slow_step_us = 50000;
SlowStep::SlowStep(const char *name) : name_(name), start_(sceKernelGetProcessTimeWide()) {}
SlowStep::~SlowStep() {
    const uint64_t spent = sceKernelGetProcessTimeWide() - start_;
    if (spent < slow_step_us) return;
    char line[96];
    snprintf(line, sizeof line, "Slow step %s %.0fms", name_, spent / 1000.0);
    vt_paf_log(line);
}

// Where a played video frame's main-thread time goes: GPU finish, texture
// lock, NV12->RGBA conversion, unlock/flush, and the CDRAM->RAM copy before
// the conversion. One summary every five seconds.
struct VideoCostTotals { uint64_t sum[5], max[5], window_start; unsigned count[5]; } video_costs;
VideoCost::VideoCost(int step) : step_(step), start_(sceKernelGetProcessTimeWide()) {}
VideoCost::~VideoCost() {
    const uint64_t now = sceKernelGetProcessTimeWide(), spent = now - start_;
    auto &t = video_costs;
    t.sum[step_] += spent; ++t.count[step_];
    if (spent > t.max[step_]) t.max[step_] = spent;
    if (!t.window_start) t.window_start = now;
    if (now - t.window_start < 5000000) return;
    char line[200];
    int n = snprintf(line, sizeof line, "Video costs over 5s:");
    static const char *const names[] = {"finish", "lock", "convert", "unlock", "copy"};
    for (int i = 0; i < 5; ++i)
        n += snprintf(line + n, sizeof line - n, " %s n=%u avg=%.1f max=%.1f", names[i], t.count[i],
            t.count[i] ? t.sum[i] / 1000.0 / t.count[i] : 0.0, t.max[i] / 1000.0);
    vt_paf_log(line);
    t = {};
}

// A moving touch, a held direction/shoulder button or a deflected stick.
// A finger resting in place, or a tap, is not motion.
void sample_list_motion(uint64_t now) {
    namespace touch = inputdevice::touchscreen;
    bool touching = false;
    for (int i = 0; i < touch::MAX_REGION_NUM && !touching; ++i) {
        const touch::Data *point = nullptr;
        touch::GetData(touch::PORT_FRONT, i, &point);
        if (!point || (point->state != touch::Data::STATE_PRESS && point->state != touch::Data::STATE_MOVE)) continue;
        float x = 0, y = 0;
        if (touch::GetPointFromTopleft(touch::PORT_FRONT, i, x, y) < 0) continue;
        if (motion_touch_x >= 0 && (fabsf(x - motion_touch_x) > 2 || fabsf(y - motion_touch_y) > 2)) list_motion_at = now;
        motion_touch_x = x;
        motion_touch_y = y;
        touching = true;
    }
    if (!touching) motion_touch_x = motion_touch_y = -1;
    SceCtrlData pad = {};
    if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0) {
        constexpr unsigned moving = SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT |
            SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER;
        // Stick bytes only mean something in an analog sampling mode.
        SceCtrlPadInputMode mode = SCE_CTRL_MODE_DIGITAL;
        const bool analog = sceCtrlGetSamplingMode(&mode) >= 0 && mode != SCE_CTRL_MODE_DIGITAL;
        if ((pad.buttons & moving) ||
            (analog && (abs(int(pad.ly) - 128) > 48 || abs(int(pad.ry) - 128) > 48)))
            list_motion_at = now;
    }
}

// One summary line at most every ten seconds, written only while no list
// moves (vt_paf_log touches the memory card), and only if anything happened.
void record_frame(uint64_t now) {
    auto &stats = frame_stats;
    if (stats.last_tick) {
        const uint64_t interval = now - stats.last_tick;
        ++stats.frames;
        if (interval > slow_frame_us) ++stats.slow;
        if (interval > stats.worst_us) stats.worst_us = interval;
        if (interval > stall_frame_us) {
            char line[64];
            snprintf(line, sizeof line, "Stalled frame %.0fms", interval / 1000.0);
            vt_paf_log(line);
        }
    }
    stats.last_tick = now;
    if (!stats.window_start) stats.window_start = now;
    if (now - stats.window_start < frame_stats_window_us || list_in_motion(now)) return;
    if (stats.slow || stats.decodes) {
        char line[200];
        snprintf(line, sizeof line,
            "Frames %u slow(>25ms)=%u worst=%.1fms; image decodes=%u avg=%.1fms max=%.1fms; deferred frames=%u",
            stats.frames, stats.slow, stats.worst_us / 1000.0, stats.decodes,
            stats.decodes ? stats.decode_us / 1000.0 / stats.decodes : 0.0, stats.decode_max_us / 1000.0,
            stats.deferred);
        vt_paf_log(line);
    }
    stats = {};
    stats.window_start = stats.last_tick = sceKernelGetProcessTimeWide(); // excludes the log write
}

void poll_image_results() {
    SlowStep step("image results");
    static PbResult converted;
    VtImageResult image;
    const uint64_t now = sceKernelGetProcessTimeWide();
    // A long continuous scroll (or a misread input) must not starve images:
    // after two seconds of deferral, one image still goes through every
    // tenth frame.
    static uint64_t deferring_since;
    static unsigned deferred_frames;
    if (list_in_motion(now)) {
        if (!deferring_since) deferring_since = now;
        ++frame_stats.deferred;
        if (now - deferring_since < 2000000 || ++deferred_frames % 10) return;
    } else deferring_since = 0;
    // Even when still, a burst of finished downloads is spread over frames.
    int decoded = 0;
    while (decoded < image_results_per_frame && vt_image_poll(&image)) {
        ++decoded;
        const uint64_t decode_start = sceKernelGetProcessTimeWide();
        bool valid = image.result == 0 && image.image;
        if (valid && image.kind == PB_AVATAR) valid = yt_avatar_image_valid(image.image, image.image_size);
        else if (valid && image.kind != PB_THUMB) valid = yt_image_valid(image.image, image.image_size, 2048);
        converted.kind = image.kind;
        converted.option = image.option;
        converted.result = valid ? 0 : -1;
        converted.generation = image.generation;
        memcpy(converted.video_id, image.video_id, sizeof converted.video_id);
        snprintf(converted.avatar_key, sizeof converted.avatar_key, "%s", image.tag);
        snprintf(converted.avatar_url, sizeof converted.avatar_url, "%s", image.url);
        converted.image = valid ? image.image : nullptr;
        converted.image_size = valid ? image.image_size : 0;
        switch (image.kind) {
        case PB_THUMB: apply_thumb_result(converted); break;
        case PB_SEARCH_IMAGE: apply_search_result(converted, false); break;
        case PB_CHANNEL_BANNER: apply_channel_banner(converted); break;
        case PB_ACCOUNT_BANNER: apply_account_banner(converted); break;
        case PB_ACCOUNT_THUMB: apply_account_thumb(converted); break;
        case PB_AVATAR: vt_avatar_complete(&converted); break;
        default: break;
        }
        const uint64_t decode_time = sceKernelGetProcessTimeWide() - decode_start;
        ++frame_stats.decodes;
        frame_stats.decode_us += decode_time;
        if (decode_time > frame_stats.decode_max_us) frame_stats.decode_max_us = decode_time;
        free(image.image);
        converted.image = nullptr;
        converted.image_size = 0;
    }
}

bool image_url_usable(const char *url) { return url && !strncmp(url, "https://", 8); }

// Thumbnails no longer wait for an idle backend: the image worker keeps a
// short queue of its own, refilled every frame for the visible feed.
void pump_feed_thumbnails() {
    if (!startup.ready || shorts_visible || shorts_stop_pending || home_flight.active || channel_flight.active ||
        search_box || quitting || (watch && comments) ||
        (home_destination == account_destination && !watch && !channel_visible) ||
        (search_results_active() && !watch)) return;
    static int thumb_group = -1;
    bool preview_visible = (home_swipe.dragging && pager_offset!=0) || (home_settle.active && pager_target>=0);
    int group = watch ? 1 : preview_visible ? home_panes[1-home_front].group : home_group();
    if (!watch && channel_visible) {
        const bool channel_neighbor = (channel_swipe.dragging && channel_swipe.offset != 0) ||
            (channel_settle.active && channel_target >= 0);
        group = first_channel_group + (channel_neighbor ? 1 - channel_front : channel_front);
    }
    // Thumbnails queued for a feed that is no longer on screen would only delay this one.
    if (group != thumb_group) { vt_image_clear_pending(PB_THUMB); thumb_group = group; }
    const auto &feed = video_feed_for_group(group);
    const uint64_t generation = group >= first_channel_group ? channel_panes[group - first_channel_group].revision : 0;
    for (int i = 0; i < feed.count; ++i) {
        if (!cells[group][i] || thumbs[group*VT_PAGED_VIDEO_LIMIT+i].get() || thumb_failed[group][i]) continue;
        char url[160];
        snprintf(url, sizeof url, "https://i.ytimg.com/vi/%s/mqdefault.jpg", feed.items[i].video_id);
        if (image_worker) {
            if (vt_image_pending(PB_THUMB) >= thumb_pending_limit) break;
            if (vt_image_submit(PB_THUMB, group*VT_PAGED_VIDEO_LIMIT+i, generation, feed.items[i].video_id, url, nullptr) < 0) break;
            continue;
        }
        // Fallback when the worker could not start: one at a time through the idle backend.
        if (job || has_queued) break;
        fetch(PB_THUMB, url, group*VT_PAGED_VIDEO_LIMIT+i);
        queued.video = feed.items[i];
        queued.generation = generation;
        break;
    }
}

void pump_avatar_images() {
    if ((shorts_visible && shorts_load.pending) || shorts_stop_pending || home_flight.active ||
        channel_flight.active || search_box) return;
    int room = avatar_pending_limit - vt_image_pending(PB_AVATAR);
    if (room <= 0) return;
    // In-flight keys are listed again until they complete, so ask for extra.
    static char keys[avatar_pending_limit * 2][VT_AVATAR_KEY_MAX];
    const int count = vt_avatar_pending_urls(keys, avatar_pending_limit * 2, media_page() != nullptr, comments, comment_replies);
    for (int i = 0; i < count && room > 0; ++i) {
        char url[YT_AVATAR_URL_MAX];
        if (!yt_avatar_url(url, sizeof url, keys[i]) || !image_url_usable(url)) {
            // Same outcome as a failed backend lookup: keep the placeholder, stop asking.
            static PbResult failed;
            failed.kind = PB_AVATAR;
            failed.result = -1;
            snprintf(failed.avatar_key, sizeof failed.avatar_key, "%s", keys[i]);
            failed.avatar_url[0] = '\0';
            vt_avatar_complete(&failed);
            continue;
        }
        const int submitted = vt_image_submit(PB_AVATAR, 0, 0, nullptr, url, keys[i]);
        if (submitted < 0) break;
        if (submitted > 0) --room;
    }
}

// Images other than feed thumbnails: banners, search art, account previews
// and URL avatars. All of them only run through the worker; without it the
// original backend paths in each screen's poll function still apply.
void pump_worker_images() {
    if (!image_worker || !startup.ready || quitting) return;
    pump_search_images();
    if (channel_visible && channel_banner_needed) {
        if (!image_url_usable(channel_profile.banner)) channel_banner_needed = false;
        else vt_image_submit(PB_CHANNEL_BANNER, 0, channel_session, nullptr, channel_profile.banner, nullptr);
    }
    pump_account_images();
    pump_avatar_images();
}

void poll_pagination() {
    if (!startup.ready || job || has_queued || info || quitting || auth_wait || player_options ||
        vt_settings_active() || vt_dialog_active() || home_return_until || watch_close_pending ||
        watch_open_pending || shorts_stop_pending) return;
    if (media_page()) {
        if (!comments || fullscreen || comment_loading || comment_error || watch_entry_until ||
            vt_watch_pager_busy(&watch_pager) || shorts_motion.active || shorts_pending >= 0) return;
        const int group = comment_replies ? 1 : 0;
        if (comment_loaded[group] && comment_tokens[group][0] && at_list_tail(comment_list(group), comment_count[group]))
            request_comments(comment_tokens[group], comment_replies ? 4 : 2);
        return;
    }
    if (channel_visible) { poll_channel_pagination(); return; }
    if (search_results_active()) return;
    if (!home->IsActivated() || home_settle.active || home_swipe.dragging || home_destination == 4) return;
    auto &pane = home_panes[home_front];
    const auto &feed = feeds[pane.group];
    if (!feed.continuation[0] || !feed.continuation_source ||
        (pane.category >= 0 && category_busy[pane.category])) return;
    if (!at_list_tail(pane.list, feed.count)) {
        pane.page_failed = false;
        return;
    }
    if (pane.page_failed) return;
    queued = {};
    queued.kind = PB_MORE;
    // Home tab pages are filtered by demo mode; subscriptions are not.
    queued.option = feed.continuation_source | (pane.category >= 0 ? PB_MORE_HOME : 0);
    queued.generation = pane.generation;
    snprintf(queued.text, sizeof queued.text, "%s", feed.continuation);
    has_queued = true;
}

bool list_at_top(ui::ListView *list, ui::Widget *header) {
    const float origin = (vt_widget_height(list) - vt_widget_height(header)) / 2;
    return vt_widget_center_y(header, list) <= origin + 3;
}

void refresh_current_page() {
    if (channel_visible) {
        const int tab = active_channel_tab();
        request_channel_tab(tab, true);
        bind_channel_pane(channel_front, tab, true);
        refresh_kind = PB_CHANNEL_TAB;
    } else if (shorts_visible) {
        reset_short_pager();
        shorts_fetching = true;
        shorts_more_needed = false;
        fetch(PB_SHORTS);
        refresh_kind = PB_SHORTS;
    } else if (home_destination == 3 && logged_in) {
        if (subscription_selected >= 0 && subscription_selected < subscription_channels.count) {
            fetch(PB_CHANNEL_VIDEOS, subscription_channels.items[subscription_selected].channel_id, subscription_selected);
            refresh_kind = PB_CHANNEL_VIDEOS;
        } else { fetch(PB_SUBS); refresh_kind = PB_SUBS; }
    } else if (home_destination == 1) {
        ensure_category(home_category, true);
        refresh_kind = home_category ? PB_SEARCH : PB_HOME;
    }
}

void poll_pull_refresh() {
    const uint64_t now = sceKernelGetProcessTimeWide();
    const bool eligible = startup.ready && home && home->IsActivated() && !watch && !info && !player_options &&
        !post_image_viewer && !home_return_until && !quitting && !leaving && !refresh_kind &&
        !vt_settings_active() && !vt_dialog_active() && !home_settle.active && !channel_settle.active &&
        !shorts_stop_pending && !shorts_motion.active && !shorts_waiting && !shorts_load.pending &&
        !mutation(job) && !(has_queued && mutation(queued.kind)) && !feed_request(job) && job != PB_CHANNEL_TAB &&
        job != PB_SHORTS && (channel_visible || shorts_visible || home_destination == 1 || home_destination == 3);
    if (!eligible) {
        if (!refresh_kind) vt_pull_refresh_cancel(&pull_refresh, now);
        return;
    }
    VtHomeSwipe reader = {};
    reader.pointer = pull_refresh.pointer;
    reader.last_x = pull_refresh.last_x; reader.last_y = pull_refresh.last_y;
    reader.tracking = pull_refresh.tracking;
    auto touch = read_swipe_touch(reader);
    bool at_top = false, inside = false;
    if (shorts_visible) {
        if (shorts_portrait) vt_shorts_portrait_point(&touch.x, &touch.y);
        at_top = shorts_index == 0 && !comments && !shorts_title_expanded;
        inside = shorts_portrait ? touch.x >= 0 && touch.x < 435 && touch.y >= 0 && touch.y < 808 :
            touch.x >= 328 && touch.x < 616 && touch.y >= 32 && touch.y < 544;
    } else if (channel_visible) {
        auto &pane = channel_panes[channel_front];
        at_top = list_at_top(pane.list, pane.header);
        inside = touch.x >= 104 && touch.y >= 104 && touch.y < 500;
    } else {
        auto &pane = home_panes[home_front];
        at_top = list_at_top(pane.list, pane.root->FindChild("home_pager_header"));
        inside = touch.x >= 104 && touch.y >= 116 && touch.y < 500;
    }
    const bool refresh = vt_pull_refresh_touch(&pull_refresh, touch.contacts, touch.pointer, touch.pressed, touch.released,
        touch.x, touch.y, at_top && inside, now);
    if (vt_pull_refresh_owns(&pull_refresh))
        home_swipe_click_until = channel_click_until = shorts_tap_until = now + 200000;
    if (refresh) {
        refresh_current_page();
    }
}

void draw_pull_refresh() {
    if (!refresh_canvas || !refresh_viewport) return;
    const float offset = vt_pull_refresh_update(&pull_refresh, sceKernelGetProcessTimeWide());
    const bool visible = offset > 0.05f && !watch && !info && !post_image_viewer && !player_options && !quitting;
    loading(home, "pull_refresh_busy", refresh_busy, visible);
    if (!visible) { refresh_canvas->Hide(); return; }
    const bool portrait = shorts_visible && shorts_portrait;
    refresh_canvas->SetSize(portrait ? 544 : 960, portrait ? 960 : 544, 0);
    rotate_shorts_canvas(refresh_canvas, portrait);
    const float center_x = portrait ? 272 : shorts_visible ? 472 : 532;
    const float top = portrait ? 0 : shorts_visible ? 32 : channel_visible ? 104 : 116;
    rect(refresh_viewport, center_x - 36, top, 72, 144, portrait ? 544 : 960, portrait ? 960 : 544);
    auto *spinner = home->FindChild("pull_refresh_busy");
    spinner->SetPos(0, 96 - offset, 0);
    spinner->SetMetaAlpha(offset < 24 ? offset / 24 : 1);
    refresh_canvas->Show();
}

// Everything the frontend does with one finished backend request: job
// bookkeeping, login changes, then the page that owns the result kind.
void apply_backend_result(const PbResult *result) {
    char step_name[32];
    snprintf(step_name, sizeof step_name, "backend result %d", result->kind);
    SlowStep step(step_name);
    job = 0; job_category = -1;
    const bool login_changed = logged_in != (result->logged_in != 0);
    if (login_changed) {
        logged_in = result->logged_in != 0;
        if (!logged_in) {
            pending_subscription_change = {};
            account_profile = {};
            reset_account_banner();
            watch_history_progress = {};
            pending_watch_report = {};
            watch_report_retry_after = 0;
            watch_report_failures = 0;
            account_open_channel = false;
            if (account_page) vt_avatar_bind(account_page->FindChild("account_avatar"), "", nullptr, VT_AVATAR_HOME);
        }
        account_profile_needed = account_history_needed = logged_in;
        for (auto *view : {&channel_subscription, &media_subscription}) {
            view->state = YT_SUBSCRIPTION_UNKNOWN;
            view->confirmed_at = 0;
            update_subscription_channel(*view, view->channel_id, true);
        }
        if (search_view) for (auto &row : search_view->channels) {
            row.subscription = {};
            update_subscription_channel(row.subscription, row.data.channel.channel_id, true);
        }
        update_subscription_widgets();
    }
    if (result->kind == PB_INIT || typed_search_request(result->kind, result->option)) {
        search_history = result->search_history;
        if (search_box) refresh_search_history();
    }
    if (result->option>=100 && result->option<105 && feed_request(result->kind)) category_busy[result->option-100]=false;
    // A new category may discard an old STOP's UI result, but the
    // completed stop must still release the return-to-Home state.
    if (result->kind == PB_STOP) leaving = false;
    if (result->kind == PB_STOP && shorts_stop_pending) {
        shorts_stop_pending=shorts_stop_started=false;
        reset_short_comments(); vt_avatar_clear_watch();
        if (shorts_has_deferred) {
            shorts_has_deferred=false;
            fetch(shorts_deferred.kind,shorts_deferred.text,shorts_deferred.option);
        }
    }
    bool discard = discard_result && result->kind != PB_INIT; discard_result = false;
    if (result->kind == refresh_kind) {
        refresh_kind = 0;
        vt_pull_refresh_finish(&pull_refresh, sceKernelGetProcessTimeWide());
    }
    const bool search_result = typed_search_request(result->kind, result->option) ||
        result->kind == PB_SEARCH_MORE || result->kind == PB_SEARCH_PROFILE || result->kind == PB_SEARCH_IMAGE;
    if (search_result) apply_search_result(*result, discard);
    if (result->kind == PB_POST_IMAGE) apply_post_image(*result, discard);
    if (history_preview.update(*result, discard) || login_changed) {
        const auto &recent = history_preview.visible(logged_in);
        apply_account_history(recent.items, recent.count);
    }
    if (result->kind == PB_OPEN && result->result == 0) {
        watch_history_progress = {};
        ++watch_history_session;
    }
    if (discard && result->kind == PB_ACCOUNT) account_profile_needed = logged_in;
    if (discard && result->kind == PB_ACCOUNT_HISTORY) account_history_needed = logged_in;
    if (discard && logged_in && result->generation == account_banner_generation) {
        if (result->kind == PB_ACCOUNT_BANNER_INFO) account_banner_info_needed = true;
        if (result->kind == PB_ACCOUNT_BANNER) account_banner_image_needed = true;
    }
    if (discard && result->kind == PB_ACCOUNT_THUMB && result->generation == account_history_revision &&
        result->option >= 0 && result->option < PB_HISTORY_PREVIEW_COUNT)
        account_preview_pending[result->option] = true;
    if (result->kind == PB_REPORT_WATCH) {
        if (!discard && !result->result) {
            pending_watch_report = {};
            watch_report_retry_after = 0;
            watch_report_failures = 0;
            account_history_needed = logged_in;
        } else if (!discard && ++watch_report_failures >= 3) {
            pending_watch_report = {};
            watch_report_failures = 0;
            watch_report_retry_after = sceKernelGetProcessTimeWide() + 30000000;
        } else watch_report_retry_after = sceKernelGetProcessTimeWide() + (discard ? 1000000 : 30000000);
    }
    if (result->kind == PB_SUBSCRIPTION_STATE || result->kind == PB_SUBSCRIBE)
        apply_subscription_result(*result, discard);
    if (result->kind == PB_HOME_CARD_AUTHOR) apply_home_card_author(*result, discard);
    if (saved_library_request(result->kind)) apply_saved_library(*result, discard);
    if (discard && result->kind == PB_CHANNEL_TAB) apply_channel_page(*result, true);
    if (discard && result->kind == PB_COMMENTS && media_page() &&
        result->generation == comment_generation && !quitting)
        request_comments(comment_retry.text, comment_retry.option);
    if (!discard) {
        int kind = result->kind;
        if (shorts_visible) vt_shorts_load_complete(&shorts_load,kind,result->video_id);
        if (kind == PB_INIT) {
            PbRequest replay = {};
            int deferred = pb_startup_complete(&startup,result->result==0,&replay);
            if (startup.ready && !image_worker) {
                image_worker = vt_image_start() == 0;
                vt_avatar_use_image_worker(image_worker);
                if (!image_worker) vt_paf_log("Image worker unavailable; thumbnails use the backend queue");
            }
            if (!startup.ready) menu(vt_str(S_STARTUP_FAILED),vt_str(S_ERR_NET_INIT),vt_str(S_RETRY),418);
            else if (!quitting) {
                update_navigation_labels();
                apply_theme_to_home();
                if (deferred) {
                    fetch(replay.kind,replay.text,replay.option);
                    if (has_queued && queued.kind==replay.kind && queued.option==replay.option) {
                        queued.video=replay.video; queued.position=replay.position;
                        if (!typed_search_request(replay.kind, replay.option)) queued.generation=replay.generation;
                    }
                } else ensure_category(home_category);
            }
        } else if (search_result) {
            // Typed search owns its mixed cards, cursors and image generations.
        } else if (saved_library_request(kind)) {
            // The library owns these results and keeps its own cursor and retry state.
        } else if (kind == PB_SAVED_COVER) {
            apply_saved_cover(*result);
        } else if (kind == PB_PREFERENCE) {
            if (result->result < 0) notice(vt_str(S_SETTINGS), vt_str(S_ERR_SAVE_PREF));
            else if (result->option == PB_PREF_THEME) {
                apply_theme_to_home();
                apply_theme_to_watch();
            } else if (result->option != PB_PREF_VIDEO) {
                update_navigation_labels();
                update_subscription_widgets();
                for (int i = 0; i < 5; ++i) category_valid[i] = category_error[i] = false;
                preferences_need_refresh = true;
            }
        } else if (kind == PB_QUALITY_LIST) {
            if (media_page() && !strcmp(result->video_id, selected_video.video_id)) {
                quality_list_mask = result->quality_mask;
                quality_list_ready = result->result == 0;
                if (quality_picker_pending && player_options) {
                    quality_picker_pending = false;
                    close_player_options();
                    show_quality_rows();
                }
            }
        } else if (kind==PB_SHORTS) {
            shorts_fetching=false;
            if (shorts_visible) {
                if (result->result<0) {
                    bool requested=shorts_more_needed;
                    shorts_more_needed=false;
                    if (shorts_index<0) { label(home,"player_status",result->error); video_failed=true; }
                    else if (requested) { reset_short_pager(); notice(vt_str(S_NAV_SHORTS),result->error); }
                } else {
                    bool advance=shorts_more_needed; shorts_more_needed=false;
                    if (!result->option) { shorts_feed=result->videos; shorts_index=-1; }
                    else {
                        if (shorts_feed.count>=YT_LIST_MAX && shorts_index>=30) {
                            for (int i=0;i<YT_LIST_MAX-30;++i) shorts_feed.items[i]=shorts_feed.items[i+30];
                            shorts_feed.count-=30; shorts_index-=30;
                            if (shorts_motion_target>=0) shorts_motion_target-=30;
                            if (shorts_preview_index>=0) shorts_preview_index-=30;
                            if (shorts_pending>=0) shorts_pending-=30;
                        }
                        for (int i=0;i<result->videos.count && shorts_feed.count<YT_LIST_MAX;++i) {
                            bool duplicate=false;
                            for (int j=0;j<shorts_feed.count;++j)
                                if (!strcmp(shorts_feed.items[j].video_id,result->videos.items[i].video_id)) duplicate=true;
                            if (!duplicate) shorts_feed.items[shorts_feed.count++]=result->videos.items[i];
                        }
                        snprintf(shorts_feed.continuation,sizeof shorts_feed.continuation,"%s",result->videos.continuation);
                        if (!strcmp(shorts_feed.continuation,shorts_sequence)) shorts_feed.continuation[0]=0;
                    }
                    if (shorts_index<0 && shorts_feed.count) select_short(0);
                    else if (advance) {
                        if (shorts_index+1<shorts_feed.count || shorts_feed.continuation[0]) select_short(shorts_index+1);
                        else reset_short_pager();
                    }
                }
            }
        } else if (kind==PB_CHANNELS || kind==PB_CHANNEL_MORE) {
            subscription_channels_needed=false;
            if (!result->result) {
                subscription_channels=result->channels; subscription_channels_loaded=true;
                subscription_selected=-1; rebuild_channel_strip();
            } else if (home_destination==3) notice(vt_str(S_SUBSCRIPTIONS),result->error);
        } else if (kind == PB_MORE) {
            apply_video_page(*result);
        } else if (result->option>=100 && result->option<105 && feed_request(kind)) {
            int category=result->option-100;
            if (result->result==0) {
                vt_video_feed_replace(&category_cache[category], &result->videos);
                category_valid[category]=true; category_error[category]=false;
                if (category_error_pending==category) category_error_pending=-1;
                for (auto &pane:home_panes) if (pane.category==category) replace_feed(pane.group,category_cache[category]);
            } else {
                category_error[category]=true;
                snprintf(category_errors[category],sizeof category_errors[category],"%s",result->error);
                if (!watch && home_destination==1 && category==home_category) {
                    label(home,"home_status",vt_str(S_ERR_LOAD_VIDEOS));
                    category_error_pending=category;
                }
            }
        } else if (kind == PB_ACCOUNT) {
            if (!result->result && logged_in) {
                const bool changed = strcmp(account_profile.channel_id, result->account.channel_id) != 0;
                account_profile = result->account;
                if (changed) reset_account_banner();
                if (account_page) vt_avatar_bind(account_page->FindChild("account_avatar"), account_profile.avatar, nullptr, VT_AVATAR_HOME);
                update_account_page();
                if (account_open_channel && home_destination == account_destination) {
                    if (account_profile.channel_id[0]) queue_channel(account_profile.channel_id, account_profile.name, account_profile.avatar);
                    else notice(vt_str(S_MY_CHANNEL), vt_str(account_profile.handle[0] ? S_ERR_FIND_CHANNEL : S_NO_CHANNEL));
                }
            } else if (account_open_channel && home_destination == account_destination) notice(vt_str(S_MY_CHANNEL), result->error);
            account_open_channel = false;
        } else if (kind == PB_ACCOUNT_BANNER_INFO) {
            if (!result->result && logged_in && result->generation == account_banner_generation) {
                snprintf(account_banner_url, sizeof account_banner_url, "%s", result->channel.profile.banner);
                account_banner_image_needed = account_banner_url[0];
            }
        } else if (kind == PB_ACCOUNT_BANNER) {
            apply_account_banner(*result);
        } else if (kind == PB_ACCOUNT_HISTORY) {
            // Applied before result dispatch so all history updates share the same preview.
        } else if (kind == PB_ACCOUNT_THUMB) {
            apply_account_thumb(*result);
        } else if (kind == PB_REPORT_WATCH) {
            // The report remains queued until YouTube accepts the watched segment.
        } else if (kind == PB_POST_IMAGE) {
            // The viewer checks its own generation, including close/reopen.
        } else if (kind == PB_CHANNEL_TAB) {
            apply_channel_page(*result);
        } else if (kind == PB_CHANNEL_BANNER) {
            apply_channel_banner(*result);
        } else if (kind == PB_SUBSCRIPTION_STATE || kind == PB_SUBSCRIBE || kind == PB_HOME_CARD_AUTHOR) {
            // Applied above so cancelled reads can be rescheduled.
        } else if (kind == PB_THUMB) {
            apply_thumb_result(*result);
        } else if (kind == PB_AVATAR) {
            vt_avatar_complete(result);
        } else if (kind == PB_LOGIN_QR) {
            if (auth_dialog && auth_wait && result->result == 0 && result->image) {
                int32_t error = 0;
                auto file = MemFile::Open(result->image, result->image_size, &error);
                intrusive_ptr<graph::Surface> image;
                if (error == 0) {
                    auto &image_file = reinterpret_cast<common::SharedPtr<File>&>(file);
                    image = graph::Surface::Load(gutil::GetDefaultSurfacePool(), image_file);
                }
                if (image.get()) {
                    char message[384];
                    snprintf(message, sizeof message, vt_str(S_SIGNIN_QR), result->auth.verification_url);
                    vt_dialog_qr(image, result->auth.user_code, message);
                } else vt_paf_log("Sign-in QR image could not be decoded; manual code remains available");
            }
        } else if (kind == PB_LOGIN || kind == PB_POLL) {
            // Closing the native dialog cancels polling. A late worker
            // result must not resurrect the login page or show an error.
            if (auth_dialog) {
                uint64_t now = sceKernelGetProcessTimeWide();
                if (kind == PB_POLL && result->result == YT_OAUTH_POLL_TRANSIENT)
                    auth_next = now + auth_interval * 1000000ULL;
                else if (result->result < 0) {
                    auth_wait = false;
                    vt_dialog_finish(result->error);
                } else if (kind == PB_LOGIN) {
                    char message[512];
                    snprintf(message, sizeof message, vt_str(S_SIGNIN_CODE),
                        result->auth.verification_url, result->auth.user_code);
                    vt_dialog_message(message);
                    auth_interval = result->auth.interval_seconds > 0 ? result->auth.interval_seconds : 5;
                    auth_deadline = now + result->auth.expires_in_seconds * 1000000ULL;
                    auth_next = now + auth_interval * 1000000ULL;
                    auth_wait = true;
                    // Optional handoff image uses this same user code. Show
                    // the code first, and keep it usable if QR fetching fails.
                    fetch(PB_LOGIN_QR);
                } else if (result->result == 1) auth_next = now + auth_interval * 1000000ULL;
                else {
                    subscription_channels={}; subscription_channels_loaded=subscription_channels_needed=false;
                    subscription_selected=-1; rebuild_channel_strip();
                    auth_wait = false;
                    vt_dialog_finish(vt_str(result->result == 2 ? S_SIGNIN_TOKEN_FAILED : S_SIGNIN_OK));
                    if (!watch && home_destination != account_destination) fetch(PB_HOME);
                    else if (watch && !has_queued) fetch(PB_VIDEO_INFO, selected_video.video_id);
                }
            }
        } else if (kind == PB_DETAILS) {
            if (shorts_visible && !strcmp(selected_video.video_id,result->video_id)) {
                watch_details_needed=false;
                if (!result->result) {
                    if (result->details.title[0]) {
                        size_t length=strlen(result->details.title);
                        if (length>=sizeof selected_video.title) length=sizeof selected_video.title-1;
                        while (length && (static_cast<unsigned char>(result->details.title[length])&0xc0)==0x80) --length;
                        snprintf(selected_video.title,sizeof selected_video.title,"%.*s",static_cast<int>(length),result->details.title);
                        set_short_title(result->details.title);
                    }
                    if (result->details.views[0]) snprintf(selected_video.views,sizeof selected_video.views,"%.*s",(int)sizeof selected_video.views-1,result->details.views);
                    if (result->details.published[0]) snprintf(selected_video.published,sizeof selected_video.published,"%.*s",(int)sizeof selected_video.published-1,result->details.published);
                    if (result->details.avatar_url[0]) snprintf(selected_video.avatar_url,sizeof selected_video.avatar_url,"%s",result->details.avatar_url);
                    label(home,"shorts_comment_count",result->details.comments);
                    if (result->details.channel[0]) snprintf(selected_video.channel,sizeof selected_video.channel,"%s",result->details.channel);
                    if (result->details.channel_id[0]) snprintf(selected_video.channel_id,sizeof selected_video.channel_id,"%s",result->details.channel_id);
                    label(home,"watch_channel",selected_video.channel);
                    vt_avatar_bind(home->FindChild("watch_avatar"),result->details.avatar_url,&selected_video,VT_AVATAR_WATCH,true);
                    snprintf(shorts_description_text,sizeof shorts_description_text,"%s",result->details.description);
                    populate_short_info();
                } else {
                    snprintf(shorts_description_text,sizeof shorts_description_text,"%s",vt_str(S_DESCRIPTION_UNAVAILABLE));
                    populate_short_info();
                }
                if (shorts_index>=0 && shorts_index<shorts_feed.count) shorts_feed.items[shorts_index]=selected_video;
            } else if (watch && !strcmp(selected_video.video_id, result->video_id)) {
                watch_details_needed = false;
                watch_details_failed = result->result != 0;
                watch_restore_top = !watch_details_touched;
                watch_layout_check = 12;
                // Give native wrapping its full height before measuring.
                watch->FindChild("watch_description_stats")->SetSize(528, 40, 0);
                watch->FindChild("watch_description")->SetSize(528, 12288, 0);
                if (!result->result) {
                    label(watch, "watch_meta", result->details.subscribers);
                    if (result->details.channel[0]) {
                        snprintf(selected_video.channel, sizeof selected_video.channel, "%s", result->details.channel);
                        label(watch, "watch_channel", selected_video.channel);
                    }
                    if (result->details.channel_id[0]) snprintf(selected_video.channel_id, sizeof selected_video.channel_id, "%s", result->details.channel_id);
                    if (result->details.avatar_url[0]) {
                        snprintf(selected_video.avatar_url, sizeof selected_video.avatar_url, "%s", result->details.avatar_url);
                        vt_avatar_bind(watch->FindChild("watch_avatar"), selected_video.avatar_url, &selected_video, VT_AVATAR_WATCH);
                    }
                    char stats[256];
                    const char *views = result->details.views[0] ? result->details.views : selected_video.views;
                    const char *date = result->details.published[0] ? result->details.published : selected_video.published;
                    snprintf(stats, sizeof stats, "%s%s%s", views, *views && *date ? "  " : "", date);
                    label(watch, "watch_description_stats", stats);
                    paf::wstring description;
                    common::Utf8ToUtf16(result->details.description[0] ? result->details.description : vt_str(S_NO_DESCRIPTION), &description);
                    if (result->details.truncated) description += wide(vt_str(S_DESCRIPTION_SHORTENED));
                    watch->FindChild("watch_description")->SetString(description);
                    watch->FindChild("watch_details_retry")->Hide();
                    watch->FindChild("watch_details_retry")->SetActivate(false);
                } else {
                    label(watch, "watch_description", vt_str(S_ERR_DETAILS));
                    watch->FindChild("watch_details_retry")->Show();
                    watch->FindChild("watch_details_retry")->SetActivate(true);
                }
            }
            if (media_page() && !strcmp(selected_video.video_id, result->video_id)) {
                update_subscription_channel(media_subscription, selected_video.channel_id);
                paint_subscription(media_page(), media_subscription, false);
            }
        } else if (kind == PB_VIDEO_INFO) {
            if (media_page() && result->result == 0 && !strcmp(selected_video.video_id, result->video_id)) {
                int confirmed = video_actions.rating;
                video_actions = result->actions;
                if (video_rating_written) { video_actions.rating = confirmed; video_actions.rating_known = 1; }
                update_video_actions();
            }
            if (media_page() && !strcmp(selected_video.video_id, result->video_id)) watch_info_needed = false;
        } else if (kind == PB_COMMENTS) {
            if (media_page() && result->generation == comment_generation && !strcmp(selected_video.video_id, result->video_id)) {
                comment_loading = false;
                comment_error = result->result < 0;
                if (!comment_error) apply_comments(result->comments, result->option);
                else label(media_page(), "comments_empty", result->error);
                update_comment_panel();
            }
        } else if (kind == PB_RATE) {
            if (result->result == 0 && media_page() && !strcmp(selected_video.video_id, result->video_id)) {
                video_actions.rating = result->option; video_actions.rating_known = 1;
                video_rating_written = true;
                update_video_actions();
            } else if (result->result < 0) notice(vt_str(S_RATING_NOT_SAVED), result->error);
            if (watch && !has_queued && !feeds[1].count) fetch(PB_RELATED, selected_video.video_id);
        } else if (kind == PB_DOWNLOAD) {
            if (result->result < 0) notice(vt_str(S_DOWNLOAD), result->error);
            update_video_actions();
            if (watch && !has_queued && !feeds[1].count) fetch(PB_RELATED, selected_video.video_id);
        } else if (kind == PB_HISTORY) {
            if (home_destination == (result->option == PB_HISTORY_FROM_ACCOUNT ? history_destination : 0)) {
                if (!result->result) replace_feed(home_group(), result->videos);
                else {
                    label(home, "home_status", vt_str(S_ERR_HISTORY_LOAD));
                    home_footer(true);
                    menu(vt_str(S_HISTORY), result->error, vt_str(S_RETRY), 417);
                }
            }
        } else if (kind == PB_QUALITY && result->result < 0 && pb_player() && media_page()) {
            notice(vt_str(S_QUALITY_TITLE), vt_str(S_ERR_SWITCH_QUALITY));
        } else if (kind == PB_OPEN && watch && !watch_local_itag && result->result < 0 && pb_stream_info()->is_upcoming) {
            video_failed = true;
            selected_video.broadcast = pb_stream_info()->is_premiere || selected_video.broadcast == YT_BROADCAST_UPCOMING_PREMIERE ?
                YT_BROADCAST_UPCOMING_PREMIERE : YT_BROADCAST_UPCOMING;
            label(watch, "player_status", result->error);
            label(watch, "player_time", "");
            broadcast_retry_at = sceKernelGetProcessTimeWide() + 30000000;
        } else if (result->result < 0) {
            if (video_request(kind)) video_failed = true;
            if (kind == PB_HOME || kind == PB_SEARCH || kind == PB_SUBS) {
                label(home, "home_status", vt_str(S_ERR_LOAD_VIDEOS));
                home_footer(true);
                if (search_box) label(info, "search_status", result->error);
                else menu(vt_str(S_UNABLE_TO_LOAD), result->error, vt_str(S_RETRY), 417);
            }
            else if (kind == PB_RELATED && watch) {
                related_failed = true;
                label(watch, "suggested_empty", vt_str(S_ERR_RECOMMENDATIONS));
                if (!comments && !fullscreen) watch->FindChild("suggested_empty")->Show();
                if (!has_queued) fetch(PB_VIDEO_INFO, selected_video.video_id);
            } else if (media_page()) menu(vt_str(S_PLAYBACK_REQUEST_FAILED), result->error, vt_str(S_RETRY_VIDEO), 416);
            else if (info) label(info, "info_body", result->error);
            else show_info(vt_str(S_UNABLE_TO_LOAD), result->error);
        }
        else if (kind == PB_HOME || kind == PB_SEARCH || kind == PB_SUBS || kind==PB_CHANNEL_VIDEOS) {
            replace_feed(home_group(), result->videos);
        }
        else if (kind == PB_RELATED && watch) {
            related_failed = false;
            replace_feed(1, result->videos);
            if (!has_queued) fetch(PB_VIDEO_INFO, selected_video.video_id);
        }
        else if (kind == PB_OPEN && shorts_visible) {
            const auto *stream=pb_stream_info();
            if (stream->title[0]) {
                snprintf(selected_video.title,sizeof selected_video.title,"%s",stream->title);
                if (!shorts_full_title[0] || !strcmp(shorts_full_title,"Shorts")) set_short_title(selected_video.title);
            }
            if (stream->channel[0]) { snprintf(selected_video.channel,sizeof selected_video.channel,"%s",stream->channel); label(home,"watch_channel",selected_video.channel); }
            if (shorts_index>=0 && shorts_index<shorts_feed.count) shorts_feed.items[shorts_index]=selected_video;
        }
        else if ((kind == PB_OPEN || kind == PB_LIVE_EDGE) && watch) {
            broadcast_retry_at = 0;
            vt_live_badge_rejoin(&live_badge);
            vt_live_clock_reset(&live_clock);
            if (!watch_local_itag) selected_video.broadcast = pb_stream_info()->is_live ?
                (pb_stream_info()->is_premiere ? YT_BROADCAST_PREMIERE : YT_BROADCAST_LIVE) : YT_BROADCAST_NONE;
            if (watch_local_itag) {
                if (result->details.title[0]) label(watch, "watch_title", result->details.title);
                if (result->details.channel[0]) label(watch, "watch_channel", result->details.channel);
                label(watch, "watch_description", result->details.description);
                watch_layout_check = 12;
                apply_comments(result->comments, 0);
                if (!result->comments.count && !result->comments.message[0]) label(watch, "comments_empty", vt_str(S_NO_SAVED_COMMENTS));
            } else if (!has_queued) fetch(PB_DETAILS, selected_video.video_id);
        } else if (kind == PB_STOP) leaving = false;
        else if (kind == PB_LOGOUT) {
            subscription_channels={}; subscription_channels_loaded=subscription_channels_needed=false;
            subscription_selected=-1; rebuild_channel_strip();
            if (home_destination != account_destination) fetch(PB_HOME);
        }
    }
}

// LiveArea shortcut buttons (psla:<name>). Whatever is open is backed out of
// one layer per step, as if Back were pressed, and then the destination's own
// button action runs, so the app ends up exactly where a tap would take it.
constexpr uint64_t shortcut_step_us = 150000, shortcut_timeout_us = 8000000;
int shortcut_pending = VT_SHORTCUT_NONE;
uint64_t shortcut_deadline, shortcut_next_step;

void run_shortcut(uint64_t now) {
    const int requested = vt_launch_param_poll(now);
    if (requested != VT_SHORTCUT_NONE) {
        shortcut_pending = requested;
        shortcut_deadline = now + shortcut_timeout_us;
        shortcut_next_step = 0;
    }
    if (shortcut_pending == VT_SHORTCUT_NONE || now < shortcut_next_step) return;
    if (now > shortcut_deadline) {
        vt_paf_log("LiveArea shortcut timed out");
        shortcut_pending = VT_SHORTCUT_NONE;
        return;
    }
    // Wait for startup and for transitions already under way.
    if (!startup.ready || !home || leaving || quitting || watch_close_pending || home_return_until ||
        watch_return_previous || watch_open_pending || shorts_rotate_pending || home_settle.active) return;
    shortcut_next_step = now + shortcut_step_us;
    if (post_image_viewer || vt_dialog_active() || vt_settings_active() || player_options || search_box ||
        info || fullscreen || watch || shorts_portrait) {
        back(0, nullptr, nullptr, nullptr);
        return;
    }
    const int target = shortcut_pending;
    if (target == VT_SHORTCUT_SEARCH && shorts_visible) {
        // Search lives in the Home header; leave Shorts first.
        action(0, nullptr, nullptr, reinterpret_cast<void *>(static_cast<intptr_t>(1)));
        return;
    }
    shortcut_pending = VT_SHORTCUT_NONE;
    if (target == VT_SHORTCUT_SHORTS && shorts_visible) return;
    if (target != VT_SHORTCUT_SEARCH && target == home_destination && !channel_visible &&
        saved_page == SavedPage::Closed) return;
    action(0, nullptr, nullptr, reinterpret_cast<void *>(static_cast<intptr_t>(target)));
}

void tick(void *) {
    SlowStep tick_step("tick");
    {
        const uint64_t now = sceKernelGetProcessTimeWide();
        record_frame(now);
        sample_list_motion(now);
    }
    { SlowStep step("settings"); vt_settings_update(); }
    install_native_account_rows();
    vt_dialog_update();
    process_search();
    update_search_visibility();
    if (shorts_result_pending && startup.ready && !shorts_stop_pending && !leaving && !watch && !info &&
        !home_return_until && !mutation(job) && !(has_queued && mutation(queued.kind)) &&
        !vt_settings_active() && !vt_dialog_active()) open_short_result_now();
    poll_watch_pager();
    if (startup.ready && shorts_stop_pending && !shorts_stop_started) {
        shorts_stop_started=true;
        show_video_texture(home->FindChild("video_frame"), intrusive_ptr<graph::Surface>());
        detach_video(); leaving=true;
        fetch(PB_STOP);
    }
    if (shorts_rotate_pending) {
        shorts_rotate_pending = false;
        if (shorts_visible && !shorts_stop_pending) set_shorts_portrait(!shorts_portrait);
    }
    poll_pull_refresh();
    poll_short_swipe();
    run_shortcut(sceKernelGetProcessTimeWide());
    resolve_short_tap(sceKernelGetProcessTimeWide());
    animate_short_state_icon(sceKernelGetProcessTimeWide());
    poll_comment_sheet(sceKernelGetProcessTimeWide());
    poll_subpage_push(sceKernelGetProcessTimeWide());
    if (shorts_visible && shorts_motion.active) {
        draw_short_pager(vt_home_settle_update(&shorts_motion,sceKernelGetProcessTimeWide()));
        if (!shorts_motion.active) finish_short_motion();
    }
    if (shorts_pending>=0 && startup.ready && !shorts_motion.active && !shorts_swipe.dragging && !shorts_stop_pending && !vt_settings_active() && !vt_dialog_active()) {
        int index=shorts_pending; shorts_pending=-1; select_short(index);
    }
    if (subscription_pending>=0 && !vt_settings_active() && !vt_dialog_active()) {
        int index=subscription_pending; subscription_pending=-2; select_subscription(index);
    }
    poll_home_swipe();
    if (home_settle.active) {
        draw_home_pager(vt_home_settle_update(&home_settle,sceKernelGetProcessTimeWide()));
        if (!home_settle.active) finish_home_settle();
    }
    if (home_category_pending >= 0 && !home_settle.active && !home_swipe.dragging && !watch && !info && !home_return_until && !quitting) {
        int index = home_category_pending;
        home_category_pending = -1;
        select_category(index);
    }
    if (watch_return_previous && watch && !watch_close_pending) {
        watch_return_previous = false;
        restore_previous_page();
    }
    if (watch_close_pending) {
        watch_close_pending = false;
        if (watch) {
            watch_entry_until = 0;
            watch_open_pending = false;
            fullscreen_request = 0;
            watch->SetActivate(false);
            const char *watch_corners[] = {"control_back", "control_more"};
            for (const char *id : watch_corners) watch->FindChild(id)->Hide(common::transition::Type_Reset);
            vt_avatar_clear_watch();
            ++comment_generation; comment_requested = comment_loading = false;
            // Native PageClose owns the fading scene. Keep its last frame
            // bound; PB_STOP can release our RGBA references without clearing
            // the closing widget or dereferencing it after destruction. A
            // frame in decoder memory is swapped for a copy first: PB_STOP
            // frees that memory while the fade is still drawing it.
            keep_closing_frame(watch);
            watch = nullptr;
            watch_local_itag = 0;
            return_home_from_page("watch");
            leaving = true;
            fetch(PB_STOP);
        }
    }
    if (home_return_until && sceKernelGetProcessTimeWide() >= home_return_until) {
        home_return_until = 0;
        plugin->PageActivate("main");
        // Page activation does not undo the explicit widget deactivation
        // used during the fade. Restore the Home widget tree as BHBB does.
        home->SetActivate(true);
        home->FindChild("nav_search")->Show(common::transition::Type_Reset);
        show_main_bottom_corner();
    }
    if (watch_return_previous && !watch && !home_return_until && !leaving && !shorts_stop_pending && !quitting) {
        watch_return_previous = false;
        restore_previous_page();
    }
    tick_channel_view();
    if (watch_open_pending && startup.ready && !shorts_stop_pending && !quitting && !home_return_until && !leaving) {
        watch_open_pending = false;
        if (watch_open_remember_source) {
            PreviousPageEntry previous = {};
            if (watch && (strcmp(selected_video.video_id, watch_open_video.video_id) || watch_local_itag != watch_open_local_itag)) {
                previous.page = PreviousPage::Watch;
                previous.video = selected_video;
                previous.playback = capture_playback();
                previous.local_itag = watch_local_itag;
                remember_previous_page(previous);
            } else if (!watch && channel_visible) {
                previous.page = PreviousPage::Channel;
                previous.channel = current_channel_location();
                remember_previous_page(previous);
            }
        }
        open_watch_now(watch_open_video, watch_open_bookmark, watch_open_local_itag);
    }
    if (watch && watch_entry_until && sceKernelGetProcessTimeWide() >= watch_entry_until &&
        !info && !player_options && !vt_dialog_active() && !vt_settings_active()) {
        watch_entry_until = 0;
        home->Hide();
        watch->SetActivate(true);
        const char *corners[] = {"control_back", "control_more"};
        for (const char *id : corners) {
            auto *corner = watch->FindChild(id);
            const bool visible = !fullscreen || controls_visible;
            corner->SetActivate(visible);
            if (visible) corner->Show(common::transition::Type_Reset);
        }
    }
    if (fullscreen_request) {
        bool enabled = fullscreen_request > 0;
        fullscreen_request = 0;
        if (watch && fullscreen != enabled) apply_fullscreen(enabled);
    }
    if (watch && !fullscreen && watch_layout_check && !--watch_layout_check) {
        auto *stats = static_cast<ui::Text *>(watch->FindChild("watch_description_stats"));
        auto *description = static_cast<ui::Text *>(watch->FindChild("watch_description"));
        uint32_t stats_lines = 0, description_lines = 0;
        stats->GetLineCount(stats_lines);
        description->GetLineCount(description_lines);
        if (stats_lines > 2) stats_lines = 2;
        if (description_lines > 512) description_lines = 512;
        float stats_height = stats_lines ? stats_lines * 20.0f + 4 : 0;
        float description_height = description_lines ? description_lines * 24.0f + 8 : 0;
        float description_top = 324 + (watch_local_itag ? 108 : 196) + stats_height + 8;
        float retry_top = description_top + description_height + 8;
        stats->SetSize(528, stats_height, 0);
        description->SetSize(528, description_height, 0);
        // Top-anchored children retain their positions as this header grows.
        description->SetPos(24, -description_top, 0);
        watch->FindChild("watch_details_retry")->SetPos(24, -retry_top, 0);
        float content_height = retry_top + (watch_details_failed ? 54 : 0) + 96;
        watch->FindChild("watch_details_content")->SetSize(576, content_height, 0);
        static_cast<ui::ListView *>(watch->FindChild("watch_details_scroll"))->SyncViewSize();
        watch_layout_trace = 3;
    }
    if (watch && !fullscreen && watch_layout_trace && !--watch_layout_trace) {
        if (watch_restore_top && !watch_details_touched) {
            // Description growth changes the native view focus. Bring the
            // content origin back into view once, after its final layout.
            // A real drag cancels this so we do not reset the user's scroll.
            static_cast<ui::ListView *>(watch->FindChild("watch_details_scroll"))->FocusRect(math::v4(0, 0, 1, 1), nullptr);
            watch_restore_top = false;
            watch_layout_trace = 3;
        }
    }
    uint64_t actions_now = sceKernelGetProcessTimeWide();
    if (actions_now >= actions_next) {
        actions_next = actions_now + 500000;
        update_video_actions();
        VtDownloadStatus status; vt_download_status(&status);
        sync_download_card();
        if (status.state != observed_download_state || status.generation != observed_download_generation) {
            observed_download_state = status.state;
            observed_download_generation = status.generation;
            if (status.state == VT_DOWNLOAD_DONE) {
                if (saved_page == SavedPage::Downloads) saved_library->reload_downloads = true;
                else notice(vt_str(S_DOWNLOAD_SAVED), status.path);
            }
            else if (status.state == VT_DOWNLOAD_FAILED) notice(vt_str(S_DOWNLOAD_FAILED), status.error);
        }
    }
    if (notice_title[0] && !home_return_until && !vt_settings_active() && !vt_dialog_active() && !player_options && !search_box && !quitting) {
        char title[64], body[512];
        snprintf(title, sizeof title, "%s", notice_title);
        snprintf(body, sizeof body, "%s", notice_body); notice_title[0] = 0;
        menu(title, body, vt_str(S_DONE), 499);
    }
    if (category_error_pending>=0 && category_error_pending==home_category && category_error[home_category] &&
        home_destination==1 && !channel_visible && !home_settle.active && !home_swipe.dragging && !watch && !info &&
        !vt_settings_active() && !vt_dialog_active() && !quitting) {
        category_error_pending=-1;
        menu(vt_str(S_UNABLE_TO_LOAD),category_errors[home_category],vt_str(S_RETRY),417);
    }
    update_header_fade();
    update_account_history_fade();
    if (home_scrollbar && scrollbar_check && !--scrollbar_check) correct_home_scrollbar();
    measure_comment_rows();
    if (shorts_visible && shorts_description_measure && !--shorts_description_measure)
        layout_short_info(!shorts_info_touched);
    const PbResult *result = pb_poll();
    if (result) apply_backend_result(result);
    if (startup.ready && logged_in && pending_subscription_change.channel_id[0] && !job &&
        !has_queued && !leaving && !shorts_stop_pending && !quitting)
        fetch(PB_SUBSCRIBE, pending_subscription_change.channel_id, pending_subscription_change.option);
    if (startup.ready && pending_preferences && !job && !has_queued && !leaving && !shorts_stop_pending) {
        for (int setting = PB_PREF_LANGUAGE; setting <= PB_PREF_THEME; ++setting) {
            const unsigned bit = 1u << setting;
            if (!(pending_preferences & bit)) continue;
            pending_preferences &= ~bit;
            const int value = pending_preference_values[setting];
            if (pb_preference(setting) == value) continue;
            fetch(PB_PREFERENCE, "", setting);
            queued.position = value;
            break;
        }
    }
    if (preferences_need_refresh && !pending_preferences && !job && !has_queued &&
        !vt_settings_active() && !vt_dialog_active() && !info && !watch && !channel_visible &&
        !leaving && !quitting && saved_page == SavedPage::Closed) {
        preferences_need_refresh = false;
        if (search_results_active()) fetch(PB_SEARCH, search_text, search_view->filter);
        else if (home_destination == 1) ensure_category(home_category, true);
        else if (home_destination == 3 && logged_in) fetch(PB_SUBS);
    }
    if (broadcast_retry_at && watch && !watch_local_itag && !job && !has_queued && !info && !player_options &&
        !quitting && sceKernelGetProcessTimeWide() >= broadcast_retry_at) {
        broadcast_retry_at = 0;
        fetch(PB_OPEN, selected_video.video_id);
        queued.video = selected_video;
    }
    if (startup.ready && home_card_author_lookup_needed && !job && !has_queued &&
        !leaving && !shorts_stop_pending && home_card_author_current()) {
        fetch(PB_HOME_CARD_AUTHOR, home_card_author.video_id);
        queued.generation = home_card_author_generation;
        home_card_author_lookup_needed = false;
    }
    poll_search_results();
    // Let PAF lay out newly inserted cells before testing the new tail.
    if (!result || (result->kind != PB_MORE && result->kind != PB_COMMENTS &&
        result->kind != PB_CHANNEL_TAB && !feed_request(result->kind)))
        poll_pagination();
    if (media_page() && comment_requested && !job &&
        !(has_queued && (video_request(queued.kind) || queued.kind == PB_STOP || mutation(queued.kind) ||
            queued.kind == PB_LOGIN || queued.kind == PB_LOGIN_QR || queued.kind == PB_POLL))) {
        queued = comment_request; has_queued = true; comment_requested = false;
    }
    if (quality_picker_pending && player_options && media_page() && !job && !has_queued && !quitting)
        fetch(PB_QUALITY_LIST, selected_video.video_id);
    if (watch && !watch_local_itag && !job && !has_queued && !quitting && !auth_wait) {
        if (watch_details_needed) fetch(PB_DETAILS, selected_video.video_id);
        else if (!comments && !related_attempted) fetch(PB_RELATED, selected_video.video_id);
        else if (watch_info_needed) fetch(PB_VIDEO_INFO, selected_video.video_id);
    }
    if (shorts_visible && !shorts_stop_pending && shorts_index>=0 && !job && !has_queued && !quitting && !auth_wait) {
        int next=vt_shorts_load_next(&shorts_load);
        if (next==PB_DETAILS || next==PB_VIDEO_INFO) fetch(next,selected_video.video_id);
        else if (next==PB_AVATAR) {
            PbRequest avatar={};
            if (vt_avatar_request_for(home->FindChild("watch_avatar"),&avatar)) {
                avatar.video=selected_video;queued=avatar;has_queued=true;
            } else vt_shorts_load_complete(&shorts_load,PB_AVATAR,selected_video.video_id);
        } else if (next==PB_OPEN) {
            queued={};queued.kind=PB_OPEN;queued.video=selected_video;has_queued=true;
            queued.position = shorts_open_bookmark.position;
            queued.option = shorts_open_bookmark.paused;
        }
        else if (!shorts_fetching && shorts_index>=shorts_feed.count-3 && shorts_feed.continuation[0] &&
            strcmp(shorts_feed.continuation,shorts_sequence)) {
            shorts_fetching=true;
            fetch(PB_SHORTS,shorts_feed.continuation,1);
        }
    }
    if (home_destination==3 && !channel_visible && subscription_channels_needed && !watch && !job && !has_queued && !quitting && !shorts_stop_pending)
        fetch(PB_CHANNELS);
    if (!watch && !info && !channel_visible && home_destination==1 && !quitting && !job && !has_queued &&
        !vt_dialog_active() && !vt_settings_active()) ensure_category(home_category);
    poll_saved_library();
    if (startup.ready && logged_in && !job && !has_queued && !quitting && !info && !leaving &&
        !shorts_stop_pending && !watch_close_pending && !home_return_until && !auth_wait &&
        !vt_dialog_active() && !vt_settings_active() && !player_options) {
        auto *view = watch || (shorts_visible && shorts_index >= 0) ? &media_subscription :
            channel_visible ? &channel_subscription : nullptr;
        if (view && view->needs_check) fetch(PB_SUBSCRIPTION_STATE, view->channel_id);
    }
    if (startup.ready && !job && !has_queued && !quitting && !info && !leaving && !shorts_stop_pending &&
        !auth_wait && !vt_dialog_active() && !vt_settings_active()) {
        if (!watch_local_itag && saved_page != SavedPage::Downloads && logged_in && pending_watch_report.kind &&
            sceKernelGetProcessTimeWide() >= watch_report_retry_after) {
            queued = pending_watch_report;
            has_queued = true;
        } else if (saved_page == SavedPage::Closed && home_destination == account_destination && !channel_visible &&
                   !media_page() && !home_return_until) {
            if (logged_in && account_profile_needed) {
                fetch(PB_ACCOUNT);
                account_profile_needed = false;
            } else if (logged_in && account_banner_info_needed) {
                fetch(PB_ACCOUNT_BANNER_INFO, account_profile.channel_id);
                queued.generation = account_banner_generation;
                account_banner_info_needed = false;
            } else if (!image_worker && logged_in && account_banner_image_needed) {
                fetch(PB_ACCOUNT_BANNER, account_banner_url);
                queued.generation = account_banner_generation;
                account_banner_image_needed = false;
            } else if (logged_in && account_history_needed) {
                fetch(PB_ACCOUNT_HISTORY);
                account_history_needed = false;
            } else {
                PbRequest avatar = {};
                if (account_page && vt_avatar_request_for(account_page->FindChild("account_avatar"), &avatar)) {
                    queued = avatar;
                    has_queued = true;
                } else if (!image_worker) for (int i = 0; i < account_history_count; ++i) {
                    if (!account_preview_cards[i] || !account_preview_pending[i]) continue;
                    char url[160];
                    snprintf(url, sizeof url, "https://i.ytimg.com/vi/%s/mqdefault.jpg", account_history[i].video_id);
                    fetch(PB_ACCOUNT_THUMB, url, i);
                    queued.generation = account_history_revision;
                    account_preview_pending[i] = false;
                    break;
                }
            }
        }
    }
    if (!job && has_queued) {
        int kind = queued.kind;
        if (kind == PB_OPEN) { quality_list_ready = false; quality_list_mask = 0; }
        if (video_request(kind) || kind == PB_STOP) queue_watch_segment(true);
        if (video_request(kind) || kind == PB_STOP) detach_video();
        if (pb_submit(&queued) == 0) {
            job = kind; job_category = queued.option>=100 && queued.option<105 && feed_request(kind) ? queued.option-100 : -1; has_queued = false;
            if (kind == PB_MORE) page_job_generation = queued.generation;
            if (kind == PB_CHANNEL_TAB) channel_job_tab = queued.option & ~PB_CHANNEL_CONTINUATION;
            if (kind == PB_SUBSCRIBE) pending_subscription_change = {};
            if (kind == PB_SUBSCRIPTION_STATE) {
                for (auto *view : {&channel_subscription, &media_subscription})
                    if (!strcmp(view->channel_id, queued.text)) view->needs_check = false;
                if (search_view) for (auto &row : search_view->channels)
                    if (!strcmp(row.subscription.channel_id, queued.text)) row.subscription.needs_check = false;
            }
            if (kind == PB_RELATED) related_attempted = true;
            if (kind==PB_OPEN && shorts_visible) vt_shorts_load_complete(&shorts_load,PB_OPEN,queued.video.video_id);
        }
    }
    update_loading();
    if (quitting && !media_busy() && job != PB_PREFERENCE && (!startup.ready || !pending_preferences) &&
        !(has_queued && queued.kind != PB_THUMB)) {
        detach_video(); vt_image_shutdown(); pb_shutdown(); vt_log_flush(); sceKernelExitProcess(0); return;
    }
    if (auth_wait && !job && !has_queued && auth_dialog) {
        uint64_t now = sceKernelGetProcessTimeWide();
        if (now >= auth_deadline) { auth_wait = false; vt_dialog_finish(vt_str(S_SIGNIN_EXPIRED)); }
        else if (now >= auth_next) fetch(PB_POLL);
    }
    poll_image_results();
    pump_feed_thumbnails();
    pump_worker_images();
    if (startup.ready && !(shorts_visible && shorts_load.pending) && !shorts_stop_pending &&
        !home_flight.active && !channel_flight.active && !job && !has_queued && !search_box && !quitting) {
        PbRequest avatar = {};
        if (vt_avatar_request(&avatar, media_page() != nullptr, comments, comment_replies)) {
            queued = avatar; has_queued = true;
        }
    }
    bool media_job = video_request(job) || job == PB_STOP;
    if (watch && (media_job || !pb_player())) update_broadcast_controls(nullptr, sceKernelGetProcessTimeWide());
    auto *playback_page=media_page();
    if (playback_page && !(shorts_visible && shorts_load.pending) && !media_job && !leaving && !(has_queued && video_request(queued.kind))) {
        VtDecoderPlayer *player = pb_player();
        VtDecoderPlayerStatus status; vt_decoder_get_status(player, &status);
        if (!player) return;
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        auto *context = graph::ScreenSurface::GetRawContext();
        if (context) { VideoCost cost(0); sceGxmFinish(context); }
        vt_decoder_render_complete(player);
        uint64_t now = sceKernelGetProcessTimeWide();
        if (!status.paused && !status.error) sample_watch_history(status, now);
        VtDecoderFrame frame;
        if (vt_decoder_acquire_frame(player, &frame)) {
            if ((frame.rgba || video_yuv_surfaces) && (!video_uploaded || frame.pts_us != video_pts)) {
                // Zero copy: the decoder's frame itself is the texture.
                auto &target = frame_textures[frame_slot++ % 2];
                {
                    VideoCost cost(1);
                    target.texture = frame_surface_for(frame);
                }
                target.width = frame.content_width;
                target.height = frame.content_height;
                target.borrowed = true;
                video_borrowed = true;
                borrowed_frame = frame;
                if (!target.texture.get()) {
                    video_failed = true;
                    loading(playback_page, "video_busy", video_busy_visible, false);
                    label(playback_page, "player_status", vt_str(S_ERR_VIDEO_IMAGE));
                    return;
                }
                *video_surface = target.texture;
                show_video_texture(playback_page->FindChild("video_frame"), *video_surface);
                video_pts = frame.pts_us;
                video_uploaded = true;
                video_failed = false;
                last_video_frame_at = now;
            } else if (!video_uploaded || frame.pts_us != video_pts) {
                // PAF-owned RGBA copy, converted on the CPU (the fallback).
                auto &target = frame_textures[frame_slot++ % 2];
                if (!target.texture.get() || target.borrowed ||
                    target.width != frame.content_width || target.height != frame.content_height) {
                    target.texture = new graph::Surface(gutil::GetDefaultSurfacePool(),
                        frame.content_width, frame.content_height, ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
                    target.width = frame.content_width;
                    target.height = frame.content_height;
                    target.borrowed = false;
                }
                video_borrowed = false;
                uint8_t *pixels;
                { VideoCost cost(1); pixels = static_cast<uint8_t *>(target.texture->Lock()); }
                if (!pixels) {
                    video_failed = true;
                    loading(playback_page, "video_busy", video_busy_visible, false);
                    label(playback_page, "player_status", vt_str(S_ERR_VIDEO_IMAGE));
                    return;
                }
                // Decoded frames live in CDRAM, which the CPU reads uncached:
                // converting straight from it cost ~44 ms per 640x360 frame
                // (many small reads, each paying the full latency), so video
                // showed at 15 of 30 fps. One bulk copy into cached RAM first,
                // then the NEON conversion reads cached memory.
                const size_t frame_bytes = size_t(frame.pitch) * frame.texture_height * 3 / 2;
                static uint8_t *staging;
                static size_t staging_size;
                if (frame_bytes > staging_size) {
                    free(staging);
                    staging = static_cast<uint8_t *>(memalign(64, frame_bytes));
                    staging_size = staging ? frame_bytes : 0;
                }
                const uint8_t *source = static_cast<const uint8_t *>(frame.pixels);
                if (staging) { VideoCost cost(4); memcpy(staging, source, frame_bytes); source = staging; }
                int converted;
                {
                    VideoCost cost(2);
                    converted = vt_paf_nv12_rgba(source,
                        frame.pitch, frame.texture_height, frame.content_width, frame.content_height,
                        pixels, target.texture->GetStride(0));
                }
                {
                    VideoCost cost(3);
                    target.texture->Unlock();
                    target.texture->TexFlush();
                }
                if (converted < 0) {
                    video_failed = true;
                    loading(playback_page, "video_busy", video_busy_visible, false);
                    label(playback_page, "player_status", vt_str(S_ERR_IMAGE_LAYOUT));
                    return;
                }
                *video_surface = target.texture;
                show_video_texture(playback_page->FindChild("video_frame"), *video_surface);
                video_pts = frame.pts_us;
                video_uploaded = true;
                video_failed = false;
                last_video_frame_at = now;
            }
            auto *plane = playback_page->FindChild("video_frame");
            if (!video_logged) {
                char trace[192];
                snprintf(trace, sizeof trace, "RGBA video source=%ux%u content=%ux%u source_pitch=%u rgba_stride=%d decoded=%u shown=%u",
                    frame.texture_width, frame.texture_height, frame.content_width, frame.content_height,
                    frame.pitch, (*video_surface)->GetStride(0), status.frames_decoded, status.frames_shown);
                vt_paf_log(trace);
                video_logged = true;
            }
            const float width = shorts_portrait ? VT_SHORTS_PORTRAIT_WIDTH : shorts_visible ? 288 : fullscreen ? 960 : 576;
            const float height = shorts_visible ? short_video_height() : fullscreen ? 544 : 324;
            fit_video_frame(plane, frame.content_width, frame.content_height, width, height);
            label(playback_page, "player_status", "");
        }
        if (status.error || status.eof) video_failed = true;
        bool stalled = video_uploaded && !video_failed && !status.paused &&
            now - last_video_frame_at > 1500000;
        loading(playback_page, "video_busy", video_busy_visible,
            video_pending() || (!video_uploaded && !video_failed) || stalled);
        if (!shorts_visible) update_broadcast_controls(&status, now);
        if (now < status_next) return;
        status_next = now + 250000;
        if (status.error) label(playback_page, "player_status", vt_str(S_PLAYBACK_FAILED));
        else if (status.eof && shorts_visible) {
            if (!has_queued) { queued={}; queued.kind=PB_SEEK; has_queued=true; }
        } else if (status.eof) label(playback_page, "player_status", vt_str(S_FINISHED));
        if (!shorts_visible) playback_page->FindChild("icon_control_play")->SetTexture(plugin->GetTexture(status.paused || status.eof ? "icon_play" : "icon_pause"));
        char value[64];
        snprintf(value, sizeof value, "%llu:%02llu / %llu:%02llu", status.position_ms/60000,
            status.position_ms/1000%60, status.duration_ms/60000, status.duration_ms/1000%60);
        if (!pb_stream_info()->is_live && !pb_stream_info()->is_upcoming) label(playback_page, "player_time", value);
        if (!shorts_visible && !pb_stream_info()->is_live && !seeking && status.duration_ms)
            static_cast<ui::ProgressBarTouch *>(playback_page->FindChild("progress"))->SetValue(1000.0f * status.position_ms/status.duration_ms);
    }
}

// Reads every language's UI text from the RCO string table (resource/locale,
// BHBB-style) into the catalogue, on the UI thread, before any label is set.
// Each language is selected with the plugin's own locale, which leaves the
// framework locale (and so the fonts) alone. English stays complete from its
// built-in copy if PAF yields nothing.
void load_ui_strings() {
    static const struct { VtLangChoice lang; Locale locale; } sets[] = {
        {VT_LANG_EN, Locale_EN}, {VT_LANG_ZH_TW, Locale_ZH_T}, {VT_LANG_ZH_CN, Locale_ZH_S},
        {VT_LANG_DE, Locale_DE}, {VT_LANG_ES, Locale_ES}, {VT_LANG_FR, Locale_FR},
        {VT_LANG_IT, Locale_IT}, {VT_LANG_PT, Locale_PT},
    };
    const Locale restore = plugin->GetLocale();
    for (const auto &set : sets) {
        plugin->SetLocale(set.locale);
        int stored = 0;
        for (int id = 0; id < VT_STR_COUNT; ++id) {
            const wchar_t *text = plugin->GetString(IDParam(vt_string_id(static_cast<VtStringId>(id))));
            if (!text || !text[0]) continue;
            // PAF strings are UTF-16 (wchar_t is 16-bit here).
            static_assert(sizeof(wchar_t) == sizeof(uint16_t), "PAF strings are UTF-16");
            stored += vt_strings_install_utf16(set.lang, static_cast<VtStringId>(id),
                reinterpret_cast<const uint16_t *>(text));
        }
        char trace[160];
        snprintf(trace, sizeof trace, "UI strings %s: %d of %d (%s: %s)", vt_lang_code(set.lang), stored,
            static_cast<int>(VT_STR_COUNT), vt_string_id(S_SETTINGS), vt_str_in(set.lang, S_SETTINGS) ?
            vt_str_in(set.lang, S_SETTINGS) : "-");
        vt_paf_log(trace);
    }
    plugin->SetLocale(restore);
}

void ready(Plugin *loaded) {
    SlowStep ready_step("ready");
    if (!loaded) { vt_paf_log("PAF resource load failed"); return; }
    plugin = loaded;
    load_ui_strings();
    vt_avatars_init(plugin);
    home = open_page("main");
    if (!home) { vt_paf_log("PAF home scene creation failed"); return; }
    show_video_texture(home->FindChild("video_frame"), intrusive_ptr<graph::Surface>());
    hide_short_state_icon();
    vt_paf_log("Themed RCO scene opened");
    const char *nav[] = {"nav_search", "nav_home", "nav_shorts", "nav_subs", "nav_account", "nav_more"};
    const char *nav_labels[] = {"label_nav_home", "label_nav_shorts", "label_nav_subs", "label_nav_account"};
    for (int i = 0; i < 6; ++i) {
        if (i == 0 || i == 5) bind_corner(home, nav[i], i);  // nav_search, nav_more
        else bind(home, nav[i], i);
    }
    bind_corner(home, "channel_back", channel_back_action);
    show_main_bottom_corner();
    // Show() plays a corner button's pop-in; the bottom corner gets it above,
    // so the search corner gets it too.
    home->FindChild("nav_search")->Show(common::transition::Type_Reset);
    const char *nav_names[] = {vt_str(S_TAB_HOME), vt_str(S_NAV_SHORTS), vt_str(S_TAB_SUBS), vt_str(S_NAV_ACCOUNT)};
    for (int i = 0; i < 4; ++i) label(home, nav_labels[i], nav_names[i]);
    bind(home,"subscription_brand_cover",-1);
    bind(home, "search_result_query", 0);
    bind(home, "search_result_filter", search_filter_action);
    label(home, "history_heading", vt_str(S_HISTORY));
    home->FindChild("history_heading")->SetActivate(false);
    home->FindChild("search_result_icon")->SetActivate(false);
    home->FindChild("search_result_term")->SetActivate(false);
    select_navigation(1);
    const char *tab[] = {"tab_all", "tab_news", "tab_podcasts", "tab_music", "tab_live"};
    const char *labels[] = {"label_all", "label_news", "label_podcasts", "label_music", "label_live"};
    const char *names[] = {vt_str(S_CAT_ALL), vt_str(S_CAT_NEWS), vt_str(S_CAT_PODCASTS), vt_str(S_CAT_MUSIC), vt_str(S_CAT_LIVE)};
    for (int i = 0; i < 5; ++i) {
        label(home, labels[i], names[i]);
        bind(home, tab[i], 10 + i);
    }
    thumbs = new intrusive_ptr<graph::Surface>[VT_PAGED_VIDEO_LIMIT*feed_groups];
    video_surface = new intrusive_ptr<graph::Surface>();
    frame_textures = new FrameTexture[2]();
    auto *home_root=home->FindChild("root");
    for (int i=0;i<2;++i) {
        Plugin::TemplateOpenParam params;
        int before=home_root->GetChildrenNum();
        plugin->TemplateOpen(home_root,"home_pager_template",params);
        auto &pane=home_panes[i];
        pane.root=home_root->GetChild(before); pane.group=i?2:0; pane.category=i?-1:0;
        pane.root->SetBehind(home->FindChild("rail"));
        pane.list=static_cast<ui::ListView *>(pane.root->FindChild("home_pager_list"));
        populate(pane.list,pane.group);
        auto *spacer=pane.root->FindChild("home_pager_header"); spacer->SetActivate(false);
        pane.list->SetSegmentHeader(0,spacer,false,false);
        int bar_before=pane.root->GetChildrenNum();
        plugin->TemplateOpen(pane.root,"home_scrollbar_template",params);
        pane.bar=static_cast<ui::ScrollBar *>(pane.root->GetChild(bar_before));
        pane.bar->SetActivate(false);
        pane.list->ui::ScrollViewBase::SetVerticalScrollBar(pane.bar);
        indicator(pane.root,"home_pager_busy",false);
        indicator(pane.root,"home_more_busy",false);
        if (i) { pane.root->Hide(); pane.root->SetActivate(false); }
    }
    init_short_controls();
    indicator(home, "pull_refresh_busy", false);
    refresh_canvas = home->FindChild("pull_refresh_canvas");
    refresh_viewport = static_cast<ui::ListView *>(home->FindChild("pull_refresh_viewport"));
    refresh_viewport->InsertSegment(0, 1);
    refresh_viewport->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST);
    refresh_viewport->SetScrollType(ui::ListView::SCROLL_TYPE_HORIZONTAL);
    refresh_viewport->SetSegmentHeader(0, home->FindChild("pull_refresh_content"), false, false);
    refresh_viewport->SetActivate(false);
    refresh_canvas->SetActivate(false);
    refresh_canvas->Hide();
    auto *channels=static_cast<ui::ListView *>(home->FindChild("subscription_strip"));
    channels->InsertSegment(0,1); channels->SetSegmentLayoutType(0,ui::ListView::LAYOUT_TYPE_LIST_VARIABLE);
    channels->SetScrollType(ui::ListView::SCROLL_TYPE_HORIZONTAL);
    channels->SetCellSizeDefault(0,math::v4(68,64)); channels->SetItemFactory(new SubscriptionFactory());
    channels->Hide(); channels->SetActivate(false);
    set_home_front(0);
    init_header_fade(home_header_fade, home->FindChild("home_header"),
        "home_header_solid", "home_header_shield", home_header_height);
    header_gradient = home->FindChild("home_header_gradient");
    if (header_gradient) {
        header_gradient->SetActivate(false);
        header_gradient->Hide();
        attach_header_gradient(home_header_fade);
    }
    label(home, "home_status", "");
    home_footer(false);

    if (pb_start() == 0) {
        fetch(PB_INIT);
        update_loading();
        common::MainThreadCallList::Register(tick, nullptr);
    } else show_info(vt_str(S_STARTUP_FAILED), vt_str(S_ERR_NETWORK_WORKER));
    vt_paf_log("Native frontend ready");
}
} // namespace vt_probe

int main() {
    using namespace vt_probe;
    // Before any logging: a confirmed "Clear data" wipes the data folder now.
    const int data_reset = vt_data_reset_apply();
    if (vt_paf_load() < 0) return 1;
    if (data_reset) vt_paf_log(data_reset > 0 ? "Cleared app data as requested" : "Clearing app data was incomplete");
    vt_paf_log("Constructing Framework::InitParam");
    paf::Framework::InitParam params;
    vt_paf_log("Loading default framework parameters");
    paf::Framework::SampleInit(&params);
    params.mode = paf::Framework::Mode_Normal;
    params.surface_pool_size = 24 * 1024 * 1024;
    params.text_surface_pool_size = 4 * 1024 * 1024;
    // Leave pvf_option as SampleInit sets it (as NetStream and BHBB do): the
    // ExtraFont flags replaced the console's own CJK fonts, and Chinese then
    // drew as "_" everywhere in the process.
    // The font locale has to be right when the framework starts: read the
    // stored language (and, for Automatic, the stored region) directly; the
    // backend loads them properly later. Nothing stored: the console's own.
    system_font_locale = params.locale;
    VtLangChoice startup_language = vt_lang_stored();
    if (startup_language == VT_LANG_AUTO) {
        const int region = yt_region_stored();
        if (region >= 0) startup_language = vt_lang_for_hl(yt_region_at(region)->hl);
    }
    params.locale = applied_font_locale = font_locale_for(startup_language);
    {
        char trace[96];
        snprintf(trace, sizeof trace, "Font locale console=%d start=%d (language %s)",
            system_font_locale, params.locale, vt_lang_code(startup_language));
        vt_paf_log(trace);
    }
    params.allow_button_control = true;
    vt_paf_log("Constructing PAF framework");
    auto *framework = new paf::Framework(params);
    app_framework = framework;
    set_infobar(true);
    vt_paf_log("Loading common resources");
    framework->LoadCommonResourceSync();
    vt_paf_log("Common resources loaded");
    paf::Plugin::InitParam resource;
    resource.name = "vitube";
    resource.caller_name = "__main__";
    resource.resource_file = "app0:resource/vitube.rco";
    resource.start_func = ready;
    vt_paf_log("Loading Tuvia resource plugin");
    paf::Plugin::LoadSync(resource);
    unsigned sizes[preference_rows];
    for (unsigned row = 0; row < preference_rows; ++row)
        sizes[row] = preference_option_count(PB_PREF_LANGUAGE + static_cast<int>(row));
    vt_settings_begin(sizes, preference_rows);
    vt_paf_log("Entering framework event loop");
    framework->Run();
    vt_log_flush();
    sceKernelExitProcess(0);
    return 0;
}
