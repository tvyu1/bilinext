#ifndef UI_LVGL_PAGE_SEARCH_H
#define UI_LVGL_PAGE_SEARCH_H

#include "ui_lvgl/pages.h"
#include "bili_sdk/api_search.h"

/* T3.5 / P1 本机搜索页：热搜/默认词/联想/分类排序翻页/直达 */
int  pg_search_build(void);
void pg_search_destroy(void);
void pg_search_set_hot(const char **items, int n);
void pg_search_set_history(const char **items, int n);
void pg_search_set_results(const char **items, int n);
void pg_search_set_video_results(const HomeItem *items, int n);
void pg_search_set_query_state(const char *kw, const char *status);
void pg_search_set_default_kw(const char *show_name, const char *keyword);
void pg_search_set_pills(const char *header, const char * const *labels,
                         const char * const *kws, int n, int is_suggest);
void pg_search_set_typed_results(int kind, const BsSearchResultItem *items, int n,
                                 int append, int has_more, int sort_idx, const char *err);
int  pg_search_rects(int *topH, int *leftW, int *rightW);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_search_create(lv_obj_t *parent);
#endif

#endif /* UI_LVGL_PAGE_SEARCH_H */
