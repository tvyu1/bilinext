#include <stdio.h>

#include "test_main.h"

/* 全局断言计数（声明见 test_main.h）。 */
int g_fail = 0;
int g_total = 0;

int main(void)
{
    /* 用例按注册顺序执行；新增用例时在此追加调用（并同步 test_main.h 的声明）。 */
    test_clamp();
    test_json_lite();
    test_probe();
    test_calib_frame();
    test_frame_pool();
    test_lifecycle();
    test_probe_map_touch();
    test_play_config();
    test_audio_clock();
    test_av_sync();
    test_perf_stat();
    test_layout_metrics();
    test_danmaku();
    test_layout_ui();
    test_card_fit();
    test_player_bar();
    test_search_layout();
    test_gesture_map();
    test_wbi();
    test_api_convert();

    printf("HOST TESTS: %d checks, %d failed\n", g_total, g_fail);
    return g_fail ? 1 : 0;
}
