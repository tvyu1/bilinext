#ifndef UI_LVGL_FONT_ATLAS_H
#define UI_LVGL_FONT_ATLAS_H

#ifndef HOST_TEST
#include "lvgl.h"
const lv_font_t *fa_get(int px);
#endif

int fa_cache_bytes(void);
int fa_set_budget(int bytes); /* 默认 2 MB */

#endif /* UI_LVGL_FONT_ATLAS_H */
