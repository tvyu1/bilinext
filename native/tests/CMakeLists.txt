cmake_minimum_required(VERSION 3.16)
project(bili_host_tests C)

# 宿主单测：用系统 gcc 独立构建，不链接 LVGL / FFmpeg / QuickJS，也不使用 ARM 交叉工具链。
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 约定：后续任务新增用例时只往 TEST_SRC 追加一行，不重建骨架。
set(TEST_SRC
    test_main.c
    test_clamp.c
    test_json_lite.c
    test_probe.c
    test_calib_frame.c
    test_frame_pool.c
    test_lifecycle.c
    test_touch.c
    test_play_config.c
    test_audio_clock.c
    test_av_sync.c
    test_perf_stat.c
    test_layout_metrics.c
    test_danmaku.c
    test_layout_ui.c
    test_card_fit.c
    test_player_bar.c
    test_search_layout.c
    test_search_history.c
    test_gesture_map.c
    test_wbi.c
    test_api_convert.c
    test_image_url.c
    test_sprite_preview.c
    test_podcast_layout.c
    test_cache_store.c
    test_subtitle.c
    test_nav_icons.c
    ../common/app_prefs.c
    ../common/json_lite.c
    ../common/log_util.c
    ../bridge/probe.c
    ../bridge/calib_frame.c
    ../bridge/frame_pool.c
    ../bridge/lifecycle.c
    ../bridge/action_queue.c
    ../bridge/touch_evdev.c
    ../player/play_config.c
    ../player/audio_clock.c
    ../player/av_sync.c
    ../player/perf_stat.c
    ../player/danmaku.c
    ../player/subtitle.c
    ../player/viewport.c
    ../player/dm_seg.pb.c
    ../ui_lvgl/layout_metrics.c
    ../ui_lvgl/theme.c
    ../ui_lvgl/dither.c
    ../ui_lvgl/font_atlas.c
    ../ui_lvgl/ui_shell.c
    ../ui_lvgl/nav_icons.c
    ../ui_lvgl/page_home.c
    ../ui_lvgl/page_player.c
    ../ui_lvgl/page_search.c
    ../ui_lvgl/page_space.c
    ../ui_lvgl/sprite_preview.c
    ../ui_lvgl/page_podcast.c
    ../ui_lvgl/app_controller.c
    ../ui_lvgl/gesture.c
    ../bili_sdk/wbi.c
    ../bili_sdk/api_player.c
    ../bili_sdk/api_feed.c
    ../bili_sdk/api_interact.c
    ../bili_sdk/api_search.c
    ../bili_sdk/search_history.c
    ../bili_sdk/dislike_store.c
    ../bili_sdk/api_space.c
    ../bili_sdk/api_pgc.c
    ../bili_sdk/image_url.c
    ../bili_sdk/cache_store.c
    ../third_party/src/nanopb-0.4.9.3/pb_common.c
    ../third_party/src/nanopb-0.4.9.3/pb_decode.c
)

add_executable(host_tests ${TEST_SRC})
target_compile_definitions(host_tests PRIVATE HOST_TEST=1)

# native/ 作为 include 根，使 #include "common/clamp.h" 能解析。
target_include_directories(host_tests PRIVATE ../ ../third_party/src/nanopb-0.4.9.3 ../third_party/headers/sqlite3 ../third_party/headers/openssl)

if(NOT WIN32)
    find_library(SQLITE3_HOST_LIB NAMES sqlite3 libsqlite3.so.0 PATHS /usr/lib/x86_64-linux-gnu /usr/lib REQUIRED)
    target_link_libraries(host_tests PRIVATE m crypto "${SQLITE3_HOST_LIB}")
endif()

# T1.3：帧池并发单测需要 pthread
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
target_link_libraries(host_tests PRIVATE Threads::Threads)
