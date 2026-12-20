/* GPL-3.0-only. On-device MP3 encoding (shine fixed-point MPEG-1 Layer 3)
 * with ID3v2.3 metadata + cover art and FFmpeg AAC-to-MP3 file transcoding. */
#ifndef VT_MEDIA_MP3_ENCODE_H
#define VT_MEDIA_MP3_ENCODE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VT_MP3_DIR "ux0:music/Tuvia"
#define VT_MP3_PATH_MAX 256

/* Build a FAT32-safe destination path under dir (e.g. ux0:music/Tuvia/<Title> [<id>].mp3). */
int vt_mp3_output_path(char *out, size_t cap, const char *dir,
                       const char *title, const char *video_id);

/* Build an ID3v2.3 header containing TIT2 (title), TPE1 (artist), TALB (album),
 * and optional APIC (JPEG cover art). Caller frees *out_buf. Returns 0 on success. */
int vt_id3v2_build(const char *title, const char *artist, const char *album,
                   const void *cover, size_t cover_size,
                   uint8_t **out_buf, size_t *out_len);

/* Encode interleaved signed 16-bit PCM into raw MP3 frames using shine.
 * Caller frees *out_buf. Returns 0 on success. */
int vt_mp3_encode_pcm(const int16_t *pcm, size_t frames_per_channel,
                      int sample_rate, int channels, int bitrate_kbps,
                      uint8_t **out_buf, size_t *out_len);

typedef void (*VtMp3ProgressCb)(int percent, void *opaque);

/* Decode audio from an M4A/MP4 file via FFmpeg (AAC) and write a tagged MP3 file.
 * Returns 0 on success, <0 on failure or cancellation. */
int vt_mp3_transcode_file(const char *src_path, const char *dst_path,
                          const char *title, const char *artist,
                          const void *cover, size_t cover_size,
                          int bitrate_kbps, volatile int *cancel,
                          VtMp3ProgressCb progress_cb, void *opaque);

#ifdef __cplusplus
}
#endif
#endif
