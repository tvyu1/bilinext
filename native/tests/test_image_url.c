#include "test_main.h"
#include "bili_sdk/image_url.h"
#include "ui_lvgl/dither.h"
#include "ui_lvgl/theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int max_run_u16(const uint16_t *arr, int n)
{
    int m = 1, c = 1;
    for (int i = 1; i < n; ++i) {
        if (arr[i] == arr[i - 1]) {
            c++;
            if (c > m) m = c;
        } else {
            c = 1;
        }
    }
    return m;
}

static int max_run_u8(const uint8_t *arr, int n)
{
    int m = 1, c = 1;
    for (int i = 1; i < n; ++i) {
        if (arr[i] == arr[i - 1]) {
            c++;
            if (c > m) m = c;
        } else {
            c = 1;
        }
    }
    return m;
}

static double rgb888_v(uint32_t rgb)
{
    int r = (int)((rgb >> 16) & 0xFFu);
    int g = (int)((rgb >> 8) & 0xFFu);
    int b = (int)(rgb & 0xFFu);
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    return (double)mx / 255.0;
}

void test_image_url(void)
{
    char url[256];
    CHECK_EQ_INT(img_url_cover(url, sizeof url, "https://i0.hdslb.com/bfs/archive/x.jpg", 200, 112), 0);
    CHECK_EQ_INT(strcmp(url, "https://i0.hdslb.com/bfs/archive/x.jpg@200w_112h_1c.jpg"), 0);
    printf("[PASS] img_url_cover %s\n", url);

    char url2[256];
    CHECK_EQ_INT(img_url_cover(url2, sizeof url2, "https://i0.hdslb.com/bfs/archive/x.jpg@10w_10h.jpg", 200, 112), 0);
    CHECK_EQ_INT(strcmp(url2, "https://i0.hdslb.com/bfs/archive/x.jpg@200w_112h_1c.jpg"), 0);
    char url3[256];
    CHECK_EQ_INT(img_url_cover(url3, sizeof url3, "//i0.hdslb.com/bfs/archive/x.jpg", 75, 42), 0);
    CHECK_EQ_INT(strcmp(url3, "https://i0.hdslb.com/bfs/archive/x.jpg@75w_42h_1c.jpg"), 0);
    CHECK_EQ_INT(img_url_cover(url, sizeof url, "https://i0.hdslb.com/bfs/archive/x.jpg", 0, 112), -2);
    CHECK_EQ_INT(img_url_cover(url, 8, "https://i0.hdslb.com/bfs/archive/x.jpg", 200, 112), -1);

    /* 256 px 灰度渐变抖动测试（非饱和钳位区 [8..247]，消除 0/255 边界截断） */
    uint8_t bgra[256 * 4 * 4];
    uint8_t base_r5[256];
    uint16_t out565[256 * 4];
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 256; ++x) {
            uint8_t v = (uint8_t)x;
            uint8_t *p = bgra + (y * 256 + x) * 4;
            p[0] = v; p[1] = v; p[2] = v; p[3] = 255;
            if (y == 0) base_r5[x] = (uint8_t)(v >> 3);
        }
    }
    int run_max_before = max_run_u8(base_r5 + 8, 240);
    CHECK_EQ_INT(run_max_before, 8);
    CHECK_EQ_INT(dt_bgra_565(bgra, 256, 4, 256 * 4, out565, 0), 0);
    int run_max_after = 0;
    for (int y = 0; y < 4; ++y) {
        int r = max_run_u16(out565 + y * 256 + 8, 240);
        if (r > run_max_after) run_max_after = r;
    }
    CHECK(run_max_after <= 2);
    printf("[PASS] dither run_max=%d baseline=%d\n", run_max_after, run_max_before);

    /* 3 张测试图主色提取，验证 V 落 [0.20, 0.60]（允许整数舍入 ±0.01） */
    uint8_t img_a[16 * 16 * 4], img_b[16 * 16 * 4], img_c[16 * 16 * 4];
    for (int i = 0; i < 16 * 16; ++i) {
        img_a[i * 4 + 0] = 153; img_a[i * 4 + 1] = 114; img_a[i * 4 + 2] = 251; img_a[i * 4 + 3] = 255;
        img_b[i * 4 + 0] = 40;  img_b[i * 4 + 1] = 30;  img_b[i * 4 + 2] = 10;  img_b[i * 4 + 3] = 255;
        img_c[i * 4 + 0] = 128; img_c[i * 4 + 1] = 128; img_c[i * 4 + 2] = 128; img_c[i * 4 + 3] = 255;
    }
    uint32_t c1 = 0, c2 = 0, c3 = 0;
    CHECK_EQ_INT(img_dominant_color(img_a, 16, 16, 64, &c1), 0);
    CHECK_EQ_INT(img_dominant_color(img_b, 16, 16, 64, &c2), 0);
    CHECK_EQ_INT(img_dominant_color(img_c, 16, 16, 64, &c3), 0);
    CHECK_EQ_INT(c3, th_rgb(TH_CARD));
    CHECK(rgb888_v(c1) >= 0.19 && rgb888_v(c1) <= 0.61);
    CHECK(rgb888_v(c2) >= 0.19 && rgb888_v(c2) <= 0.61);
    printf("[PASS] img_dominant_color 3/3 c1=0x%06x(V=%.2f) c2=0x%06x(V=%.2f) c3=0x%06x\n",
           c1, rgb888_v(c1), c2, rgb888_v(c2), c3);
}
