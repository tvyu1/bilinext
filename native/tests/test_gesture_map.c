#include "test_main.h"
#include "ui_lvgl/gesture.h"
#include "ui_lvgl/layout_metrics.h"

#include <stdio.h>

void test_gesture_map(void)
{
    GsResult r;
    lm_update(640, 172);
    gs_set_bounds(640, 172, 400);

    /* 1. 顶部避让：ly < max(18, H*0.10) 且下滑 -> GS_PASS_SYS */
    gs_set_start_values(50, 50);
    gs_set_hold_ms(0);
    CHECK_EQ_INT(gs_handle(100, 8, 1, 0, 20, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_PASS_SYS);
    printf("GS_CASE ok name=top_guard\n");

    /* 2. 左半屏上滑调亮：dy == -H/2 -> +50 */
    gs_set_start_values(40, 50);
    CHECK_EQ_INT(gs_handle(100, 86, 1, 0, -86, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_BRIGHT);
    CHECK_EQ_INT(r.value, 90);
    printf("GS_CASE ok name=bright_up\n");

    /* 3. 左半屏下滑调暗：dy == +H/2 -> -50 */
    gs_set_start_values(80, 50);
    CHECK_EQ_INT(gs_handle(100, 86, 1, 0, 86, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_BRIGHT);
    CHECK_EQ_INT(r.value, 30);
    printf("GS_CASE ok name=bright_down\n");

    /* 4. 右半屏上滑音量+：dy == -H/2 -> +50 */
    gs_set_start_values(50, 30);
    CHECK_EQ_INT(gs_handle(480, 86, 1, 0, -86, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_VOLUME);
    CHECK_EQ_INT(r.value, 80);
    printf("GS_CASE ok name=volume_up\n");

    /* 5. 右半屏下滑音量-：dy == +H/2 -> -50 */
    gs_set_start_values(50, 60);
    CHECK_EQ_INT(gs_handle(480, 86, 1, 0, 86, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_VOLUME);
    CHECK_EQ_INT(r.value, 10);
    printf("GS_CASE ok name=volume_down\n");

    /* 6. 左右分界：x=319 归左半屏(亮度), x=320 归右半屏(音量) */
    gs_set_start_values(50, 50);
    CHECK_EQ_INT(gs_handle(319, 86, 1, 0, -43, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_BRIGHT);
    CHECK_EQ_INT(gs_handle(320, 86, 1, 0, -43, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_VOLUME);
    printf("GS_CASE ok name=lr_split\n");

    /* 7. 横向拖拽 seek：dx == W/2 -> total_ms/2 */
    CHECK_EQ_INT(gs_handle(400, 86, 1, 320, 0, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_SEEK);
    CHECK_EQ_INT(r.delta_ms, 60000);
    printf("GS_CASE ok name=seek_horiz\n");

    /* 8. 长按右半屏进入 2.0x 倍速 */
    gs_set_hold_ms(450);
    CHECK_EQ_INT(gs_handle(480, 86, 1, 0, 0, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_SPEED);
    CHECK_EQ_INT(r.value, 200);
    printf("GS_CASE ok name=speed_enter\n");

    /* 9. 抬指退出倍速回 1.0x */
    CHECK_EQ_INT(gs_handle(480, 86, 2, 0, 0, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_SPEED);
    CHECK_EQ_INT(r.value, 100);
    printf("GS_CASE ok name=speed_exit\n");

    /* 10. 长按左半屏触发听播客入口（不触发亮度） */
    gs_set_hold_ms(450);
    CHECK_EQ_INT(gs_handle(100, 86, 1, 0, 0, 120000, &r), 0);
    CHECK_EQ_INT(r.action, GS_PODCAST);
    printf("GS_CASE ok name=podcast_long\n");

    printf("GS_PASS 10/10\n");
}
