#include "ui_lvgl/page_search.h"
#include "ui_lvgl/cover_lru.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"
#include "bili_sdk/search_history.h"
#include "bridge/action_queue.h"
#include "common/clamp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 与 font_atlas.c 保持一致的 FreeType 精确行高计算 */
static int search_font_lh(int px)
{
    if (px < 8) px = 8;
    return px + ((px + 2) / 4);
}

int pg_search_rects(int *topH, int *leftW, int *rightW)
{
    const LayoutMetrics *m = lm_get();
    if (!topH || !leftW || !rightW || m->W <= 0 || m->H <= 0) return -1;
    int th = lm_clampi(m->barH + m->pad, m->barH + 4, m->topH);
    int lw = (m->W * 46) / 100;
    *topH = th;
    *leftW = lw;
    *rightW = m->W - lw;
    return 0;
}

int pg_search_row_metrics(int kind, int *rowH, int *thumbW, int *thumbH)
{
    const LayoutMetrics *m = lm_get();
    if (!rowH || !thumbW || !thumbH || m->W <= 0 || m->H <= 0) return -1;
    int title_h = search_font_lh(m->fontBody) * 2 - 1; /* 两行紧凑行距（line_space = -1） */
    int meta_h = search_font_lh(m->fontMeta);
    int rh = title_h + meta_h + 8; /* 2px 顶 + 2px 间距 + 2px 底 + 2px 边框 */
    int th = rh - 8;
    if (th < 24) th = 24;
    int tw = (kind == BS_SEARCH_TYPE_UP) ? th : ((th * 16 + 4) / 9);
    int max_tw = m->W / 4;
    if (tw > max_tw && max_tw > 16) tw = max_tw;
    *rowH = rh;
    *thumbW = tw;
    *thumbH = th;
    return 0;
}

int pg_search_format_count(int64_t val, char *out, size_t cap)
{
    if (!out || cap == 0u) return -1;
    if (val < 0) val = 0;
    int n;
    if (val >= 100000000LL) {
        n = snprintf(out, cap, "%.1f亿", (double)val / 100000000.0);
    } else if (val >= 10000LL) {
        n = snprintf(out, cap, "%.1f万", (double)val / 10000.0);
    } else {
        n = snprintf(out, cap, "%lld", (long long)val);
    }
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

#ifndef HOST_TEST

#define SEARCH_MAX_HOT  12
#define SEARCH_MAX_SUG  10
#define SEARCH_COV_LRU  40

static lv_obj_t *g_search_root = NULL;
static lv_obj_t *g_inp_btn = NULL;
static lv_obj_t *g_inp_lbl = NULL;
static lv_obj_t *g_clr_kw_btn = NULL;
static lv_obj_t *g_go_btn = NULL;
static lv_obj_t *g_back_btn = NULL;

/* 发现态容器 */
static lv_obj_t *g_disc_pane = NULL;
static lv_obj_t *g_hist_sec = NULL;
static lv_obj_t *g_hist_hdr_lbl = NULL;
static lv_obj_t *g_hist_clr_btn = NULL;
static lv_obj_t *g_hist_clr_lbl = NULL;
static lv_obj_t *g_hist_box = NULL;
static lv_obj_t *g_disc_div = NULL;
static lv_obj_t *g_hot_sec = NULL;
static lv_obj_t *g_hot_hdr_lbl = NULL;
static lv_obj_t *g_hot_hint_lbl = NULL;
static lv_obj_t *g_hot_box = NULL;

/* 结果态容器 */
static lv_obj_t *g_res_pane = NULL;
static lv_obj_t *g_type_btns[4];
static lv_obj_t *g_sort_btn = NULL;
static lv_obj_t *g_sort_lbl = NULL;
static lv_obj_t *g_disc_btn = NULL;
static lv_obj_t *g_res_list = NULL;
static lv_obj_t *g_sug_row = NULL;
static lv_obj_t *g_more_btn = NULL;

/* 数据缓冲 */
static BsSearchResultItem g_res[PG_SEARCH_MAX_RES];
static lv_obj_t *g_res_img[PG_SEARCH_MAX_RES];
static lv_image_dsc_t g_res_cov_dsc[PG_SEARCH_MAX_RES];
static uint8_t *g_res_cov_px[PG_SEARCH_MAX_RES];
static uint32_t g_res_cov_stamp[PG_SEARCH_MAX_RES];
static uint32_t g_res_cov_clock = 0;
static int g_res_cov_live = 0;
static int g_res_cnt = 0;

static char g_hist_items[SH_MAX_ITEMS][SH_MAX_LEN];
static int  g_hist_cnt = 0;
static int  g_hist_long_consumed = 0;
static int  g_hist_clr_confirm = 0;
static uint32_t g_hist_clr_tick = 0;

static char g_hot_lbls[SEARCH_MAX_HOT][96];
static char g_hot_kws[SEARCH_MAX_HOT][96];
static int  g_hot_cnt = 0;

static char g_sug_lbls[SEARCH_MAX_SUG][96];
static char g_sug_kws[SEARCH_MAX_SUG][96];
static int  g_sug_cnt = 0;

static int  g_cur_kind = BS_SEARCH_TYPE_VIDEO;
static int  g_cur_sort = 0;
static int  g_in_results = 0;
static char g_cur_kw[SH_MAX_LEN] = { 0 };
static char g_def_kw[96] = { 0 };
static char g_def_show[96] = { 0 };

/* 跨页面返回时保留结果列表滚动位置（从首页全新进入或新搜索时清零） */
static int32_t g_saved_res_scroll_y = 0;

static const char *k_sort_names[4] = { "综合", "播放", "最新", "弹幕" };

static void drop_res_cover(int i)
{
    if (i < 0 || i >= PG_SEARCH_MAX_RES) return;
    if (g_res_img[i]) {
        lv_image_set_src(g_res_img[i], NULL);
        lv_obj_add_flag(g_res_img[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (g_res_cov_px[i]) {
        lv_image_cache_drop(&g_res_cov_dsc[i]);
        free(g_res_cov_px[i]);
        g_res_cov_px[i] = NULL;
        if (g_res_cov_live > 0) g_res_cov_live--;
    }
    g_res_cov_stamp[i] = 0;
    memset(&g_res_cov_dsc[i], 0, sizeof g_res_cov_dsc[i]);
}

static void drop_all_res_covers(void)
{
    for (int i = 0; i < PG_SEARCH_MAX_RES; ++i) {
        drop_res_cover(i);
        g_res_img[i] = NULL;
    }
    g_res_cov_live = 0;
    g_res_cov_clock = 0;
}

static void res_list_scroll_cb(lv_event_t *e)
{
    (void)e;
    int vf = 0, vl = -1;
    pg_search_visible_range(&vf, &vl);
    if (vl >= vf) {
        app_ctrl_search_viewport_changed(vf, vl);
    }
}

static void set_hist_clr_confirm(int on)
{
    g_hist_clr_confirm = on ? 1 : 0;
    if (on) g_hist_clr_tick = lv_tick_get();
    if (g_hist_clr_btn) {
        lv_obj_set_style_bg_color(g_hist_clr_btn, th_color(on ? TH_ACCENT : TH_BORDER), 0);
    }
    if (g_hist_clr_lbl) {
        lv_label_set_text(g_hist_clr_lbl, on ? "确认?" : "清空");
    }
}

static void refresh_top_bar_layout(void)
{
    if (!g_inp_btn || !g_inp_lbl) return;
    const LayoutMetrics *m = lm_get();
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);

    int pad_h = m->pad / 2;
    int pad_v = 3;
    int bar_ih = topH - pad_v * 2;
    int gap = 4;
    int back_w = m->navW;
    int go_w = m->navW;
    int clr_w = bar_ih;
    int has_kw = g_cur_kw[0] ? 1 : 0;

    int inp_x = pad_h + back_w + gap;
    int go_x = m->W - pad_h - go_w;
    int inp_w = go_x - gap - inp_x;
    if (has_kw) {
        inp_w -= (clr_w + gap);
    }
    if (inp_w < 60) inp_w = 60;

    lv_obj_set_pos(g_inp_btn, inp_x, pad_v);
    lv_obj_set_size(g_inp_btn, inp_w, bar_ih);
    lv_obj_set_size(g_inp_lbl, inp_w - m->pad * 2, search_font_lh(m->fontBody));

    if (g_clr_kw_btn) {
        if (has_kw) {
            lv_obj_remove_flag(g_clr_kw_btn, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(g_clr_kw_btn, inp_x + inp_w + gap, pad_v);
            lv_obj_set_size(g_clr_kw_btn, clr_w, bar_ih);
        } else {
            lv_obj_add_flag(g_clr_kw_btn, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (has_kw) {
        lv_label_set_text(g_inp_lbl, g_cur_kw);
        lv_obj_set_style_text_color(g_inp_lbl, lv_color_white(), 0);
    } else if (g_def_show[0]) {
        lv_label_set_text(g_inp_lbl, g_def_show);
        lv_obj_set_style_text_color(g_inp_lbl, th_color(TH_INFO), 0);
    } else {
        lv_label_set_text(g_inp_lbl, "输入词或 BV/av/ss/ep 直达...");
        lv_obj_set_style_text_color(g_inp_lbl, th_color(TH_INFO), 0);
    }
}

static void set_view_mode(int show_results)
{
    g_in_results = show_results ? 1 : 0;
    if (g_hist_clr_confirm) set_hist_clr_confirm(0);
    if (g_disc_pane) {
        if (g_in_results) lv_obj_add_flag(g_disc_pane, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_disc_pane, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_res_pane) {
        if (g_in_results) lv_obj_remove_flag(g_res_pane, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_res_pane, LV_OBJ_FLAG_HIDDEN);
    }
}

static void json_escape_buf(const char *src, char *dst, size_t cap)
{
    if (!dst || cap == 0u) return;
    size_t w = 0u;
    if (src) {
        for (const unsigned char *p = (const unsigned char *)src; *p && w + 2u < cap; ++p) {
            if (*p == '"' || *p == '\\') {
                dst[w++] = '\\';
                dst[w++] = (char)*p;
            } else if (*p >= 0x20u) {
                dst[w++] = (char)*p;
            }
        }
    }
    dst[w] = '\0';
}

static void search_bar_click_cb(lv_event_t *e)
{
    (void)e;
    char esc[200];
    char pay[384];
    json_escape_buf(g_cur_kw, esc, sizeof esc);
    snprintf(pay, sizeof pay,
             "{\"uuid\":\"kb_search\",\"text\":\"%s\",\"hint\":\"搜视频/UP/番剧/BV/av/ss/ep\",\"inputType\":\"ZhCNPreferred\"}",
             esc);
    aq_push(AQ_OPEN_KEYBOARD, pay);
}

static void search_clear_kw_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_search_back_discovery();
}

static void search_go_cb(lv_event_t *e)
{
    (void)e;
    const char *q = g_cur_kw[0] ? g_cur_kw : (g_def_kw[0] ? g_def_kw : "bilibili");
    app_ctrl_search(q);
}

static void search_back_cb(lv_event_t *e)
{
    (void)e;
    page_search_handle_back();
}

static void disc_btn_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_search_back_discovery();
}

static void disc_scroll_cb(lv_event_t *e)
{
    (void)e;
    if (g_hist_clr_confirm) set_hist_clr_confirm(0);
}

static void hist_clear_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;

    if (g_hist_clr_confirm && lv_tick_elaps(g_hist_clr_tick) < 4000u) {
        set_hist_clr_confirm(0);
        app_ctrl_search_history_clear();
        return;
    }
    set_hist_clr_confirm(1);
}

static void hist_item_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (code == LV_EVENT_PRESSED) {
        g_hist_long_consumed = 0;
        return;
    }
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;

    if (code == LV_EVENT_LONG_PRESSED) {
        g_hist_long_consumed = 1;
        if (g_hist_clr_confirm) set_hist_clr_confirm(0);
        if (idx >= 0 && idx < g_hist_cnt) {
            app_ctrl_search_history_remove(idx);
        }
        return;
    }
    if (code == LV_EVENT_SHORT_CLICKED) {
        if (g_hist_long_consumed) {
            g_hist_long_consumed = 0;
            return;
        }
        if (g_hist_clr_confirm) set_hist_clr_confirm(0);
        if (idx >= 0 && idx < g_hist_cnt && g_hist_items[idx][0]) {
            app_ctrl_search(g_hist_items[idx]);
        }
    }
}

static void hot_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    if (g_hist_clr_confirm) set_hist_clr_confirm(0);
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < g_hot_cnt && g_hot_kws[idx][0]) {
        app_ctrl_search(g_hot_kws[idx]);
    }
}

static void sug_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < g_sug_cnt && g_sug_kws[idx][0]) {
        app_ctrl_search(g_sug_kws[idx]);
    }
}

static void type_tab_cb(lv_event_t *e)
{
    int kind = (int)(intptr_t)lv_event_get_user_data(e);
    app_ctrl_search_set_kind(kind);
}

static void sort_cycle_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_search_cycle_sort();
}

static void more_click_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    app_ctrl_search_load_more();
}

static void res_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_res_cnt) return;
    const BsSearchResultItem *it = &g_res[idx];
    if (it->kind == BS_SEARCH_TYPE_UP) {
        app_ctrl_open_space(it->mid, it->title);
    } else if (it->kind == BS_SEARCH_TYPE_BANGUMI || it->kind == BS_SEARCH_TYPE_FT) {
        app_ctrl_open_pgc(it->season_id, 0, it->title);
    } else {
        app_ctrl_open_video(it->bvid, 0, it->title, it->subtitle, it->dur_s);
    }
}

static void rebuild_hot_box(void)
{
    if (!g_hot_box || !g_hot_sec) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int bodyH = m->H - topH;
    int hdrH = search_font_lh(m->fontMeta) + 8;
    int bpad = m->pad / 2;

    int sec_w = (g_hist_cnt > 0) ? (rightW - 1) : m->W;
    int sec_x = (g_hist_cnt > 0) ? (leftW + 1) : 0;

    if (g_hist_sec) {
        if (g_hist_cnt > 0) lv_obj_remove_flag(g_hist_sec, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_hist_sec, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_disc_div) {
        if (g_hist_cnt > 0) lv_obj_remove_flag(g_disc_div, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_disc_div, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_set_pos(g_hot_sec, sec_x, 0);
    lv_obj_set_size(g_hot_sec, sec_w, bodyH);
    if (g_hot_hint_lbl) {
        lv_label_set_text(g_hot_hint_lbl, g_hist_cnt > 0 ? "长按历史删单条" : "点热词直搜");
        lv_obj_align(g_hot_hint_lbl, LV_ALIGN_TOP_RIGHT, -m->pad, 4);
    }
    lv_obj_set_pos(g_hot_box, 0, hdrH);
    lv_obj_set_size(g_hot_box, sec_w, bodyH - hdrH);

    lv_obj_clean(g_hot_box);
    lv_obj_scroll_to_y(g_hot_box, 0, LV_ANIM_OFF);
    if (g_hot_cnt <= 0) return;

    int col_gap = bpad;
    int inner_w = sec_w - bpad * 2;
    int item_w = (inner_w - col_gap) / 2;
    int item_h = search_font_lh(m->fontMeta) + 10;
    int rank_w = m->fontMeta + 6;
    if (item_w < 60) item_w = inner_w;

    for (int i = 0; i < g_hot_cnt; ++i) {
        if (!g_hot_lbls[i][0]) continue;
        lv_obj_t *b = lv_button_create(g_hot_box);
        th_style_btn_compact(b, TH_CARD, 4);
        lv_obj_set_size(b, item_w, item_h);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);

        char rk[8];
        snprintf(rk, sizeof rk, "%d", i + 1);
        lv_obj_t *rl = lv_label_create(b);
        lv_label_set_text(rl, rk);
        lv_obj_set_style_text_font(rl, fm, 0);
        lv_obj_set_style_text_color(rl, th_color(i < 3 ? TH_ACCENT : TH_INFO), 0);
        lv_obj_align(rl, LV_ALIGN_LEFT_MID, 5, 0);

        lv_obj_t *tl = lv_label_create(b);
        lv_label_set_text(tl, g_hot_lbls[i]);
        lv_obj_set_size(tl, item_w - rank_w - 8, search_font_lh(m->fontMeta));
        lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(tl, fm, 0);
        lv_obj_set_style_text_color(tl, lv_color_white(), 0);
        lv_obj_align(tl, LV_ALIGN_LEFT_MID, rank_w + 2, 0);

        lv_obj_add_event_cb(b, hot_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
}

static void rebuild_hist_box(void)
{
    if (!g_hist_box) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int bpad = m->pad / 2;
    int max_pill_w = leftW - bpad * 2 - 4;
    if (max_pill_w < 60) max_pill_w = 60;

    lv_obj_clean(g_hist_box);
    lv_obj_scroll_to_y(g_hist_box, 0, LV_ANIM_OFF);

    int max_lbl_w = max_pill_w - m->pad * 2;
    int line_h = search_font_lh(m->fontMeta);
    if (max_lbl_w < 32) max_lbl_w = 32;

    for (int i = 0; i < g_hist_cnt; ++i) {
        if (!g_hist_items[i][0]) continue;
        lv_obj_t *b = lv_button_create(g_hist_box);
        th_style_btn_compact(b, TH_CARD, m->barH / 2);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad, 0);
        lv_obj_set_style_pad_ver(b, 3, 0);

        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, g_hist_items[i]);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);

        int32_t txt_w = lv_text_get_width(g_hist_items[i], (uint32_t)strlen(g_hist_items[i]), fm, 0);
        if (txt_w > max_lbl_w) {
            lv_obj_set_size(l, max_lbl_w, line_h);
            lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        }

        lv_obj_add_event_cb(b, hist_item_event_cb, LV_EVENT_PRESSED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(b, hist_item_event_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(b, hist_item_event_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
}

static void refresh_type_bar(void)
{
    const LayoutMetrics *m = lm_get();
    int bpad = m->pad / 2;
    int gap = 4;
    int bh = m->barH - 2;
    int disc_w = m->navW + 4;
    int show_sort = (g_cur_kind == BS_SEARCH_TYPE_VIDEO);
    int sort_w = show_sort ? (m->navW + 10) : 0;

    int tab_avail = m->W - bpad * 2 - disc_w - gap - (show_sort ? (sort_w + gap * 2) : gap);
    int bw = (tab_avail - gap * 3) / 4;
    if (bw < 36) bw = 36;
    if (bw > m->navW * 2) bw = m->navW * 2;

    for (int i = 0; i < 4; ++i) {
        if (!g_type_btns[i]) continue;
        lv_obj_set_pos(g_type_btns[i], bpad + i * (bw + gap), 2);
        lv_obj_set_size(g_type_btns[i], bw, bh);
        lv_obj_set_style_bg_color(g_type_btns[i], th_color(g_cur_kind == i ? TH_ACCENT : TH_BORDER), 0);
    }
    if (g_sort_btn) {
        if (show_sort) {
            lv_obj_remove_flag(g_sort_btn, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(g_sort_btn, bpad + 4 * (bw + gap) + gap, 2);
            lv_obj_set_size(g_sort_btn, sort_w, bh);
            if (g_sort_lbl) lv_label_set_text(g_sort_lbl, k_sort_names[g_cur_sort % 4]);
        } else {
            lv_obj_add_flag(g_sort_btn, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_disc_btn) {
        lv_obj_set_pos(g_disc_btn, m->W - bpad - disc_w, 2);
        lv_obj_set_size(g_disc_btn, disc_w, bh);
    }
}

static void insert_or_update_sug_row(void)
{
    if (!g_res_list) return;
    if (g_sug_row) {
        lv_obj_delete(g_sug_row);
        g_sug_row = NULL;
    }
    if (g_sug_cnt <= 0) return;

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int bpad = m->pad / 2;
    int row_w = m->W - bpad * 2;
    int row_h = m->barH + 2;

    lv_obj_t *row = lv_obj_create(g_res_list);
    th_style_panel_flat(row, TH_BG, 0, 0);
    lv_obj_set_size(row, row_w, row_h);
    lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, bpad, 0);
    lv_obj_move_to_index(row, 0);

    lv_obj_t *tag = lv_label_create(row);
    lv_label_set_text(tag, "联想");
    lv_obj_set_style_text_font(tag, fm, 0);
    lv_obj_set_style_text_color(tag, th_color(TH_INFO), 0);

    for (int i = 0; i < g_sug_cnt; ++i) {
        if (!g_sug_lbls[i][0]) continue;
        lv_obj_t *b = lv_button_create(row);
        th_style_btn_compact(b, TH_CARD, m->barH / 2);
        lv_obj_set_style_border_color(b, th_color(TH_INFO), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad, 0);
        lv_obj_set_style_pad_ver(b, 2, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, g_sug_lbls[i]);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_add_event_cb(b, sug_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }

    g_sug_row = row;
}

static void render_res_row(int idx)
{
    if (!g_res_list || idx < 0 || idx >= PG_SEARCH_MAX_RES) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    int bpad = m->pad / 2;
    int item_w = m->W - bpad * 2;
    int row_h = 0, thumb_w = 0, thumb_h = 0;
    const BsSearchResultItem *it = &g_res[idx];
    pg_search_row_metrics(it->kind, &row_h, &thumb_w, &thumb_h);

    int title_h = search_font_lh(m->fontBody) * 2 - 1;
    int meta_h = search_font_lh(m->fontMeta);

    lv_obj_t *b = lv_button_create(g_res_list);
    th_style_btn_compact(b, TH_CARD, 5);
    lv_obj_set_size(b, item_w, row_h);
    lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(b, 1, 0);

    /* 左侧缩略图占位容器 */
    int th_x = 4;
    int th_y = (row_h - 2 - thumb_h) / 2;
    if (th_y < 2) th_y = 2;
    lv_obj_t *cov = lv_obj_create(b);
    th_style_panel_flat(cov, TH_BG, it->kind == BS_SEARCH_TYPE_UP ? 6 : 4, 0);
    lv_obj_set_pos(cov, th_x, th_y);
    lv_obj_set_size(cov, thumb_w, thumb_h);
    lv_obj_set_style_clip_corner(cov, true, 0);
    lv_obj_remove_flag(cov, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *img = lv_image_create(cov);
    lv_obj_set_pos(img, 0, 0);
    lv_obj_set_size(img, thumb_w, thumb_h);
    lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    g_res_img[idx] = img;

    /* 缩略图右下角微标（视频时长 / 番剧更新集数） */
    if (it->kind != BS_SEARCH_TYPE_UP && it->badge[0]) {
        lv_obj_t *bg = lv_obj_create(cov);
        th_style_panel_flat(bg, TH_BG, 2, 0);
        lv_obj_set_style_bg_opa(bg, 190, 0);
        lv_obj_set_style_pad_hor(bg, 3, 0);
        lv_obj_set_style_pad_ver(bg, 0, 0);
        lv_obj_set_size(bg, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_align(bg, LV_ALIGN_BOTTOM_RIGHT, -2, -1);
        lv_obj_remove_flag(bg, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *bl = lv_label_create(bg);
        lv_label_set_text(bl, it->badge);
        lv_obj_set_style_text_font(bl, fm, 0);
        lv_obj_set_style_text_color(bl, lv_color_white(), 0);
    }

    /* 右侧主标题（2 行紧凑排版） + 底部元信息 */
    int tx = th_x + thumb_w + m->pad;
    int tw = item_w - tx - m->pad;
    if (tw < 40) tw = 40;

    lv_obj_t *l1 = lv_label_create(b);
    lv_label_set_text(l1, it->title[0] ? it->title : "未知标题");
    lv_obj_set_pos(l1, tx, 2);
    lv_obj_set_size(l1, tw, title_h);
    lv_label_set_long_mode(l1, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(l1, fb, 0);
    lv_obj_set_style_text_line_space(l1, -1, 0);
    lv_obj_set_style_text_color(l1, lv_color_white(), 0);

    char num[32];
    char sub[192];
    if (it->kind == BS_SEARCH_TYPE_UP) {
        pg_search_format_count(it->stat_num, num, sizeof num);
        if (it->subtitle[0]) {
            snprintf(sub, sizeof sub, "%s粉丝 · %s · %s", num, it->badge, it->subtitle);
        } else {
            snprintf(sub, sizeof sub, "%s粉丝 · %s", num, it->badge);
        }
    } else if (it->kind == BS_SEARCH_TYPE_BANGUMI || it->kind == BS_SEARCH_TYPE_FT) {
        if (it->subtitle[0]) {
            snprintf(sub, sizeof sub, "%s", it->subtitle);
        } else {
            snprintf(sub, sizeof sub, "%s", it->badge[0] ? it->badge : "番剧/影视");
        }
    } else {
        pg_search_format_count(it->stat_num, num, sizeof num);
        snprintf(sub, sizeof sub, "%s · %s播放",
                 it->subtitle[0] ? it->subtitle : "UP主", num);
    }

    int meta_y = row_h - 2 - meta_h - 2;
    if (meta_y < title_h + 3) meta_y = title_h + 3;
    lv_obj_t *l2 = lv_label_create(b);
    lv_label_set_text(l2, sub);
    lv_obj_set_pos(l2, tx, meta_y);
    lv_obj_set_size(l2, tw, meta_h + 1);
    lv_label_set_long_mode(l2, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(l2, fm, 0);
    lv_obj_set_style_text_color(l2, th_color(TH_INFO), 0);

    lv_obj_add_event_cb(b, res_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);
}

#endif /* !HOST_TEST */

void pg_search_set_default_kw(const char *show_name, const char *keyword)
{
#ifndef HOST_TEST
    snprintf(g_def_show, sizeof g_def_show, "%s", (show_name && show_name[0]) ? show_name : "");
    snprintf(g_def_kw, sizeof g_def_kw, "%s", (keyword && keyword[0]) ? keyword : "");
    refresh_top_bar_layout();
#else
    (void)show_name; (void)keyword;
#endif
}

void pg_search_set_query_state(const char *kw, const char *status)
{
#ifndef HOST_TEST
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    if (kw && kw[0]) {
        sh_copy_utf8_trimmed(g_cur_kw, sizeof g_cur_kw, kw);
    }
    refresh_top_bar_layout();
    set_view_mode(1);

    if (g_res_list && status && status[0]) {
        drop_all_res_covers();
        g_sug_row = NULL;
        g_more_btn = NULL;
        g_sug_cnt = 0;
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

void pg_search_set_hot_terms(const char * const *labels, const char * const *kws, int n)
{
#ifndef HOST_TEST
    g_hot_cnt = 0;
    if (labels && n > 0) {
        int cap = n < SEARCH_MAX_HOT ? n : SEARCH_MAX_HOT;
        for (int i = 0; i < cap; ++i) {
            const char *lbl = labels[i];
            const char *kw = (kws && kws[i] && kws[i][0]) ? kws[i] : lbl;
            if (!lbl || !lbl[0] || !kw || !kw[0]) continue;
            snprintf(g_hot_lbls[g_hot_cnt], sizeof g_hot_lbls[0], "%s", lbl);
            snprintf(g_hot_kws[g_hot_cnt], sizeof g_hot_kws[0], "%s", kw);
            g_hot_cnt++;
        }
    }
    rebuild_hot_box();
#else
    (void)labels; (void)kws; (void)n;
#endif
}

void pg_search_set_hot(const char **items, int n)
{
    pg_search_set_hot_terms(items, items, n);
}

void pg_search_set_history(const char * const *items, int n)
{
#ifndef HOST_TEST
    int prev_empty = (g_hist_cnt == 0);
    g_hist_cnt = 0;
    if (items && n > 0) {
        int cap = n < SH_MAX_ITEMS ? n : SH_MAX_ITEMS;
        for (int i = 0; i < cap; ++i) {
            if (!items[i] || !items[i][0]) continue;
            snprintf(g_hist_items[g_hist_cnt], sizeof g_hist_items[0], "%s", items[i]);
            g_hist_cnt++;
        }
    }
    if (g_hist_cnt == 0 && g_hist_clr_confirm) set_hist_clr_confirm(0);
    rebuild_hist_box();
    /* 历史有无状态变化时同步切换热搜区全宽/右栏 */
    if (prev_empty != (g_hist_cnt == 0)) {
        rebuild_hot_box();
    }
#else
    (void)items; (void)n;
#endif
}

void pg_search_set_suggest(const char * const *labels, const char * const *kws, int n)
{
#ifndef HOST_TEST
    g_sug_cnt = 0;
    if (labels && n > 0) {
        int cap = n < SEARCH_MAX_SUG ? n : SEARCH_MAX_SUG;
        for (int i = 0; i < cap; ++i) {
            const char *lbl = labels[i];
            const char *kw = (kws && kws[i] && kws[i][0]) ? kws[i] : lbl;
            if (!lbl || !lbl[0] || !kw || !kw[0]) continue;
            snprintf(g_sug_lbls[g_sug_cnt], sizeof g_sug_lbls[0], "%s", lbl);
            snprintf(g_sug_kws[g_sug_cnt], sizeof g_sug_kws[0], "%s", kw);
            g_sug_cnt++;
        }
    }
    if (g_in_results && g_res_cnt > 0) {
        insert_or_update_sug_row();
    }
#else
    (void)labels; (void)kws; (void)n;
#endif
}

void pg_search_set_pills(const char *header, const char * const *labels,
                         const char * const *kws, int n, int is_suggest)
{
    (void)header;
    if (is_suggest) {
        pg_search_set_suggest(labels, kws, n);
    } else {
        pg_search_set_hot_terms(labels, kws, n);
    }
}

void pg_search_set_results(const char **items, int n)
{
#ifndef HOST_TEST
    if (!g_res_list) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    set_view_mode(1);
    drop_all_res_covers();
    g_sug_row = NULL;
    g_more_btn = NULL;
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

void pg_search_set_typed_results(int kind, const BsSearchResultItem *items, int n,
                                 int append, int has_more, int sort_idx, const char *err)
{
#ifndef HOST_TEST
    g_cur_kind = kind;
    g_cur_sort = sort_idx;
    refresh_type_bar();
    if (!g_res_list) return;
    set_view_mode(1);

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int bpad = m->pad / 2;
    int item_w = m->W - bpad * 2;

    if (!append) {
        drop_all_res_covers();
        g_sug_row = NULL;
        g_more_btn = NULL;
        lv_obj_clean(g_res_list);
        lv_obj_scroll_to_y(g_res_list, 0, LV_ANIM_OFF);
        g_res_cnt = 0;
    } else if (g_more_btn) {
        lv_obj_delete(g_more_btn);
        g_more_btn = NULL;
    }

    if (err && err[0] && g_res_cnt == 0) {
        lv_obj_t *el = lv_label_create(g_res_list);
        lv_label_set_text(el, err);
        lv_obj_set_style_text_font(el, fm, 0);
        lv_obj_set_style_text_color(el, th_color(TH_ACCENT), 0);
        return;
    }

    if ((!items || n <= 0) && g_res_cnt == 0) {
        lv_obj_t *l = lv_label_create(g_res_list);
        lv_label_set_text(l, "无匹配结果");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
        return;
    }

    if (!append && g_sug_cnt > 0) {
        insert_or_update_sug_row();
    }

    for (int i = 0; i < n && g_res_cnt < PG_SEARCH_MAX_RES; ++i) {
        g_res[g_res_cnt] = items[i];
        render_res_row(g_res_cnt);
        g_res_cnt++;
    }

    if (has_more && g_res_cnt < PG_SEARCH_MAX_RES) {
        lv_obj_t *mb = lv_button_create(g_res_list);
        th_style_btn_compact(mb, TH_BORDER, 4);
        lv_obj_set_size(mb, item_w, m->barH);
        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text(ml, "加载更多结果");
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, lv_color_white(), 0);
        lv_obj_center(ml);
        lv_obj_add_event_cb(mb, more_click_cb, LV_EVENT_SHORT_CLICKED, NULL);
        g_more_btn = mb;
    } else if (has_more && g_res_cnt >= PG_SEARCH_MAX_RES) {
        lv_obj_t *ml = lv_label_create(g_res_list);
        lv_label_set_text(ml, "已达展示上限");
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, th_color(TH_INFO), 0);
        g_more_btn = ml;
    }
#else
    (void)kind; (void)items; (void)n; (void)append; (void)has_more; (void)sort_idx; (void)err;
#endif
}

void pg_search_visible_range(int *first_out, int *last_out)
{
    int first = 0, last = -1;
#ifndef HOST_TEST
    if (g_res_list && g_in_results && g_res_cnt > 0) {
        const LayoutMetrics *m = lm_get();
        int row_h = 0, tw = 0, th = 0;
        pg_search_row_metrics(g_cur_kind, &row_h, &tw, &th);
        int step = row_h + m->pad / 2;
        if (step < 16) step = 16;
        int32_t sy = lv_obj_get_scroll_y(g_res_list);
        if (sy < 0) sy = 0;
        int32_t vh = lv_obj_get_height(g_res_list);
        if (vh <= 0) vh = m->H;
        first = (int)(sy / step);
        if (first < 0) first = 0;
        last = (int)((sy + vh) / step) + 1;
        if (last >= g_res_cnt) last = g_res_cnt - 1;
        if (first > last) first = last;
    }
#endif
    if (first_out) *first_out = first;
    if (last_out) *last_out = last;
}

int pg_search_has_cover(int idx)
{
#ifndef HOST_TEST
    if (idx < 0 || idx >= g_res_cnt || idx >= PG_SEARCH_MAX_RES) return 0;
    return g_res_cov_px[idx] != NULL ? 1 : 0;
#else
    (void)idx;
    return 0;
#endif
}

int pg_search_apply_cover(int idx, const uint8_t *bgra, int w, int h)
{
#ifndef HOST_TEST
    if (idx < 0 || idx >= g_res_cnt || idx >= PG_SEARCH_MAX_RES) return -1;
    if (!g_res_img[idx] || !bgra || w <= 0 || h <= 0) return -1;

    int vis_first = 0, vis_last = 0;
    pg_search_visible_range(&vis_first, &vis_last);

    uint8_t loaded_flags[PG_SEARCH_MAX_RES];
    for (int k = 0; k < g_res_cnt; ++k) {
        loaded_flags[k] = g_res_cov_px[k] ? 1u : 0u;
    }

    if (!g_res_cov_px[idx] &&
        cover_lru_should_skip_offscreen(loaded_flags, g_res_cnt, SEARCH_COV_LRU,
                                        idx, vis_first, vis_last, 4)) {
        return 0;
    }

    size_t bytes = (size_t)w * (size_t)h * 4u;
    uint8_t *px = (uint8_t *)malloc(bytes);
    if (!px) return -1;
    memcpy(px, bgra, bytes);

    if (!g_res_cov_px[idx] && g_res_cov_live >= SEARCH_COV_LRU) {
        int victim = cover_lru_pick_victim(loaded_flags, g_res_cov_stamp, g_res_cnt,
                                           idx, vis_first, vis_last, 4);
        if (victim >= 0) {
            drop_res_cover(victim);
        }
    } else if (g_res_cov_px[idx]) {
        drop_res_cover(idx);
    }

    memset(&g_res_cov_dsc[idx], 0, sizeof g_res_cov_dsc[idx]);
    g_res_cov_dsc[idx].header.magic = LV_IMAGE_HEADER_MAGIC;
    g_res_cov_dsc[idx].header.cf = LV_COLOR_FORMAT_ARGB8888;
    g_res_cov_dsc[idx].header.w = (uint32_t)w;
    g_res_cov_dsc[idx].header.h = (uint32_t)h;
    g_res_cov_dsc[idx].header.stride = (uint32_t)(w * 4);
    g_res_cov_dsc[idx].data_size = (uint32_t)bytes;
    g_res_cov_dsc[idx].data = px;

    g_res_cov_px[idx] = px;
    g_res_cov_stamp[idx] = ++g_res_cov_clock;
    g_res_cov_live++;

    lv_image_set_src(g_res_img[idx], &g_res_cov_dsc[idx]);
    lv_obj_remove_flag(g_res_img[idx], LV_OBJ_FLAG_HIDDEN);
    return 0;
#else
    (void)idx; (void)bgra; (void)w; (void)h;
    return 0;
#endif
}

void pg_search_show_discovery(int clear_kw)
{
#ifndef HOST_TEST
    if (clear_kw) {
        g_cur_kw[0] = '\0';
        g_sug_cnt = 0;
        g_saved_res_scroll_y = 0;
    }
    drop_all_res_covers();
    g_sug_row = NULL;
    g_more_btn = NULL;
    if (g_res_list) {
        lv_obj_clean(g_res_list);
        lv_obj_scroll_to_y(g_res_list, 0, LV_ANIM_OFF);
    }
    g_res_cnt = 0;
    refresh_top_bar_layout();
    set_view_mode(0);
#else
    (void)clear_kw;
#endif
}

void pg_search_reset_scroll(void)
{
#ifndef HOST_TEST
    g_saved_res_scroll_y = 0;
#endif
}

void pg_search_restore_scroll(void)
{
#ifndef HOST_TEST
    if (g_res_list && g_in_results && g_saved_res_scroll_y > 0) {
        lv_obj_update_layout(g_res_list);
        lv_obj_scroll_to_y(g_res_list, g_saved_res_scroll_y, LV_ANIM_OFF);
    }
#endif
}

void pg_search_tick(void)
{
#ifndef HOST_TEST
    if (g_hist_clr_confirm && lv_tick_elaps(g_hist_clr_tick) >= 4000u) {
        set_hist_clr_confirm(0);
    }
#endif
}

int page_search_handle_back(void)
{
#ifndef HOST_TEST
    if (g_in_results) {
        app_ctrl_search_back_discovery();
        return 1;
    }
    g_saved_res_scroll_y = 0;
    ui_show(PAGE_HOME);
    return 1;
#else
    ui_show(PAGE_HOME);
    return 1;
#endif
}

void pg_search_set_video_results(const HomeItem *items, int n)
{
    BsSearchResultItem tmp[16];
    int cap = (items && n > 0) ? (n < 16 ? n : 16) : 0;
    for (int i = 0; i < cap; ++i) {
        memset(&tmp[i], 0, sizeof tmp[i]);
        tmp[i].kind = BS_SEARCH_TYPE_VIDEO;
        snprintf(tmp[i].bvid, sizeof tmp[i].bvid, "%s", items[i].bvid ? items[i].bvid : "");
        tmp[i].dur_s = items[i].dur_s;
        snprintf(tmp[i].title, sizeof tmp[i].title, "%s", items[i].title ? items[i].title : "");
        snprintf(tmp[i].subtitle, sizeof tmp[i].subtitle, "%s", items[i].up ? items[i].up : "UP主");
        snprintf(tmp[i].badge, sizeof tmp[i].badge, "%02d:%02d", items[i].dur_s / 60, items[i].dur_s % 60);
    }
    pg_search_set_typed_results(BS_SEARCH_TYPE_VIDEO, tmp, cap, 0, 0, 0, NULL);
}

#ifndef HOST_TEST
lv_obj_t *page_search_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_search_root = root;
    g_cur_kw[0] = '\0';
    g_res_cnt = 0;
    g_sug_cnt = 0;
    g_cur_kind = BS_SEARCH_TYPE_VIDEO;
    g_cur_sort = 0;
    g_in_results = 0;
    g_hist_clr_confirm = 0;
    g_hist_long_consumed = 0;
    g_sug_row = NULL;
    g_more_btn = NULL;
    memset(g_res_img, 0, sizeof g_res_img);
    memset(g_res_cov_px, 0, sizeof g_res_cov_px);
    memset(g_res_cov_stamp, 0, sizeof g_res_cov_stamp);
    g_res_cov_live = 0;
    g_res_cov_clock = 0;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int bpad = m->pad / 2;
    int pad_v = 3;
    int bar_ih = topH - pad_v * 2;
    int bodyH = m->H - topH;

    /* 1. 顶部搜索栏 */
    lv_obj_t *bar = lv_obj_create(root);
    th_style_panel_flat(bar, TH_CARD, 0, 0);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, m->W, topH);
    lv_obj_set_style_border_color(bar, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);

    g_back_btn = lv_button_create(bar);
    th_style_btn_compact(g_back_btn, TH_BORDER, 4);
    lv_obj_set_pos(g_back_btn, bpad, pad_v);
    lv_obj_set_size(g_back_btn, m->navW, bar_ih);
    lv_obj_t *bkl = lv_label_create(g_back_btn);
    lv_label_set_text(bkl, "返回");
    lv_obj_set_style_text_font(bkl, fm, 0);
    lv_obj_set_style_text_color(bkl, lv_color_white(), 0);
    lv_obj_center(bkl);
    lv_obj_add_event_cb(g_back_btn, search_back_cb, LV_EVENT_CLICKED, NULL);

    g_inp_btn = lv_button_create(bar);
    th_style_btn_compact(g_inp_btn, TH_BG, bar_ih / 2);
    lv_obj_set_style_border_color(g_inp_btn, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(g_inp_btn, 1, 0);
    g_inp_lbl = lv_label_create(g_inp_btn);
    lv_label_set_long_mode(g_inp_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_inp_lbl, fb, 0);
    lv_obj_align(g_inp_lbl, LV_ALIGN_LEFT_MID, m->pad, 0);
    lv_obj_add_event_cb(g_inp_btn, search_bar_click_cb, LV_EVENT_CLICKED, NULL);

    g_clr_kw_btn = lv_button_create(bar);
    th_style_btn_compact(g_clr_kw_btn, TH_BORDER, bar_ih / 2);
    lv_obj_t *clrl = lv_label_create(g_clr_kw_btn);
    lv_label_set_text(clrl, "×");
    lv_obj_set_style_text_font(clrl, fb, 0);
    lv_obj_set_style_text_color(clrl, lv_color_white(), 0);
    lv_obj_center(clrl);
    lv_obj_add_event_cb(g_clr_kw_btn, search_clear_kw_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(g_clr_kw_btn, LV_OBJ_FLAG_HIDDEN);

    g_go_btn = lv_button_create(bar);
    th_style_btn_compact(g_go_btn, TH_ACCENT, 4);
    lv_obj_set_pos(g_go_btn, m->W - bpad - m->navW, pad_v);
    lv_obj_set_size(g_go_btn, m->navW, bar_ih);
    lv_obj_t *gol = lv_label_create(g_go_btn);
    lv_label_set_text(gol, "搜");
    lv_obj_set_style_text_font(gol, fm, 0);
    lv_obj_set_style_text_color(gol, lv_color_white(), 0);
    lv_obj_center(gol);
    lv_obj_add_event_cb(g_go_btn, search_go_cb, LV_EVENT_CLICKED, NULL);

    refresh_top_bar_layout();

    /* 2. 发现态容器（左搜索记录 + 右热门搜索，无历史时热搜全宽） */
    int hdrH = search_font_lh(m->fontMeta) + 8;
    g_disc_pane = lv_obj_create(root);
    th_style_panel_flat(g_disc_pane, TH_BG, 0, 0);
    lv_obj_set_pos(g_disc_pane, 0, topH);
    lv_obj_set_size(g_disc_pane, m->W, bodyH);

    g_hist_sec = lv_obj_create(g_disc_pane);
    th_style_panel_flat(g_hist_sec, TH_BG, 0, 0);
    lv_obj_set_pos(g_hist_sec, 0, 0);
    lv_obj_set_size(g_hist_sec, leftW, bodyH);

    g_hist_hdr_lbl = lv_label_create(g_hist_sec);
    lv_label_set_text(g_hist_hdr_lbl, "搜索记录");
    lv_obj_set_pos(g_hist_hdr_lbl, m->pad, 4);
    lv_obj_set_style_text_font(g_hist_hdr_lbl, fm, 0);
    lv_obj_set_style_text_color(g_hist_hdr_lbl, th_color(TH_INFO), 0);

    int clr_bw = m->navW;
    int clr_bh = hdrH - 4;
    if (clr_bh < 16) clr_bh = 16;
    g_hist_clr_btn = lv_button_create(g_hist_sec);
    th_style_btn_compact(g_hist_clr_btn, TH_BORDER, 4);
    lv_obj_set_pos(g_hist_clr_btn, leftW - clr_bw - bpad, 2);
    lv_obj_set_size(g_hist_clr_btn, clr_bw, clr_bh);
    g_hist_clr_lbl = lv_label_create(g_hist_clr_btn);
    lv_label_set_text(g_hist_clr_lbl, "清空");
    lv_obj_set_style_text_font(g_hist_clr_lbl, fm, 0);
    lv_obj_set_style_text_color(g_hist_clr_lbl, lv_color_white(), 0);
    lv_obj_center(g_hist_clr_lbl);
    lv_obj_add_event_cb(g_hist_clr_btn, hist_clear_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_hist_box = lv_obj_create(g_hist_sec);
    th_style_panel_flat(g_hist_box, TH_BG, 0, bpad);
    lv_obj_add_flag(g_hist_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_hist_box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_hist_box, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_pos(g_hist_box, 0, hdrH);
    lv_obj_set_size(g_hist_box, leftW, bodyH - hdrH);
    lv_obj_set_flex_flow(g_hist_box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(g_hist_box, bpad, 0);
    lv_obj_set_style_pad_column(g_hist_box, bpad, 0);
    lv_obj_add_event_cb(g_hist_box, disc_scroll_cb, LV_EVENT_SCROLL_BEGIN, NULL);

    g_disc_div = lv_obj_create(g_disc_pane);
    th_style_panel_flat(g_disc_div, TH_BORDER, 0, 0);
    lv_obj_set_pos(g_disc_div, leftW, 4);
    lv_obj_set_size(g_disc_div, 1, bodyH - 8);

    g_hot_sec = lv_obj_create(g_disc_pane);
    th_style_panel_flat(g_hot_sec, TH_BG, 0, 0);

    g_hot_hdr_lbl = lv_label_create(g_hot_sec);
    lv_label_set_text(g_hot_hdr_lbl, "热门搜索");
    lv_obj_set_pos(g_hot_hdr_lbl, m->pad, 4);
    lv_obj_set_style_text_font(g_hot_hdr_lbl, fm, 0);
    lv_obj_set_style_text_color(g_hot_hdr_lbl, th_color(TH_INFO), 0);

    g_hot_hint_lbl = lv_label_create(g_hot_sec);
    lv_label_set_text(g_hot_hint_lbl, "点热词直搜");
    lv_obj_set_style_text_font(g_hot_hint_lbl, fm, 0);
    lv_obj_set_style_text_color(g_hot_hint_lbl, lv_color_hex(0x6E768Au), 0);

    g_hot_box = lv_obj_create(g_hot_sec);
    th_style_panel_flat(g_hot_box, TH_BG, 0, bpad);
    lv_obj_add_flag(g_hot_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_hot_box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_hot_box, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(g_hot_box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(g_hot_box, bpad, 0);
    lv_obj_set_style_pad_column(g_hot_box, bpad, 0);
    lv_obj_add_event_cb(g_hot_box, disc_scroll_cb, LV_EVENT_SCROLL_BEGIN, NULL);

    /* 3. 结果态容器（全宽分类/排序栏 + 单列图文结果列表） */
    int type_bar_h = m->barH + 2;
    g_res_pane = lv_obj_create(root);
    th_style_panel_flat(g_res_pane, TH_BG, 0, 0);
    lv_obj_set_pos(g_res_pane, 0, topH);
    lv_obj_set_size(g_res_pane, m->W, bodyH);
    lv_obj_add_flag(g_res_pane, LV_OBJ_FLAG_HIDDEN);

    static const char *k_types[4] = { "视频", "UP", "番剧", "影视" };
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *tb = lv_button_create(g_res_pane);
        th_style_btn_compact(tb, i == 0 ? TH_ACCENT : TH_BORDER, 4);
        lv_obj_t *tl = lv_label_create(tb);
        lv_label_set_text(tl, k_types[i]);
        lv_obj_set_style_text_font(tl, fm, 0);
        lv_obj_set_style_text_color(tl, lv_color_white(), 0);
        lv_obj_center(tl);
        lv_obj_add_event_cb(tb, type_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        g_type_btns[i] = tb;
    }

    g_sort_btn = lv_button_create(g_res_pane);
    th_style_btn_compact(g_sort_btn, TH_CARD, 4);
    lv_obj_set_style_border_color(g_sort_btn, th_color(TH_INFO), 0);
    lv_obj_set_style_border_width(g_sort_btn, 1, 0);
    g_sort_lbl = lv_label_create(g_sort_btn);
    lv_label_set_text(g_sort_lbl, "综合");
    lv_obj_set_style_text_font(g_sort_lbl, fm, 0);
    lv_obj_set_style_text_color(g_sort_lbl, th_color(TH_INFO), 0);
    lv_obj_center(g_sort_lbl);
    lv_obj_add_event_cb(g_sort_btn, sort_cycle_cb, LV_EVENT_CLICKED, NULL);

    g_disc_btn = lv_button_create(g_res_pane);
    th_style_btn_compact(g_disc_btn, TH_CARD, 4);
    lv_obj_set_style_border_color(g_disc_btn, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(g_disc_btn, 1, 0);
    lv_obj_t *dl = lv_label_create(g_disc_btn);
    lv_label_set_text(dl, "热词");
    lv_obj_set_style_text_font(dl, fm, 0);
    lv_obj_set_style_text_color(dl, th_color(TH_INFO), 0);
    lv_obj_center(dl);
    lv_obj_add_event_cb(g_disc_btn, disc_btn_cb, LV_EVENT_CLICKED, NULL);

    refresh_type_bar();

    g_res_list = lv_obj_create(g_res_pane);
    th_style_panel_flat(g_res_list, TH_BG, 0, bpad);
    lv_obj_add_flag(g_res_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_res_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_res_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_res_list, 0, type_bar_h);
    lv_obj_set_size(g_res_list, m->W, bodyH - type_bar_h);
    lv_obj_set_flex_flow(g_res_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_res_list, bpad, 0);
    lv_obj_add_event_cb(g_res_list, res_list_scroll_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(g_res_list, res_list_scroll_cb, LV_EVENT_SCROLL_END, NULL);

    static const char *k_default_hot[6] = { "鬼畜", "科技", "音乐", "游戏", "美食", "动画" };
    pg_search_set_hot(k_default_hot, 6);
    app_ctrl_search_init();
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
    if (g_res_list && g_in_results) {
        g_saved_res_scroll_y = lv_obj_get_scroll_y(g_res_list);
    }
    drop_all_res_covers();
    g_res_cnt = 0;
    g_sug_cnt = 0;
    g_hist_clr_confirm = 0;
    g_inp_btn = NULL;
    g_inp_lbl = NULL;
    g_clr_kw_btn = NULL;
    g_go_btn = NULL;
    g_back_btn = NULL;
    g_disc_pane = NULL;
    g_hist_sec = NULL;
    g_hist_hdr_lbl = NULL;
    g_hist_clr_btn = NULL;
    g_hist_clr_lbl = NULL;
    g_hist_box = NULL;
    g_disc_div = NULL;
    g_hot_sec = NULL;
    g_hot_hdr_lbl = NULL;
    g_hot_hint_lbl = NULL;
    g_hot_box = NULL;
    g_res_pane = NULL;
    for (int i = 0; i < 4; ++i) g_type_btns[i] = NULL;
    g_sort_btn = NULL;
    g_sort_lbl = NULL;
    g_disc_btn = NULL;
    g_res_list = NULL;
    g_sug_row = NULL;
    g_more_btn = NULL;
    g_search_root = NULL;
#endif
}
