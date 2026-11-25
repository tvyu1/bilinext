#include "test_main.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/dither.h"
#include "ui_lvgl/font_atlas.h"

void test_layout_ui(void)
{
    int x = 0, y = 0, w = 0, h = 0;

    lm_update(640, 172);
    const LayoutMetrics *m = lm_get();
    CHECK_EQ_INT(m->navW, 44);
    CHECK_EQ_INT(m->pad, 8);
    CHECK_EQ_INT(m->barH, 22);
    CHECK_EQ_INT(m->topH, 40);
    CHECK_EQ_INT(m->cardH, 156);
    CHECK_EQ_INT(m->coverH, 100);
    CHECK_EQ_INT(m->cardW, 178);
    CHECK_EQ_INT(m->fontTitle, 13);
    CHECK_EQ_INT(m->fontBody, 12);
    CHECK_EQ_INT(m->fontMeta, 10);

    /* 回归 T2.5 金值 */
    CHECK_EQ_INT(m->videoW, 306);
    CHECK_EQ_INT(m->videoH, 172);
    CHECK_EQ_INT(lm_video_rect(2, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0);
    CHECK_EQ_INT(y, 0);
    CHECK_EQ_INT(w, 640);
    CHECK_EQ_INT(h, 172);

    /* 主题五色与越界兜底 */
    CHECK_EQ_INT(th_rgb(TH_BG), 0x0D0E12u);
    CHECK_EQ_INT(th_rgb(TH_CARD), 0x181A22u);
    CHECK_EQ_INT(th_rgb(TH_BORDER), 0x282C38u);
    CHECK_EQ_INT(th_rgb(TH_ACCENT), 0xFB7299u);
    CHECK_EQ_INT(th_rgb(TH_INFO), 0x00AEECu);
    CHECK_EQ_INT(th_rgb(-1), 0x0D0E12u);
    CHECK_EQ_INT(th_rgb(TH_COUNT), 0x0D0E12u);

    /* Bayer 4x4 抖动 */
    dt_bayer4_init();
    CHECK_EQ_INT(dt_bayer4_at(0, 0), 0);
    CHECK_EQ_INT(dt_bayer4_at(0, 3), 15);
    CHECK_EQ_INT(dt_rgb565(0, 0, 255, 255, 255), 0xFFFFu);

    /* 图集预算 */
    CHECK_EQ_INT(fa_set_budget(2 * 1024 * 1024), 0);
    CHECK_EQ_INT(fa_set_budget(0), -1);
}
