"""On-device MP3 encoding (shine), ID3v2.3 tagging, and path sanitization tests."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "media/mp3_encode.h"

int main(void) {
    /* 1. Output path sanitization for Vita FAT32 filesystem. */
    char path[VT_MP3_PATH_MAX];
    assert(vt_mp3_output_path(path, sizeof path, "ux0:music/Tuvia",
                              "Artist: Track / Live? *2026*...", "dQw4w9WgXcQ") == 0);
    assert(strcmp(path, "ux0:music/Tuvia/Artist Track Live 2026 [dQw4w9WgXcQ].mp3") == 0);

    assert(vt_mp3_output_path(path, sizeof path, "ux0:music/Tuvia",
                              "///:::", "abc12345678") == 0);
    assert(strcmp(path, "ux0:music/Tuvia/track [abc12345678].mp3") == 0);

    /* 2. ID3v2.3 header with title, artist, album, and JPEG APIC cover art. */
    const uint8_t fake_jpg[4] = {0xFF, 0xD8, 0xFF, 0xE0};
    uint8_t *id3 = NULL;
    size_t id3_len = 0;
    assert(vt_id3v2_build("Midnight City", "M83", "YouTube Music",
                          fake_jpg, sizeof fake_jpg, &id3, &id3_len) == 0);
    assert(id3 != NULL && id3_len > 50);
    assert(memcmp(id3, "ID3\x03\x00\x00", 6) == 0);
    uint32_t syncsafe = ((uint32_t)id3[6] << 21) | ((uint32_t)id3[7] << 14) |
                        ((uint32_t)id3[8] << 7) | (uint32_t)id3[9];
    assert(syncsafe + 10 == id3_len);
    free(id3);

    /* 3. Real fixed-point MP3 encoding via shine (0.25s 440Hz stereo @ 44.1kHz). */
    const int sr = 44100;
    const size_t frames = sr / 4;
    int16_t *pcm = malloc(frames * 2 * sizeof(int16_t));
    assert(pcm != NULL);
    for (size_t i = 0; i < frames; ++i) {
        double v = sin(2.0 * 3.14159265358979323846 * 440.0 * (double)i / (double)sr);
        int16_t s = (int16_t)(v * 20000.0);
        pcm[i * 2] = s;
        pcm[i * 2 + 1] = s;
    }
    uint8_t *mp3 = NULL;
    size_t mp3_len = 0;
    assert(vt_mp3_encode_pcm(pcm, frames, sr, 2, 128, &mp3, &mp3_len) == 0);
    assert(mp3 != NULL && mp3_len > 2000);
    /* Verify MPEG-1 Layer 3 frame sync header (0xFF, 0xFB or 0xFA). */
    assert(mp3[0] == 0xFF && (mp3[1] & 0xE0) == 0xE0);
    free(mp3);
    free(pcm);
    return 0;
}
"""


class Mp3EncodeTests(unittest.TestCase):
    def test_mp3_path_id3_and_shine_encoding(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            self.skipTest("Host C compiler required")
        shine_srcs = [
            str(ROOT / "external/shine" / f) for f in [
                "bitstream.c", "huffman.c", "kernels.c", "kernels_arm.c",
                "kernels_x86.c", "l3bitstream.c", "l3loop.c", "l3mdct.c",
                "info.c", "l3subband.c", "layer3.c", "resample.c",
                "reservoir.c", "tables.c", "precomputed_tables.c", "psy.c",
            ]
        ]
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "harness.c"
            exe = Path(tmp) / "mp3_test"
            src.write_text(HARNESS, encoding="utf8")
            subprocess.run([
                cc, "-O2", "-fsigned-char",
                "-DVT_MP3_HOST_TEST", "-DSHINE_NO_ENVIRONMENT",
                "-I" + str(ROOT / "src"),
                "-I" + str(ROOT / "external/shine"),
                str(src),
                str(ROOT / "src/media/mp3_encode.c"),
                *shine_srcs,
                "-lm", "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
