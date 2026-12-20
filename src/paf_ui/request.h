/* GPL-3.0-only. Worker request data, independent of native platform types. */
#ifndef VT_PAF_REQUEST_H
#define VT_PAF_REQUEST_H
#include "yt/channel.h"
#include "yt/search.h"
#include "store.h"
#include <stdint.h>
enum { PB_INIT = 1, PB_HOME, PB_SEARCH, PB_SUBS, PB_RELATED, PB_MORE,
       PB_OPEN, PB_STOP, PB_SEEK, PB_QUALITY, PB_THUMB, PB_LOGIN, PB_POLL,
       PB_SUBSCRIBE, PB_HISTORY, PB_LOGOUT, PB_LOGIN_QR,
       PB_VIDEO_INFO, PB_RATE, PB_DOWNLOAD, PB_COMMENTS, PB_AVATAR, PB_DETAILS,
       PB_SHORTS, PB_CHANNELS, PB_CHANNEL_VIDEOS, PB_CHANNEL_MORE,
       PB_CHANNEL_TAB, PB_CHANNEL_BANNER, PB_SUBSCRIPTION_STATE, PB_HOME_CARD_AUTHOR, PB_ACCOUNT,
       PB_ACCOUNT_HISTORY, PB_ACCOUNT_THUMB, PB_REPORT_WATCH, PB_ACCOUNT_BANNER_INFO, PB_ACCOUNT_BANNER,
       PB_SAVED_PLAYLISTS, PB_SAVED_PLAYLIST, PB_SAVED_DOWNLOADS, PB_SAVED_COVER, PB_QUALITY_LIST,
       PB_SEARCH_MORE, PB_SEARCH_PROFILE, PB_SEARCH_IMAGE, PB_SEARCH_PLAYLIST, PB_POST_IMAGE, PB_LIVE_EDGE,
       PB_PREFERENCE };
enum { PB_PREF_LANGUAGE = 1, PB_PREF_REGION, PB_PREF_VIDEO, PB_PREF_THUMBNAIL, PB_PREF_THEME };
enum { PB_CHANNEL_CONTINUATION = 8 };
/* PB_MORE: or'd into the page source when the page belongs to the Home tab. */
enum { PB_MORE_HOME = 0x100 };
enum { PB_SEARCH_USER = 0 }; /* Category queries carry their existing 100-104 tags. */
enum { PB_HISTORY_FROM_ACCOUNT = 1 };
enum { PB_SUBSCRIPTION_REMOVE, PB_SUBSCRIPTION_ADD, PB_SUBSCRIPTION_NOTIFY = 10 };
enum { PB_SEEK_LIVE = 1 };
enum { PB_DOWNLOAD_MP3 = -1 };
typedef struct {
    int kind, option, local_itag;
    uint64_t position;
    uint64_t generation;
    uint64_t watch_start, watch_duration;
    char text[YT_CONTINUATION_MAX > YT_URL_MAX ? YT_CONTINUATION_MAX : YT_URL_MAX];
    char tab_params[YT_CHANNEL_PARAM_MAX];
    char search_query[VT_SEARCH_QUERY_CAPACITY];
    yt_video_t video;
} PbRequest;
#endif
