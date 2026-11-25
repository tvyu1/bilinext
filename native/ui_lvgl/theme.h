#ifndef UI_LVGL_THEME_H
#define UI_LVGL_THEME_H

#include <stdint.h>

#ifndef HOST_TEST
#include "lvgl.h"
#endif

enum {
    TH_BG = 0,
    TH_CARD,
    TH_BORDER,
    TH_ACCENT,
    TH_INFO,
    TH_COUNT
};

uint32_t th_rgb(int role);

#ifndef HOST_TEST
lv_color_t th_color(int role);
#endif

#endif /* UI_LVGL_THEME_H */
