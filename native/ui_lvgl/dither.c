#include "ui_lvgl/dither.h"

static const uint8_t k_bayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

void dt_bayer4_init(void)
{
    /* 常量表就绪，保留接口对称 */
}

uint8_t dt_bayer4_at(int x, int y)
{
    return k_bayer4[y & 3][x & 3];
}

uint16_t dt_rgb565(int x, int y, uint8_t r, uint8_t g, uint8_t b)
{
    int thr = (int)dt_bayer4_at(x, y);
    int r5 = ((int)r * 31 + thr) / 255;
    int g6 = ((int)g * 63 + thr) / 255;
    int b5 = ((int)b * 31 + thr) / 255;
    if (r5 > 31) r5 = 31;
    if (g6 > 63) g6 = 63;
    if (b5 > 31) b5 = 31;
    return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}
