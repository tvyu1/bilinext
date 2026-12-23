#ifndef UI_LVGL_PAGE_LOGIN_H
#define UI_LVGL_PAGE_LOGIN_H

enum {
    LOGIN_VIEW_INFO = 0,
    LOGIN_VIEW_HIST = 1,
    LOGIN_VIEW_LATER = 2,
    LOGIN_VIEW_FAV_DIR = 3,
    LOGIN_VIEW_FAV_VID = 4,
    LOGIN_VIEW_CACHE = 5,
    LOGIN_VIEW_PGC = 6,
    LOGIN_VIEW_FOLLOW = 7,
    LOGIN_VIEW_ABOUT = 8,
    LOGIN_VIEW_SETTINGS = 9
};

void page_login_open_view(int view, int direct_from_home);
int  page_login_handle_back(void);
void page_login_submit_cookie(const char *raw_cookie);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_login_create(lv_obj_t *parent);
void      page_login_destroy(void);
void      page_login_tick(void);
#endif

#endif /* UI_LVGL_PAGE_LOGIN_H */
