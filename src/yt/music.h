/* GPL-3.0-only. YouTube Music InnerTube (WEB_REMIX) browse, search, and
 * adaptive audio stream resolution. */
#ifndef VITUBE_YT_MUSIC_H
#define VITUBE_YT_MUSIC_H

#include "yt/model.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pure parsers exposed for host unit tests. Return 0 on valid JSON, <0 on parse error. */
int yt_music_parse_browse(const char *json, size_t len, yt_video_list_t *out);
int yt_music_parse_search(const char *json, size_t len, yt_video_list_t *out);
int yt_music_parse_audio_format(const char *json, size_t len, yt_format_t *out);

/* Live YouTube Music InnerTube endpoints (music.youtube.com/youtubei/v1/). */
int yt_music_home(volatile int *cancel, yt_video_list_t *out);
int yt_music_continue(const char *continuation, volatile int *cancel, yt_video_list_t *out);
int yt_music_search(const char *query, const char *continuation,
                    volatile int *cancel, yt_video_list_t *out);

/* Resolve the best audio-only stream (preferring itag 140 AAC M4A 128kbps,
 * falling back to itag 139 or highest-bitrate muxed MP4) for MP3 download. */
int yt_music_resolve_audio(const char *video_id, volatile int *cancel, yt_format_t *out);

#ifdef __cplusplus
}
#endif
#endif
