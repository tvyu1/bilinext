/*
 * 宿主注册入口：整个 .so 唯一导出符号（C-16）。
 *
 * 宿主侧契约（T1.1 实测反推，见 README D-32）：
 *   宿主 dlopen 本 .so（cfg.json 的 debugger.dlopen_global=true，即 RTLD_GLOBAL），
 *   用 dlsym 找 custom_init_jsapis 调用；本函数内调宿主导出的
 *   registerCModuleLoader(name, JSModuleDef *(*)(JSContext *, const char *)) 注册 QuickJS C 模块。
 *
 * 已注册的 JSAPI（gang.txt §3.5）：
 *   T1.1  bili.probeDisplay()            -> string
 *   T1.3  bili.init(cfgJson)             -> int   0 成功 / -1 参数非法 / -3 内存不足
 *         bili.lifecycle(state)          -> int   0 成功 / -1 非法 state / -2 非法迁移
 *         bili.pull(ab)                  -> int   >0 新或旧 seq / -1 无参数 / -2 长度不足 / -3 未 init 或已 hide
 *
 * 注意（D-08）：C-16 要求 -fvisibility=hidden，而 version-script 无法把 hidden 符号提升为导出符号，
 * 故 custom_init_jsapis 必须显式 visibility("default")。
 */
#include "quickjs.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#include "bridge/calib_frame.h"
#include "bridge/frame_pool.h"
#include "bridge/lifecycle.h"
#include "bridge/action_queue.h"
#include "bridge/probe.h"
#include "bridge/touch_evdev.h"
#include "bridge/touch_gate.h"
#include "player/audio_out.h"
#include "player/audio_clock.h"
#include "player/danmaku.h"
#include "player/perf_stat.h"
#include "player/play_config.h"
#include "player/demux.h"
#include "player/video_decode.h"
#include "player/viewport.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/page_login.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/page_search.h"
#include "ui_lvgl/dither.h"
#include "ui_lvgl/sprite_preview.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/app_controller.h"
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/wbi.h"
#include "bili_sdk/http.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/api_feed.h"
#include "bili_sdk/api_player.h"
#include "bili_sdk/api_search.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/cache_play.h"
#include "common/json_lite.h"
#include "common/log_util.h"

#include <inttypes.h>
#include <libavcodec/avcodec.h>
#include <stdlib.h>
#include <unistd.h>

/* 宿主导出（libjsapi_proxy.so）；本 .so 不链接它，由宿主进程按 RTLD_GLOBAL 解析。 */
extern int registerCModuleLoader(const char *name,
                                 JSModuleDef *(*load_fn)(JSContext *, const char *));

static void bili_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

/* ---------------------------------------------------------------- 全局状态 */

static FramePool *g_fp;
static int g_W;
static int g_H;
static uint32_t g_pull_calls;      /* pull 调用次数（含未拷贝） */
static uint32_t g_logged_copy;     /* 已落盘的 copy_count 值 */
static int g_touch_wanted;         /* JS 是否请求过 B 路径（hide/show 据此决定是否重启） */
static void on_evdev_touch(int lx, int ly, int phase, void *user);   /* 前向声明 */

/* ---------------------------------------------------------------- T1.1 探测 */

static JSValue js_probe_display(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    DisplayInfo di;
    char buf[128];

    (void)this_val; (void)argc; (void)argv;

    if (probe_display(&di) != 0) {
        bili_log("[T1.1] probeDisplay -> {} (probe_display failed)");
        return JS_NewString(ctx, "{}");
    }
    snprintf(buf, sizeof buf,
             "{\"w\":%d,\"h\":%d,\"bpp\":%d,\"dir\":%d,\"source\":%d}",
             di.w, di.h, di.bpp, di.dir, di.source);
    bili_log("[T1.1] probeDisplay -> %s", buf);
    return JS_NewString(ctx, buf);
}

/* ---------------------------------------------------------------- T1.3 帧通道 */

static int g_ui_ready;

static int is_calib_mode(void)
{
    FILE *f = fopen("/userdisk/bilipen/calib_mode", "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    return 0;
}

static JSValue js_is_calib_mode(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    return JS_NewInt32(ctx, is_calib_mode());
}

static int g_ks_state = -1;

static int hook_keep_screen(int on)
{
    int want = on ? 1 : 0;
    if (g_ks_state == want) return 0;
    g_ks_state = want;
    aq_push(AQ_KEEP_SCREEN, want ? "{\"on\":1}" : "{\"on\":0}");
    bili_log("[T3.9] KEEPSCREEN %s", want ? "on" : "off");
    return 0;
}

static void hook_audio_stop(void)
{
    ao_close();
    bili_log("[T3.9] AO_CLOSE");
}

static void hook_touch_stop(void)
{
    touch_stop();
}

/* 幂等初始化（C-22）：同尺寸重复调用直接复用；尺寸变化才重建。 */
static int bili_init_impl(const char *cfg_json)
{
    int w = 0, h = 0;

    if (!cfg_json) return -1;
    if (json_lite_get_int(cfg_json, "w", &w) != 0) return -1;
    if (json_lite_get_int(cfg_json, "h", &h) != 0) return -1;
    if (w <= 0 || h <= 0) return -1;

    if (g_fp && (g_W != w || g_H != h)) {
        ui_deinit();
        g_ui_ready = 0;
        fp_destroy(g_fp);
        g_fp = NULL;
        bili_log("[T1.3] init 尺寸变化 %dx%d -> %dx%d，重建帧池", g_W, g_H, w, h);
    }
    if (!g_fp) {
        g_fp = fp_create(w, h);
        if (!g_fp) {
            bili_log("[T1.3] init 失败：帧池分配 %dx%d 失败", w, h);
            return -3;
        }
    }
    g_W = w;
    g_H = h;
    int ds = 0;
    if (json_lite_get_int(cfg_json, "ditherStats", &ds) == 0) {
        dt_set_stats(ds);
    } else {
        dt_set_stats(0);
    }
    lm_update(w, h);
    pl_set_viewport(lm_get()->videoW, lm_get()->videoH, 0);
    vdec_set_frame_pool(g_fp);
    g_ks_state = -1;
    ls_set_hooks(hook_keep_screen, hook_audio_stop, hook_touch_stop);

    /* 状态机：只有从 DESTROY 出发才走重建入口 ls_boot（C-43）；
     * 其它状态重复 init 视为幂等（C-22），保持原状态。 */
    if (ls_current() == LS_APP_DESTROY) {
        if (ls_boot() != 0) return -1;
    }

    /* 首帧：仅在 calib_mode 标记存在时绘制 M0 校准图案；默认走正式 UI 模式 */
    if (is_calib_mode()) {
        if (calib_frame_draw(fp_begin_write(g_fp), w, h) == 0) {
            fp_commit(g_fp);
        }
        bili_log("[T1.3] init calib mode %dx%d seq=%u", w, h, (unsigned)fp_seq(g_fp));
    } else {
        bs_auth_init("/userdisk/bilipen");
        cs_open("/userdisk/bilipen/cache");
        if (ui_init(g_fp, w, h) == 0) {
            g_ui_ready = 1;
            app_ctrl_start();
            bili_log("[APP] init normal UI %dx%d seq=%u", w, h, (unsigned)fp_seq(g_fp));
        } else {
            bili_log("[APP] ui_init failed %dx%d", w, h);
        }
    }
    return 0;
}

static JSValue js_init(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    const char *cfg = NULL;
    int rc;

    (void)this_val;
    if (argc < 1) return JS_NewInt32(ctx, -1);
    cfg = JS_ToCString(ctx, argv[0]);
    if (!cfg) return JS_NewInt32(ctx, -1);
    rc = bili_init_impl(cfg);
    JS_FreeCString(ctx, cfg);
    return JS_NewInt32(ctx, rc);
}

static void touch_gate_clear_transient(void);

static JSValue js_lifecycle(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int state = -1;
    LifecycleState next;

    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &state, argv[0]);
    switch (state) {
    case 0: next = LS_APP_HIDE;    break;
    case 1: next = LS_APP_SHOW;    break;
    case 2: next = LS_APP_DESTROY; break;
    default: return JS_NewInt32(ctx, -1);
    }
    LifecycleState prev = ls_current();
    if (next == LS_APP_HIDE && ls_is_podcast_mode() &&
        (prev == LS_APP_SHOW || prev == LS_PAUSED)) {
        if (ls_transition(LS_SCREEN_OFF_AUDIO) == 0) {
            touch_stop();
            bili_log("[T3.9] lifecycle(0) 播客模式切 SCREEN_OFF_AUDIO 保持音频");
            return JS_NewInt32(ctx, 0);
        }
    }
    if (next == LS_APP_HIDE && g_ui_ready && !is_calib_mode()) {
        app_ctrl_on_app_hide((int)prev);
    }
    if (ls_transition(next) != 0) {
        bili_log("[T1.3] lifecycle(%d) 非法迁移，当前 %d", state, (int)ls_current());
        return JS_NewInt32(ctx, -2);
    }
    if (next == LS_APP_HIDE || next == LS_APP_DESTROY) {
        if (next == LS_APP_DESTROY && g_ui_ready && !is_calib_mode()) {
            app_ctrl_on_stop_video();
        }
        pl_stop();                       /* 后台/销毁时立即停止拉流与解复用线程（C-22 / C-43） */
        touch_stop();                    /* 触摸线程必须随退后台退出（T1.4 判据 3） */
        ao_close();                      /* 音频句柄必须立刻释放（§3.4 / C-32） */
        bili_log("[T1.6] lifecycle(%d) 已关闭音频与播放", (int)next);
    }
    if (next == LS_APP_SHOW) {
        touch_gate_clear_transient();
        if (g_touch_wanted) {
            /* 回到前台恢复触摸线程（否则 hide 一次后触摸就永久失效） */
            int rc2 = touch_start(g_W, g_H, on_evdev_touch, NULL);
            bili_log("[T1.4] lifecycle show 恢复触摸线程 rc=%d", rc2);
        }
        if (g_ui_ready && !is_calib_mode()) {
            ui_invalidate_all();
            app_ctrl_on_app_show();
        }
    }
    if (next == LS_APP_DESTROY && g_fp) {
        app_ctrl_stop();
        cs_close();
        vdec_set_frame_pool(NULL);
        ui_deinit();
        g_ui_ready = 0;
        fp_destroy(g_fp);
        g_fp = NULL;
        g_W = g_H = 0;
        bili_log("[T1.3] lifecycle destroy 已回收帧池");
    } else if (next == LS_APP_DESTROY) {
        app_ctrl_stop();
        cs_close();
    }
    return JS_NewInt32(ctx, 0);
}

static JSValue js_pull(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    size_t len = 0;
    uint8_t *dst;
    int rc;

    (void)this_val;
    if (argc < 1) {
        bili_log("[T1.3] pull: 无参数");
        return JS_NewInt32(ctx, -1);
    }
    if (g_pull_calls < 3) bili_log("[T1.3] pull: argv[0] tag=%d", (int)JS_VALUE_GET_TAG(argv[0]));
    dst = JS_GetArrayBuffer(ctx, &len, argv[0]);   /* C-14：由宿主给出真实字节数 */
    if (!dst) {
        bili_log("[T1.3] pull: JS_GetArrayBuffer 失败 (tag=%d, argc=%d)", (int)JS_VALUE_GET_TAG(argv[0]), argc);
        return JS_NewInt32(ctx, -1);
    }
    if (!g_fp) {
        bili_log("[T1.3] pull: 未 init");
        return JS_NewInt32(ctx, -3);
    }
    if (!ls_render_allowed()) {
        static int s_last_block_st = -1;
        int cur_st = (int)ls_current();
        if (cur_st != s_last_block_st) {
            bili_log("[T1.3] pull: 状态 %d 不允许渲染", cur_st);
            s_last_block_st = cur_st;
        }
        return JS_NewInt32(ctx, -3);
    }

    if (g_ui_ready && !is_calib_mode() && ls_render_allowed()) {
        ui_tick();
    }
    g_pull_calls++;
    rc = fp_copy_to(g_fp, dst, len);

    /* 每 60 次实际拷贝落一条日志：静止画面时该计数不再增长（T1.3 真机验证项） */
    if (fp_copy_count(g_fp) != g_logged_copy) {
        uint32_t c = fp_copy_count(g_fp);
        if (c <= 3 || c - g_logged_copy >= 60) {
            bili_log("[T1.3] PULL_COPY count=%u seq=%u skip=%u calls=%u",
                     (unsigned)c, (unsigned)fp_seq(g_fp), (unsigned)fp_skip_count(g_fp),
                     (unsigned)g_pull_calls);
            g_logged_copy = c;
        }
    }
    return JS_NewInt32(ctx, rc);
}

/* ---------------------------------------------------------------- T1.4 触摸 */

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

static long long g_last_js_touch_ms;   /* 最近一次 JS 触摸事件时刻（用于 A 优先、B 兜底） */
static unsigned g_touch_logs;
static pthread_mutex_t g_tgate_mu = PTHREAD_MUTEX_INITIALIZER;
static TouchGate g_tgate;

static void touch_gate_clear_transient(void)
{
    pthread_mutex_lock(&g_tgate_mu);
    g_tgate.wait_release = 0;
    g_tgate.finger_down = 0;
    g_tgate.top_guard = 0;
    g_tgate.top_pending = 0;
    pthread_mutex_unlock(&g_tgate_mu);
}

/* 把"当前帧重画一遍 + 在落点画十字"再提交（M0 用它肉眼判读落点是否准确） */
static void touch_paint(int x, int y, int phase)
{
    unsigned char *back;

    if (!g_fp || g_W <= 0 || g_H <= 0) return;
    back = fp_begin_write(g_fp);
    if (!back) return;
    calib_frame_draw(back, g_W, g_H);
    calib_frame_mark(back, g_W, g_H, x, y, phase);
    fp_commit(g_fp);                    /* M0：每次事件都提交，便于真机看到实时落点（D-43） */
}

/* evdev 回调：经 TouchGate 过滤系统下拉菜单/IME 门控与原生顶部避让后投递 */
static void on_evdev_touch(int lx, int ly, int phase, void *user)
{
    long long t = now_ms();
    int ox[2], oy[2], op[2];
    int n = 0;

    (void)user;
    if (g_last_js_touch_ms && (t - g_last_js_touch_ms) < 2000) return;

    pthread_mutex_lock(&g_tgate_mu);
    n = touch_gate_filter(&g_tgate, lx, ly, phase, g_H, ox, oy, op);
    pthread_mutex_unlock(&g_tgate_mu);
    if (n <= 0) return;

    for (int i = 0; i < n; i++) {
        if (g_touch_logs < 200) {
            bili_log("[T1.4] feedTouch B(%d,%d) phase=%d", ox[i], oy[i], op[i]);
            g_touch_logs++;
        }
        if (g_ui_ready && !is_calib_mode()) {
            ui_feed_touch(ox[i], oy[i], op[i]);
        } else {
            touch_paint(ox[i], oy[i], op[i]);
        }
    }
}

static JSValue js_feed_touch(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int x = 0, y = 0, phase = 0;

    (void)this_val;
    if (argc < 2) return JS_NewInt32(ctx, -1);
    JS_ToInt32(ctx, &x, argv[0]);
    JS_ToInt32(ctx, &y, argv[1]);
    if (argc >= 3) JS_ToInt32(ctx, &phase, argv[2]);

    if (!g_fp) return JS_NewInt32(ctx, -1);
    if (x < 0 || y < 0 || x >= g_W || y >= g_H) return JS_NewInt32(ctx, -2);  /* 越界拒绝（C-06） */

    g_last_js_touch_ms = now_ms();
    if (g_ui_ready && !is_calib_mode()) {
        ui_feed_touch(x, y, phase);
    } else {
        touch_paint(x, y, phase);
    }

    if (g_touch_logs < 200) {
        bili_log("[T1.4] feedTouch A(%d,%d) phase=%d", x, y, phase);
        g_touch_logs++;
    }
    return JS_NewInt32(ctx, 0);
}

/* B 路径显式启停（M0 诊断用；页面在需要时调用，onHide/DESTROY 由原生自动停） */
static JSValue js_touch_start(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int rc, mx = 0, my = 0;

    (void)this_val; (void)argc; (void)argv;
    g_touch_wanted = 1;
    rc = touch_start(g_W, g_H, on_evdev_touch, NULL);
    if (rc == 0) {
        touch_get_abs(&mx, &my);
        bili_log("[T1.4] touch_start B 路径已启动 abs=(%d,%d) logical=%dx%d", mx, my, g_W, g_H);
    } else {
        bili_log("[T1.4] touch_start 失败 rc=%d", rc);
    }
    return JS_NewInt32(ctx, rc);
}

static JSValue js_touch_stop(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    touch_stop();
    bili_log("[T1.4] touch_stop，B 路径事件累计=%u", touch_event_count());
    return JS_NewInt32(ctx, 0);
}

/* B 路径诊断：返回 {"status":s,"maxX":..,"maxY":..,"events":n}
 * M0 用它核对"代码读到的量程"与 getevent 一致（T1.4 验证项 B）。 */
static JSValue js_touch_stats(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    char buf[384];
    int mx = 0, my = 0, lx = -1, ly = -1, ph = -1;

    (void)this_val; (void)argc; (void)argv;
    touch_get_abs(&mx, &my);
    touch_last(&lx, &ly, &ph);
    snprintf(buf, sizeof buf,
             "{\"status\":%d,\"running\":%d,\"maxX\":%d,\"maxY\":%d,\"events\":%u,"
             "\"lx\":%d,\"ly\":%d,\"phase\":%d,\"dev\":\"%s\"}",
             touch_status(), touch_running(), mx, my, touch_event_count(),
             lx, ly, ph, touch_device_path());
    bili_log("[T1.4] touchStats %s", buf);
    return JS_NewString(ctx, buf);
}

static JSValue js_handle_back(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    int handled = g_ui_ready ? ui_handle_back() : 0;
    bili_log("[T1.4] handleBack -> %d", handled);
    return JS_NewInt32(ctx, handled);
}

/* ---------------------------------------------------------------- T1.7 帧率基线 */

static unsigned long long now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000ull + (unsigned long long)(ts.tv_nsec / 1000L);
}

/* bili.benchFrames(n) -> int：连续渲染 n 帧并逐帧打 FRAME_MS（M0 基线采样，M4 前移除）。
 * 每帧内容不同（移动标记），因此必然提交新帧；统计的是"画一帧 + 提交"的节拍。 */
static JSValue js_bench_frames(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int n = 300, i;
    unsigned long long last;

    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &n, argv[0]);
    if (n <= 0) n = 300;
    if (n > 5000) n = 5000;
    if (!g_fp || g_W <= 0) return JS_NewInt32(ctx, -3);

    last = now_us();
    for (i = 0; i < n; i++) {
        unsigned char *b = fp_begin_write(g_fp);
        unsigned long long now;
        unsigned long long dt_ms;

        if (!b) break;
        calib_frame_draw(b, g_W, g_H);
        calib_frame_mark(b, g_W, g_H, (i * 7) % g_W, (i * 3) % g_H, 1);
        fp_commit(g_fp);

        now = now_us();
        dt_ms = (now - last) / 1000ull;
        last = now;
        bili_log("[T1.7] FRAME_MS %llu", dt_ms);
    }
    bili_log("[T1.7] benchFrames 完成 n=%d", i);
    return JS_NewInt32(ctx, i);
}

/* ---------------------------------------------------------------- T1.6 音频 */

/* bili.audioProbe() -> int  (0=NONE 1=ALSA 2=HOST仅探测) */
static JSValue js_audio_probe(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int b;

    (void)this_val; (void)argc; (void)argv;
    b = ao_probe();
    bili_log("[T1.6] audioProbe -> %d", b);
    return JS_NewInt32(ctx, b);
}

/* bili.imeAuto() -> int：是否允许启动时自动弹输入法探针（M0 专用开关） */
static JSValue js_ime_auto(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    FILE *f;

    (void)this_val; (void)argc; (void)argv;
    f = fopen("/userdisk/bilipen/ime_on", "rb");
    if (f) { fclose(f); return JS_NewInt32(ctx, 1); }
    return JS_NewInt32(ctx, 0);
}

/* bili.systemVolume() -> int：读系统音量（vctl 共享内存，只读），不可用返回 -1 */
static JSValue js_system_volume(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int v;

    (void)this_val; (void)argc; (void)argv;
    v = ao_system_volume();
    bili_log("[T1.6][vol] systemVolume() -> %d", v);
    return JS_NewInt32(ctx, v);
}

/* bili.audioToneAuto() -> int：是否允许自检音自动播放。
 * 只有在 /userdisk/bilipen/tone_on 存在时才为 1——避免每次启动都吵到用户（M0 诊断开关）。 */
static JSValue js_audio_tone_auto(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    FILE *f;

    (void)this_val; (void)argc; (void)argv;
    f = fopen("/userdisk/bilipen/tone_on", "rb");
    if (f) {
        fclose(f);
        return JS_NewInt32(ctx, 1);
    }
    return JS_NewInt32(ctx, 0);
}

/* bili.setVolumeGain(percent) -> int：把 JS 读到的系统音量下推为软件增益 */
static JSValue js_set_volume_gain(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int pct = 100;

    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &pct, argv[0]);
    ao_set_volume_percent(pct);
    return JS_NewInt32(ctx, 0);
}

/* bili.audioProbeDevices() -> int：逐个尝试 PCM 设备名（M0 诊断） */
static JSValue js_audio_probe_devices(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    return JS_NewInt32(ctx, ao_probe_devices());
}

/* bili.audioVolumeDump(tag) -> int：枚举 mixin 控件里的 volume 项（M0 诊断） */
static JSValue js_audio_volume_dump(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    const char *tag = "t";
    int rc;

    (void)this_val;
    if (argc >= 1) {
        const char *t = JS_ToCString(ctx, argv[0]);
        if (t) tag = t;
        rc = ao_volume_dump(tag);
        if (t) JS_FreeCString(ctx, t);
        return JS_NewInt32(ctx, rc);
    }
    return JS_NewInt32(ctx, ao_volume_dump(tag));
}

/* bili.audioToneAsync(ms) -> int：异步播放自检音（不阻塞 JS） */
static JSValue js_audio_tone_async(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int ms = 5000;
    int rc;

    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &ms, argv[0]);
    rc = ao_selftest_tone_async(ms);
    bili_log("[T1.6] audioToneAsync(%d) -> %d", ms, rc);
    return JS_NewInt32(ctx, rc);
}

/* bili.audioTone(ms) -> int：播 1 kHz 方波自检音（M0 用，M4 前移除） */
static JSValue js_audio_tone(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int ms = 1000;
    int rc;

    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &ms, argv[0]);
    rc = ao_selftest_tone(ms);
    bili_log("[T1.6] audioTone(%d) -> %d backend=%d", ms, rc, ao_backend());
    return JS_NewInt32(ctx, rc);
}

/* ---------------------------------------------------------------- M1 T2.1 诊断，M4 前移除 */
static JSValue js_play_test_auto(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    FILE *f;
    char *buf;
    size_t n;
    PlayConfig cfg;
    char err[64];
    int rc;

    (void)this_val; (void)argc; (void)argv;
    f = fopen("/userdisk/bilipen/play_test.json", "rb");
    if (!f) return JS_NewInt32(ctx, 0);

    buf = (char *)malloc(8192);
    if (!buf) {
        fclose(f);
        return JS_NewInt32(ctx, -3);
    }
    n = fread(buf, 1, 8191, f);
    fclose(f);
    buf[n] = '\0';

    err[0] = '\0';
    rc = pc_from_playurl_json(buf, 360, &cfg, err, sizeof err);
    free(buf);
    if (rc != 0) {
        bili_log("[T2.1] playTestAuto parse rc=%d err=%s", rc, err);
        return JS_NewInt32(ctx, rc);
    }

    rc = pl_start(&cfg);
    bili_log("[T2.1] playTestAuto rc=%d video=%d threads=%d err=%s",
             rc, cfg.has_video, pl_thread_count(), err);
    return JS_NewInt32(ctx, rc == 0 ? 1 : rc);
}

static JSValue js_play_stop(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    return JS_NewInt32(ctx, pl_stop());
}

static JSValue js_play_seek(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int ms = 0;
    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &ms, argv[0]);
    return JS_NewInt32(ctx, pl_seek((int64_t)ms));
}

static JSValue js_notify_sys(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    const char *s;
    char type[32] = { 0 };
    (void)this_val;
    if (argc < 1) return JS_NewInt32(ctx, -1);
    s = JS_ToCString(ctx, argv[0]);
    if (!s) return JS_NewInt32(ctx, -1);

    if (json_lite_get_str(s, "type", type, sizeof type) != 0) {
        JS_FreeCString(ctx, s);
        return JS_NewInt32(ctx, -1);
    }

    if (strcmp(type, "perf") == 0) {
        int pull_ms = -1, paint_ms = -1;
        if (json_lite_get_int(s, "pull_ms", &pull_ms) == 0 && pull_ms >= 0) {
            perf_record(PERF_PULL, pull_ms);
        }
        if (json_lite_get_int(s, "paint_ms", &paint_ms) == 0 && paint_ms >= 0) {
            perf_record(PERF_PAINT, paint_ms);
            perf_mark(PERF_PAINT);
        }
    } else if (strcmp(type, "play") == 0) {
        char st[32] = { 0 };
        if (json_lite_get_str(s, "state", st, sizeof st) == 0) {
            if (strcmp(st, "paused") == 0) ls_transition(LS_PAUSED);
            else if (strcmp(st, "playing") == 0) ls_transition(LS_APP_SHOW);
        }
    } else if (strcmp(type, "volume") == 0) {
        int v = -1;
        if (json_lite_get_int(s, "value", &v) == 0 && v >= 0) {
            ao_set_volume_percent(v);
        }
    } else if (strcmp(type, "ime") == 0) {
        char uuid[32] = { 0 };
        char txt[1536] = { 0 };
        json_lite_get_str(s, "uuid", uuid, sizeof uuid);
        json_lite_get_str(s, "text", txt, sizeof txt);
        bili_log("[T3.9] IME_NOTIFY uuid=%s len=%zu", uuid, strlen(txt));
        if (txt[0] && strstr(s, "\"confirmed\":true") != NULL) {
            if (strcmp(uuid, "kb_cookie") == 0) {
                page_login_submit_cookie(txt);
            } else {
                app_ctrl_search(txt);
            }
        }
    } else if (strcmp(type, "touch_gate") == 0) {
        int blocked = 0;
        int just_blocked = 0;
        if (json_lite_get_int(s, "blocked", &blocked) != 0) {
            blocked = (strstr(s, "\"blocked\":true") != NULL) ? 1 : 0;
        }
        pthread_mutex_lock(&g_tgate_mu);
        just_blocked = touch_gate_set_blocked(&g_tgate, blocked);
        pthread_mutex_unlock(&g_tgate_mu);
        if (just_blocked && g_ui_ready && !is_calib_mode()) {
            ui_cancel_touch();
        }
        bili_log("[T1.4] TOUCH_GATE blocked=%d cancel=%d", blocked ? 1 : 0, just_blocked);
    }
    JS_FreeCString(ctx, s);
    return JS_NewInt32(ctx, 0);
}

static JSValue js_poll_action(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    char buf[512];
    (void)this_val; (void)argc; (void)argv;
    if (aq_pop(buf, sizeof buf) == 1) {
        return JS_NewString(ctx, buf);
    }
    return JS_NewString(ctx, "");
}

/* ---------------------------------------------------------------- M2 门禁自检（m2_test 门控，M4 前移除） */
static int mock_feed_cb(int tab, int page, HomeItem **out, int *n)
{
    (void)page;
    static HomeItem k_items[3] = {
        { 101, "BV1GJ411x7h7", "BiliPen Y09 360P Demo", "http://i0.hdslb.com/a.jpg", "Bili", 212, 0 },
        { 102, "BV1xx411c7mD", "HarmonyOS Sans SC UI", "http://i0.hdslb.com/b.jpg", "Test", 120, 0 },
        { 103, "BV1uv411q7eE", "Tape Stream Card 3", "http://i0.hdslb.com/c.jpg", "Dev", 95, 0 }
    };
    for (int i = 0; i < 3; ++i) k_items[i].tab = tab;
    *out = k_items;
    *n = 3;
    return 0;
}

static JSValue js_m2_test_run(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    FILE *f;
    (void)this_val; (void)argc; (void)argv;
    f = fopen("/userdisk/bilipen/m2_test", "rb");
    if (!f) return JS_NewInt32(ctx, 0);
    fclose(f);

    if (!g_fp || g_W <= 0 || g_H <= 0) return JS_NewInt32(ctx, -3);
    if (ui_init(g_fp, g_W, g_H) != 0) return JS_NewInt32(ctx, -3);
    g_ui_ready = 1;

    static const HomeFeedSource k_src = { mock_feed_cb, NULL };
    page_home_bind(NULL);
    ui_show(PAGE_HOME);
    ui_tick(); /* 触发 HOME_EMPTY tab=0 */
    page_home_bind(&k_src);
    ui_tick(); /* 触发 5 HOME_NAV + 3 HOME_CARD */

    ui_show(PAGE_PLAYER);
    ui_tick(); /* 触发 PL_PLAYER */
    pg_player_set_progress(30000, 120000);

    ui_show(PAGE_CINEMA);
    ui_tick(); /* 触发 CINEMA_TOP/BOT/MODE m=0/GLOW */
    page_cinema_set_mode(1);
    int hb1 = ui_handle_back();
    ui_tick();
    bili_log("[T3.4] cinema back=%d cur=%d", hb1, ui_current());

    ui_show(PAGE_SEARCH);
    ui_tick();
    const char *hots[2] = { "Bilibili", "Y09" };
    pg_search_set_hot(hots, 2);
    int hb2 = ui_handle_back();
    ui_tick();
    bili_log("[T3.5] search back=%d cur=%d", hb2, ui_current());

    /* T3.7 + T3.8 真机接口联调 */
    bs_auth_init("/userdisk/bilipen");
    int wrc = bs_wbi_refresh_keys(1);
    char *rcmd = NULL;
    int frc = bs_feed_recommend(1, &rcmd);
    int fcode = -999;
    if (rcmd) {
        json_lite_get_int(rcmd, "code", &fcode);
        bs_http_free(rcmd);
    }
    bili_log("[T3.7] RCMD wbi=%d rc=%d code=%d", wrc, frc, fcode);

    char *sres = NULL;
    int src = bs_search("bilibili", 1, &sres);
    int scode = -999;
    if (sres) {
        json_lite_get_int(sres, "code", &scode);
        bs_http_free(sres);
    }
    bili_log("[T3.8] SEARCH rc=%d code=%d", src, scode);

    int prc = bs_play_begin("BV1GJ411x7h7", 137649199LL, 16, 0);
    uint32_t ap = 0, vp = 0;
    for (int i = 0; i < 30 && prc == 0; ++i) {
        struct timespec ts = { 0, 100000000L };
        nanosleep(&ts, NULL);
        pl_get_stats(&ap, &vp);
        if (ap > 0 && vp > 0) break;
    }
    pl_stop();
    bili_log("[T3.8] PLAY_BEGIN rc=%d a_pkts=%u v_pkts=%u", prc, (unsigned)ap, (unsigned)vp);

    /* T3.9 动作队列与状态机同步钩子 */
    aq_push(AQ_SET_VOLUME, "{\"value\":42}");
    ls_transition(LS_APP_HIDE);
    bili_log("[T3.9] LS 0 -> 1 audio=%d", ls_audio_allowed());
    ls_transition(LS_APP_SHOW);

    /* 恢复首页画面用于抓屏 */
    ui_tick();
    return JS_NewInt32(ctx, 1);
}

static JSValue js_m3_test_run(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    FILE *f;
    (void)this_val; (void)argc; (void)argv;
    f = fopen("/userdisk/bilipen/m3_test", "rb");
    if (!f) return JS_NewInt32(ctx, 0);
    fclose(f);

    if (!g_fp || g_W <= 0 || g_H <= 0) return JS_NewInt32(ctx, -3);
    if (ui_init(g_fp, g_W, g_H) != 0) return JS_NewInt32(ctx, -3);
    g_ui_ready = 1;

    /* T4.6 lv_conf 浮点与 64 位整数格式化真机核对 */
    lv_obj_t *lbl = lv_label_create(lv_screen_active());
    lv_label_set_text_fmt(lbl, "f=%.3f ll=%lld", 1.0f / 3.0f, (long long)9007199254740993LL);
    LV_LOG_USER("LVGL_FMT %s", lv_label_get_text(lbl));
    lv_obj_delete(lbl);

    /* T4.5 抖动与封面参数化真机验证 */
    dt_set_stats(1);
    {
        uint8_t ramp[256 * 4 * 4];
        uint16_t out565[256 * 4];
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 256; ++x) {
                uint8_t v = (uint8_t)(16 + (x * 224) / 256);
                uint8_t *p = ramp + (y * 256 + x) * 4;
                p[0] = v; p[1] = v; p[2] = v; p[3] = 255;
            }
        }
        dt_bgra_565(ramp, 256, 4, 256 * 4, out565, 0);
        bili_log("[T4.5] IMG_DITHER_CTRL baseline=8");
    }
    dt_set_stats(0);

    static const HomeFeedSource k_src = { mock_feed_cb, NULL };
    page_home_bind(&k_src);
    ui_show(PAGE_HOME);
    ui_tick();

    /* T4.3 雪碧图预览真机验证（10x10 索引 + embedded SOF0 JPEG + SOF2 拒绝） */
    static const uint8_t k_sof0_jpg[633] = {
        0xFF,0xD8,0xFF,0xE0,0x00,0x10,0x4A,0x46,0x49,0x46,0x00,0x01,0x01,0x00,0x00,0x01,
        0x00,0x01,0x00,0x00,0xFF,0xDB,0x00,0x43,0x00,0x05,0x03,0x04,0x04,0x04,0x03,0x05,
        0x04,0x04,0x04,0x05,0x05,0x05,0x06,0x07,0x0C,0x08,0x07,0x07,0x07,0x07,0x0F,0x0B,
        0x0B,0x09,0x0C,0x11,0x0F,0x12,0x12,0x11,0x0F,0x11,0x11,0x13,0x16,0x1C,0x17,0x13,
        0x14,0x1A,0x15,0x11,0x11,0x18,0x21,0x18,0x1A,0x1D,0x1D,0x1F,0x1F,0x1F,0x13,0x17,
        0x22,0x24,0x22,0x1E,0x24,0x1C,0x1E,0x1F,0x1E,0xFF,0xDB,0x00,0x43,0x01,0x05,0x05,
        0x05,0x07,0x06,0x07,0x0E,0x08,0x08,0x0E,0x1E,0x14,0x11,0x14,0x1E,0x1E,0x1E,0x1E,
        0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,
        0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,
        0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0x1E,0xFF,0xC0,
        0x00,0x11,0x08,0x00,0x10,0x00,0x10,0x03,0x01,0x22,0x00,0x02,0x11,0x01,0x03,0x11,
        0x01,0xFF,0xC4,0x00,0x1F,0x00,0x00,0x01,0x05,0x01,0x01,0x01,0x01,0x01,0x01,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,
        0x0A,0x0B,0xFF,0xC4,0x00,0xB5,0x10,0x00,0x02,0x01,0x03,0x03,0x02,0x04,0x03,0x05,
        0x05,0x04,0x04,0x00,0x00,0x01,0x7D,0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,
        0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,0x91,0xA1,0x08,0x23,
        0x42,0xB1,0xC1,0x15,0x52,0xD1,0xF0,0x24,0x33,0x62,0x72,0x82,0x09,0x0A,0x16,0x17,
        0x18,0x19,0x1A,0x25,0x26,0x27,0x28,0x29,0x2A,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,
        0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5A,
        0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,
        0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,
        0x9A,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,
        0xB8,0xB9,0xBA,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xD2,0xD3,0xD4,0xD5,
        0xD6,0xD7,0xD8,0xD9,0xDA,0xE1,0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xF1,
        0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA,0xFF,0xC4,0x00,0x1F,0x01,0x00,0x03,
        0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x01,
        0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0xFF,0xC4,0x00,0xB5,0x11,0x00,
        0x02,0x01,0x02,0x04,0x04,0x03,0x04,0x07,0x05,0x04,0x04,0x00,0x01,0x02,0x77,0x00,
        0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,0x13,
        0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xA1,0xB1,0xC1,0x09,0x23,0x33,0x52,0xF0,0x15,
        0x62,0x72,0xD1,0x0A,0x16,0x24,0x34,0xE1,0x25,0xF1,0x17,0x18,0x19,0x1A,0x26,0x27,
        0x28,0x29,0x2A,0x35,0x36,0x37,0x38,0x39,0x3A,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
        0x4A,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5A,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
        0x6A,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x82,0x83,0x84,0x85,0x86,0x87,0x88,
        0x89,0x8A,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0xA2,0xA3,0xA4,0xA5,0xA6,
        0xA7,0xA8,0xA9,0xAA,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xC2,0xC3,0xC4,
        0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xE2,
        0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,
        0xFA,0xFF,0xDA,0x00,0x0C,0x03,0x01,0x00,0x02,0x11,0x03,0x11,0x00,0x3F,0x00,0x86,
        0x8A,0x28,0xAF,0xCF,0x0F,0xD5,0x8F,0xFF,0xD9
    };
    sp_load_index("{\"img_x_len\":10,\"img_y_len\":10,\"img_x_size\":80,\"img_y_size\":45,\"image\":[\"s\"]}");
    sp_set_sheet_jpeg(0, k_sof0_jpg, sizeof k_sof0_jpg);
    ui_show(PAGE_PLAYER);
    ui_tick();
    {
        const uint8_t sof2[] = { 0xFF, 0xD8, 0xFF, 0xC2, 0x00, 0x0B, 0x08, 0x00, 0x10, 0x00, 0x10 };
        uint8_t *dummy = NULL;
        int dw = 0, dh = 0;
        bili_log("[T4.3] SP_SOF2 rc=%d", sp_decode_jpeg_bgra(sof2, sizeof sof2, &dummy, &dw, &dh));
    }
    sp_begin();
    sp_update(10000, 100000);
    sp_update(10000, 100000);
    sp_update(55000, 100000);
    sp_update(99999, 100000);
    ui_tick();
    sp_end();

    /* T4.4 播客受控息屏真机验证 */
    pg_podcast_enter(12345LL, 67890LL);
    ui_tick();
    pg_podcast_set_timer(15);
    int sof_rc = pg_podcast_screen_off();
    bili_log("[T4.4] SCREEN_OFF rc=%d audio=%d render=%d",
             sof_rc, ls_audio_allowed(), ls_render_allowed());
    pg_podcast_wake();
    pg_podcast_exit();
    ui_tick();

    /* T4.2 离线缓存闭环与本地 AVIO 起播/seek 真机验证 */
    bs_auth_init("/userdisk/bilipen");
    int cs_rc = cs_open("/userdisk/bilipen/cache");
    int cv_rc = -1, cp_rc = -1;
    uint32_t ap = 0, vp = 0;
    if (cs_rc == 0) {
        char url[512];
        snprintf(url, sizeof url, BS_EP_PLAYURL_FMT, "BV1GJ411x7h7", 137649199LL, 16);
        char *js = NULL;
        if (bs_http_get_json(url, NULL, &js) == 0 && js) {
            PlayConfig online_cfg;
            char err[64] = { 0 };
            if (bs_playurl_to_config(js, 16, &online_cfg, err, sizeof err) == 0) {
                if (cp_cache_stream("BV1GJ411x7h7", 137649199LL, &online_cfg, 512LL * 1024LL) == 0) {
                    cv_rc = cs_verify("BV1GJ411x7h7", 137649199LL);
                    bili_log("[T4.2] CACHE_VERIFY rc=%d", cv_rc);
                    cp_rc = cp_play_offline("BV1GJ411x7h7", 137649199LL, 0);
                    for (int i = 0; i < 30 && cp_rc == 0; ++i) {
                        struct timespec ts = { 0, 100000000L };
                        nanosleep(&ts, NULL);
                        pl_get_stats(&ap, &vp);
                        if (ap > 0 && vp > 0) break;
                    }
                    if (cp_rc == 0) {
                        pl_seek(2000);
                        struct timespec ts2 = { 0, 300000000L };
                        nanosleep(&ts2, NULL);
                        pl_get_stats(&ap, &vp);
                    }
                    pl_stop();
                }
            }
            bs_http_free(js);
        }
        cs_close();
    }
    bili_log("[T4.2] OFFLINE_PLAY cs=%d verify=%d rc=%d a_pkts=%u v_pkts=%u",
             cs_rc, cv_rc, cp_rc, (unsigned)ap, (unsigned)vp);

    ui_show(PAGE_HOME);
    ui_tick();
    return JS_NewInt32(ctx, 1);
}

static JSValue js_play_stats(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    uint32_t ap = 0, vp = 0;
    char buf[256];
    (void)this_val; (void)argc; (void)argv;
    pl_get_stats(&ap, &vp);
    snprintf(buf, sizeof buf,
             "{\"running\":%d,\"threads\":%d,\"aPkts\":%u,\"vPkts\":%u,\"vdec\":%u,\"wait\":%u,\"masterMs\":%" PRId64 "}",
             pl_is_running(), pl_thread_count(), (unsigned)ap, (unsigned)vp,
             (unsigned)vdec_decoded_count(), (unsigned)vdec_wait_count(), pl_master_pts_ms());
    return JS_NewString(ctx, buf);
}

static JSValue js_play_set_speed(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    double sp = 1.0;
    (void)this_val;
    if (argc >= 1) JS_ToFloat64(ctx, &sp, argv[0]);
    return JS_NewInt32(ctx, pl_set_speed((float)sp));
}

static JSValue js_play_vdec_stats(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    char buf[768];
    (void)this_val; (void)argc; (void)argv;
    if (vdec_stats(buf, sizeof buf) != 0) return JS_NewString(ctx, "{}");
    return JS_NewString(ctx, buf);
}

static JSValue js_play_vp_bench(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int n = 200;
    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &n, argv[0]);
    if (n <= 0) n = 200;
    vp_reset_mismatch();
    for (int i = 0; i < n; i++) {
        int mode = i % 3;
        int x = 0, y = 0, w = 0, h = 0;
        if (lm_video_rect(mode, &x, &y, &w, &h) == 0) {
            pl_set_viewport(w, h, mode);
        }
    }
    /* 恢复工作台视口 */
    pl_set_viewport(lm_get()->videoW, lm_get()->videoH, 0);
    uint32_t mm = vp_mismatch_count();
    bili_log("[T2.5] VP_BENCH n=%d mismatch=%u threads=%d", n, (unsigned)mm, pl_thread_count());
    return JS_NewInt32(ctx, (int)mm);
}

static JSValue js_play_test_hevc(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val; (void)argc; (void)argv;
    AVCodecParameters par;
    memset(&par, 0, sizeof par);
    par.codec_type = AVMEDIA_TYPE_VIDEO;
    par.codec_id = AV_CODEC_ID_HEVC;
    int rc = vdec_open(&par, (AVRational){ 1, 1000 });
    return JS_NewInt32(ctx, rc);
}

static int dm_append_vi(uint8_t *out, int pos, uint64_t v)
{
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        out[pos++] = b;
    } while (v);
    return pos;
}

static int dm_append_test_elem(uint8_t *seg, int pos, int32_t prog_ms, const char *txt)
{
    uint8_t sub[128];
    int p = 0;
    sub[p++] = 0x10; p = dm_append_vi(sub, p, (uint64_t)(uint32_t)prog_ms);
    sub[p++] = 0x28; p = dm_append_vi(sub, p, 0xFFFFFFu);
    int slen = (int)strlen(txt);
    sub[p++] = 0x3A; p = dm_append_vi(sub, p, (uint64_t)slen);
    memcpy(sub + p, txt, (size_t)slen); p += slen;
    seg[pos++] = 0x0A;
    pos = dm_append_vi(seg, pos, (uint64_t)p);
    memcpy(seg + pos, sub, (size_t)p);
    return pos + p;
}

static JSValue js_play_dm_toggle(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    int on = 0;
    (void)this_val;
    if (argc >= 1) JS_ToInt32(ctx, &on, argv[0]);
    if (on) {
        uint8_t seg[512];
        int pos = 0;
        pos = dm_append_test_elem(seg, pos, 500, "BILIPEN DM 1");
        pos = dm_append_test_elem(seg, pos, 1500, "BILIPEN DM 2");
        pos = dm_append_test_elem(seg, pos, 3000, "BILIPEN DM 3");
        pos = dm_append_test_elem(seg, pos, 6000, "BILIPEN DM 4");
        pos = dm_append_test_elem(seg, pos, 8000, "BILIPEN DM 5");
        dm_load_seg(seg, (size_t)pos);
        vdec_set_danmaku_enabled(1);
        bili_log("[T2.6] DM_ON tracks=%d", dm_track_count());
    } else {
        vdec_set_danmaku_enabled(0);
        dm_clear();
        bili_log("[T2.6] DM_OFF");
    }
    return JS_NewInt32(ctx, dm_track_count());
}

/* ---------------------------------------------------------------- M0 诊断 */
/* bili.debugLog(msg) -> int
 * 仅用于 M0 阶段把 JS 侧异常/状态写进 /userdisk/bilipen/debug.log（C-40 的统一落点），
 * 因为宿主的 console 输出不落盘、排查只能靠猜。M4 前随 calib_frame 一起移除。 */
static JSValue js_debug_log(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    const char *msg;

    (void)this_val;
    if (argc < 1) return JS_NewInt32(ctx, -1);
    msg = JS_ToCString(ctx, argv[0]);
    if (!msg) return JS_NewInt32(ctx, -1);
    bili_log("[JS] %s", msg);
    JS_FreeCString(ctx, msg);
    return JS_NewInt32(ctx, 0);
}

/* ---------------------------------------------------------------- 模块注册 */

static const JSCFunctionListEntry bili_funcs[] = {
    JS_CFUNC_DEF("probeDisplay", 0, js_probe_display),
    JS_CFUNC_DEF("init", 1, js_init),
    JS_CFUNC_DEF("lifecycle", 1, js_lifecycle),
    JS_CFUNC_DEF("pull", 1, js_pull),
    JS_CFUNC_DEF("feedTouch", 3, js_feed_touch),
    JS_CFUNC_DEF("handleBack", 0, js_handle_back),
    JS_CFUNC_DEF("touchStart", 0, js_touch_start),
    JS_CFUNC_DEF("touchStop", 0, js_touch_stop),
    JS_CFUNC_DEF("touchStats", 0, js_touch_stats),
    JS_CFUNC_DEF("audioProbe", 0, js_audio_probe),
    JS_CFUNC_DEF("setVolumeGain", 1, js_set_volume_gain),
    JS_CFUNC_DEF("audioToneAuto", 0, js_audio_tone_auto),
    JS_CFUNC_DEF("systemVolume", 0, js_system_volume),
    JS_CFUNC_DEF("imeAuto", 0, js_ime_auto),
    JS_CFUNC_DEF("benchFrames", 1, js_bench_frames),
    JS_CFUNC_DEF("audioTone", 1, js_audio_tone),
    JS_CFUNC_DEF("audioToneAsync", 1, js_audio_tone_async),
    JS_CFUNC_DEF("audioVolumeDump", 1, js_audio_volume_dump),
    JS_CFUNC_DEF("audioProbeDevices", 0, js_audio_probe_devices),
    JS_CFUNC_DEF("notifySys", 1, js_notify_sys),
    JS_CFUNC_DEF("pollAction", 0, js_poll_action),
    JS_CFUNC_DEF("isCalibMode", 0, js_is_calib_mode),
    JS_CFUNC_DEF("m2TestRun", 0, js_m2_test_run),
    JS_CFUNC_DEF("m3TestRun", 0, js_m3_test_run),
    JS_CFUNC_DEF("playTestAuto", 0, js_play_test_auto),
    JS_CFUNC_DEF("playStop", 0, js_play_stop),
    JS_CFUNC_DEF("playSeek", 1, js_play_seek),
    JS_CFUNC_DEF("playStats", 0, js_play_stats),
    JS_CFUNC_DEF("playSetSpeed", 1, js_play_set_speed),
    JS_CFUNC_DEF("playVdecStats", 0, js_play_vdec_stats),
    JS_CFUNC_DEF("playVpBench", 1, js_play_vp_bench),
    JS_CFUNC_DEF("playTestHevc", 0, js_play_test_hevc),
    JS_CFUNC_DEF("playDmToggle", 1, js_play_dm_toggle),
    JS_CFUNC_DEF("debugLog", 1, js_debug_log),
};
#define BILI_FUNC_COUNT ((int)(sizeof bili_funcs / sizeof bili_funcs[0]))

static int bili_module_init(JSContext *ctx, JSModuleDef *m)
{
    JSValue default_obj;

    bili_log("[T1.3] module_init");

    default_obj = JS_NewObject(ctx);
    if (JS_IsException(default_obj)) return -1;
    /* 2020-07-05 的 JS_SetPropertyFunctionList 返回 void（quickjs.h:1003） */
    JS_SetPropertyFunctionList(ctx, default_obj, bili_funcs, BILI_FUNC_COUNT);

    if (JS_SetModuleExportList(ctx, m, bili_funcs, BILI_FUNC_COUNT) < 0) {
        JS_FreeValue(ctx, default_obj);
        return -1;
    }
    if (JS_SetModuleExport(ctx, m, "default", default_obj) < 0) {
        return -1;
    }
    return 0;
}

static JSModuleDef *bili_module_load(JSContext *ctx, const char *module_name)
{
    JSModuleDef *m;

    bili_log("[T1.3] module_load(%s)", module_name ? module_name : "(null)");
    m = JS_NewCModule(ctx, module_name, bili_module_init);
    if (!m) return NULL;
    if (JS_AddModuleExportList(ctx, m, bili_funcs, BILI_FUNC_COUNT) < 0) return NULL;
    if (JS_AddModuleExport(ctx, m, "default") < 0) return NULL;
    return m;
}

__attribute__((visibility("default"))) void custom_init_jsapis(void)
{
    /* 模块名固定 "bili"：与 libjsapi_bili_1001.so、JS 侧 import bili from 'bili' 三者一致（C-21） */
    int rc = registerCModuleLoader("bili", bili_module_load);
    bili_log("[T1.3] custom_init_jsapis -> registerCModuleLoader rc=%d", rc);
}
