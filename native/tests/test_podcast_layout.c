#include "test_main.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "bridge/lifecycle.h"
#include "bili_sdk/api_player.h"

#include <string.h>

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

    /* 3. v1.0.7: 离线缓存 PlayConfig -> last_config 交接 & 返回键完整退出播客 */
    {
        PlayConfig off_cfg, got_cfg;
        memset(&off_cfg, 0, sizeof off_cfg);
        memset(&got_cfg, 0, sizeof got_cfg);
        off_cfg.src_kind = 1;
        off_cfg.has_video = 1;
        off_cfg.start_ms = 42000;
        snprintf(off_cfg.audio_url, sizeof off_cfg.audio_url, "/userdisk/bilipen/cache/BV1off/1001/audio.m4s");
        snprintf(off_cfg.video_url, sizeof off_cfg.video_url, "/userdisk/bilipen/cache/BV1off/1001/video.m4s");

        bs_play_clear_last_config();
        CHECK_EQ_INT(bs_play_last_config_for("BV1off", 1001, &got_cfg), -1);

        bs_play_set_last_config("BV1off", 1001, &off_cfg);
        CHECK_EQ_INT(bs_play_last_config_for("BV1off", 1001, &got_cfg), 0);
        CHECK_EQ_INT(got_cfg.src_kind, 1);
        CHECK_EQ_INT((int)got_cfg.start_ms, 42000);
        CHECK(strcmp(got_cfg.audio_url, off_cfg.audio_url) == 0);

        /* 模拟从离线视频进入播客 -> 物理返回键应调用 pg_podcast_exit() 而非仅切页 */
        ui_show(PAGE_PLAYER);
        CHECK_EQ_INT(pg_podcast_enter_cfg(&got_cfg), 0);
        ui_show(PAGE_PODCAST);
        CHECK_EQ_INT(pg_podcast_is_active(), 1);
        CHECK_EQ_INT(ls_is_podcast_mode(), 1);

        CHECK_EQ_INT(ui_handle_back(), 1);
        CHECK_EQ_INT(ui_current(), PAGE_PLAYER);
        CHECK_EQ_INT(pg_podcast_is_active(), 0);
        CHECK_EQ_INT(ls_is_podcast_mode(), 0);

        /* PGC 番剧 ep_<ep_id> 键同样支持 last_config 存取 */
        bs_play_set_last_config("ep_8888", 9999, &off_cfg);
        CHECK_EQ_INT(bs_play_last_config_for("ep_8888", 9999, &got_cfg), 0);
        bs_play_clear_last_config();
    }
}
