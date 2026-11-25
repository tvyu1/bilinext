#ifndef UI_LVGL_DITHER_H
#define UI_LVGL_DITHER_H

#include <stdint.h>

void     dt_bayer4_init(void);
uint8_t  dt_bayer4_at(int x, int y);
uint16_t dt_rgb565(int x, int y, uint8_t r, uint8_t g, uint8_t b);
int      dt_bgra_565(const uint8_t *bgra, int w, int h, int stride, uint16_t *out565, int mode);
void     dt_set_stats(int enabled);

#endif /* UI_LVGL_DITHER_H */
