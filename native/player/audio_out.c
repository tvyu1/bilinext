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

/* 尝试打开一块指定 (card, dev) 的 tinyalsa 设备并校验布局 */
static int ta_try_open_card(unsigned card, unsigned dev, unsigned ch, unsigned rate)
{
    char devnode[48];
    ta_cfg_bytes cfg;
    unsigned flags_set[2];
    int li, fi;

    snprintf(devnode, sizeof devnode, "/dev/snd/pcmC%uD%up", card, dev);
    if (access(devnode, R_OK | W_OK) != 0) return -1;

    flags_set[0] = 0x00000000u;      /* 经典 PCM_OUT */
    flags_set[1] = 0x10000000u;      /* 逆向报告里 HAL 用的方向位 */

    for (li = 0; li < 2; li++) {
        for (fi = 0; fi < 2; fi++) {
            static const unsigned k_periods[2] = { 1024u, 512u };
            int pi;
            for (pi = 0; pi < 2; pi++) {
                ta_pcm *p;
                cfg_fill(&cfg, li, ch, rate, k_periods[pi], 4u);
                p = g_ta.open(card, dev, flags_set[fi], &cfg);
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
                        ao_log("[T1.6] card%u dev%u layout%d flag0x%x 打开成功但读回 rate=%u ch=%u（不符），跳过",
                               card, dev, li, flags_set[fi], r, c);
                        g_ta.close(p);
                        continue;
                    }
                }
                g_ta_pcm = p;
                g_ta_layout = li;
                g_ta_flags = flags_set[fi];
                ao_log("[T1.6] tinyalsa 打开成功 card=%u dev=%u layout=%d flags=0x%x period=%u %uHz/%uch",
                       card, dev, li, flags_set[fi], k_periods[pi], rate, ch);
                return 0;
            }
        }
    }
    return -1;
}

/* 尝试在指定 (card, dev) 上按请求采样率及 48000/44100 协商打开 tinyalsa（兼容仅支持 48kHz 的 Type-C USB DAC） */
static int ta_try_open_card_negotiate(unsigned card, unsigned dev, unsigned ch, unsigned pref_rate, int *actual_rate_out)
{
    unsigned rates[3];
    int nr = 0, i;
    rates[nr++] = pref_rate > 0 ? pref_rate : 44100u;
    if (rates[0] != 48000u) rates[nr++] = 48000u;
    if (rates[0] != 44100u) rates[nr++] = 44100u;

    for (i = 0; i < nr; i++) {
        if (ta_try_open_card(card, dev, ch, rates[i]) == 0) {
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

/* 动态探测已插入的 Type-C 数字耳机（USB Audio 声卡，支持卡号漂移与热插拔）。 */
static int usb_audio_find_card(int force)
{
    static long long s_last_ms = 0;
    static int s_cached_card = -1;
    long long now = mono_ms_now();
    if (!force && s_last_ms && now - s_last_ms < 200) {
        return s_cached_card;
    }
    s_last_ms = now;

    int found = -1;
    FILE *f = fopen("/proc/asound/cards", "rb");
    if (f) {
        char buf[1024];
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[n] = '\0';
        int c = ao_parse_usb_card_from_proc(buf);
        if (c >= 1) {
            char devnode[48];
            snprintf(devnode, sizeof devnode, "/dev/snd/pcmC%dD0p", c);
            if (access(devnode, R_OK | W_OK) == 0) {
                found = c;
            }
        }
    }
    if (found < 0) {
        for (int c = 1; c <= 7; c++) {
            char usbid[48], devnode[48];
            snprintf(usbid, sizeof usbid, "/proc/asound/card%d/usbid", c);
            if (access(usbid, R_OK) != 0) continue;
            snprintf(devnode, sizeof devnode, "/dev/snd/pcmC%dD0p", c);
            if (access(devnode, R_OK | W_OK) == 0) {
                found = c;
                break;
            }
        }
    }

    if (found != s_cached_card) {
        ao_log("[T1.6][usb] Type-C 数字耳机声卡变更 %d -> %d", s_cached_card, found);
        s_cached_card = found;
    }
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

static int detect_current_route(int force_bt, int force_usb, int *usb_card_out)
{
    if (usb_card_out) *usb_card_out = -1;
    if (ybt_is_connected(force_bt)) return AO_ROUTE_BT;
    {
        int uc = usb_audio_find_card(force_usb);
        if (uc >= 1) {
            if (usb_card_out) *usb_card_out = uc;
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
        ao_log("[T1.6][host] writePcm 失败 rc=%d", rc);
        g_host_fail_streak++;
        if (g_host_fail_streak >= 3) {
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
typedef int (*mx_min_fn)(const ta_mixer_ctl *ctl, unsigned int id);
typedef int (*mx_max_fn)(const ta_mixer_ctl *ctl, unsigned int id);

static struct {
    mx_open_fn open;
    mx_close_fn close;
    mx_num_fn num_ctls;
    mx_get_ctl_fn get_ctl;
    mx_name_fn name;
    mx_val_fn value;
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
    g_mx.vmin = (mx_min_fn)dlsym(g_ta.lib, "mixer_ctl_get_range_min");
    g_mx.vmax = (mx_max_fn)dlsym(g_ta.lib, "mixer_ctl_get_range_max");
    if (!g_mx.open || !g_mx.close || !g_mx.num_ctls || !g_mx.get_ctl || !g_mx.name || !g_mx.value) {
        memset(&g_mx, 0, sizeof g_mx);
        return -1;
    }
    return 0;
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

/* 软件增益缓冲（ao_write 是 const 入参，需拷贝） */
static int16_t g_gain_buf[4410 * 2];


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
    __atomic_store_n(&g_active_route, detect_current_route(1, 1, NULL), __ATOMIC_RELEASE);
    (void)vctl_volume();

    /* 带完整蓝牙栈机型（Y09/A7/A7P）：优先 B 路 YAudioModule（蓝牙/外放），插 USB-C 数字耳机时动态走 tinyalsa 直出。 */
    if (prefer_host && host_load() == 0) {
        g_backend = AO_BACKEND_HOST;
        ao_log("[T1.6] ao_probe -> HOST(2, YAudioModule, bt_alsa=1)");
        return g_backend;
    }

    /* A 路：tinyalsa 直出（A6P 无蓝牙/精简业务库机型首选，根除死机，且动态支持 USB-C 数字耳机） */
    if (ta_load() == 0) {
        int usb_card = usb_audio_find_card(1);
        int ok = (usb_card >= 1 && ta_try_open_card_negotiate((unsigned)usb_card, 0u, 2u, 44100u, &actual_rate) == 0);
        if (!ok) ok = (ta_try_open_speaker(2u, 44100u, &actual_rate) == 0);
        if (ok) {
            g_ta.close(g_ta_pcm);
            g_ta_pcm = NULL;
            g_backend = AO_BACKEND_ALSA;
            ao_log("[T1.6] ao_probe -> DIRECT(1, tinyalsa, bt_alsa=%d, usb_card=%d, rate=%d)",
                   prefer_host, usb_card, actual_rate);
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
    int route;
    int actual_rate;
    int armed;

    if (rate <= 0) rate = 44100;
    if (channels <= 0) channels = 2;
    if (g_backend == AO_BACKEND_NONE && ao_probe() == AO_BACKEND_NONE) return -1;

    route = detect_current_route(1, 1, &usb_card);
    armed = __atomic_load_n(&g_armed_route, __ATOMIC_ACQUIRE);
    if (ao_should_become_noisy(armed, route)) {
        /* 保护恢复重试路径：先前已在蓝牙/有线耳机态，绝不允许 500ms 重试把输出重开到内置扬声器 */
        trigger_becoming_noisy_locked(armed);
        return -3;
    }
    actual_rate = rate;

    /* 任何机型（A6P 与 A7/A7P）插入 Type-C 数字耳机且未连蓝牙时，统一绕开仅写 card0 的 HAL，直出 USB 声卡 */
    if (route == AO_ROUTE_WIRED_USB && usb_card >= 1) {
        if (g_ta_pcm && g_active_usb_card == usb_card) return 0;
        ao_close_locked();
        if (ta_load() == 0 &&
            ta_try_open_card_negotiate((unsigned)usb_card, 0u, (unsigned)channels, (unsigned)rate, &actual_rate) == 0) {
            g_rate = actual_rate;
            g_channels = channels;
            g_active_usb_card = usb_card;
            __atomic_store_n(&g_active_route, AO_ROUTE_WIRED_USB, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_WIRED_USB, __ATOMIC_RELEASE);
            ao_log("[T1.6][usb] 打开 Type-C 数字耳机 card=%d %dHz/%dch", usb_card, actual_rate, channels);
            return 0;
        }
        ao_log("[T1.6][usb] USB 声卡 card=%d 打开失败，回落默认路径", usb_card);
        route = AO_ROUTE_SPK;
    }

    if (g_backend == AO_BACKEND_HOST) {
        if (g_ta_pcm || g_alsa_pcm) ao_close_locked();
        if (host_open(rate, channels) == 0) {
            g_rate = rate;
            g_channels = channels;
            g_active_usb_card = -1;
            __atomic_store_n(&g_active_route, route, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, route, __ATOMIC_RELEASE);
            return 0;
        }
        ao_log("[T1.6] HOST open 失败，本次回落到 tinyalsa/alsa-lib（保留 HOST 首选）");
        if (ta_load() == 0 && ta_try_open_speaker((unsigned)channels, (unsigned)rate, &actual_rate) == 0) {
            g_rate = actual_rate;
            g_channels = channels;
            g_active_usb_card = -1;
            __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            return 0;
        }
        if (alsa_try_open(rate, channels) == 0) {
            g_rate = rate;
            g_channels = channels;
            g_active_usb_card = -1;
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
            __atomic_store_n(&g_active_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_SPK, __ATOMIC_RELEASE);
            return 0;
        }
        if (alsa_try_open(rate, channels) == 0) {
            g_rate = rate;
            g_channels = channels;
            g_active_usb_card = -1;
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

static int ao_write_backend(const int16_t *pcm, int frames, int route)
{
    if (g_host_ready) {
        int sv = effective_volume_percent(route);
        if (sv >= 0 && sv < 100) {
            int off = 0;
            int gn = (sv * 256) / 100;
            while (off < frames) {
                int chunk = frames - off;
                if (chunk > 4410) chunk = 4410;
                scale_pcm_q8(g_gain_buf, pcm + off * g_channels, chunk * g_channels, gn);
                int rc = host_write(g_gain_buf, chunk);
                if (rc < 0) return rc;
                off += chunk;
            }
            return frames;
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
                if (chunk > 4410) chunk = 4410;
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
                int rc = g_ta.writei(g_ta_pcm, g_gain_buf, (unsigned int)chunk);
                if (rc < 0) {
                    g_last_err = rc;
                    ao_log("[T1.6] pcm_writei 失败 rc=%d", rc);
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

        int rc = g_ta.writei(g_ta_pcm, pcm, (unsigned int)frames);
        if (rc < 0) {
            g_last_err = rc;
            ao_log("[T1.6] pcm_writei 失败 rc=%d", rc);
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
    int cur_route = detect_current_route(0, 0, &usb_card);

    /* 第一道防线：写入前即刻检测“蓝牙/Type-C有线耳机 -> 扬声器”，零样本泄漏给扬声器 */
    if (ao_should_become_noisy(prev_route, cur_route)) {
        trigger_becoming_noisy_locked(prev_route);
        pthread_mutex_unlock(&g_ao_mu);
        return 0;
    }

    /* 热插拔接入：外放态插入 USB-C 数字耳机或连上蓝牙，无缝切换输出 */
    if (prev_route != cur_route) {
        reset_volume_tracking_on_route_change();
        if (cur_route == AO_ROUTE_WIRED_USB) {
            ao_close_locked();
            if (ao_open_locked(g_rate > 0 ? g_rate : 44100, g_channels > 0 ? g_channels : 2) != 0) {
                pthread_mutex_unlock(&g_ao_mu);
                return -1;
            }
        } else if (cur_route == AO_ROUTE_BT) {
            if (!g_host_ready && g_backend == AO_BACKEND_HOST) {
                ao_close_locked();
                (void)ao_open_locked(44100, g_channels > 0 ? g_channels : 2);
            }
            __atomic_store_n(&g_active_route, AO_ROUTE_BT, __ATOMIC_RELEASE);
            __atomic_store_n(&g_armed_route, AO_ROUTE_BT, __ATOMIC_RELEASE);
        }
    }

    int closed = (g_backend == AO_BACKEND_NONE) ||
                 (!g_host_ready && !g_ta_pcm && !g_alsa_pcm);
    if (closed) {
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
        /* 第二道防线：外设写入报错时强制实时复检硬件状态，防 50ms 缓存窗口内断连被上层重开到扬声器 */
        int recheck_usb = -1;
        int now_route = detect_current_route(1, 1, &recheck_usb);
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
