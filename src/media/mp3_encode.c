/* GPL-3.0-only. On-device MP3 encoder (shine) + ID3v2.3 writer + FFmpeg AAC decoder. */
#include "media/mp3_encode.h"
#include "shine.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef VT_MP3_HOST_TEST
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include "log.h"
#endif

static int safe_filename_char(unsigned char c) {
    if (c < 0x20 || c == 0x7F) return 0;
    switch (c) {
    case '/': case '\\': case ':': case '*': case '?':
    case '"': case '<': case '>': case '|':
        return 0;
    default:
        return 1;
    }
}

int vt_mp3_output_path(char *out, size_t cap, const char *dir,
                       const char *title, const char *video_id) {
    if (!out || cap < 32 || !dir || !dir[0] || !video_id || !video_id[0]) return -1;
    char clean[96];
    size_t pos = 0;
    if (title) {
        for (const unsigned char *p = (const unsigned char *)title; *p && pos < sizeof(clean) - 1; ++p) {
            if (safe_filename_char(*p)) {
                if (*p == ' ' && (pos == 0 || clean[pos - 1] == ' ')) continue;
                clean[pos++] = (char)*p;
            } else if (pos > 0 && clean[pos - 1] != ' ') {
                clean[pos++] = ' ';
            }
        }
    }
    while (pos > 0 && (clean[pos - 1] == ' ' || clean[pos - 1] == '.')) pos--;
    clean[pos] = '\0';
    if (!clean[0]) snprintf(clean, sizeof clean, "track");

    int n = snprintf(out, cap, "%s/%s [%s].mp3", dir, clean, video_id);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFF);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

static void write_syncsafe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 21) & 0x7F);
    p[1] = (uint8_t)((v >> 14) & 0x7F);
    p[2] = (uint8_t)((v >> 7) & 0x7F);
    p[3] = (uint8_t)(v & 0x7F);
}

static size_t append_text_frame(uint8_t *dst, const char id[4], const char *text) {
    if (!text || !text[0]) return 0;
    size_t text_len = strlen(text);
    uint32_t payload_len = (uint32_t)(1 + text_len); /* 0x03 = UTF-8 */
    if (dst) {
        memcpy(dst, id, 4);
        write_be32(dst + 4, payload_len);
        dst[8] = 0; dst[9] = 0;
        dst[10] = 0x03; /* UTF-8 encoding */
        memcpy(dst + 11, text, text_len);
    }
    return 10 + payload_len;
}

static size_t append_apic_frame(uint8_t *dst, const void *cover, size_t cover_size) {
    if (!cover || !cover_size) return 0;
    const char *mime = "image/jpeg";
    size_t mime_len = strlen(mime) + 1; /* NUL-terminated */
    /* encoding(1) + mime + pic_type(1=front cover=0x03) + desc_nul(1) + image */
    uint32_t payload_len = (uint32_t)(1 + mime_len + 1 + 1 + cover_size);
    if (dst) {
        memcpy(dst, "APIC", 4);
        write_be32(dst + 4, payload_len);
        dst[8] = 0; dst[9] = 0;
        size_t o = 10;
        dst[o++] = 0x00; /* ISO-8859-1 */
        memcpy(dst + o, mime, mime_len); o += mime_len;
        dst[o++] = 0x03; /* Front cover */
        dst[o++] = 0x00; /* Empty description */
        memcpy(dst + o, cover, cover_size);
    }
    return 10 + payload_len;
}

int vt_id3v2_build(const char *title, const char *artist, const char *album,
                   const void *cover, size_t cover_size,
                   uint8_t **out_buf, size_t *out_len) {
    if (!out_buf || !out_len) return -1;
    *out_buf = NULL;
    *out_len = 0;

    size_t body_len = 0;
    body_len += append_text_frame(NULL, "TIT2", title);
    body_len += append_text_frame(NULL, "TPE1", artist);
    body_len += append_text_frame(NULL, "TALB", album);
    body_len += append_apic_frame(NULL, cover, cover_size);
    if (body_len == 0) return 0;

    uint8_t *buf = malloc(10 + body_len);
    if (!buf) return -1;
    buf[0] = 'I'; buf[1] = 'D'; buf[2] = '3';
    buf[3] = 3;   /* ID3v2.3 */
    buf[4] = 0;
    buf[5] = 0;
    write_syncsafe32(buf + 6, (uint32_t)body_len);

    size_t pos = 10;
    pos += append_text_frame(buf + pos, "TIT2", title);
    pos += append_text_frame(buf + pos, "TPE1", artist);
    pos += append_text_frame(buf + pos, "TALB", album);
    pos += append_apic_frame(buf + pos, cover, cover_size);

    *out_buf = buf;
    *out_len = pos;
    return 0;
}

int vt_mp3_encode_pcm(const int16_t *pcm, size_t frames_per_channel,
                      int sample_rate, int channels, int bitrate_kbps,
                      uint8_t **out_buf, size_t *out_len) {
    if (!pcm || !frames_per_channel || !out_buf || !out_len) return -1;
    if (channels < 1 || channels > 2) return -1;
    *out_buf = NULL;
    *out_len = 0;

    shine_config_t config;
    memset(&config, 0, sizeof config);
    shine_set_config_mpeg_defaults(&config.mpeg);
    config.wave.channels = channels;
    config.wave.samplerate = sample_rate;
    config.mpeg.mode = channels == 1 ? SHINE_MONO : SHINE_JOINT_STEREO;
    config.mpeg.bitrate = bitrate_kbps > 0 ? bitrate_kbps : 128;
    config.mpeg.quality = SHINE_QUALITY_MAX;

    if (shine_check_config(config.wave.samplerate, config.mpeg.bitrate) < 0) return -1;
    shine_t enc = shine_initialise(&config);
    if (!enc) return -1;

    int spp = shine_samples_per_pass(enc);
    size_t cap = (frames_per_channel / (size_t)sample_rate + 2) * (size_t)(config.mpeg.bitrate * 128 + 4096);
    if (cap < 16384) cap = 16384;
    uint8_t *buf = malloc(cap);
    size_t len = 0;
    int16_t *pad = calloc((size_t)spp * (size_t)channels, sizeof(int16_t));
    if (!buf || !pad) {
        free(buf);
        free(pad);
        shine_close(enc);
        return -1;
    }

    size_t offset = 0;
    while (offset < frames_per_channel) {
        size_t chunk = frames_per_channel - offset;
        const int16_t *src = pcm + offset * (size_t)channels;
        if (chunk < (size_t)spp) {
            memset(pad, 0, (size_t)spp * (size_t)channels * sizeof(int16_t));
            memcpy(pad, src, chunk * (size_t)channels * sizeof(int16_t));
            src = pad;
        }
        int written = 0;
        unsigned char *mp3 = shine_encode_buffer_interleaved(enc, (int16_t *)src, &written);
        if (written > 0 && mp3) {
            if (len + (size_t)written > cap) {
                size_t next_cap = (cap + (size_t)written) * 2;
                uint8_t *grown = realloc(buf, next_cap);
                if (!grown) {
                    free(buf); free(pad); shine_close(enc);
                    return -1;
                }
                buf = grown;
                cap = next_cap;
            }
            memcpy(buf + len, mp3, (size_t)written);
            len += (size_t)written;
        }
        offset += (size_t)spp;
    }

    int flushed = 0;
    unsigned char *tail = shine_flush(enc, &flushed);
    if (flushed > 0 && tail) {
        if (len + (size_t)flushed > cap) {
            uint8_t *grown = realloc(buf, len + (size_t)flushed);
            if (!grown) {
                free(buf); free(pad); shine_close(enc);
                return -1;
            }
            buf = grown;
        }
        memcpy(buf + len, tail, (size_t)flushed);
        len += (size_t)flushed;
    }

    free(pad);
    shine_close(enc);
    *out_buf = buf;
    *out_len = len;
    return 0;
}

#ifndef VT_MP3_HOST_TEST
static int16_t float_to_s16(float sample) {
    if (sample >= 1.0f) return 32767;
    if (sample <= -1.0f) return -32768;
    return (int16_t)(sample * 32767.0f);
}

int vt_mp3_transcode_file(const char *src_path, const char *dst_path,
                          const char *title, const char *artist,
                          const void *cover, size_t cover_size,
                          int bitrate_kbps, volatile int *cancel,
                          VtMp3ProgressCb progress_cb, void *opaque) {
    if (!src_path || !dst_path) return -1;

    AVFormatContext *fmt = NULL;
    AVCodecContext *dec = NULL;
    AVFrame *frame = NULL;
    AVPacket *pkt = NULL;
    FILE *out = NULL;
    shine_t enc = NULL;
    int16_t *fifo = NULL;
    int ret = -1;

    if (avformat_open_input(&fmt, src_path, NULL, NULL) < 0) goto done;
    if (avformat_find_stream_info(fmt, NULL) < 0) goto done;

    int stream_idx = -1;
    for (unsigned i = 0; i < fmt->nb_streams; ++i) {
        if (fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            stream_idx = (int)i;
            break;
        }
    }
    if (stream_idx < 0) goto done;

    AVCodecParameters *par = fmt->streams[stream_idx]->codecpar;
    const AVCodec *codec = avcodec_find_decoder(par->codec_id);
    if (!codec) goto done;
    dec = avcodec_alloc_context3(codec);
    if (!dec || avcodec_parameters_to_context(dec, par) < 0) goto done;
    if (avcodec_open2(dec, codec, NULL) < 0) goto done;

    int sample_rate = dec->sample_rate > 0 ? dec->sample_rate : 44100;
    int channels = dec->ch_layout.nb_channels >= 2 ? 2 : 1;

    shine_config_t config;
    memset(&config, 0, sizeof config);
    shine_set_config_mpeg_defaults(&config.mpeg);
    config.wave.channels = channels;
    config.wave.samplerate = sample_rate;
    config.mpeg.mode = channels == 1 ? SHINE_MONO : SHINE_JOINT_STEREO;
    config.mpeg.bitrate = bitrate_kbps > 0 ? bitrate_kbps : 128;
    config.mpeg.quality = SHINE_QUALITY_MAX;
    if (shine_check_config(config.wave.samplerate, config.mpeg.bitrate) < 0) goto done;
    enc = shine_initialise(&config);
    if (!enc) goto done;

    out = fopen(dst_path, "wb");
    if (!out) goto done;

    uint8_t *id3 = NULL;
    size_t id3_len = 0;
    if (vt_id3v2_build(title, artist, "YouTube Music", cover, cover_size, &id3, &id3_len) == 0 && id3 && id3_len) {
        if (fwrite(id3, 1, id3_len, out) != id3_len) { free(id3); goto done; }
    }
    free(id3);

    int spp = shine_samples_per_pass(enc);
    fifo = calloc((size_t)spp * (size_t)channels, sizeof(int16_t));
    frame = av_frame_alloc();
    pkt = av_packet_alloc();
    if (!fifo || !frame || !pkt) goto done;

    size_t fifo_frames = 0;
    int64_t duration_us = fmt->duration > 0 ? fmt->duration : 0;
    int last_pct = -1;

    while (av_read_frame(fmt, pkt) >= 0) {
        if (cancel && *cancel) { av_packet_unref(pkt); goto done; }
        if (pkt->stream_index == stream_idx && avcodec_send_packet(dec, pkt) == 0) {
            while (avcodec_receive_frame(dec, frame) == 0) {
                for (int s = 0; s < frame->nb_samples; ++s) {
                    for (int ch = 0; ch < channels; ++ch) {
                        int src_ch = ch < frame->ch_layout.nb_channels ? ch : 0;
                        int16_t sample = 0;
                        if (frame->format == AV_SAMPLE_FMT_FLTP) {
                            sample = float_to_s16(((const float *)frame->extended_data[src_ch])[s]);
                        } else if (frame->format == AV_SAMPLE_FMT_S16P) {
                            sample = ((const int16_t *)frame->extended_data[src_ch])[s];
                        } else if (frame->format == AV_SAMPLE_FMT_S16) {
                            const int16_t *inter = (const int16_t *)frame->data[0];
                            sample = inter[s * frame->ch_layout.nb_channels + src_ch];
                        } else if (frame->format == AV_SAMPLE_FMT_FLT) {
                            const float *inter = (const float *)frame->data[0];
                            sample = float_to_s16(inter[s * frame->ch_layout.nb_channels + src_ch]);
                        }
                        fifo[fifo_frames * (size_t)channels + (size_t)ch] = sample;
                    }
                    fifo_frames++;
                    if (fifo_frames == (size_t)spp) {
                        int written = 0;
                        unsigned char *mp3 = shine_encode_buffer_interleaved(enc, fifo, &written);
                        if (written > 0 && mp3 && fwrite(mp3, 1, (size_t)written, out) != (size_t)written) {
                            av_packet_unref(pkt);
                            goto done;
                        }
                        fifo_frames = 0;
                    }
                }
                if (progress_cb && duration_us > 0 && frame->pts != AV_NOPTS_VALUE) {
                    AVRational tb = fmt->streams[stream_idx]->time_base;
                    int64_t cur_us = av_rescale_q(frame->pts, tb, (AVRational){1, 1000000});
                    int pct = (int)((cur_us * 100) / duration_us);
                    if (pct < 0) pct = 0;
                    if (pct > 99) pct = 99;
                    if (pct != last_pct) { last_pct = pct; progress_cb(pct, opaque); }
                }
            }
        }
        av_packet_unref(pkt);
    }

    if (fifo_frames > 0) {
        memset(fifo + fifo_frames * (size_t)channels, 0,
               ((size_t)spp - fifo_frames) * (size_t)channels * sizeof(int16_t));
        int written = 0;
        unsigned char *mp3 = shine_encode_buffer_interleaved(enc, fifo, &written);
        if (written > 0 && mp3 && fwrite(mp3, 1, (size_t)written, out) != (size_t)written) goto done;
    }
    int flushed = 0;
    unsigned char *tail = shine_flush(enc, &flushed);
    if (flushed > 0 && tail && fwrite(tail, 1, (size_t)flushed, out) != (size_t)flushed) goto done;

    if (fflush(out) != 0) goto done;
    if (progress_cb) progress_cb(100, opaque);
    ret = 0;

done:
    if (out) fclose(out);
    if (ret != 0) remove(dst_path);
    free(fifo);
    if (enc) shine_close(enc);
    if (pkt) av_packet_free(&pkt);
    if (frame) av_frame_free(&frame);
    if (dec) avcodec_free_context(&dec);
    if (fmt) avformat_close_input(&fmt);
    return ret;
}
#endif
