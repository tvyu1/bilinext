#include "bridge/touch_evdev.h"
#include "common/json_lite.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* 设备节点解析链：cfg.json(device.tp) -> hyn_ts(Y09) -> axs_ts(A6PRO) -> event2 */
#define TOUCH_CFG_DEFAULT "/etc/miniapp/resources/cfg.json"
#define TOUCH_DEV_HYN     "/dev/input/by-path/hyn_ts"
#define TOUCH_DEV_AXS     "/dev/input/by-path/axs_ts"
#define TOUCH_DEV_DEFAULT "/dev/input/event2"

static const char *g_cfg_path = TOUCH_CFG_DEFAULT;
static const char *g_dev0 = TOUCH_DEV_HYN;
static const char *g_dev1 = TOUCH_DEV_AXS;
static const char *g_dev2 = TOUCH_DEV_DEFAULT;
static char g_dev_path[128];

static pthread_t g_thr;
static int g_running;
static volatile int g_stop;
static touch_cb_t g_cb;
static void *g_user;
static int g_W, g_H;
static int g_maxX, g_maxY;
static unsigned g_events;
static volatile int g_status;
static int g_last_lx = -1, g_last_ly = -1, g_last_phase = -1;

void probe_map_touch(int rawX, int rawY, int maxX, int maxY, int W, int H, int *lx, int *ly)
{
    if (!lx || !ly) return;
    if (maxX <= 0 || maxY <= 0 || W <= 0 || H <= 0) {
        *lx = 0;
        *ly = 0;
        return;
    }

    if (maxX > maxY) {
        /* 与横向逻辑屏同向：直接等比映射 */
        *lx = (int)((long)rawX * W / maxX);
        *ly = (int)((long)rawY * H / maxY);
    } else {
        /* 竖屏物理坐标：先 270° 旋转再映射 */
        *lx = (int)((long)rawY * W / maxY);
        *ly = (int)((long)(maxX - rawX) * H / maxX);
    }

    if (*lx < 0) *lx = 0;
    if (*lx >= W) *lx = W - 1;
    if (*ly < 0) *ly = 0;
    if (*ly >= H) *ly = H - 1;
}

static int read_abs_max(int fd, unsigned long axis, int *out)
{
    struct input_absinfo ai;

    memset(&ai, 0, sizeof ai);
    if (ioctl(fd, EVIOCGABS(axis), &ai) != 0) return -1;
    *out = (int)ai.maximum;
    return (*out > 0) ? 0 : -1;
}

void touch_set_paths(const char *cfg_path, const char *dev0, const char *dev1, const char *dev2)
{
    g_cfg_path = cfg_path ? cfg_path : TOUCH_CFG_DEFAULT;
    g_dev0 = dev0 ? dev0 : TOUCH_DEV_HYN;
    g_dev1 = dev1 ? dev1 : TOUCH_DEV_AXS;
    g_dev2 = dev2 ? dev2 : TOUCH_DEV_DEFAULT;
}

static int read_cfg_tp(char *out, int cap)
{
    char buf[4096];
    int fd;
    ssize_t n;

    if (!out || cap <= 1 || !g_cfg_path || !g_cfg_path[0]) return -1;
    out[0] = 0;

    fd = open(g_cfg_path, O_RDONLY);
    if (fd < 0) return -1;
    n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = 0;

    if (json_lite_get_str(buf, "tp", out, cap) != 0 || out[0] != '/') {
        out[0] = 0;
        return -1;
    }
    return 0;
}

#define TP_ABS_WORDS ((ABS_MAX + 8 * sizeof(unsigned long)) / (8 * sizeof(unsigned long)))

static int tp_has_abs_bit(const unsigned long *bits, unsigned bit)
{
    return (bits[bit / (8 * sizeof(unsigned long))] &
            (1UL << (bit % (8 * sizeof(unsigned long))))) != 0;
}

static int tp_is_touch_fd(int fd)
{
    unsigned long ev[2] = { 0, 0 };
    unsigned long abs[TP_ABS_WORDS];
    char name[64] = { 0 };

    if (ioctl(fd, EVIOCGBIT(0, sizeof ev), ev) < 0) return 0;
    if (!(ev[0] & (1UL << EV_ABS))) return 0;
    memset(abs, 0, sizeof abs);
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0) return 0;
    if (!tp_has_abs_bit(abs, ABS_X) && !tp_has_abs_bit(abs, ABS_MT_POSITION_X)) return 0;
    if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) >= 0) {
        if (strstr(name, "pwrkey") || strstr(name, "gpio-keys") ||
            strstr(name, "headphone") || strstr(name, "Headphone") ||
            strstr(name, "fake-keys")) {
            return 0;
        }
    }
    return 1;
}

static int open_touch_resolved(char *opened_path, int path_cap)
{
    char cfg_tp[128];
    const char *cands[4];
    int nc = 0;

    if (opened_path && path_cap > 0) opened_path[0] = 0;
    if (read_cfg_tp(cfg_tp, (int)sizeof cfg_tp) == 0) cands[nc++] = cfg_tp;
    cands[nc++] = g_dev0;
    cands[nc++] = g_dev1;
    cands[nc++] = g_dev2;

    for (int i = 0; i < nc; i++) {
        const char *p = cands[i];
        int dup = 0;
        if (!p || !p[0]) continue;
        for (int j = 0; j < i; j++) {
            if (cands[j] && strcmp(cands[j], p) == 0) { dup = 1; break; }
        }
        if (dup) continue;

        int fd = open(p, O_RDONLY | O_NONBLOCK);   /* 只读，绝不 EVIOCGRAB（C-09） */
        if (fd >= 0) {
            if (opened_path && path_cap > 0) snprintf(opened_path, (size_t)path_cap, "%s", p);
            return fd;
        }
    }

    /* 兜底能力枚举：当 cfg.json 与预设 by-path 均不匹配时扫描 event0..15 查找触摸屏 */
    for (int i = 0; i < 16; i++) {
        char ep[32];
        snprintf(ep, sizeof ep, "/dev/input/event%d", i);
        int fd = open(ep, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        if (tp_is_touch_fd(fd)) {
            if (opened_path && path_cap > 0) snprintf(opened_path, (size_t)path_cap, "%s", ep);
            return fd;
        }
        close(fd);
    }
    return -1;
}

static int open_touch(void)
{
    return open_touch_resolved(g_dev_path, (int)sizeof g_dev_path);
}

int touch_resolve_device_path(char *out, int cap)
{
    int fd;
    if (!out || cap <= 1) return -1;
    fd = open_touch_resolved(out, cap);
    if (fd < 0) return -1;
    close(fd);
    return 0;
}

const char *touch_device_path(void)
{
    return g_dev_path;
}

static void *touch_thread(void *arg)
{
    struct input_event ev;
    struct pollfd pfd;
    int fd = open_touch();
    int cur_slot = 0;
    int has_down = 0;
    int seen_tracking_id = 0;
    int px = -1, py = -1;
    int lx = 0, ly = 0;

    (void)arg;
    if (fd < 0) { g_status = 1; return NULL; }

    if (read_abs_max(fd, ABS_MT_POSITION_X, &g_maxX) != 0) {
        if (read_abs_max(fd, ABS_X, &g_maxX) != 0) { close(fd); g_status = 2; return NULL; }
    }
    if (read_abs_max(fd, ABS_MT_POSITION_Y, &g_maxY) != 0) {
        if (read_abs_max(fd, ABS_Y, &g_maxY) != 0) { close(fd); g_status = 2; return NULL; }
    }
    g_status = 3;

    pfd.fd = fd;
    pfd.events = POLLIN;

    while (!g_stop) {
        int rc = poll(&pfd, 1, 200);          /* 200ms 超时用于周期性检查退出标志 */
        if (rc <= 0) continue;
        if (!(pfd.revents & POLLIN)) continue;

        for (;;) {
            ssize_t n = read(fd, &ev, sizeof ev);
            if (n != (ssize_t)sizeof ev) break;

            if (ev.type == EV_ABS) {
                if (ev.code == ABS_MT_SLOT) {
                    cur_slot = ev.value;      /* 只处理 slot 0：多点触摸在 M0 不参与 */
                } else if (cur_slot == 0) {
                    if (ev.code == ABS_MT_POSITION_X || ev.code == ABS_X) px = ev.value;
                    else if (ev.code == ABS_MT_POSITION_Y || ev.code == ABS_Y) py = ev.value;
                    else if (ev.code == ABS_MT_TRACKING_ID) {
                        seen_tracking_id = 1;
                        has_down = (ev.value >= 0);
                    }
                }
            } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH && !seen_tracking_id) {
                has_down = (ev.value != 0);
            } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
                if (px < 0 || py < 0) continue;
                probe_map_touch(px, py, g_maxX, g_maxY, g_W, g_H, &lx, &ly);
                g_events++;
                g_last_lx = lx;
                g_last_ly = ly;
                g_last_phase = has_down ? 1 : 2;
                if (g_cb) g_cb(lx, ly, has_down ? 1 : 2, g_user);
                if (!has_down) { px = -1; py = -1; }
            }
        }
    }

    close(fd);
    return NULL;
}

int touch_start(int W, int H, touch_cb_t cb, void *user)
{
    if (W <= 0 || H <= 0 || !cb) return -1;
    if (g_running) return 0;                  /* 幂等 */

    g_W = W;
    g_H = H;
    g_cb = cb;
    g_user = user;
    g_stop = 0;
    g_events = 0;

    if (pthread_create(&g_thr, NULL, touch_thread, NULL) != 0) return -2;
    g_running = 1;
    return 0;
}

void touch_stop(void)
{
    if (!g_running) return;
    g_stop = 1;                               /* 置标志 + join，不强制 cancel */
    pthread_join(g_thr, NULL);
    g_running = 0;
    g_cb = NULL;
    g_status = 0;
    g_dev_path[0] = 0;
}

int touch_status(void)
{
    return g_status;
}

int touch_last(int *lx, int *ly, int *phase)
{
    if (g_last_lx < 0) return 0;
    if (lx) *lx = g_last_lx;
    if (ly) *ly = g_last_ly;
    if (phase) *phase = g_last_phase;
    return 1;
}

int touch_running(void)
{
    return g_running;
}

unsigned touch_event_count(void)
{
    return g_events;
}

void touch_get_abs(int *maxX, int *maxY)
{
    if (maxX) *maxX = g_maxX;
    if (maxY) *maxY = g_maxY;
}
