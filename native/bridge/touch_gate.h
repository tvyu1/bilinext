#ifndef BRIDGE_TOUCH_GATE_H
#define BRIDGE_TOUCH_GATE_H

/*
 * 原始 evdev 触控门控与原生顶部避让（topGuard）：
 * 1) 系统下拉菜单（SettingPanel）或系统输入法覆盖在应用上方时不触发 App.onHide()，
 *    通过 JS 侧 global.topPanelShowingStatusChanged / getTopPanelShowing() + kb.isPending()
 *    下发 blocked 状态，门控期间丢弃所有原始 evdev 坐标，解除后等抬手再放行。
 * 2) 原生 topGuard：从顶部禁区（ly < max(18, H*10%)）起手向下拖动时吞掉事件避免穿透，
 *    短按或横向拖动则按序补发按下点，确保顶栏「返回 / 全屏」按钮在各机型均灵敏可点。
 */

typedef struct {
    int blocked;
    int wait_release;
    int finger_down;
    int top_guard;
    int top_pending;
    int top_x0;
    int top_y0;
} TouchGate;

static inline void touch_gate_reset(TouchGate *g)
{
    if (!g) return;
    g->blocked = 0;
    g->wait_release = 0;
    g->finger_down = 0;
    g->top_guard = 0;
    g->top_pending = 0;
    g->top_x0 = 0;
    g->top_y0 = 0;
}

/* 返回 1 表示发生 0->1 门控开启（调用方应立刻取消 LVGL 中正在进行的手势/点击） */
static inline int touch_gate_set_blocked(TouchGate *g, int blocked)
{
    int next = blocked ? 1 : 0;
    int prev;
    if (!g) return 0;
    prev = g->blocked;
    g->blocked = next;
    if (next) {
        g->top_guard = 0;
        g->top_pending = 0;
        if (g->finger_down) g->wait_release = 1;
        return prev ? 0 : 1;
    }
    if (prev && !next) {
        /* 面板刚关闭时若手指仍按在屏幕上，等到本次抬手后再恢复转发 */
        if (g->finger_down) g->wait_release = 1;
    }
    return 0;
}

/*
 * 过滤单条 evdev 逻辑触控事件（touch_evdev 约定 phase=1 表示按下/移动，phase=2 表示抬起）。
 * 返回输出事件个数（0=丢弃，1=单条转发，2=先补发缓冲按下点再转发当前事件）。
 */
static inline int touch_gate_filter(TouchGate *g, int lx, int ly, int phase, int H,
                                    int out_x[2], int out_y[2], int out_phase[2])
{
    int is_down = (phase == 0 || phase == 1) ? 1 : 0;
    int prev_down;
    int guard_h;

    if (!g || !out_x || !out_y || !out_phase) return 0;
    prev_down = g->finger_down;
    g->finger_down = is_down;

    if (g->blocked) {
        g->top_guard = 0;
        g->top_pending = 0;
        g->wait_release = is_down ? 1 : 0;
        return 0;
    }

    if (g->wait_release) {
        if (!is_down) g->wait_release = 0;
        return 0;
    }

    guard_h = (H > 0) ? ((H * 10) / 100) : 18;
    if (guard_h < 18) guard_h = 18;

    if (!prev_down && is_down) {
        g->top_guard = 0;
        g->top_pending = 0;
        if (ly < guard_h) {
            g->top_pending = 1;
            g->top_x0 = lx;
            g->top_y0 = ly;
            return 0;
        }
        out_x[0] = lx;
        out_y[0] = ly;
        out_phase[0] = 0;
        return 1;
    }

    if (is_down) {
        if (g->top_guard) return 0;
        if (g->top_pending) {
            int dx = lx - g->top_x0;
            int dy = ly - g->top_y0;
            int adx = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            if (dy >= 10 && dy > adx) {
                g->top_guard = 1;
                g->top_pending = 0;
                return 0;
            }
            if (adx >= 12 || ady >= 12) {
                g->top_pending = 0;
                out_x[0] = g->top_x0;
                out_y[0] = g->top_y0;
                out_phase[0] = 0;
                out_x[1] = lx;
                out_y[1] = ly;
                out_phase[1] = 1;
                return 2;
            }
            return 0;
        }
        out_x[0] = lx;
        out_y[0] = ly;
        out_phase[0] = 1;
        return 1;
    }

    /* 抬手 phase == 2 */
    if (g->top_guard) {
        g->top_guard = 0;
        g->top_pending = 0;
        return 0;
    }
    if (g->top_pending) {
        g->top_pending = 0;
        out_x[0] = g->top_x0;
        out_y[0] = g->top_y0;
        out_phase[0] = 0;
        out_x[1] = lx;
        out_y[1] = ly;
        out_phase[1] = 2;
        return 2;
    }

    out_x[0] = lx;
    out_y[0] = ly;
    out_phase[0] = 2;
    return 1;
}

#endif /* BRIDGE_TOUCH_GATE_H */
