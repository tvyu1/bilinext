#include "player/audio_out.h"
#include "player/audio_clock.h"
#include "bridge/lifecycle.h"
#include "common/log_util.h"

#include <dlfcn.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>

static void ao_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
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
typedef struct ta_pcm_params ta_pcm_params;

typedef ta_pcm *(*ta_open_fn)(unsigned int card, unsigned int device, unsigned int flags, void *config);
typedef int (*ta_writei_fn)(ta_pcm *pcm, const void *data, unsigned int frames);
typedef int (*ta_close_fn)(ta_pcm *pcm);
typedef unsigned int (*ta_get_u_fn)(const ta_pcm *pcm);
typedef int (*ta_is_ready_fn)(const ta_pcm *pcm);
typedef const char *(*ta_get_err_fn)(const ta_pcm *pcm);
typedef ta_pcm_params *(*ta_params_get_fn)(unsigned int card, unsigned int device, unsigned int flags);
typedef void (*ta_params_free_fn)(ta_pcm_params *params);
typedef unsigned int (*ta_params_mm_fn)(const ta_pcm_params *params, int param);
typedef int (*ta_params_fmt_fn)(const ta_pcm_params *params, int format);

enum {
    TA_PARAM_CHANNELS    = 5,
    TA_PARAM_RATE        = 6,
    TA_PARAM_PERIOD_SIZE = 8,
    TA_PARAM_PERIODS     = 10
};

enum {
    TA_FMT_S16_LE = 0,
    TA_FMT_S32_LE = 1
};

typedef struct {
    void *lib;
    ta_open_fn open;
    ta_writei_fn writei;
    ta_close_fn close;
    ta_get_u_fn get_rate;
    ta_get_u_fn get_channels;
    ta_is_ready_fn is_ready;
    ta_get_err_fn get_error;
    ta_params_get_fn params_get;
    ta_params_free_fn params_free;
    ta_params_mm_fn params_min;
    ta_params_mm_fn params_max;
    ta_params_fmt_fn params_fmt_test;
} ta_bind;

/* 全局状态 */
static void *g_vmix;                  /* 常开的 mixer 句柄（void* 避开前置类型依赖） */
static void *g_vctl;                  /* "DAC LINEOUT Volume" 控件 */
static int g_vmin, g_vmax;            /* 控件范围 */
static int g_gain_num = 256, g_gain_den = 256;  /* 软件增益（Q8），默认 1.0 */
static int g_vol_last = -1;

static pthread_mutex_t g_ao_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_vol_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_bt_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_backend = AO_BACKEND_NONE;
static int g_last_err;
static int g_rate = 44100;
static int g_channels = 2;
static int g_active_route = AO_ROUTE_SPK;
static int g_armed_route = AO_ROUTE_SPK;
static int g_active_usb_card = -1;
static int g_active_usb_dev = 0;
static int g_failed_usb_card = -1;
static long long g_failed_usb_until_ms = 0;
static int g_usb_fail_streak = 0;
static int g_analog_hint_logged = 0;
static int g_becoming_noisy = 0;

static long long mono_ms_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

/* 探测系统是否具备完整蓝牙/ALSA音频栈：
 * Y09/A7/A7P 带 /usr/lib/libasound.so.2 与完整 libyddal_business.so（含 bluealsa 蓝牙栈）；
 * A6P 无蓝牙、无 libasound.so.2，其 libyddal_business.so 为 681KB 精简分支（缺 is_open、pimpl 尺寸不同），
 * 强制走同哈希 libtinyalsa.so.2 直出可彻底根除 A6P 关闭/运行死机，同时通过动态 USB 声卡探测支持 Type-C 数字耳机。 */
static int has_bt_alsa_stack(void)
{
    static int s_cached = -1;
    if (s_cached < 0) {
        s_cached = (access("/usr/lib/libasound.so.2", R_OK) == 0 ||
                    access("/lib/libasound.so.2", R_OK) == 0) ? 1 : 0;
    }
    return s_cached;
}

static ta_bind g_ta;
static ta_pcm *g_ta_pcm;
static int g_ta_layout = 0;      /* 0=经典布局 1=前置 0x18 变体 */
static unsigned g_ta_flags = 0;  /* 恒为 0=PCM_OUT（严禁使用 0x10000000 PCM_IN） */
static int g_ta_hw_channels = 2;
static int g_ta_hw_fmt = TA_FMT_S16_LE;

/* 68 字节留白：兼容比经典 36 字节更长的结构体（多出的字段保持 0）。 */
typedef struct {
    unsigned char raw[96];
} ta_cfg_bytes;

static void cfg_set_u32(ta_cfg_bytes *c, int off, unsigned int v)
{
    memcpy(&c->raw[off], &v, 4);
}

static void cfg_fill(ta_cfg_bytes *c, int layout, unsigned ch, unsigned rate,
                     unsigned period, unsigned periods, unsigned fmt)
{
    memset(c, 0, sizeof *c);
    if (layout == 0) {
        /* 经典 tinyalsa：channels, rate, period_size, period_count, format,
         * start_threshold, stop_threshold, silence_threshold（对齐 A6P libydhal_audio.so.2.0） */
        cfg_set_u32(c, 0, ch);
        cfg_set_u32(c, 4, rate);
        cfg_set_u32(c, 8, period);
        cfg_set_u32(c, 12, periods);
        cfg_set_u32(c, 16, fmt);
        cfg_set_u32(c, 20, period);
        cfg_set_u32(c, 24, period * periods);
        cfg_set_u32(c, 28, period * periods);
    } else {
        /* 变体：前 0x14 字节属于其它字段，channels 在 0x14、rate 在 0x18 */
        cfg_set_u32(c, 0x14, ch);
        cfg_set_u32(c, 0x18, rate);
        cfg_set_u32(c, 0x1c, period);
        cfg_set_u32(c, 0x20, periods);
        cfg_set_u32(c, 0x24, fmt);
        cfg_set_u32(c, 0x28, period);
        cfg_set_u32(c, 0x2c, period * periods);
        cfg_set_u32(c, 0x30, period * periods);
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
    g_ta.get_error = (ta_get_err_fn)dlsym(g_ta.lib, "pcm_get_error");
    g_ta.params_get = (ta_params_get_fn)dlsym(g_ta.lib, "pcm_params_get");
    g_ta.params_free = (ta_params_free_fn)dlsym(g_ta.lib, "pcm_params_free");
    g_ta.params_min = (ta_params_mm_fn)dlsym(g_ta.lib, "pcm_params_get_min");
    g_ta.params_max = (ta_params_mm_fn)dlsym(g_ta.lib, "pcm_params_get_max");
    g_ta.params_fmt_test = (ta_params_fmt_fn)dlsym(g_ta.lib, "pcm_params_format_test");
    if (!g_ta.open || !g_ta.writei || !g_ta.close) {
        ao_log("[T1.6] tinyalsa 符号不全");
        dlclose(g_ta.lib);
        memset(&g_ta, 0, sizeof g_ta);
        return -1;
    }
    return 0;
}

static unsigned clamp_u32(unsigned v, unsigned lo, unsigned hi)
{
    if (lo > 0u && v < lo) return lo;
    if (hi > 0u && hi >= lo && v > hi) return hi;
    return v;
}

/* 尝试打开一块指定 (card, dev) 的 tinyalsa 播放设备（严禁使用 PCM_IN=0x10000000），
 * 结合 pcm_params_get 自动协商 period_size / period_count / channels / format。 */
static int ta_try_open_card(unsigned card, unsigned dev, unsigned req_ch, unsigned rate, int *hw_ch_out)
{
    char devnode[48];
    ta_cfg_bytes cfg;
    unsigned min_ps = 0u, max_ps = 0u, min_pc = 0u, max_pc = 0u;
    unsigned min_ch = 0u, max_ch = 0u, min_rt = 0u, max_rt = 0u;
    int fmt_s16 = 1, fmt_s32 = 0;

    snprintf(devnode, sizeof devnode, "/dev/snd/pcmC%uD%up", card, dev);
    if (access(devnode, R_OK | W_OK) != 0) return -1;

    if (g_ta.params_get && g_ta.params_free && g_ta.params_min && g_ta.params_max) {
        ta_pcm_params *pm = g_ta.params_get(card, dev, 0u /* PCM_OUT */);
        if (pm) {
            min_rt = g_ta.params_min(pm, TA_PARAM_RATE);
            max_rt = g_ta.params_max(pm, TA_PARAM_RATE);
            min_ch = g_ta.params_min(pm, TA_PARAM_CHANNELS);
            max_ch = g_ta.params_max(pm, TA_PARAM_CHANNELS);
            min_ps = g_ta.params_min(pm, TA_PARAM_PERIOD_SIZE);
            max_ps = g_ta.params_max(pm, TA_PARAM_PERIOD_SIZE);
            min_pc = g_ta.params_min(pm, TA_PARAM_PERIODS);
            max_pc = g_ta.params_max(pm, TA_PARAM_PERIODS);
            if (g_ta.params_fmt_test) {
                fmt_s16 = g_ta.params_fmt_test(pm, TA_FMT_S16_LE) ? 1 : 0;
                fmt_s32 = g_ta.params_fmt_test(pm, TA_FMT_S32_LE) ? 1 : 0;
            }
            g_ta.params_free(pm);
            if (min_rt > 0u && max_rt >= min_rt && (rate < min_rt || rate > max_rt)) {
                return -1;
            }
        }
    }

    unsigned ch_list[2];
    int nch = 0;
    unsigned pref_ch = (req_ch == 1u) ? 1u : 2u;
    if (min_ch == 0u || max_ch == 0u || (pref_ch >= min_ch && pref_ch <= max_ch)) {
        ch_list[nch++] = pref_ch;
    }
    unsigned alt_ch = (pref_ch == 2u) ? 1u : 2u;
    if (min_ch == 0u || max_ch == 0u || (alt_ch >= min_ch && alt_ch <= max_ch)) {
        if (card >= 1u || nch == 0) ch_list[nch++] = alt_ch;
    }
    if (nch == 0) ch_list[nch++] = pref_ch;

    unsigned fmt_list[2];
    int nfmt = 0;
    if (fmt_s16) fmt_list[nfmt++] = TA_FMT_S16_LE;
    if (fmt_s32 && (!fmt_s16 || card >= 1u)) fmt_list[nfmt++] = TA_FMT_S32_LE;
    if (nfmt == 0) fmt_list[nfmt++] = TA_FMT_S16_LE;

    static const unsigned k_base_ps[5] = { 1024u, 512u, 480u, 960u, 256u };
    static const unsigned k_base_pc[3] = { 4u, 2u, 8u };

    unsigned ps_list[6];
    int nps = 0;
    for (int i = 0; i < 5; i++) {
        unsigned v = clamp_u32(k_base_ps[i], min_ps, max_ps);
        int dup = 0;
        for (int j = 0; j < nps; j++) if (ps_list[j] == v) { dup = 1; break; }
        if (!dup && v > 0u) ps_list[nps++] = v;
    }
    if (nps == 0) ps_list[nps++] = 1024u;

    unsigned pc_list[4];
    int npc = 0;
    for (int i = 0; i < 3; i++) {
        unsigned v = clamp_u32(k_base_pc[i], min_pc, max_pc);
        int dup = 0;
        for (int j = 0; j < npc; j++) if (pc_list[j] == v) { dup = 1; break; }
        if (!dup && v > 0u) pc_list[npc++] = v;
    }
    if (npc == 0) pc_list[npc++] = 4u;

    const char *last_err = NULL;
    for (int fi = 0; fi < nfmt; fi++) {
        for (int ci = 0; ci < nch; ci++) {
            for (int pci = 0; pci < npc; pci++) {
                for (int psi = 0; psi < nps; psi++) {
                    for (int li = 0; li < 2; li++) {
                        ta_pcm *p;
                        cfg_fill(&cfg, li, ch_list[ci], rate, ps_list[psi], pc_list[pci], fmt_list[fi]);
                        p = g_ta.open(card, dev, 0u /* PCM_OUT */, &cfg);
                        if (!p) continue;
                        if (g_ta.is_ready && !g_ta.is_ready(p)) {
                            if (g_ta.get_error) last_err = g_ta.get_error(p);
                            g_ta.close(p);
                            continue;
                        }
                        if (g_ta.get_rate && g_ta.get_channels) {
                            unsigned r = g_ta.get_rate(p);
                            unsigned c = g_ta.get_channels(p);
                            if (r != rate || c != ch_list[ci]) {
                                ao_log("[T1.6] card%u dev%u layout%d 打开但读回 rate=%u ch=%u(期望 %u/%u)，跳过",
                                       card, dev, li, r, c, rate, ch_list[ci]);
                                g_ta.close(p);
                                continue;
                            }
                        }
                        g_ta_pcm = p;
                        g_ta_layout = li;
                        g_ta_flags = 0u;
                        g_ta_hw_channels = (int)ch_list[ci];
                        g_ta_hw_fmt = (int)fmt_list[fi];
                        if (hw_ch_out) *hw_ch_out = g_ta_hw_channels;
                        ao_log("[T1.6] tinyalsa 打开成功 card=%u dev=%u layout=%d fmt=%u ps=%u pc=%u %uHz/%uch",
                               card, dev, li, fmt_list[fi], ps_list[psi], pc_list[pci], rate, ch_list[ci]);
                        return 0;
                    }
                }
            }
        }
    }
    if (last_err && last_err[0]) {
        ao_log("[T1.6] tinyalsa card=%u dev=%u %uHz 打开失败: %s", card, dev, rate, last_err);
    }
    return -1;
}

/* 尝试在指定 (card, dev) 上协商采样率打开 tinyalsa（USB 声卡优先 48000 Hz，兼容仅 48kHz 的 Type-C DAC） */
static int ta_try_open_card_negotiate(unsigned card, unsigned dev, unsigned ch, unsigned pref_rate, int *actual_rate_out)
{
    unsigned rates[4];
    int nr = 0, i;
    if (card >= 1u) {
        rates[nr++] = 48000u;
        if (pref_rate > 0u && pref_rate != 48000u) rates[nr++] = pref_rate;
        if (pref_rate != 44100u) rates[nr++] = 44100u;
    } else {
        rates[nr++] = pref_rate > 0u ? pref_rate : 44100u;
        if (rates[0] != 48000u) rates[nr++] = 48000u;
        if (rates[0] != 44100u) rates[nr++] = 44100u;
    }

    /* 若硬件仅支持非常规采样率（如 32k/96k），通过 pcm_params_get 补充候选 */
    if (g_ta.params_get && g_ta.params_free && g_ta.params_min && g_ta.params_max) {
        ta_pcm_params *pm = g_ta.params_get(card, dev, 0u);
        if (pm) {
            unsigned lo = g_ta.params_min(pm, TA_PARAM_RATE);
            unsigned hi = g_ta.params_max(pm, TA_PARAM_RATE);
            g_ta.params_free(pm);
            if (lo > 0u && hi >= lo && nr < 4) {
                unsigned clamped = clamp_u32(48000u, lo, hi);
                int dup = 0;
                for (i = 0; i < nr; i++) if (rates[i] == clamped) { dup = 1; break; }
                if (!dup) rates[nr++] = clamped;
            }
        }
    }

    for (i = 0; i < nr; i++) {
        if (ta_try_open_card(card, dev, ch, rates[i], NULL) == 0) {
            if (actual_rate_out) *actual_rate_out = (int)rates[i];
            return 0;
        }
    }
    return -1;
}

/* 依次探测内置扬声器声卡（card0 优先，兼容 Y09/A6P/A7P） */
static int ta_try_open_speaker(unsigned ch, unsigned rate, int *actual_rate_out)
{
    static const unsigned k_cards[4][2] = { { 0u, 0u }, { 1u, 0u }, { 2u, 0u }, { 0u, 1u } };
    unsigned i;
    for (i = 0; i < sizeof k_cards / sizeof k_cards[0]; i++) {
        if (ta_try_open_card_negotiate(k_cards[i][0], k_cards[i][1], ch, rate, actual_rate_out) == 0) return 0;
    }
    return -1;
}

/* 在指定声卡上查找首个可写播放节点 pcmC<c>D<0..3>p */
static int usb_find_playback_dev_on_card(int card)
{
    for (int d = 0; d <= 3; d++) {
        char devnode[48];
        snprintf(devnode, sizeof devnode, "/dev/snd/pcmC%dD%dp", card, d);
        if (access(devnode, R_OK | W_OK) == 0) return d;
    }
    return -1;
}

/* 动态探测已插入的 Type-C 数字耳机（USB Audio 声卡，支持多卡与 D0p..D3p 节点；
 * 热路径优化：
 * 1) 当前已走 USB 耳机时，仅对活跃节点做单次 access() 实时监测拔出，零 fopen 抖动；
 * 2) 非 USB 态按 1000ms 节流探测，避免每 200ms 在音频热路径持锁扫描 /proc/asound/cards。 */
static int usb_audio_find_card_dev(int force, int *dev_out)
{
    static long long s_last_ms = 0;
    static int s_cached_card = -1;
    static int s_cached_dev = 0;
    long long now = mono_ms_now();
    int active_route = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);

    if (!force && active_route == AO_ROUTE_WIRED_USB && g_active_usb_card >= 1) {
        if (s_last_ms && now - s_last_ms < 200) {
            if (dev_out) *dev_out = g_active_usb_dev;
            return g_active_usb_card;
        }
        s_last_ms = now;
        char devnode[48];
        snprintf(devnode, sizeof devnode, "/dev/snd/pcmC%dD%dp", g_active_usb_card, g_active_usb_dev);
        if (access(devnode, F_OK) == 0) {
            s_cached_card = g_active_usb_card;
            s_cached_dev = g_active_usb_dev;
            if (dev_out) *dev_out = g_active_usb_dev;
            return g_active_usb_card;
        }
        /* 活跃 USB 节点消失：立即穿透到全量扫描并触发断连检测 */
    } else if (!force && s_last_ms && now - s_last_ms < 1000) {
        if (dev_out) *dev_out = s_cached_dev;
        return s_cached_card;
    }
    s_last_ms = now;

    int found = -1;
    int found_dev = 0;
    unsigned int proc_mask = 0u;
    FILE *f = fopen("/proc/asound/cards", "rb");
    if (f) {
        char buf[1024];
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[n] = '\0';
        proc_mask = ao_parse_usb_cards_mask_from_proc(buf);
    }

    int allow_non_internal = !has_bt_alsa_stack();
    for (int c = 1; c <= 7; c++) {
        int is_usb = (proc_mask & (1u << (unsigned)c)) ? 1 : 0;
        if (!is_usb) {
            char usbid[48];
            snprintf(usbid, sizeof usbid, "/proc/asound/card%d/usbid", c);
            if (access(usbid, R_OK) == 0) is_usb = 1;
        }
        if (!is_usb) {
            /* RV1106（A6 Pro / A7）内核关闭了 CONFIG_SND_PROC_FS，/proc/asound 不存在，
             * 改走 /sys/class/sound/card<c>（与官方 libydhal_audio.so.2.0 一致） */
            char syscard[64];
            snprintf(syscard, sizeof syscard, "/sys/class/sound/card%d", c);
            if (access(syscard, F_OK) == 0) {
                char linkbuf[256];
                ssize_t nlink = readlink(syscard, linkbuf, sizeof(linkbuf) - 1u);
                if (nlink > 0) linkbuf[nlink] = '\0';
                else linkbuf[0] = '\0';
                if (ao_is_sysfs_usb_sound_link(linkbuf, allow_non_internal)) {
                    is_usb = 1;
                }
            }
        }
        if (!is_usb) continue;
        int d = usb_find_playback_dev_on_card(c);
        if (d >= 0) {
            found = c;
            found_dev = d;
            break;
        }
    }

    if (found < 0) {
        g_failed_usb_card = -1;
        g_failed_usb_until_ms = 0;
        g_usb_fail_streak = 0;
        if (!g_analog_hint_logged && !has_bt_alsa_stack() &&
            access("/dev/input/by-path/Typec_Headphone", F_OK) == 0) {
            g_analog_hint_logged = 1;
            ao_log("[T1.6][usb] 检测到 Typec_Headphone 但无 USB 声卡：A6 Pro 仅支持内置 DAC 的 Type-C 数字耳机");
        }
    } else if (found != g_failed_usb_card) {
        g_failed_usb_card = -1;
        g_failed_usb_until_ms = 0;
        g_usb_fail_streak = 0;
    }

    if (found != s_cached_card || (found >= 1 && found_dev != s_cached_dev)) {
        ao_log("[T1.6][usb] Type-C 数字耳机声卡变更 %d:%d -> %d:%d",
               s_cached_card, s_cached_dev, found, found_dev);
        s_cached_card = found;
        s_cached_dev = found_dev;
    }
    if (dev_out) *dev_out = found_dev;
    return found;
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

/* ---------------- 宿主后端（B 路，用户定案 ①）：YAudioModule::writePcm ----------------
 * 依据逆向语料库（miniapp_yd_reverse）里 softvideo 的真实用法：
 *   ctor -> init -> setRate(44100) -> setChannels(2) -> open -> writePcm(data,bytes) -> quickClose/uninit/dtor
 * 全部方法是**基本类型参数**（无 std::string），因此从 C 侧通过 dlsym 调用是可行的；
 * 对象按 512 字节留白分配（writePcm 内部用 this+0xB8 的 pimpl，故实际对象 ≥188 字节）。
 * 好处（相对 tinyalsa 直出）：走宿主 HAL，**继承系统音量与耳机路由**（C-32 的 B 路属性）。
 */
#define SYM_CTOR      "_ZN7YDALAPI12YAudioModuleC1Ev"
#define SYM_DTOR      "_ZN7YDALAPI12YAudioModuleD1Ev"
#define SYM_INIT      "_ZN7YDALAPI12YAudioModule4initEv"
#define SYM_OPEN      "_ZN7YDALAPI12YAudioModule4openEv"
#define SYM_SETRATE   "_ZN7YDALAPI12YAudioModule7setRateEi"
#define SYM_SETCH     "_ZN7YDALAPI12YAudioModule11setChannelsEi"
#define SYM_ISOPEN    "_ZN7YDALAPI12YAudioModule7is_openEv"
#define SYM_WRITEPCM  "_ZN7YDALAPI12YAudioModule8writePcmEPKhj"
#define SYM_QUICKCLOSE "_ZN7YDALAPI12YAudioModule10quickCloseEv"
#define SYM_UNINIT    "_ZN7YDALAPI12YAudioModule6uninitEv"

typedef void (*h_ctor_fn)(void *self);
typedef void (*h_void_fn)(void *self);
typedef int  (*h_int_fn)(void *self);
typedef int  (*h_int_arg_fn)(void *self, int v);
typedef int  (*h_write_fn)(void *self, const unsigned char *data, unsigned int bytes);

static struct {
    void *lib;
    h_ctor_fn ctor;
    h_void_fn dtor;
    h_void_fn init;
    h_void_fn open;
    h_int_arg_fn set_rate;
    h_int_arg_fn set_channels;
    h_int_fn is_open;
    h_write_fn write_pcm;
    h_void_fn quick_close;
    h_void_fn uninit;
} g_host;

static unsigned char g_host_obj[1024] __attribute__((aligned(8)));
static int g_host_ready;
static int g_host_fail_streak;
static int g_manual_vol_pct = -1;
static int g_sys_vol_at_manual = -1;

/* 宿主音量单例（YDALAPI::YVolumeModule::Instance()->setVolume(int)）：
 * 与系统下拉音量条完全同一条 C++ 通路，可同步更新扬声器/有线耳机/蓝牙音量与 vctl shm。 */
#define SYM_YVOL_INST "_ZN7YDALAPI13YVolumeModule8InstanceEv"
#define SYM_YVOL_SET  "_ZN7YDALAPI13YVolumeModule9setVolumeEi"

typedef void *(*yvol_inst_fn)(void);
typedef void  (*yvol_set_fn)(void *self, int vol);

static struct {
    int probed;
    void *lib;
    yvol_inst_fn instance;
    yvol_set_fn set_vol;
} g_yvol;

/* 宿主蓝牙连接查询单例（YDALAPI::YBluetoothModule::Instance()->isConnected()）：
 * 固件反汇编证实 isConnected() 为纯 4 指令无锁 bool 读取，仅在带蓝牙栈机型（A7/Y09/A7P）加载，
 * 用于：(1) 蓝牙态启用大块聚合/高余量平滑缓冲；(2) 蓝牙断开瞬间拦截外放并自动暂停。 */
#define SYM_YBT_INST "_ZN7YDALAPI16YBluetoothModule8InstanceEv"
#define SYM_YBT_CONN "_ZN7YDALAPI16YBluetoothModule11isConnectedEv"

typedef void *(*ybt_inst_fn)(void);
typedef int   (*ybt_conn_fn)(void *self);

static struct {
    int probed;
    void *lib;
    ybt_inst_fn instance;
    ybt_conn_fn is_connected;
    void *obj;
    int last_state;
} g_ybt;

static void *host_sym(const char *name);

static int ybt_load_locked(void)
{
    static const char *libs[] = {
        "libyddal_business_core.so",
        "/oem/YoudaoDictPen/output/libs/libyddal_business_core.so"
    };
    unsigned i;

    if (!has_bt_alsa_stack()) return -1;
    if (g_ybt.probed) return (g_ybt.instance && g_ybt.is_connected) ? 0 : -1;
    g_ybt.probed = 1;

    g_ybt.instance = (ybt_inst_fn)host_sym(SYM_YBT_INST);
    g_ybt.is_connected = (ybt_conn_fn)host_sym(SYM_YBT_CONN);
    if (g_ybt.instance && g_ybt.is_connected) {
        ao_log("[T1.6][bt] YBluetoothModule::isConnected 就绪(RTLD_DEFAULT)");
        return 0;
    }

    for (i = 0; i < sizeof libs / sizeof libs[0]; i++) {
        void *h = dlopen(libs[i], RTLD_NOW);
        if (!h) continue;
        ybt_inst_fn ins = (ybt_inst_fn)dlsym(h, SYM_YBT_INST);
        ybt_conn_fn conn = (ybt_conn_fn)dlsym(h, SYM_YBT_CONN);
        if (ins && conn) {
            g_ybt.lib = h;
            g_ybt.instance = ins;
            g_ybt.is_connected = conn;
            ao_log("[T1.6][bt] YBluetoothModule::isConnected 就绪(%s)", libs[i]);
            return 0;
        }
        dlclose(h);
    }
    return -1;
}

static int ybt_is_connected(int force)
{
    ybt_conn_fn conn = NULL;
    void *obj = NULL;
    int res = 0;
    (void)force;

    if (!has_bt_alsa_stack()) return 0;

    pthread_mutex_lock(&g_bt_mu);
    if (!g_ybt.probed) {
        (void)ybt_load_locked();
    }
    if (g_ybt.instance && g_ybt.is_connected) {
        if (!g_ybt.obj) {
            g_ybt.obj = g_ybt.instance();
        }
        obj = g_ybt.obj;
        conn = g_ybt.is_connected;
    }
    pthread_mutex_unlock(&g_bt_mu);

    /* 固件反汇编证实 YBluetoothModulePrivate::isConnected() 为纯 4 指令无锁字段读取，零延迟直查 */
    if (obj && conn) {
        res = conn(obj) ? 1 : 0;
        if (res != g_ybt.last_state) {
            ao_log("[T1.6][bt] 蓝牙连接状态变更 %d -> %d", g_ybt.last_state, res);
            g_ybt.last_state = res;
        }
    }
    return res;
}

/* 动态加载 libdbus-1.so.3（不增加 ELF DT_NEEDED）查询 BlueALSA A2DP 实际协商采样率（典型 48000 Hz）。
 * 仅在具备蓝牙栈的机型（A7/Y09/A7p）调用，A6 Pro 绝不触碰。失败返回 0（由上层回退 48000）。 */
typedef int  (*db_threads_init_fn)(void);
typedef void (*db_err_init_fn)(void *err);
typedef void (*db_err_free_fn)(void *err);
typedef void *(*db_bus_get_fn)(int type, void *err);
typedef void (*db_conn_close_fn)(void *conn);
typedef void (*db_conn_unref_fn)(void *conn);
typedef void *(*db_msg_call_fn)(const char *dest, const char *path, const char *iface, const char *method);
typedef void *(*db_send_blk_fn)(void *conn, void *msg, int timeout_ms, void *err);
typedef void (*db_msg_unref_fn)(void *msg);
typedef int  (*db_iter_init_fn)(void *msg, void *iter);
typedef int  (*db_iter_type_fn)(void *iter);
typedef void (*db_iter_rec_fn)(void *iter, void *sub);
typedef void (*db_iter_basic_fn)(void *iter, void *val);
typedef int  (*db_iter_next_fn)(void *iter);

static struct {
    int probed;
    void *lib;
    db_threads_init_fn threads_init;
    db_err_init_fn err_init;
    db_err_free_fn err_free;
    db_bus_get_fn bus_get;
    db_bus_get_fn bus_get_priv;
    db_conn_close_fn conn_close;
    db_conn_unref_fn conn_unref;
    db_msg_call_fn msg_call;
    db_send_blk_fn send_blk;
    db_msg_unref_fn msg_unref;
    db_iter_init_fn iter_init;
    db_iter_type_fn iter_type;
    db_iter_rec_fn iter_rec;
    db_iter_basic_fn iter_basic;
    db_iter_next_fn iter_next;
} g_dbus;

static int dbus_load_once(void)
{
    if (!has_bt_alsa_stack()) return -1;
    if (g_dbus.probed) return g_dbus.lib ? 0 : -1;
    g_dbus.probed = 1;
    void *h = dlopen("libdbus-1.so.3", RTLD_LAZY);
    if (!h) h = dlopen("libdbus-1.so", RTLD_LAZY);
    if (!h) return -1;
    g_dbus.threads_init = (db_threads_init_fn)dlsym(h, "dbus_threads_init_default");
    g_dbus.err_init     = (db_err_init_fn)dlsym(h, "dbus_error_init");
    g_dbus.err_free     = (db_err_free_fn)dlsym(h, "dbus_error_free");
    g_dbus.bus_get      = (db_bus_get_fn)dlsym(h, "dbus_bus_get");
    g_dbus.bus_get_priv = (db_bus_get_fn)dlsym(h, "dbus_bus_get_private");
    g_dbus.conn_close   = (db_conn_close_fn)dlsym(h, "dbus_connection_close");
    g_dbus.conn_unref   = (db_conn_unref_fn)dlsym(h, "dbus_connection_unref");
    g_dbus.msg_call     = (db_msg_call_fn)dlsym(h, "dbus_message_new_method_call");
    g_dbus.send_blk     = (db_send_blk_fn)dlsym(h, "dbus_connection_send_with_reply_and_block");
    g_dbus.msg_unref    = (db_msg_unref_fn)dlsym(h, "dbus_message_unref");
    g_dbus.iter_init    = (db_iter_init_fn)dlsym(h, "dbus_message_iter_init");
    g_dbus.iter_type    = (db_iter_type_fn)dlsym(h, "dbus_message_iter_get_arg_type");
    g_dbus.iter_rec     = (db_iter_rec_fn)dlsym(h, "dbus_message_iter_recurse");
    g_dbus.iter_basic   = (db_iter_basic_fn)dlsym(h, "dbus_message_iter_get_basic");
    g_dbus.iter_next    = (db_iter_next_fn)dlsym(h, "dbus_message_iter_next");
    if (!g_dbus.err_init || !g_dbus.err_free || (!g_dbus.bus_get_priv && !g_dbus.bus_get) ||
        !g_dbus.conn_unref || !g_dbus.msg_call || !g_dbus.send_blk || !g_dbus.msg_unref ||
        !g_dbus.iter_init || !g_dbus.iter_type || !g_dbus.iter_rec || !g_dbus.iter_basic ||
        !g_dbus.iter_next) {
        dlclose(h);
        memset(&g_dbus, 0, sizeof g_dbus);
        g_dbus.probed = 1;
        return -1;
    }
    if (g_dbus.threads_init) g_dbus.threads_init();
    g_dbus.lib = h;
    return 0;
}

/* 返回值：>0 为实际协商的 A2DP Sink 采样率；0 表示 BlueALSA 在线但尚无可用 A2DP Sink PCM；-1 表示 D-Bus 不可用。 */
static int bluealsa_query_a2dp_rate(void)
{
    int use_priv = 0;
    if (!has_bt_alsa_stack()) return -1;
    if (dbus_load_once() != 0) return -1;

    unsigned char err[64] __attribute__((aligned(8)));
    memset(err, 0, sizeof err);
    g_dbus.err_init(err);

    void *conn = NULL;
    if (g_dbus.bus_get_priv && g_dbus.conn_close) {
        conn = g_dbus.bus_get_priv(1 /* DBUS_BUS_SYSTEM */, err);
        use_priv = 1;
    } else if (g_dbus.bus_get) {
        conn = g_dbus.bus_get(1 /* DBUS_BUS_SYSTEM */, err);
    }
    if (!conn) {
        g_dbus.err_free(err);
        return -1;
    }

    void *msg = g_dbus.msg_call("org.bluealsa", "/org/bluealsa",
                                "org.bluealsa.Manager1", "GetPCMs");
    if (!msg) {
        if (use_priv) g_dbus.conn_close(conn);
        g_dbus.conn_unref(conn);
        g_dbus.err_free(err);
        return -1;
    }

    void *reply = g_dbus.send_blk(conn, msg, 300, err);
    g_dbus.msg_unref(msg);
    if (!reply) {
        if (use_priv) g_dbus.conn_close(conn);
        g_dbus.conn_unref(conn);
        g_dbus.err_free(err);
        return -1;
    }

    int best_rate = 0;
    unsigned char root_it[128] __attribute__((aligned(8)));
    if (g_dbus.iter_init(reply, root_it) && g_dbus.iter_type(root_it) == 'a') {
        unsigned char arr_it[128] __attribute__((aligned(8)));
        g_dbus.iter_rec(root_it, arr_it);
        while (g_dbus.iter_type(arr_it) == 'e') {
            unsigned char entry_it[128] __attribute__((aligned(8)));
            g_dbus.iter_rec(arr_it, entry_it);

            const char *obj_path = NULL;
            if (g_dbus.iter_type(entry_it) == 'o' || g_dbus.iter_type(entry_it) == 's') {
                g_dbus.iter_basic(entry_it, &obj_path);
            }
            if (g_dbus.iter_next(entry_it) && g_dbus.iter_type(entry_it) == 'a') {
                unsigned char props_it[128] __attribute__((aligned(8)));
                int is_a2dp = (obj_path && (strstr(obj_path, "a2dp") || strstr(obj_path, "A2DP"))) ? 1 : 0;
                int is_sink = (obj_path && strstr(obj_path, "sink")) ? 1 : 0;
                int is_source_mode = 0;
                uint32_t sampling = 0u;

                g_dbus.iter_rec(entry_it, props_it);
                while (g_dbus.iter_type(props_it) == 'e') {
                    unsigned char kv_it[128] __attribute__((aligned(8)));
                    const char *key = NULL;
                    g_dbus.iter_rec(props_it, kv_it);
                    if (g_dbus.iter_type(kv_it) == 's') {
                        g_dbus.iter_basic(kv_it, &key);
                    }
                    if (key && g_dbus.iter_next(kv_it) && g_dbus.iter_type(kv_it) == 'v') {
                        unsigned char val_it[128] __attribute__((aligned(8)));
                        g_dbus.iter_rec(kv_it, val_it);
                        int vt = g_dbus.iter_type(val_it);
                        if (strcmp(key, "Sampling") == 0) {
                            if (vt == 'u') {
                                g_dbus.iter_basic(val_it, &sampling);
                            } else if (vt == 'i') {
                                int32_t sv = 0;
                                g_dbus.iter_basic(val_it, &sv);
                                if (sv > 0) sampling = (uint32_t)sv;
                            }
                        } else if (strcmp(key, "Transport") == 0 && vt == 's') {
                            const char *tr = NULL;
                            g_dbus.iter_basic(val_it, &tr);
                            if (tr && (strstr(tr, "A2DP") || strstr(tr, "a2dp"))) is_a2dp = 1;
                        } else if (strcmp(key, "Mode") == 0 && vt == 's') {
                            const char *md = NULL;
                            g_dbus.iter_basic(val_it, &md);
                            if (md && strcmp(md, "sink") == 0) is_sink = 1;
                            else if (md && strcmp(md, "source") == 0) is_source_mode = 1;
                        }
                    }
                    g_dbus.iter_next(props_it);
                }

                if (is_a2dp && !is_source_mode && sampling >= 8000u && sampling <= 96000u) {
                    best_rate = (int)sampling;
                    if (is_sink) break;
                }
            }
            g_dbus.iter_next(arr_it);
        }
    }

    g_dbus.msg_unref(reply);
    if (use_priv) g_dbus.conn_close(conn);
    g_dbus.conn_unref(conn);
    g_dbus.err_free(err);
    ao_log("[T1.6][bt] BlueALSA D-Bus A2DP Sampling=%d", best_rate);
    return best_rate;
}

static int detect_current_route(int force_bt, int force_usb, int *usb_card_out, int *usb_dev_out)
{
    if (usb_card_out) *usb_card_out = -1;
    if (usb_dev_out) *usb_dev_out = 0;
    if (ybt_is_connected(force_bt)) return AO_ROUTE_BT;
    {
        int ud = 0;
        int uc = usb_audio_find_card_dev(force_usb, &ud);
        if (uc >= 1) {
            if (uc == g_failed_usb_card && g_failed_usb_until_ms > 0 && mono_ms_now() < g_failed_usb_until_ms) {
                return AO_ROUTE_SPK;
            }
            if (uc == g_failed_usb_card && g_failed_usb_until_ms > 0 && mono_ms_now() >= g_failed_usb_until_ms) {
                g_failed_usb_card = -1;
                g_failed_usb_until_ms = 0;
                g_usb_fail_streak = 0;
            }
            if (usb_card_out) *usb_card_out = uc;
            if (usb_dev_out) *usb_dev_out = ud;
            return AO_ROUTE_WIRED_USB;
        }
    }
    return AO_ROUTE_SPK;
}

static int yvol_load_locked(void)
{
    static const char *libs[] = {
        "libyddal_business_core.so",
        "/oem/YoudaoDictPen/output/libs/libyddal_business_core.so",
        "libyddal_business.so",
        "/oem/YoudaoDictPen/output/libs/libyddal_business.so"
    };
    unsigned i;

    /* A6P 无蓝牙且业务库为 681KB 精简分支，禁止跨 ABI 调 C++ 单例，音量由 vctl + tinyalsa 负责 */
    if (!has_bt_alsa_stack()) return -1;
    if (g_yvol.probed) return (g_yvol.instance && g_yvol.set_vol) ? 0 : -1;
    g_yvol.probed = 1;

    g_yvol.instance = (yvol_inst_fn)host_sym(SYM_YVOL_INST);
    g_yvol.set_vol = (yvol_set_fn)host_sym(SYM_YVOL_SET);
    if (g_yvol.instance && g_yvol.set_vol) {
        ao_log("[T1.6][vol] YVolumeModule 符号就绪(RTLD_DEFAULT)");
        return 0;
    }

    for (i = 0; i < sizeof libs / sizeof libs[0]; i++) {
        void *h = dlopen(libs[i], RTLD_NOW);
        if (!h) continue;
        yvol_inst_fn ins = (yvol_inst_fn)dlsym(h, SYM_YVOL_INST);
        yvol_set_fn sv = (yvol_set_fn)dlsym(h, SYM_YVOL_SET);
        if (ins && sv) {
            g_yvol.lib = h;
            g_yvol.instance = ins;
            g_yvol.set_vol = sv;
            ao_log("[T1.6][vol] YVolumeModule 符号就绪(%s)", libs[i]);
            return 0;
        }
        dlclose(h);
    }
    ao_log("[T1.6][vol] YVolumeModule 不可用，手势音量仅走软件增益");
    return -1;
}

static int yvol_is_available(void)
{
    int ok;
    pthread_mutex_lock(&g_vol_mu);
    ok = (yvol_load_locked() == 0) ? 1 : 0;
    pthread_mutex_unlock(&g_vol_mu);
    return ok;
}

static int yvol_set_system(int pct)
{
    yvol_inst_fn ins = NULL;
    yvol_set_fn sv = NULL;

    pthread_mutex_lock(&g_vol_mu);
    if (yvol_load_locked() == 0) {
        ins = g_yvol.instance;
        sv = g_yvol.set_vol;
    }
    pthread_mutex_unlock(&g_vol_mu);

    if (!ins || !sv) return -1;
    void *obj = ins();
    if (!obj) return -1;
    sv(obj, pct);
    return 0;
}

static void *host_sym(const char *name)
{
    void *h = dlopen(NULL, RTLD_NOW);
    void *p = h ? dlsym(h, name) : NULL;
    if (h) dlclose(h);
    return p;
}

static int host_load(void)
{
    static const char *libs[] = {
        "libyddal_business.so",
        "libyddal_business.so.0",
        "/usr/lib/libyddal_business.so",
        "/oem/YoudaoDictPen/output/libs/libyddal_business.so"
    };
    unsigned i;

    if (g_host.lib) return 0;

    /* 优先从已加载的全局符号表取（宿主进程本身已加载该库） */
    g_host.ctor = (h_ctor_fn)host_sym(SYM_CTOR);
    if (g_host.ctor) {
        g_host.lib = (void *)1;   /* 标记：符号来自 RTLD_DEFAULT */
    } else {
        for (i = 0; i < sizeof libs / sizeof libs[0]; i++) {
            g_host.lib = dlopen(libs[i], RTLD_NOW);
            if (g_host.lib) break;
        }
        if (!g_host.lib) {
            ao_log("[T1.6][host] 找不到 libyddal_business（YAudioModule）");
            return -1;
        }
        g_host.ctor = (h_ctor_fn)dlsym(g_host.lib, SYM_CTOR);
    }
    if (!g_host.ctor) {
        ao_log("[T1.6][host] dlsym ctor 失败");
        return -1;
    }

    g_host.dtor = (h_void_fn)(g_host.lib == (void *)1 ? host_sym(SYM_DTOR) : dlsym(g_host.lib, SYM_DTOR));
    g_host.init = (h_void_fn)(g_host.lib == (void *)1 ? host_sym(SYM_INIT) : dlsym(g_host.lib, SYM_INIT));
    g_host.open = (h_void_fn)(g_host.lib == (void *)1 ? host_sym(SYM_OPEN) : dlsym(g_host.lib, SYM_OPEN));
    g_host.set_rate = (h_int_arg_fn)(g_host.lib == (void *)1 ? host_sym(SYM_SETRATE) : dlsym(g_host.lib, SYM_SETRATE));
    g_host.set_channels = (h_int_arg_fn)(g_host.lib == (void *)1 ? host_sym(SYM_SETCH) : dlsym(g_host.lib, SYM_SETCH));
    g_host.is_open = (h_int_fn)(g_host.lib == (void *)1 ? host_sym(SYM_ISOPEN) : dlsym(g_host.lib, SYM_ISOPEN));
    g_host.write_pcm = (h_write_fn)(g_host.lib == (void *)1 ? host_sym(SYM_WRITEPCM) : dlsym(g_host.lib, SYM_WRITEPCM));
    g_host.quick_close = (h_void_fn)(g_host.lib == (void *)1 ? host_sym(SYM_QUICKCLOSE) : dlsym(g_host.lib, SYM_QUICKCLOSE));
    g_host.uninit = (h_void_fn)(g_host.lib == (void *)1 ? host_sym(SYM_UNINIT) : dlsym(g_host.lib, SYM_UNINIT));

    if (!g_host.write_pcm) {
        ao_log("[T1.6][host] dlsym writePcm 失败");
        return -1;
    }
    ao_log("[T1.6][host] YAudioModule 符号就绪（ctor/init/open/setRate/setChannels/writePcm%s%s）",
           g_host.quick_close ? "/quickClose" : "", g_host.uninit ? "/uninit" : "");
    return 0;
}

static int host_open(int rate, int channels)
{
    if (g_host_ready) return 0;
    if (host_load() != 0) return -1;

    memset(g_host_obj, 0, sizeof g_host_obj);
    g_host.ctor(g_host_obj);
    if (g_host.init) g_host.init(g_host_obj);
    if (g_host.set_rate) g_host.set_rate(g_host_obj, rate);
    if (g_host.set_channels) g_host.set_channels(g_host_obj, channels);
    if (g_host.open) g_host.open(g_host_obj);

    {
        int isopen = (g_host.is_open && g_host.is_open(g_host_obj)) ? 1 : 0;
        ao_log("[T1.6][host] open 完成 %dHz/%dch is_open=%d", rate, channels, isopen);
        if (g_host.is_open && !isopen) {
            if (g_host.quick_close) g_host.quick_close(g_host_obj);
            if (g_host.uninit) g_host.uninit(g_host_obj);
            if (g_host.dtor) g_host.dtor(g_host_obj);
            g_host_ready = 0;
            g_host_fail_streak = 0;
            return -2;
        }
    }
    g_host_fail_streak = 0;
    g_host_ready = 1;
    return 0;
}

static void host_close(void)
{
    if (!g_host_ready) return;
    if (g_host.quick_close) g_host.quick_close(g_host_obj);
    if (g_host.uninit) g_host.uninit(g_host_obj);
    if (g_host.dtor) g_host.dtor(g_host_obj);
    g_host_ready = 0;
    g_host_fail_streak = 0;
    ao_log("[T1.6][host] 已关闭 YAudioModule");
}

static int host_write(const int16_t *pcm, int frames)
{
    int rc;

    if (!g_host_ready) return -1;
    rc = g_host.write_pcm(g_host_obj, (const unsigned char *)pcm, (unsigned int)(frames * g_channels * (int)sizeof(int16_t)));
    if (rc < 0) {
        int still_open = (g_host.is_open && g_host.is_open(g_host_obj)) ? 1 : 0;
        ao_log("[T1.6][host] writePcm 失败 rc=%d is_open=%d", rc, still_open);
        g_host_fail_streak++;
        /* 反汇编证实 YAudioModulePrivate::writePcmData 遇错会立即内部 close(true)，
         * 此时必须同步关闭上层句柄以便下一帧即时重建，不再白等 3 次失败。 */
        if (!still_open || g_host_fail_streak >= 3) {
            host_close();
        }
        return -2;
    }
    g_host_fail_streak = 0;
    return frames;
}

/* 依次尝试多设备名打开 alsa-lib */
static int alsa_try_open(int rate, int channels)
{
    static const char *names[] = { "default", "speaker", "plughw:0,0", "plughw:1,0", "hw:0,0", "hw:1,0" };
    unsigned i;
    if (alsa_load() != 0) return -1;
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        snd_pcm_t *p = NULL;
        int rc = g_alsa.open(&p, names[i], 0, 0);
        if (rc != 0 || !p) continue;
        rc = g_alsa.params(p, 2 /*S16_LE*/, 3 /*RW_INTERLEAVED*/,
                           (unsigned)channels, (unsigned)rate, 1, 100000);
        if (rc == 0) {
            g_alsa_pcm = p;
            ao_log("[T1.6] alsa-lib 打开成功 dev=%s %dHz/%dch", names[i], rate, channels);
            return 0;
        }
        g_alsa.close(p);
    }
    return -1;
}

/* ---------------- tinyalsa mixer（音量诊断） ---------------- */
typedef struct ta_mixer ta_mixer;
typedef struct mixer_ctl ta_mixer_ctl;

typedef ta_mixer *(*mx_open_fn)(unsigned int card);
typedef void (*mx_close_fn)(ta_mixer *mixer);
typedef unsigned int (*mx_num_fn)(const ta_mixer *mixer);
typedef ta_mixer_ctl *(*mx_get_ctl_fn)(const ta_mixer *mixer, unsigned int idx);
typedef const char *(*mx_name_fn)(const ta_mixer_ctl *ctl);
typedef int (*mx_val_fn)(const ta_mixer_ctl *ctl, unsigned int id);
typedef int (*mx_set_val_fn)(ta_mixer_ctl *ctl, unsigned int id, int value);
typedef unsigned int (*mx_num_vals_fn)(const ta_mixer_ctl *ctl);
typedef int (*mx_min_fn)(const ta_mixer_ctl *ctl, unsigned int id);
typedef int (*mx_max_fn)(const ta_mixer_ctl *ctl, unsigned int id);

static struct {
    mx_open_fn open;
    mx_close_fn close;
    mx_num_fn num_ctls;
    mx_get_ctl_fn get_ctl;
    mx_name_fn name;
    mx_val_fn value;
    mx_set_val_fn set_value;
    mx_num_vals_fn num_values;
    mx_min_fn vmin;
    mx_max_fn vmax;
} g_mx;

static int mx_load(void)
{
    if (g_mx.open) return 0;
    if (!g_ta.lib && ta_load() != 0) return -1;
    g_mx.open = (mx_open_fn)dlsym(g_ta.lib, "mixer_open");
    g_mx.close = (mx_close_fn)dlsym(g_ta.lib, "mixer_close");
    g_mx.num_ctls = (mx_num_fn)dlsym(g_ta.lib, "mixer_get_num_ctls");
    g_mx.get_ctl = (mx_get_ctl_fn)dlsym(g_ta.lib, "mixer_get_ctl");
    g_mx.name = (mx_name_fn)dlsym(g_ta.lib, "mixer_ctl_get_name");
    g_mx.value = (mx_val_fn)dlsym(g_ta.lib, "mixer_ctl_get_value");
    g_mx.set_value = (mx_set_val_fn)dlsym(g_ta.lib, "mixer_ctl_set_value");
    g_mx.num_values = (mx_num_vals_fn)dlsym(g_ta.lib, "mixer_ctl_get_num_values");
    g_mx.vmin = (mx_min_fn)dlsym(g_ta.lib, "mixer_ctl_get_range_min");
    g_mx.vmax = (mx_max_fn)dlsym(g_ta.lib, "mixer_ctl_get_range_max");
    if (!g_mx.open || !g_mx.close || !g_mx.num_ctls || !g_mx.get_ctl || !g_mx.name || !g_mx.value) {
        memset(&g_mx, 0, sizeof g_mx);
        return -1;
    }
    return 0;
}

/* 确保 USB 声卡硬件混音器处于解静音且可闻状态（与 A6P libydhal_audio 控件匹配规则一致）。 */
static void usb_mixer_prepare(unsigned int card, int pct_hint)
{
    if (card < 1u || mx_load() != 0 || !g_mx.set_value) return;
    ta_mixer *mx = g_mx.open(card);
    if (!mx) return;

    unsigned int n = g_mx.num_ctls(mx);
    for (unsigned int i = 0; i < n; i++) {
        ta_mixer_ctl *c = g_mx.get_ctl(mx, i);
        if (!c) continue;
        const char *name = g_mx.name(c);
        if (!name) continue;
        unsigned int nvals = g_mx.num_values ? g_mx.num_values(c) : 1u;
        if (nvals == 0u || nvals > 8u) nvals = 1u;

        if (strstr(name, "Playback Switch")) {
            for (unsigned int k = 0; k < nvals; k++) {
                if (g_mx.value(c, k) == 0) {
                    g_mx.set_value(c, k, 1);
                }
            }
        } else if (strstr(name, "Playback Volume") &&
                   (strstr(name, "PCM") || strstr(name, "Speaker") ||
                    strstr(name, "Headset") || strstr(name, "Headphone"))) {
            int lo = g_mx.vmin ? g_mx.vmin(c, 0) : 0;
            int hi = g_mx.vmax ? g_mx.vmax(c, 0) : 0;
            if (hi > lo) {
                int cur = g_mx.value(c, 0);
                /* 若硬件音量停在最小值（热插拔常见静音初态），将其抬升至可闻水位（软件端仍按 vctl 精调） */
                if (cur <= lo && pct_hint != 0) {
                    int p = (pct_hint > 0 && pct_hint <= 100) ? pct_hint : 80;
                    int target = lo + ((hi - lo) * p) / 100;
                    if (target <= lo) target = lo + 1;
                    for (unsigned int k = 0; k < nvals; k++) {
                        g_mx.set_value(c, k, target);
                    }
                    ao_log("[T1.6][usb] card%u mixer %s %d -> %d (range %d..%d)",
                           card, name, cur, target, lo, hi);
                }
            }
        }
    }
    g_mx.close(mx);
}

static void *tone_thread(void *arg)
{
    int ms = (int)(long)arg;
    ao_selftest_tone(ms);
    return NULL;
}

int ao_selftest_tone_async(int duration_ms)
{
    pthread_t th;
    pthread_attr_t attr;

    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, tone_thread, (void *)(long)duration_ms) != 0) {
        pthread_attr_destroy(&attr);
        return -1;
    }
    pthread_attr_destroy(&attr);
    return 0;
}

int ao_probe_devices(void)
{
    static const char *names[] = { "default", "speaker", "spk_softvol", "plughw:1,0", "hw:1,0", "hw:0,0", "plughw:0,0" };
    unsigned i;

    if (alsa_load() != 0) {
        ao_log("[T1.6][dev] alsa-lib 不可用");
        return -1;
    }
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        snd_pcm_t *p = NULL;
        int rc = g_alsa.open(&p, names[i], 0 /*playback*/, 0);
        ao_log("[T1.6][dev] %s -> rc=%d%s", names[i], rc, rc == 0 ? " (可打开)" : "");
        if (rc == 0 && p) g_alsa.close(p);
    }
    return 0;
}

int ao_volume_dump(const char *tag)
{
    ta_mixer *mx;
    unsigned int n, i;
    int found = 0;

    if (mx_load() != 0) {
        ao_log("[T1.6][vol %s] mixer API 不可用", tag ? tag : "-");
        return -1;
    }
    mx = g_mx.open(0);
    if (!mx) {
        ao_log("[T1.6][vol %s] mixer_open(0) 失败", tag ? tag : "-");
        return -2;
    }
    n = g_mx.num_ctls(mx);
    for (i = 0; i < n; i++) {
        ta_mixer_ctl *c = g_mx.get_ctl(mx, i);
        const char *name;
        int v, lo, hi;

        if (!c) continue;
        name = g_mx.name(c);
        if (!name || !strstr(name, "olume")) continue;
        v = g_mx.value(c, 0);
        lo = g_mx.vmin ? g_mx.vmin(c, 0) : 0;
        hi = g_mx.vmax ? g_mx.vmax(c, 0) : 0;
        ao_log("[T1.6][vol %s] %s = %d (range %d..%d)", tag ? tag : "-", name, v, lo, hi);
        found++;
    }
    g_mx.close(mx);
    ao_log("[T1.6][vol %s] 共 %d 个 volume 控件", tag ? tag : "-", found);
    return found;
}

/* 绑定播放音量控件（设备实测名 "DAC LINEOUT Volume"，范围 0..30）。
 * 系统若通过该控件调音量，我们跟随它做软件增益；否则该值不变、增益保持 1.0。 */
static int vol_bind(void)
{
    unsigned int n, i;

    if (g_vctl) return 0;
    if (mx_load() != 0) return -1;
    if (!g_vmix) g_vmix = (void *)g_mx.open(0);
    if (!g_vmix) return -1;

    n = g_mx.num_ctls((const ta_mixer *)g_vmix);
    for (i = 0; i < n; i++) {
        ta_mixer_ctl *c = g_mx.get_ctl((const ta_mixer *)g_vmix, i);
        const char *name;
        if (!c) continue;
        name = g_mx.name(c);
        if (!name) continue;
        if (strstr(name, "DAC LINEOUT Volume") || strstr(name, "Master Playback Volume")) {
            g_vctl = (void *)c;
            g_vmin = g_mx.vmin ? g_mx.vmin(c, 0) : 0;
            g_vmax = g_mx.vmax ? g_mx.vmax(c, 0) : 0;
            ao_log("[T1.6][vol] 绑定控件 %s range %d..%d", name, g_vmin, g_vmax);
            return 0;
        }
    }
    ao_log("[T1.6][vol] 未找到播放音量控件，软件增益固定 1.0");
    return -1;
}

/* 从控件值刷新软件增益（每秒最多查一次；查询本身很轻）。 */
static void vol_refresh(void)
{
    static long long last_ms;
    long long now = 0;
    struct timespec ts;
    int v;

    if (!g_vctl || g_vmax <= g_vmin) return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    now = (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
    if (last_ms && now - last_ms < 1000) return;
    last_ms = now;

    v = g_mx.value((const ta_mixer_ctl *)g_vctl, 0);
    if (v == g_vol_last) return;
    g_vol_last = v;
    if (v < g_vmin) v = g_vmin;
    if (v > g_vmax) v = g_vmax;
    /* 用"比例"而非 dB：值 0 时静音，最大值 1.0 */
    g_gain_num = (v - g_vmin) * 256 / (g_vmax - g_vmin);
    g_gain_den = 256;
    ao_log("[T1.6][vol] 音量 v=%d -> gain=%d/256", v, g_gain_num);
}

/* 软件增益与格式转换缓冲（最大支持单次 4800 帧立体声 S32） */
static int16_t g_gain_buf[4800 * 2];
static int32_t g_s32_buf[4800 * 2];


/* ---------------- 系统音量：vctl 共享内存（只读） ----------------
 * 依据参考实现 volume.go：系统音量存放在 SysV 共享内存 key=0x7663746c（'vctl'）里，
 * 段长 24 字节，喇叭音量是 **偏移 +4 的 uint32（0..100）**。
 * 这里只做**只读附加**（shmget 不带 IPC_CREAT、shmat 带 SHM_RDONLY），
 * 绝不写系统状态（C-23 零侵入）；读到后作为软件增益施加到我们自己的 PCM 上。
 */
#define VCTL_SHM_KEY   0x7663746c
#define VCTL_SHM_SIZE  24
#define VCTL_VOL_OFF   4

static void *g_vctl_ptr;
static unsigned g_vctl_tries;
static long long g_vctl_last_ms;
static int g_vctl_cached = -1;
static int g_vctl_seen_nonzero;
static int g_vctl_raw_logged;
static uint32_t g_vctl_prev[6];
static int g_vctl_has_prev;
static int g_vctl_slot = -1;

static int vctl_attach_locked(void)
{
    int id;
    void *p;

    if (g_vctl_ptr) return 0;
    id = shmget((key_t)VCTL_SHM_KEY, VCTL_SHM_SIZE, 0);   /* 只取已存在的段 */
    if (id < 0) {
        if (g_vctl_tries < 3) ao_log("[T1.6][vol] shmget(0x%x) 失败（errno=%d），系统音量不可读", VCTL_SHM_KEY, errno);
        g_vctl_tries++;
        return -1;
    }
    p = shmat(id, NULL, SHM_RDONLY);
    if (p == (void *)-1) {
        g_vctl_tries++;
        return -1;
    }
    g_vctl_ptr = p;
    ao_log("[T1.6][vol] 已只读附加 vctl 共享内存（shmid=%d）", id);
    return 0;
}

/* 读系统音量 0..100；不可用返回 -1。缓存 100ms（force!=0 时强制即刻重读），由 g_vol_mu 保护。 */
static int vctl_volume_locked(int force, int route)
{
    uint32_t words[6];
    int v, old_slot;
    long long now = mono_ms_now();

    if (!force && g_vctl_last_ms && now - g_vctl_last_ms < 100) return g_vctl_cached;
    g_vctl_last_ms = now;

    if (vctl_attach_locked() != 0) {
        g_vctl_cached = -1;
        return -1;
    }
    memcpy(words, g_vctl_ptr, sizeof words);
    if (!g_vctl_raw_logged) {
        g_vctl_raw_logged = 1;
        ao_log("[T1.6][vol] vctl raw=[%u,%u,%u,%u,%u,%u]",
               (unsigned)words[0], (unsigned)words[1], (unsigned)words[2],
               (unsigned)words[3], (unsigned)words[4], (unsigned)words[5]);
    }
    old_slot = g_vctl_slot;
    v = ao_select_vctl_volume_for_route(route, words, g_vctl_prev, &g_vctl_has_prev,
                                        &g_vctl_slot, &g_vctl_seen_nonzero);
    if (v != g_vctl_cached || g_vctl_slot != old_slot) {
        g_vctl_cached = v;
        ao_log("[T1.6][vol] 系统音量 = %d%%（route=%d vctl slot=%d raw=[%u,%u,%u,%u,%u,%u]）",
               v, route, g_vctl_slot,
               (unsigned)words[0], (unsigned)words[1], (unsigned)words[2],
               (unsigned)words[3], (unsigned)words[4], (unsigned)words[5]);
    }
    return v;
}

static int vctl_volume(void)
{
    int route = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
    int v;
    pthread_mutex_lock(&g_vol_mu);
    v = vctl_volume_locked(0, route);
    pthread_mutex_unlock(&g_vol_mu);
    return v;
}

static int effective_volume_percent(int route)
{
    int sv, eff, clear_m = 0;
    pthread_mutex_lock(&g_vol_mu);
    sv = vctl_volume_locked(0, route);
    eff = ao_resolve_gain_percent(sv, g_manual_vol_pct, g_sys_vol_at_manual, &clear_m);
    if (clear_m) {
        ao_log("[T1.6][vol] 检测到系统音量变化(%d->%d%%)，交回系统音量跟随",
               g_sys_vol_at_manual, sv);
        g_manual_vol_pct = -1;
        g_sys_vol_at_manual = -1;
    }
    pthread_mutex_unlock(&g_vol_mu);
    return eff;
}

static void reset_volume_tracking_on_route_change(void)
{
    pthread_mutex_lock(&g_vol_mu);
    g_manual_vol_pct = -1;
    g_sys_vol_at_manual = -1;
    g_vctl_slot = -1;
    g_vctl_has_prev = 0;
    g_vctl_seen_nonzero = 0;
    g_vctl_last_ms = 0;
    g_vctl_cached = -1;
    pthread_mutex_unlock(&g_vol_mu);
}

/* ---------------- 公开接口 ---------------- */

int ao_probe(void)
{
    int prefer_host = has_bt_alsa_stack();
    int actual_rate = 44100;
    g_backend = AO_BACKEND_NONE;

    /* 先读一次系统音量（vctl 共享内存）与路由 */
    __atomic_store_n(&g_active_route, detect_current_route(1, 1, NULL, NULL), __ATOMIC_RELEASE);
    (void)vctl_volume();

    /* 带完整蓝牙栈机型（Y09/A7/A7P）：优先 B 路 YAudioModule（蓝牙/外放），插 USB-C 数字耳机时动态走 tinyalsa 直出。 */
    if (prefer_host && host_load() == 0) {
        g_backend = AO_BACKEND_HOST;
        ao_log("[T1.6] ao_probe -> HOST(2, YAudioModule, bt_alsa=1)");
        return g_backend;
    }

    /* A 路：tinyalsa 直出（A6P 无蓝牙/精简业务库机型首选，根除死机，且动态支持 USB-C 数字耳机） */
    if (ta_load() == 0) {
        int usb_dev = 0;
        int usb_card = usb_audio_find_card_dev(1, &usb_dev);
        int ok = (usb_card >= 1 &&
                  ta_try_open_card_negotiate((unsigned)usb_card, (unsigned)usb_dev, 2u, 48000u, &actual_rate) == 0);
        if (!ok) ok = (ta_try_open_speaker(2u, 44100u, &actual_rate) == 0);
        if (ok) {
            g_ta.close(g_ta_pcm);
            g_ta_pcm = NULL;
            g_backend = AO_BACKEND_ALSA;
            ao_log("[T1.6] ao_probe -> DIRECT(1, tinyalsa, bt_alsa=%d, usb_card=%d:%d, rate=%d)",
                   prefer_host, usb_card, usb_dev, actual_rate);
            return g_backend;
        }
    }

    /* A2：alsa-lib（多设备名回落） */
    if (alsa_try_open(44100, 2) == 0) {
        g_alsa.close(g_alsa_pcm);
        g_alsa_pcm = NULL;
        g_backend = AO_BACKEND_ALSA;
        ao_log("[T1.6] ao_probe -> DIRECT(1, alsa-lib)");
        return g_backend;
    }

    /* 最后兜底：仅当 tinyalsa/alsa 均不可用时才尝试 HOST */
    if (!prefer_host && host_load() == 0) {
        g_backend = AO_BACKEND_HOST;
        ao_log("[T1.6] ao_probe -> HOST(2, fallback, bt_alsa=0)");
        return g_backend;
    }

    ao_log("[T1.6] ao_probe -> NONE(0)");
    return g_backend;
}

static void ao_close_locked(void);
static void trigger_becoming_noisy_locked(int prev_route);

static int ao_open_locked(int rate, int channels)
{
    int usb_card = -1;
    int usb_dev = 0;
    int route;
    int actual_rate;
    int armed;

    if (rate <= 0) rate = 44100;
    if (channels <= 0) channels = 2;
    if (g_backend == AO_BACKEND_NONE && ao_probe() == AO_BACKEND_NONE) return -1;

    route = detect_current_route(1, 1, &usb_card, &usb_dev);
    armed = __atomic_load_n(&g_armed_route, __ATOMIC_ACQUIRE);
    if (ao_should_become_noisy(armed, route)) {
        /* 保护恢复重试路径：先前已在蓝牙/有线耳机态，绝不允许 500ms 重试把输出重开到内置扬声器 */
        trigger_becoming_noisy_locked(armed);
        return -3;
    }
    actual_rate = rate;

    /* 任何机型（A6P 与 A7/A7P）插入 Type-C 数字耳机且未连蓝牙时，统一绕开仅写 card0 的 HAL，直出 USB 声卡 */
    if (route == AO_ROUTE_WIRED_USB && usb_card >= 1) {
        if (g_ta_pcm && g_active_usb_card == usb_card && g_active_usb_dev == usb_dev) return 0;
        ao_close_locked();
        int opened = 0;
        if (ta_load() == 0) {
            /* 最多重试 6 次（每次 50ms，共 250ms）吸收 SoundPlayer/YAudioModule 释放 card1 瞬间的 EBUSY */
            for (int attempt = 0; attempt < 6; attempt++) {
                if (ta_try_open_card_negotiate((unsigned)usb_card, (unsigned)usb_dev,
                                               (unsigned)channels, 48000u, &actual_rate) == 0) {
                    opened = 1;
                    break;
                }
                if (attempt < 5) {
                    struct timespec ts = { 0, 50 * 1000000L };
                    nanosleep(&ts, NULL);
                }
            }
        }
        if (opened) {
            g_rate = actual_rate;
            g_channels = channels;
            g_active_usb_card = usb_card;
            g_active_usb_dev = usb_dev;
            g_failed_usb_card = -1;
            g_failed_usb_until_ms = 0;
            g_usb_fail_streak = 0;
            __atomic_store_n(&g_active_route, AO_ROUTE_WIRED_USB, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_WIRED_USB, __ATOMIC_RELEASE);
            reset_volume_tracking_on_route_change();
            usb_mixer_prepare((unsigned)usb_card, effective_volume_percent(AO_ROUTE_WIRED_USB));
            ao_log("[T1.6][usb] 打开 Type-C 数字耳机 card=%d:%d %dHz/%dch(hw_ch=%d fmt=%d)",
                   usb_card, usb_dev, actual_rate, channels, g_ta_hw_channels, g_ta_hw_fmt);
            return 0;
        }
        g_usb_fail_streak++;
        if (g_usb_fail_streak < 3) {
            ao_log("[T1.6][usb] USB 声卡 card=%d:%d 暂忙(第%d次)，保持等待重试", usb_card, usb_dev, g_usb_fail_streak);
            return -2;
        }
        ao_log("[T1.6][usb] USB 声卡 card=%d:%d 连续失败，冷却 2s 后自动重试", usb_card, usb_dev);
        g_failed_usb_card = usb_card;
        g_failed_usb_until_ms = mono_ms_now() + 2000LL;
        return -2;
    }

    if (g_backend == AO_BACKEND_HOST) {
        int prev_active = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
        int bt_dbus_rate = -1;
        if (route == AO_ROUTE_BT) {
            bt_dbus_rate = bluealsa_query_a2dp_rate();
            if (bt_dbus_rate == 0) {
                /* 蓝牙刚连上但 BlueALSA 尚未注册 A2DP Sink PCM：直接返回 -2 由 demux 500ms 重试，
                 * 避免 YAudioModule::init() 拿不到 MAC 而静默降级到 card0 扬声器。 */
                ao_log("[T1.6][bt] BlueALSA A2DP PCM 尚未就绪，等待重试");
                return -2;
            }
        }
        int host_rate = (route == AO_ROUTE_BT)
                            ? ao_target_rate_for_route(AO_ROUTE_BT, rate, bt_dbus_rate > 0 ? bt_dbus_rate : 0)
                            : ao_target_rate_for_route(AO_ROUTE_SPK, rate, 0);
        if (g_ta_pcm || g_alsa_pcm) ao_close_locked();
        if (g_host_ready && g_rate != host_rate) host_close();
        {
            int max_try = (route == AO_ROUTE_BT) ? 3 : 1;
            int opened_host = 0;
            for (int attempt = 0; attempt < max_try; attempt++) {
                if (host_open(host_rate, channels) == 0) {
                    opened_host = 1;
                    break;
                }
                if (attempt + 1 < max_try) {
                    struct timespec ts = { 0, 70 * 1000000L };
                    nanosleep(&ts, NULL);
                }
            }
            if (opened_host) {
                g_rate = host_rate;
                g_channels = channels;
                g_active_usb_card = -1;
                g_active_usb_dev = 0;
                if (prev_active != route) {
                    reset_volume_tracking_on_route_change();
                }
                __atomic_store_n(&g_active_route, route, __ATOMIC_RELEASE);
                __atomic_store_n(&g_armed_route, route, __ATOMIC_RELEASE);
                ao_log("[T1.6][host] 路由=%d 目标采样率=%dHz", route, host_rate);
                return 0;
            }
        }
        if (route == AO_ROUTE_BT) {
            /* 蓝牙态严禁回落到 card0 扬声器（card0 此时被 HAL 静音且会假装在 BT 路由导致永久无声） */
            ao_log("[T1.6][bt] HOST open 3 次失败，拒绝回落扬声器，等待 500ms 重试");
            return -2;
        }
        ao_log("[T1.6] HOST open 失败，本次回落到 tinyalsa/alsa-lib（保留 HOST 首选）");
        if (ta_load() == 0 && ta_try_open_speaker((unsigned)channels, (unsigned)rate, &actual_rate) == 0) {
            g_rate = actual_rate;
            g_channels = channels;
            g_active_usb_card = -1;
            g_active_usb_dev = 0;
            __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            return 0;
        }
        if (alsa_try_open(rate, channels) == 0) {
            g_rate = rate;
            g_channels = channels;
            g_active_usb_card = -1;
            g_active_usb_dev = 0;
            __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            return 0;
        }
        return -2;
    }

    if (g_backend == AO_BACKEND_ALSA) {
        if (g_ta_pcm || g_alsa_pcm) return 0;
        if (ta_load() == 0 && ta_try_open_speaker((unsigned)channels, (unsigned)rate, &actual_rate) == 0) {
            g_rate = actual_rate;
            g_channels = channels;
            g_active_usb_card = -1;
            g_active_usb_dev = 0;
            __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            return 0;
        }
        if (alsa_try_open(rate, channels) == 0) {
            g_rate = rate;
            g_channels = channels;
            g_active_usb_card = -1;
            g_active_usb_dev = 0;
            __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            return 0;
        }
        return -2;
    }
    return -1;
}

int ao_open(int rate, int channels)
{
    pthread_mutex_lock(&g_ao_mu);
    int rc = ao_open_locked(rate, channels);
    pthread_mutex_unlock(&g_ao_mu);
    return rc;
}

static void scale_pcm_q8(int16_t *dst, const int16_t *src, int samples, int gn)
{
    if (gn <= 0) {
        memset(dst, 0, (size_t)samples * sizeof(int16_t));
        return;
    }
    for (int i = 0; i < samples; i++) {
        long v = ((long)src[i] * gn) >> 8;
        if (v > 32767) v = 32767;
        else if (v < -32768) v = -32768;
        dst[i] = (int16_t)v;
    }
}

static int ta_write_adapted(const int16_t *pcm, int frames)
{
    /* 若 USB DAC 仅支持单声道或 S32_LE，则按块做立体声下混/位宽扩展 */
    if (g_ta_hw_channels == g_channels && g_ta_hw_fmt == TA_FMT_S16_LE) {
        return g_ta.writei(g_ta_pcm, pcm, (unsigned int)frames);
    }
    int off = 0;
    while (off < frames) {
        int chunk = frames - off;
        if (chunk > 4800) chunk = 4800;
        const int16_t *src = pcm + off * g_channels;
        if (g_ta_hw_fmt == TA_FMT_S32_LE) {
            if (g_ta_hw_channels == 1 && g_channels == 2) {
                for (int i = 0; i < chunk; i++) {
                    int32_t m = ((int32_t)src[i * 2] + (int32_t)src[i * 2 + 1]) >> 1;
                    g_s32_buf[i] = m << 16;
                }
            } else {
                int n = chunk * g_ta_hw_channels;
                for (int i = 0; i < n; i++) {
                    g_s32_buf[i] = ((int32_t)src[i]) << 16;
                }
            }
            int rc = g_ta.writei(g_ta_pcm, g_s32_buf, (unsigned int)chunk);
            if (rc < 0) return rc;
        } else {
            /* S16_LE 单声道下混 */
            int16_t mono_tmp[4800];
            for (int i = 0; i < chunk; i++) {
                mono_tmp[i] = (int16_t)(((int32_t)src[i * 2] + (int32_t)src[i * 2 + 1]) >> 1);
            }
            int rc = g_ta.writei(g_ta_pcm, mono_tmp, (unsigned int)chunk);
            if (rc < 0) return rc;
        }
        off += chunk;
    }
    return frames;
}

static int ao_write_backend(const int16_t *pcm, int frames, int route)
{
    if (g_host_ready) {
        /* A7/Y09/A7p 完整固件下 libydhal_audio + BlueALSA 已按当前外设槽位（扬声器/3.5mm/模拟Type-C/蓝牙）
         * 原生应用系统音量，仅在 YVolumeModule 不可用时才回落到软件缩放，彻底根除双重衰减与耳机误静音。 */
        if (ao_host_needs_sw_scale(yvol_is_available())) {
            int sv = effective_volume_percent(route);
            if (sv >= 0 && sv < 100) {
                int off = 0;
                int gn = (sv * 256) / 100;
                while (off < frames) {
                    int chunk = frames - off;
                    if (chunk > 4800) chunk = 4800;
                    scale_pcm_q8(g_gain_buf, pcm + off * g_channels, chunk * g_channels, gn);
                    int rc = host_write(g_gain_buf, chunk);
                    if (rc < 0) return rc;
                    off += chunk;
                }
                return frames;
            }
        }
        return host_write(pcm, frames);
    }

    if (g_ta_pcm) {
        int sv = effective_volume_percent(route);
        int gn = g_gain_num, gd = g_gain_den;

        if (sv >= 0) {
            gn = (sv * 256) / 100;
            gd = 256;
            g_gain_num = gn;
            g_gain_den = gd;
        } else {
            vol_bind();
            vol_refresh();
            gn = g_gain_num;
            gd = g_gain_den;
        }

        if (gn != gd) {
            int off = 0;
            while (off < frames) {
                int chunk = frames - off;
                if (chunk > 4800) chunk = 4800;
                if (gd == 256) {
                    scale_pcm_q8(g_gain_buf, pcm + off * g_channels, chunk * g_channels, gn);
                } else {
                    int n = chunk * g_channels;
                    const int16_t *src = pcm + off * g_channels;
                    for (int i = 0; i < n; i++) {
                        long v = (long)src[i] * gn / gd;
                        if (v > 32767) v = 32767;
                        else if (v < -32768) v = -32768;
                        g_gain_buf[i] = (int16_t)v;
                    }
                }
                int rc = ta_write_adapted(g_gain_buf, chunk);
                if (rc < 0) {
                    g_last_err = rc;
                    ao_log("[T1.6] pcm_writei 失败 rc=%d err=%s",
                           rc, g_ta.get_error ? g_ta.get_error(g_ta_pcm) : "-");
                    return -2;
                }
                if (g_last_err == 0 && rc > 0) {
                    ao_log("[T1.6] pcm_writei 首次返回 %d（frames=%d）", rc, chunk);
                    g_last_err = 1;
                }
                off += chunk;
            }
            return frames;
        }

        int rc = ta_write_adapted(pcm, frames);
        if (rc < 0) {
            g_last_err = rc;
            ao_log("[T1.6] pcm_writei 失败 rc=%d err=%s",
                   rc, g_ta.get_error ? g_ta.get_error(g_ta_pcm) : "-");
            return -2;
        }
        if (g_last_err == 0 && rc > 0) {
            ao_log("[T1.6] pcm_writei 首次返回 %d（frames=%d）", rc, frames);
            g_last_err = 1;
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

static void trigger_becoming_noisy_locked(int prev_route)
{
    ao_close_locked();
    g_active_usb_card = -1;
    __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
    __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
    reset_volume_tracking_on_route_change();
    __atomic_store_n(&g_becoming_noisy, prev_route, __ATOMIC_RELEASE);
    ao_log("[T1.6][noisy] 外设(%d)断开，已拦截外放并触发自动暂停", prev_route);
}

int ao_write(const int16_t *pcm, int frames)
{
    if (!pcm || frames <= 0) return -1;
    if (!ls_audio_allowed()) return 0;        /* C-43：状态机不放行则静默丢帧 */
    if (__atomic_load_n(&g_becoming_noisy, __ATOMIC_ACQUIRE) != 0) return 0;

    pthread_mutex_lock(&g_ao_mu);
    if (!ls_audio_allowed() || __atomic_load_n(&g_becoming_noisy, __ATOMIC_ACQUIRE) != 0) {
        pthread_mutex_unlock(&g_ao_mu);
        return 0;
    }

    int prev_route = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
    int usb_card = -1;
    int usb_dev = 0;
    int cur_route = detect_current_route(0, 0, &usb_card, &usb_dev);

    /* 第一道防线：写入前即刻检测“蓝牙/Type-C有线耳机 -> 扬声器”，零样本泄漏给扬声器 */
    if (ao_should_become_noisy(prev_route, cur_route)) {
        trigger_becoming_noisy_locked(prev_route);
        pthread_mutex_unlock(&g_ao_mu);
        return 0;
    }

    /* 热插拔接入：外放态插入 USB-C 数字耳机或连上蓝牙，无缝切换输出并对齐目标采样率 */
    if (prev_route != cur_route) {
        reset_volume_tracking_on_route_change();
        if (cur_route == AO_ROUTE_WIRED_USB) {
            ao_close_locked();
            if (ao_open_locked(48000, g_channels > 0 ? g_channels : 2) != 0) {
                pthread_mutex_unlock(&g_ao_mu);
                return -1;
            }
        } else if (cur_route == AO_ROUTE_BT) {
            /* 切入蓝牙时关闭旧 44.1kHz 句柄并以 BlueALSA 协商采样率（典型 48kHz）重开，
             * 打开失败时绝不伪造 g_active_route=BT，直接返回 -1 由上层 500ms 重试。 */
            ao_close_locked();
            if (ao_open_locked(44100, g_channels > 0 ? g_channels : 2) != 0 || !g_host_ready) {
                pthread_mutex_unlock(&g_ao_mu);
                return -1;
            }
        }
    }

    int cur_active = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
    int closed = (g_backend == AO_BACKEND_NONE) ||
                 (!g_host_ready && !g_ta_pcm && !g_alsa_pcm) ||
                 (cur_active == AO_ROUTE_BT && !g_host_ready);
    if (closed) {
        if (g_ta_pcm || g_alsa_pcm) ao_close_locked();
        int r = g_rate > 0 ? g_rate : 44100;
        int ch = g_channels > 0 ? g_channels : 2;
        int orc = ao_open_locked(r, ch);
        ao_log("[T1.6] ao_write auto-reopen %dHz/%dch rc=%d", r, ch, orc);
        if (orc != 0) {
            pthread_mutex_unlock(&g_ao_mu);
            return -1;
        }
    }
    int active_route = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
    int rate = g_rate > 0 ? g_rate : 44100;
    int n = ao_write_backend(pcm, frames, active_route);
    if (n < 0 && (active_route == AO_ROUTE_BT || active_route == AO_ROUTE_WIRED_USB)) {
        /* 第二道防线：外设写入报错时强制实时复检硬件状态，防缓存窗口内断连被上层重开到扬声器 */
        int recheck_usb = -1, recheck_dev = 0;
        int now_route = detect_current_route(1, 1, &recheck_usb, &recheck_dev);
        if (ao_should_become_noisy(active_route, now_route)) {
            trigger_becoming_noisy_locked(active_route);
            pthread_mutex_unlock(&g_ao_mu);
            return 0;
        }
    }
    pthread_mutex_unlock(&g_ao_mu);
    if (n > 0) ac_on_output(n, rate);
    return n;
}

static void ao_close_locked(void)
{
    if (g_host_ready) host_close();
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
    g_active_usb_card = -1;
    g_active_usb_dev = 0;
}

void ao_close(void)
{
    pthread_mutex_lock(&g_ao_mu);
    ao_close_locked();
    pthread_mutex_unlock(&g_ao_mu);
}

/* 设置目标音量（percent 0..100）：
 * 1) 优先通过 YVolumeModule::Instance()->setVolume(pct) 同步修改真实系统音量（扬声器/耳机/蓝牙 + vctl）；
 * 2) 同步记录 g_manual_vol_pct 与修改后快照 g_sys_vol_at_manual，确保手势调节立即可闻且不被旧 vctl 覆盖；
 * 3) 若之后用户改了系统下拉音量条，effective_volume_percent() 会自动交回系统音量跟随。 */
void ao_set_volume_percent(int percent)
{
    int yrc, sv;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    yrc = yvol_set_system(percent);

    int route = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
    if (route == AO_ROUTE_WIRED_USB && g_active_usb_card >= 1 && percent > 0) {
        usb_mixer_prepare((unsigned)g_active_usb_card, percent);
    }
    pthread_mutex_lock(&g_vol_mu);
    sv = vctl_volume_locked(1, route);
    g_manual_vol_pct = percent;
    g_sys_vol_at_manual = sv;
    g_gain_num = (percent * 256) / 100;
    g_gain_den = 256;
    pthread_mutex_unlock(&g_vol_mu);

    ao_log("[T1.6][vol] 设置音量 %d%% (route=%d yvol=%d vctl=%d%% gain=%d/256)",
           percent, route, yrc, sv, (percent * 256) / 100);
}

int ao_backend(void)
{
    return g_backend;
}

int ao_active_rate(void)
{
    return g_rate > 0 ? g_rate : 44100;
}

int ao_current_route(void)
{
    return __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
}

int ao_is_bt_active(void)
{
    return (__atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE) == AO_ROUTE_BT) ? 1 : 0;
}

void ao_format_diag(char *buf, int cap)
{
    if (!buf || cap <= 0) return;
    int be = g_backend;
    int rt = __atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE);
    int hz = g_rate > 0 ? g_rate : 44100;
    int ud = 0;
    int uc = usb_audio_find_card_dev(1, &ud);
    int card1 = (access("/sys/class/sound/card1", F_OK) == 0) ? 1 : 0;
    const char *be_s = (be == AO_BACKEND_HOST) ? "HOST" : ((be == AO_BACKEND_ALSA) ? "DIRECT" : "NONE");
    const char *rt_s = (rt == AO_ROUTE_BT) ? "蓝牙" : ((rt == AO_ROUTE_WIRED_USB) ? "USB耳机" : "外放");
    if (uc >= 1) {
        snprintf(buf, (size_t)cap, "%s · %s · %dHz · USB=card%d:%d", be_s, rt_s, hz, uc, ud);
    } else {
        snprintf(buf, (size_t)cap, "%s · %s · %dHz · card1=%s", be_s, rt_s, hz, card1 ? "有" : "无");
    }
}

int ao_peek_becoming_noisy(void)
{
    return __atomic_load_n(&g_becoming_noisy, __ATOMIC_ACQUIRE);
}

int ao_consume_becoming_noisy(void)
{
    return __atomic_exchange_n(&g_becoming_noisy, 0, __ATOMIC_ACQ_REL);
}

void ao_clear_becoming_noisy(void)
{
    __atomic_store_n(&g_becoming_noisy, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
    __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
    g_failed_usb_card = -1;
    g_failed_usb_until_ms = 0;
    g_usb_fail_streak = 0;
}

int ao_system_volume(void)
{
    return effective_volume_percent(__atomic_load_n(&g_active_route, __ATOMIC_ACQUIRE));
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
        int16_t v = ((i % 44) < 22) ? (int16_t)3000 : (int16_t)-3000;  /* 约 -12 dB，避免自检音过响 */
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
