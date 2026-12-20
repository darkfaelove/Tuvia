/* GPL-3.0-only. YouTube Music InnerTube (WEB_REMIX) client and parser. */
#include "yt/music.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jansson.h>

#include "log.h"
#include "net/http.h"
#include "yt/region.h"

#define YTM_BASE "https://music.youtube.com/youtubei/v1/"
#define YTM_CLIENT_NAME "WEB_REMIX"
#define YTM_CLIENT_VERSION "1.20260206.01.00"
#define YTM_CLIENT_NAME_ID "67"
#define YTM_UA "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 " \
               "(KHTML, like Gecko) Chrome/133.0.0.0 Safari/537.36"

/* Android Music / Android player fallback for unsigned adaptive audio URLs. */
#define YTM_PLAYER_URL "https://youtubei.googleapis.com/youtubei/v1/player"
#define YTM_ANDROID_UA "com.google.android.youtube/21.26.364 (Linux; U; Android 11) gzip"

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int valid_video_id(const char *id) {
    if (!id || strlen(id) != 11) return 0;
    for (int i = 0; i < 11; ++i) {
        unsigned char c = (unsigned char)id[i];
        if (!isalnum(c) && c != '_' && c != '-') return 0;
    }
    return 1;
}

static int looks_like_duration(const char *s) {
    if (!s || !s[0]) return 0;
    int colons = 0, digits = 0;
    for (const char *p = s; *p; ++p) {
        if (*p == ':') colons++;
        else if (isdigit((unsigned char)*p)) digits++;
        else return 0;
    }
    return colons >= 1 && colons <= 2 && digits >= 3;
}

static void join_runs(json_t *runs, char *dst, size_t cap) {
    if (!cap) return;
    dst[0] = '\0';
    if (!json_is_array(runs)) return;
    size_t pos = 0, i;
    json_t *run;
    json_array_foreach(runs, i, run) {
        const char *t = json_string_value(json_object_get(run, "text"));
        if (!t || !t[0]) continue;
        size_t len = strlen(t);
        if (pos + len >= cap) len = cap - 1 - pos;
        if (len == 0) break;
        memcpy(dst + pos, t, len);
        pos += len;
    }
    dst[pos] = '\0';
}

static void pick_best_thumb(json_t *thumbnails, char *dst, size_t cap) {
    if (!cap) return;
    dst[0] = '\0';
    if (!json_is_array(thumbnails)) return;
    const char *best_url = NULL;
    int best_score = -1;
    size_t i;
    json_t *t;
    json_array_foreach(thumbnails, i, t) {
        const char *url = json_string_value(json_object_get(t, "url"));
        int w = (int)json_integer_value(json_object_get(t, "width"));
        if (!url || !url[0]) continue;
        /* Prefer crisp square album art around 226-544px without overshooting memory. */
        int score = w <= 544 ? w : 544 - (w - 544) / 4;
        if (!best_url || score > best_score) {
            best_url = url;
            best_score = score;
        }
    }
    if (best_url) copy_str(dst, cap, best_url);
}

static int list_has_video(const yt_video_list_t *list, const char *video_id) {
    for (int i = 0; i < list->count; ++i) {
        if (strcmp(list->items[i].video_id, video_id) == 0) return 1;
    }
    return 0;
}

static void extract_responsive_item(json_t *renderer, yt_video_list_t *out) {
    if (!json_is_object(renderer) || out->count >= YT_LIST_MAX) return;
    /* Find videoId in playlistItemData, overlay play button, or flexColumn navigationEndpoint. */
    const char *vid = json_string_value(json_object_get(
        json_object_get(renderer, "playlistItemData"), "videoId"));
    if (!valid_video_id(vid)) {
        json_t *overlay = json_object_get(renderer, "overlay");
        json_t *btn = json_object_get(overlay, "musicItemThumbnailOverlayRenderer");
        json_t *content = json_object_get(btn, "content");
        json_t *play = json_object_get(content, "musicPlayButtonRenderer");
        json_t *ep = json_object_get(play, "playNavigationEndpoint");
        vid = json_string_value(json_object_get(json_object_get(ep, "watchEndpoint"), "videoId"));
    }
    json_t *flex = json_object_get(renderer, "flexColumns");
    if (!valid_video_id(vid) && json_is_array(flex) && json_array_size(flex) > 0) {
        json_t *col0 = json_object_get(json_array_get(flex, 0), "musicResponsiveListItemFlexColumnRenderer");
        json_t *runs = json_object_get(json_object_get(col0, "text"), "runs");
        if (json_is_array(runs) && json_array_size(runs) > 0) {
            json_t *ep = json_object_get(json_array_get(runs, 0), "navigationEndpoint");
            vid = json_string_value(json_object_get(json_object_get(ep, "watchEndpoint"), "videoId"));
        }
    }
    if (!valid_video_id(vid) || list_has_video(out, vid)) return;

    yt_video_t *v = &out->items[out->count];
    memset(v, 0, sizeof *v);
    copy_str(v->video_id, sizeof v->video_id, vid);
    v->age_min = -1;

    if (json_is_array(flex)) {
        if (json_array_size(flex) > 0) {
            json_t *col0 = json_object_get(json_array_get(flex, 0), "musicResponsiveListItemFlexColumnRenderer");
            join_runs(json_object_get(json_object_get(col0, "text"), "runs"), v->title, sizeof v->title);
        }
        if (json_array_size(flex) > 1) {
            json_t *col1 = json_object_get(json_array_get(flex, 1), "musicResponsiveListItemFlexColumnRenderer");
            json_t *runs = json_object_get(json_object_get(col1, "text"), "runs");
            if (json_is_array(runs)) {
                size_t i;
                json_t *run;
                json_array_foreach(runs, i, run) {
                    const char *t = json_string_value(json_object_get(run, "text"));
                    if (!t || !t[0] || strcmp(t, " \xe2\x80\xa2 ") == 0 || strcmp(t, " • ") == 0) continue;
                    if (looks_like_duration(t)) {
                        copy_str(v->duration, sizeof v->duration, t);
                    } else if (!v->channel[0] &&
                               strcmp(t, "Song") != 0 && strcmp(t, "Video") != 0 &&
                               strcmp(t, "Single") != 0 && strcmp(t, "EP") != 0) {
                        copy_str(v->channel, sizeof v->channel, t);
                        json_t *ep = json_object_get(run, "navigationEndpoint");
                        const char *cid = json_string_value(json_object_get(
                            json_object_get(ep, "browseEndpoint"), "browseId"));
                        if (cid && strncmp(cid, "UC", 2) == 0 && strlen(cid) == 24)
                            copy_str(v->channel_id, sizeof v->channel_id, cid);
                    } else if (!v->views[0] && strcmp(t, "Song") != 0 && strcmp(t, "Video") != 0) {
                        copy_str(v->views, sizeof v->views, t);
                    }
                }
            }
        }
    }

    if (!v->duration[0]) {
        json_t *fixed = json_object_get(renderer, "fixedColumns");
        if (json_is_array(fixed) && json_array_size(fixed) > 0) {
            json_t *fc = json_object_get(json_array_get(fixed, 0), "musicResponsiveListItemFixedColumnRenderer");
            char dur[YT_META_MAX];
            join_runs(json_object_get(json_object_get(fc, "text"), "runs"), dur, sizeof dur);
            if (looks_like_duration(dur)) copy_str(v->duration, sizeof v->duration, dur);
        }
    }

    json_t *thumb = json_object_get(renderer, "thumbnail");
    json_t *mtr = json_object_get(thumb, "musicThumbnailRenderer");
    json_t *thumbs = json_object_get(json_object_get(mtr, "thumbnail"), "thumbnails");
    pick_best_thumb(thumbs, v->thumb_url, sizeof v->thumb_url);
    if (!v->thumb_url[0]) {
        snprintf(v->thumb_url, sizeof v->thumb_url, "https://i.ytimg.com/vi/%s/hqdefault.jpg", vid);
    }

    if (v->title[0]) {
        if (!v->views[0]) copy_str(v->views, sizeof v->views, "YouTube Music");
        out->count++;
    }
}

static void extract_two_row_item(json_t *renderer, yt_video_list_t *out) {
    if (!json_is_object(renderer) || out->count >= YT_LIST_MAX) return;
    json_t *ep = json_object_get(renderer, "navigationEndpoint");
    const char *vid = json_string_value(json_object_get(json_object_get(ep, "watchEndpoint"), "videoId"));
    if (!valid_video_id(vid) || list_has_video(out, vid)) return;

    yt_video_t *v = &out->items[out->count];
    memset(v, 0, sizeof *v);
    copy_str(v->video_id, sizeof v->video_id, vid);
    v->age_min = -1;

    join_runs(json_object_get(json_object_get(renderer, "title"), "runs"), v->title, sizeof v->title);
    join_runs(json_object_get(json_object_get(renderer, "subtitle"), "runs"), v->channel, sizeof v->channel);

    json_t *thumb = json_object_get(renderer, "thumbnailRenderer");
    json_t *mtr = json_object_get(thumb, "musicThumbnailRenderer");
    json_t *thumbs = json_object_get(json_object_get(mtr, "thumbnail"), "thumbnails");
    pick_best_thumb(thumbs, v->thumb_url, sizeof v->thumb_url);
    if (!v->thumb_url[0]) {
        snprintf(v->thumb_url, sizeof v->thumb_url, "https://i.ytimg.com/vi/%s/hqdefault.jpg", vid);
    }

    if (v->title[0]) {
        copy_str(v->views, sizeof v->views, "YouTube Music");
        out->count++;
    }
}

static void walk_music_node(json_t *node, yt_video_list_t *out, int depth) {
    if (!node || depth > 24) return;
    if (json_is_array(node)) {
        size_t i;
        json_t *elem;
        json_array_foreach(node, i, elem) {
            walk_music_node(elem, out, depth + 1);
        }
        return;
    }
    if (!json_is_object(node)) return;

    json_t *rli = json_object_get(node, "musicResponsiveListItemRenderer");
    if (rli) {
        extract_responsive_item(rli, out);
        return;
    }
    json_t *tri = json_object_get(node, "musicTwoRowItemRenderer");
    if (tri) {
        extract_two_row_item(tri, out);
        return;
    }
    if (!out->continuation[0]) {
        json_t *ncd = json_object_get(node, "nextContinuationData");
        if (json_is_object(ncd)) {
            const char *tok = json_string_value(json_object_get(ncd, "continuation"));
            if (tok && tok[0]) copy_str(out->continuation, sizeof out->continuation, tok);
        }
    }

    const char *key;
    json_t *val;
    json_object_foreach(node, key, val) {
        if (strcmp(key, "responseContext") == 0 || strcmp(key, "trackingParams") == 0) continue;
        walk_music_node(val, out, depth + 1);
    }
}

int yt_music_parse_browse(const char *json, size_t len, yt_video_list_t *out) {
    if (!json || !len || !out) return -1;
    memset(out, 0, sizeof *out);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    walk_music_node(root, out, 0);
    json_decref(root);
    if (out->continuation[0]) out->continuation_source = YT_PAGE_MUSIC_BROWSE;
    return 0;
}

int yt_music_parse_search(const char *json, size_t len, yt_video_list_t *out) {
    if (!json || !len || !out) return -1;
    memset(out, 0, sizeof *out);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    walk_music_node(root, out, 0);
    json_decref(root);
    if (out->continuation[0]) out->continuation_source = YT_PAGE_MUSIC_SEARCH;
    return 0;
}

int yt_music_parse_audio_format(const char *json, size_t len, yt_format_t *out) {
    if (!json || !len || !out) return -1;
    memset(out, 0, sizeof *out);
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;

    json_t *sd = json_object_get(root, "streamingData");
    int best_score = -1;
    const char *lists[2] = {"adaptiveFormats", "formats"};
    for (int l = 0; l < 2; ++l) {
        json_t *arr = json_object_get(sd, lists[l]);
        if (!json_is_array(arr)) continue;
        size_t i;
        json_t *f;
        json_array_foreach(arr, i, f) {
            const char *url = json_string_value(json_object_get(f, "url"));
            const char *mime = json_string_value(json_object_get(f, "mimeType"));
            int itag = (int)json_integer_value(json_object_get(f, "itag"));
            int bitrate = (int)json_integer_value(json_object_get(f, "bitrate"));
            if (!url || strncmp(url, "https://", 8) != 0 || !mime) continue;

            /* FFmpeg in Tuvia has the AAC decoder + MOV/MP4 demuxer enabled.
             * Prefer AAC audio-only M4A (itag 140/141/139), then muxed MP4. */
            int is_aac_m4a = (strstr(mime, "audio/mp4") != NULL);
            int is_muxed_mp4 = (l == 1 && strstr(mime, "video/mp4") != NULL);
            if (!is_aac_m4a && !is_muxed_mp4) continue;

            int score = 0;
            if (itag == 140) score = 1000000 + bitrate;
            else if (is_aac_m4a) score = 500000 + bitrate;
            else score = 100000 + bitrate;

            if (score > best_score) {
                best_score = score;
                out->itag = itag;
                out->width = (int)json_integer_value(json_object_get(f, "width"));
                out->height = (int)json_integer_value(json_object_get(f, "height"));
                out->fps = (int)json_integer_value(json_object_get(f, "fps"));
                const char *cl = json_string_value(json_object_get(f, "contentLength"));
                out->content_length = cl ? strtoll(cl, NULL, 10) : 0;
                copy_str(out->url, sizeof out->url, url);
            }
        }
    }

    json_decref(root);
    return best_score >= 0 ? 0 : -1;
}

static int ytm_post(const char *endpoint, json_t *payload, volatile int *cancel, http_buf_t *resp) {
    char url[256];
    snprintf(url, sizeof url, YTM_BASE "%s?prettyPrint=false", endpoint);

    json_t *ctx = json_pack("{s:{s:s,s:s,s:s,s:s}}", "client",
        "clientName", YTM_CLIENT_NAME,
        "clientVersion", YTM_CLIENT_VERSION,
        "hl", yt_region_hl(),
        "gl", yt_region_gl());
    json_object_set_new(payload, "context", ctx);
    char *body = json_dumps(payload, JSON_COMPACT);
    json_decref(payload);
    if (!body) return -1;

    const char *const headers[] = {
        "Origin: https://music.youtube.com",
        "Referer: https://music.youtube.com/",
        "X-YouTube-Client-Name: " YTM_CLIENT_NAME_ID,
        "X-YouTube-Client-Version: " YTM_CLIENT_VERSION,
        "User-Agent: " YTM_UA,
        NULL
    };
    long status = 0;
    int rc = http_post(url, "application/json", body, strlen(body), headers, cancel, resp, &status);
    free(body);
    if (rc < 0 || status != 200 || !resp->data || resp->len == 0) {
        vt_log("ytm: POST %s failed (rc=%d http=%ld)", endpoint, rc, status);
        return -1;
    }
    return 0;
}

int yt_music_home(volatile int *cancel, yt_video_list_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    json_t *payload = json_pack("{s:s}", "browseId", "FEmusic_home");
    if (!payload) return -1;
    http_buf_t resp = {0};
    int rc = ytm_post("browse", payload, cancel, &resp);
    if (rc == 0) rc = yt_music_parse_browse(resp.data, resp.len, out);
    http_buf_free(&resp);
    return rc;
}

int yt_music_continue(const char *continuation, volatile int *cancel, yt_video_list_t *out) {
    if (!continuation || !continuation[0] || !out) return -1;
    memset(out, 0, sizeof *out);
    json_t *payload = json_pack("{s:s}", "continuation", continuation);
    if (!payload) return -1;
    http_buf_t resp = {0};
    int rc = ytm_post("browse", payload, cancel, &resp);
    if (rc == 0) rc = yt_music_parse_browse(resp.data, resp.len, out);
    http_buf_free(&resp);
    return rc;
}

int yt_music_search(const char *query, const char *continuation,
                    volatile int *cancel, yt_video_list_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    json_t *payload = NULL;
    if (continuation && continuation[0]) {
        payload = json_pack("{s:s}", "continuation", continuation);
    } else {
        if (!query || !query[0]) return -1;
        /* Params filter for Songs on YouTube Music. */
        payload = json_pack("{s:s,s:s}", "query", query, "params", "EgWKAQIIAWoKEAkQBRAKEAMQBA%3D%3D");
    }
    if (!payload) return -1;
    http_buf_t resp = {0};
    int rc = ytm_post("search", payload, cancel, &resp);
    if (rc == 0) rc = yt_music_parse_search(resp.data, resp.len, out);
    http_buf_free(&resp);
    return rc;
}

int yt_music_resolve_audio(const char *video_id, volatile int *cancel, yt_format_t *out) {
    if (!valid_video_id(video_id) || !out) return -1;
    memset(out, 0, sizeof *out);
    json_t *payload = json_pack(
        "{s:s,s:b,s:b,s:{s:{s:s,s:s,s:i,s:s,s:s,s:s,s:s,s:s}}}",
        "videoId", video_id,
        "contentCheckOk", 1,
        "racyCheckOk", 1,
        "context", "client",
            "clientName", "ANDROID",
            "clientVersion", "21.26.364",
            "androidSdkVersion", 30,
            "userAgent", YTM_ANDROID_UA,
            "osName", "Android",
            "osVersion", "11",
            "hl", yt_region_hl(),
            "gl", yt_region_gl());
    if (!payload) return -1;
    char *body = json_dumps(payload, JSON_COMPACT);
    json_decref(payload);
    if (!body) return -1;

    const char *const headers[] = {
        "X-YouTube-Client-Name: 3",
        "X-YouTube-Client-Version: 21.26.364",
        "User-Agent: " YTM_ANDROID_UA,
        NULL
    };
    http_buf_t resp = {0};
    long status = 0;
    int rc = http_post(YTM_PLAYER_URL "?prettyPrint=false", "application/json",
                       body, strlen(body), headers, cancel, &resp, &status);
    free(body);
    if (rc == 0 && status == 200 && resp.data && resp.len > 0) {
        rc = yt_music_parse_audio_format(resp.data, resp.len, out);
    } else {
        rc = -1;
    }
    http_buf_free(&resp);
    return rc;
}
