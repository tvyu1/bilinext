#include "bridge/probe.h"
#include "common/json_lite.h"

#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/fb.h>

/* 默认路径（实测：设备上 cfg.json 存在；fb0 与 sysfs 均可读，见 tools/toolchain.lock.md） */
#define DEFAULT_CFG_PATH   "/etc/miniapp/resources/cfg.json"
#define DEFAULT_FB_DEV     "/dev/fb0"
#define DEFAULT_FB_SYSFS   "/sys/class/graphics/fb0/virtual_size"

/* 兜底默认旋转角（90/270 需互换宽高；Y09 实测 270） */
#define FALLBACK_DIR 270

static const char *g_cfg_path = DEFAULT_CFG_PATH;
static const char *g_fb_dev = DEFAULT_FB_DEV;
static const char *g_fb_sysfs = DEFAULT_FB_SYSFS;

void probe_set_paths(const char *cfg_path, const char *fb_dev, const char *fb_sysfs)
{
    g_cfg_path = cfg_path ? cfg_path : DEFAULT_CFG_PATH;
    g_fb_dev = fb_dev ? fb_dev : DEFAULT_FB_DEV;
    g_fb_sysfs = fb_sysfs ? fb_sysfs : DEFAULT_FB_SYSFS;
}

/* 只读打开读取整个小文件（C-23：绝不写系统分区） */
static int read_text(const char *path, char *buf, int cap)
{
    int fd, n;

    if (!path || !buf || cap <= 1) return -1;
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    n = (int)read(fd, buf, (size_t)(cap - 1));
    close(fd);
    if (n <= 0) return -1;
    buf[n] = 0;
    return 0;
}

/* 第一级：cfg.json（screen.width/height 已是逻辑值，无需旋转） */
static int probe_from_cfg(DisplayInfo *di, int *dir_hint)
{
    char buf[4096];
    int w = 0, h = 0, dir = 0, bpp = 0;

    if (read_text(g_cfg_path, buf, (int)sizeof buf) != 0) return -1;
    if (json_lite_get_int(buf, "width", &w) != 0) return -1;
    if (json_lite_get_int(buf, "height", &h) != 0) return -1;
    if (w <= 0 || h <= 0) return -1;

    if (json_lite_get_int(buf, "direction", &dir) == 0) *dir_hint = dir;
    di->w = w;
    di->h = h;
    di->bpp = (json_lite_get_int(buf, "bpp", &bpp) == 0 && bpp > 0) ? bpp : 16;
    di->source = 0;
    return 0;
}

/* 物理值 -> 逻辑值：dir 为 90/270 时宽高互换（宿主做软旋转，C-04） */
static void apply_rotation(DisplayInfo *di, int phys_w, int phys_h, int dir)
{
    if (dir == 90 || dir == 270) {
        di->w = phys_h;
        di->h = phys_w;
    } else {
        di->w = phys_w;
        di->h = phys_h;
    }
    di->dir = dir;
    di->bpp = 16;
    di->source = 1;
}

/* 第二级 A：/dev/fb0 的 FBIOGET_VSCREENINFO（只读，不做任何写 ioctl） */
static int probe_from_fb_ioctl(DisplayInfo *di, int dir_hint)
{
    struct fb_var_screeninfo vi;
    int fd, rc;

    fd = open(g_fb_dev, O_RDONLY);
    if (fd < 0) return -1;
    memset(&vi, 0, sizeof vi);
    rc = ioctl(fd, FBIOGET_VSCREENINFO, &vi);
    close(fd);
    if (rc != 0) return -1;
    if (vi.xres <= 0 || vi.yres <= 0) return -1;

    apply_rotation(di, (int)vi.xres, (int)vi.yres, (dir_hint > 0) ? dir_hint : FALLBACK_DIR);
    return 0;
}

/* 第二级 B：sysfs virtual_size（格式 "W,H"，物理值）——ioctl 不可用时的退路 */
static int probe_from_fb_sysfs(DisplayInfo *di, int dir_hint)
{
    char buf[64];
    int w = 0, h = 0, i = 0, n = 0;

    if (read_text(g_fb_sysfs, buf, (int)sizeof buf) != 0) return -1;
    /* 解析 "<W>,<H>"，容忍前后空白 */
    for (i = 0; buf[i] == ' ' || buf[i] == '\t'; i++) { }
    while (buf[i] >= '0' && buf[i] <= '9') { w = w * 10 + (buf[i] - '0'); i++; n++; }
    if (n == 0) return -1;
    if (buf[i] != ',' && buf[i] != 'x' && buf[i] != ' ') return -1;
    i++;
    n = 0;
    while (buf[i] >= '0' && buf[i] <= '9') { h = h * 10 + (buf[i] - '0'); i++; n++; }
    if (n == 0 || w <= 0 || h <= 0) return -1;

    apply_rotation(di, w, h, (dir_hint > 0) ? dir_hint : FALLBACK_DIR);
    return 0;
}

int probe_display(DisplayInfo *out)
{
    DisplayInfo di;
    int dir_hint = 0;

    if (!out) return -1;

    memset(&di, 0, sizeof di);
    di.bpp = 16;
    di.dir = FALLBACK_DIR;
    di.source = 3;

    if (probe_from_cfg(&di, &dir_hint) == 0) {
        di.dir = (dir_hint > 0) ? dir_hint : FALLBACK_DIR;
        *out = di;
        return 0;
    }
    if (probe_from_fb_ioctl(&di, dir_hint) == 0) { *out = di; return 0; }
    if (probe_from_fb_sysfs(&di, dir_hint) == 0) { *out = di; return 0; }

    /* 兜底：三级全失败。C-06 允许的唯一字面量位置——本文件里只有这里的 640/172。 */
    di.w = 640;
    di.h = 172;
    di.bpp = 16;
    di.dir = FALLBACK_DIR;
    di.source = 3;
    *out = di;
    return 0;
}
