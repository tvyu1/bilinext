/*
 * 宿主注册入口：整个 .so 唯一导出符号（C-16），无参无返回。
 *
 * 宿主侧契约（T1.1 实测反推，见 README D-32）：
 *   1) 宿主 dlopen 本 .so（cfg.json 里 debugger.dlopen_global=true，即 RTLD_GLOBAL），
 *      用 dlsym 找 custom_init_jsapis 并调用（libfalcon.so 内可见
 *      "custom_init_jsapis before/after" 与 "dlsym in custom_init_jsapis" 日志串）；
 *   2) 本函数内调用宿主导出的 registerCModuleLoader(name, load_fn) 注册 QuickJS C 模块；
 *   3) load_fn 的签名是 JSModuleDef *(*)(JSContext *, const char *)，
 *      内部走标准 QuickJS C 模块流程（JS_NewCModule / JS_AddModuleExportList / JS_SetModuleExport）。
 * 该签名由 libjsapi_proxy.so 里 registerCModuleLoader 的反汇编确认（r0=name, r1=load_fn），
 * 与 PLAN 原稿猜测的 (ctx, module, JSCFunctionListEntry*, len) 不同。
 *
 * 注意（D-08）：C-16 要求全量 -fvisibility=hidden，而 ELF 的 version-script 无法把 hidden
 * 符号提升为导出符号——若本函数不带 visibility("default")，nm -D --defined-only 会得到 0 个符号。
 */
#include "quickjs.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "bridge/probe.h"

/* 宿主导出（libjsapi_proxy.so）；本 .so 不链接它，由宿主进程按 RTLD_GLOBAL 解析。 */
extern int registerCModuleLoader(const char *name,
                                 JSModuleDef *(*load_fn)(JSContext *, const char *));

/* 最小日志（C-40：C++/C 侧日志落 /userdisk/bilipen/debug.log）。
 * M0 阶段只做"注册链路是否被打通"的取证，T1.7 再换成正式 logger。 */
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

    mkdir(BILI_LOG_DIR, 0755); /* 已存在则忽略（EEXIST） */
    f = fopen(BILI_LOG_FILE, "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

/* bili.probeDisplay() -> string（键名与 gang.txt §3.5 一致；source 为附加字段，便于真机判读探测级别） */
static JSValue js_probe_display(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    DisplayInfo di;
    char buf[128];

    (void)this_val;
    (void)argc;
    (void)argv;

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

static const JSCFunctionListEntry bili_funcs[] = {
    JS_CFUNC_DEF("probeDisplay", 0, js_probe_display),
};
#define BILI_FUNC_COUNT ((int)(sizeof bili_funcs / sizeof bili_funcs[0]))

/* QuickJS C 模块初始化：给具名导出赋值，并额外挂一个 default 对象，
 * 兼容 `import bili from 'bili'` 与 `require('bili').probeDisplay()` 两种写法。 */
static int bili_module_init(JSContext *ctx, JSModuleDef *m)
{
    JSValue default_obj;

    bili_log("[T1.1] module_init");

    default_obj = JS_NewObject(ctx);
    if (JS_IsException(default_obj)) {
        return -1;
    }
    /* 注意：2020-07-05 的 JS_SetPropertyFunctionList 返回 void（见 quickjs.h:1003），不能判返回值 */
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

/* 模块加载回调：宿主在 JS 侧首次 import/require 'bili' 时调用。 */
static JSModuleDef *bili_module_load(JSContext *ctx, const char *module_name)
{
    JSModuleDef *m;

    bili_log("[T1.1] module_load(%s)", module_name ? module_name : "(null)");
    m = JS_NewCModule(ctx, module_name, bili_module_init);
    if (!m) {
        return NULL;
    }
    if (JS_AddModuleExportList(ctx, m, bili_funcs, BILI_FUNC_COUNT) < 0) {
        return NULL;
    }
    if (JS_AddModuleExport(ctx, m, "default") < 0) {
        return NULL;
    }
    return m;
}

__attribute__((visibility("default"))) void custom_init_jsapis(void)
{
    /* 模块名固定 "bili"：与 libjsapi_bili_1001.so、JS 侧 import bili from 'bili' 三者一致（C-21）。 */
    int rc = registerCModuleLoader("bili", bili_module_load);
    bili_log("[T1.1] custom_init_jsapis -> registerCModuleLoader rc=%d", rc);

    /* T1.3 起在此注册帧通道；T1.4 触摸；T3.9 生命周期动作队列。 */
}
