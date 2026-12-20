/* GPL-3.0-only. Serialized blocking work, independent of the native UI. */
#include "paf_ui/backend.h"
#include "paf_ui/runtime.h"
#include "paf_ui/theme.h"
#include "app.h"
#include "log.h"
#include "net/http.h"
#include "net/download.h"
#include "net/mp3_download.h"
#include "yt/innertube.h"
#include "yt/music.h"
#include "yt/parse.h"
#include "yt/region.h"
#include "yt/login_qr.h"
#include "yt/avatar.h"
#include "ui/strings.h"
#include "media/player_source.h"
#include "demo_filter.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

static pthread_t worker;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int started, pending, busy, completed, exiting, network;
static volatile int cancel, media_cancel;
static PbRequest request;
static PbResult result;
static VtDecoderPlayer *player;
static PlayerSource source;
static int source_ready, volume = 100, quality, speed = 100;
static yt_stream_t stream;
static yt_device_auth_t auth;
static char local_video_path[VT_SAVED_PATH_CAPACITY];
static char recent_details_id[YT_VIDEO_ID_LEN];
static yt_watch_details_t recent_details;
static char *quality_master;
const int pb_quality_levels[PB_QUALITY_COUNT] = {144, 240, 360, 480, 720};
static int preferred_video, preferred_thumbnail = 320, preferred_theme = VT_THEME_LIGHT;

#define PREFERENCES_PATH VITUBE_DATA_DIR "/playback_preferences.txt"
static int valid_resolution(int value) {
    if (value == 0) return 1;
    for (int i = 0; i < PB_QUALITY_COUNT; ++i) if (pb_quality_levels[i] == value) return 1;
    return 0;
}

static int valid_thumbnail_width(int value) { return value == 120 || value == 320 || value == 480; }

static void apply_language(void) {
    VtLangChoice choice = vt_lang_choice();
    yt_region_set_language(choice == VT_LANG_AUTO ? NULL : vt_lang_code(choice));
}

static void load_preferences(void) {
    char text[64] = {0};
    vt_io_lock();
    SceUID fd = sceIoOpen(PREFERENCES_PATH, SCE_O_RDONLY, 0);
    if (fd >= 0) {
        sceIoRead(fd, text, sizeof text - 1);
        sceIoClose(fd);
    }
    vt_io_unlock();
    int video, thumbnail, theme = VT_THEME_LIGHT;
    int scanned = sscanf(text, "%d %d %d", &video, &thumbnail, &theme);
    if (scanned >= 2) {
        if (valid_resolution(video)) preferred_video = video;
        if (valid_thumbnail_width(thumbnail)) preferred_thumbnail = thumbnail;
        if (scanned >= 3 && vt_theme_valid(theme)) preferred_theme = theme;
    }
    apply_language();
    yt_set_thumbnail_width(preferred_thumbnail);
}

static int set_preference(int setting, int value) {
    if (setting == PB_PREF_LANGUAGE) {
        if (value < 0 || value >= VT_LANG_CHOICE_COUNT) return -1;
        vt_lang_set_choice((VtLangChoice)value);
        apply_language();
        return 0;
    }
    if (setting == PB_PREF_REGION) {
        if (value < 0 || value >= yt_region_count()) return -1;
        yt_region_set_index(value);
        return 0;
    }
    int video = preferred_video, thumbnail = preferred_thumbnail, theme = preferred_theme;
    if (setting == PB_PREF_VIDEO && valid_resolution(value)) video = value;
    else if (setting == PB_PREF_THUMBNAIL && valid_thumbnail_width(value)) thumbnail = value;
    else if (setting == PB_PREF_THEME && vt_theme_valid(value)) theme = value;
    else return -1;
    char text[48];
    int length = snprintf(text, sizeof text, "%d %d %d\n", video, thumbnail, theme);
    vt_io_lock();
    sceIoMkdir(VITUBE_DATA_DIR, 0777);
    SceUID fd = sceIoOpen(PREFERENCES_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    int written = fd < 0 ? -1 : sceIoWrite(fd, text, length);
    if (fd >= 0) sceIoClose(fd);
    vt_io_unlock();
    if (written != length) return -1;
    preferred_video = video;
    preferred_thumbnail = thumbnail;
    preferred_theme = theme;
    yt_set_thumbnail_width(thumbnail);
    return 0;
}

/* Demo mode (Debug menu): on while the marker file exists. Set from the UI
 * thread, read by this worker when a home feed page arrives. */
#define DEMO_MODE_PATH VITUBE_DATA_DIR "/demo.flag"
static int demo_mode;

static void load_demo_mode(void) {
    vt_io_lock();
    SceIoStat st;
    const int on = sceIoGetstat(DEMO_MODE_PATH, &st) >= 0;
    vt_io_unlock();
    __atomic_store_n(&demo_mode, on, __ATOMIC_RELEASE);
}

int pb_demo_mode(void) { return __atomic_load_n(&demo_mode, __ATOMIC_ACQUIRE); }

int pb_set_demo_mode(int on) {
    vt_io_lock();
    int ok;
    if (on) {
        const int fd = sceIoOpen(DEMO_MODE_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
        ok = fd >= 0;
        if (ok) sceIoClose(fd);
    } else {
        SceIoStat st;
        ok = sceIoGetstat(DEMO_MODE_PATH, &st) < 0 || sceIoRemove(DEMO_MODE_PATH) >= 0;
    }
    vt_io_unlock();
    if (ok) __atomic_store_n(&demo_mode, on ? 1 : 0, __ATOMIC_RELEASE);
    return ok ? 0 : -1;
}

/* Home tab pages: the feed, its category rows (tags 100-104) and their
 * continuations (PB_MORE_HOME). A page that loses most of its videos is
 * topped up from the following pages, so the list does not come out nearly
 * empty when the feed is mostly in another language. */
enum { DEMO_MIN_VIDEOS = 12, DEMO_EXTRA_PAGES = 4 };
static void demo_filter_home(void) {
    const int home = request.kind == PB_HOME ||
        (request.kind == PB_SEARCH && request.option >= 100 && request.option < 105) ||
        (request.kind == PB_MORE && (request.option & PB_MORE_HOME));
    if (!home || !pb_demo_mode() || result.result != 0) return;
    yt_video_list_t *list = &result.videos;
    int seen = list->count, dropped = vt_demo_filter_videos(list);
    yt_video_list_t *next = NULL;
    for (int page = 0; page < DEMO_EXTRA_PAGES && list->count < DEMO_MIN_VIDEOS && !cancel &&
         list->continuation[0] && list->continuation_source; page++) {
        if (!next && !(next = malloc(sizeof *next))) break;
        memset(next, 0, sizeof *next);
        if (yt_video_page_continue(list->continuation, (yt_page_source_t)list->continuation_source,
                                   &cancel, next) != 0) break;
        seen += next->count;
        dropped += vt_demo_filter_videos(next);
        for (int i = 0; i < next->count && list->count < YT_LIST_MAX; i++) list->items[list->count++] = next->items[i];
        snprintf(list->continuation, sizeof list->continuation, "%s", next->continuation);
        list->continuation_source = next->continuation_source;
    }
    free(next);
    if (dropped) {
        char trace[96];
        snprintf(trace, sizeof trace, "Demo mode hid %d of %d home videos", dropped, seen);
        vt_paf_log(trace);
    }
}

int pb_preference(int setting) {
    switch (setting) {
    case PB_PREF_LANGUAGE: return vt_lang_choice();
    case PB_PREF_REGION: return yt_region_index();
    case PB_PREF_VIDEO: return preferred_video;
    case PB_PREF_THUMBNAIL: return preferred_thumbnail;
    case PB_PREF_THEME: return preferred_theme;
    default: return 0;
    }
}

static void stop_player(void) {
    media_cancel = 1;
    vt_decoder_destroy(player);
    player = NULL;
    if (source_ready) player_source_term(&source);
    source_ready = 0;
    memset(&source, 0, sizeof source);
}

static int short_edge(int width, int height) { return width > 0 && width < height ? width : height; }

static int find_progressive(int resolution) {
    for (int i = 0; i < stream.format_count; ++i) {
        const yt_format_t *format = &stream.formats[i];
        if (!resolution || short_edge(format->width, format->height) == resolution) return i;
    }
    return -1;
}

static void clear_quality_master(void) {
    free(quality_master);
    quality_master = NULL;
}

static int fetch_quality_master(void) {
    if (quality_master) return 0;
    char manifest[YT_URL_MAX];
    if (yt_hls_manifest(stream.video_id, &cancel, manifest, sizeof manifest) < 0) return -1;
    return vt_hls_fetch_master(manifest, &cancel, &quality_master);
}

static void discover_quality_levels(void) {
    char video_url[YT_URL_MAX], audio_url[YT_URL_MAX];
    const int hls_available = fetch_quality_master() == 0;
    for (int i = 0; i < PB_QUALITY_COUNT; ++i) {
        int resolution = pb_quality_levels[i];
        if (find_progressive(resolution) >= 0 || (hls_available &&
            !vt_hls_pick_resolution(quality_master, resolution, NULL, video_url, sizeof video_url, audio_url, sizeof audio_url)))
            result.quality_mask |= 1u << i;
    }
}

static int open_player(int resolution, uint64_t position, int paused) {
    char video_url[YT_URL_MAX], audio_url[YT_URL_MAX];
    const int index = find_progressive(resolution);
    VtHlsPicture picture = {1280, 720, 30};
    const int variant = !stream.is_live && index < 0;
    if (variant) {
        if (fetch_quality_master() < 0) return -1;
        if (!resolution) {
            for (int i = PB_QUALITY_COUNT - 1; i >= 0; --i) {
                if (!vt_hls_pick_resolution(quality_master, pb_quality_levels[i], &picture,
                    video_url, sizeof video_url, audio_url, sizeof audio_url)) {
                    resolution = pb_quality_levels[i];
                    break;
                }
            }
            if (!resolution) return -1;
        } else if (vt_hls_pick_resolution(quality_master, resolution, &picture, video_url, sizeof video_url,
            audio_url, sizeof audio_url) < 0) return -1;
    } else if (!stream.is_live) {
        const yt_format_t *format = &stream.formats[index];
        picture = (VtHlsPicture){format->width, format->height, format->fps};
        snprintf(video_url, sizeof video_url, "%s", format->url);
    }
    if (cancel) return -1;
    stop_player();
    media_cancel = 0;
    if (cancel) return -1;
    int ret;
    if (variant) ret = player_source_init_hls_variant(&source, video_url, audio_url, &media_cancel);
    else ret = player_source_init_with_limit(&source, stream.is_live ? stream.hls_manifest : video_url,
        stream.is_live, stream.is_live && resolution ? resolution : 720, stream.is_live ? 30 : 0, &media_cancel);
    if (ret < 0) return -1;
    source_ready = 1;
    if (stream.is_live && stream.is_dvr && source.is_hls && source.hls_muxed &&
        vt_hls_live_dvr_enable(&source.hls_video, stream.dash_manifest) < 0)
        vt_log("player: remote DVR index unavailable; live playback only");
    VtDecoderPlayerConfig config = {0};
    config.expected_width = picture.width;
    config.expected_height = picture.height;
    config.expected_fps = picture.fps;
    config.start_position_ms = position;
    config.start_paused = paused;
    config.speed_percent = stream.is_live ? 100 : speed;
    config.volume_percent = volume;
    config.cancel_flag = &media_cancel;
    player_source_apply(&source, &config);
    player = vt_decoder_create();
    if (!player || vt_decoder_open(player, &config) < 0 || cancel) {
        stop_player();
        return -1;
    }
    quality = stream.is_live ? 0 : short_edge(picture.width, picture.height);
    return 0;
}

static int open_saved_player(void) {
    if (vt_saved_video_path(local_video_path, request.video.video_id, request.local_itag) < 0 || cancel) return -1;
    VtDecoderPlayerConfig config = {0};
    vt_decoder_file_stream_factory(local_video_path, &config.stream);
    media_cancel = 0;
    config.cancel_flag = &media_cancel;
    config.start_position_ms = request.position;
    config.start_paused = request.option != 0;
    config.speed_percent = speed;
    config.volume_percent = volume;
    player = vt_decoder_create();
    if (!player || vt_decoder_open(player, &config) < 0 || cancel) {
        stop_player();
        return -1;
    }
    quality = 0;
    vt_saved_video_read(local_video_path, &request.video, &result.details, &result.comments);
    return 0;
}

static int get_cover_image(const char *url, http_buf_t *image) {
    const char *headers[] = {"Accept: image/png, image/jpeg", NULL};
    long status = 0;
    if (!cancel && !http_get(url, headers, &cancel, image, &status) && status == 200 &&
        image->len <= VT_SAVED_COVER_MAX && yt_image_valid(image->data, image->len, 2048)) return 0;
    http_buf_free(image);
    return -1;
}

static int get_video_cover(const yt_video_t *video, http_buf_t *image) {
    if (!yt_video_id_valid(video->video_id)) return -1;
    char preferred[YT_AVATAR_URL_MAX], fallback[96];
    const char *size = preferred_thumbnail == 120 ? "default" : preferred_thumbnail == 480 ? "hqdefault" : "mqdefault";
    snprintf(fallback, sizeof fallback, "https://i.ytimg.com/vi/%s/%s.jpg", video->video_id, size);
    if (yt_avatar_url(preferred, sizeof preferred, video->thumb_url) && strcmp(preferred, fallback) &&
        !get_cover_image(preferred, image)) return 0;
    return get_cover_image(fallback, image);
}

static int load_saved_cover(void) {
    char path[VT_SAVED_PATH_CAPACITY];
    if (request.position && !vt_download_copy_cover(request.position, &result.image, &result.image_size)) return 0;
    if (request.local_itag) {
        if (vt_saved_video_path(path, request.video.video_id, request.local_itag) < 0) return -1;
        if (!vt_saved_video_read_cover(path, &result.image, &result.image_size)) {
            if (yt_image_valid(result.image, result.image_size, 2048)) return 0;
            free(result.image);
            result.image = NULL;
            result.image_size = 0;
        }
        if (!http_connected()) return -1;
    }
    http_buf_t image = {0};
    if (get_video_cover(&request.video, &image) < 0) return -1;
    if (request.local_itag && !cancel) {
        SceIoStat stat;
        vt_io_lock();
        if (sceIoGetstat(path, &stat) >= 0) vt_saved_video_write_cover(path, image.data, image.len);
        vt_io_unlock();
    }
    result.image = image.data;
    result.image_size = image.len;
    return 0;
}

static int start_download(void) {
    if (stream.is_live || strcmp(stream.video_id, request.video.video_id)) return -1;
    if (request.option == PB_DOWNLOAD_MP3) {
        VtMp3DownloadStatus mp3_st;
        vt_mp3_download_status(&mp3_st);
        if (mp3_st.state == VT_MP3_DL_DOWNLOADING || mp3_st.state == VT_MP3_DL_CONVERTING) return -1;
        yt_format_t audio_fmt = {0};
        if (yt_music_resolve_audio(request.video.video_id, &cancel, &audio_fmt) < 0) {
            if (stream.format_count > 0) audio_fmt = stream.formats[0];
            else return -1;
        }
        if (cancel) return -1;
        http_buf_t cover = {0};
        get_video_cover(&request.video, &cover);
        int ret = cancel ? -1 : vt_mp3_download_start(&request.video, &audio_fmt, cover.data, cover.len);
        http_buf_free(&cover);
        return ret;
    }
    if (request.option < 0 || request.option >= stream.format_count) return -1;
    VtDownloadStatus status;
    vt_download_status(&status);
    if (status.state == VT_DOWNLOAD_RUNNING) return -1;
    if (!strcmp(recent_details_id, request.video.video_id)) result.details = recent_details;
    else yt_watch_details_get(request.video.video_id, &cancel, &result.details);
    if (cancel) return -1;
    if (!result.details.title[0] && stream.title[0]) snprintf(result.details.title, sizeof result.details.title, "%s", stream.title);
    if (!result.details.channel[0] && stream.channel[0]) snprintf(result.details.channel, sizeof result.details.channel, "%s", stream.channel);
    if (!request.video.duration[0] && stream.length_seconds > 0)
        snprintf(request.video.duration, sizeof request.video.duration, "%d:%02d", stream.length_seconds / 60, stream.length_seconds % 60);
    // Use the same Top order as the watch page. Some first pages are short.
    yt_comments_page_t *page = calloc(1, sizeof *page);
    if (page) {
        char token[YT_COMMENT_TOKEN_MAX] = "";
        for (int n = 0; n < 3 && !cancel && result.comments.count < YT_COMMENT_PAGE_MAX; ++n) {
            if (yt_comments_get(request.video.video_id, token, 0, &cancel, page) < 0) break;
            if (!n) snprintf(result.comments.message, sizeof result.comments.message, "%s", page->message);
            for (int i = 0; i < page->count && result.comments.count < YT_COMMENT_PAGE_MAX; ++i) {
                int duplicate = 0;
                for (int j = 0; page->items[i].id[0] && j < result.comments.count && !duplicate; ++j)
                    duplicate = !strcmp(page->items[i].id, result.comments.items[j].id);
                if (!duplicate) result.comments.items[result.comments.count++] = page->items[i];
            }
            if (!page->continuation[0] || !strcmp(token, page->continuation)) break;
            snprintf(token, sizeof token, "%s", page->continuation);
        }
        free(page);
    }
    if (cancel) return -1;
    http_buf_t cover = {0};
    get_video_cover(&request.video, &cover);
    int ret = cancel ? -1 : vt_download_start(&request.video, &stream.formats[request.option],
        &result.details, &result.comments, cover.data, cover.len);
    http_buf_free(&cover);
    return ret;
}

static void execute(void) {
    int ret = -1;
    switch (request.kind) {
    case PB_INIT:
        sceIoMkdir(VITUBE_DATA_DIR, 0777);
        vt_log_init(); yt_region_load(); vt_lang_load(); load_preferences(); load_demo_mode(); vt_store_load(); vt_decoder_init();
        network = http_init() == 0;
        /* Every http_* call in this build runs on this worker thread. */
        if (network && http_reuse_connections() < 0) vt_paf_log("HTTP connection reuse unavailable");
        if (network) yt_oauth_load();
        ret = network ? 0 : -1;
        break;
    case PB_HOME: ret = yt_home_feed(&cancel, &result.videos); break;
    case PB_SEARCH:
        if (request.option >= YT_SEARCH_ALL && request.option < YT_SEARCH_FILTER_COUNT) {
            if (!cancel) vt_store_search_add(request.text);
            ret = yt_search_results(request.text, request.option, NULL, &cancel, &result.search);
        } else if (request.option == 103) {
            ret = yt_music_home(&cancel, &result.videos);
            if (ret < 0 || result.videos.count == 0)
                ret = yt_search(request.text, &cancel, &result.videos, NULL);
        } else if (request.option == 104) ret = yt_live_feed(NULL, &cancel, &result.videos);
        else ret = yt_search(request.text, &cancel, &result.videos, NULL);
        break;
    case PB_SEARCH_MORE:
        ret = yt_search_results(request.search_query, request.option, request.text, &cancel, &result.search);
        break;
    case PB_SEARCH_PROFILE:
        ret = yt_browse_channel(request.text, "", YT_CHANNEL_INFO, 0, &cancel, &result.videos, &result.channel);
        break;
    case PB_SEARCH_PLAYLIST:
        ret = yt_browse_channel(request.text, "", YT_CHANNEL_PLAYLIST, request.option, &cancel, &result.videos, &result.channel);
        break;
    case PB_SUBS: ret = yt_subscriptions_feed(&cancel, &result.videos); break;
    case PB_SHORTS: ret = yt_shorts_feed(request.text, &cancel, &result.videos); break;
    case PB_CHANNELS: ret = yt_channel_list(&cancel, &result.channels); break;
    case PB_ACCOUNT: ret = yt_account_profile(&cancel, &result.account); break;
    case PB_CHANNEL_VIDEOS:
        ret = yt_channel_videos(request.text, &cancel, &result.videos, NULL, 0); break;
    case PB_CHANNEL_MORE: ret = yt_channel_list_continue(request.text, &cancel, &result.channels); break;
    case PB_CHANNEL_TAB:
        ret = yt_browse_channel(request.text, request.tab_params, request.option & ~PB_CHANNEL_CONTINUATION,
            request.option & PB_CHANNEL_CONTINUATION, &cancel, &result.videos, &result.channel);
        break;
    case PB_ACCOUNT_BANNER_INFO:
        ret = yt_browse_channel(request.text, NULL, YT_CHANNEL_INFO, 0, &cancel, &result.videos, &result.channel);
        break;
    case PB_RELATED: ret = yt_related(request.text, &cancel, &result.videos); break;
    case PB_MORE:
        ret = yt_video_page_continue(request.text, (yt_page_source_t)(request.option & ~PB_MORE_HOME), &cancel, &result.videos);
        break;
    case PB_ACCOUNT_HISTORY:
        ret = yt_watch_history_preview(PB_HISTORY_PREVIEW_COUNT, &cancel, &result.videos);
        break;
    case PB_SAVED_PLAYLISTS:
        ret = yt_saved_playlists(request.text, &cancel, &result.videos, &result.channel);
        break;
    case PB_SAVED_PLAYLIST:
        ret = yt_saved_playlist(request.text, request.option, &cancel, &result.videos, &result.channel);
        break;
    case PB_SAVED_DOWNLOADS:
        ret = vt_saved_video_list(request.option, &result.videos, result.download_itags);
        for (int i = 0; !ret && i < result.videos.count; ++i) {
            yt_video_t *video = &result.videos.items[i];
            if (video->title[0]) continue;
            for (int j = 0; j < vt_store_history_count(); ++j) {
                const yt_video_t *history = vt_store_history_at(j);
                if (strcmp(video->video_id, history->video_id)) continue;
                snprintf(video->title, sizeof video->title, "%s", history->title);
                snprintf(video->channel, sizeof video->channel, "%s", history->channel);
                snprintf(video->duration, sizeof video->duration, "%s", history->duration);
                break;
            }
            if (!video->title[0]) snprintf(video->title, sizeof video->title, "%s", video->video_id);
        }
        break;
    case PB_SAVED_COVER: ret = load_saved_cover(); break;
    case PB_HISTORY:
        if (yt_oauth_logged_in()) {
            ret = yt_watch_history(NULL, &cancel, &result.videos);
            for (int page = 0; page < 3 && !ret && !cancel && !result.videos.count && result.videos.continuation[0]; ++page)
                ret = yt_watch_history(result.videos.continuation, &cancel, &result.videos);
            if (request.option == PB_HISTORY_FROM_ACCOUNT ||
                (!ret && (result.videos.count || result.videos.continuation[0]))) break;
        }
        memset(&result.videos, 0, sizeof result.videos);
        for (int i = 0; i < vt_store_history_count() && i < YT_LIST_MAX; ++i)
            result.videos.items[result.videos.count++] = *vt_store_history_at(i);
        ret = 0; break;
    case PB_REPORT_WATCH:
        ret = yt_report_watch(request.text, request.generation, request.watch_start, request.position,
                              request.watch_duration, &cancel);
        break;
    case PB_LIVE_EDGE:
        if (player && source_ready && source.is_hls && source.hls_muxed && stream.is_live &&
            !vt_hls_live_seek(&source.hls_video, UINT64_MAX)) {
            ret = vt_decoder_seek(player, 0);
            if (!ret) vt_decoder_set_paused(player, 0);
            break;
        }
        /* Expired/ended sources need a fresh player response. */
        /* fall through */
    case PB_OPEN: {
        stop_player();
        clear_quality_master();
        memset(&stream, 0, sizeof stream);
        if (request.local_itag) { ret = open_saved_player(); break; }
        ret = yt_resolve_stream(request.video.video_id, &cancel, &stream);
        if (!ret && stream.is_live && (request.video.broadcast == YT_BROADCAST_PREMIERE ||
            request.video.broadcast == YT_BROADCAST_UPCOMING_PREMIERE)) stream.is_premiere = 1;
        if (!ret && stream.is_upcoming) ret = -1;
        if (!ret && !cancel) {
            const uint64_t position = stream.is_live ? 0 : request.position;
            const int resolution = preferred_video;
            ret = open_player(resolution, position, request.option != 0);
            if (ret < 0 && resolution && !cancel) ret = open_player(0, position, request.option != 0);
            if (ret < 0 && position && !cancel) ret = open_player(0, 0, request.option != 0);
        }
        if (!ret) vt_store_history_add(&request.video);
        break;
    }
    case PB_STOP: stop_player(); clear_quality_master(); ret = 0; break;
    case PB_SEEK:
        if (player && stream.is_live && request.option == PB_SEEK_LIVE && source_ready &&
            source.is_hls && source.hls_muxed && !vt_hls_live_seek(&source.hls_video, request.position))
            ret = vt_decoder_seek(player, 0);
        else ret = player && !stream.is_live ? vt_decoder_seek(player, request.position) : -1;
        break;
    case PB_QUALITY_LIST:
        if (player && !stream.is_live && !strcmp(request.text, stream.video_id)) {
            discover_quality_levels();
            ret = 0;
        }
        break;
    case PB_QUALITY: {
        VtDecoderPlayerStatus status;
        vt_decoder_get_status(player, &status);
        int previous = quality;
        ret = stream.is_live ? -1 : open_player(request.option, status.position_ms, status.paused);
        /* Preserve the old source on resolve failure; recover it after an open failure. */
        if (ret < 0 && !player && !cancel) open_player(previous, status.position_ms, status.paused);
        break;
    }
    case PB_CHANNEL_BANNER:
    case PB_POST_IMAGE:
    case PB_SEARCH_IMAGE:
    case PB_ACCOUNT_BANNER:
    case PB_ACCOUNT_THUMB:
    case PB_THUMB: {
        http_buf_t image = {0}; long status = 0;
        const char *headers[] = {"Accept: image/png, image/jpeg", NULL};
        ret = http_get(request.text, request.kind != PB_THUMB ? headers : NULL, &cancel, &image, &status);
        if (!ret && status == 200 && image.len <= (request.kind == PB_POST_IMAGE ? 4u : 1u) * 1024 * 1024 &&
            (request.kind == PB_THUMB || yt_image_valid(image.data, image.len, 2048))) {
            result.image = image.data; result.image_size = image.len;
        } else {
            char trace[128];
            snprintf(trace, sizeof trace, "Thumbnail HTTP transport=%d status=%ld bytes=%u",
                ret, status, (unsigned)image.len);
            vt_paf_log(trace);
            http_buf_free(&image);
            ret = -1;
        }
        break;
    }
    case PB_AVATAR: {
        snprintf(result.avatar_key, sizeof result.avatar_key, "%.*s", (int)sizeof result.avatar_key - 1, request.text);
        if (!strncmp(request.text, "video:", 6))
            ret = yt_avatar_lookup(request.video.video_id, &cancel, result.avatar_url, sizeof result.avatar_url);
        else ret = yt_avatar_url(result.avatar_url, sizeof result.avatar_url, request.text) ? 0 : -1;
        if (ret < 0 || cancel) break;
        http_buf_t image = {0}; long status = 0;
        const char *headers[] = {"Accept: image/png, image/jpeg", NULL};
        ret = http_get(result.avatar_url, headers, &cancel, &image, &status);
        if (!ret && status == 200 && yt_avatar_image_valid(image.data, image.len)) {
            result.image = image.data; result.image_size = image.len;
        } else { http_buf_free(&image); ret = -1; }
        break;
    }
    case PB_LOGIN:
        ret = yt_oauth_device_start(&auth, &cancel);
        result.auth = auth; break;
    case PB_LOGIN_QR:
        ret = yt_login_qr(&auth, &cancel, &result.image, &result.image_size);
        result.auth = auth; break;
    case PB_POLL: ret = yt_oauth_device_poll(&auth, &cancel); result.auth = auth; break;
    case PB_SUBSCRIPTION_STATE:
    case PB_SUBSCRIBE:
        snprintf(result.channel_id, sizeof result.channel_id, "%.*s", YT_CHANNEL_ID_LEN - 1, request.text);
        if (request.kind == PB_SUBSCRIBE && request.option >= PB_SUBSCRIPTION_NOTIFY) {
            const int preference = request.option - PB_SUBSCRIPTION_NOTIFY;
            ret = yt_notification_set(request.text, preference, &cancel);
            if (!ret) {
                result.subscription_state = YT_SUBSCRIPTION_ACTIVE;
                result.notification_state = preference;
            }
        } else if (request.kind == PB_SUBSCRIBE) {
            const int subscribe = request.option == PB_SUBSCRIPTION_ADD;
            ret = yt_subscribe(request.text, subscribe, &cancel);
            if (!ret) {
                result.subscription_state = subscribe ? YT_SUBSCRIPTION_ACTIVE : YT_SUBSCRIPTION_INACTIVE;
                result.notification_state = subscribe ? YT_NOTIFY_PERSONALIZED : YT_NOTIFY_UNKNOWN;
            }
        } else {
            result.subscription_state = yt_subscription_details_get(request.text, &cancel, &result.notification_state);
            ret = result.subscription_state != YT_SUBSCRIPTION_UNKNOWN ? 0 : -1;
        }
        break;
    case PB_VIDEO_INFO: ret = yt_video_actions_get(request.text, &cancel, &result.actions); break;
    case PB_HOME_CARD_AUTHOR:
    case PB_DETAILS:
        ret = yt_watch_details_get(request.text, &cancel, &result.details);
        if (!ret && request.kind == PB_DETAILS && !cancel) {
            memcpy(recent_details_id, result.video_id, sizeof recent_details_id);
            recent_details = result.details;
        }
        break;
    case PB_COMMENTS:
        ret = yt_comments_get(request.video.video_id, request.text, request.option == 1, &cancel, &result.comments);
        break;
    case PB_RATE: ret = yt_video_rate(request.text, request.option, &cancel); break;
    case PB_DOWNLOAD: ret = start_download(); break;
    case PB_PREFERENCE: ret = set_preference(request.option, (int)request.position); break;
    case PB_LOGOUT: yt_oauth_logout(); ret = 0; break;
    }
    if (request.kind == PB_INIT || request.kind == PB_LOGOUT || (request.kind == PB_OPEN && ret == 0)) {
        for (int i = 0; i < vt_store_history_count() && i < PB_HISTORY_PREVIEW_COUNT; ++i)
            result.recent_history[result.recent_history_count++] = *vt_store_history_at(i);
    }
    if (request.kind == PB_INIT || (request.kind == PB_SEARCH && request.option >= YT_SEARCH_ALL &&
        request.option < YT_SEARCH_FILTER_COUNT)) {
        result.search_history.count = vt_store_search_count();
        for (int i = 0; i < result.search_history.count; ++i)
            snprintf(result.search_history.items[i], sizeof result.search_history.items[i], "%s", vt_store_search_at(i));
    }
    result.result = cancel ? -2 : ret;
    demo_filter_home();
    result.logged_in = yt_oauth_logged_in();
    if (request.kind != PB_THUMB && request.kind != PB_POLL && ret < 0 && !cancel) {
        char trace[96];
        snprintf(trace, sizeof trace, "Backend operation %d failed (%d)", request.kind, result.result);
        vt_paf_log(trace);
    }
    if (ret < 0) {
        const char *error = request.kind == PB_COMMENTS ? yt_comments_error() :
            request.kind == PB_RATE ? yt_video_actions_error() :
            request.kind == PB_DOWNLOAD ? vt_str(S_ERR_DOWNLOAD_START) :
            request.kind == PB_OPEN && request.local_itag ? vt_str(S_ERR_OPEN_SAVED) :
            (request.kind == PB_OPEN || request.kind == PB_LIVE_EDGE) && stream.is_upcoming ?
                (stream.reason[0] ? stream.reason : vt_str(S_ERR_NOT_STARTED)) : yt_last_error();
        snprintf(result.error, sizeof result.error, "%s", error[0] ? error : vt_str(S_ERR_REQUEST));
    }
}

static void *run(void *unused) {
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!pending && !exiting) pthread_cond_wait(&wake, &lock);
        if (exiting) break;
        pending = 0;
        pthread_mutex_unlock(&lock);
        execute();
        pthread_mutex_lock(&lock);
        busy = 0; completed = 1;
    }
    pthread_mutex_unlock(&lock);
    stop_player();
    clear_quality_master();
    vt_download_shutdown();
    if (network) http_shutdown();
    return NULL;
}
int pb_start(void) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1024 * 1024);
    int ret = pthread_create(&worker, &attr, run, NULL);
    pthread_attr_destroy(&attr);
    started = ret == 0;
    return started ? 0 : -1;
}
int pb_submit(const PbRequest *r) {
    pthread_mutex_lock(&lock);
    if (!started || busy || completed) { pthread_mutex_unlock(&lock); return -1; }
    free(result.image);
    memset(&result, 0, sizeof result);
    request = *r; result.kind = r->kind; result.option = r->option;
    result.generation = r->generation;
    const char *video_id = r->video.video_id[0] ? r->video.video_id : r->text;
    if (yt_video_id_valid(video_id)) memcpy(result.video_id, video_id, YT_VIDEO_ID_LEN);
    cancel = 0; busy = pending = 1;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return 0;
}
const PbResult *pb_poll(void) {
    pthread_mutex_lock(&lock);
    int ready = completed;
    completed = 0;
    pthread_mutex_unlock(&lock);
    return ready ? &result : NULL;
}
void pb_cancel(void) {
    cancel = 1;
    if (request.kind == PB_OPEN || request.kind == PB_SEEK || request.kind == PB_QUALITY || request.kind == PB_LIVE_EDGE) media_cancel = 1;
}
void pb_shutdown(void) {
    vt_mp3_download_shutdown();
    if (!started) return;
    cancel = media_cancel = 1;
    pthread_mutex_lock(&lock); exiting = 1; pthread_cond_signal(&wake); pthread_mutex_unlock(&lock);
    pthread_join(worker, NULL);
    free(result.image); result.image = NULL; started = 0;
}
VtDecoderPlayer *pb_player(void) { return player; }
void pb_speed(int percent) {
    speed = percent;
    vt_decoder_set_speed(player, percent);
}
const yt_stream_t *pb_stream_info(void) { return &stream; }
int pb_quality(void) { return quality; }
int pb_live_window(VtLiveWindow *window) {
    if (!source_ready || !source.is_hls || !source.hls_muxed || !stream.is_live) return 0;
    return vt_hls_live_window(&source.hls_video, window);
}
void pb_pause(int paused) { vt_decoder_set_paused(player, paused); }
