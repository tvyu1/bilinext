#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/dither.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"
#include "bili_sdk/image_url.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#endif

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const HomeFeedSource *g_feed_src = NULL;
static int g_cur_tab = 0;

#ifndef HOST_TEST
#define HOME_MAX_CARDS 16

typedef struct {
    char bvid[32];
    long long cid;
    char title[192];
    char up[64];
    int dur_s;
} CardMeta;

static lv_obj_t *g_home_root = NULL;
static lv_obj_t *g_tape = NULL;
static lv_obj_t *g_nav_btns[5];
static CardMeta g_cards[HOME_MAX_CARDS];
static int g_card_cnt = 0;

static void home_log(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    mkdir("/userdisk/bilipen", 0755);
    FILE *f = fopen("/userdisk/bilipen/debug.log", "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

static void refresh_nav_highlight(void)
{
    for (int i = 0; i < 5; ++i) {
        if (!g_nav_btns[i]) continue;
        lv_obj_set_style_bg_color(g_nav_btns[i], th_color(i == g_cur_tab ? TH_ACCENT : TH_CARD), 0);
    }
}

static void nav_click_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx <= 2) {
        page_home_set_tab(idx);
        app_ctrl_load_tab(idx);
    } else if (idx == 3) {
        ui_show(PAGE_SEARCH);
    } else if (idx == 4) {
        ui_show(PAGE_LOGIN);
    }
}

static void card_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_card_cnt) return;
    app_ctrl_open_video(g_cards[idx].bvid, g_cards[idx].cid,
                        g_cards[idx].title, g_cards[idx].up, g_cards[idx].dur_s);
}

static void populate_tape(void)
{
    if (!g_tape) return;
    lv_obj_clean(g_tape);
    g_card_cnt = 0;

    const LayoutMetrics *m = lm_get();
    const lv_font_t *ft = fa_get(m->fontTitle);
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);

    if (!g_feed_src || !g_feed_src->feed) {
        home_log("HOME_EMPTY tab=%d", g_cur_tab);
        return;
    }

    HomeItem *items = NULL;
    int n = 0;
    if (g_feed_src->feed(g_cur_tab, 1, &items, &n) != 0 || !items || n <= 0) {
        home_log("HOME_EMPTY tab=%d", g_cur_tab);
        lv_obj_t *hint = lv_label_create(g_tape);
        lv_label_set_text(hint, "正在加载哔哩哔哩视频流...");
        lv_obj_set_style_text_font(hint, fb, 0);
        lv_obj_set_style_text_color(hint, th_color(TH_INFO), 0);
        lv_obj_center(hint);
        if (items && g_feed_src->release) g_feed_src->release(items);
        return;
    }

    static uint32_t g_accent = 0;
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
    img_dominant_color(bgra_tile, 16, 16, 16 * 4, &g_accent);
    dt_bgra_565(bgra_tile, 16, 16, 16 * 4, dither_tile, 1);

    int max_n = n < HOME_MAX_CARDS ? n : HOME_MAX_CARDS;
    int cover_box_h = m->coverH - m->pad;
    if (cover_box_h < m->barH * 2) cover_box_h = m->coverH * 4 / 5;

    for (int i = 0; i < max_n; ++i) {
        if (items[i].cover && items[i].cover[0]) {
            char curl[512];
            if (img_url_cover(curl, sizeof curl, items[i].cover, m->cardW, m->coverH) == 0) {
                home_log("[T4.5] IMG_URL w=%d h=%d url=%s accent=0x%06x",
                         m->cardW, m->coverH, curl, g_accent);
            }
        }
        memset(&g_cards[g_card_cnt], 0, sizeof g_cards[g_card_cnt]);
        snprintf(g_cards[g_card_cnt].bvid, sizeof g_cards[g_card_cnt].bvid, "%s",
                 items[i].bvid ? items[i].bvid : "");
        g_cards[g_card_cnt].cid = items[i].id;
        snprintf(g_cards[g_card_cnt].title, sizeof g_cards[g_card_cnt].title, "%s",
                 items[i].title ? items[i].title : "");
        snprintf(g_cards[g_card_cnt].up, sizeof g_cards[g_card_cnt].up, "%s",
                 items[i].up ? items[i].up : "UP主");
        g_cards[g_card_cnt].dur_s = items[i].dur_s;

        lv_obj_t *c = lv_obj_create(g_tape);
        lv_obj_set_pos(c, m->pad + i * (m->cardW + m->pad), m->pad);
        lv_obj_set_size(c, m->cardW, m->cardH);
        lv_obj_set_style_bg_color(c, th_color(TH_CARD), 0);
        lv_obj_set_style_border_color(c, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(c, 1, 0);
        lv_obj_set_style_pad_all(c, m->pad / 2, 0);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, card_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)g_card_cnt);

        int inner_w = m->cardW - m->pad;
        lv_obj_t *cov = lv_obj_create(c);
        lv_obj_set_pos(cov, 0, 0);
        lv_obj_set_size(cov, inner_w, cover_box_h);
        lv_obj_set_style_bg_color(cov, lv_color_hex(g_accent ? g_accent : th_rgb(TH_BORDER)), 0);
        lv_obj_set_style_border_width(cov, 0, 0);
        lv_obj_set_style_pad_all(cov, m->pad / 2, 0);
        lv_obj_remove_flag(cov, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(cov, LV_OBJ_FLAG_EVENT_BUBBLE);

        lv_obj_t *bv_lbl = lv_label_create(cov);
        lv_label_set_text(bv_lbl, items[i].up ? items[i].up : "哔哩哔哩");
        lv_obj_set_style_text_font(bv_lbl, fm, 0);
        lv_obj_set_style_text_color(bv_lbl, lv_color_white(), 0);
        lv_obj_align(bv_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *dur_lbl = lv_label_create(cov);
        int ds = items[i].dur_s > 0 ? items[i].dur_s : 0;
        lv_label_set_text_fmt(dur_lbl, "%02d:%02d", ds / 60, ds % 60);
        lv_obj_set_style_text_font(dur_lbl, fm, 0);
        lv_obj_set_style_text_color(dur_lbl, th_color(TH_INFO), 0);
        lv_obj_align(dur_lbl, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

        if (items[i].title && items[i].title[0]) {
            lv_obj_t *lbl = lv_label_create(c);
            lv_label_set_text(lbl, items[i].title);
            lv_obj_set_pos(lbl, 0, cover_box_h + m->pad / 2);
            lv_obj_set_size(lbl, inner_w, m->cardH - cover_box_h - m->pad);
            lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_font(lbl, ft, 0);
            lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
        }
        ui_dbg_rect("HOME_CARD", c);
        g_card_cnt++;
    }

    if (g_feed_src->release) g_feed_src->release(items);
}

lv_obj_t *page_home_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_home_root = root;
    lv_obj_set_style_bg_color(root, th_color(TH_BG), 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    int unit = m->H / 5;
    int y = 0;
    const char *nav5 = bs_auth_is_login() ? "我的" : "登录";
    const char *k_nav[5] = { "首页", "热门", "动态", "搜索", nav5 };
    for (int i = 0; i < 5; ++i) {
        int hh = (i == 4) ? (m->H - 4 * unit) : unit;
        lv_obj_t *b = lv_button_create(root);
        lv_obj_set_pos(b, 0, y);
        lv_obj_set_size(b, m->navW, hh);
        lv_obj_set_style_bg_color(b, th_color(i == g_cur_tab ? TH_ACCENT : TH_CARD), 0);
        lv_obj_set_style_radius(b, 0, 0);
        lv_obj_t *lbl = lv_label_create(b);
        lv_label_set_text(lbl, k_nav[i]);
        lv_obj_set_style_text_font(lbl, fm, 0);
        lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
        lv_obj_center(lbl);
        lv_obj_add_event_cb(b, nav_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        g_nav_btns[i] = b;
        ui_dbg_rect("HOME_NAV", b);
        y += hh;
    }

    g_tape = lv_obj_create(root);
    lv_obj_set_scroll_dir(g_tape, LV_DIR_HOR);
    lv_obj_set_pos(g_tape, m->navW, 0);
    lv_obj_set_size(g_tape, m->W - m->navW, m->H);
    lv_obj_set_style_bg_color(g_tape, th_color(TH_BG), 0);
    lv_obj_set_style_border_width(g_tape, 0, 0);
    lv_obj_set_style_pad_all(g_tape, 0, 0);

    populate_tape();
    return root;
}

void page_home_destroy(void)
{
    for (int i = 0; i < 5; ++i) g_nav_btns[i] = NULL;
    g_tape = NULL;
    g_home_root = NULL;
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
