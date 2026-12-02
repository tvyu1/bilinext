#include <stdio.h>
#include <string.h>

#include "test_main.h"

/* 全局断言计数（声明见 test_main.h）。 */
int g_fail = 0;
int g_total = 0;

int main(int argc, char **argv)
{
    const char *filter = NULL;
    if (argc >= 3 && strcmp(argv[1], "--filter") == 0) {
        filter = argv[2];
    }

    if (filter) {
        if (strcmp(filter, "image_url") == 0) test_image_url();
        else if (strcmp(filter, "sprite") == 0) test_sprite_preview();
        else if (strcmp(filter, "podcast") == 0) test_podcast_layout();
        else if (strcmp(filter, "cache") == 0) test_cache_store();
        else if (strcmp(filter, "subtitle") == 0) test_subtitle();
        else if (strcmp(filter, "nav_icons") == 0) test_nav_icons();
        else if (strcmp(filter, "search_history") == 0) test_search_history();
        else if (strcmp(filter, "search_layout") == 0) test_search_layout();
        else {
            printf("UNKNOWN FILTER: %s\n", filter);
            return 2;
        }
        printf("HOST TESTS [%s]: %d checks, %d failed\n", filter, g_total, g_fail);
        return g_fail ? 1 : 0;
    }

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
    test_search_history();
    test_gesture_map();
    test_wbi();
    test_api_convert();
    test_image_url();
    test_sprite_preview();
    test_podcast_layout();
    test_cache_store();
    test_subtitle();
    test_nav_icons();

    printf("HOST TESTS: %d checks, %d failed\n", g_total, g_fail);
    return g_fail ? 1 : 0;
}
