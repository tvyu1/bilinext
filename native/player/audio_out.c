#include "player/audio_out.h"

#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---------------- 日志（C-40 统一落点） ---------------- */
#define AO_LOG_DIR  "/userdisk/bilipen"
#define AO_LOG_FILE "/userdisk/bilipen/debug.log"

static void ao_log(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    FILE *f;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    mkdir(AO_LOG_DIR, 0755);
    f = fopen(AO_LOG_FILE, "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

/* ============================================================
 * tinyalsa 直出（设备真实用法：HAL 就是 pcm_open(card0,dev0,PCM_OUT) + pcm_writei）
 *
 * 为什么不用 alsa-lib：实测 snd_pcm_open("default") 在本机失败——设备音频栈绕过
 * alsa-lib 的插件/配置层，直接用 tinyalsa 找 /dev/snd/pcmC*D*。
 *
 * pcm_config 布局自证：开成功后用 pcm_get_rate/pcm_get_channels 读回，
 * 与请求值一致才认定布局正确；否则换"前置字段"变体重试一次（ABI 差异实测兜底）。
 * ============================================================ */
typedef struct ta_pcm ta_pcm;

typedef ta_pcm *(*ta_open_fn)(unsigned int card, unsigned int device, unsigned int flags, void *config);
typedef int (*ta_writei_fn)(ta_pcm *pcm, const void *data, unsigned int frames);
typedef int (*ta_close_fn)(ta_pcm *pcm);
typedef unsigned int (*ta_get_u_fn)(const ta_pcm *pcm);
typedef int (*ta_is_ready_fn)(const ta_pcm *pcm);

typedef struct {
    void *lib;
    ta_open_fn open;
    ta_writei_fn writei;
    ta_close_fn close;
    ta_get_u_fn get_rate;
    ta_get_u_fn get_channels;
    ta_is_ready_fn is_ready;
} ta_bind;

/* 全局状态 */
static int g_backend = AO_BACKEND_NONE;
static int g_last_err;
static int g_rate = 44100;
static int g_channels = 2;

static ta_bind g_ta;
static ta_pcm *g_ta_pcm;
static int g_ta_layout = 0;      /* 0=经典布局 1=前置 0x18 变体 */
static unsigned g_ta_flags = 0;  /* 0=PCM_OUT */

/* 68 字节留白：兼容比经典 36 字节更长的结构体（多出的字段保持 0）。 */
typedef struct {
    unsigned char raw[96];
} ta_cfg_bytes;

static void cfg_set_u32(ta_cfg_bytes *c, int off, unsigned int v)
{
    memcpy(&c->raw[off], &v, 4);
}

static void cfg_fill(ta_cfg_bytes *c, int layout, unsigned ch, unsigned rate, unsigned period, unsigned periods)
{
    memset(c, 0, sizeof *c);
    if (layout == 0) {
        /* 经典 tinyalsa：channels, rate, period_size, period_count, format(=0 S16_LE) */
        cfg_set_u32(c, 0, ch);
        cfg_set_u32(c, 4, rate);
        cfg_set_u32(c, 8, period);
        cfg_set_u32(c, 12, periods);
        cfg_set_u32(c, 16, 0); /* PCM_FORMAT_S16_LE */
    } else {
        /* 变体：前 0x14 字节属于其它字段，channels 在 0x14、rate 在 0x18（逆向报告"rate 在配置结构 +0x18"） */
        cfg_set_u32(c, 0x14, ch);
        cfg_set_u32(c, 0x18, rate);
        cfg_set_u32(c, 0x1c, period);
        cfg_set_u32(c, 0x20, periods);
        cfg_set_u32(c, 0x24, 0);
    }
}

static int ta_load(void)
{
    if (g_ta.lib) return 0;
    g_ta.lib = dlopen("libtinyalsa.so.2", RTLD_NOW);
    if (!g_ta.lib) g_ta.lib = dlopen("libtinyalsa.so", RTLD_NOW);
    if (!g_ta.lib) {
        ao_log("[T1.6] dlopen libtinyalsa 失败");
        return -1;
    }
    g_ta.open = (ta_open_fn)dlsym(g_ta.lib, "pcm_open");
    g_ta.writei = (ta_writei_fn)dlsym(g_ta.lib, "pcm_writei");
    g_ta.close = (ta_close_fn)dlsym(g_ta.lib, "pcm_close");
    g_ta.get_rate = (ta_get_u_fn)dlsym(g_ta.lib, "pcm_get_rate");
    g_ta.get_channels = (ta_get_u_fn)dlsym(g_ta.lib, "pcm_get_channels");
    g_ta.is_ready = (ta_is_ready_fn)dlsym(g_ta.lib, "pcm_is_ready");
    if (!g_ta.open || !g_ta.writei || !g_ta.close) {
        ao_log("[T1.6] tinyalsa 符号不全");
        dlclose(g_ta.lib);
        memset(&g_ta, 0, sizeof g_ta);
        return -1;
    }
    return 0;
}

/* 尝试一种布局 + flags 组合打开；成功返回 0 并设置 g_ta_pcm/g_ta_layout/g_ta_flags */
static int ta_try_open(unsigned ch, unsigned rate)
{
    ta_cfg_bytes cfg;
    unsigned flags_set[2];
    int li, fi;

    flags_set[0] = 0x00000000u;      /* 经典 PCM_OUT */
    flags_set[1] = 0x10000000u;      /* 逆向报告里 HAL 用的方向位 */

    for (li = 0; li < 2; li++) {
        for (fi = 0; fi < 2; fi++) {
            ta_pcm *p;
            cfg_fill(&cfg, li, ch, rate, 1024, 4);
            p = g_ta.open(0u, 0u, flags_set[fi], &cfg);
            if (!p) continue;
            if (g_ta.is_ready && !g_ta.is_ready(p)) {
                g_ta.close(p);
                continue;
            }
            /* 布局自证：读回的 rate/channels 必须与请求一致 */
            if (g_ta.get_rate && g_ta.get_channels) {
                unsigned r = g_ta.get_rate(p);
                unsigned c = g_ta.get_channels(p);
                if (r != rate || c != ch) {
                    ao_log("[T1.6] layout%d flag0x%x 打开成功但读回 rate=%u ch=%u（不符），跳过",
                           li, flags_set[fi], r, c);
                    g_ta.close(p);
                    continue;
                }
            }
            g_ta_pcm = p;
            g_ta_layout = li;
            g_ta_flags = flags_set[fi];
            ao_log("[T1.6] tinyalsa 打开成功 layout=%d flags=0x%x %uHz/%uch", li, flags_set[fi], rate, ch);
            return 0;
        }
    }
    return -1;
}

/* ---------------- alsa-lib 后备（本机实测 default 打不开，保留以便换机） ---------------- */
typedef struct snd_pcm snd_pcm_t;
typedef int (*alsa_open_fn)(snd_pcm_t **, const char *, int, int);
typedef int (*alsa_params_fn)(snd_pcm_t *, int, int, unsigned, unsigned, int, unsigned);
typedef long (*alsa_writei_fn)(snd_pcm_t *, const void *, unsigned long);
typedef int (*alsa_close_fn)(snd_pcm_t *);

static struct {
    void *lib;
    alsa_open_fn open;
    alsa_params_fn params;
    alsa_writei_fn writei;
    alsa_close_fn close;
} g_alsa;
static snd_pcm_t *g_alsa_pcm;

static int alsa_load(void)
{
    if (g_alsa.lib) return 0;
    g_alsa.lib = dlopen("libasound.so.2", RTLD_NOW);
    if (!g_alsa.lib) return -1;
    g_alsa.open = (alsa_open_fn)dlsym(g_alsa.lib, "snd_pcm_open");
    g_alsa.params = (alsa_params_fn)dlsym(g_alsa.lib, "snd_pcm_set_params");
    g_alsa.writei = (alsa_writei_fn)dlsym(g_alsa.lib, "snd_pcm_writei");
    g_alsa.close = (alsa_close_fn)dlsym(g_alsa.lib, "snd_pcm_close");
    if (!g_alsa.open || !g_alsa.params || !g_alsa.writei || !g_alsa.close) {
        dlclose(g_alsa.lib);
        memset(&g_alsa, 0, sizeof g_alsa);
        return -1;
    }
    return 0;
}

/* ---------------- 宿主后端：仅探测 ----------------
 * 逆向结论：宿主的音频接口是 C++ 方法 YDALAPI::YAudioModule::writePcm
 * （定义在 libyddal_business.so，pimpl；调用需先构造实例，跨 C++ ABI 风险高）。
 * 本实现只探测符号是否存在，作为 U-05 证据，**不作为产品路径**。 */
#define HOST_WRITE_PCM_SYMBOL "_ZN8YDALAPI13YAudioModule8writePcmEPKvj"

static int host_symbol_present(void)
{
    void *h = dlopen(NULL, RTLD_NOW);
    void *sym;

    if (!h) return 0;
    sym = dlsym(h, HOST_WRITE_PCM_SYMBOL);
    dlclose(h);
    return sym != NULL;
}

/* ---------------- 公开接口 ---------------- */

int ao_probe(void)
{
    int host_ok;

    g_backend = AO_BACKEND_NONE;

    /* A 路（首选）：tinyalsa 直出，与设备 HAL 同路径 */
    if (access("/dev/snd/pcmC0D0p", R_OK | W_OK) == 0 && ta_load() == 0) {
        if (ta_try_open(2, 44100) == 0) {
            g_ta.close(g_ta_pcm);
            g_ta_pcm = NULL;
            g_backend = AO_BACKEND_ALSA;
            ao_log("[T1.6] ao_probe -> DIRECT(1, tinyalsa)");
            return g_backend;
        }
        ao_log("[T1.6] ao_probe: tinyalsa 打不开（可能被占用）");
    }

    /* A2：alsa-lib（换机后备） */
    if (alsa_load() == 0) {
        snd_pcm_t *p = NULL;
        if (g_alsa.open(&p, "default", 0, 0) == 0) {
            g_alsa.close(p);
            g_backend = AO_BACKEND_ALSA;
            ao_log("[T1.6] ao_probe -> DIRECT(1, alsa-lib default)");
            return g_backend;
        }
    }

    host_ok = host_symbol_present();
    if (host_ok) {
        g_backend = AO_BACKEND_HOST;
        ao_log("[T1.6] ao_probe -> HOST(2)（仅探测到符号，不调用）");
        return g_backend;
    }

    ao_log("[T1.6] ao_probe -> NONE(0)");
    return g_backend;
}

int ao_open(int rate, int channels)
{
    if (rate <= 0) rate = 44100;
    if (channels <= 0) channels = 2;
    if (g_backend == AO_BACKEND_NONE && ao_probe() == AO_BACKEND_NONE) return -1;

    if (g_backend == AO_BACKEND_ALSA) {
        if (g_ta_pcm || g_alsa_pcm) return 0;
        if (ta_load() == 0 && ta_try_open((unsigned)channels, (unsigned)rate) == 0) {
            g_rate = rate;
            g_channels = channels;
            return 0;
        }
        if (alsa_load() == 0) {
            int rc = g_alsa.open(&g_alsa_pcm, "default", 0, 0);
            if (rc == 0) {
                rc = g_alsa.params(g_alsa_pcm, 2 /*S16_LE*/, 3 /*RW_INTERLEAVED*/,
                                   (unsigned)channels, (unsigned)rate, 1, 100000);
                if (rc == 0) {
                    g_rate = rate;
                    g_channels = channels;
                    return 0;
                }
                g_alsa.close(g_alsa_pcm);
                g_alsa_pcm = NULL;
            }
        }
        return -2;
    }
    return -1;   /* HOST 后端本实现不提供播放 */
}

int ao_write(const int16_t *pcm, int frames)
{
    if (!pcm || frames <= 0) return -1;

    if (g_ta_pcm) {
        int rc = g_ta.writei(g_ta_pcm, pcm, (unsigned int)frames);
        /* 实测：本机 tinyalsa 的 pcm_writei 成功时返回"已写帧数"（4410），
         * 不是 0；只有负值才是错误。首帧打点一次便于确认。 */
        if (rc < 0) {
            g_last_err = rc;
            ao_log("[T1.6] pcm_writei 失败 rc=%d", rc);
            return -2;
        }
        if (g_last_err == 0 && rc > 0) {
            ao_log("[T1.6] pcm_writei 首次返回 %d（frames=%d）", rc, frames);
            g_last_err = 1;   /* 仅用于"已打点"标记，不代表错误 */
        }
        return frames;
    }
    if (g_alsa_pcm) {
        long n = g_alsa.writei(g_alsa_pcm, pcm, (unsigned long)frames);
        if (n < 0) {
            g_last_err = (int)n;
            return -2;
        }
        return (int)n;
    }
    return -1;
}

void ao_close(void)
{
    if (g_ta_pcm) {
        g_ta.close(g_ta_pcm);
        g_ta_pcm = NULL;
        ao_log("[T1.6] ao_close 释放 tinyalsa 句柄");
    }
    if (g_alsa_pcm) {
        g_alsa.close(g_alsa_pcm);
        g_alsa_pcm = NULL;
        ao_log("[T1.6] ao_close 释放 alsa 句柄");
    }
}

int ao_backend(void)
{
    return g_backend;
}

int ao_last_error(void)
{
    return g_last_err;
}

int ao_selftest_tone(int duration_ms)
{
    static int16_t buf[4410 * 2];
    int chunks, i, c;

    if (duration_ms <= 0) duration_ms = 1000;
    if (ao_open(44100, 2) != 0) return -1;

    for (i = 0; i < 4410; i++) {
        int16_t v = ((i % 44) < 22) ? (int16_t)12000 : (int16_t)-12000;
        buf[i * 2 + 0] = v;
        buf[i * 2 + 1] = v;
    }

    chunks = duration_ms / 100;
    if (chunks <= 0) chunks = 1;
    for (c = 0; c < chunks; c++) {
        if (ao_write(buf, 4410) < 0) {
            ao_close();
            return -3;
        }
    }
    ao_close();
    return 0;
}
