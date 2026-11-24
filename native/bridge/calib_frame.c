#include "bridge/calib_frame.h"

#include <string.h>

/* 背景色 #0D0E12（与 manifest / app.json 的 backgroundColor 一致） */
#define BG_B 0x12
#define BG_G 0x0E
#define BG_R 0x0D

/* BGRA8888 写入（C-14：与 ARM 小端 Skia kN32_SkColorType 匹配） */
static void px(unsigned char *bgra, int w, int x, int y,
               unsigned char b, unsigned char g, unsigned char r)
{
    unsigned char *p = bgra + (((size_t)y * (size_t)w) + (size_t)x) * 4u;
    p[0] = b;
    p[1] = g;
    p[2] = r;
    p[3] = 255;
}

int calib_frame_draw(unsigned char *bgra, int w, int h)
{
    int x, y, i, n;

    if (!bgra || w <= 0 || h <= 0) return -1;

    /* 背景：逐像素填 BGRA（memset 无法表达非 0 背景色） */
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            px(bgra, w, x, y, BG_B, BG_G, BG_R);
        }
    }

    /* 绘制顺序很关键：先图案、最后画边框。
     * 否则对角线/十字的端点会盖掉四角像素（(0,0)、(w-1,0) 等），
     * 使"四边 1px 红框完整贴边"的判据（PLAN T1.2 验证）在第一行就失败。 */

    /* 两条绿色对角线：非等比拉伸时会出现梯形/断口 */
    n = (w < h) ? w : h;
    for (i = 0; i < n; i++) {
        int dx = i * w / n;
        int dy = i * h / n;
        px(bgra, w, dx, dy, 0, 255, 0);
        px(bgra, w, w - 1 - dx, dy, 0, 255, 0);
    }

    /* 中心横竖白十字 */
    for (x = 0; x < w; x++) px(bgra, w, x, h / 2, 255, 255, 255);
    for (y = 0; y < h; y++) px(bgra, w, w / 2, y, 255, 255, 255);

    /* 四边 1px 贴边红框（最后画，保证四角与整条边连续为红） */
    for (x = 0; x < w; x++) {
        px(bgra, w, x, 0, 0, 0, 255);
        px(bgra, w, x, h - 1, 0, 0, 255);
    }
    for (y = 0; y < h; y++) {
        px(bgra, w, 0, y, 0, 0, 255);
        px(bgra, w, w - 1, y, 0, 0, 255);
    }
    return 0;
}

int calib_frame_get_px(const unsigned char *bgra, int w, int h, int x, int y,
                       int *b, int *g, int *r)
{
    const unsigned char *p;

    if (!bgra || w <= 0 || h <= 0) return -1;
    if (x < 0 || y < 0 || x >= w || y >= h) return -1;
    p = bgra + (((size_t)y * (size_t)w) + (size_t)x) * 4u;
    if (b) *b = p[0];
    if (g) *g = p[1];
    if (r) *r = p[2];
    return 0;
}

int calib_frame_mark(unsigned char *bgra, int w, int h, int x, int y, int phase)
{
    int i;
    unsigned char r, g, b;
    const int arm = 7;

    if (!bgra || w <= 0 || h <= 0) return -1;
    if (x < 0 || y < 0 || x >= w || y >= h) return -1;

    /* down=红 move=黄 up=绿：一眼能看出事件类型 */
    if (phase == 0)      { r = 255; g = 0;   b = 0; }
    else if (phase == 1) { r = 255; g = 255; b = 0; }
    else                 { r = 0;   g = 255; b = 0; }

    for (i = -arm; i <= arm; i++) {
        int hx = x + i;
        int hy = y + i;
        if (hx >= 0 && hx < w) px(bgra, w, hx, y, b, g, r);
        if (hy >= 0 && hy < h) px(bgra, w, x, hy, b, g, r);
    }
    /* 中心 3x3 实心，便于在 640x172 上肉眼定位 */
    for (i = -1; i <= 1; i++) {
        int hx, hy;
        for (hy = -1; hy <= 1; hy++) {
            hx = x + i;
            if (hx >= 0 && hx < w && y + hy >= 0 && y + hy < h) {
                px(bgra, w, hx, y + hy, b, g, r);
            }
        }
    }
    return 0;
}
