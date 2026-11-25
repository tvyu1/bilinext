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

    /* 恢复 640x172 以免影响后续测试 */
    lm_update(640, 172);
}
