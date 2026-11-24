#ifndef BRIDGE_CALIB_FRAME_H
#define BRIDGE_CALIB_FRAME_H

/*
 * 红框校准帧（T1.2）：往 BGRA8888 帧缓冲里画可直接判读的几何图案。
 *
 * 图案（颜色为显示色，缓冲内按 B,G,R,A 排列）：
 *   - 四边各 1px 贴边红框   -> 判读 1:1：任何拉伸/裁切都会让某条边缺失或变粗
 *   - 中心横竖白十字        -> 判读中心是否偏移（允许 ±1px）
 *   - 两条绿色对角线        -> 判读是否非等比拉伸（正确时为直线，无梯形/断口）
 * 背景为 #0D0E12（RGB）。
 *
 * 该帧仅用于 M0 验收；M4 前通过编译期开关移除（见 PLAN T1.2）。
 */

/* 0=成功；-1=参数非法（bgra 为空或宽高非正） */
int calib_frame_draw(unsigned char *bgra, int w, int h);

/* T1.4：在已有帧上标一个触摸落点十字（phase: 0=down 1=move 2=up）。
 * 颜色随 phase 变化，便于真机判读"按下/移动/抬起"是否都收到。
 * 注意：调用方通常先重画整帧再调用本函数，避免旧标记累积。 */
int calib_frame_mark(unsigned char *bgra, int w, int h, int x, int y, int phase);

/* 供单测/诊断：查询某个像素的 (b,g,r) 分量；越界返回 -1。 */
int calib_frame_get_px(const unsigned char *bgra, int w, int h, int x, int y,
                       int *b, int *g, int *r);

#endif /* BRIDGE_CALIB_FRAME_H */
