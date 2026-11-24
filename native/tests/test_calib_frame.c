/* T1.2：calib_frame 单测——在宿主上直接做"逐像素四边核对"，
 * 与 PLAN 里真机 PIL 检查等价，但不需要设备即可回归。 */
#include <stdlib.h>
#include <string.h>

#include "test_main.h"
#include "bridge/calib_frame.h"

#define TW 640
#define TH 172

static unsigned char g_buf[TW * TH * 4];

void test_calib_frame(void)
{
    int x, y, b, g, r, ok;
    int bad;

    /* 参数校验 */
    CHECK_EQ_INT(calib_frame_draw(NULL, TW, TH), -1);
    CHECK_EQ_INT(calib_frame_draw(g_buf, 0, TH), -1);
    CHECK_EQ_INT(calib_frame_draw(g_buf, TW, -1), -1);

    CHECK_EQ_INT(calib_frame_draw(g_buf, TW, TH), 0);

    /* 四边必须整条为红（r=255,g=0,b=0）——任何拉伸/裁切都会破坏其中一条 */
    bad = 0;
    for (x = 0; x < TW; x++) {
        if (calib_frame_get_px(g_buf, TW, TH, x, 0, &b, &g, &r) != 0 || r != 255 || g != 0 || b != 0) bad++;
        if (calib_frame_get_px(g_buf, TW, TH, x, TH - 1, &b, &g, &r) != 0 || r != 255 || g != 0 || b != 0) bad++;
    }
    CHECK_EQ_INT(bad, 0);
    bad = 0;
    for (y = 0; y < TH; y++) {
        if (calib_frame_get_px(g_buf, TW, TH, 0, y, &b, &g, &r) != 0 || r != 255 || g != 0 || b != 0) bad++;
        if (calib_frame_get_px(g_buf, TW, TH, TW - 1, y, &b, &g, &r) != 0 || r != 255 || g != 0 || b != 0) bad++;
    }
    CHECK_EQ_INT(bad, 0);

    /* 四角也必须是红（防止图案端点覆盖边框——这是绘制顺序的回归点） */
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, 0, 0, &b, &g, &r), 0);
    CHECK(r == 255 && g == 0 && b == 0);
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW - 1, TH - 1, &b, &g, &r), 0);
    CHECK(r == 255 && g == 0 && b == 0);

    /* 中心十字：中心点与其左/上邻点应为白（中心行/列） */
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW / 2, TH / 2, &b, &g, &r), 0);
    CHECK(r == 255 && g == 255 && b == 255);
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW / 2 - 5, TH / 2, &b, &g, &r), 0);
    CHECK(r == 255 && g == 255 && b == 255);
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW / 2, TH / 2 - 5, &b, &g, &r), 0);
    CHECK(r == 255 && g == 255 && b == 255);

    /* 对角线：取四分之一处，应为绿（r=0,g=255,b=0） */
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW / 4, TH / 4, &b, &g, &r), 0);
    CHECK(r == 0 && g == 255 && b == 0);
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW - 1 - TW / 4, TH / 4, &b, &g, &r), 0);
    CHECK(r == 0 && g == 255 && b == 0);

    /* 背景：#0D0E12 且不透明（取一个远离所有图案的点） */
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, 100, 30, &b, &g, &r), 0);
    ok = (r == 0x0D && g == 0x0E && b == 0x12);
    CHECK(ok);
    CHECK_EQ_INT(g_buf[(30 * TW + 100) * 4 + 3], 255);

    /* 越界访问必须安全失败 */
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, -1, 0, &b, &g, &r), -1);
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, TW, 0, &b, &g, &r), -1);
    CHECK_EQ_INT(calib_frame_get_px(g_buf, TW, TH, 0, TH, &b, &g, &r), -1);
}
