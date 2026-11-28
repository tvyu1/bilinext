#include "ui_lvgl/page_search.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"
#include "bridge/action_queue.h"

#include <stdio.h>
#include <string.h>

#ifndef HOST_TEST
#define SEARCH_MAX_RES 12
#define SEARCH_MAX_HOT 8

typedef struct {
    char bvid[32];
    long long cid;
    char title[192];
    char up[64];
    int dur_s;
} SearchResMeta;

static lv_obj_t *g_search_root = NULL;
static lv_obj_t *g_inp_lbl = NULL;
static lv_obj_t *g_hot_box = NULL;
static lv_obj_t *g_res_list = NULL;
static SearchResMeta g_res[SEARCH_MAX_RES];
static int g_res_cnt = 0;
static char g_hot_kw[SEARCH_MAX_HOT][32];

static void search_bar_click_cb(lv_event_t *e)
{
    (void)e;
    aq_push(AQ_OPEN_KEYBOARD,
            "{\"uuid\":\"kb_search\",\"text\":\"\",\"hint\":\"搜索 B 站视频\",\"inputType\":\"ZhCNPreferred\"}");
}

static void search_back_cb(lv_event_t *e)
{
    (void)e;
    ui_show(PAGE_HOME);
}

static void hot_click_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < SEARCH_MAX_HOT && g_hot_kw[idx][0]) {
        app_ctrl_search(g_hot_kw[idx]);
    }
}

static void res_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_res_cnt) return;
    app_ctrl_open_video(g_res[idx].bvid, g_res[idx].cid,
                        g_res[idx].title, g_res[idx].up, g_res[idx].dur_s);
}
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

void pg_search_set_query_state(const char *kw, const char *status)
{
#ifndef HOST_TEST
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    if (g_inp_lbl && kw && kw[0]) {
        lv_label_set_text(g_inp_lbl, kw);
        lv_obj_set_style_text_color(g_inp_lbl, lv_color_white(), 0);
    }
    if (g_res_list && status && status[0]) {
        lv_obj_clean(g_res_list);
        lv_obj_scroll_to_y(g_res_list, 0, LV_ANIM_OFF);
        g_res_cnt = 0;
        lv_obj_t *l = lv_label_create(g_res_list);
        lv_label_set_text(l, status);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
    }
#else
    (void)kw; (void)status;
#endif
}

void pg_search_set_hot(const char **items, int n)
{
#ifndef HOST_TEST
    if (!g_hot_box || !items || n <= 0) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_hot_box);
    int cap = n < SEARCH_MAX_HOT ? n : SEARCH_MAX_HOT;
    for (int i = 0; i < cap; ++i) {
        if (!items[i]) continue;
        snprintf(g_hot_kw[i], sizeof g_hot_kw[i], "%s", items[i]);
        lv_obj_t *b = lv_button_create(g_hot_box);
        th_style_btn_compact(b, TH_CARD, m->barH / 2);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad, 0);
        lv_obj_set_style_pad_ver(b, m->pad / 2, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, items[i]);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_add_event_cb(b, hot_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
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
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_res_list);
    if (!items || n <= 0) return;
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        lv_obj_t *l = lv_label_create(g_res_list);
        lv_label_set_text(l, items[i]);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
    }
#else
    (void)items; (void)n;
#endif
}

void pg_search_set_video_results(const HomeItem *items, int n)
{
#ifndef HOST_TEST
    if (!g_res_list) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_res_list);
    lv_obj_scroll_to_y(g_res_list, 0, LV_ANIM_OFF);
    g_res_cnt = 0;
    if (!items || n <= 0) {
        lv_obj_t *l = lv_label_create(g_res_list);
        lv_label_set_text(l, "无匹配视频结果");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
        return;
    }
    int cap = n < SEARCH_MAX_RES ? n : SEARCH_MAX_RES;
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int item_w = rightW - m->pad;
    int item_h = m->fontMeta * 2 + 14;
    for (int i = 0; i < cap; ++i) {
        memset(&g_res[g_res_cnt], 0, sizeof g_res[g_res_cnt]);
        snprintf(g_res[g_res_cnt].bvid, sizeof g_res[g_res_cnt].bvid, "%s",
                 items[i].bvid ? items[i].bvid : "");
        g_res[g_res_cnt].cid = items[i].id;
        snprintf(g_res[g_res_cnt].title, sizeof g_res[g_res_cnt].title, "%s",
                 items[i].title ? items[i].title : "");
        snprintf(g_res[g_res_cnt].up, sizeof g_res[g_res_cnt].up, "%s",
                 items[i].up ? items[i].up : "UP主");
        g_res[g_res_cnt].dur_s = items[i].dur_s;

        lv_obj_t *b = lv_button_create(g_res_list);
        th_style_btn_compact(b, TH_BG, 4);
        lv_obj_set_size(b, item_w, item_h);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad / 2, 0);

        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, items[i].title ? items[i].title : "");
        lv_obj_set_size(l, item_w - m->pad, item_h - 6);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_event_cb(b, res_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)g_res_cnt);
        g_res_cnt++;
    }
#else
    (void)items; (void)n;
#endif
}

#ifndef HOST_TEST
lv_obj_t *page_search_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_search_root = root;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int bpad = m->pad / 2;
    int bar_iw = m->W - bpad * 2;
    int bar_ih = topH - bpad * 2;

    lv_obj_t *bar = lv_obj_create(root);
    th_style_panel_flat(bar, TH_CARD, 0, bpad);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, m->W, topH);

    lv_obj_t *inp = lv_button_create(bar);
    th_style_btn_compact(inp, TH_BG, 4);
    lv_obj_set_pos(inp, 0, 0);
    lv_obj_set_size(inp, bar_iw - m->navW - bpad, bar_ih);
    lv_obj_set_style_border_color(inp, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(inp, 1, 0);
    g_inp_lbl = lv_label_create(inp);
    lv_label_set_text(g_inp_lbl, "点击输入关键词搜索 B 站视频...");
    lv_obj_set_width(g_inp_lbl, bar_iw - m->navW - m->pad * 2);
    lv_label_set_long_mode(g_inp_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_inp_lbl, fb, 0);
    lv_obj_set_style_text_color(g_inp_lbl, th_color(TH_INFO), 0);
    lv_obj_align(g_inp_lbl, LV_ALIGN_LEFT_MID, m->pad, 0);
    lv_obj_add_event_cb(inp, search_bar_click_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *bk = lv_button_create(bar);
    th_style_btn_compact(bk, TH_ACCENT, 4);
    lv_obj_set_pos(bk, bar_iw - m->navW, 0);
    lv_obj_set_size(bk, m->navW, bar_ih);
    lv_obj_t *bkl = lv_label_create(bk);
    lv_label_set_text(bkl, "返回");
    lv_obj_set_style_text_font(bkl, fm, 0);
    lv_obj_set_style_text_color(bkl, lv_color_white(), 0);
    lv_obj_center(bkl);
    lv_obj_add_event_cb(bk, search_back_cb, LV_EVENT_CLICKED, NULL);

    int bodyH = m->H - topH;
    int hdrH = m->fontMeta + m->pad;
    lv_obj_t *hot_hdr = lv_label_create(root);
    lv_label_set_text(hot_hdr, "热门搜索");
    lv_obj_set_pos(hot_hdr, m->pad, topH + bpad);
    lv_obj_set_style_text_font(hot_hdr, fm, 0);
    lv_obj_set_style_text_color(hot_hdr, th_color(TH_INFO), 0);

    g_hot_box = lv_obj_create(root);
    th_style_panel_flat(g_hot_box, TH_BG, 0, bpad);
    lv_obj_set_pos(g_hot_box, 0, topH + hdrH);
    lv_obj_set_size(g_hot_box, leftW, bodyH - hdrH);
    lv_obj_set_flex_flow(g_hot_box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(g_hot_box, bpad, 0);
    lv_obj_set_style_pad_column(g_hot_box, bpad, 0);

    g_res_list = lv_obj_create(root);
    th_style_panel_flat(g_res_list, TH_CARD, 0, bpad);
    lv_obj_add_flag(g_res_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_res_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_res_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_res_list, leftW, topH);
    lv_obj_set_size(g_res_list, rightW, bodyH);
    lv_obj_set_flex_flow(g_res_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_res_list, bpad, 0);

    lv_obj_t *hint = lv_label_create(g_res_list);
    lv_label_set_text(hint, "点上方搜索框或左侧热词");
    lv_obj_set_style_text_font(hint, fm, 0);
    lv_obj_set_style_text_color(hint, th_color(TH_INFO), 0);

    static const char *k_default_hot[6] = { "鬼畜", "科技", "音乐", "游戏", "美食", "动画" };
    pg_search_set_hot(k_default_hot, 6);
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
    g_res_cnt = 0;
    g_inp_lbl = NULL;
    g_hot_box = NULL;
    g_res_list = NULL;
    g_search_root = NULL;
#endif
}
