"""Dark/light theme palette and header gradient RGB rendering tests."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "paf_ui/theme.h"
#include "paf_ui/header_gradient.h"

int main(void) {
    assert(vt_theme_valid(VT_THEME_LIGHT));
    assert(vt_theme_valid(VT_THEME_DARK));
    assert(!vt_theme_valid(-1));
    assert(!vt_theme_valid(2));

    const VtThemePalette *light = vt_theme_palette(VT_THEME_LIGHT);
    const VtThemePalette *dark = vt_theme_palette(VT_THEME_DARK);
    assert(light->mode == VT_THEME_LIGHT);
    assert(dark->mode == VT_THEME_DARK);
    /* Invalid modes fall back safely to light. */
    assert(vt_theme_palette(99)->mode == VT_THEME_LIGHT);

    /* Dark mode must have dark background and bright primary text. */
    assert(dark->background.r < 0.15f && dark->background.g < 0.15f && dark->background.b < 0.15f);
    assert(dark->text_primary.r > 0.85f && dark->text_primary.g > 0.85f && dark->text_primary.b > 0.85f);
    /* Light mode must have bright background and dark primary text. */
    assert(light->background.r > 0.85f && light->text_primary.r < 0.25f);

    /* Header gradient must match theme RGB and fade monotonically top-to-bottom. */
    unsigned char buf[4 * 4 * 4];
    assert(vt_header_gradient_fill_rgb(buf, 4, 4, 16, dark->header_r, dark->header_g, dark->header_b));
    assert(buf[0] == dark->header_r && buf[1] == dark->header_g && buf[2] == dark->header_b);
    assert(buf[3] > buf[3 * 16 + 3]);

    /* Legacy default fill stays 239 gray. */
    assert(vt_header_gradient_fill(buf, 4, 4, 16));
    assert(buf[0] == 239 && buf[1] == 239 && buf[2] == 239);
    return 0;
}
"""


class ThemeTests(unittest.TestCase):
    def test_theme_palette_and_header_gradient(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            self.skipTest("Host C compiler required")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "harness.c"
            exe = Path(tmp) / "theme_test"
            src.write_text(HARNESS, encoding="utf8")
            subprocess.run([
                cc, "-Wall", "-Wextra", "-Werror",
                "-I" + str(ROOT / "src"),
                str(src),
                str(ROOT / "src/paf_ui/theme.c"),
                str(ROOT / "src/paf_ui/header_gradient.c"),
                "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
