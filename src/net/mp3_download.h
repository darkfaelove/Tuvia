/* GPL-3.0-only. Background audio download + on-device AAC-to-MP3 conversion
 * with ID3v2.3 metadata and embedded cover art, saved to ux0:music/Tuvia/. */
#ifndef VITUBE_MP3_DOWNLOAD_H
#define VITUBE_MP3_DOWNLOAD_H

#include "yt/model.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    VT_MP3_DL_IDLE = 0,
    VT_MP3_DL_DOWNLOADING,
    VT_MP3_DL_CONVERTING,
    VT_MP3_DL_DONE,
    VT_MP3_DL_FAILED,
    VT_MP3_DL_CANCELLED
};

typedef struct {
    int state;
    int convert_percent;
    uint64_t received;
    uint64_t total;
    uint64_t generation;
    char video_id[YT_VIDEO_ID_LEN];
    char title[YT_TITLE_MAX];
    char path[256];
    char error[192];
} VtMp3DownloadStatus;

int vt_mp3_download_start(const yt_video_t *video, const yt_format_t *format,
                          const void *cover, size_t cover_size);
void vt_mp3_download_status(VtMp3DownloadStatus *out);
void vt_mp3_download_cancel(void);
void vt_mp3_download_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif
