/* GPL-3.0-only. Match the theme background RGB and per-row center opacity. */
#include "paf_ui/header_gradient.h"
#include <stdint.h>

int vt_header_gradient_fill_rgb(unsigned char *rgba, size_t width, size_t height, size_t stride,
                                uint8_t r, uint8_t g, uint8_t b) {
    if (!rgba || !width || !height || width > SIZE_MAX / 4 ||
        stride < width * 4 || height > SIZE_MAX / stride) return 0;
    for (size_t y = 0; y < height; ++y) {
        const double opacity = 1.0 - ((double)y + 0.5) / (double)height;
        const unsigned char alpha = (unsigned char)(opacity * 255.0 + 0.5);
        for (size_t x = 0; x < width; ++x) {
            unsigned char *pixel = rgba + y * stride + x * 4;
            pixel[0] = r;
            pixel[1] = g;
            pixel[2] = b;
            pixel[3] = alpha;
        }
    }
    return 1;
}

int vt_header_gradient_fill(unsigned char *rgba, size_t width, size_t height, size_t stride) {
    return vt_header_gradient_fill_rgb(rgba, width, height, stride, 239, 239, 239);
}
