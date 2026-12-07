#ifndef UI_LVGL_PAGE_SEARCH_H
#define UI_LVGL_PAGE_SEARCH_H

#include "ui_lvgl/pages.h"
#include "bili_sdk/api_search.h"

#include <stddef.h>
#include <stdint.h>

#define PG_SEARCH_MAX_RES 80

/* T3.5 / 搜索页重构：两态切换（发现态 ↔ 结果态）、历史记录、双列热搜、单列图文结果 */
int  pg_search_build(void);
void pg_search_destroy(void);
void pg_search_set_hot(const char **items, int n);
void pg_search_set_hot_terms(const char * const *labels, const char * const *kws, int n);
void pg_search_set_history(const char * const *items, int n);
void pg_search_set_suggest(const char * const *labels, const char * const *kws, int n);
void pg_search_set_results(const char **items, int n);
void pg_search_set_video_results(const HomeItem *items, int n);
void pg_search_set_query_state(const char *kw, const char *status);
void pg_search_set_default_kw(const char *show_name, const char *keyword);
void pg_search_set_pills(const char *header, const char * const *labels,
                         const char * const *kws, int n, int is_suggest);
void pg_search_set_typed_results(int kind, const BsSearchResultItem *items, int n,
                                 int append, int has_more, int sort_idx, const char *err);
int  pg_search_apply_cover(int idx, const uint8_t *bgra, int w, int h);
void pg_search_visible_range(int *first_out, int *last_out);
int  pg_search_has_cover(int idx);
void pg_search_show_discovery(int clear_kw);
void pg_search_reset_scroll(void);
void pg_search_restore_scroll(void);
void pg_search_tick(void);
int  page_search_handle_back(void);

/* 纯几何与格式化（HOST_TEST 可测） */
int  pg_search_rects(int *topH, int *leftW, int *rightW);
int  pg_search_row_metrics(int kind, int *rowH, int *thumbW, int *thumbH);
int  pg_search_format_count(int64_t val, char *out, size_t cap);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_search_create(lv_obj_t *parent);
#endif

#endif /* UI_LVGL_PAGE_SEARCH_H */
