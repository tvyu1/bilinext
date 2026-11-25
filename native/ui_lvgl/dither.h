#ifndef UI_LVGL_DITHER_H
#define UI_LVGL_DITHER_H

#include <stdint.h>

void     dt_bayer4_init(void);
uint8_t  dt_bayer4_at(int x, int y);
uint16_t dt_rgb565(int x, int y, uint8_t r, uint8_t g, uint8_t b);

#endif /* UI_LVGL_DITHER_H */
