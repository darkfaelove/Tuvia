/* ViTube — InnerTube API (YouTube Android client). */
#include "yt/innertube.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#include <jansson.h>

#include "log.h"
#include "net/http.h"
#include "yt/oauth.h"
#include "yt/parse.h"
#include "yt/search.h"
#include "yt/music.h"
#include "yt/region.h"
#include "yt/video_actions.h"
#include "ui/strings.h"

#define IT_BASE "https://youtubei.googleapis.com/youtubei/v1/"
/* The VISIONOS/HLS resolve goes to www.youtube.com instead, with an Origin
 * header — byte-for-byte what yt-dlp does, and that path stays out of the
 * LOGIN_REQUIRED reputation gate far more reliably than the bare googleapis
 * host does (measured 2026-08-28: googleapis flips to LOGIN_REQUIRED under
 * load where this one keeps answering). */
#define IT_WEB_BASE "https://www.youtube.com/youtubei/v1/"
#define IT_CLIENT_NAME "ANDROID"
#define IT_CLIENT_VERSION "21.26.364"
#define IT_CLIENT_NAME_ID "3"
#define IT_UA "com.google.android.youtube/21.26.364 (Linux; U; Android 11) gzip"

/* The TVHTML5 context matches the OAuth token's origin (YouTube on TV) —
 * personalized browse rejects the android context with HTTP 400. */
#define IT_TV_VERSION "7.20250120.19.00"
#define IT_TV_UA "Mozilla/5.0 (ChromiumStylePlatform) Cobalt/Version"
#define IT_LIBRARY_VERSION "7.20250209.19.00"
// Public InnerTube client identifier used by the UWP library requests.
#define IT_LIBRARY_API_KEY "AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8"
#define IT_TRACKING_VERSION "7.20260715.15.00"
#define IT_TRACKING_UA "Mozilla/5.0 (SMART-TV; LINUX; Tizen 5.0) AppleWebKit/537.36 (KHTML, like Gecko) Version/5.0 TV Safari/537.36"

/* VISIONOS is the client that hands out an HLS manifest, which is the only
 * way to 720p that this app can serve on its own: the playlist URIs are
 * already signed (no `n` parameter, so no JavaScript challenge to solve) and
 * the segments are plain MPEG-TS/H.264+AAC. It also needs no player JS at
 * all. Measured 2026-08-28. */
#define IT_VISION_VERSION "1.02"
#define IT_VISION_UA \
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 " \
    "(KHTML, like Gecko) Version/26.0 Safari/605.1.15"

typedef enum {
    IT_CLIENT_ANDROID = 0,
    IT_CLIENT_TV,
    IT_CLIENT_VISIONOS,
    IT_CLIENT_WEB,
    IT_CLIENT_TV_ACCOUNT, IT_CLIENT_TV_HISTORY, IT_CLIENT_TV_TRACKING, IT_CLIENT_TV_PLAYLISTS
} it_client_t;

/* fields filter: trims list responses from ~2 MB to a few hundred KB.
 * ONLY fields that exist on ALL of search/next/browse — a single unknown
 * name makes the API reject the whole request with HTTP 400
 * ("Error expanding 'fields' parameter"). Verified live 2026-08-27. */
#define IT_LIST_FIELDS "contents,continuationContents"

static char g_last_error[96];

/* YouTube answers a player request from an unknown visitor with
 * LOGIN_REQUIRED — even from a residential IP — but every InnerTube response
 * carries a fresh visitorData in its responseContext. Echoing that back as
 * X-Goog-Visitor-Id on the next call is what turns LOGIN_REQUIRED into OK
 * (measured 2026-08-28). One 860-byte rejection per app start is enough to
 * seed it; from then on it rides along on every call. */
static char g_visitor_data[768];
static char g_visitor_header[832];

/* Cheap scan instead of parsing what can be a two-megabyte response: the
 * field sits in responseContext near the top and its value is plain
 * base64url with no escapes to unpick. */
static void harvest_visitor_data(const char *body) {
    if (!body) return;
    static const char VD_KEY[] = "\"visitorData\":\"";
    const char *key = strstr(body, VD_KEY);
    if (!key) return;
    /* sizeof-1 = the literal's length, so this can never drift off by a
     * character the way a hand-counted offset did (it was 16 for a 15-char
     * key, which lopped the first character off every visitor id and got
     * every VISIONOS request answered with LOGIN_REQUIRED). */
    const char *value = key + (sizeof VD_KEY - 1);
    const char *end = strchr(value, '"');
    if (!end || end == value) return;
    size_t len = (size_t)(end - value);
    if (len >= sizeof g_visitor_data) return;
    if (memcmp(g_visitor_data, value, len) == 0 && g_visitor_data[len] == '\0')
        return; /* unchanged */
    memcpy(g_visitor_data, value, len);
    g_visitor_data[len] = '\0';
    snprintf(g_visitor_header, sizeof g_visitor_header,
             "X-Goog-Visitor-Id: %s", g_visitor_data);
    vt_log("api: visitor id acquired (%u chars)", (unsigned)len);
}

const char *yt_last_error(void) {
    return g_last_error;
}

static unsigned out_len(const http_buf_t *buf) {
    return buf ? (unsigned)buf->len : 0u;
}

static int tv_library_client(it_client_t client) {
    return client == IT_CLIENT_TV_HISTORY || client == IT_CLIENT_TV_PLAYLISTS;
}

static int private_tv_client(it_client_t client) {
    return tv_library_client(client) || client == IT_CLIENT_TV_ACCOUNT || client == IT_CLIENT_TV_TRACKING;
}

static const char *tv_client_version(it_client_t client) {
    switch (client) {
    case IT_CLIENT_TV_HISTORY:
    case IT_CLIENT_TV_PLAYLISTS: return IT_LIBRARY_VERSION;
    case IT_CLIENT_TV_TRACKING: return IT_TRACKING_VERSION;
    default: return IT_TV_VERSION;
    }
}

static json_t *client_context(it_client_t client) {
    if (private_tv_client(client))
        return json_pack("{s:{s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:s}}", "client",
            "clientName", "TVHTML5", "clientVersion", tv_client_version(client),
            "hl", yt_region_hl(), "gl", yt_region_gl(), "platform", "TV", "deviceMake", "Samsung",
            "deviceModel", "SmartTV", "osName", "Tizen", "osVersion", "5.0");
    if (client == IT_CLIENT_WEB)
        return json_pack("{s:{s:s,s:s,s:s,s:s}}", "client",
            "clientName", "WEB", "clientVersion", "2.20260206.01.00",
            "hl", yt_region_hl(), "gl", yt_region_gl());
    if (client == IT_CLIENT_VISIONOS)
        /* Field-for-field what yt-dlp sends for this client (userAgent inside
         * the context, timeZone/utcOffsetMinutes present): a bare context is
         * likelier to be waved into LOGIN_REQUIRED when this IP has been busy,
         * a complete one passes. */
        return json_pack("{s:{s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:s,s:i}}",
            "client",
            "clientName", "VISIONOS",
            "clientVersion", IT_VISION_VERSION,
            "deviceMake", "Apple",
            "deviceModel", "RealityDevice17,1",
            "userAgent", IT_VISION_UA,
            "osName", "visionOS",
            "osVersion", "26.5.23O471",
            "hl", yt_region_hl(),
            "gl", yt_region_gl(),
            "timeZone", "UTC",
            "utcOffsetMinutes", 0);
    if (client == IT_CLIENT_TV)
        return json_pack("{s:{s:s,s:s,s:s,s:s}}",
            "client",
            "clientName", "TVHTML5",
            "clientVersion", IT_TV_VERSION,
            "hl", yt_region_hl(),
            "gl", yt_region_gl());
    return json_pack("{s:{s:s,s:s,s:i,s:s,s:s,s:s,s:s,s:s}}",
        "client",
        "clientName", IT_CLIENT_NAME,
        "clientVersion", IT_CLIENT_VERSION,
        "androidSdkVersion", 30,
        "userAgent", IT_UA,
        "osName", "Android",
        "osVersion", "11",
        "hl", yt_region_hl(),
        "gl", yt_region_gl());
}

/* POST an InnerTube endpoint. body_extra is adopted (reference stolen).
 * with_auth attaches the OAuth token — only for personalized endpoints;
 * anonymous endpoints stay anonymous so playback never depends on a
 * possibly-stale token. */
static int it_call(const char *endpoint, const char *fields,
                   json_t *body_extra, int with_auth, it_client_t client,
                   volatile int *cancel, http_buf_t *out) {
    json_t *body = body_extra ? body_extra : json_object();
    json_object_set_new(body, "context", client_context(client));
    char *payload = json_dumps(body, JSON_COMPACT);
    json_decref(body);
    if (!payload) return -1;

    const int private_tv = private_tv_client(client);
    const char *base = client == IT_CLIENT_VISIONOS || client == IT_CLIENT_WEB || private_tv ? IT_WEB_BASE : IT_BASE;
    char url[512];
    if (tv_library_client(client)) {
        snprintf(url, sizeof url, "%s%s?key=" IT_LIBRARY_API_KEY "&prettyPrint=false", base, endpoint);
    } else if (fields && fields[0]) {
        char *escaped = http_escape(fields);
        snprintf(url, sizeof url, "%s%s?prettyPrint=false&fields=%s",
                 base, endpoint, escaped ? escaped : "");
        free(escaped);
    } else {
        snprintf(url, sizeof url, "%s%s?prettyPrint=false", base, endpoint);
    }

    const char *headers[8];
    int n = 0;
    char tv_version_header[64], accept_language[64];
    if (client == IT_CLIENT_TV || private_tv) {
        headers[n++] = client == IT_CLIENT_TV_PLAYLISTS ? "X-Youtube-Client-Name: 85" : "X-Youtube-Client-Name: 7";
        snprintf(tv_version_header, sizeof tv_version_header, "X-Youtube-Client-Version: %s", tv_client_version(client));
        headers[n++] = tv_version_header;
        headers[n++] = private_tv ? "User-Agent: " IT_TRACKING_UA : "User-Agent: " IT_TV_UA;
        if (private_tv) {
            headers[n++] = "Origin: https://www.youtube.com";
            headers[n++] = "Referer: https://www.youtube.com/tv";
        }
        if (tv_library_client(client)) {
            snprintf(accept_language, sizeof accept_language, "Accept-Language: %s", yt_region_hl());
            headers[n++] = accept_language;
        }
    } else if (client == IT_CLIENT_VISIONOS) {
        headers[n++] = "X-Youtube-Client-Name: 101";
        headers[n++] = "X-Youtube-Client-Version: " IT_VISION_VERSION;
        headers[n++] = "User-Agent: " IT_VISION_UA;
        headers[n++] = "Origin: https://www.youtube.com";
        if (g_visitor_header[0]) headers[n++] = g_visitor_header;
    } else if (client == IT_CLIENT_WEB) {
        headers[n++] = "X-Youtube-Client-Name: 1";
        headers[n++] = "X-Youtube-Client-Version: 2.20260206.01.00";
        headers[n++] = "Origin: https://www.youtube.com";
        if (g_visitor_header[0]) headers[n++] = g_visitor_header;
    } else {
        headers[n++] = "X-Youtube-Client-Name: " IT_CLIENT_NAME_ID;
        headers[n++] = "X-Youtube-Client-Version: " IT_CLIENT_VERSION;
    }
    const char *auth = NULL;
    if (with_auth && (private_tv || yt_oauth_logged_in())) {
        auth = yt_oauth_authorization(cancel);
        /* Still signed in but no usable token: the refresh failed (or was
         * cancelled). Sending the personalised request anonymously instead
         * answered with an empty shell that the caller then presented as
         * "no subscriptions" under a signed-in top bar; a network error is
         * what happened, so report that. */
        if (!auth && (private_tv || yt_oauth_logged_in())) {
            vt_log("api %s: no access token, not sending anonymously",
                   endpoint);
            snprintf(g_last_error, sizeof g_last_error, "%s",
                     vt_str(S_ERR_AUTH_REFRESH));
            free(payload);
            return -1;
        }
    }
    if (auth) headers[n++] = auth;
    headers[n] = NULL;

    long status = 0;
    int ret = http_post(url, "application/json", payload, strlen(payload),
                        headers, cancel, out, &status);
    free(payload);
    if (ret < 0) {
        vt_log("api %s: transport error %d", endpoint, ret);
        snprintf(g_last_error, sizeof g_last_error, vt_str(S_ERR_TRANSPORT),
                 ret);
        return ret;
    }
    if (status != 200) {
        char head[241] = {0};
        if (out && out->data) {
            snprintf(head, sizeof head, "%s", out->data);
            for (char *c = head; *c; c++)
                if (*c == '\n' || *c == '\r') *c = ' ';
        }
        vt_log("api %s: HTTP %ld %s", endpoint, status, private_tv ? "" : head);
        snprintf(g_last_error, sizeof g_last_error, vt_str(S_ERR_HTTP), status);
        return -1;
    }
    vt_log("api %s: HTTP 200, %u bytes", endpoint,
           out ? (unsigned)out->len : 0u);
    if (out) harvest_visitor_data(out->data);
    g_last_error[0] = '\0';
    return 0;
}

static int it_list_call(const char *endpoint, json_t *body, int with_auth,
                        it_client_t client, volatile int *cancel,
                        yt_video_list_t *out) {
    http_buf_t buf = {0};
    // Continuations can carry rows in action arrays instead of contents.
    const char *fields = json_object_get(body, "continuation") ? NULL : IT_LIST_FIELDS;
    int ret = it_call(endpoint, fields, body, with_auth, client,
                      cancel, &buf);
    if (ret == 0) {
        int count = yt_parse_video_list(buf.data, buf.len, out);
        vt_log("parse %s: %d videos, continuation=%d", endpoint, count,
               out->continuation[0] != '\0');
        if (count == 0)
            snprintf(g_last_error, sizeof g_last_error,
                     vt_str(S_ERR_EMPTY_RESPONSE), (unsigned)buf.len);
        ret = count >= 0 ? 0 : -1;
    }
    http_buf_free(&buf);
    return ret;
}

static int browse_video_list(json_t *body, yt_page_source_t source, volatile int *cancel,
                             yt_video_list_t *out) {
    const int auth = source == YT_PAGE_BROWSE_TV_AUTH || source == YT_PAGE_BROWSE_ANDROID_AUTH;
    it_client_t client = IT_CLIENT_TV;
    if (source == YT_PAGE_BROWSE_ANDROID_AUTH) client = IT_CLIENT_ANDROID;
    if (source == YT_PAGE_BROWSE_VISIONOS) client = IT_CLIENT_VISIONOS;
    int ret = it_list_call("browse", body, auth, client, cancel, out);
    if (!ret) out->continuation_source = source;
    return ret;
}

int yt_search(const char *query, volatile int *cancel, yt_video_list_t *out,
              yt_channel_list_t *out_channels) {
    /* Not it_list_call(): the search response carries channel results next to
     * the videos and both are pulled out of one parsed tree. IT_LIST_FIELDS
     * keeps them — every channel item lives under
     * contents.sectionListRenderer.contents[...] (verified live 2026-08-28).
     * It does strip frameworkUpdates, i.e. the live subscribed flag; that is
     * intentional. This call is anonymous, so the flag would read false for
     * every channel anyway, and asking for frameworkUpdates in the shared
     * fields filter inflates /next by ~1.5 MB. Whether the user subscribes to
     * a result is answered from the FEchannels list instead. */
    http_buf_t buf = {0};
    int ret = it_call("search", IT_LIST_FIELDS,
                      json_pack("{s:s}", "query", query), 0,
                      IT_CLIENT_ANDROID, cancel, &buf);
    if (ret == 0) {
        int count = yt_parse_search(buf.data, buf.len, out, out_channels);
        out->continuation_source = YT_PAGE_SEARCH;
        int channels = out_channels ? out_channels->count : 0;
        vt_log("parse search: %d videos, %d channels, continuation=%d", count,
               channels, out->continuation[0] != '\0');
        if (count == 0 && channels == 0)
            snprintf(g_last_error, sizeof g_last_error,
                     vt_str(S_ERR_EMPTY_RESPONSE), (unsigned)buf.len);
        ret = count >= 0 ? 0 : -1;
    }
    http_buf_free(&buf);
    return ret;
}

int yt_search_results(const char *query, int filter, const char *continuation,
                      volatile int *cancel, yt_search_page_t *out) {
    static const char *params[YT_SEARCH_FILTER_COUNT] = {
        "", "EgIQAQ==", "EgIQCQ==", "EgIQAw==", "EgIQAg==", ""
    };
    memset(out, 0, sizeof *out);
    if (filter < 0 || filter >= YT_SEARCH_FILTER_COUNT || !query || !query[0]) return -1;
    if (filter == YT_SEARCH_MUSIC) {
        return yt_music_search(query, continuation, cancel, &out->videos);
    }
    json_t *body = continuation && *continuation ? json_pack("{s:s}", "continuation", continuation) :
        json_pack("{s:s}", "query", query);
    if (!body) return -1;
    if ((!continuation || !*continuation) && params[filter][0])
        json_object_set_new(body, "params", json_string(params[filter]));
    http_buf_t buf = {0};
    int ret = it_call("search", NULL, body, 0, IT_CLIENT_WEB, cancel, &buf);
    if (!ret) {
        int count = yt_parse_search_results(buf.data, buf.len, out);
        vt_log("typed search filter=%d: %d cards, %d channels, continuation=%d", filter,
            out->videos.count, out->channel_count, out->videos.continuation[0] != 0);
        ret = count < 0 ? -1 : 0;
    }
    http_buf_free(&buf);
    return ret;
}

int yt_live_feed(const char *continuation, volatile int *cancel, yt_video_list_t *out) {
    memset(out, 0, sizeof *out);
    json_t *body = continuation && *continuation ? json_pack("{s:s}", "continuation", continuation) :
        json_pack("{s:s,s:s}", "query", "live", "params", "EgQQAUAB"); /* video + live-now */
    if (!body) return -1;
    http_buf_t buf = {0};
    int ret = it_call("search", NULL, body, 0, IT_CLIENT_WEB, cancel, &buf);
    yt_search_page_t *page = !ret ? calloc(1, sizeof *page) : NULL;
    if (!ret && !page) ret = -1;
    if (!ret) {
        ret = yt_parse_search_results(buf.data, buf.len, page) < 0 ? -1 : 0;
        if (!ret) {
            *out = page->videos;
            yt_filter_live_videos(out);
            out->continuation_source = YT_PAGE_SEARCH_LIVE;
        }
    }
    free(page);
    http_buf_free(&buf);
    return ret;
}

int yt_continue(const char *continuation, volatile int *cancel,
                yt_video_list_t *out) {
    return yt_video_page_continue(continuation, YT_PAGE_SEARCH, cancel, out);
}

int yt_video_page_continue(const char *token, yt_page_source_t source,
                           volatile int *cancel, yt_video_list_t *out) {
    if (source == YT_PAGE_HISTORY) return token && *token ? yt_watch_history(token, cancel, out) : -1;
    if (source == YT_PAGE_SEARCH_LIVE) return token && *token ? yt_live_feed(token, cancel, out) : -1;
    if (source == YT_PAGE_MUSIC_BROWSE) return token && *token ? yt_music_continue(token, cancel, out) : -1;
    if (source == YT_PAGE_MUSIC_SEARCH) return token && *token ? yt_music_search(NULL, token, cancel, out) : -1;
    if (!token || !*token || source < YT_PAGE_SEARCH || source > YT_PAGE_BROWSE_VISIONOS) return -1;
    json_t *body = json_pack("{s:s}", "continuation", token);
    if (source != YT_PAGE_SEARCH) return browse_video_list(body, source, cancel, out);
    int ret = it_list_call("search", body, 0, IT_CLIENT_ANDROID, cancel, out);
    if (!ret) out->continuation_source = source;
    return ret;
}

int yt_related(const char *video_id, volatile int *cancel,
               yt_video_list_t *out) {
    return it_list_call("next", json_pack("{s:s}", "videoId", video_id), 0,
                        IT_CLIENT_ANDROID, cancel, out);
}

int yt_home_feed(volatile int *cancel, yt_video_list_t *out) {
    /* Two different feeds behind one call.
     *
     * Signed in, the TV client with the OAuth token returns the account's own
     * recommendations. Signed out it returns nothing usable: an anonymous
     * TVHTML5 browse answers with a ~2 KB shell holding a search bar and no
     * videos, and the android client answers with the consent/onboarding flow
     * instead of a feed — measured 2026-08-30, identical for gl=DE and gl=US
     * and unaffected by the usual consent cookies.
     *
     * VISIONOS is the one client that serves a real anonymous feed: ~75
     * videos as compactVideoRenderer, which the parser already handles. It
     * works for the same reason the HLS resolve does — www.youtube.com with
     * an Origin header and the harvested visitor id, rather than the bare
     * googleapis host that flips to LOGIN_REQUIRED. Its continuation uses
     * the same client and visitor context as the initial feed.
     *
     * The anonymous call doubles as the fallback for a signed-in session
     * whose TV browse comes back empty, which is what a revoked or
     * reputation-gated token looks like from here. */
    if (yt_oauth_logged_in()) {
        int ret = browse_video_list(json_pack("{s:s}", "browseId", "FEwhat_to_watch"),
                                    YT_PAGE_BROWSE_TV_AUTH, cancel, out);
        if (ret == 0 && out->count > 0) return 0;
        if (cancel && *cancel) return ret;
        vt_log("home: tv feed empty (ret=%d), retrying anonymously", ret);
    }
    return browse_video_list(json_pack("{s:s}", "browseId", "FEwhat_to_watch"),
                             YT_PAGE_BROWSE_VISIONOS, cancel, out);
}

int yt_subscriptions_feed(volatile int *cancel, yt_video_list_t *out) {
    if (!yt_oauth_logged_in()) return -2;
    /* The TV context matches the OAuth token; the android context is kept
     * as a fallback in case the TV path regresses. */
    int ret = browse_video_list(json_pack("{s:s}", "browseId", "FEsubscriptions"),
                                YT_PAGE_BROWSE_TV_AUTH, cancel, out);
    /* Sorted explicitly: the stable sort is a no-op when YouTube already
     * returns the feed newest-first, and a real fix when the TV surface
     * groups it by channel or by shelf instead. */
    if (ret == 0 && out->count > 0) {
        yt_sort_newest_first(out);
        return 0;
    }
    vt_log("subs via tv client failed, trying android");
    ret = browse_video_list(json_pack("{s:s}", "browseId", "FEsubscriptions"),
                            YT_PAGE_BROWSE_ANDROID_AUTH, cancel, out);
    if (ret == 0) yt_sort_newest_first(out);
    return ret;
}

int yt_channel_list(volatile int *cancel, yt_channel_list_t *out) {
    if (!yt_oauth_logged_in()) return -2;
    http_buf_t buf = {0};
    int ret = it_call("browse", IT_LIST_FIELDS,
                      json_pack("{s:s}", "browseId", "FEchannels"), 1,
                      IT_CLIENT_TV, cancel, &buf);
    if (ret == 0) {
        int count = yt_parse_channel_list(buf.data, buf.len, out);
        /* Avatar count included so a blank-square report can be told apart
         * without a rebuild: "N channels, 0 with avatar" means extraction
         * broke, "N with avatar" plus blank squares means fetch or decode. */
        int with_avatar = 0;
        for (int i = 0; i < count; i++)
            if (out->items[i].avatar_url[0]) with_avatar++;
        vt_log("parse FEchannels: %d channels, %d with avatar", count,
               with_avatar);
        if (count == 0)
            snprintf(g_last_error, sizeof g_last_error,
                     vt_str(S_ERR_EMPTY_RESPONSE), (unsigned)buf.len);
        ret = count >= 0 ? 0 : -1;
    }
    http_buf_free(&buf);
    return ret;
}

int yt_channel_list_continue(const char *token, volatile int *cancel, yt_channel_list_t *out) {
    if (!yt_oauth_logged_in()) return -2;
    http_buf_t buf = {0};
    int ret = it_call("browse", IT_LIST_FIELDS, json_pack("{s:s}", "continuation", token),
        1, IT_CLIENT_TV, cancel, &buf);
    if (!ret) ret = yt_parse_channel_list(buf.data, buf.len, out) >= 0 ? 0 : -1;
    http_buf_free(&buf);
    return ret;
}

int yt_shorts_feed(const char *sequence, volatile int *cancel, yt_video_list_t *out) {
    /* Same seedless/sequence requests as the supplied UWP implementation.
     * Keep OAuth/body/header client identities aligned, then anonymous WEB. */
    memset(out, 0, sizeof *out);
    for (int seed = 0; seed < 2 && !(cancel && *cancel); ++seed) {
        int continuing = !seed && sequence && *sequence;
        for (int attempt = yt_oauth_logged_in() ? 0 : 1; attempt < 3 && !(cancel && *cancel); ++attempt) {
            http_buf_t buf = {0};
            json_t *body = continuing ? json_pack("{s:s}", "sequenceParams", sequence) :
                json_pack("{s:s,s:s,s:b}", "inputType", "REEL_WATCH_INPUT_TYPE_SEEDLESS",
                    "params", attempt == 2 ? "CA8=" : "CA8%3D", "disablePlayerResponse", 1);
            int ret = it_call(continuing ? "reel/reel_watch_sequence" : "reel/reel_item_watch",
                NULL, body, attempt == 0, attempt == 0 ? IT_CLIENT_TV : IT_CLIENT_WEB, cancel, &buf);
            if (!ret) ret = yt_parse_shorts(buf.data, buf.len, out);
            http_buf_free(&buf);
            if (ret > 0) return 0;
        }
        if (!sequence || !*sequence) break;
    }
    if (!(cancel && *cancel)) snprintf(g_last_error, sizeof g_last_error, "%s", vt_str(S_ERR_SHORTS_SEQUENCE));
    return -1;
}

int yt_channel_videos(const char *channel_id, volatile int *cancel,
                      yt_video_list_t *out, char *channel_title,
                      size_t channel_title_cap) {
    /* Browse the channel's *uploads playlist* ("UU" + the channel id's
     * suffix), not the channel itself. browseId=UC... returns the curated
     * channel home surface — featured playlists, "Beliebte Videos" (ordered
     * by view count), Shorts, past live streams — in editorial order, and
     * TVHTML5 ignores the Videos-tab "params" entirely (verified live
     * 2026-08-28: byte-for-byte the same 12-shelf response with and without
     * them). Collecting tiles in document order therefore produced the mix of
     * old and new the user reported, and the YT_LIST_MAX cap was reached
     * before the uploads shelf was ever visited. The uploads playlist is
     * strictly newest-first. */
    if (strncmp(channel_id, "UC", 2) != 0) return -1;
    char browse_id[YT_CHANNEL_ID_LEN + 4];
    snprintf(browse_id, sizeof browse_id, "VLUU%s", channel_id + 2);
    http_buf_t buf = {0};
    json_t *body = json_pack("{s:s}", "browseId", browse_id);
    int ret = it_call("browse", IT_LIST_FIELDS, body, 0, IT_CLIENT_TV, cancel,
                      &buf);
    if (ret == 0) {
        /* A playlist surface carries no channel header, so channel_title
         * stays empty and list_screen.c keeps the name it already has from
         * the subscriptions list. */
        int count = yt_parse_channel_page(buf.data, buf.len, out,
                                          channel_title, channel_title_cap);
        out->continuation_source = YT_PAGE_BROWSE_TV;
        yt_sort_newest_first(out);
        vt_log("parse channel uploads: %d videos", count);
        ret = count >= 0 ? 0 : -1;
    }
    http_buf_free(&buf);
    return ret;
}

int yt_watch_history(const char *continuation, volatile int *cancel, yt_video_list_t *out) {
    if (!yt_oauth_logged_in()) return -2;
    json_t *body = continuation ? json_pack("{s:s}", "continuation", continuation) :
                                  json_pack("{s:s}", "browseId", "FEhistory");
    if (!body) return -1;
    http_buf_t buf = {0};
    int ret = it_call("browse", NULL, body, 1, IT_CLIENT_TV_HISTORY, cancel, &buf);
    if (!ret) {
        const int count = yt_parse_watch_history(buf.data, buf.len, out);
        if (count < 0) {
            snprintf(g_last_error, sizeof g_last_error, "%s", vt_str(S_ERR_HISTORY_PAGE));
            ret = -1;
        } else {
            out->continuation_source = YT_PAGE_HISTORY;
            vt_log("YouTube history: %d entries, continuation=%d", count, out->continuation[0] != 0);
        }
    }
    http_buf_free(&buf);
    return ret;
}

int yt_watch_history_preview(int limit, volatile int *cancel, yt_video_list_t *out) {
    if (limit <= 0 || limit > YT_LIST_MAX) return -1;
    yt_video_list_t page;
    int ret = yt_watch_history(NULL, cancel, &page);
    if (ret) return ret;

    memset(out, 0, sizeof *out);
    out->continuation_source = YT_PAGE_HISTORY;
    for (int pages = 1; ; ++pages) {
        for (int i = 0; i < page.count && out->count < limit; ++i) {
            int index = 0;
            while (index < out->count && strcmp(out->items[index].video_id, page.items[i].video_id)) ++index;
            if (index == out->count) out->items[out->count++] = page.items[i];
        }
        if (out->count == limit || !page.continuation[0] || pages == 4 || (cancel && *cancel)) return 0;
        if (!strcmp(out->continuation, page.continuation)) return 0;
        strcpy(out->continuation, page.continuation);
        ret = yt_watch_history(out->continuation, cancel, &page);
        if (ret) return out->count ? 0 : ret;
    }
}

struct signature_scan { char tail[48]; size_t count; int timestamp; };

static size_t scan_signature(const void *data, size_t size, void *opaque) {
    struct signature_scan *scan = opaque;
    const char *bytes = data;
    for (size_t i = 0; i < size; ++i) {
        char c = bytes[i];
        if (scan->count == sizeof scan->tail - 1) {
            memmove(scan->tail, scan->tail + 24, scan->count - 24);
            scan->count -= 24;
        }
        scan->tail[scan->count++] = c;
        scan->tail[scan->count] = 0;
        if (isdigit((unsigned char)c)) continue;
        const char *key = strstr(scan->tail, "signatureTimestamp");
        if (!key) continue;
        key += sizeof "signatureTimestamp" - 1;
        if (*key == '"' || *key == '\'') ++key;
        if (*key != ':' && *key != '=') continue;
        char *end;
        long value = strtol(key + 1, &end, 10);
        if (value > 0 && value <= 999999 && end == scan->tail + scan->count - 1) {
            scan->timestamp = (int)value;
            return 0; // Stop downloading the player script once the timestamp is available.
        }
    }
    return size;
}

static int watch_signature_timestamp(volatile int *cancel) {
    const char *headers[] = {"User-Agent: " IT_TRACKING_UA, NULL};
    http_buf_t page = {0};
    long status = 0;
    char url[256] = {};
    if (!http_get("https://www.youtube.com/tv", headers, cancel, &page, &status) && status == 200 && page.data) {
        for (const char *p = page.data; (p = strstr(p, "/s/player/")); ++p) {
            size_t n = strspn(p, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_.-");
            if (n < 16 || n > 210 || memcmp(p + n - 3, ".js", 3) || !strstr(p, ".vflset/")) continue;
            snprintf(url, sizeof url, "https://www.youtube.com%.*s", (int)n, p);
            break;
        }
    }
    http_buf_free(&page);
    if (!url[0]) return 0;
    struct signature_scan scan = {0};
    http_get_stream(url, headers, cancel, scan_signature, &scan, &status);
    return status == 200 ? scan.timestamp : 0;
}

static int send_watch_ping(const char *base, const char *path,
                           const char *common, const char *auth, volatile int *cancel) {
    if (!base[0] || (cancel && *cancel)) return -1;
    const char *host = "https://s.youtube.com";
    const size_t host_len = strlen(host), path_len = strlen(path);
    if (strncmp(base, host, host_len) || strncmp(base + host_len, path, path_len)) return -1;
    char url[YT_URL_MAX];
    int len = snprintf(url, sizeof url, "%s&%s", base, common);
    if (len < 0 || (size_t)len >= sizeof url) return -1;
    const char *headers[] = {auth, "User-Agent: " IT_TRACKING_UA, NULL};
    long status = 0;
    int ret = http_get(url, headers, cancel, NULL, &status);
    return !ret && status >= 200 && status < 300 ? 0 : -1;
}

int yt_report_watch(const char *id, uint64_t session, uint64_t start, uint64_t end, uint64_t duration, volatile int *cancel) {
    static int timestamp;
    static uint64_t tracked_session;
    static char playback_url[YT_URL_MAX], watchtime_url[YT_URL_MAX], nonce[17];
    static int registered;
    if (!yt_video_id_valid(id) || end <= start || !yt_oauth_logged_in()) return -1;
    if (tracked_session != session) {
        tracked_session = session;
        playback_url[0] = watchtime_url[0] = 0;
        registered = 0;
        snprintf(nonce, sizeof nonce, "%08x%08x", (unsigned)time(NULL), (unsigned)session);
    }
    json_t *root = NULL, *tracking = NULL;
    for (int attempt = 0; !watchtime_url[0] && attempt < 2 && !(cancel && *cancel); ++attempt) {
        if (!timestamp || attempt) timestamp = watch_signature_timestamp(cancel);
        if (!timestamp) return -1;
        json_t *body = json_pack("{s:s,s:{s:{s:i,s:s}}}", "videoId", id, "playbackContext",
            "contentPlaybackContext", "signatureTimestamp", timestamp, "html5Preference", "HTML5_PREF_WANTS");
        if (!body) return -1;
        http_buf_t buf = {0};
        int ret = it_call("player", "playbackTracking,playabilityStatus", body, 1, IT_CLIENT_TV_TRACKING, cancel, &buf);
        root = !ret ? json_loadb(buf.data, buf.len, 0, NULL) : NULL;
        http_buf_free(&buf);
        tracking = json_object_get(root, "playbackTracking");
        if (tracking) {
            const char *playback = json_string_value(json_object_get(json_object_get(tracking, "videostatsPlaybackUrl"), "baseUrl"));
            const char *watchtime = json_string_value(json_object_get(json_object_get(tracking, "videostatsWatchtimeUrl"), "baseUrl"));
            if (playback && strlen(playback) < sizeof playback_url) strcpy(playback_url, playback);
            if (watchtime && strlen(watchtime) < sizeof watchtime_url) strcpy(watchtime_url, watchtime);
            break;
        }
        const char *reason = json_string_value(json_object_get(json_object_get(root, "playabilityStatus"), "reason"));
        const int stale = reason && strstr(reason, "reload");
        json_decref(root);
        root = NULL;
        if (!stale) break;
    }
    const char *auth = watchtime_url[0] && !(cancel && *cancel) ? yt_oauth_authorization(cancel) : NULL;
    int ret = -1;
    if (auth) {
        char common[384], ping[512];
        snprintf(common, sizeof common, "cpn=%s&ver=2&state=playing&c=TVHTML5&cver=" IT_TRACKING_VERSION
            "&cplayer=UNIPLAYER&cmodel=SmartTV&cos=Tizen&cosver=5.0&cplatform=TV&cmt=%.3f&hl=%s&cr=%s",
            nonce, end / 1000.0, yt_region_hl(), yt_region_gl());
        if (!registered) registered = !send_watch_ping(playback_url, "/api/stats/playback?", common, auth, cancel);
        snprintf(ping, sizeof ping, "%s&st=%.3f&et=%.3f&rt=%.3f&len=%.3f", common,
            start / 1000.0, end / 1000.0, (end - start) / 1000.0, duration / 1000.0);
        ret = send_watch_ping(watchtime_url, "/api/stats/watchtime?", ping, auth, cancel);
    }
    json_decref(root);
    return ret;
}

int yt_account_profile(volatile int *cancel, yt_account_profile_t *out) {
    if (!yt_oauth_logged_in()) return -2;
    json_t *body = json_pack("{s:{s:b,s:b,s:b,s:b}}", "accountReadMask",
        "returnOwner", 1, "returnBrandAccounts", 1, "returnPersonaAccounts", 1, "returnFamilyChildAccounts", 1);
    if (!body) return -1;
    http_buf_t buf = {0};
    int ret = it_call("account/accounts_list", NULL, body, 1, IT_CLIENT_TV_ACCOUNT, cancel, &buf);
    if (!ret) ret = yt_parse_account_profile(buf.data, buf.len, out);
    http_buf_free(&buf);
    if (!ret && out->handle[0] && !out->channel_id[0] && !(cancel && *cancel)) {
        char url[sizeof("https://www.youtube.com/") + YT_CHANNEL_MAX];
        snprintf(url, sizeof url, "https://www.youtube.com/%s%s", out->handle[0] == '@' ? "" : "@", out->handle);
        json_t *resolve = json_pack("{s:s}", "url", url);
        if (!resolve) return 0;
        http_buf_t reply = {0};
        int status = it_call("navigation/resolve_url", NULL, resolve, 0, IT_CLIENT_WEB, cancel, &reply);
        json_t *root = !status ? json_loadb(reply.data, reply.len, 0, NULL) : NULL;
        const char *target = json_string_value(json_object_get(
            json_object_get(json_object_get(root, "endpoint"), "browseEndpoint"), "browseId"));
        if (target && !strncmp(target, "UC", 2) && strlen(target) == sizeof out->channel_id - 1)
            memcpy(out->channel_id, target, sizeof out->channel_id);
        if (root) json_decref(root);
        http_buf_free(&reply);
    }
    return ret;
}

int yt_saved_playlists(const char *token, volatile int *cancel,
                       yt_video_list_t *cursor, yt_channel_page_t *page) {
    if (!yt_oauth_logged_in()) return -1;
    const int more = token && *token;
    json_t *body = more ? json_pack("{s:s}", "continuation", token) :
        json_pack("{s:s}", "browseId", "FEplaylist_aggregation");
    if (!body) return -1;
    http_buf_t buf = {0};
    int ret = it_call("browse", NULL, body, 1, IT_CLIENT_TV_PLAYLISTS, cancel, &buf);
    if (!ret) ret = yt_parse_saved_playlists(buf.data, buf.len, more, cursor, page);
    http_buf_free(&buf);
    return ret;
}

int yt_saved_playlist(const char *id, int continuation, volatile int *cancel,
                      yt_video_list_t *videos, yt_channel_page_t *page) {
    if (!id || !*id || !yt_oauth_logged_in()) return -1;
    char browse_id[YT_PLAYLIST_ID_MAX + 2];
    snprintf(browse_id, sizeof browse_id, "VL%s", id);
    json_t *body = continuation ? json_pack("{s:s}", "continuation", id) :
        json_pack("{s:s}", "browseId", browse_id);
    if (!body) return -1;
    http_buf_t buf = {0};
    int ret = it_call("browse", NULL, body, 1, IT_CLIENT_TV_PLAYLISTS, cancel, &buf);
    if (!ret) ret = yt_parse_channel_tab(buf.data, buf.len, YT_CHANNEL_PLAYLIST, continuation, videos, page);
    http_buf_free(&buf);
    return ret;
}

int yt_browse_channel(const char *id, const char *tab_params, int tab, int continuation, volatile int *cancel,
                      yt_video_list_t *videos, yt_channel_page_t *page) {
    static const char *params[] = {
        "EgZ2aWRlb3PyBgQKAjoA", "EgZzaG9ydHPyBgUKA5oBAA==",
        "EglwbGF5bGlzdHPyBgoKCEIGCgIQaCIA", "EgVwb3N0c_IGBAoCSgA%3D"
    };
    if (!id || !id[0] || tab < YT_CHANNEL_VIDEOS || tab > YT_CHANNEL_PLAYLIST) return -1;
    json_t *body;
    if (continuation) body = json_pack("{s:s}", "continuation", id);
    else if (tab == YT_CHANNEL_PLAYLIST) {
        char browse_id[YT_PLAYLIST_ID_MAX + 2];
        snprintf(browse_id, sizeof browse_id, "VL%s", id);
        body = json_pack("{s:s}", "browseId", browse_id);
    } else if (tab == YT_CHANNEL_INFO) body = json_pack("{s:s}", "browseId", id);
    else body = json_pack("{s:s,s:s}", "browseId", id, "params",
        tab_params && tab_params[0] ? tab_params : params[tab]);
    if (!body) return -1;
    http_buf_t buf = {0};
    int ret = it_call("browse", NULL, body, 0, IT_CLIENT_WEB, cancel, &buf);
    const int parsed = ret == 0;
    if (!ret) ret = yt_parse_channel_tab(buf.data, buf.len, tab, continuation, videos, page);
    http_buf_free(&buf);
    if (!continuation && tab == YT_CHANNEL_PLAYLISTS && ret < 0 && !(cancel && *cancel)) {
        const char *current = tab_params && *tab_params ? tab_params : params[tab];
        const char *advertised = parsed ? page->profile.params[tab] : "";
        const char *alternate = *advertised && strcmp(current, advertised) ? advertised :
            strcmp(current, params[tab]) ? params[tab] : "EglwbGF5bGlzdHPyBgQKAjoA";
        body = json_pack("{s:s,s:s}", "browseId", id, "params", alternate);
        if (!body) return -1;
        ret = it_call("browse", NULL, body, 0, IT_CLIENT_WEB, cancel, &buf);
        if (!ret) {
            ret = yt_parse_channel_tab(buf.data, buf.len, tab, 0, videos, page);
            if (ret < 0) snprintf(g_last_error, sizeof g_last_error, "%s", vt_str(S_ERR_PLAYLISTS_TAB));
        }
        http_buf_free(&buf);
    }
    if (!continuation && tab == YT_CHANNEL_VIDEOS && (ret < 0 || !page->profile.title[0]) &&
        !(cancel && *cancel))
        ret = yt_channel_videos(id, cancel, videos, NULL, 0);
    return ret;
}

int yt_subscription_state_get(const char *channel_id, volatile int *cancel) {
    return yt_subscription_details_get(channel_id, cancel, NULL);
}

int yt_subscription_details_get(const char *channel_id, volatile int *cancel, int *notification) {
    if (notification) *notification = YT_NOTIFY_UNKNOWN;
    if (!channel_id || strncmp(channel_id, "UC", 2) || strlen(channel_id) != YT_CHANNEL_ID_LEN - 1 ||
        !yt_oauth_logged_in()) return YT_SUBSCRIPTION_UNKNOWN;
    http_buf_t buf = {0};
    int ret = it_call("browse", NULL, json_pack("{s:s}", "browseId", channel_id),
                      1, IT_CLIENT_TV, cancel, &buf);
    int state = ret == 0 ? yt_parse_subscription_details(buf.data, buf.len, channel_id, notification) : YT_SUBSCRIPTION_UNKNOWN;
    http_buf_free(&buf);
    if (state != YT_SUBSCRIPTION_UNKNOWN) return state;

    // FEchannels remains available when the channel header omits its button.
    char token[YT_CONTINUATION_MAX] = "", next[YT_CONTINUATION_MAX];
    for (int page = 0; page < 64 && !(cancel && *cancel); ++page) {
        json_t *body = token[0] ? json_pack("{s:s}", "continuation", token) :
            json_pack("{s:s}", "browseId", "FEchannels");
        if (!body) break;
        ret = it_call("browse", NULL, body, 1, IT_CLIENT_TV, cancel, &buf);
        int found = ret == 0 ? yt_parse_subscription_page(buf.data, buf.len, channel_id, next) : -1;
        http_buf_free(&buf);
        if (found < 0) break;
        if (found) return YT_SUBSCRIPTION_ACTIVE;
        if (!next[0]) return YT_SUBSCRIPTION_INACTIVE;
        if (!strcmp(next, token)) break;
        snprintf(token, sizeof token, "%s", next);
    }
    return YT_SUBSCRIPTION_UNKNOWN;
}

/* {"actions":[{"updateSubscribeButtonAction":{"subscribed":true,
 *              "channelId":"UC..."}}], ...} — the new state as YouTube sees
 * it. Returns 1/0, or -1 when the reply carried no such action. A reply
 * without it is NOT a failure: both reference clients ignore this body
 * entirely and treat HTTP 200 as the success signal. */
static int subscribe_echoed_state(const char *json, size_t len) {
    if (!json || !len) return -1;
    json_error_t err;
    json_t *root = json_loadb(json, len, 0, &err);
    if (!root) return -1;
    int state = -1;
    json_t *actions = json_object_get(root, "actions");
    size_t i;
    json_t *action;
    json_array_foreach(actions, i, action) {
        json_t *upd = json_object_get(action, "updateSubscribeButtonAction");
        if (upd) {
            state = json_is_true(json_object_get(upd, "subscribed")) ? 1 : 0;
            break;
        }
    }
    json_decref(root);
    return state;
}

/* Write to the account: subscribe to / unsubscribe from one channel.
 *
 * InnerTube accepts the plain OAuth Bearer token this app already holds for
 * these endpoints — no browser cookies and no SAPISIDHASH signature.
 * Verified against two independent clients built on the same "YouTube on TV"
 * device flow: SmartTube/MediaServiceCore ships the byte-identical client id
 * and secret from oauth.c and its captured request is Bearer + a TVHTML5
 * context + {"channelIds":[...]}; YouTube.js sets "Authorization: Bearer"
 * for every InnerTube request and offers SAPISIDHASH only as the cookie
 * alternative.
 *
 * The TV context is mandatory, not a preference — the android context has no
 * valid session for this token (see the note at the top of this file).
 *
 * "params" carries notification defaults and is channel-independent: these
 * two constants decode to six protobuf flag bytes with no channel id inside,
 * and YouTube.js sends exactly them for every channel. */
int yt_subscribe(const char *channel_id, int subscribe, volatile int *cancel) {
    if (!yt_oauth_logged_in()) return -2;
    if (strncmp(channel_id, "UC", 2) != 0) return -1;
    json_t *body = json_pack("{s:[s],s:s}",
                             "channelIds", channel_id,
                             "params", subscribe ? "EgIIAhgA" : "CgIIAhgA");
    http_buf_t buf = {0};
    /* fields=NULL: IT_LIST_FIELDS names contents/continuationContents, and a
     * fields name that does not exist on the response makes YouTube reject
     * the whole request with HTTP 400. */
    int ret = it_call(subscribe ? "subscription/subscribe"
                                : "subscription/unsubscribe",
                      NULL, body, 1, IT_CLIENT_TV, cancel, &buf);
    if (ret == 0)
        vt_log("subscribe %s %s: echoed state %d", channel_id,
               subscribe ? "on" : "off",
               subscribe_echoed_state(buf.data, buf.len));
    http_buf_free(&buf);
    return ret;
}

int yt_notification_set(const char *channel_id, int preference, volatile int *cancel) {
    if (!yt_oauth_logged_in()) return -2;
    if (!channel_id || strlen(channel_id) != YT_CHANNEL_ID_LEN - 1 || strncmp(channel_id, "UC", 2) ||
        preference < YT_NOTIFY_PERSONALIZED || preference > YT_NOTIFY_NONE) return -1;
    for (const char *p = channel_id; *p; ++p)
        if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_') return -1;

    // Channel ID, nested preference, and TV flags from the UWP request.
    unsigned char payload[34] = {0x0a, 24};
    memcpy(payload + 2, channel_id, 24);
    const unsigned char fields[] = {0x12, 0x02, 0x08, (unsigned char)preference, 0x18, 0x00, 0x20, 0x04};
    memcpy(payload + 26, fields, sizeof fields);
    static const char base64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char encoded[49];
    size_t pos = 0;
    for (size_t i = 0; i < sizeof payload; i += 3) {
        unsigned a = payload[i], b = i + 1 < sizeof payload ? payload[i + 1] : 0;
        unsigned c = i + 2 < sizeof payload ? payload[i + 2] : 0;
        encoded[pos++] = base64[a >> 2];
        encoded[pos++] = base64[((a & 3) << 4) | (b >> 4)];
        encoded[pos++] = i + 1 < sizeof payload ? base64[((b & 15) << 2) | (c >> 6)] : '=';
        encoded[pos++] = i + 2 < sizeof payload ? base64[c & 63] : '=';
    }
    encoded[pos] = 0;
    char *params = http_escape(encoded);
    if (!params) return -1;
    json_t *body = json_pack("{s:s}", "params", params);
    free(params);
    http_buf_t buf = {0};
    int ret = it_call("notification/modify_channel_preference", NULL, body, 1, IT_CLIENT_TV, cancel, &buf);
    http_buf_free(&buf);
    return ret;
}

int yt_hls_manifest(const char *video_id, volatile int *cancel,
                    char *url_out, size_t url_cap) {
    if (!video_id || !url_out || url_cap == 0) return -1;
    url_out[0] = '\0';

    /* Retry exists only to seed the visitor id, and only when we start
     * without one: the very first player request a fresh process makes comes
     * back LOGIN_REQUIRED but carries the visitorData that it_call() latches
     * onto, so a second request with it attached goes through. Once a visitor
     * id already exists — and one usually does, since the direct-stream
     * resolve runs first and sets it — a LOGIN_REQUIRED is the datacenter/
     * reputation gate answering, not a missing id, and firing an identical
     * second request only pushes this IP further into that gate (measured
     * 2026-08-28: bursts of player calls flip VISIONOS to LOGIN_REQUIRED for
     * ~tens of seconds; a single call per video rides under it). So attempt
     * twice only when seeding, once otherwise. */
    int had_visitor = g_visitor_header[0] != 0;
    int attempts = had_visitor ? 1 : 2;
    for (int attempt = 0; attempt < attempts; attempt++) {
        /* playbackContext mirrors what yt-dlp sends for this client. */
        json_t *body = json_pack(
            "{s:s,s:b,s:b,s:{s:{s:s}}}",
            "videoId", video_id,
            "contentCheckOk", 1,
            "racyCheckOk", 1,
            "playbackContext", "contentPlaybackContext",
            "html5Preference", "HTML5_PREF_WANTS");
        http_buf_t buf = {0};
        int ret = it_call("player", NULL, body, 0, IT_CLIENT_VISIONOS, cancel,
                          &buf);
        if (ret < 0) {
            http_buf_free(&buf);
            return ret;
        }
        json_error_t err;
        json_t *root = buf.data ? json_loads(buf.data, 0, &err) : NULL;
        const char *manifest = json_string_value(json_object_get(
            json_object_get(root, "streamingData"), "hlsManifestUrl"));
        const char *status = json_string_value(json_object_get(
            json_object_get(root, "playabilityStatus"), "status"));
        if (manifest && manifest[0]) {
            snprintf(url_out, url_cap, "%s", manifest);
            vt_log("hls %s: manifest ready (attempt %d/%d)", video_id,
                   attempt + 1, attempts);
        } else {
            vt_log("hls %s: no manifest, playability=%s (attempt %d/%d, "
                   "resp=%u B)", video_id, status ? status : "?", attempt + 1,
                   attempts, out_len(&buf));
            /* YouTube's own words first ("Dieses Video ist privat", "Sign
             * in to confirm your age"), the status enum only as a fallback:
             * the enum is what the viewer used to see. */
            const char *why = json_string_value(json_object_get(
                json_object_get(root, "playabilityStatus"), "reason"));
            if (why && why[0])
                snprintf(g_last_error, sizeof g_last_error, "%s", why);
            else
                snprintf(g_last_error, sizeof g_last_error, "HLS: %s",
                         status ? status : vt_str(S_ERR_NO_STREAM_DATA));
        }
        if (root) json_decref(root);
        http_buf_free(&buf);
        if (url_out[0]) return 0;
        /* Only a first, seeding attempt is worth repeating; if it still did
         * not produce a visitor id, there is nothing new to send. */
        if (!g_visitor_header[0]) break;
    }
    return -1;
}

int yt_resolve_stream(const char *video_id, volatile int *cancel,
                      yt_stream_t *out) {
    json_t *body = json_pack("{s:s,s:b,s:b}",
                             "videoId", video_id,
                             "contentCheckOk", 1,
                             "racyCheckOk", 1);
    http_buf_t buf = {0};
    int ret = it_call("player", NULL, body, 0, IT_CLIENT_ANDROID, cancel,
                      &buf);
    if (ret == 0) ret = yt_parse_player(buf.data, buf.len, out);
    http_buf_free(&buf);
    return ret;
}
