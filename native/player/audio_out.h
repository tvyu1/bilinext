#ifndef PLAYER_AUDIO_OUT_H
#define PLAYER_AUDIO_OUT_H

#include <stdint.h>

/*
 * 音频输出（T1.6 / C-32：ALSA 直出 或 宿主 writePcm，二选一，产品路径只留一条）。
 *
 * 实测依据（miniapp_yd_reverse/02_专题报告/REPORT_audio_output_paths_compare.md）：
 *   - 设备的声音最终都由 libydhal_audio → libtinyalsa → /dev/snd/pcmC0D0p（S16_LE、阻塞写）输出；
 *   - 视频侧是「进程内算好 PCM 再调 YDALAPI::YAudioModule::writePcm」（libyddal_business.so 里的 C++ 方法）；
 *   - 下拉菜单走 SoundPlayer 守护进程（跨进程 shm）。
 *
 * 取舍：A 路（ALSA，这里用 dlopen("libasound.so.2") 调用，避免引入头文件依赖/额外静态库）
 * 自包含、无跨 ABI 风险；B 路需要构造宿主的 C++ 对象实例（YAudioModule 有 pimpl + open/init），
 * 风险高，故本实现只做**符号探测留证**，不作为产品路径。U-05 的最终判定见 docs/m0-probe-report.md。
 */

enum {
    AO_BACKEND_NONE = 0,
    AO_BACKEND_ALSA = 1,   /* ALSA / tinyalsa 直出（受系统混音器与软件音量控制） */
    AO_BACKEND_HOST = 2    /* 宿主 YAudioModule::writePcm（含蓝牙 A2DP 路由） */
};

enum {
    AO_ROUTE_SPK       = 0, /* 内置扬声器 */
    AO_ROUTE_WIRED_USB = 1, /* Type-C 数字有线耳机（USB Audio 声卡） */
    AO_ROUTE_BT        = 2  /* 蓝牙耳机（A2DP / bluealsa） */
};

/* 依次尝试两条后端，返回 AO_BACKEND_*；结果写日志。 */
int ao_probe(void);

/* 打开输出；固定 44100/立体声/S16（与设备 HAL 一致）。0 成功。 */
int ao_open(int rate, int channels);

/* 写入交错 S16 PCM；返回写入帧数，<0 为错误。 */
int ao_write(const int16_t *pcm, int frames);

/* 暂停 >3s 或切后台必须调用（§3.4）。 */
void ao_close(void);

/* 当前实际后端、采样率、输出路由、诊断摘要与上次错误码 */
int  ao_backend(void);
int  ao_active_rate(void);
int  ao_current_route(void);
int  ao_is_bt_active(void);
void ao_format_diag(char *buf, int cap);

/* 耳机/蓝牙断开防外放（Becoming-Noisy）状态查询与消费 */
int  ao_peek_becoming_noisy(void);
int  ao_consume_becoming_noisy(void);
void ao_clear_becoming_noisy(void);

/* 纯函数：判断是否发生“外设(蓝牙/有线耳机) -> 内置扬声器”的防外放熔断切换 */
static inline int ao_should_become_noisy(int prev_route, int cur_route)
{
    return ((prev_route == AO_ROUTE_BT || prev_route == AO_ROUTE_WIRED_USB) &&
            cur_route == AO_ROUTE_SPK) ? 1 : 0;
}

/* 纯函数：从 /proc/asound/cards 文本解析所有已插入的 USB-C 数字耳机声卡掩码（bit c 表示 card c，1..15） */
static inline unsigned int ao_parse_usb_cards_mask_from_proc(const char *cards_text)
{
    const char *p;
    int cur_card = -1;
    unsigned int mask = 0u;
    if (!cards_text || !cards_text[0]) return 0u;

    p = cards_text;
    while (*p) {
        const char *eol = p;
        while (*eol && *eol != '\n') eol++;

        /* 新卡头行格式如：" 1 [Audio          ]: USB-Audio - ..." */
        {
            const char *q = p;
            int has_digit = 0, num = 0;
            while (q < eol && (*q == ' ' || *q == '\t')) q++;
            while (q < eol && *q >= '0' && *q <= '9') {
                has_digit = 1;
                num = num * 10 + (*q - '0');
                q++;
            }
            if (has_digit && q < eol && (*q == ' ' || *q == '\t')) {
                while (q < eol && (*q == ' ' || *q == '\t')) q++;
                if (q < eol && *q == '[') {
                    cur_card = num;
                }
            }
        }

        if (cur_card >= 1 && cur_card <= 15) {
            const char *s;
            for (s = p; s + 2 < eol; s++) {
                char c0 = (s[0] >= 'A' && s[0] <= 'Z') ? (char)(s[0] + 32) : s[0];
                char c1 = (s[1] >= 'A' && s[1] <= 'Z') ? (char)(s[1] + 32) : s[1];
                char c2 = (s[2] >= 'A' && s[2] <= 'Z') ? (char)(s[2] + 32) : s[2];
                if (c0 == 'u' && c1 == 's' && c2 == 'b') {
                    mask |= (1u << (unsigned)cur_card);
                    break;
                }
            }
        }

        p = (*eol == '\n') ? (eol + 1) : eol;
    }
    return mask;
}

/* 纯函数：从 /proc/asound/cards 文本解析首个已插入的 USB-C 数字耳机声卡号（>=1）；无则返回 -1 */
static inline int ao_parse_usb_card_from_proc(const char *cards_text)
{
    unsigned int mask = ao_parse_usb_cards_mask_from_proc(cards_text);
    int c;
    for (c = 1; c <= 15; c++) {
        if (mask & (1u << (unsigned)c)) return c;
    }
    return -1;
}

/* 纯函数：根据 /sys/class/sound/card<c> 的 readlink 目标判断是否为 USB/外置数字耳机声卡。
 * RV1106 内核（A6 Pro / A7）关闭了 CONFIG_SND_PROC_FS，/proc/asound/* 根本不存在，
 * 官方 libydhal_audio.so.2.0 依赖 /sys/class/sound/card1 探测数字耳机：
 * 1) link_target 含 "usb"（不区分大小写）一律判定为 USB 声卡（三机型通用）；
 * 2) 若 allow_non_internal!=0（无蓝牙栈的单内置声卡机型如 A6 Pro），排除内置 acodec/hdmi/spdif/loopback 后即判定为外置耳机。 */
static inline int ao_is_sysfs_usb_sound_link(const char *link_target, int allow_non_internal)
{
    const char *p;
    if (link_target && link_target[0]) {
        for (p = link_target; p[0] && p[1] && p[2]; p++) {
            char c0 = (p[0] >= 'A' && p[0] <= 'Z') ? (char)(p[0] + 32) : p[0];
            char c1 = (p[1] >= 'A' && p[1] <= 'Z') ? (char)(p[1] + 32) : p[1];
            char c2 = (p[2] >= 'A' && p[2] <= 'Z') ? (char)(p[2] + 32) : p[2];
            if (c0 == 'u' && c1 == 's' && c2 == 'b') return 1;
        }
        if (!allow_non_internal) return 0;
        for (p = link_target; *p; p++) {
            char buf[9];
            int k;
            for (k = 0; k < 8 && p[k]; k++) {
                buf[k] = (p[k] >= 'A' && p[k] <= 'Z') ? (char)(p[k] + 32) : p[k];
            }
            buf[k] = '\0';
            if ((k >= 6 && buf[0]=='a'&&buf[1]=='c'&&buf[2]=='o'&&buf[3]=='d'&&buf[4]=='e'&&buf[5]=='c') ||
                (k >= 4 && buf[0]=='h'&&buf[1]=='d'&&buf[2]=='m'&&buf[3]=='i') ||
                (k >= 5 && buf[0]=='s'&&buf[1]=='p'&&buf[2]=='d'&&buf[3]=='i'&&buf[4]=='f') ||
                (k >= 8 && buf[0]=='l'&&buf[1]=='o'&&buf[2]=='o'&&buf[3]=='p'&&buf[4]=='b'&&buf[5]=='a'&&buf[6]=='c'&&buf[7]=='k')) {
                return 0;
            }
        }
        return 1;
    }
    return allow_non_internal ? 1 : 0;
}

/* 纯函数：根据当前音频路由与 BlueALSA 协商采样率决定目标输出采样率。
 * - A7/A7p 蓝牙 A2DP 路径下，libydhal_audio 直写 bluealsa 原始管道且忽略 setRate()，
 *   优先采用 D-Bus 查询到的 Sampling（典型 48000），不可得时默认 48000（对齐官方 CloudMusic）。
 * - Type-C 数字耳机优先 48000 Hz（大多数 USB DAC 默认 48 kHz）。
 * - 内置扬声器保持 req_rate（默认 44100）。 */
static inline int ao_target_rate_for_route(int route, int req_rate, int bt_negotiated_rate)
{
    if (route == AO_ROUTE_BT) {
        if (bt_negotiated_rate >= 8000 && bt_negotiated_rate <= 96000) {
            return bt_negotiated_rate;
        }
        return 48000;
    }
    if (route == AO_ROUTE_WIRED_USB) {
        return 48000;
    }
    return req_rate > 0 ? req_rate : 44100;
}

/* 纯函数：决定软件墙钟 pacer 需要休眠的毫秒数。
 * 真实音频设备（bluealsa 阻塞管道 / tinyalsa pcm_writei）本身由硬件/asrsync 阻塞背压：
 * - ao_ok == 0（无硬件设备占位播）时严格按 80ms headroom 限速；
 * - ao_ok != 0 时不与硬件时钟/BlueALSA 晶振打架，仅在连续快速返回（非阻塞异常/假写）且
 *   领先超过 1200ms 时触发兜底休眠，避免飞速快进。 */
static inline int ao_compute_soft_pace_sleep_ms(int ao_ok, int64_t media_elapsed_ms,
                                                int64_t wall_elapsed_ms,
                                                int64_t last_write_dt_ms,
                                                int *fast_write_streak)
{
    int64_t lead;
    if (!ao_ok) {
        if (fast_write_streak) *fast_write_streak = 0;
        lead = media_elapsed_ms - wall_elapsed_ms - 80;
        return lead > 0 ? (int)lead : 0;
    }
    if (fast_write_streak) {
        if (last_write_dt_ms <= 1) {
            if (*fast_write_streak < 1000) (*fast_write_streak)++;
        } else {
            *fast_write_streak = 0;
        }
        if (*fast_write_streak < 16) return 0;
    } else {
        return 0;
    }
    lead = media_elapsed_ms - wall_elapsed_ms - 1200;
    return lead > 0 ? (int)lead : 0;
}

/* 软件增益（0..100%），供 JS 侧把系统音量下推给原生（T1.6）。 */
void ao_set_volume_percent(int percent);
int ao_last_error(void);

/* 读系统音量（0..100，来自 vctl 共享内存）；不可用返回 -1。 */
int ao_system_volume(void);

/* 纯函数：从 vctl 共享内存 6 个 uint32 字中提取系统音量（含 A7P 槽位偏移与防误静音兜底）。 */
static inline int ao_select_vctl_volume(const uint32_t words[6], int seen_nonzero)
{
    uint32_t v;
    int i;
    if (!words) return -1;
    v = words[1];
    if (v > 100u) return -1;
    if (v > 0u) return (int)v;
    if (seen_nonzero) return 0;
    for (i = 2; i < 6; i++) {
        if (words[i] >= 1u && words[i] <= 100u) return (int)words[i];
    }
    return -1;
}

/* 多槽位追踪版：words[1..5] 分别对应扬声器/有线耳机/蓝牙等输出设备音量，
 * 任一合法槽位发生变化时立即切到该槽位，解决切耳机/蓝牙后下拉调音量失灵。 */
static inline int ao_select_vctl_volume_tracked(const uint32_t words[6],
                                                uint32_t prev_words[6],
                                                int *has_prev,
                                                int *active_slot,
                                                int *seen_nonzero)
{
    int i, slot;
    if (!words || !prev_words || !has_prev || !active_slot || !seen_nonzero) return -1;

    if (!*has_prev) {
        slot = -1;
        if (words[1] >= 1u && words[1] <= 100u) {
            slot = 1;
            *seen_nonzero = 1;
        } else if (words[1] == 0u && *seen_nonzero) {
            slot = 1;
        } else {
            for (i = 2; i < 6; i++) {
                if (words[i] >= 1u && words[i] <= 100u) {
                    slot = i;
                    *seen_nonzero = 1;
                    break;
                }
            }
        }
        for (i = 0; i < 6; i++) prev_words[i] = words[i];
        *has_prev = 1;
        *active_slot = slot;
        return (slot >= 1 && slot < 6 && words[slot] <= 100u) ? (int)words[slot] : -1;
    }

    /* 检测哪个输出设备的槽位刚刚被系统音量条改写 */
    for (i = 1; i < 6; i++) {
        if (words[i] != prev_words[i] && words[i] <= 100u) {
            *active_slot = i;
            if (words[i] > 0u) *seen_nonzero = 1;
            break;
        }
    }
    for (i = 0; i < 6; i++) prev_words[i] = words[i];

    slot = *active_slot;
    if (slot >= 1 && slot < 6 && words[slot] <= 100u) {
        if (words[slot] > 0u) {
            *seen_nonzero = 1;
            return (int)words[slot];
        }
        return *seen_nonzero ? 0 : -1;
    }
    return ao_select_vctl_volume(words, *seen_nonzero);
}

/* 路由感知版 vctl 音量选择：
 * 1) 内置扬声器(AO_ROUTE_SPK)：严格只信 words[1]（spk_volume），静音 0 绝不回退读取外设槽位；
 * 2) Type-C 数字耳机(AO_ROUTE_WIRED_USB)：严格直读 words[4]（dhs_volume，经 A6P/A7/A7p HAL 反汇编确认），
 *    避免扬声器静音(words[1]==0) 时插入有线耳机被错误静音；
 * 3) 蓝牙(AO_ROUTE_BT)：直读 words[5]（bt_volume，经 A7/A7p HAL 反汇编确认），绝不误读扬声器 words[1]。 */
static inline int ao_select_vctl_volume_for_route(int route,
                                                  const uint32_t words[6],
                                                  uint32_t prev_words[6],
                                                  int *has_prev,
                                                  int *active_slot,
                                                  int *seen_nonzero)
{
    int i;
    if (!words || !prev_words || !has_prev || !active_slot || !seen_nonzero) return -1;
    if (route == AO_ROUTE_SPK && words[1] <= 100u) {
        for (i = 0; i < 6; i++) prev_words[i] = words[i];
        *has_prev = 1;
        *active_slot = 1;
        if (words[1] > 0u) *seen_nonzero = 1;
        return (int)words[1];
    }
    if (route == AO_ROUTE_WIRED_USB && words[4] <= 100u) {
        for (i = 0; i < 6; i++) prev_words[i] = words[i];
        *has_prev = 1;
        *active_slot = 4;
        if (words[4] > 0u) *seen_nonzero = 1;
        return (int)words[4];
    }
    if (route == AO_ROUTE_BT && words[5] <= 100u) {
        for (i = 0; i < 6; i++) prev_words[i] = words[i];
        *has_prev = 1;
        *active_slot = 5;
        if (words[5] > 0u) *seen_nonzero = 1;
        return (int)words[5];
    }
    return ao_select_vctl_volume_tracked(words, prev_words, has_prev, active_slot, seen_nonzero);
}

/* 纯函数：HOST(YAudioModule -> libydhal_audio/BlueALSA) 路径下是否还需要软件再缩放 PCM。
 * 当系统提供 YVolumeModule（A7/Y09/A7p 完整固件）时，HAL 与 BlueALSA 内部已按当前真实外设槽位
 * （扬声器/3.5mm/模拟Type-C/蓝牙）原生执行音量衰减，外层再做 software scale 会导致双重衰减并在
 * 扬声器静音(words[1]==0) 时把模拟耳机/蓝牙清零。 */
static inline int ao_host_needs_sw_scale(int has_yvol)
{
    return has_yvol ? 0 : 1;
}

/* 纯函数：仲裁系统音量(sys_vol)与应用内手势手动音量(manual_vol)。
 * 1) 手势设完音量后若系统音量未从 sys_at_manual 变化，始终优先执行 manual_vol；
 * 2) 一旦系统下拉/物理键改了音量（sys_vol != sys_at_manual），立刻交回系统音量并置 clear_manual=1。 */
static inline int ao_resolve_gain_percent(int sys_vol, int manual_vol, int sys_at_manual, int *clear_manual)
{
    if (clear_manual) *clear_manual = 0;
    if (manual_vol >= 0) {
        if (sys_vol >= 0 && sys_at_manual >= 0 && sys_vol != sys_at_manual) {
            if (clear_manual) *clear_manual = 1;
            return sys_vol;
        }
        return manual_vol;
    }
    return sys_vol;
}

/* M0 自检音：1 kHz 方波，duration_ms 毫秒，44100/16bit/立体声。
 * 返回 0 成功；<0 失败（-1 未打开 / -2 打开失败 / -3 写失败）。M4 前移除。 */
int ao_selftest_tone(int duration_ms);

/* M0 诊断：枚举并打印所有 volume 类混音器控件的当前值（tag 用于区分采样时刻）。
 * 用于定位"系统音量条改的到底是哪个控件"。返回找到的控件数，<0 为错误。 */
int ao_volume_dump(const char *tag);

/* M0 诊断：逐个尝试常见 PCM 设备名（default/speaker/spk_softvol/plughw:1,0/hw:1,0/hw:0,0），
 * 打印每个的 snd_pcm_open 返回码。用于定位"能走系统 softvol 的通路"。 */
int ao_probe_devices(void);

/* 异步自检音：在独立线程里播放 duration_ms 毫秒，立即返回（不阻塞 JS 线程），
 * 便于播放期间轮询音量控件值（T1.6 音量归因诊断）。返回 0 已启动，<0 失败。 */
int ao_selftest_tone_async(int duration_ms);

#endif /* PLAYER_AUDIO_OUT_H */
