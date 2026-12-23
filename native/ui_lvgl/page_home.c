#include "ui_lvgl/pages.h"
#include "ui_lvgl/cover_lru.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/dither.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/nav_icons.h"
#include "ui_lvgl/page_login.h"
#include "ui_lvgl/app_controller.h"
#include "bili_sdk/image_url.h"
#include "common/clamp.h"
#include "common/log_util.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#endif

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const HomeFeedSource *g_feed_src = NULL;
static int g_cur_tab = 0;

#ifndef HOST_TEST
#define HOME_MAX_CARDS  48
#define HOME_COVER_LRU  20
#define HOME_MAX_DYN_UP 20
#define HOME_NAV_COUNT  10

typedef struct {
    NavIconId icon;
    int       kind; /* 0=首页Tab, 1=搜索, 2=我的/直达子视图 */
    int       arg;
} HomeNavSlot;

static const HomeNavSlot k_nav_slots[HOME_NAV_COUNT] = {
    { NAV_ICON_HOME,    0, 0 },
    { NAV_ICON_HOT,     0, 1 },
    { NAV_ICON_DYN,     0, 2 },
    { NAV_ICON_SEARCH,  1, 0 },
    { NAV_ICON_USER,    2, LOGIN_VIEW_INFO },
    { NAV_ICON_HISTORY, 2, LOGIN_VIEW_HIST },
    { NAV_ICON_LATER,   2, LOGIN_VIEW_LATER },
    { NAV_ICON_FAV,     2, LOGIN_VIEW_FAV_DIR },
    { NAV_ICON_PGC,     2, LOGIN_VIEW_PGC },
    { NAV_ICON_CACHE,   2, LOGIN_VIEW_CACHE }
};

typedef struct {
    char bvid[32];
    long long cid;
    char title[192];
    char up[64];
    int dur_s;
} CardMeta;

static lv_obj_t *g_home_root = NULL;
static lv_obj_t *g_nav_bar = NULL;
static lv_obj_t *g_sub_bar = NULL;
static lv_obj_t *g_tape = NULL;
static lv_obj_t *g_nav_btns[HOME_NAV_COUNT];
static lv_obj_t *g_nav_imgs[HOME_NAV_COUNT];
static int32_t g_nav_scroll_y = 0;
static int g_nav_icon_sz = 20;
static lv_obj_t *g_tail_btn = NULL;
static lv_obj_t *g_tail_lbl = NULL;
static lv_obj_t *g_tail_pad = NULL;
static lv_obj_t *g_dislike_modal = NULL;
static int g_dislike_idx = -1;
static int g_suppress_card_click = 0;

static CardMeta g_cards[HOME_MAX_CARDS];
static lv_obj_t *g_card_cov[HOME_MAX_CARDS];
static lv_obj_t *g_card_img[HOME_MAX_CARDS];
static lv_image_dsc_t g_card_dsc[HOME_MAX_CARDS];
static uint8_t *g_card_px[HOME_MAX_CARDS];
static uint32_t g_card_stamp[HOME_MAX_CARDS];
static uint32_t g_cov_clock = 0;
static int g_card_cnt = 0;

static int g_hot_sub = HOT_SUB_POPULAR;
static int g_has_more = 1;
static int g_loading_more = 0;

typedef struct {
    int64_t mid;
    char    uname[64];
} DynUpPill;
static DynUpPill g_dyn_ups[HOME_MAX_DYN_UP];
static int g_dyn_up_cnt = 0;
static int64_t g_dyn_active_mid = 0;

static void home_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static void drop_cover_slot(int i)
{
    if (i < 0 || i >= HOME_MAX_CARDS) return;
    if (g_card_img[i]) {
        lv_image_set_src(g_card_img[i], NULL);
        lv_obj_add_flag(g_card_img[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (g_card_px[i]) {
        lv_image_cache_drop(&g_card_dsc[i]);
        free(g_card_px[i]);
        g_card_px[i] = NULL;
    }
    memset(&g_card_dsc[i], 0, sizeof g_card_dsc[i]);
    g_card_stamp[i] = 0;
}

static void free_card_covers(void)
{
    for (int i = 0; i < HOME_MAX_CARDS; ++i) {
        drop_cover_slot(i);
        g_card_cov[i] = NULL;
        g_card_img[i] = NULL;
    }
    g_cov_clock = 0;
    g_tail_btn = NULL;
    g_tail_lbl = NULL;
    g_tail_pad = NULL;
}

static void refresh_nav_highlight(void)
{
    for (int i = 0; i < HOME_NAV_COUNT; ++i) {
        if (!g_nav_btns[i]) continue;
        int act = (k_nav_slots[i].kind == 0 && k_nav_slots[i].arg == g_cur_tab);
        lv_obj_set_style_bg_color(g_nav_btns[i], th_color(act ? TH_ACCENT : TH_BG), 0);
        lv_obj_set_style_border_width(g_nav_btns[i], act ? 0 : 1, 0);
        if (g_nav_imgs[i]) {
            const lv_image_dsc_t *dsc = nav_icon_get_dsc(k_nav_slots[i].icon, g_nav_icon_sz, act);
            if (dsc) lv_image_set_src(g_nav_imgs[i], dsc);
        }
    }
}

static void hot_sub_click_cb(lv_event_t *e)
{
    int sub = (int)(intptr_t)lv_event_get_user_data(e);
    g_hot_sub = sub;
    app_ctrl_set_hot_sub(sub);
}

static void dyn_up_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    int64_t mid = (idx >= 0 && idx < g_dyn_up_cnt) ? g_dyn_ups[idx].mid : 0;
    g_dyn_active_mid = mid;
    app_ctrl_set_dyn_up(mid);
}

static int effective_sub_bar_h(void)
{
    const LayoutMetrics *m = lm_get();
    if (g_cur_tab == 1 || g_cur_tab == 2) return m->barH + 2;
    return 0;
}

static void rebuild_sub_bar(void)
{
    if (!g_sub_bar || !g_tape) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int sub_h = effective_sub_bar_h();

    if (sub_h <= 0) {
        lv_obj_add_flag(g_sub_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(g_tape, m->navW, 0);
        lv_obj_set_size(g_tape, m->W - m->navW, m->H);
        return;
    }

    lv_obj_remove_flag(g_sub_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(g_sub_bar, m->navW, 0);
    lv_obj_set_size(g_sub_bar, m->W - m->navW, sub_h);
    lv_obj_set_pos(g_tape, m->navW, sub_h);
    lv_obj_set_size(g_tape, m->W - m->navW, m->H - sub_h);

    lv_obj_clean(g_sub_bar);
    lv_obj_scroll_to_x(g_sub_bar, 0, LV_ANIM_OFF);
    int pill_h = sub_h - 4;
    if (g_cur_tab == 1) {
        static const char *k_subs[4] = { "热门", "排行", "每周", "入站" };
        int pw = ((m->W - m->navW) - m->pad * 5) / 4;
        for (int i = 0; i < 4; ++i) {
            lv_obj_t *b = lv_button_create(g_sub_bar);
            th_style_btn_compact(b, g_hot_sub == i ? TH_ACCENT : TH_CARD, 4);
            lv_obj_set_size(b, pw, pill_h);
            lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_t *l = lv_label_create(b);
            lv_label_set_text(l, k_subs[i]);
            lv_obj_set_style_text_font(l, fm, 0);
            lv_obj_set_style_text_color(l, lv_color_white(), 0);
            lv_obj_center(l);
            lv_obj_add_event_cb(b, hot_sub_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
    } else if (g_cur_tab == 2) {
        lv_obj_t *allb = lv_button_create(g_sub_bar);
        th_style_btn_compact(allb, g_dyn_active_mid == 0 ? TH_ACCENT : TH_CARD, 4);
        lv_obj_set_size(allb, LV_SIZE_CONTENT, pill_h);
        lv_obj_set_style_pad_hor(allb, m->pad, 0);
        lv_obj_set_style_border_color(allb, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(allb, 1, 0);
        lv_obj_t *al = lv_label_create(allb);
        lv_label_set_text(al, "全部");
        lv_obj_set_style_text_font(al, fm, 0);
        lv_obj_set_style_text_color(al, lv_color_white(), 0);
        lv_obj_center(al);
        lv_obj_add_event_cb(allb, dyn_up_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)-1);

        for (int i = 0; i < g_dyn_up_cnt; ++i) {
            lv_obj_t *b = lv_button_create(g_sub_bar);
            int act = (g_dyn_active_mid == g_dyn_ups[i].mid);
            th_style_btn_compact(b, act ? TH_ACCENT : TH_CARD, 4);
            lv_obj_set_size(b, LV_SIZE_CONTENT, pill_h);
            lv_obj_set_style_pad_hor(b, m->pad, 0);
            lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_t *l = lv_label_create(b);
            lv_label_set_text(l, g_dyn_ups[i].uname);
            lv_obj_set_style_text_font(l, fm, 0);
            lv_obj_set_style_text_color(l, lv_color_white(), 0);
            lv_obj_center(l);
            lv_obj_add_event_cb(b, dyn_up_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        }
    }
}

static void nav_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= HOME_NAV_COUNT) return;
    if (g_nav_bar) g_nav_scroll_y = lv_obj_get_scroll_y(g_nav_bar);
    const HomeNavSlot *slot = &k_nav_slots[idx];
    if (slot->kind == 0) {
        if (slot->arg == 2 && !bs_auth_is_login()) {
            app_ctrl_load_tab(slot->arg);
            return;
        }
        if (slot->arg == g_cur_tab) {
            app_ctrl_refresh_tab();
            return;
        }
        g_cur_tab = slot->arg;
        refresh_nav_highlight();
        rebuild_sub_bar();
        app_ctrl_load_tab(slot->arg);
    } else if (slot->kind == 1) {
        app_ctrl_search_enter_fresh();
        ui_show(PAGE_SEARCH);
    } else if (slot->kind == 2) {
        page_login_open_view(slot->arg, slot->arg != LOGIN_VIEW_INFO);
    }
}

static void tail_btn_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    (void)e;
    if (g_has_more && !g_loading_more && g_card_cnt < HOME_MAX_CARDS) {
        app_ctrl_load_more_home();
    } else {
        app_ctrl_refresh_tab();
    }
}

static void tape_notify_viewport(void)
{
    int vf = 0, vl = 0;
    page_home_visible_range(&vf, &vl);
    if (vl >= vf) {
        app_ctrl_home_viewport_changed(vf, vl);
    }
}

static void tape_scroll_cb(lv_event_t *e)
{
    (void)e;
    tape_notify_viewport();
}

static void tape_scroll_end_cb(lv_event_t *e)
{
    (void)e;
    tape_notify_viewport();
    if (!g_tape || !g_has_more || g_loading_more || g_card_cnt <= 0 || g_card_cnt >= HOME_MAX_CARDS) return;
    const LayoutMetrics *m = lm_get();
    int32_t right_rem = lv_obj_get_scroll_right(g_tape);
    if (right_rem <= m->cardW / 2) {
        app_ctrl_load_more_home();
    }
}

static void close_dislike_modal(void)
{
    if (g_dislike_modal) {
        lv_obj_delete(g_dislike_modal);
        g_dislike_modal = NULL;
    }
    g_dislike_idx = -1;
}

static void dislike_backdrop_cb(lv_event_t *e)
{
    (void)e;
    close_dislike_modal();
}

static void dislike_video_btn_cb(lv_event_t *e)
{
    (void)e;
    int idx = g_dislike_idx;
    char bv[32] = { 0 };
    if (idx >= 0 && idx < g_card_cnt) {
        snprintf(bv, sizeof bv, "%s", g_cards[idx].bvid);
    }
    close_dislike_modal();
    if (bv[0]) app_ctrl_dislike_video(bv);
}

static void dislike_up_btn_cb(lv_event_t *e)
{
    (void)e;
    int idx = g_dislike_idx;
    char up[64] = { 0 };
    if (idx >= 0 && idx < g_card_cnt) {
        snprintf(up, sizeof up, "%s", g_cards[idx].up);
    }
    close_dislike_modal();
    if (up[0]) app_ctrl_dislike_up(up);
}

static void open_dislike_modal(int idx)
{
    if (!g_home_root || idx < 0 || idx >= g_card_cnt) return;
    close_dislike_modal();
    g_dislike_idx = idx;

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);

    g_dislike_modal = lv_obj_create(g_home_root);
    th_style_panel_flat(g_dislike_modal, TH_BG, 0, 0);
    lv_obj_set_style_bg_color(g_dislike_modal, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(g_dislike_modal, LV_OPA_70, 0);
    lv_obj_set_pos(g_dislike_modal, 0, 0);
    lv_obj_set_size(g_dislike_modal, m->W, m->H);
    lv_obj_add_flag(g_dislike_modal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_dislike_modal, dislike_backdrop_cb, LV_EVENT_CLICKED, NULL);

    int box_w = lm_clampi(m->W - m->pad * 6, 260, 420);
    int btn_h = m->barH + 4;
    int box_h = m->fontBody + m->fontMeta + btn_h + m->pad * 3 + 10;
    if (box_h > m->H - m->pad * 2) box_h = m->H - m->pad * 2;

    lv_obj_t *box = lv_obj_create(g_dislike_modal);
    th_style_panel_flat(box, TH_CARD, 8, m->pad);
    lv_obj_set_size(box, box_w, box_h);
    lv_obj_set_style_border_color(box, th_color(TH_ACCENT), 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_center(box);
    lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);

    int iw = box_w - m->pad * 2;
    lv_obj_t *tl = lv_label_create(box);
    lv_label_set_text(tl, g_cards[idx].title[0] ? g_cards[idx].title : g_cards[idx].bvid);
    lv_obj_set_pos(tl, 0, 0);
    lv_obj_set_width(tl, iw);
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(tl, fb, 0);
    lv_obj_set_style_text_color(tl, lv_color_white(), 0);

    lv_obj_t *ul = lv_label_create(box);
    lv_label_set_text_fmt(ul, "UP：%s（可在「我的 → 设置」管理屏蔽）",
                          g_cards[idx].up[0] ? g_cards[idx].up : "未知");
    lv_obj_set_pos(ul, 0, m->fontBody + 4);
    lv_obj_set_width(ul, iw);
    lv_label_set_long_mode(ul, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(ul, fm, 0);
    lv_obj_set_style_text_color(ul, lv_color_hex(0x9BA1B0u), 0);

    int gap = m->pad / 2 + 2;
    int bw = (iw - gap * 2) / 3;
    int by = box_h - m->pad * 2 - btn_h;

    lv_obj_t *b1 = lv_button_create(box);
    th_style_btn_compact(b1, TH_ACCENT, 4);
    lv_obj_set_pos(b1, 0, by);
    lv_obj_set_size(b1, bw, btn_h);
    lv_obj_t *l1 = lv_label_create(b1);
    lv_label_set_text(l1, "不感兴趣");
    lv_obj_set_style_text_font(l1, fm, 0);
    lv_obj_set_style_text_color(l1, lv_color_white(), 0);
    lv_obj_center(l1);
    lv_obj_add_event_cb(b1, dislike_video_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b2 = lv_button_create(box);
    th_style_btn_compact(b2, TH_INFO, 4);
    lv_obj_set_pos(b2, bw + gap, by);
    lv_obj_set_size(b2, bw, btn_h);
    lv_obj_t *l2 = lv_label_create(b2);
    lv_label_set_text(l2, "屏蔽该UP");
    lv_obj_set_style_text_font(l2, fm, 0);
    lv_obj_set_style_text_color(l2, lv_color_white(), 0);
    lv_obj_center(l2);
    lv_obj_add_event_cb(b2, dislike_up_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b3 = lv_button_create(box);
    th_style_btn_compact(b3, TH_BORDER, 4);
    lv_obj_set_pos(b3, (bw + gap) * 2, by);
    lv_obj_set_size(b3, iw - (bw + gap) * 2, btn_h);
    lv_obj_t *l3 = lv_label_create(b3);
    lv_label_set_text(l3, "取消");
    lv_obj_set_style_text_font(l3, fm, 0);
    lv_obj_set_style_text_color(l3, lv_color_white(), 0);
    lv_obj_center(l3);
    lv_obj_add_event_cb(b3, dislike_backdrop_cb, LV_EVENT_CLICKED, NULL);
}

static void card_dislike_x_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    g_suppress_card_click = 1;
    open_dislike_modal(idx);
}

static void card_long_press_cb(lv_event_t *e)
{
    if (g_cur_tab != 0 && g_cur_tab != 1) return;
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    g_suppress_card_click = 1;
    open_dislike_modal(idx);
}

static void card_click_cb(lv_event_t *e)
{
    if (g_suppress_card_click) {
        g_suppress_card_click = 0;
        return;
    }
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_card_cnt) return;
    app_ctrl_open_video(g_cards[idx].bvid, g_cards[idx].cid,
                        g_cards[idx].title, g_cards[idx].up, g_cards[idx].dur_s);
}

static void update_tail_widget(int card_h)
{
    if (!g_tape) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    int next_x = m->pad + g_card_cnt * (m->cardW + m->pad);
    int next_w = m->navW + m->pad * 2;
    if (!g_tail_btn) {
        g_tail_btn = lv_button_create(g_tape);
        th_style_btn_compact(g_tail_btn, TH_CARD, 6);
        lv_obj_set_style_border_color(g_tail_btn, th_color(TH_ACCENT), 0);
        lv_obj_set_style_border_width(g_tail_btn, 1, 0);
        g_tail_lbl = lv_label_create(g_tail_btn);
        lv_obj_set_style_text_align(g_tail_lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(g_tail_lbl, fb, 0);
        lv_obj_set_style_text_color(g_tail_lbl, th_color(TH_INFO), 0);
        lv_obj_center(g_tail_lbl);
        lv_obj_add_event_cb(g_tail_btn, tail_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);

        g_tail_pad = lv_obj_create(g_tape);
        th_style_panel_flat(g_tail_pad, TH_BG, 0, 0);
        lv_obj_set_style_bg_opa(g_tail_pad, LV_OPA_TRANSP, 0);
    }
    lv_obj_set_pos(g_tail_btn, next_x, m->pad);
    lv_obj_set_size(g_tail_btn, next_w, card_h);
    if (g_tail_lbl) {
        if (g_loading_more) lv_label_set_text(g_tail_lbl, "加载\n中...");
        else if (g_has_more && g_card_cnt < HOME_MAX_CARDS) lv_label_set_text(g_tail_lbl, "加载\n更多");
        else lv_label_set_text(g_tail_lbl, "已到底\n点刷新");
    }
    if (g_tail_pad) {
        lv_obj_set_pos(g_tail_pad, next_x + next_w, m->pad);
        lv_obj_set_size(g_tail_pad, m->pad, 4);
    }
}

static void add_cards_range(const HomeItem *items, int n, uint32_t accent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *ft = fa_get(m->fontTitle);
    const lv_font_t *fm = fa_get(m->fontMeta);
    int sub_h = effective_sub_bar_h();
    int eff_card_h = (sub_h > 0) ? (m->H - sub_h - m->pad * 2) : m->cardH;
    int eff_cover_h = (sub_h > 0) ? ((m->coverH * eff_card_h) / m->cardH) : m->coverH;

    int cpad = m->pad / 2;
    int inner_w = m->cardW - cpad * 2;
    int inner_h = eff_card_h - cpad * 2;
    int cover_box_h = eff_cover_h - m->pad;
    if (cover_box_h < m->barH * 2) cover_box_h = eff_cover_h * 4 / 5;
    int pill_h = m->fontMeta + 6;
    int title_y = cover_box_h + 4;
    int title_h = inner_h - title_y;
    if (title_h < m->fontTitle + 4) title_h = m->fontTitle + 4;

    for (int i = 0; i < n && g_card_cnt < HOME_MAX_CARDS; ++i) {
        if (items[i].cover && items[i].cover[0]) {
            char curl[512];
            if (img_url_cover(curl, sizeof curl, items[i].cover, m->cardW, eff_cover_h) == 0) {
                home_log("[T4.5] IMG_URL w=%d h=%d url=%s accent=0x%06x",
                         m->cardW, eff_cover_h, curl, accent);
            }
        }
        int idx = g_card_cnt;
        memset(&g_cards[idx], 0, sizeof g_cards[idx]);
        snprintf(g_cards[idx].bvid, sizeof g_cards[idx].bvid, "%s", items[i].bvid ? items[i].bvid : "");
        g_cards[idx].cid = items[i].id;
        snprintf(g_cards[idx].title, sizeof g_cards[idx].title, "%s", items[i].title ? items[i].title : "");
        snprintf(g_cards[idx].up, sizeof g_cards[idx].up, "%s", items[i].up ? items[i].up : "UP主");
        g_cards[idx].dur_s = items[i].dur_s;

        lv_obj_t *c = lv_obj_create(g_tape);
        th_style_panel_flat(c, TH_CARD, 6, cpad);
        lv_obj_set_pos(c, m->pad + idx * (m->cardW + m->pad), m->pad);
        lv_obj_set_size(c, m->cardW, eff_card_h);
        lv_obj_set_style_border_color(c, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(c, 1, 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, card_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);
        if (g_cur_tab == 0 || g_cur_tab == 1) {
            lv_obj_add_event_cb(c, card_long_press_cb, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)idx);
        }

        lv_obj_t *cov = lv_obj_create(c);
        th_style_panel_flat(cov, TH_BORDER, 0, 0);
        lv_obj_set_pos(cov, 0, 0);
        lv_obj_set_size(cov, inner_w, cover_box_h);
        lv_obj_set_style_bg_color(cov, lv_color_hex(accent ? accent : th_rgb(TH_BORDER)), 0);
        lv_obj_remove_flag(cov, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(cov, LV_OBJ_FLAG_EVENT_BUBBLE);
        g_card_cov[idx] = cov;

        lv_obj_t *img = lv_image_create(cov);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, inner_w, cover_box_h);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
        g_card_img[idx] = img;

        if (g_cur_tab == 0 || g_cur_tab == 1) {
            int xsz = lm_clampi((int)lroundf(20.0f * m->s), 18, 30);
            lv_obj_t *xb = lv_button_create(c);
            th_style_btn_compact(xb, TH_BG, 4);
            lv_obj_set_style_bg_color(xb, lv_color_black(), 0);
            lv_obj_set_style_bg_opa(xb, 165, 0);
            lv_obj_set_pos(xb, inner_w - xsz - 2, 2);
            lv_obj_set_size(xb, xsz, xsz);
            lv_obj_remove_flag(xb, LV_OBJ_FLAG_EVENT_BUBBLE);
            lv_obj_t *xl = lv_label_create(xb);
            lv_label_set_text(xl, "×");
            lv_obj_set_style_text_font(xl, fm, 0);
            lv_obj_set_style_text_color(xl, lv_color_hex(0xD8DCE8u), 0);
            lv_obj_center(xl);
            lv_obj_add_event_cb(xb, card_dislike_x_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);
        }

        lv_obj_t *strip = lv_obj_create(cov);
        th_style_panel_flat(strip, TH_BG, 0, 0);
        lv_obj_set_style_bg_opa(strip, 185, 0);
        lv_obj_set_pos(strip, 0, cover_box_h - pill_h);
        lv_obj_set_size(strip, inner_w, pill_h);
        lv_obj_remove_flag(strip, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(strip, LV_OBJ_FLAG_EVENT_BUBBLE);

        int dur_w = m->fontMeta * 4;
        lv_obj_t *up_lbl = lv_label_create(strip);
        lv_label_set_text(up_lbl, items[i].up ? items[i].up : "哔哩哔哩");
        lv_obj_set_width(up_lbl, inner_w - dur_w - 8);
        lv_label_set_long_mode(up_lbl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(up_lbl, fm, 0);
        lv_obj_set_style_text_color(up_lbl, lv_color_white(), 0);
        lv_obj_align(up_lbl, LV_ALIGN_LEFT_MID, 4, 0);

        lv_obj_t *dur_lbl = lv_label_create(strip);
        int ds = items[i].dur_s > 0 ? items[i].dur_s : 0;
        lv_label_set_text_fmt(dur_lbl, "%02d:%02d", ds / 60, ds % 60);
        lv_obj_set_style_text_font(dur_lbl, fm, 0);
        lv_obj_set_style_text_color(dur_lbl, th_color(TH_INFO), 0);
        lv_obj_align(dur_lbl, LV_ALIGN_RIGHT_MID, -4, 0);

        if (items[i].title && items[i].title[0]) {
            lv_obj_t *lbl = lv_label_create(c);
            lv_label_set_text(lbl, items[i].title);
            lv_obj_set_pos(lbl, 0, title_y);
            lv_obj_set_size(lbl, inner_w, title_h);
            lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_font(lbl, ft, 0);
            lv_obj_set_style_text_line_space(lbl, 2, 0);
            lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
        }
        g_card_cnt++;
    }

    if (g_card_cnt > 0) {
        update_tail_widget(eff_card_h);
    }
}

static void home_retry_btn_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_refresh_tab();
}

void page_home_show_loading(int tab)
{
    if (tab >= 0 && tab <= 2) {
        g_cur_tab = tab;
        refresh_nav_highlight();
        rebuild_sub_bar();
    }
    if (!g_tape) return;
    free_card_covers();
    lv_obj_clean(g_tape);
    lv_obj_scroll_to_x(g_tape, 0, LV_ANIM_OFF);
    g_card_cnt = 0;
    g_loading_more = 0;

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    lv_obj_t *hint = lv_label_create(g_tape);
    lv_label_set_text(hint, "正在加载哔哩哔哩视频流...");
    lv_obj_set_style_text_font(hint, fb, 0);
    lv_obj_set_style_text_color(hint, th_color(TH_INFO), 0);
    lv_obj_center(hint);
}

void page_home_show_error(int tab, const char *msg)
{
    if (tab >= 0 && tab <= 2) {
        g_cur_tab = tab;
        refresh_nav_highlight();
        rebuild_sub_bar();
    }
    if (!g_tape) return;
    free_card_covers();
    lv_obj_clean(g_tape);
    lv_obj_scroll_to_x(g_tape, 0, LV_ANIM_OFF);
    g_card_cnt = 0;
    g_loading_more = 0;

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);

    lv_obj_t *box = lv_obj_create(g_tape);
    th_style_panel_flat(box, TH_BG, 0, 0);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(box, m->pad, 0);
    lv_obj_center(box);

    lv_obj_t *hint = lv_label_create(box);
    lv_label_set_text(hint, (msg && msg[0]) ? msg : "网络加载失败，请检查网络");
    lv_obj_set_style_text_font(hint, fb, 0);
    lv_obj_set_style_text_color(hint, th_color(TH_ACCENT), 0);

    lv_obj_t *btn = lv_button_create(box);
    th_style_btn_compact(btn, TH_ACCENT, 6);
    lv_obj_set_size(btn, m->navW * 2, m->barH + 4);
    lv_obj_t *bl = lv_label_create(btn);
    lv_label_set_text(bl, "点击重试");
    lv_obj_set_style_text_font(bl, fm, 0);
    lv_obj_set_style_text_color(bl, lv_color_white(), 0);
    lv_obj_center(bl);
    lv_obj_add_event_cb(btn, home_retry_btn_cb, LV_EVENT_CLICKED, NULL);
}

void page_home_visible_range(int *first_out, int *last_out)
{
    int first = 0, last = -1;
    if (g_tape && g_card_cnt > 0) {
        const LayoutMetrics *m = lm_get();
        int step = m->cardW + m->pad;
        if (step < 16) step = 16;
        int32_t sx = lv_obj_get_scroll_x(g_tape);
        if (sx < 0) sx = 0;
        int32_t vw = lv_obj_get_width(g_tape);
        if (vw <= 0) vw = m->W - m->navW;
        first = (int)((sx - m->pad) / step);
        if (first < 0) first = 0;
        last = (int)((sx + vw) / step);
        if (last >= g_card_cnt) last = g_card_cnt - 1;
        if (first > last) first = last;
    }
    if (first_out) *first_out = first;
    if (last_out) *last_out = last;
}

int page_home_has_cover(int idx)
{
    if (idx < 0 || idx >= g_card_cnt || idx >= HOME_MAX_CARDS) return 0;
    return g_card_px[idx] != NULL ? 1 : 0;
}

int page_home_cur_tab(void)
{
    return g_cur_tab;
}

int page_home_apply_cover(int idx, const uint8_t *bgra, int w, int h, uint32_t accent)
{
    if (idx < 0 || idx >= g_card_cnt || !g_card_img[idx] || !bgra || w <= 0 || h <= 0) return -1;

    int vis_first = 0, vis_last = 0;
    page_home_visible_range(&vis_first, &vis_last);

    uint8_t loaded_flags[HOME_MAX_CARDS];
    int loaded_cnt = 0;
    for (int k = 0; k < g_card_cnt; ++k) {
        loaded_flags[k] = g_card_px[k] ? 1u : 0u;
        if (loaded_flags[k]) loaded_cnt++;
    }

    /* 若预算已满且待投递的是远距屏外卡片，保留控制器内存槽并仅同步主色，绝不驱逐可见/近视口卡片 */
    if (!g_card_px[idx] &&
        cover_lru_should_skip_offscreen(loaded_flags, g_card_cnt, HOME_COVER_LRU,
                                        idx, vis_first, vis_last, 2)) {
        if (g_card_cov[idx] && accent) {
            lv_obj_set_style_bg_color(g_card_cov[idx], lv_color_hex(accent), 0);
        }
        return 0;
    }

    /* 先分配新像素再决定淘汰，防止低内存分配失败导致旧封面平白消失 */
    size_t sz = (size_t)w * (size_t)h * 4u;
    uint8_t *copy = (uint8_t *)malloc(sz);
    if (!copy) return -1;
    memcpy(copy, bgra, sz);

    if (!g_card_px[idx] && loaded_cnt >= HOME_COVER_LRU) {
        int victim = cover_lru_pick_victim(loaded_flags, g_card_stamp, g_card_cnt,
                                           idx, vis_first, vis_last, 2);
        if (victim >= 0) {
            drop_cover_slot(victim);
        }
    }

    lv_image_set_src(g_card_img[idx], NULL);
    if (g_card_px[idx]) {
        lv_image_cache_drop(&g_card_dsc[idx]);
        free(g_card_px[idx]);
    }
    g_card_px[idx] = copy;
    g_card_stamp[idx] = ++g_cov_clock;

    memset(&g_card_dsc[idx], 0, sizeof g_card_dsc[idx]);
    g_card_dsc[idx].header.magic = LV_IMAGE_HEADER_MAGIC;
    g_card_dsc[idx].header.cf = LV_COLOR_FORMAT_XRGB8888;
    g_card_dsc[idx].header.w = (uint32_t)w;
    g_card_dsc[idx].header.h = (uint32_t)h;
    g_card_dsc[idx].header.stride = (uint32_t)w * 4u;
    g_card_dsc[idx].data_size = (uint32_t)sz;
    g_card_dsc[idx].data = copy;

    if (g_card_cov[idx] && accent) {
        lv_obj_set_style_bg_color(g_card_cov[idx], lv_color_hex(accent), 0);
    }
    lv_image_set_src(g_card_img[idx], &g_card_dsc[idx]);
    lv_obj_remove_flag(g_card_img[idx], LV_OBJ_FLAG_HIDDEN);
    return 0;
}

static uint32_t compute_default_accent(void)
{
    static uint32_t s_accent = 0;
    if (s_accent) return s_accent;
    uint8_t bgra_tile[16 * 16 * 4];
    uint16_t dither_tile[16 * 16];
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            int off = (y * 16 + x) * 4;
            bgra_tile[off + 0] = (uint8_t)(34 + y * 2);
            bgra_tile[off + 1] = (uint8_t)(26 + y * 2);
            bgra_tile[off + 2] = (uint8_t)(24 + x * 2);
            bgra_tile[off + 3] = (x + y > 0) ? 255 : 0;
        }
    }
    img_dominant_color(bgra_tile, 16, 16, 16 * 4, &s_accent);
    dt_bgra_565(bgra_tile, 16, 16, 16 * 4, dither_tile, 1);
    return s_accent;
}

static void populate_tape(void)
{
    if (!g_tape) return;
    free_card_covers();
    lv_obj_clean(g_tape);
    lv_obj_scroll_to_x(g_tape, 0, LV_ANIM_OFF);
    g_card_cnt = 0;
    g_loading_more = 0;
    rebuild_sub_bar();

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);

    if (!g_feed_src || !g_feed_src->feed) {
        home_log("HOME_EMPTY tab=%d", g_cur_tab);
        return;
    }

    HomeItem *items = NULL;
    int n = 0;
    if (g_feed_src->feed(g_cur_tab, 1, &items, &n) != 0 || !items || n <= 0) {
        home_log("HOME_EMPTY tab=%d", g_cur_tab);
        lv_obj_t *hint = lv_label_create(g_tape);
        lv_label_set_text(hint, (g_cur_tab == 2) ? "暂无动态视频（或需登录）" : "正在加载哔哩哔哩视频流...");
        lv_obj_set_style_text_font(hint, fb, 0);
        lv_obj_set_style_text_color(hint, th_color(TH_INFO), 0);
        lv_obj_center(hint);
        if (items && g_feed_src->release) g_feed_src->release(items);
        return;
    }

    add_cards_range(items, n, compute_default_accent());
    if (g_feed_src->release) g_feed_src->release(items);
}

void page_home_append_items(const HomeItem *items, int n, int has_more)
{
    g_loading_more = 0;
    g_has_more = has_more ? 1 : 0;
    if (!g_tape) return;
    if (items && n > 0) {
        add_cards_range(items, n, compute_default_accent());
    } else if (g_card_cnt > 0) {
        int sub_h = effective_sub_bar_h();
        const LayoutMetrics *m = lm_get();
        int eff_card_h = (sub_h > 0) ? (m->H - sub_h - m->pad * 2) : m->cardH;
        update_tail_widget(eff_card_h);
    }
}

void page_home_set_hot_sub(int sub)
{
    g_hot_sub = sub;
    if (g_cur_tab == 1) rebuild_sub_bar();
}

void page_home_set_dyn_ups(const char * const *names, const int64_t *mids, int n, int64_t active_mid)
{
    g_dyn_active_mid = active_mid;
    g_dyn_up_cnt = (names && mids && n > 0) ? (n < HOME_MAX_DYN_UP ? n : HOME_MAX_DYN_UP) : 0;
    for (int i = 0; i < g_dyn_up_cnt; ++i) {
        g_dyn_ups[i].mid = mids[i];
        snprintf(g_dyn_ups[i].uname, sizeof g_dyn_ups[i].uname, "%s", names[i] ? names[i] : "UP");
    }
    if (g_cur_tab == 2) rebuild_sub_bar();
}

void page_home_set_load_more_state(int loading, int has_more)
{
    g_loading_more = loading ? 1 : 0;
    g_has_more = has_more ? 1 : 0;
    if (g_card_cnt > 0 && g_tape) {
        int sub_h = effective_sub_bar_h();
        const LayoutMetrics *m = lm_get();
        int eff_card_h = (sub_h > 0) ? (m->H - sub_h - m->pad * 2) : m->cardH;
        update_tail_widget(eff_card_h);
    }
}

lv_obj_t *page_home_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_home_root = root;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int gap = m->pad / 2;
    if (gap < 2) gap = 2;
    int item_w = m->navW - m->pad;
    int item_h = lm_clampi((int)lroundf(34.0f * m->s), 30, 56);
    g_nav_icon_sz = lm_clampi((int)lroundf(20.0f * m->s), 18, 36);
    int pad_lr = (m->navW - item_w) / 2;

    g_nav_bar = lv_obj_create(root);
    th_style_panel_flat(g_nav_bar, TH_CARD, 0, 0);
    lv_obj_set_pos(g_nav_bar, 0, 0);
    lv_obj_set_size(g_nav_bar, m->navW, m->H);
    lv_obj_set_style_border_side(g_nav_bar, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_width(g_nav_bar, 1, 0);
    lv_obj_set_style_border_color(g_nav_bar, th_color(TH_BORDER), 0);
    lv_obj_add_flag(g_nav_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_nav_bar, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_nav_bar, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(g_nav_bar, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(g_nav_bar, th_color(TH_BORDER), LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_top(g_nav_bar, gap, 0);
    lv_obj_set_style_pad_bottom(g_nav_bar, gap, 0);
    lv_obj_set_style_pad_left(g_nav_bar, pad_lr, 0);
    lv_obj_set_style_pad_right(g_nav_bar, pad_lr, 0);
    lv_obj_set_flex_flow(g_nav_bar, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g_nav_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(g_nav_bar, gap, 0);

    int logged_in = bs_auth_is_login();
    for (int i = 0; i < HOME_NAV_COUNT; ++i) {
        int act = (k_nav_slots[i].kind == 0 && k_nav_slots[i].arg == g_cur_tab);
        lv_obj_t *b = lv_button_create(g_nav_bar);
        th_style_btn_compact(b, act ? TH_ACCENT : TH_BG, 6);
        lv_obj_set_size(b, item_w, item_h);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, act ? 0 : 1, 0);

        lv_obj_t *img = lv_image_create(b);
        const lv_image_dsc_t *dsc = nav_icon_get_dsc(k_nav_slots[i].icon, g_nav_icon_sz, act);
        if (dsc) lv_image_set_src(img, dsc);
        lv_obj_center(img);
        lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
        g_nav_imgs[i] = img;

        if (k_nav_slots[i].icon == NAV_ICON_USER && logged_in) {
            int dot_sz = lm_clampi((int)lroundf(6.0f * m->s), 5, 10);
            lv_obj_t *dot = lv_obj_create(b);
            th_style_panel_flat(dot, TH_INFO, dot_sz / 2, 0);
            lv_obj_set_style_bg_color(dot, lv_color_hex(0x46D160u), 0);
            lv_obj_set_size(dot, dot_sz, dot_sz);
            lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -3, 3);
            lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        }

        lv_obj_add_event_cb(b, nav_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        g_nav_btns[i] = b;
        ui_dbg_rect("HOME_NAV", b);

        if (i == 4) {
            lv_obj_t *div = lv_obj_create(g_nav_bar);
            th_style_panel_flat(div, TH_BORDER, 0, 0);
            lv_obj_set_size(div, item_w - m->pad / 2, 1);
            lv_obj_remove_flag(div, LV_OBJ_FLAG_CLICKABLE);
        }
    }
    if (g_nav_scroll_y > 0) {
        lv_obj_update_layout(g_nav_bar);
        lv_obj_scroll_to_y(g_nav_bar, g_nav_scroll_y, LV_ANIM_OFF);
    }

    g_sub_bar = lv_obj_create(root);
    th_style_panel_flat(g_sub_bar, TH_BG, 0, 2);
    lv_obj_add_flag(g_sub_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_sub_bar, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(g_sub_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(g_sub_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(g_sub_bar, m->pad, 0);
    lv_obj_add_flag(g_sub_bar, LV_OBJ_FLAG_HIDDEN);

    g_tape = lv_obj_create(root);
    th_style_panel_flat(g_tape, TH_BG, 0, 0);
    lv_obj_add_flag(g_tape, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_tape, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(g_tape, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_pos(g_tape, m->navW, 0);
    lv_obj_set_size(g_tape, m->W - m->navW, m->H);
    lv_obj_add_event_cb(g_tape, tape_scroll_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(g_tape, tape_scroll_end_cb, LV_EVENT_SCROLL_END, NULL);

    populate_tape();
    return root;
}

void page_home_destroy(void)
{
    close_dislike_modal();
    g_suppress_card_click = 0;
    if (g_nav_bar) g_nav_scroll_y = lv_obj_get_scroll_y(g_nav_bar);
    free_card_covers();
    for (int i = 0; i < HOME_NAV_COUNT; ++i) {
        g_nav_btns[i] = NULL;
        g_nav_imgs[i] = NULL;
    }
    g_nav_bar = NULL;
    g_sub_bar = NULL;
    g_tape = NULL;
    g_home_root = NULL;
    g_card_cnt = 0;
}

int page_home_handle_back(void)
{
    if (g_dislike_modal) {
        close_dislike_modal();
        return 1;
    }
    return 0;
}

void page_home_set_tab(int tab)
{
    if (tab < 0 || tab > 2) return;
    g_cur_tab = tab;
    refresh_nav_highlight();
    populate_tape();
}
#endif /* HOST_TEST */

void page_home_bind(const HomeFeedSource *src)
{
    g_feed_src = src;
#ifndef HOST_TEST
    if (g_tape) populate_tape();
#endif
}

const char *page_home_cover_url(char *buf, size_t n, const HomeItem *it, int cardW, int coverH)
{
    if (!it || !it->cover || !it->cover[0]) return NULL;
    if (img_url_cover(buf, n, it->cover, cardW, coverH) != 0) return NULL;
    return buf;
}
