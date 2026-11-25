#include "bridge/lifecycle.h"

/* 当前状态：初值为 DESTROY（等价于"尚未 init"），只能由 ls_reset()/init 重建 */
static LifecycleState g_state = LS_APP_DESTROY;
static int g_podcast = 0;
static int (*g_keep_screen_cb)(int on) = 0;
static void (*g_audio_stop_cb)(void) = 0;
static void (*g_touch_stop_cb)(void) = 0;

void ls_set_hooks(int (*keep_screen_cb)(int on),
                  void (*on_audio_stop)(void),
                  void (*on_touch_stop)(void))
{
    g_keep_screen_cb = keep_screen_cb;
    g_audio_stop_cb = on_audio_stop;
    g_touch_stop_cb = on_touch_stop;
}

int ls_release_keep_screen_on(void)
{
    if (g_keep_screen_cb) return g_keep_screen_cb(0);
    return 0;
}

LifecycleState ls_current(void)
{
    return g_state;
}

void ls_reset(void)
{
    g_state = LS_APP_DESTROY;
    g_podcast = 0;
    g_keep_screen_cb = 0;
    g_audio_stop_cb = 0;
    g_touch_stop_cb = 0;
}

int ls_boot(void)
{
    /* 重建语义：只有从 DESTROY 出发才算"重新 init"；
     * 其它状态重复 init 属于幂等（C-22），由调用方保持原状态。 */
    if (g_state != LS_APP_DESTROY) return -1;
    g_state = LS_APP_SHOW;
    return 0;
}

void ls_set_podcast_mode(int on)
{
    g_podcast = on ? 1 : 0;
}

int ls_is_podcast_mode(void)
{
    return g_podcast;
}

int ls_transition(LifecycleState next)
{
    LifecycleState cur = g_state;

    if (next < LS_APP_SHOW || next > LS_PAUSED) return -1;

    /* 同态迁移视为幂等成功（宿主可能重复回调 onShow） */
    if (next == cur) return 0;

    /* DESTROY 之后必须先 ls_reset()（由 bili.init 调用）重建，任何直接迁移都非法 */
    if (cur == LS_APP_DESTROY) return -1;

    switch (cur) {
    case LS_APP_SHOW:
        if (next == LS_APP_HIDE || next == LS_APP_DESTROY || next == LS_PAUSED) {
            if (next == LS_APP_HIDE || next == LS_APP_DESTROY) {
                ls_release_keep_screen_on();
                if (g_audio_stop_cb) g_audio_stop_cb();
                if (g_touch_stop_cb) g_touch_stop_cb();
            } else if (next == LS_PAUSED) {
                if (g_audio_stop_cb) g_audio_stop_cb();
            }
            g_state = next;
            return 0;
        }
        if (next == LS_SCREEN_OFF_AUDIO) {
            if (!g_podcast) return -1;                /* 非播客模式禁止"前台直接息屏续播" */
            g_state = next;
            return 0;
        }
        return -1;

    case LS_APP_HIDE:
        if (next == LS_APP_SHOW || next == LS_APP_DESTROY) {
            if (next == LS_APP_DESTROY) {
                ls_release_keep_screen_on();
                if (g_audio_stop_cb) g_audio_stop_cb();
                if (g_touch_stop_cb) g_touch_stop_cb();
            }
            g_state = next;
            return 0;
        }
        return -1;

    case LS_PAUSED:
        if (next == LS_APP_SHOW || next == LS_APP_HIDE || next == LS_APP_DESTROY) {
            if (next == LS_APP_HIDE || next == LS_APP_DESTROY) {
                ls_release_keep_screen_on();
                if (g_audio_stop_cb) g_audio_stop_cb();
                if (g_touch_stop_cb) g_touch_stop_cb();
            }
            g_state = next;
            return 0;
        }
        if (next == LS_SCREEN_OFF_AUDIO) {
            if (!g_podcast) return -1;
            g_state = next;
            return 0;
        }
        return -1;

    case LS_SCREEN_OFF_AUDIO:
        if (next == LS_PAUSED || next == LS_APP_SHOW || next == LS_APP_HIDE || next == LS_APP_DESTROY) {
            if (next == LS_APP_HIDE || next == LS_APP_DESTROY) {
                ls_release_keep_screen_on();
                if (g_audio_stop_cb) g_audio_stop_cb();
                if (g_touch_stop_cb) g_touch_stop_cb();
            } else if (next == LS_PAUSED) {
                if (g_audio_stop_cb) g_audio_stop_cb();
            }
            g_state = next;
            return 0;
        }
        return -1;

    default:
        return -1;
    }
}

int ls_audio_allowed(void)
{
    /* 前台可见或受控息屏续播才允许写 PCM；HIDE 必须立刻关句柄（C-32 铁律） */
    return (g_state == LS_APP_SHOW || g_state == LS_SCREEN_OFF_AUDIO) ? 1 : 0;
}

int ls_render_allowed(void)
{
    /* 只有前台可见才允许渲染与 pull */
    return (g_state == LS_APP_SHOW) ? 1 : 0;
}
