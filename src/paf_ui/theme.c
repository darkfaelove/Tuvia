/* GPL-3.0-only. Light and Dark color palettes for the native PAF frontend. */
#include "paf_ui/theme.h"

static const VtThemePalette light_palette = {
    .mode = VT_THEME_LIGHT,
    .background      = {0.94f, 0.94f, 0.94f, 1.0f},
    .surface         = {0.98f, 0.98f, 0.98f, 1.0f},
    .elevated        = {1.00f, 1.00f, 1.00f, 1.0f},
    .divider         = {0.84f, 0.84f, 0.84f, 1.0f},
    .text_primary    = {0.12f, 0.12f, 0.12f, 1.0f},
    .text_secondary  = {0.47f, 0.47f, 0.47f, 1.0f},
    .nav_caption     = {0.15f, 0.15f, 0.15f, 1.0f},
    .accent          = {0.90f, 0.05f, 0.05f, 1.0f},
    .watch_tabs_tint = {1.00f, 1.00f, 1.00f, 1.0f},
    .header_r        = 239,
    .header_g        = 239,
    .header_b        = 239,
};

/* OLED-friendly deep charcoal surfaces with high-contrast typography and a
 * slightly brighter red accent for crisp legibility on PS Vita screens. */
static const VtThemePalette dark_palette = {
    .mode = VT_THEME_DARK,
    .background      = {0.07f, 0.07f, 0.08f, 1.0f},
    .surface         = {0.11f, 0.11f, 0.13f, 1.0f},
    .elevated        = {0.16f, 0.16f, 0.19f, 1.0f},
    .divider         = {0.22f, 0.22f, 0.26f, 1.0f},
    .text_primary    = {0.94f, 0.94f, 0.96f, 1.0f},
    .text_secondary  = {0.66f, 0.66f, 0.72f, 1.0f},
    .nav_caption     = {0.82f, 0.82f, 0.86f, 1.0f},
    .accent          = {1.00f, 0.24f, 0.24f, 1.0f},
    .watch_tabs_tint = {0.18f, 0.18f, 0.21f, 1.0f},
    .header_r        = 18,
    .header_g        = 18,
    .header_b        = 21,
};

int vt_theme_valid(int mode) {
    return mode == VT_THEME_LIGHT || mode == VT_THEME_DARK;
}

const VtThemePalette *vt_theme_palette(int mode) {
    return mode == VT_THEME_DARK ? &dark_palette : &light_palette;
}
