#include "test_main.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/layout_metrics.h"

void test_player_bar(void)
{
    lm_update(640, 172);

    pg_player_set_progress(30000, 120000);
    CHECK_EQ_INT(pg_player_bar_ratio_q10(), 256);

    pg_player_set_progress(-5, 0);
    CHECK_EQ_INT(pg_player_bar_ratio_q10(), 0);

    pg_player_set_progress(200000, 120000);
    CHECK_EQ_INT(pg_player_bar_ratio_q10(), 1024);

    int x = 0, y = 0, w = 0, h = 0;
    CHECK_EQ_INT(pg_player_video_rect(&x, &y, &w, &h), 0);
    CHECK_EQ_INT(w, 306);
    CHECK_EQ_INT(h, 172);
}
