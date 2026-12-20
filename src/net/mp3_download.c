/* GPL-3.0-only. Stream AAC/M4A audio to a temp .part file, transcode on-device
 * to tagged MP3 via shine + FFmpeg AAC decoder, publish to ux0:music/Tuvia/. */
#include "net/mp3_download.h"
#include "media/mp3_encode.h"
#include "net/saved_video.h"
#include "ui/strings.h"
#include "yt/video_actions.h"
#include "app.h"
#include "log.h"

#include <vita_https.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t mp3_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t mp3_thread;
static int mp3_joinable;
static volatile int mp3_cancelled;
static VtMp3DownloadStatus mp3_status;
static uint64_t mp3_generation;
static char mp3_source[YT_URL_MAX];
static char mp3_temp[256];
static yt_video_t mp3_video;
static void *mp3_cover;
static size_t mp3_cover_size;

typedef struct {
    int fd;
    int io_failed;
    uint64_t bytes;
} Mp3Writer;

void vt_mp3_download_status(VtMp3DownloadStatus *out) {
    pthread_mutex_lock(&mp3_lock);
    *out = mp3_status;
    pthread_mutex_unlock(&mp3_lock);
}

void vt_mp3_download_cancel(void) {
    pthread_mutex_lock(&mp3_lock);
    if (mp3_status.state == VT_MP3_DL_DOWNLOADING || mp3_status.state == VT_MP3_DL_CONVERTING)
        mp3_cancelled = 1;
    pthread_mutex_unlock(&mp3_lock);
}

static size_t mp3_write_chunk(const void *data, size_t size, void *opaque) {
    Mp3Writer *w = opaque;
    size_t done = 0;
    if (mp3_cancelled || w->io_failed) return 0;
    vt_io_lock();
    while (done < size && !mp3_cancelled) {
        int n = sceIoWrite(w->fd, (const char *)data + done, size - done);
        if (n <= 0) { w->io_failed = 1; break; }
        done += (size_t)n;
    }
    vt_io_unlock();
    w->bytes += done;
    pthread_mutex_lock(&mp3_lock);
    mp3_status.received = w->bytes;
    pthread_mutex_unlock(&mp3_lock);
    return done;
}

static void mp3_progress_cb(int percent, void *opaque) {
    (void)opaque;
    pthread_mutex_lock(&mp3_lock);
    mp3_status.convert_percent = percent;
    pthread_mutex_unlock(&mp3_lock);
}

static void *mp3_run(void *unused) {
    (void)unused;
    Mp3Writer writer = {-1, 0, 0};
    char error[192] = "";
    int ret = -1;
    VitaHttpsClient *client = NULL;
    VitaHttpsResponse response = {0};
    VtMp3DownloadStatus initial;
    vt_mp3_download_status(&initial);

    vt_io_lock();
    sceIoMkdir("ux0:music", 0777);
    sceIoMkdir(VT_MP3_DIR, 0777);
    sceIoMkdir(VITUBE_DATA_DIR, 0777);
    sceIoMkdir(VITUBE_DATA_DIR "/downloads", 0777);
    SceIoStat st;
    int exists = sceIoGetstat(initial.path, &st) >= 0;
    if (!exists) writer.fd = sceIoOpen(mp3_temp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    vt_io_unlock();

    if (exists) {
        snprintf(error, sizeof error, "%s", vt_str(S_ERR_ALREADY_SAVED));
    } else if (writer.fd < 0) {
        snprintf(error, sizeof error, "%s", vt_str(S_ERR_CREATE_DOWNLOAD));
    } else {
        VitaHttpsClientConfig config = {0};
        config.user_agent = "com.google.android.youtube/21.26.364 (Linux; U; Android 11) gzip";
        config.connect_timeout_ms = 12000;
        config.request_timeout_ms = 60 * 60 * 1000;
        config.low_speed_bytes_per_second = 1024;
        config.low_speed_seconds = 30;
        client = vita_https_client_create(&config);
        VitaHttpsRequest req = {0};
        req.method = "GET";
        req.url = mp3_source;
        req.write = mp3_write_chunk;
        req.write_opaque = &writer;
        req.cancel_flag = &mp3_cancelled;
        if (client) ret = vita_https_perform(client, &req, &response);
        if (writer.io_failed) snprintf(error, sizeof error, "%s", vt_str(S_ERR_WRITE));
        else if (ret < 0 || response.status_code != 200)
            snprintf(error, sizeof error, vt_str(S_ERR_DOWNLOAD_HTTP), response.status_code);
        else if (!writer.bytes)
            snprintf(error, sizeof error, "%s", vt_str(S_ERR_INCOMPLETE));
    }
    if (client) vita_https_client_destroy(client);

    int dl_ok = writer.fd >= 0 && !mp3_cancelled && !error[0];
    vt_io_lock();
    if (writer.fd >= 0) {
        if (dl_ok && sceIoSyncByFd(writer.fd, 0) < 0) dl_ok = 0;
        if (sceIoClose(writer.fd) < 0) dl_ok = 0;
    }
    vt_io_unlock();

    int success = 0;
    if (dl_ok) {
        pthread_mutex_lock(&mp3_lock);
        mp3_status.state = VT_MP3_DL_CONVERTING;
        mp3_status.convert_percent = 0;
        pthread_mutex_unlock(&mp3_lock);

        int trc = vt_mp3_transcode_file(
            mp3_temp, initial.path,
            mp3_video.title, mp3_video.channel,
            mp3_cover, mp3_cover_size,
            128, &mp3_cancelled, mp3_progress_cb, NULL);
        if (trc == 0 && !mp3_cancelled) {
            success = 1;
        } else if (!mp3_cancelled) {
            snprintf(error, sizeof error, "%s", vt_str(S_ERR_MP3_ENCODE));
        }
    }

    vt_io_lock();
    sceIoRemove(mp3_temp);
    vt_io_unlock();

    if (!success && !mp3_cancelled && !error[0])
        snprintf(error, sizeof error, "%s", vt_str(S_ERR_FINISH_SAVE));

    pthread_mutex_lock(&mp3_lock);
    free(mp3_cover);
    mp3_cover = NULL;
    mp3_cover_size = 0;
    mp3_status.state = success ? VT_MP3_DL_DONE :
                       mp3_cancelled ? VT_MP3_DL_CANCELLED : VT_MP3_DL_FAILED;
    if (response.content_length > 0) mp3_status.total = (uint64_t)response.content_length;
    snprintf(mp3_status.error, sizeof mp3_status.error, "%s", error);
    pthread_mutex_unlock(&mp3_lock);

    vt_log("MP3 download %s: %s (%s)", initial.video_id,
           success ? "saved" : mp3_cancelled ? "cancelled" : "failed", initial.path);
    return NULL;
}

int vt_mp3_download_start(const yt_video_t *video, const yt_format_t *format,
                          const void *cover, size_t cover_size) {
    VtMp3DownloadStatus current;
    vt_mp3_download_status(&current);
    if (current.state == VT_MP3_DL_DOWNLOADING || current.state == VT_MP3_DL_CONVERTING) return -1;
    if (!video || !format || !yt_video_id_valid(video->video_id) ||
        strncmp(format->url, "https://", 8) != 0) return -1;
    if (mp3_joinable) { pthread_join(mp3_thread, NULL); mp3_joinable = 0; }

    char out_path[VT_MP3_PATH_MAX];
    if (vt_mp3_output_path(out_path, sizeof out_path, VT_MP3_DIR, video->title, video->video_id) < 0)
        return -1;

    mp3_cancelled = 0;
    pthread_mutex_lock(&mp3_lock);
    mp3_video = *video;
    mp3_cover_size = cover && cover_size <= VT_SAVED_COVER_MAX ? cover_size : 0;
    if (mp3_cover_size) {
        mp3_cover = malloc(mp3_cover_size);
        if (mp3_cover) memcpy(mp3_cover, cover, mp3_cover_size);
        else mp3_cover_size = 0;
    }
    snprintf(mp3_source, sizeof mp3_source, "%s", format->url);
    snprintf(mp3_temp, sizeof mp3_temp, VITUBE_DATA_DIR "/downloads/%s.audio.part", video->video_id);
    memset(&mp3_status, 0, sizeof mp3_status);
    mp3_status.state = VT_MP3_DL_DOWNLOADING;
    mp3_status.generation = ++mp3_generation;
    mp3_status.total = format->content_length > 0 ? (uint64_t)format->content_length : 0;
    snprintf(mp3_status.video_id, sizeof mp3_status.video_id, "%s", video->video_id);
    snprintf(mp3_status.title, sizeof mp3_status.title, "%s", video->title);
    snprintf(mp3_status.path, sizeof mp3_status.path, "%s", out_path);
    pthread_mutex_unlock(&mp3_lock);

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    int result = pthread_create(&mp3_thread, &attr, mp3_run, NULL);
    pthread_attr_destroy(&attr);
    if (result != 0) {
        pthread_mutex_lock(&mp3_lock);
        free(mp3_cover); mp3_cover = NULL; mp3_cover_size = 0;
        mp3_status.state = VT_MP3_DL_FAILED;
        pthread_mutex_unlock(&mp3_lock);
        return -1;
    }
    mp3_joinable = 1;
    return 0;
}

void vt_mp3_download_shutdown(void) {
    vt_mp3_download_cancel();
    if (mp3_joinable) {
        pthread_join(mp3_thread, NULL);
        mp3_joinable = 0;
    }
}
