/* T1.3：生命周期状态机单测（C-43 迁移表回归）。 */
#include "test_main.h"
#include "bridge/lifecycle.h"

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

    /* 6) SHOW -> PAUSED：停音频；渲染也随之停止（暂停画面由静态帧保持，不重新渲染） */
    CHECK_EQ_INT(ls_transition(LS_PAUSED), 0);
    CHECK_EQ_INT(ls_audio_allowed(), 0);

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

    /* 收尾：回到 DESTROY，避免影响其它用例 */
    ls_reset();
}
