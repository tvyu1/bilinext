#include "ui_lvgl/page_search.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/theme.h"

#include <string.h>

#ifndef HOST_TEST
static lv_obj_t *g_search_root = NULL;
static lv_obj_t *g_hot_box = NULL;
static lv_obj_t *g_res_list = NULL;
#endif

int pg_search_rects(int *topH, int *leftW, int *rightW)
{
    const LayoutMetrics *m = lm_get();
    if (!topH || !leftW || !rightW || m->W <= 0 || m->H <= 0) return -1;
    *topH = m->topH;
    *leftW = (m->W * 55) / 100;
    *rightW = m->W - *leftW;
    return 0;
}

void pg_search_set_hot(const char **items, int n)
{
#ifndef HOST_TEST
    if (!g_hot_box || !items || n <= 0) return;
    lv_obj_clean(g_hot_box);
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        lv_obj_t *b = lv_button_create(g_hot_box);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, items[i]);
    }
#else
    (void)items; (void)n;
#endif
}

void pg_search_set_history(const char **items, int n)
{
    (void)items; (void)n;
}

void pg_search_set_results(const char **items, int n)
{
#ifndef HOST_TEST
    if (!g_res_list) return;
    lv_obj_clean(g_res_list);
    if (!items || n <= 0) return;
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        lv_obj_t *l = lv_label_create(g_res_list);
        lv_label_set_text(l, items[i]);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
    }
#else
    (void)items; (void)n;
#endif
}

#ifndef HOST_TEST
lv_obj_t *page_search_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_search_root = root;
    lv_obj_set_style_bg_color(root, th_color(TH_BG), 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);

    lv_obj_t *bar = lv_obj_create(root);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, m->W, topH);
    lv_obj_set_style_bg_color(bar, th_color(TH_CARD), 0);
    lv_obj_set_style_border_width(bar, 0, 0);

    int bodyH = m->H - topH;
    g_hot_box = lv_obj_create(root);
    lv_obj_set_pos(g_hot_box, 0, topH);
    lv_obj_set_size(g_hot_box, leftW, bodyH);
    lv_obj_set_style_bg_color(g_hot_box, th_color(TH_BG), 0);
    lv_obj_set_style_border_width(g_hot_box, 0, 0);
    lv_obj_set_flex_flow(g_hot_box, LV_FLEX_FLOW_ROW_WRAP);

    g_res_list = lv_obj_create(root);
    lv_obj_set_pos(g_res_list, leftW, topH);
    lv_obj_set_size(g_res_list, rightW, bodyH);
    lv_obj_set_style_bg_color(g_res_list, th_color(TH_CARD), 0);
    lv_obj_set_style_border_width(g_res_list, 0, 0);
    lv_obj_set_flex_flow(g_res_list, LV_FLEX_FLOW_COLUMN);

    return root;
}
#endif

int pg_search_build(void)
{
#ifndef HOST_TEST
    ui_show(PAGE_SEARCH);
#endif
    return 0;
}

void pg_search_destroy(void)
{
#ifndef HOST_TEST
    g_hot_box = NULL;
    g_res_list = NULL;
    g_search_root = NULL;
#endif
}
