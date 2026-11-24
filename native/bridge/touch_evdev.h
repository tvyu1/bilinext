#ifndef BRIDGE_TOUCH_EVDEV_H
#define BRIDGE_TOUCH_EVDEV_H

/*
 * 触摸兜底通路（T1.4 / gang.txt §3.2）：
 *   A 路径（首选）：JS 裸触摸事件 -> bili.feedTouch(x, y, phase)
 *   B 路径（兜底）：只读打开 /dev/input/event2，解析 slot 0 的 ABS_MT_* 事件
 *
 * 铁律（C-09）：**全程不调用 EVIOCGRAB**，绝不独占抓取；只 open(O_RDONLY) + ioctl(EVIOCGABS)。
 */

/* 归一化映射纯函数（宿主可单测，不依赖设备）：
 *   rawX/rawY  原始坐标；maxX/maxY  量程（EVIOCGABS 的 maximum）
 *   W/H        逻辑屏尺寸；输出逻辑坐标 lx/ly（已按量程方向决定是否旋转并 clamp）
 * 说明：maxX > maxY 视为与横向逻辑屏同向，直接等比映射；
 *       否则视为竖屏物理坐标，先 270° 旋转再映射。 */
void probe_map_touch(int rawX, int rawY, int maxX, int maxY,
                     int W, int H, int *lx, int *ly);

/* 触摸回调：phase 0=down 1=move 2=up */
typedef void (*touch_cb_t)(int lx, int ly, int phase, void *user);

/* 启动/停止只读触摸线程。返回 0 成功；-1 参数非法；-2 打不开设备；-3 取不到量程。 */
int  touch_start(int W, int H, touch_cb_t cb, void *user);
void touch_stop(void);

/* 诊断：最后一次触摸（B 路径）的坐标与相位；无事件时返回 0 并置 -1。 */
int  touch_last(int *lx, int *ly, int *phase);
/* 诊断：B 路径线程是否在运行。 */
int  touch_running(void);
/* 诊断：事件计数（down/move/up 合计），用于真机确认 B 路径是否真有数据。 */
unsigned touch_event_count(void);
/* 诊断：线程状态 0=未启动 1=打不开设备 2=取不到量程 3=运行中 */
int touch_status(void);
/* 诊断：量程与设备名（成功启动后有效） */
void touch_get_abs(int *maxX, int *maxY);

#endif /* BRIDGE_TOUCH_EVDEV_H */
