/* GPL-3.0-only. Typed search pages and server-side result filters. */
#ifndef VITUBE_YT_SEARCH_H
#define VITUBE_YT_SEARCH_H
#include "channel.h"

enum { YT_SEARCH_ALL, YT_SEARCH_VIDEOS, YT_SEARCH_SHORTS,
       YT_SEARCH_PLAYLISTS, YT_SEARCH_CHANNELS, YT_SEARCH_MUSIC, YT_SEARCH_FILTER_COUNT };

typedef struct {
    yt_channel_t channel;
    char handle[YT_CHANNEL_MAX], subscribers[YT_META_MAX], videos[YT_META_MAX];
} yt_search_channel_t;

typedef struct {
    yt_video_list_t videos; /* Videos and playlist covers in server order. */
    char playlist_ids[YT_LIST_MAX][YT_PLAYLIST_ID_MAX];
    yt_search_channel_t channels[YT_LIST_MAX];
    int channel_count;
} yt_search_page_t;

#ifdef __cplusplus
extern "C" {
#endif
int yt_parse_search_results(const char *json, size_t len, yt_search_page_t *out);
/* Numeric count for ranking; absent or unrecognized counts return zero. */
double yt_search_subscriber_count(const char *text);
int yt_search_results(const char *query, int filter, const char *continuation,
                      volatile int *cancel, yt_search_page_t *out);
#ifdef __cplusplus
}
#endif
#endif
