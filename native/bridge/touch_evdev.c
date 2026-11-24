#include "bridge/touch_evdev.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* 设备节点：实测 /dev/input/by-path/hyn_ts 指向 event2（cfg.json 的 device.tp 也指向它） */
#define TOUCH_DEV_DEFAULT "/dev/input/event2"
#define TOUCH_DEV_NAME    "/dev/input/by-path/hyn_ts"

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

static int open_touch(void)
{
    int fd = open(TOUCH_DEV_NAME, O_RDONLY | O_NONBLOCK);   /* 只读，绝不 EVIOCGRAB（C-09） */
    if (fd < 0) fd = open(TOUCH_DEV_DEFAULT, O_RDONLY | O_NONBLOCK);
    return fd;
}

static void *touch_thread(void *arg)
{
    struct input_event ev;
    struct pollfd pfd;
    int fd = open_touch();
    int cur_slot = 0;
    int has_down = 0;
    int px = -1, py = -1;
    int lx = 0, ly = 0;

    (void)arg;
    if (fd < 0) { g_status = 1; return NULL; }

    if (read_abs_max(fd, ABS_MT_POSITION_X, &g_maxX) != 0) {
        if (read_abs_max(fd, ABS_X, &g_maxX) != 0) { close(fd); return NULL; }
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
                    else if (ev.code == ABS_MT_TRACKING_ID) has_down = (ev.value >= 0);
                }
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
