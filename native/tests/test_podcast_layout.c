#include "test_main.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/layout_metrics.h"
#include "bridge/lifecycle.h"

void test_podcast_layout(void)
{
    /* 1. 三档分辨率封面正方形边长 round(H * 0.72) */
    lm_update(640, 172);
    int c172 = pg_podcast_cover_side();
    CHECK_EQ_INT(c172, 124);
    CHECK(c172 < 172);

    lm_update(800, 240);
    int c240 = pg_podcast_cover_side();
    CHECK_EQ_INT(c240, 173);
    CHECK(c240 < 240);

    lm_update(960, 270);
    int c270 = pg_podcast_cover_side();
    CHECK_EQ_INT(c270, 194);
    CHECK(c270 < 270);

    /* 2. 受控息屏状态机切换 */
    ls_reset();
    CHECK_EQ_INT(ls_boot(), 0);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), -1); /* 非播客禁止 */

    CHECK_EQ_INT(pg_podcast_enter(12345LL, 67890LL), 0);
    CHECK_EQ_INT(pg_podcast_is_active(), 1);
    CHECK_EQ_INT(ls_is_podcast_mode(), 1);
    CHECK_EQ_INT(pg_podcast_screen_off(), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 1);
    CHECK_EQ_INT(ls_render_allowed(), 0);

    CHECK_EQ_INT(pg_podcast_wake(), 0);
    CHECK_EQ_INT(ls_render_allowed(), 1);

    CHECK_EQ_INT(pg_podcast_set_timer(15), 0);
    CHECK_EQ_INT(pg_podcast_set_timer(-1), -1);

    CHECK_EQ_INT(pg_podcast_exit(), 0);
    CHECK_EQ_INT(pg_podcast_is_active(), 0);
    CHECK_EQ_INT(ls_is_podcast_mode(), 0);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), -1);
}
