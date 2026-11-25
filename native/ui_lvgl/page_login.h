#ifndef UI_LVGL_PAGE_LOGIN_H
#define UI_LVGL_PAGE_LOGIN_H

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_login_create(lv_obj_t *parent);
void      page_login_destroy(void);
void      page_login_tick(void);
#endif

#endif /* UI_LVGL_PAGE_LOGIN_H */
