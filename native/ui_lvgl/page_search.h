#ifndef UI_LVGL_PAGE_SEARCH_H
#define UI_LVGL_PAGE_SEARCH_H

#include "ui_lvgl/pages.h"

/* T3.5 本机搜索页（C-47 / C-36 / C-29） */
int  pg_search_build(void);
void pg_search_destroy(void);
void pg_search_set_hot(const char **items, int n);
void pg_search_set_history(const char **items, int n);
void pg_search_set_results(const char **items, int n);
void pg_search_set_video_results(const HomeItem *items, int n);
void pg_search_set_query_state(const char *kw, const char *status);
int  pg_search_rects(int *topH, int *leftW, int *rightW);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_search_create(lv_obj_t *parent);
#endif

#endif /* UI_LVGL_PAGE_SEARCH_H */
