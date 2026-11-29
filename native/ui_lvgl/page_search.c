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
#define SEARCH_MAX_RES   40
#define SEARCH_MAX_PILLS 12

static lv_obj_t *g_search_root = NULL;
static lv_obj_t *g_inp_lbl = NULL;
static lv_obj_t *g_pill_hdr_lbl = NULL;
static lv_obj_t *g_hot_reset_btn = NULL;
static lv_obj_t *g_hot_box = NULL;
static lv_obj_t *g_type_btns[4];
static lv_obj_t *g_sort_btn = NULL;
static lv_obj_t *g_sort_lbl = NULL;
static lv_obj_t *g_res_list = NULL;

static BsSearchResultItem g_res[SEARCH_MAX_RES];
static int g_res_cnt = 0;
static int g_cur_kind = BS_SEARCH_TYPE_VIDEO;
static int g_cur_sort = 0;
static char g_pill_kw[SEARCH_MAX_PILLS][96];
static char g_cur_kw[96] = { 0 };
static char g_def_kw[96] = { 0 };
static char g_def_show[96] = { 0 };

static const char *k_sort_names[4] = { "综合", "播放", "最新", "弹幕" };

static void search_bar_click_cb(lv_event_t *e)
{
    (void)e;
    char pay[256];
    snprintf(pay, sizeof pay,
             "{\"uuid\":\"kb_search\",\"text\":\"\",\"hint\":\"搜视频/UP/番剧/BV/av/ss/ep\",\"inputType\":\"ZhCNPreferred\"}");
    aq_push(AQ_OPEN_KEYBOARD, pay);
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
    ui_show(PAGE_HOME);
}

static void hot_reset_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_search_reset_hot();
}

static void hot_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < SEARCH_MAX_PILLS && g_pill_kw[idx][0]) {
        app_ctrl_search(g_pill_kw[idx]);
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

static void refresh_type_bar(void)
{
    const LayoutMetrics *m = lm_get();
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int bpad = m->pad / 2;
    int gap = 3;
    int avail = rightW - bpad * 2;
    int show_sort = (g_cur_kind == BS_SEARCH_TYPE_VIDEO);
    int n_btn = show_sort ? 5 : 4;
    int bw = (avail - gap * (n_btn - 1)) / n_btn;
    int bh = m->barH - 2;

    for (int i = 0; i < 4; ++i) {
        if (!g_type_btns[i]) continue;
        lv_obj_set_pos(g_type_btns[i], leftW + bpad + i * (bw + gap), topH + bpad);
        lv_obj_set_size(g_type_btns[i], bw, bh);
        lv_obj_set_style_bg_color(g_type_btns[i], th_color(g_cur_kind == i ? TH_ACCENT : TH_BORDER), 0);
    }
    if (g_sort_btn) {
        if (show_sort) {
            lv_obj_remove_flag(g_sort_btn, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(g_sort_btn, leftW + bpad + 4 * (bw + gap), topH + bpad);
            lv_obj_set_size(g_sort_btn, bw, bh);
            if (g_sort_lbl) lv_label_set_text(g_sort_lbl, k_sort_names[g_cur_sort % 4]);
        } else {
            lv_obj_add_flag(g_sort_btn, LV_OBJ_FLAG_HIDDEN);
        }
    }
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

void pg_search_set_default_kw(const char *show_name, const char *keyword)
{
#ifndef HOST_TEST
    snprintf(g_def_show, sizeof g_def_show, "%s", (show_name && show_name[0]) ? show_name : "");
    snprintf(g_def_kw, sizeof g_def_kw, "%s", (keyword && keyword[0]) ? keyword : "");
    if (g_inp_lbl && !g_cur_kw[0]) {
        if (g_def_show[0]) lv_label_set_text(g_inp_lbl, g_def_show);
        else lv_label_set_text(g_inp_lbl, "输入词或 BV/av/ss/ep 直达...");
        lv_obj_set_style_text_color(g_inp_lbl, th_color(TH_INFO), 0);
    }
#else
    (void)show_name; (void)keyword;
#endif
}

void pg_search_set_query_state(const char *kw, const char *status)
{
#ifndef HOST_TEST
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    if (kw && kw[0]) snprintf(g_cur_kw, sizeof g_cur_kw, "%s", kw);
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

void pg_search_set_pills(const char *header, const char * const *labels,
                         const char * const *kws, int n, int is_suggest)
{
#ifndef HOST_TEST
    if (g_pill_hdr_lbl && header && header[0]) {
        lv_label_set_text(g_pill_hdr_lbl, header);
    }
    if (g_hot_reset_btn) {
        if (is_suggest) lv_obj_remove_flag(g_hot_reset_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_hot_reset_btn, LV_OBJ_FLAG_HIDDEN);
    }
    if (!g_hot_box) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_hot_box);
    lv_obj_scroll_to_y(g_hot_box, 0, LV_ANIM_OFF);
    if (!labels || n <= 0) return;

    int cap = n < SEARCH_MAX_PILLS ? n : SEARCH_MAX_PILLS;
    for (int i = 0; i < cap; ++i) {
        const char *lbl = labels[i];
        const char *kw = (kws && kws[i] && kws[i][0]) ? kws[i] : lbl;
        if (!lbl || !lbl[0] || !kw || !kw[0]) continue;
        snprintf(g_pill_kw[i], sizeof g_pill_kw[i], "%s", kw);
        lv_obj_t *b = lv_button_create(g_hot_box);
        th_style_btn_compact(b, TH_CARD, m->barH / 2);
        lv_obj_set_style_border_color(b, th_color(is_suggest ? TH_INFO : TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad, 0);
        lv_obj_set_style_pad_ver(b, m->pad / 2, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, lbl);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_add_event_cb(b, hot_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
#else
    (void)header; (void)labels; (void)kws; (void)n; (void)is_suggest;
#endif
}

void pg_search_set_hot(const char **items, int n)
{
    pg_search_set_pills("热门搜索", items, items, n, 0);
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

static void render_res_row(int idx)
{
#ifndef HOST_TEST
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int item_w = rightW - m->pad * 2;
    int item_h = m->fontMeta * 2 + 12;

    const BsSearchResultItem *it = &g_res[idx];
    lv_obj_t *b = lv_button_create(g_res_list);
    th_style_btn_compact(b, TH_BG, 4);
    lv_obj_set_size(b, item_w, item_h);
    lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_pad_hor(b, m->pad / 2, 0);

    lv_obj_t *l1 = lv_label_create(b);
    lv_label_set_text(l1, it->title[0] ? it->title : "未知标题");
    lv_obj_set_pos(l1, 0, 2);
    lv_obj_set_size(l1, item_w - m->pad, m->fontMeta + 3);
    lv_label_set_long_mode(l1, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(l1, fm, 0);
    lv_obj_set_style_text_color(l1, lv_color_white(), 0);

    char sub[160];
    if (it->kind == BS_SEARCH_TYPE_UP) {
        snprintf(sub, sizeof sub, "粉丝 %lld  %s  %s",
                 (long long)it->stat_num, it->badge, it->subtitle);
    } else if (it->kind == BS_SEARCH_TYPE_BANGUMI || it->kind == BS_SEARCH_TYPE_FT) {
        snprintf(sub, sizeof sub, "%s  %s", it->badge, it->subtitle);
    } else {
        snprintf(sub, sizeof sub, "%s · %s · 播放%lld",
                 it->subtitle[0] ? it->subtitle : "UP",
                 it->badge[0] ? it->badge : "00:00",
                 (long long)it->stat_num);
    }
    lv_obj_t *l2 = lv_label_create(b);
    lv_label_set_text(l2, sub);
    lv_obj_set_pos(l2, 0, m->fontMeta + 6);
    lv_obj_set_size(l2, item_w - m->pad, m->fontMeta + 2);
    lv_label_set_long_mode(l2, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(l2, fm, 0);
    lv_obj_set_style_text_color(l2, th_color(TH_INFO), 0);

    lv_obj_add_event_cb(b, res_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);
#else
    (void)idx;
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

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int item_w = rightW - m->pad * 2;

    if (!append) {
        lv_obj_clean(g_res_list);
        lv_obj_scroll_to_y(g_res_list, 0, LV_ANIM_OFF);
        g_res_cnt = 0;
    } else {
        /* 若底部存在“加载更多”按钮，先移除尾节点再追加 */
        uint32_t cc = lv_obj_get_child_count(g_res_list);
        if (cc > (uint32_t)g_res_cnt) {
            lv_obj_t *last = lv_obj_get_child(g_res_list, (int32_t)(cc - 1));
            if (last) lv_obj_delete(last);
        }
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

    int start = g_res_cnt;
    for (int i = 0; i < n && g_res_cnt < SEARCH_MAX_RES; ++i) {
        g_res[g_res_cnt] = items[i];
        render_res_row(g_res_cnt);
        g_res_cnt++;
    }
    (void)start;

    if (has_more && g_res_cnt < SEARCH_MAX_RES) {
        lv_obj_t *mb = lv_button_create(g_res_list);
        th_style_btn_compact(mb, TH_BORDER, 4);
        lv_obj_set_size(mb, item_w, m->barH);
        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text(ml, "加载更多结果");
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, lv_color_white(), 0);
        lv_obj_center(ml);
        lv_obj_add_event_cb(mb, more_click_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
#else
    (void)kind; (void)items; (void)n; (void)append; (void)has_more; (void)sort_idx; (void)err;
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
    g_cur_kind = BS_SEARCH_TYPE_VIDEO;
    g_cur_sort = 0;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int topH = 0, leftW = 0, rightW = 0;
    pg_search_rects(&topH, &leftW, &rightW);
    int bpad = m->pad / 2;
    int bar_iw = m->W - bpad * 2;
    int bar_ih = topH - bpad * 2;
    int go_w = m->navW - 4;
    int inp_w = bar_iw - m->navW - go_w - bpad * 2;

    lv_obj_t *bar = lv_obj_create(root);
    th_style_panel_flat(bar, TH_CARD, 0, bpad);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, m->W, topH);

    lv_obj_t *inp = lv_button_create(bar);
    th_style_btn_compact(inp, TH_BG, 4);
    lv_obj_set_pos(inp, 0, 0);
    lv_obj_set_size(inp, inp_w, bar_ih);
    lv_obj_set_style_border_color(inp, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(inp, 1, 0);
    g_inp_lbl = lv_label_create(inp);
    lv_label_set_text(g_inp_lbl, g_def_show[0] ? g_def_show : "输入词或 BV/av/ss/ep 直达...");
    lv_obj_set_width(g_inp_lbl, inp_w - m->pad * 2);
    lv_label_set_long_mode(g_inp_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_inp_lbl, fb, 0);
    lv_obj_set_style_text_color(g_inp_lbl, th_color(TH_INFO), 0);
    lv_obj_align(g_inp_lbl, LV_ALIGN_LEFT_MID, m->pad, 0);
    lv_obj_add_event_cb(inp, search_bar_click_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *go = lv_button_create(bar);
    th_style_btn_compact(go, TH_INFO, 4);
    lv_obj_set_pos(go, inp_w + bpad, 0);
    lv_obj_set_size(go, go_w, bar_ih);
    lv_obj_t *gol = lv_label_create(go);
    lv_label_set_text(gol, "搜");
    lv_obj_set_style_text_font(gol, fm, 0);
    lv_obj_set_style_text_color(gol, lv_color_white(), 0);
    lv_obj_center(gol);
    lv_obj_add_event_cb(go, search_go_cb, LV_EVENT_CLICKED, NULL);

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
    int hdrH = m->barH;
    g_pill_hdr_lbl = lv_label_create(root);
    lv_label_set_text(g_pill_hdr_lbl, "热门搜索");
    lv_obj_set_pos(g_pill_hdr_lbl, m->pad, topH + bpad + 2);
    lv_obj_set_style_text_font(g_pill_hdr_lbl, fm, 0);
    lv_obj_set_style_text_color(g_pill_hdr_lbl, th_color(TH_INFO), 0);

    g_hot_reset_btn = lv_button_create(root);
    th_style_btn_compact(g_hot_reset_btn, TH_BORDER, 4);
    lv_obj_set_pos(g_hot_reset_btn, leftW - m->navW - m->pad, topH + bpad);
    lv_obj_set_size(g_hot_reset_btn, m->navW, hdrH - 4);
    lv_obj_t *hrl = lv_label_create(g_hot_reset_btn);
    lv_label_set_text(hrl, "热搜");
    lv_obj_set_style_text_font(hrl, fm, 0);
    lv_obj_set_style_text_color(hrl, lv_color_white(), 0);
    lv_obj_center(hrl);
    lv_obj_add_event_cb(g_hot_reset_btn, hot_reset_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(g_hot_reset_btn, LV_OBJ_FLAG_HIDDEN);

    g_hot_box = lv_obj_create(root);
    th_style_panel_flat(g_hot_box, TH_BG, 0, bpad);
    lv_obj_add_flag(g_hot_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_hot_box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_hot_box, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_pos(g_hot_box, 0, topH + hdrH + 2);
    lv_obj_set_size(g_hot_box, leftW, bodyH - hdrH - 2);
    lv_obj_set_flex_flow(g_hot_box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(g_hot_box, bpad, 0);
    lv_obj_set_style_pad_column(g_hot_box, bpad, 0);

    /* 右侧分类栏：视频 | UP | 番剧 | 影视 + 排序 */
    static const char *k_types[4] = { "视频", "UP", "番剧", "影视" };
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *tb = lv_button_create(root);
        th_style_btn_compact(tb, i == 0 ? TH_ACCENT : TH_BORDER, 4);
        lv_obj_t *tl = lv_label_create(tb);
        lv_label_set_text(tl, k_types[i]);
        lv_obj_set_style_text_font(tl, fm, 0);
        lv_obj_set_style_text_color(tl, lv_color_white(), 0);
        lv_obj_center(tl);
        lv_obj_add_event_cb(tb, type_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        g_type_btns[i] = tb;
    }
    g_sort_btn = lv_button_create(root);
    th_style_btn_compact(g_sort_btn, TH_CARD, 4);
    lv_obj_set_style_border_color(g_sort_btn, th_color(TH_INFO), 0);
    lv_obj_set_style_border_width(g_sort_btn, 1, 0);
    g_sort_lbl = lv_label_create(g_sort_btn);
    lv_label_set_text(g_sort_lbl, "综合");
    lv_obj_set_style_text_font(g_sort_lbl, fm, 0);
    lv_obj_set_style_text_color(g_sort_lbl, th_color(TH_INFO), 0);
    lv_obj_center(g_sort_lbl);
    lv_obj_add_event_cb(g_sort_btn, sort_cycle_cb, LV_EVENT_CLICKED, NULL);

    refresh_type_bar();

    int list_y = topH + m->barH + 2;
    g_res_list = lv_obj_create(root);
    th_style_panel_flat(g_res_list, TH_CARD, 0, bpad);
    lv_obj_add_flag(g_res_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_res_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_res_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_res_list, leftW, list_y);
    lv_obj_set_size(g_res_list, rightW, m->H - list_y);
    lv_obj_set_flex_flow(g_res_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_res_list, bpad, 0);

    lv_obj_t *hint = lv_label_create(g_res_list);
    lv_label_set_text(hint, "点上方输入框、搜默认词或左侧热词");
    lv_obj_set_style_text_font(hint, fm, 0);
    lv_obj_set_style_text_color(hint, th_color(TH_INFO), 0);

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
    g_res_cnt = 0;
    g_inp_lbl = NULL;
    g_pill_hdr_lbl = NULL;
    g_hot_reset_btn = NULL;
    g_hot_box = NULL;
    for (int i = 0; i < 4; ++i) g_type_btns[i] = NULL;
    g_sort_btn = NULL;
    g_sort_lbl = NULL;
    g_res_list = NULL;
    g_search_root = NULL;
#endif
}
