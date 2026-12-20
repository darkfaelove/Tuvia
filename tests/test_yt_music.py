"""YouTube Music InnerTube (WEB_REMIX) parser and audio stream selector tests."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

BROWSE_FIXTURE = {
    "contents": {
        "singleColumnBrowseResultsRenderer": {
            "tabs": [
                {
                    "tabRenderer": {
                        "content": {
                            "sectionListRenderer": {
                                "contents": [
                                    {
                                        "musicCarouselShelfRenderer": {
                                            "contents": [
                                                {
                                                    "musicResponsiveListItemRenderer": {
                                                        "playlistItemData": {"videoId": "dQw4w9WgXcQ"},
                                                        "thumbnail": {
                                                            "musicThumbnailRenderer": {
                                                                "thumbnail": {
                                                                    "thumbnails": [
                                                                        {"url": "https://lh3.googleusercontent.com/small", "width": 60, "height": 60},
                                                                        {"url": "https://lh3.googleusercontent.com/album544", "width": 544, "height": 544},
                                                                    ]
                                                                }
                                                            }
                                                        },
                                                        "flexColumns": [
                                                            {"musicResponsiveListItemFlexColumnRenderer": {"text": {"runs": [{"text": "Never Gonna Give You Up"}]}}},
                                                            {
                                                                "musicResponsiveListItemFlexColumnRenderer": {
                                                                    "text": {
                                                                        "runs": [
                                                                            {"text": "Song"},
                                                                            {"text": " \u2022 "},
                                                                            {
                                                                                "text": "Rick Astley",
                                                                                "navigationEndpoint": {"browseEndpoint": {"browseId": "UCuAXFkgsw1L7xaCfnd5JJOw"}},
                                                                            },
                                                                            {"text": " \u2022 "},
                                                                            {"text": "3:33"},
                                                                        ]
                                                                    }
                                                                }
                                                            },
                                                        ],
                                                    }
                                                },
                                                {
                                                    "musicTwoRowItemRenderer": {
                                                        "navigationEndpoint": {"watchEndpoint": {"videoId": "9bZkp7q19f0"}},
                                                        "title": {"runs": [{"text": "Gangnam Style"}]},
                                                        "subtitle": {"runs": [{"text": "PSY"}]},
                                                        "thumbnailRenderer": {
                                                            "musicThumbnailRenderer": {
                                                                "thumbnail": {
                                                                    "thumbnails": [
                                                                        {"url": "https://lh3.googleusercontent.com/psy226", "width": 226, "height": 226}
                                                                    ]
                                                                }
                                                            }
                                                        },
                                                    }
                                                },
                                            ]
                                        }
                                    }
                                ],
                                "continuations": [
                                    {"nextContinuationData": {"continuation": "YTM_CONT_TOKEN"}}
                                ],
                            }
                        }
                    }
                }
            ]
        }
    }
}

PLAYER_FIXTURE = {
    "streamingData": {
        "formats": [
            {"itag": 18, "url": "https://example.com/18.mp4", "mimeType": "video/mp4; codecs=avc1", "bitrate": 500000}
        ],
        "adaptiveFormats": [
            {"itag": 251, "url": "https://example.com/251.webm", "mimeType": "audio/webm; codecs=opus", "bitrate": 160000},
            {"itag": 139, "url": "https://example.com/139.m4a", "mimeType": "audio/mp4; codecs=mp4a.40.5", "bitrate": 48000, "contentLength": "123456"},
            {"itag": 140, "url": "https://example.com/140.m4a", "mimeType": "audio/mp4; codecs=mp4a.40.2", "bitrate": 129000, "contentLength": "3456789"},
        ],
    }
}

HARNESS = r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "yt/music.h"
#include "net/http.h"

void vt_log(const char *fmt, ...) { (void)fmt; }
const char *yt_region_hl(void) { return "en"; }
const char *yt_region_gl(void) { return "US"; }
int http_post(const char *url, const char *content_type, const void *body,
              size_t body_len, const char *const *extra_headers,
              volatile int *cancel_flag, http_buf_t *out, long *status) {
    (void)url; (void)content_type; (void)body; (void)body_len;
    (void)extra_headers; (void)cancel_flag; (void)out; (void)status;
    return -1;
}
void http_buf_free(http_buf_t *b) { (void)b; }

static char *read_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    assert(sz > 0);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)sz, f) == (size_t)sz);
    buf[sz] = '\0';
    fclose(f);
    *out_len = (size_t)sz;
    return buf;
}

int main(int argc, char **argv) {
    assert(argc == 3);
    size_t browse_len = 0, player_len = 0;
    char *browse_json = read_all(argv[1], &browse_len);
    char *player_json = read_all(argv[2], &player_len);

    yt_video_list_t list;
    assert(yt_music_parse_browse(browse_json, browse_len, &list) == 0);
    assert(list.count == 2);
    assert(strcmp(list.items[0].video_id, "dQw4w9WgXcQ") == 0);
    assert(strcmp(list.items[0].title, "Never Gonna Give You Up") == 0);
    assert(strcmp(list.items[0].channel, "Rick Astley") == 0);
    assert(strcmp(list.items[0].channel_id, "UCuAXFkgsw1L7xaCfnd5JJOw") == 0);
    assert(strcmp(list.items[0].duration, "3:33") == 0);
    assert(strcmp(list.items[0].thumb_url, "https://lh3.googleusercontent.com/album544") == 0);
    assert(strcmp(list.items[1].video_id, "9bZkp7q19f0") == 0);
    assert(strcmp(list.items[1].title, "Gangnam Style") == 0);
    assert(strcmp(list.items[1].channel, "PSY") == 0);
    assert(strcmp(list.continuation, "YTM_CONT_TOKEN") == 0);
    assert(list.continuation_source == YT_PAGE_MUSIC_BROWSE);

    yt_format_t fmt;
    assert(yt_music_parse_audio_format(player_json, player_len, &fmt) == 0);
    assert(fmt.itag == 140);
    assert(fmt.content_length == 3456789);
    assert(strcmp(fmt.url, "https://example.com/140.m4a") == 0);

    free(browse_json);
    free(player_json);
    return 0;
}
"""


class YouTubeMusicTests(unittest.TestCase):
    def test_music_parsers_and_audio_format_selector(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            self.skipTest("Host C compiler required")
        jansson_srcs = [
            str(ROOT / "external/jansson" / f) for f in [
                "dump.c", "error.c", "hashtable.c", "hashtable_seed.c", "load.c",
                "memory.c", "pack_unpack.c", "strbuffer.c", "strconv.c", "utf.c",
                "value.c", "version.c",
            ]
        ]
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "harness.c"
            browse_path = Path(tmp) / "browse.json"
            player_path = Path(tmp) / "player.json"
            exe = Path(tmp) / "ytm_test"
            src.write_text(HARNESS, encoding="utf8")
            browse_path.write_text(json.dumps(BROWSE_FIXTURE), encoding="utf8")
            player_path.write_text(json.dumps(PLAYER_FIXTURE), encoding="utf8")
            subprocess.run([
                cc, "-Wall", "-Wextra",
                "-DHAVE_CONFIG_H",
                "-I" + str(ROOT / "src"),
                "-I" + str(ROOT / "external/jansson"),
                str(src),
                str(ROOT / "src/yt/music.c"),
                *jansson_srcs,
                "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe), str(browse_path), str(player_path)], check=True)


if __name__ == "__main__":
    unittest.main()
