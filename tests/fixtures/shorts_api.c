#include "yt/innertube.h"
#include "yt/music.h"
#include "net/http.h"
#include "ui/strings.h"
#include <jansson.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
static int scenario, calls, logged;
static int pings, script_reads;
static char playback_nonce[17];
static const char *body_ok="{\"entries\":[{\"command\":{\"reelWatchEndpoint\":{\"videoId\":\"aqz-KE-bpKQ\"}}}],\"sequenceContinuation\":\"next-page\"}";
int yt_oauth_logged_in(void) {return logged;}
const char *yt_oauth_authorization(volatile int *cancel) {(void)cancel;return "Authorization: Bearer TEST";}
const char *yt_region_hl(void) {return "zh-TW";}
const char *yt_region_gl(void) {return "TW";}
const char *vt_str(VtStringId id) {(void)id;return "error %d";}
void vt_log(const char *fmt,...) {(void)fmt;}
char *http_escape(const char *s) {return strdup(s);}
void http_buf_free(http_buf_t *out) {free(out->data);memset(out,0,sizeof *out);}
int yt_video_id_valid(const char *id) { return !strcmp(id, "aqz-KE-bpKQ"); }
/* Music pagination is covered by its own parser/client tests. */
int yt_music_search(const char *query, const char *continuation,
                    volatile int *cancel, yt_video_list_t *out) {
    (void)query; (void)continuation; (void)cancel; (void)out;
    return -1;
}
int yt_music_continue(const char *continuation, volatile int *cancel, yt_video_list_t *out) {
    (void)continuation; (void)cancel; (void)out;
    return -1;
}
int http_get(const char *url, const char *const *headers, volatile int *cancel, http_buf_t *out, long *status) {
    (void)cancel;
    *status = 200;
    if (out) {
        assert(!strcmp(url, "https://www.youtube.com/tv"));
        out->data = strdup("\"/s/player/a1b2/tv.vflset/tv.js\"");
        out->len = strlen(out->data);
        return 0;
    }
    assert(!strcmp(headers[0], "Authorization: Bearer TEST"));
    assert(!strncmp(url, "https://s.youtube.com/api/stats/", strlen("https://s.youtube.com/api/stats/")));
    const char *nonce = strstr(url, "cpn=");
    assert(nonce && strlen(nonce) >= 20);
    if (!pings) {
        assert(strstr(url, "/playback?"));
        memcpy(playback_nonce, nonce + 4, 16);
    } else {
        assert(strstr(url, "/watchtime?") && !strncmp(nonce + 4, playback_nonce, 16));
        assert(strstr(url, pings == 1 ? "st=1.000&et=4.000" : "st=4.000&et=9.000"));
    }
    ++pings;
    return 0;
}
int http_get_stream(const char *url, const char *const *headers, volatile int *cancel,
                    size_t (*write)(const void *, size_t, void *), void *opaque, long *status) {
    (void)headers; (void)cancel;
    assert(strstr(url, "/tv.vflset/tv.js"));
    ++script_reads;
    *status = 200;
    assert(write("var cfg={signatureTime", 22, opaque) == 22);
    assert(write("stamp:20420,", 12, opaque) == 0);
    return -1; /* The scanner ended the download after the match. */
}
int http_post(const char *url,const char *type,const void *body,size_t len,
    const char *const *headers,volatile int *cancel,http_buf_t *out,long *status) {
    (void)cancel;assert(!strcmp(type,"application/json"));
    json_error_t error;json_t *request=json_loadb(body,len,0,&error);assert(request);
    const char *client=json_string_value(json_object_get(json_object_get(json_object_get(request,"context"),"client"),"clientName"));
    int tv=!strcmp(client,"TVHTML5"),auth=0,identity=0;
    for(int i=0;headers[i];++i) {
        if(!strncmp(headers[i],"Authorization:",14)) auth=1;
        if(!strcmp(headers[i],tv?"X-Youtube-Client-Name: 7":"X-Youtube-Client-Name: 1")) identity=1;
    }
    assert(identity && auth==tv);
    if(scenario==1) {
        assert(strstr(url,"reel/reel_watch_sequence"));
        assert(!strcmp(json_string_value(json_object_get(request,"sequenceParams")),"cursor"));
        assert(!json_object_get(request,"inputType"));
    } else if(scenario==3) {
        assert(strstr(url,"/browse?"));
        assert(!strcmp(json_string_value(json_object_get(request,"continuation")),"channels-cursor"));
    } else if (scenario == 4 || scenario == 5) {
        assert(strstr(url, "www.youtube.com/youtubei/v1/browse?key="));
        json_t *history_client = json_object_get(json_object_get(request, "context"), "client");
        assert(!strcmp(json_string_value(json_object_get(history_client, "clientVersion")), "7.20250209.19.00"));
        int version = 0, language = 0;
        for (int i = 0; headers[i]; ++i) {
            version |= !strcmp(headers[i], "X-Youtube-Client-Version: 7.20250209.19.00");
            language |= !strcmp(headers[i], "Accept-Language: zh-TW");
        }
        assert(version && language);
        const char *field = scenario == 4 ? "browseId" : "continuation";
        const char *value = scenario == 4 ? "FEhistory" : "history-cursor";
        assert(!strcmp(json_string_value(json_object_get(request, field)), value));
    } else if (scenario == 6) {
        assert(strstr(url, "www.youtube.com/youtubei/v1/account/accounts_list?"));
        assert(json_is_true(json_object_get(json_object_get(request, "accountReadMask"), "returnOwner")));
    } else if (scenario == 7) {
        assert(strstr(url, "www.youtube.com/youtubei/v1/player?"));
        json_t *context = json_object_get(json_object_get(request, "playbackContext"), "contentPlaybackContext");
        assert(json_integer_value(json_object_get(context, "signatureTimestamp")) == 20420);
    } else if (scenario == 8) {
        assert(!tv && strstr(url, "www.youtube.com/youtubei/v1/browse?"));
        assert(!strcmp(json_string_value(json_object_get(request, "browseId")), "UC0123456789012345678901"));
        assert(!json_object_get(request, "params"));
    } else if (scenario == 9) {
        const char *field = calls ? "continuation" : "browseId";
        assert(!strcmp(json_string_value(json_object_get(request, field)), calls ? "preview-next" : "FEhistory"));
    } else {
        assert(strstr(url,"reel/reel_item_watch"));
        assert(!strcmp(json_string_value(json_object_get(request,"inputType")),"REEL_WATCH_INPUT_TYPE_SEEDLESS"));
        assert(json_is_true(json_object_get(request,"disablePlayerResponse")));
    }
    ++calls;*status=scenario==2 && tv?400:200;
    const char *response = body_ok;
    if (scenario == 3) response = "{\"contents\":[]}";
    else if (scenario == 4)
        response = "{\"contents\":[{\"videoRenderer\":{\"videoId\":\"aqz-KE-bpKQ\",\"title\":{\"simpleText\":\"Watched\"}}},"
                   "{\"continuationItemRenderer\":{\"continuationCommand\":{\"token\":\"history-cursor\"}}}]}";
    else if (scenario == 5)
        response = "{\"continuationContents\":{\"items\":["
                   "{\"playlistVideoRenderer\":{\"navigationEndpoint\":{\"watchEndpoint\":{\"videoId\":\"aqz-KE-bpKQ\"}},\"title\":\"Watched\"}},"
                   "{\"shortsLockupView\":{\"videoId\":\"M7lc1UVf-VE\",\"overlayMetadata\":{\"primaryText\":{\"content\":\"A short\"}}}}],"
                   "\"continuations\":[{\"reloadContinuationData\":{\"continuation\":\"older-history\"}}]}}";
    else if (scenario == 6)
        response = "{\"contents\":[{\"accountItem\":{\"accountName\":\"Owner\",\"accountByline\":\"Owner\"}},"
                   "{\"accountItem\":{\"isSelected\":true,\"accountName\":{\"simpleText\":\"Selected\"},"
                   "\"channelHandle\":{\"runs\":[{\"text\":\"@selected\"}]},\"channelId\":\"UC0123456789012345678901\"}}]}";
    else if (scenario == 7)
        response = "{\"playbackTracking\":{\"videostatsPlaybackUrl\":{\"baseUrl\":\"https://s.youtube.com/api/stats/playback?docid=abc\"},"
                   "\"videostatsWatchtimeUrl\":{\"baseUrl\":\"https://s.youtube.com/api/stats/watchtime?docid=abc\"}}}";
    else if (scenario == 8)
        response = "{\"metadata\":{\"channelMetadataRenderer\":{\"title\":\"Selected\"}},"
                   "\"header\":{\"pageHeaderViewModel\":{\"banner\":{\"imageBannerViewModel\":{\"image\":{\"sources\":["
                   "{\"url\":\"https://yt3.googleusercontent.com/banner=s960\",\"width\":960}]}}}}}}";
    else if (scenario == 9)
        response = calls == 1 ? "{\"contents\":["
                   "{\"videoRenderer\":{\"videoId\":\"aaaaaaaaaaa\",\"title\":\"A\"}},"
                   "{\"continuationItemRenderer\":{\"continuationCommand\":{\"token\":\"preview-next\"}}}]}" :
                   "{\"continuationContents\":["
                   "{\"videoRenderer\":{\"videoId\":\"aaaaaaaaaaa\",\"title\":\"Duplicate\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"bbbbbbbbbbb\",\"title\":\"B\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"ccccccccccc\",\"title\":\"C\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"ddddddddddd\",\"title\":\"D\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"eeeeeeeeeee\",\"title\":\"E\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"fffffffffff\",\"title\":\"F\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"ggggggggggg\",\"title\":\"G\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"hhhhhhhhhhh\",\"title\":\"H\"}},"
                   "{\"videoRenderer\":{\"videoId\":\"iiiiiiiiiii\",\"title\":\"I\"}}]}";
    out->data=strdup(response);out->len=strlen(out->data);out->cap=out->len+1;
    json_decref(request);return 0;
}
int main(void) {
    yt_video_list_t *videos=calloc(1,sizeof *videos);assert(videos);
    logged=0;assert(!yt_shorts_feed("",NULL,videos));assert(calls==1 && videos->count==1);
    assert(!strcmp(videos->continuation,"next-page"));
    scenario=1;calls=0;assert(!yt_shorts_feed("cursor",NULL,videos));assert(calls==1);
    scenario=2;calls=0;logged=1;assert(!yt_shorts_feed("",NULL,videos));assert(calls==2);
    int cancel=1;calls=0;assert(yt_shorts_feed("",&cancel,videos)<0 && calls==0);
    scenario=3;calls=0;yt_channel_list_t *channels=calloc(1,sizeof *channels);assert(channels);
    assert(!yt_channel_list_continue("channels-cursor",NULL,channels) && calls==1);
    logged=0;calls=0;assert(yt_channel_list_continue("channels-cursor",NULL,channels)==-2 && calls==0);
    assert(yt_watch_history(NULL, NULL, videos) == -2 && calls == 0);
    logged = 1; scenario = 4;
    assert(!yt_watch_history(NULL, NULL, videos) && calls == 1 && videos->count == 1);
    assert(videos->continuation_source == YT_PAGE_HISTORY && !strcmp(videos->continuation, "history-cursor"));
    scenario = 5;
    assert(!yt_video_page_continue("history-cursor", YT_PAGE_HISTORY, NULL, videos) && calls == 2);
    assert(videos->count == 2 && !strcmp(videos->items[0].video_id, "aqz-KE-bpKQ"));
    assert(!strcmp(videos->items[1].title, "A short") && !strcmp(videos->continuation, "older-history"));
    scenario = 6;
    yt_account_profile_t profile;
    assert(!yt_account_profile(NULL, &profile) && calls == 3);
    assert(!strcmp(profile.name, "Selected") && !strcmp(profile.handle, "@selected"));
    scenario = 7;
    assert(!yt_report_watch("aqz-KE-bpKQ", 1, 1000, 4000, 9000, NULL));
    assert(!yt_report_watch("aqz-KE-bpKQ", 1, 4000, 9000, 9000, NULL));
    assert(calls == 4 && script_reads == 1 && pings == 3);
    scenario = 8;
    yt_channel_page_t page;
    assert(!yt_browse_channel(profile.channel_id, NULL, YT_CHANNEL_INFO, 0, NULL, videos, &page));
    assert(calls == 5 && !strcmp(page.profile.banner, "https://yt3.googleusercontent.com/banner=s960"));
    scenario = 9;
    calls = 0;
    assert(!yt_watch_history_preview(8, NULL, videos) && calls == 2);
    assert(videos->count == 8 && videos->continuation_source == YT_PAGE_HISTORY);
    assert(!strcmp(videos->items[0].title, "A") && !strcmp(videos->items[7].title, "H"));
    free(channels);free(videos);return 0;
}
