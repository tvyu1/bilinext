/* T1.3 / T3.9：生命周期状态机与动作队列单测（C-43 迁移表回归）。 */
#include "test_main.h"
#include "bridge/lifecycle.h"
#include "bridge/action_queue.h"

#include <string.h>

static int g_ks_on_cnt = 0;
static int g_ks_release_cnt = 0;
static int g_ao_stop_cnt = 0;
static int g_to_stop_cnt = 0;

static int mock_keep_screen(int on)
{
    if (on) g_ks_on_cnt++;
    else g_ks_release_cnt++;
    return 0;
}
static void mock_ao_stop(void) { g_ao_stop_cnt++; }
static void mock_to_stop(void) { g_to_stop_cnt++; }

void test_lifecycle(void)
{
    /* 1) 初值：DESTROY（尚未 init），任何迁移都非法 */
    ls_reset();
    CHECK_EQ_INT((int)ls_current(), (int)LS_APP_DESTROY);
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), -1);
    CHECK_EQ_INT((int)ls_current(), (int)LS_APP_DESTROY);
    CHECK_EQ_INT(ls_audio_allowed(), 0);
    CHECK_EQ_INT(ls_render_allowed(), 0);

    /* 2) init 路径：reset 后走唯一重建入口 ls_boot 置 SHOW；同态回调幂等 */
    ls_reset();
    CHECK_EQ_INT(ls_boot(), 0);
    CHECK_EQ_INT((int)ls_current(), (int)LS_APP_SHOW);
    CHECK_EQ_INT(ls_render_allowed(), 1);
    CHECK_EQ_INT(ls_audio_allowed(), 1);
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), 0);

    /* 3) 非播客模式：SHOW 不可直接进 SCREEN_OFF_AUDIO */
    ls_set_podcast_mode(0);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), -1);
    CHECK_EQ_INT((int)ls_current(), (int)LS_APP_SHOW);

    /* 4) SHOW -> HIDE：渲染与音频都必须立刻关闭（C-32 铁律） */
    CHECK_EQ_INT(ls_transition(LS_APP_HIDE), 0);
    CHECK_EQ_INT(ls_render_allowed(), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 0);
    /* HIDE 不能直接进 SCREEN_OFF_AUDIO（必须先回前台） */
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), -1);

    /* 5) HIDE -> SHOW 恢复 */
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), 0);
    CHECK_EQ_INT(ls_render_allowed(), 1);

    /* 6) SHOW -> PAUSED：停音频；前台 UI 仍需响应“继续/返回/进度拖拽”，保持渲染放行 */
    CHECK_EQ_INT(ls_transition(LS_PAUSED), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 0);
    CHECK_EQ_INT(ls_render_allowed(), 1);

    /* 7) 播客模式下 PAUSED -> SCREEN_OFF_AUDIO：允许，且音频存活、渲染关闭 */
    ls_set_podcast_mode(1);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 1);
    CHECK_EQ_INT(ls_render_allowed(), 0);

    /* 8) 播客模式下 SHOW -> SCREEN_OFF_AUDIO 也允许 */
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), 0);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 1);

    /* 9) 从 SCREEN_OFF_AUDIO 回 PAUSED / SHOW / HIDE 均允许 */
    CHECK_EQ_INT(ls_transition(LS_PAUSED), 0);
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), 0);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), 0);
    CHECK_EQ_INT(ls_transition(LS_APP_HIDE), 0);

    /* 10) DESTROY 之后一切迁移非法，必须先 reset（init） */
    ls_reset();
    ls_transition(LS_APP_SHOW);
    CHECK_EQ_INT(ls_transition(LS_APP_DESTROY), 0);
    CHECK_EQ_INT((int)ls_current(), (int)LS_APP_DESTROY);
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), -1);
    CHECK_EQ_INT(ls_transition(LS_APP_HIDE), -1);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), -1);
    /* DESTROY 下 ls_boot 是唯一合法重建入口（其余迁移一律 -1，见上） */
    CHECK_EQ_INT(ls_boot(), 0);
    CHECK_EQ_INT((int)ls_current(), (int)LS_APP_SHOW);
    CHECK_EQ_INT(ls_transition(LS_APP_DESTROY), 0);

    /* 11) 非法枚举值 */
    ls_reset();
    ls_transition(LS_APP_SHOW);
    CHECK_EQ_INT(ls_transition((LifecycleState)99), -1);
    CHECK_EQ_INT(ls_transition((LifecycleState)-1), -1);

    /* 12) T3.9: SHOW 允许开启防息屏，PAUSED/HIDE 同步释放 */
    g_ks_on_cnt = 0;
    g_ks_release_cnt = 0;
    g_ao_stop_cnt = 0;
    g_to_stop_cnt = 0;
    ls_reset();
    ls_set_hooks(mock_keep_screen, mock_ao_stop, mock_to_stop);
    CHECK_EQ_INT(ls_boot(), 0);
    CHECK_EQ_INT(ls_set_keep_screen_on(1), 0);
    CHECK_EQ_INT(g_ks_on_cnt, 1);
    CHECK_EQ_INT(ls_transition(LS_PAUSED), 0);
    CHECK_EQ_INT(g_ks_release_cnt, 1);
    CHECK_EQ_INT(ls_set_keep_screen_on(1), -1); /* 暂停态禁止开启常亮 */
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), 0);
    CHECK_EQ_INT(ls_transition(LS_APP_HIDE), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 0);
    CHECK_EQ_INT(g_ks_release_cnt, 2);
    CHECK_EQ_INT(g_ao_stop_cnt, 2);
    CHECK_EQ_INT(g_to_stop_cnt, 1);

    /* 13) 播客模式息屏保活（SHOW -> SCREEN_OFF_AUDIO -> SHOW 不停音频） */
    g_ao_stop_cnt = 0;
    g_to_stop_cnt = 0;
    ls_reset();
    ls_set_hooks(mock_keep_screen, mock_ao_stop, mock_to_stop);
    CHECK_EQ_INT(ls_boot(), 0);
    ls_set_podcast_mode(1);
    CHECK_EQ_INT(ls_transition(LS_SCREEN_OFF_AUDIO), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 1);
    CHECK_EQ_INT(g_ao_stop_cnt, 0);
    CHECK_EQ_INT(ls_transition(LS_APP_SHOW), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 1);
    ls_set_podcast_mode(0);

    aq_clear();
    CHECK_EQ_INT(aq_push(AQ_OPEN_KEYBOARD, "{\"uuid\":\"kb_1\"}"), 0);
    CHECK_EQ_INT(aq_push(AQ_SET_VOLUME, "{\"value\":42}"), 0);
    CHECK_EQ_INT(aq_push(AQ_SET_BRIGHTNESS, "{\"value\":70}"), 0);
    CHECK_EQ_INT(aq_push(AQ_KEEP_SCREEN, "{\"on\":1}"), 0);
    CHECK_EQ_INT(aq_push(4, "{\"value\":1}"), -1); /* 非法 kind 拒绝 */
    CHECK_EQ_INT(aq_size(), 4);
    char aq_buf[256];
    CHECK_EQ_INT(aq_pop(aq_buf, sizeof aq_buf), 1);
    CHECK(strstr(aq_buf, "\"kind\":0") != NULL);
    CHECK_EQ_INT(aq_pop(aq_buf, sizeof aq_buf), 1);
    CHECK_EQ_INT(aq_pop(aq_buf, sizeof aq_buf), 1);
    CHECK_EQ_INT(aq_pop(aq_buf, sizeof aq_buf), 1);
    CHECK(strstr(aq_buf, "\"kind\":3") != NULL);
    aq_clear();
    CHECK_EQ_INT(aq_pop(aq_buf, sizeof aq_buf), 0);

    /* 收尾：回到 DESTROY，避免影响其它用例 */
    ls_reset();
}
