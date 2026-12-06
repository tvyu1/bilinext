#ifndef UI_LVGL_GESTURE_H
#define UI_LVGL_GESTURE_H

#include "ui_lvgl/pages.h"
#include <stdint.h>

/* T3.6 手势层（C-36 / C-37 / C-10） */
int  gs_init(void);
void gs_set_bounds(int W, int H, int long_press_ms);
void gs_set_start_values(int bright, int vol);
void gs_set_hold_ms(int ms);
int  gs_handle(int x, int y, int phase, int dx, int dy, int64_t total_ms, GsResult *out);

#ifndef HOST_TEST
int  gs_indicator_draw(lv_obj_t *parent);
void gs_indicator_show(int is_bright, int val);
void gs_indicator_detach(void);
int  gs_indicator_visible(void);
#endif

#endif /* UI_LVGL_GESTURE_H */
