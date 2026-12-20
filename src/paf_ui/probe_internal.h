/* GPL-3.0-only. Shared declarations of the native PAF frontend.
 *
 * probe.cpp grew into a single translation unit holding every page. Pages
 * move out into their own files one at a time; whatever a moved page needs
 * from the rest of the frontend (state, helpers, other pages' entry points)
 * is declared here, inside namespace vt_probe. Definitions stay where they
 * are: globals are defined once in a .cpp, never in this header.
 *
 * No nontrivial static objects anywhere in the frontend: weak PAF imports
 * become valid only after the runtime is loaded.
 */
#ifndef VT_PAF_PROBE_INTERNAL_H
#define VT_PAF_PROBE_INTERNAL_H
#include <psp2/kernel/processmgr.h>
#include <psp2/appmgr.h>
#include <paf.h>
#include "paf_ui/runtime.h"
#include "paf_ui/backend.h"
#include "paf_ui/history_preview.h"
#include "paf_ui/tab_layout.h"
#include "paf_ui/pop_fade.h"
#include "paf_ui/launch_param.h"
#include "paf_ui/comment_sheet.h"
#include "paf_ui/video_convert.h"
#include "paf_ui/native_settings.h"
#include "paf_ui/native_dialog.h"
#include "paf_ui/widget_position.h"
#include "paf_ui/search_headers.h"
#include "paf_ui/header_gradient.h"
#include "paf_ui/theme.h"
#include "paf_ui/pull_refresh.h"
#include "paf_ui/live_badge.h"
#include "paf_ui/image_fetch.h"
#include "paf_ui/home_swipe.h"
#include "paf_ui/watch_pager.h"
#include "paf_ui/startup_queue.h"
#include "paf_ui/shorts_swipe.h"
#include "paf_ui/shorts_load.h"
#include "paf_ui/comment_layout.h"
#include "paf_ui/pagination.h"
#include "paf_ui/avatars.h"
#include "yt/share_qr.h"
#include "yt/avatar.h"
#include "net/download.h"
#include "net/mp3_download.h"
#include "log.h"
extern "C" {
#include "ui/strings.h"
#include "yt/region.h"
}
#include <psp2/power.h>
#include <psp2/ctrl.h>
#include <math.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace vt_probe {
using namespace paf;

// ---- Scenes and frontend state (defined in probe.cpp) ----
extern Plugin *plugin;
extern ui::Scene *home, *watch, *info;
extern bool logged_in, leaving, quitting, discard_result;
ui::Scene *media_page();                // watch, or home while Shorts plays
paf::wstring wide(const char *text);   // UTF-8 to the firmware's UTF-16
bool mutation(int kind);
bool video_request(int kind);
void action(int32_t, ui::Handler *, ui::Event *, void *);
extern bool watch_open_pending, shorts_visible, shorts_stop_pending, channel_visible;
extern uint64_t home_return_until;
extern int home_destination;

// ---- Backend request slot (probe.cpp) ----
extern int job;                    // kind running on the backend, 0 when idle
extern PbRequest queued;
extern bool has_queued;
extern PbStartupQueue startup;
void fetch(int kind, const char *text = "", int option = 0);

// ---- Home panes ----
constexpr int home_header_height = 84;
struct HomePane {
    ui::Widget *root;
    ui::ListView *list;
    ui::ScrollBar *bar;
    int group, category;
    bool busy, page_busy, page_failed;
    uint64_t generation;
};
extern HomePane home_panes[2];
extern int home_front;
void home_footer(bool status);
// Logs "Slow step <name> Nms" when its scope takes 50 ms or more.
class SlowStep {
public:
    explicit SlowStep(const char *name);
    ~SlowStep();
private:
    const char *name_;
    uint64_t start_;
};
// Accumulates one step of video frame presentation (see probe.cpp).
class VideoCost {
public:
    explicit VideoCost(int step);
    ~VideoCost();
private:
    int step_;
    uint64_t start_;
};
void place_home_scrollbar();
extern unsigned scrollbar_check;
void show_search_result_query(bool visible);

// ---- Personal page and saved library (account_page.cpp) ----
constexpr int account_destination = 4, history_destination = 5;
constexpr int account_channel_action = 421, account_session_action = 422, account_preview_action = 423;
constexpr int account_banner_action = account_preview_action + PB_HISTORY_PREVIEW_COUNT;
constexpr int account_playlists_action = 440, account_downloads_action = 441;
constexpr int saved_retry_action = 442, open_original_action = 443, saved_row_action = 50000;
constexpr int active_download_action = 444;
enum { SAVED_ACTIVE_SEGMENT, SAVED_ROWS_SEGMENT };
constexpr int account_history_left_inset = 104, account_history_right_inset = 12;
constexpr int account_history_card_width = 157, account_history_strip_height = 132;
constexpr int account_history_strip_width = 856, account_history_fade_width = 104;
struct AccountRow { ui::Widget *button, *title; };
constexpr int account_row_count = 5;
enum class SavedPage { Closed, Playlists, Playlist, Downloads };
struct SavedRow {
    yt_video_t video;
    ui::ListItem *cell;
    int itag;
    bool cover_failed, cover_loaded;
};
struct SavedLibrary {
    ui::Widget *root;
    ui::ListView *list;
    std::vector<SavedRow> rows;
    std::vector<yt_channel_row_t> playlists;
    SavedRow active_download;
    uint64_t download_generation;
    int download_percent;
    bool reload_downloads;
    size_t count() const;
    char playlist_id[YT_PLAYLIST_ID_MAX], heading[YT_TITLE_MAX];
    char token[YT_CONTINUATION_MAX], inflight[YT_CONTINUATION_MAX];
    uint64_t generation;
    bool pending, loading, failed, from_search;
};
extern SavedPage saved_page;
extern SavedLibrary *saved_library;
extern ui::Widget *account_page;
extern ui::ListView *account_history_strip;
extern ui::Widget *account_history_right_fade;
extern int account_history_fade_alpha;
extern ui::ListItem *account_preview_cards[PB_HISTORY_PREVIEW_COUNT];
extern intrusive_ptr<graph::Surface> *account_preview_textures;
extern AccountRow account_rows[account_row_count];
extern yt_account_profile_t account_profile;
extern HistoryPreview history_preview;
extern yt_video_t account_history[PB_HISTORY_PREVIEW_COUNT];
extern int account_history_count;
extern bool account_rows_native;
extern bool account_banner_info_needed, account_banner_image_needed, account_overlay_visible;
extern char account_banner_url[YT_AVATAR_URL_MAX];
extern uint64_t account_banner_generation;
extern bool account_preview_pending[PB_HISTORY_PREVIEW_COUNT];
extern uint64_t account_history_revision;
void close_saved_library(bool animate = false);
// Set right before moving between the personal page and one of its sub-pages
// (history, playlists, downloads): the move then uses the system Settings'
// 3D push. Consumed when the personal page shows or hides.
extern bool account_subpage_motion;
// The push itself: the sub-page (front) zooms in over the page it covers
// (back). The page moving away is hidden only when the animation ends.
void start_subpage_push(ui::Widget *front, ui::Widget *back, bool forward, ui::Widget *also_hide = nullptr);
void finish_subpage_push();
void poll_subpage_push(uint64_t now);
void open_saved_library(SavedPage page, const char *playlist_id = "", const char *title = "");
void update_account_page();
void show_account_overlay(bool visible, bool animate);
void reset_account_banner();
void update_account_history_fade();
void install_native_account_rows();
void update_saved_library_status();
void sync_download_card();
void back_from_saved_library();
bool saved_library_request(int kind);
void apply_saved_library(const PbResult &result, bool discard);
void poll_saved_library();
void apply_account_history(const yt_video_t *items, int size);
void apply_saved_cover(const PbResult &result);
void apply_account_banner(const PbResult &result);
void apply_account_thumb(const PbResult &result);
void pump_account_images();

// ---- Header fades shared by Home, Account and Channel ----
constexpr float scroll_view_height = 512, account_header_height = 70, channel_top_inset = 72;
constexpr float account_hero_height = 138;
struct HeaderFade {
    ui::Widget *parent, *solid;
    float height, mix;
    int alpha = 255;
    uint64_t updated;
};
extern HeaderFade home_header_fade, account_header_fade, channel_header_fade;
void init_header_fade(HeaderFade &fade, ui::Widget *parent, const char *solid, const char *shield, float height);
void show_main_bottom_corner(bool visible = true);
bool set_banner_image(ui::Widget *widget, const PbResult &result, float aspect);

// ---- Widget helpers (probe.cpp) ----
void label(ui::Widget *page, const char *id, const char *value);
void indicator(ui::Widget *page, const char *id, bool visible);
void loading(ui::Widget *page, const char *id, bool &current, bool visible);
void bind(ui::Widget *page, const char *id, int command);
void bind_corner(ui::Widget *page, const char *id, int command);
void rect(ui::Widget *w, float x, float y, float width, float height,
          float parent_w = 960, float parent_h = 544);
bool at_list_tail(ui::ListView *list, int count, int segment = 0);
void make_channel_scrim(ui::Widget *widget);
void make_horizontal_scrim(ui::Widget *widget, int width, int fade_start, int fade_end, int opacity,
                           bool reverse = false);
ui::ListItem *create_channel_row(ui::listview::ItemFactory::CreateParam &param, const yt_channel_row_t &row,
                                 const char *text, int command);
void paint_video_card(ui::ListItem *item, const yt_video_t &video, bool suggested,
                      int command, bool details, int avatar_command, bool local);
intrusive_ptr<graph::Surface> load_image_surface(const PbResult &result, int32_t &error);

// ---- Image worker (probe.cpp) ----
// Per-kind caps keep one busy screen from filling the worker's whole queue.
constexpr int thumb_pending_limit = 6, search_pending_limit = 6, avatar_pending_limit = 4;
// Finished images decoded on the UI thread per frame (see poll_image_results).
constexpr int image_results_per_frame = 2;
extern bool image_worker;
bool image_url_usable(const char *url);

// ---- Subscriptions (shared by channel, watch and search pages) ----
constexpr int notification_action = 543, notification_choice = 64500, search_notification_action = 62000;
struct SubscriptionView {
    char channel_id[YT_CHANNEL_ID_LEN];
    int state;
    bool needs_check, failed;
    uint64_t confirmed_at;
    int notification;
    uint64_t notification_confirmed_at;
};
void update_subscription_channel(SubscriptionView &view, const char *id, bool refresh = false);
void paint_subscription(ui::Widget *page, const SubscriptionView &view, bool channel, bool preview = false);
void apply_notification_result(SubscriptionView &view, const PbResult &result, uint64_t now);

// ---- Search results page (search_page.cpp) ----
constexpr int search_filter_action = 450, search_filter_choice = 451, search_retry_action = 458;
constexpr int search_channel_action = 60000, search_subscribe_action = 60240;
constexpr int search_subscription_action = 60480, search_card_action = 61000, search_avatar_action = 61240;
struct SearchCard {
    yt_video_t video;
    char playlist_id[YT_PLAYLIST_ID_MAX];
    ui::ListItem *cell;
    intrusive_ptr<graph::Surface> image;
    bool image_failed;
};
struct SearchChannel {
    yt_search_channel_t data;
    SubscriptionView subscription;
    ui::ListItem *cell;
    intrusive_ptr<graph::Surface> banner;
    char banner_url[YT_AVATAR_URL_MAX];
    bool profile_needed, banner_needed;
};
struct SearchView {
    ui::Widget *root;
    ui::ListView *list;
    std::vector<SearchCard> cards;
    std::vector<SearchChannel> channels;
    SearchLayout layout;
    ui::Widget *headers[SearchLayout::SEGMENTS];
    char query[VT_SEARCH_QUERY_CAPACITY], token[YT_CONTINUATION_MAX], inflight[YT_CONTINUATION_MAX];
    uint64_t generation;
    int filter;
    bool active, shown, pending, loading, failed, busy;
};
extern SearchView *search_view;
bool search_results_active();
void update_search_visibility(bool force = false);
bool begin_search_results(const char *query, int filter);
void apply_search_result(const PbResult &result, bool discard);
void poll_search_results();
void paint_search_channel(size_t index);
void paint_search_subscriptions();
void apply_search_subscription(const PbResult &result, bool discard);
void pump_search_images();
// ---- Feeds ----
constexpr int first_channel_group = 3, feed_groups = 5;   // home, related, subs, two channel panes

// ---- Channel page (channel_page.cpp) ----
constexpr int channel_row_limit = 3 * YT_CHANNEL_ROWS_MAX;
constexpr int channel_tab_count = YT_CHANNEL_PLAYLIST;
struct ChannelTab {
    VtVideoFeed videos;
    uint64_t generation;
    int row_count;
    bool requested, loading, loaded, more, page_failed;
    char error[256];
};
struct ChannelPane {
    ui::Widget *root;
    ui::ListView *list;
    ui::Widget *header;
    int tab;
    uint64_t revision;
    bool busy;
    uint8_t row_measure[channel_row_limit];
};
struct ChannelLocation {
    char id[YT_CHANNEL_ID_LEN], title[YT_CHANNEL_MAX], avatar[YT_AVATAR_URL_MAX];
    int tab;
    bool profile_hidden;
    char playlist_id[YT_PLAYLIST_ID_MAX], playlist_title[YT_CHANNEL_POST_MAX];
};

constexpr float channel_content_top = 32 + channel_top_inset;
constexpr float channel_hero_height = 197, channel_playlist_heading_height = 46;
constexpr float channel_page_center_y = (32 + 544) / 2;
constexpr float channel_hero_start_y = scroll_view_height / 2 - channel_top_inset - channel_hero_height / 2;
constexpr int channel_open_author = 270, channel_subscribe_action = 271, channel_retry_action = 272;
constexpr int channel_banner_action = 273;
constexpr int subscription_status_action = 274;
constexpr int clear_data_action = 310, clear_data_confirm_action = 311;
// The hidden Debug menu: tap the version in About this many times.
constexpr int debug_menu_action = 312, demo_mode_off_action = 313, demo_mode_on_action = 314;
constexpr unsigned debug_unlock_taps = 20;
void show_debug_menu();
constexpr int channel_tab_action = 280, channel_profile_action = 31000, channel_row_action = 32000;
extern ui::Widget *channel_page, *channel_hero, *channel_hero_parent;
extern float channel_hero_scroll;
extern yt_channel_profile_t channel_profile;
extern ChannelTab channel_tabs[channel_tab_count + 1];
extern yt_channel_row_t channel_rows[YT_CHANNEL_INFO - YT_CHANNEL_PLAYLISTS + 1][channel_row_limit];
extern ChannelPane channel_panes[2];
extern int channel_front, channel_tab_pending, channel_row_pending;
extern int channel_target, channel_preview, channel_job_tab;
extern bool channel_banner_needed, channel_profile_visible;
extern uint64_t channel_session, channel_generation, channel_click_until;
extern VtHomeSwipe channel_swipe;
extern VtHomeSettle channel_settle;
extern VtHomeFlight channel_flight;
extern int channel_flight_origin;
extern char channel_id[YT_CHANNEL_ID_LEN], channel_playlist_id[YT_PLAYLIST_ID_MAX], channel_playlist_title[YT_CHANNEL_POST_MAX];
extern ChannelLocation channel_open_pending;
extern SubscriptionView channel_subscription, media_subscription;
bool channel_text_rows(int tab);
void layout_channel_row(ui::ListItem *item, const yt_channel_row_t &row, float height, float body_height);
void update_channel_pane_status(ChannelPane &pane);
void close_channel_view();
void update_channel_profile();
void queue_channel(const char *id, const char *title, const char *avatar);
void queue_author_channel(const yt_video_t &video);
void apply_channel_banner(const PbResult &result);
void set_channel_profile_visible(bool visible, bool animate);
void bind_channel_pane(int index, int tab, bool refresh = false);
void request_channel_tab(int tab, bool refresh = false);
void return_from_channel();
void apply_channel_page(const PbResult &result, bool discarded = false);
void poll_channel_pagination();
void tick_channel_view();
void paint_channel_labels();

// ---- Home feeds and their cells (probe.cpp) ----
constexpr float category_page_width = 856;
extern VtVideoFeed feeds[first_channel_group];
extern ui::ListItem *cells[feed_groups][VT_PAGED_VIDEO_LIMIT];
extern intrusive_ptr<graph::Surface> *thumbs;
extern bool thumb_failed[feed_groups][VT_PAGED_VIDEO_LIMIT];
extern int home_category_pending;
extern PbRequest last_feed;
extern VtPullRefresh pull_refresh;
int home_group();
void populate(ui::ListView *list, int group);
void rebuild_feed_cells(int group, int anchor = -1);
void update_home_empty_state(int group);
int visible_anchor(ui::ListView *list, int count);
void cancel_home_pager();
void select_navigation(int destination, bool clear_history = true);
void text_color(ui::Widget *page, const char *id, bool selected);
void hold_header_fade();
struct SwipeTouch {
    int contacts, pointer;
    bool pressed, released;
    float x, y;
};
SwipeTouch read_swipe_touch(const VtHomeSwipe &swipe);

// ---- Home card authors and the page history (probe.cpp) ----
extern yt_video_t home_card_author;
extern size_t previous_page_count;
extern bool watch_return_previous;
bool home_card_author_current();
void clear_home_card_author();
void restore_previous_page();

// ---- Watch page and comments (watch_page.cpp) ----
struct PlaybackBookmark {
    uint64_t position;
    bool paused;
};
constexpr uint64_t page_transition_ms = 200;
constexpr uint64_t page_transition_us = page_transition_ms * 1000;
constexpr int comment_limit = 120;
extern uint64_t broadcast_retry_at;
extern uint64_t cancel_download_generation;
extern ui::Widget *cancel_download_parent;
extern bool comment_busy_visible;
extern int comment_count[2];
extern ui::Scene *comment_dialog_parent;
extern bool comment_error;
extern uint64_t comment_generation;
extern yt_comment_t *comment_items[2];
extern unsigned comment_lines[2][comment_limit];
extern bool comment_loaded[2];
extern bool comment_loading;
extern unsigned comment_measure[2][comment_limit];
extern bool comment_page_busy;
extern bool comment_replies;
extern PbRequest comment_request;
extern bool comment_requested;
extern PbRequest comment_retry;
extern char comment_tokens[2][YT_COMMENT_TOKEN_MAX];
extern bool comments;
extern bool comments_newest;
extern bool controls_before_comment;
extern bool controls_before_download_dialog;
extern bool controls_before_share;
extern bool controls_visible;
extern bool fullscreen;
extern int fullscreen_request;
extern uint64_t last_video_frame_at;
extern VtLiveBadge live_badge;
extern int live_badge_kind;
extern VtLiveClock live_clock;
extern bool live_controls_dvr;
extern VtLiveWindow live_drag_window;
extern ui::Scene *player_options;
extern bool related_attempted;
extern bool related_failed;
extern bool seeking;
extern yt_video_t selected_video;
extern bool share_dialog;
extern ui::Scene *share_parent;
extern int shorts_comment_rows[2];
extern yt_video_actions_t video_actions;
extern bool video_busy_visible;
extern bool video_failed;
extern bool video_logged;
extern bool video_rating_written;
extern intrusive_ptr<graph::Surface> *video_surface;
extern bool video_uploaded;
extern bool watch_close_pending;
extern bool watch_details_failed;
extern bool watch_details_needed;
extern bool watch_details_touched;
extern uint64_t watch_entry_until;
extern bool watch_info_needed;
extern unsigned watch_layout_check;
extern unsigned watch_layout_trace;
extern int watch_local_itag;
extern PlaybackBookmark watch_open_bookmark;
extern int watch_open_local_itag;
extern bool watch_open_remember_source;
extern yt_video_t watch_open_video;
extern VtWatchPager watch_pager;
extern bool watch_restore_top;
extern int watch_tab_pending;
bool media_busy();
bool video_pending();
void detach_video();
void set_infobar(bool visible);
void details_drag(int32_t, ui::Handler *, ui::Event *, void *);
void seek_event(int32_t, ui::Handler *, ui::Event *, void *);
void update_video_actions();
void update_comment_panel();
void request_comments(const char *token, int mode);
void set_controls_visible(bool visible, bool animate = true);
void show_short_details();
ui::Scene *open_page(const char *id, bool slide = false);
void close_page(const char *id, bool fade = false);
void notice(const char *title, const char *body);
void menu(const char *title, const char *body, const char *a, int ca,
          const char *b = "", int cb = 0, const char *c = "", int cc = 0);
void native_choices(const char *title, const char *description, const VtSettingChoice *choices, unsigned count);
void native_picker(const char *title, const char *description, const char *row,
                   const VtSettingChoice *choices, unsigned count, int selected = -1);
void set_fullscreen(bool enabled);
void apply_fullscreen(bool enabled);
void download_options(bool current_video = true);
void rate_video(int rating);
void play_page_swipe_sound();
float comment_panel_width();
float short_video_height();
void open_comment_sheet();
void close_comment_sheet();
void reset_comment_sheet();
void poll_comment_sheet(uint64_t now);
bool comment_sheet_blocks(float x, float y);
bool list_at_top(ui::ListView *list, ui::Widget *header);
void share_video();
void comment_detail(int group, int index);
ui::ListView *comment_list(int group);
void show_comment_loading(ui::Scene *page, bool visible);
void measure_comment_rows();
void apply_comments(const yt_comments_page_t &page, int mode);
ui::listview::ItemFactory *new_comment_factory(int group);
void open_watch_now(const yt_video_t &video, PlaybackBookmark bookmark, int local_itag);
void update_broadcast_controls(const VtDecoderPlayerStatus *status, uint64_t now);

// ---- Player options and settings (player_options.cpp) ----
constexpr int confirm_unsubscribe_action = 419, channel_back_action = 420;
constexpr int preference_choice = 64600, preference_choice_stride = 16;
constexpr unsigned preference_rows = PB_PREF_THEME - PB_PREF_LANGUAGE + 1;
struct SubscriptionChange {
    char channel_id[YT_CHANNEL_ID_LEN];
    int option;
};
extern bool controls_before_settings;
extern bool home_options;
extern VtHomeSettle home_settle;
extern VtHomeSwipe home_swipe;
extern char notification_channel_id[YT_CHANNEL_ID_LEN];
extern int pending_preference_values[PB_PREF_THEME + 1];
void apply_theme_to_home();
void apply_theme_to_watch();
void apply_theme_to_card(ui::Widget *item, bool suggested);
extern unsigned pending_preferences;
extern SubscriptionChange pending_subscription_change;
extern int playback_speed;
extern unsigned quality_list_mask;
extern bool quality_list_ready;
extern bool quality_picker_pending;
extern ui::TextBox *search_box;
extern ui::Scene *settings_parent;
extern VtHomeSettle shorts_motion;
extern bool shorts_portrait;
extern VtShortsSwipe shorts_swipe;
extern bool shorts_waiting;
extern char unsubscribe_channel_id[YT_CHANNEL_ID_LEN];
void back(int32_t, ui::Handler *, ui::Event *, void *);
void show_info(const char *title, const char *body);
void queue_subscription_change(const char *id, int option);
void reset_short_pager(bool resume = true);
void set_widget_rotation(ui::Widget *widget, const SceFQuaternion &components);
void rotate_shorts_canvas(ui::Widget *canvas, bool portrait);
void close_player_options();
void open_player_options();
unsigned preference_option_count(int setting);
void show_app_settings();
void show_notification_choices(const SubscriptionView &view);
void show_quality_rows();
void quality_options();
void speed_options();

// ---- Shorts (shorts_page.cpp) ----
constexpr int shorts_rotate_action = 254;
struct FrameTexture {
    uint32_t width, height;
    intrusive_ptr<graph::Surface> texture;
    bool borrowed;  // wraps decoder memory (zero copy); never lock or write it
};
// A page closing with a fade keeps drawing its last video frame. When that
// frame is decoder memory, PB_STOP frees it under the GPU (a console-wide
// hang): give the page its own copy first.
void keep_closing_frame(ui::Widget *page);
enum class PreviousPage { Watch, Channel, Shorts, Search, Feed };
struct PreviousPageEntry {
    PreviousPage page;
    yt_video_t video;
    PlaybackBookmark playback;
    ChannelLocation channel;
    int shorts_index;
    int local_itag;
    int destination;
};
extern unsigned frame_slot;
extern FrameTexture *frame_textures;
extern unsigned shorts_description_measure;
extern char shorts_description_text[YT_DESCRIPTION_MAX];
extern yt_video_list_t shorts_feed;
extern bool shorts_fetching;
extern char shorts_full_title[512];
extern bool shorts_has_deferred;
extern int shorts_index;
extern float shorts_info_height;
extern bool shorts_info_touched;
extern ui::ListItem *shorts_info_widget;
extern VtShortsLoad shorts_load;
extern bool shorts_more_needed;
extern int shorts_motion_target;
extern PlaybackBookmark shorts_open_bookmark;
extern float shorts_page_offset;
extern int shorts_pending;
extern bool shorts_preview_busy;
extern int shorts_preview_index;
extern char shorts_preview_video_id[YT_VIDEO_ID_LEN];
extern bool shorts_result_pending;
extern yt_video_t shorts_result_video;
extern bool shorts_rotate_pending;
extern char shorts_sequence[YT_CONTINUATION_MAX];
extern bool shorts_stop_started;
extern uint64_t shorts_tap_until;
extern bool shorts_title_expanded;
extern bool shorts_title_measuring;
extern bool shorts_wait_was_playing;
extern uint64_t status_next;
extern uint64_t video_pts;
int active_channel_tab();
ChannelLocation current_channel_location();
void remember_previous_page(const PreviousPageEntry &entry);
void show_video_texture(ui::Widget *plane, const intrusive_ptr<graph::Surface> &texture);
void fit_video_frame(ui::Widget *plane, float source_w, float source_h, float width, float height);
VtVideoFeed &home_videos();
void select_short(int index, PlaybackBookmark bookmark = {});
void set_shorts_portrait(bool enabled, bool resume = true);
void leave_shorts();
void init_short_controls();
void poll_short_swipe();
extern uint64_t shorts_state_icon_at;
#define SHORTS_DOUBLE_TAP_US 300000
void flash_short_icon(const char *texture_id);
void tap_short(uint64_t now);
void resolve_short_tap(uint64_t now);
void flash_short_state_icon(bool paused);
void hide_short_state_icon();
void animate_short_state_icon(uint64_t now);
void finish_short_motion();
void draw_short_pager(float offset);
void set_short_title(const char *title);
void measure_short_title();
void layout_short_info(bool restore_top);
void populate_short_info();
void open_short_result_now();
void reset_short_comments();

} // namespace vt_probe
#endif
