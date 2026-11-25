#include "ui_lvgl/dither.h"
#include "common/clamp.h"

#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

static const uint8_t k_bayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

static int g_dither_stats = 0;

void dt_set_stats(int enabled)
{
    g_dither_stats = enabled ? 1 : 0;
}

#ifndef HOST_TEST
static void dt_log(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    mkdir("/userdisk/bilipen", 0755);
    FILE *f = fopen("/userdisk/bilipen/debug.log", "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

static int row_run_max(const uint16_t *row, int w)
{
    if (!row || w <= 0) return 0;
    int max_run = 1;
    int cur_run = 1;
    for (int x = 1; x < w; ++x) {
        if (row[x] == row[x - 1]) {
            cur_run++;
            if (cur_run > max_run) max_run = cur_run;
        } else {
            cur_run = 1;
        }
    }
    return max_run;
}
#endif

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
    int d = thr - 7;
    int r5 = (r == 0) ? 0 : (r == 255 ? 31 : lm_clampi(((int)r + d) >> 3, 0, 31));
    int g6 = (g == 0) ? 0 : (g == 255 ? 63 : lm_clampi(((int)g + (d >> 1)) >> 2, 0, 63));
    int b5 = (b == 0) ? 0 : (b == 255 ? 31 : lm_clampi(((int)b + d) >> 3, 0, 31));
    return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}

int dt_bgra_565(const uint8_t *bgra, int w, int h, int stride, uint16_t *out565, int mode)
{
    if (!bgra || !out565 || w <= 0 || h <= 0 || stride < w * 4) return -1;
    for (int y = 0; y < h; ++y) {
        const uint8_t *row_in = bgra + (size_t)y * (size_t)stride;
        uint16_t *row_out = out565 + (size_t)y * (size_t)w;
        for (int x = 0; x < w; ++x) {
            const uint8_t *p = row_in + (size_t)x * 4u;
            if (mode == 1 && p[3] == 0) {
                row_out[x] = 0;
                continue;
            }
            row_out[x] = dt_rgb565(x, y, p[2], p[1], p[0]);
        }
#ifndef HOST_TEST
        if (g_dither_stats && (y < 4 || y == h - 1)) {
            dt_log("[T4.5] IMG_DITHER row=%d run_max=%d", y, row_run_max(row_out, w));
        }
#endif
    }
    return 0;
}
