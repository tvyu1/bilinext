#include "test_main.h"
#include "ui_lvgl/layout_metrics.h"

void test_layout_metrics(void)
{
    int x = -1, y = -1, w = -1, h = -1;

    lm_update(640, 172);
    CHECK_EQ_INT(lm_get()->videoW, 306);
    CHECK_EQ_INT(lm_get()->videoH, 172);
    CHECK_EQ_INT(lm_get()->dmFont, 14);
    CHECK(lm_get()->trackCount >= 4 && lm_get()->trackCount <= 8);

    /* mode 0 工作台 */
    CHECK_EQ_INT(lm_video_rect(0, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0);
    CHECK_EQ_INT(y, 0);
    CHECK_EQ_INT(w, 306);
    CHECK_EQ_INT(h, 172);

    /* mode 1 影院 fit */
    CHECK_EQ_INT(lm_video_rect(1, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(w, 306);
    CHECK_EQ_INT(h, 172);
    CHECK_EQ_INT(x, (640 - 306) / 2);
    CHECK_EQ_INT(y, 0);

    /* mode 2 影院 crop */
    CHECK_EQ_INT(lm_video_rect(2, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0);
    CHECK_EQ_INT(y, 0);
    CHECK_EQ_INT(w, 640);
    CHECK_EQ_INT(h, 172);

    /* Pro 分辨率金值 */
    lm_update(640, 320);
    CHECK_EQ_INT(lm_get()->videoW, 346);
    CHECK_EQ_INT(lm_get()->videoH, 195);

    /* A7 Pro 1020x240 适配校验 */
    lm_update(1020, 240);
    CHECK_EQ_INT(lm_get()->W, 1020);
    CHECK_EQ_INT(lm_get()->H, 240);
    CHECK_EQ_INT(lm_get()->videoW, 427);
    CHECK_EQ_INT(lm_get()->videoH, 240);
    CHECK_EQ_INT(lm_get()->navW, 61);
    CHECK_EQ_INT(lm_get()->barH, 31);
    CHECK_EQ_INT(lm_get()->cardW, 249);
    CHECK_EQ_INT(lm_get()->coverH, 140);
    CHECK_EQ_INT(lm_get()->fontTitle, 18);
    CHECK_EQ_INT(lm_get()->fontBody, 17);
    CHECK_EQ_INT(lm_get()->fontMeta, 14);
    CHECK_EQ_INT(lm_get()->dmFont, 19);
    CHECK_EQ_INT(lm_get()->trackCount, 7);

    /* A6PRO 560x170 适配校验 */
    lm_update(560, 170);
    CHECK_EQ_INT(lm_get()->W, 560);
    CHECK_EQ_INT(lm_get()->H, 170);
    CHECK_EQ_INT(lm_get()->videoW, 302);
    CHECK_EQ_INT(lm_get()->videoH, 170);
    CHECK_EQ_INT(lm_get()->navW, 43);
    CHECK_EQ_INT(lm_get()->barH, 22);
    CHECK_EQ_INT(lm_get()->cardW, 176);
    CHECK_EQ_INT(lm_get()->coverH, 99);
    CHECK_EQ_INT(lm_get()->fontTitle, 13);
    CHECK_EQ_INT(lm_get()->fontBody, 12);
    CHECK_EQ_INT(lm_get()->fontMeta, 10);
    CHECK_EQ_INT(lm_get()->dmFont, 14);
    CHECK_EQ_INT(lm_get()->trackCount, 7);
    CHECK_EQ_INT(lm_video_rect(0, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0); CHECK_EQ_INT(y, 0); CHECK_EQ_INT(w, 302); CHECK_EQ_INT(h, 170);
    CHECK_EQ_INT(lm_video_rect(1, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 129); CHECK_EQ_INT(y, 0); CHECK_EQ_INT(w, 302); CHECK_EQ_INT(h, 170);
    CHECK_EQ_INT(lm_video_rect(2, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0); CHECK_EQ_INT(y, 0); CHECK_EQ_INT(w, 560); CHECK_EQ_INT(h, 170);

    /* 恢复 640x172 以免影响后续测试 */
    lm_update(640, 172);
}
