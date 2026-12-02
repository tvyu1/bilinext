#ifndef TESTS_TEST_MAIN_H
#define TESTS_TEST_MAIN_H

#include <stdio.h>

/* 全局计数：由 test_main.c 定义，所有用例共享。 */
extern int g_fail, g_total;

/*
 * 断言宏（宿主单测骨架，勿在用例里自行 printf 计数）：
 * 失败时打印 "FAIL 文件:行  表达式"，并累加 g_fail；每次断言都累加 g_total。
 */
#define CHECK(cond)                                                       \
    do {                                                                  \
        ++g_total;                                                        \
        if (!(cond)) {                                                    \
            ++g_fail;                                                     \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                 \
    } while (0)

#define CHECK_EQ_INT(a, b)                                                \
    do {                                                                  \
        long long lm_a_ = (long long)(a);                                  \
        long long lm_b_ = (long long)(b);                                  \
        ++g_total;                                                        \
        if (lm_a_ != lm_b_) {                                             \
            ++g_fail;                                                     \
            printf("FAIL %s:%d  %s == %s  (a=%lld, b=%lld)\n",            \
                   __FILE__, __LINE__, #a, #b, lm_a_, lm_b_);             \
        }                                                                 \
    } while (0)

/* 用例声明：新增用例时在此加一行声明，并在 test_main.c 的 main 里调用一次。 */
void test_clamp(void);
void test_json_lite(void);
void test_probe(void);
void test_calib_frame(void);
void test_frame_pool(void);
void test_lifecycle(void);
void test_probe_map_touch(void);
void test_play_config(void);
void test_audio_clock(void);
void test_av_sync(void);
void test_perf_stat(void);
void test_layout_metrics(void);
void test_danmaku(void);
void test_layout_ui(void);
void test_card_fit(void);
void test_player_bar(void);
void test_search_layout(void);
void test_search_history(void);
void test_gesture_map(void);
void test_wbi(void);
void test_api_convert(void);
void test_image_url(void);
void test_sprite_preview(void);
void test_podcast_layout(void);
void test_cache_store(void);
void test_subtitle(void);
void test_nav_icons(void);

#endif /* TESTS_TEST_MAIN_H */
