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

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "bridge/calib_frame.h"
#include "bridge/frame_pool.h"
#include "bridge/lifecycle.h"
#include "bridge/probe.h"
#include "common/json_lite.h"

/* 宿主导出（libjsapi_proxy.so）；本 .so 不链接它，由宿主进程按 RTLD_GLOBAL 解析。 */
extern int registerCModuleLoader(const char *name,
                                 JSModuleDef *(*load_fn)(JSContext *, const char *));

/* 诊断日志（C-40：C 侧日志落 /userdisk/bilipen/debug.log） */
#define BILI_LOG_DIR  "/userdisk/bilipen"
#define BILI_LOG_FILE "/userdisk/bilipen/debug.log"

static void bili_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    int n;
    FILE *f;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;

    mkdir(BILI_LOG_DIR, 0755);              /* 已存在则忽略 */
    f = fopen(BILI_LOG_FILE, "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

/* ---------------------------------------------------------------- 全局状态 */

static FramePool *g_fp;
static int g_W;
static int g_H;
static uint32_t g_pull_calls;      /* pull 调用次数（含未拷贝） */
static uint32_t g_logged_copy;     /* 已落盘的 copy_count 值 */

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

/* 幂等初始化（C-22）：同尺寸重复调用直接复用；尺寸变化才重建。 */
static int bili_init_impl(const char *cfg_json)
{
    int w = 0, h = 0;

    if (!cfg_json) return -1;
    if (json_lite_get_int(cfg_json, "w", &w) != 0) return -1;
    if (json_lite_get_int(cfg_json, "h", &h) != 0) return -1;
    if (w <= 0 || h <= 0) return -1;

    if (g_fp && (g_W != w || g_H != h)) {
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

    /* 状态机：只有从 DESTROY 出发才走重建入口 ls_boot（C-43）；
     * 其它状态重复 init 视为幂等（C-22），保持原状态。 */
    if (ls_current() == LS_APP_DESTROY) {
        if (ls_boot() != 0) return -1;
    }

    /* 首帧：校准图案画进 back 再发布（T1.2 的图案，M4 前由编译期开关移除） */
    if (calib_frame_draw(fp_begin_write(g_fp), w, h) == 0) {
        fp_commit(g_fp);
    }
    bili_log("[T1.3] init ok %dx%d bytes=%d seq=%u", w, h, w * h * 4, (unsigned)fp_seq(g_fp));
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
    if (ls_transition(next) != 0) {
        bili_log("[T1.3] lifecycle(%d) 非法迁移，当前 %d", state, (int)ls_current());
        return JS_NewInt32(ctx, -2);
    }
    if (next == LS_APP_DESTROY && g_fp) {
        fp_destroy(g_fp);
        g_fp = NULL;
        g_W = g_H = 0;
        bili_log("[T1.3] lifecycle destroy 已回收帧池");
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
        bili_log("[T1.3] pull: 状态 %d 不允许渲染", (int)ls_current());
        return JS_NewInt32(ctx, -3);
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
