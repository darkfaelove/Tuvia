/* GPL-3.0-only. Light and Dark color palettes for the native PAF frontend. */
#ifndef VT_PAF_THEME_H
#define VT_PAF_THEME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    VT_THEME_LIGHT = 0,
    VT_THEME_DARK = 1,
    VT_THEME_COUNT
} VtThemeMode;

typedef struct {
    float r, g, b, a;
} VtThemeColor;

typedef struct {
    VtThemeMode mode;
    VtThemeColor background;      /* main page canvas */
    VtThemeColor surface;         /* nav rail, cards, sheets */
    VtThemeColor elevated;        /* focused/elevated cards, pills */
    VtThemeColor divider;         /* 1px separators */
    VtThemeColor text_primary;    /* titles and body */
    VtThemeColor text_secondary;  /* metadata, muted labels */
    VtThemeColor nav_caption;     /* inactive rail captions */
    VtThemeColor accent;          /* active tabs, primary accent */
    VtThemeColor watch_tabs_tint; /* watch tab bar tint */
    uint8_t header_r;
    uint8_t header_g;
    uint8_t header_b;
} VtThemePalette;

const VtThemePalette *vt_theme_palette(int mode);
int vt_theme_valid(int mode);

#ifdef __cplusplus
}
#endif
#endif
