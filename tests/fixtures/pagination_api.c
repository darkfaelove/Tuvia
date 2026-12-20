#include "paf_ui/pagination.h"
#include "paf_ui/request.h"
#include "yt/innertube.h"
#include "yt/music.h"
#include "net/http.h"
#include "ui/strings.h"
#include <assert.h>
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int logged_in;
static const char *expected_endpoint, *expected_client, *expected_token, *response;
static const char *expected_channel_id, *expected_subscription_params;
static const char *expected_notification_params;
static int expected_auth, calls;
static const char *expected_search_query, *expected_search_params;
struct BrowseResponse {
    const char *id, *token, *json;
};
static const struct BrowseResponse *scripted_browse;
static size_t browse_count, browse_index;
static const char *const *scripted_params;
static const char next_page[] =
    "{\"onResponseReceivedActions\":[{\"appendContinuationItemsAction\":{\"continuationItems\":["
    "{\"compactVideoRenderer\":{\"videoId\":\"M7lc1UVf-VE\",\"title\":{\"simpleText\":\"Next video\"}}},"
    "{\"continuationItemRenderer\":{\"continuationEndpoint\":{\"continuationCommand\":{\"token\":\"next-token\"}}}}"
    "]}}]}";

int yt_oauth_logged_in(void) { return logged_in; }
const char *yt_oauth_authorization(volatile int *cancel) { (void)cancel; return "Authorization: Bearer TEST"; }
const char *yt_region_hl(void) { return "zh-TW"; }
const char *yt_region_gl(void) { return "TW"; }
const char *vt_str(VtStringId id) { (void)id; return "error %d"; }
void vt_log(const char *fmt, ...) { (void)fmt; }
char *http_escape(const char *s) { return strdup(s); }
void http_buf_free(http_buf_t *out) { free(out->data); memset(out, 0, sizeof *out); }
/* These tests cover the existing YouTube API pagination paths; YouTube Music
 * has its own parser/client tests in test_yt_music.py. */
int yt_music_search(const char *query, const char *continuation,
                    volatile int *cancel, yt_video_list_t *out) {
    (void)query; (void)continuation; (void)cancel; (void)out;
    return -1;
}
int yt_music_continue(const char *continuation, volatile int *cancel, yt_video_list_t *out) {
    (void)continuation; (void)cancel; (void)out;
    return -1;
}

int http_post(const char *url, const char *type, const void *body, size_t len,
              const char *const *headers, volatile int *cancel, http_buf_t *out, long *status) {
    (void)cancel;
    assert(!strcmp(type, "application/json") && strstr(url, expected_endpoint));
    json_t *request = json_loadb(body, len, 0, NULL);
    assert(request);
    if (expected_search_query) {
        const char *query = json_string_value(json_object_get(request, "query"));
        assert(query && !strcmp(query, expected_search_query));
        const char *params = json_string_value(json_object_get(request, "params"));
        assert(expected_search_params ? params && !strcmp(params, expected_search_params) : !params);
    }
    if (scripted_browse) {
        assert(browse_index < browse_count);
        if (scripted_params) {
            const char *params = json_string_value(json_object_get(request, "params"));
            assert(params && !strcmp(params, scripted_params[browse_index]));
        }
        const struct BrowseResponse *step = &scripted_browse[browse_index++];
        const char *id = json_string_value(json_object_get(request, "browseId"));
        assert(step->id ? id && !strcmp(id, step->id) : !id);
        expected_token = step->token;
        response = step->json;
    }
    const char *token = json_string_value(json_object_get(request, "continuation"));
    if (expected_channel_id) {
        json_t *ids = json_object_get(request, "channelIds");
        assert(json_array_size(ids) == 1);
        assert(!strcmp(json_string_value(json_array_get(ids, 0)), expected_channel_id));
        assert(!strcmp(json_string_value(json_object_get(request, "params")), expected_subscription_params));
    }
    if (expected_notification_params) {
        assert(!json_object_get(request, "channelIds"));
        assert(!strcmp(json_string_value(json_object_get(request, "params")), expected_notification_params));
    }
    if (expected_token) {
        assert(token && !strcmp(token, expected_token));
        assert(!strstr(url, "fields="));
    } else assert(!token);
    int client = 0, auth = 0;
    for (int i = 0; headers[i]; ++i) {
        if (!strcmp(headers[i], expected_client)) client = 1;
        if (!strncmp(headers[i], "Authorization:", 14)) auth = 1;
    }
    assert(client && auth == expected_auth);
    ++calls;
    *status = 200;
    out->data = strdup(response);
    out->len = strlen(response);
    out->cap = out->len + 1;
    json_decref(request);
    return 0;
}

static char *read_fixture(const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(!fseek(file, 0, SEEK_END));
    long length = ftell(file);
    assert(length > 0);
    rewind(file);
    char *data = malloc((size_t)length + 1);
    assert(data && fread(data, 1, length, file) == (size_t)length);
    data[length] = 0;
    fclose(file);
    return data;
}

static void check_api(const char *fixture) {
    static yt_video_list_t page, next;
    expected_endpoint = "/browse?";
    expected_client = "X-Youtube-Client-Name: 101";
    response = fixture;
    assert(!yt_home_feed(NULL, &page));
    assert(page.count && strlen(page.continuation) == 4482);
    assert(page.continuation_source == YT_PAGE_BROWSE_VISIONOS);
    PbRequest request = {0};
    strcpy(request.text, page.continuation);
    expected_token = page.continuation;
    response = next_page;
    assert(!yt_video_page_continue(request.text, page.continuation_source, NULL, &next));
    assert(next.count == 1 && !strcmp(next.items[0].video_id, "M7lc1UVf-VE"));
    assert(!strcmp(next.continuation, "next-token") && next.continuation_source == YT_PAGE_BROWSE_VISIONOS);

    logged_in = expected_auth = 1;
    expected_client = "X-Youtube-Client-Name: 7";
    expected_token = NULL;
    assert(!yt_home_feed(NULL, &page) && page.continuation_source == YT_PAGE_BROWSE_TV_AUTH);
    expected_token = page.continuation;
    assert(!yt_video_page_continue(page.continuation, page.continuation_source, NULL, &next));
    assert(next.continuation_source == YT_PAGE_BROWSE_TV_AUTH);

    logged_in = expected_auth = 0;
    expected_endpoint = "/search?";
    expected_client = "X-Youtube-Client-Name: 3";
    expected_token = NULL;
    assert(!yt_search("video", NULL, &page, NULL) && page.continuation_source == YT_PAGE_SEARCH);
    expected_token = page.continuation;
    assert(!yt_video_page_continue(page.continuation, page.continuation_source, NULL, &next));
    assert(next.continuation_source == YT_PAGE_SEARCH && calls == 6);
}

static void check_subscription(const struct BrowseResponse *steps, size_t count, int expected) {
    expected_endpoint = "/browse?";
    expected_client = "X-Youtube-Client-Name: 7";
    logged_in = expected_auth = 1;
    scripted_browse = steps;
    browse_count = count;
    browse_index = 0;
    assert(yt_subscription_state_get("UCTH6s1SMIQicvyd8OLBYMtQ", NULL) == expected);
    assert(browse_index == browse_count);
    scripted_browse = NULL;
}

static void check_saved_playlist_requests(void) {
    static yt_video_list_t videos;
    static yt_channel_page_t playlists;
    const struct BrowseResponse steps[] = {
        {"FEplaylist_aggregation", NULL, "{\"contents\":[{\"playlistRenderer\":{\"playlistId\":\"WL\"}}]}"},
        {"VLWL", NULL, "{\"contents\":[{\"playlistVideoRenderer\":{\"videoId\":\"M7lc1UVf-VE\","
            "\"title\":{\"simpleText\":\"Private video\"}}},{\"nextContinuationData\":{\"continuation\":\"playlist-page-2\"}}]}"},
        {NULL, "playlist-page-2", "{\"onResponseReceivedActions\":[{\"playlistVideoRenderer\":{"
            "\"videoId\":\"aqz-KE-bpKQ\",\"title\":{\"simpleText\":\"Page two\"}}}]}"},
    };
    expected_endpoint = "/browse?key=";
    expected_client = "X-Youtube-Client-Name: 85";
    logged_in = expected_auth = 1;
    scripted_browse = steps;
    browse_count = sizeof steps / sizeof *steps;
    browse_index = 0;
    assert(!yt_saved_playlists(NULL, NULL, &videos, &playlists));
    assert(playlists.count == 1 && !strcmp(playlists.rows[0].playlist_id, "WL"));
    assert(!yt_saved_playlist(playlists.rows[0].playlist_id, 0, NULL, &videos, &playlists));
    assert(videos.count == 1 && !strcmp(videos.items[0].title, "Private video"));
    char token[YT_CONTINUATION_MAX];
    snprintf(token, sizeof token, "%s", videos.continuation);
    assert(!yt_saved_playlist(token, 1, NULL, &videos, &playlists));
    assert(videos.count == 1 && !strcmp(videos.items[0].title, "Page two"));
    assert(browse_index == browse_count);
    scripted_browse = NULL;
}

static void check_notifications(void) {
    const char *channel = "UCTH6s1SMIQicvyd8OLBYMtQ";
    const char *rendered = "{\"subscribeButtonRenderer\":{\"channelId\":\"UCTH6s1SMIQicvyd8OLBYMtQ\","
        "\"subscribed\":true,\"notificationPreferenceButton\":{\"subscriptionNotificationToggleButtonRenderer\":{"
        "\"currentStateId\":\"3\",\"states\":[{\"stateId\":0,\"state\":{\"buttonRenderer\":{\"icon\":{\"iconType\":\"NOTIFICATIONS_OFF\"}}}},"
        "{\"stateId\":3,\"state\":{\"buttonRenderer\":{\"icon\":{\"iconType\":\"NOTIFICATIONS_NONE\"}}}}]}}}}";
    const struct BrowseResponse step = {channel, NULL, rendered};
    expected_endpoint = "/browse?";
    expected_client = "X-Youtube-Client-Name: 7";
    expected_token = NULL;
    logged_in = expected_auth = 1;
    scripted_browse = &step;
    browse_index = 0;
    browse_count = 1;
    int notification = YT_NOTIFY_UNKNOWN;
    assert(yt_subscription_details_get(channel, NULL, &notification) == YT_SUBSCRIPTION_ACTIVE);
    assert(notification == YT_NOTIFY_PERSONALIZED && browse_index == 1);
    scripted_browse = NULL;

    static const char *const params[] = {
        "ChhVQ1RINnMxU01JUWljdnlkOE9MQllNdFESAggBGAAgBA==",
        "ChhVQ1RINnMxU01JUWljdnlkOE9MQllNdFESAggCGAAgBA==",
        "ChhVQ1RINnMxU01JUWljdnlkOE9MQllNdFESAggDGAAgBA=="
    };
    expected_endpoint = "/notification/modify_channel_preference?";
    response = "{}";
    for (int state = YT_NOTIFY_PERSONALIZED; state <= YT_NOTIFY_NONE; ++state) {
        expected_notification_params = params[state - YT_NOTIFY_PERSONALIZED];
        assert(!yt_notification_set(channel, state, NULL));
    }
    expected_notification_params = NULL;
    const int previous_calls = calls;
    assert(yt_notification_set(channel, YT_NOTIFY_UNKNOWN, NULL) < 0);
    assert(yt_notification_set("UCwrong", YT_NOTIFY_ALL, NULL) < 0);
    logged_in = 0;
    assert(yt_notification_set(channel, YT_NOTIFY_ALL, NULL) == -2);
    assert(calls == previous_calls);
}

static void check_channel_playlist_tab_retry(void) {
    const char *channel = "UCTH6s1SMIQicvyd8OLBYMtQ";
    const char *const params[] = {"EglwbGF5bGlzdHPyBgQKAjoA", "EglwbGF5bGlzdHPyBgoKCEIGCgIQaCIA"};
    const struct BrowseResponse steps[] = {
        {channel, NULL, "{\"metadata\":{\"channelMetadataRenderer\":{\"title\":\"Channel\"}},\"contents\":{\"tabs\":["
            "{\"tabRenderer\":{\"title\":\"Videos\",\"selected\":true}},"
            "{\"tabRenderer\":{\"title\":\"Playlists\",\"endpoint\":{\"browseEndpoint\":{\"params\":\"EglwbGF5bGlzdHPyBgoKCEIGCgIQaCIA\"}}}}]}}"},
        {channel, NULL, "{\"metadata\":{\"channelMetadataRenderer\":{\"title\":\"Channel\"}},\"contents\":{\"tabs\":["
            "{\"tabRenderer\":{\"title\":\"Playlists\",\"selected\":true,\"content\":{\"playlistRenderer\":{\"playlistId\":\"PLvalid\"}}}}]}}"},
    };
    expected_endpoint = "/browse?";
    expected_client = "X-Youtube-Client-Name: 1";
    expected_auth = 0;
    scripted_browse = steps;
    scripted_params = params;
    browse_count = sizeof steps / sizeof *steps;
    browse_index = 0;
    static yt_video_list_t videos;
    static yt_channel_page_t playlists;
    assert(!yt_browse_channel(channel, params[0], YT_CHANNEL_PLAYLISTS, 0, NULL, &videos, &playlists));
    assert(browse_index == browse_count);
    assert(playlists.count == 1 && !strcmp(playlists.rows[0].playlist_id, "PLvalid"));
    scripted_browse = NULL;
    scripted_params = NULL;
}

static void check_subscription_states(void) {
    const char *channel = "UCTH6s1SMIQicvyd8OLBYMtQ";
    const struct BrowseResponse active[] = {
        {channel, NULL, "{\"header\":{\"subscribeButtonRenderer\":{"
            "\"channelId\":\"UCTH6s1SMIQicvyd8OLBYMtQ\",\"subscribed\":true}}}"}
    };
    check_subscription(active, 1, YT_SUBSCRIPTION_ACTIVE);

    const struct BrowseResponse inactive[] = {
        {channel, NULL, "{\"contents\":[{\"subscribeButtonRenderer\":{"
            "\"channelId\":\"UCBR8-60-B28hp2BmDPdntcQ\",\"subscribed\":true}},"
            "{\"subscribeButtonRenderer\":{\"channelId\":\"UCTH6s1SMIQicvyd8OLBYMtQ\",\"subscribed\":false}}]}"}
    };
    check_subscription(inactive, 1, YT_SUBSCRIPTION_INACTIVE);

    const struct BrowseResponse paged[] = {
        {channel, NULL, "{\"header\":{}}"},
        {"FEchannels", NULL, "{\"contents\":{\"continuationCommand\":{\"token\":\"channels-2\"}}}"},
        {NULL, "channels-2", "{\"continuationContents\":{\"tileRenderer\":{"
            "\"contentType\":\"TILE_CONTENT_TYPE_CHANNEL\",\"onSelectCommand\":{"
            "\"browseEndpoint\":{\"browseId\":\"UCTH6s1SMIQicvyd8OLBYMtQ\"}}}}}"}
    };
    check_subscription(paged, 3, YT_SUBSCRIPTION_ACTIVE);

    const struct BrowseResponse logged_out[] = {
        {channel, NULL, "{\"responseContext\":{\"mainAppWebResponseContext\":{\"loggedOut\":true}},"
            "\"header\":{\"subscribeButtonRenderer\":{\"channelId\":\"UCTH6s1SMIQicvyd8OLBYMtQ\",\"subscribed\":false}}}"},
        {"FEchannels", NULL, "{}"}
    };
    check_subscription(logged_out, 2, YT_SUBSCRIPTION_UNKNOWN);

    expected_token = NULL;
    expected_channel_id = channel;
    expected_endpoint = "/subscription/subscribe?";
    expected_subscription_params = "EgIIAhgA";
    response = "{}";
    assert(yt_subscribe(channel, PB_SUBSCRIPTION_ADD, NULL) == 0);
    expected_endpoint = "/subscription/unsubscribe?";
    expected_subscription_params = "CgIIAhgA";
    assert(yt_subscribe(channel, PB_SUBSCRIPTION_REMOVE, NULL) == 0);
    expected_channel_id = NULL;
}

static void check_append(void) {
    static VtVideoFeed feed;
    static yt_video_list_t page;
    page.count = 1;
    strcpy(page.items[0].video_id, "original");
    strcpy(page.continuation, "page-2");
    page.continuation_source = YT_PAGE_SEARCH;
    vt_video_feed_replace(&feed, &page);
    page.count = 3;
    strcpy(page.items[1].video_id, "second");
    strcpy(page.items[2].video_id, "second");
    strcpy(page.continuation, "page-3");
    assert(!vt_video_feed_append(&feed, &page) && feed.count == 2);
    assert(!strcmp(feed.items[0].video_id, "original") && !strcmp(feed.items[1].video_id, "second"));
    assert(!strcmp(feed.continuation, "page-3"));

    feed.count = VT_PAGED_VIDEO_LIMIT;
    for (int i = 0; i < VT_PAGED_VIDEO_LIMIT; ++i)
        snprintf(feed.items[i].video_id, YT_VIDEO_ID_LEN, "old-%d", i);
    page.count = 1;
    strcpy(page.items[0].video_id, "latest");
    assert(vt_video_feed_append(&feed, &page) == 3);
    assert(feed.count == VT_PAGED_VIDEO_LIMIT - 2 && !strcmp(feed.items[0].video_id, "old-3"));
    assert(!strcmp(feed.items[feed.count - 1].video_id, "latest"));
    assert(!feed.continuation[0]);
}

static void check_typed_search_requests(void) {
    static const char *params[] = {NULL, "EgIQAQ==", "EgIQCQ==", "EgIQAw==", "EgIQAg=="};
    static yt_search_page_t page;
    expected_endpoint = "/search?";
    expected_client = "X-Youtube-Client-Name: 1";
    expected_auth = 0;
    expected_token = NULL;
    logged_in = 1;
    response = "{\"contents\":[{\"channelRenderer\":{\"channelId\":\"UC1234567890123456789012\","
        "\"title\":{\"simpleText\":\"Example\"}}},{\"playlistRenderer\":{\"playlistId\":\"PLpublic\","
        "\"title\":{\"simpleText\":\"Playlist\"}}}]}";
    expected_search_query = "Example";
    for (int filter = 0; filter < YT_SEARCH_MUSIC; ++filter) {
        expected_search_params = params[filter];
        assert(!yt_search_results("Example", filter, NULL, NULL, &page));
        assert(page.channel_count == 1 && page.videos.count == 1);
        assert(!strcmp(page.playlist_ids[0], "PLpublic"));
    }
    expected_search_query = expected_search_params = NULL;
    expected_token = "search-page-2";
    response = next_page;
    assert(!yt_search_results("Example", YT_SEARCH_ALL, expected_token, NULL, &page));
    assert(page.videos.count == 1 && !strcmp(page.videos.continuation, "next-token"));
    int previous_calls = calls;
    assert(yt_search_results("Example", -1, NULL, NULL, &page) < 0 && calls == previous_calls);
    assert(yt_search_results("Example", YT_SEARCH_FILTER_COUNT, NULL, NULL, &page) < 0 && calls == previous_calls);
    assert(yt_search_results("", YT_SEARCH_ALL, NULL, NULL, &page) < 0 && calls == previous_calls);
    expected_token = NULL;
}

static void check_live_search_requests(void) {
    yt_video_list_t videos;
    expected_endpoint = "/search?"; expected_client = "X-Youtube-Client-Name: 1"; expected_auth = 0;
    expected_token = NULL; expected_search_query = "live"; expected_search_params = "EgQQAUAB";
    response = "{\"contents\":["
        "{\"videoRenderer\":{\"videoId\":\"normal00001\",\"title\":{\"simpleText\":\"Ordinary video\"}}},"
        "{\"videoRenderer\":{\"videoId\":\"future00001\",\"title\":{\"simpleText\":\"Upcoming\"},\"upcomingEventData\":{\"startTime\":\"1800000000\"}}},"
        "{\"videoRenderer\":{\"videoId\":\"live0000001\",\"title\":{\"simpleText\":\"On air\"},\"badges\":[{\"metadataBadgeRenderer\":{\"style\":\"BADGE_STYLE_TYPE_LIVE_NOW\"}}]}},"
        "{\"continuationItemRenderer\":{\"continuationEndpoint\":{\"continuationCommand\":{\"token\":\"LIVE_NEXT\"}}}}]}";
    assert(!yt_live_feed(NULL, NULL, &videos));
    assert(videos.count == 1 && !strcmp(videos.items[0].video_id, "live0000001"));
    assert(videos.continuation_source == YT_PAGE_SEARCH_LIVE && !strcmp(videos.continuation, "LIVE_NEXT"));
    expected_search_query = expected_search_params = NULL; expected_token = "LIVE_NEXT";
    assert(!yt_video_page_continue(expected_token, YT_PAGE_SEARCH_LIVE, NULL, &videos));
    assert(videos.count == 1 && videos.items[0].broadcast == YT_BROADCAST_LIVE);
    expected_token = NULL;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char *fixture = read_fixture(argv[1]);
    check_api(fixture);
    check_subscription_states();
    check_notifications();
    check_saved_playlist_requests();
    check_channel_playlist_tab_retry();
    check_append();
    check_typed_search_requests();
    check_live_search_requests();
    free(fixture);
    return 0;
}
