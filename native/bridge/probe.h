#ifndef BRIDGE_PROBE_H
#define BRIDGE_PROBE_H

/*
 * 显示分辨率三级探测（T1.1；追溯 C-06 禁硬编码分辨率、C-13 canvas 尺寸锁定、C-15 单包双机型）。
 *
 * 探测顺序（前一级失败才降级）：
 *   0 = cfg.json  /etc/miniapp/resources/cfg.json 的 screen.width/height/direction（最权威）
 *   1 = fb0       优先 FBIOGET_VSCREENINFO；ioctl 不可用时退回 sysfs virtual_size
 *                 （/sys/class/graphics/fb0/virtual_size，格式 "W,H"，物理值需按 dir 旋转换算）
 *   3 = fallback  最后兜底（Y09 实测值；C-06 允许的唯一字面量位置）
 * 2 = env 一级由 JS 侧（ui/src/utils/display.js）做交叉校验，原生不重复实现。
 */

typedef struct {
    int w;       /* 逻辑宽（已按 dir 旋转换算） */
    int h;       /* 逻辑高 */
    int bpp;     /* 位深，本机固定 16（C-04） */
    int dir;     /* 宿主软旋转角度，270 时物理宽高互换 */
    int source;  /* 0=cfg.json 1=fb0/sysfs 2=env(JS 侧) 3=fallback */
} DisplayInfo;

/* 0=成功（即使来自兜底也返回 0，并如实填 source）；-1=参数非法。 */
int probe_display(DisplayInfo *out);

/* 供宿主单测注入路径用（传 NULL 恢复默认）。 */
void probe_set_paths(const char *cfg_path, const char *fb_dev, const char *fb_sysfs);

#endif /* BRIDGE_PROBE_H */
