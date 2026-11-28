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
static lv_obj_t *g_card_cov[HOME_MAX_CARDS];
static lv_obj_t *g_card_img[HOME_MAX_CARDS];
static lv_image_dsc_t g_card_dsc[HOME_MAX_CARDS];
static uint8_t *g_card_px[HOME_MAX_CARDS];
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

static void free_card_covers(void)
{
    for (int i = 0; i < HOME_MAX_CARDS; ++i) {
        if (g_card_img[i]) {
            lv_image_set_src(g_card_img[i], NULL);
        }
        if (g_card_px[i]) {
            lv_image_cache_drop(&g_card_dsc[i]);
            free(g_card_px[i]);
            g_card_px[i] = NULL;
        }
        memset(&g_card_dsc[i], 0, sizeof g_card_dsc[i]);
        g_card_cov[i] = NULL;
        g_card_img[i] = NULL;
    }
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
        if (idx == 2 && !bs_auth_is_login()) {
            app_ctrl_load_tab(idx);
            return;
        }
        if (idx == g_cur_tab) {
            app_ctrl_refresh_tab();
            return;
        }
        g_cur_tab = idx;
        refresh_nav_highlight();
        app_ctrl_load_tab(idx);
    } else if (idx == 3) {
        ui_show(PAGE_SEARCH);
    } else if (idx == 4) {
        ui_show(PAGE_LOGIN);
    }
}

static void refresh_card_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    (void)e;
    app_ctrl_refresh_tab();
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

void page_home_show_loading(int tab)
{
    if (tab >= 0 && tab <= 2) {
        g_cur_tab = tab;
        refresh_nav_highlight();
    }
    if (!g_tape) return;
    free_card_covers();
    lv_obj_clean(g_tape);
    lv_obj_scroll_to_x(g_tape, 0, LV_ANIM_OFF);
    g_card_cnt = 0;

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    lv_obj_t *hint = lv_label_create(g_tape);
    lv_label_set_text(hint, "正在加载哔哩哔哩视频流...");
    lv_obj_set_style_text_font(hint, fb, 0);
    lv_obj_set_style_text_color(hint, th_color(TH_INFO), 0);
    lv_obj_center(hint);
}

void page_home_apply_cover(int idx, const uint8_t *bgra, int w, int h, uint32_t accent)
{
    if (idx < 0 || idx >= g_card_cnt || !g_card_img[idx] || !bgra || w <= 0 || h <= 0) return;

    size_t sz = (size_t)w * (size_t)h * 4u;
    uint8_t *copy = (uint8_t *)malloc(sz);
    if (!copy) return;
    memcpy(copy, bgra, sz);

    lv_image_set_src(g_card_img[idx], NULL);
    if (g_card_px[idx]) {
        lv_image_cache_drop(&g_card_dsc[idx]);
        free(g_card_px[idx]);
    }
    g_card_px[idx] = copy;

    memset(&g_card_dsc[idx], 0, sizeof g_card_dsc[idx]);
    g_card_dsc[idx].header.magic = LV_IMAGE_HEADER_MAGIC;
    g_card_dsc[idx].header.cf = LV_COLOR_FORMAT_ARGB8888;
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
}

static void populate_tape(void)
{
    if (!g_tape) return;
    free_card_covers();
    lv_obj_clean(g_tape);
    lv_obj_scroll_to_x(g_tape, 0, LV_ANIM_OFF);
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
    int cpad = m->pad / 2;
    int inner_w = m->cardW - cpad * 2;
    int inner_h = m->cardH - cpad * 2;
    int cover_box_h = m->coverH - m->pad;
    if (cover_box_h < m->barH * 2) cover_box_h = m->coverH * 4 / 5;
    int pill_h = m->fontMeta + 6;
    int title_y = cover_box_h + 4;
    int title_h = inner_h - title_y;
    if (title_h < m->fontTitle + 4) title_h = m->fontTitle + 4;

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
        th_style_panel_flat(c, TH_CARD, 6, cpad);
        lv_obj_set_pos(c, m->pad + i * (m->cardW + m->pad), m->pad);
        lv_obj_set_size(c, m->cardW, m->cardH);
        lv_obj_set_style_border_color(c, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(c, 1, 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, card_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)g_card_cnt);

        lv_obj_t *cov = lv_obj_create(c);
        th_style_panel_flat(cov, TH_BORDER, 4, 0);
        lv_obj_set_pos(cov, 0, 0);
        lv_obj_set_size(cov, inner_w, cover_box_h);
        lv_obj_set_style_bg_color(cov, lv_color_hex(g_accent ? g_accent : th_rgb(TH_BORDER)), 0);
        lv_obj_set_style_clip_corner(cov, true, 0);
        lv_obj_remove_flag(cov, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(cov, LV_OBJ_FLAG_EVENT_BUBBLE);
        g_card_cov[g_card_cnt] = cov;

        lv_obj_t *img = lv_image_create(cov);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, inner_w, cover_box_h);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
        g_card_img[g_card_cnt] = img;

        /* 封面底部半透明信息条：无论封面明暗都能看清 UP 主与时长 */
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
        ui_dbg_rect("HOME_CARD", c);
        g_card_cnt++;
    }

    /* 末尾追加“换一换”卡片与右内边距占位 */
    if (g_card_cnt > 0) {
        int next_x = m->pad + g_card_cnt * (m->cardW + m->pad);
        int next_w = m->navW + m->pad * 2;
        lv_obj_t *nxt = lv_button_create(g_tape);
        th_style_btn_compact(nxt, TH_CARD, 6);
        lv_obj_set_pos(nxt, next_x, m->pad);
        lv_obj_set_size(nxt, next_w, m->cardH);
        lv_obj_set_style_border_color(nxt, th_color(TH_ACCENT), 0);
        lv_obj_set_style_border_width(nxt, 1, 0);
        lv_obj_t *nl = lv_label_create(nxt);
        lv_label_set_text(nl, "换一换\n下一页");
        lv_obj_set_style_text_align(nl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(nl, fb, 0);
        lv_obj_set_style_text_color(nl, th_color(TH_INFO), 0);
        lv_obj_center(nl);
        lv_obj_add_event_cb(nxt, refresh_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

        lv_obj_t *tail = lv_obj_create(g_tape);
        th_style_panel_flat(tail, TH_BG, 0, 0);
        lv_obj_set_style_bg_opa(tail, LV_OPA_TRANSP, 0);
        lv_obj_set_pos(tail, next_x + next_w, m->pad);
        lv_obj_set_size(tail, m->pad, 4);
    }

    if (g_feed_src->release) g_feed_src->release(items);
}

lv_obj_t *page_home_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_home_root = root;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int unit = m->H / 5;
    int y = 0;
    const char *nav5 = bs_auth_is_login() ? "我的" : "登录";
    const char *k_nav[5] = { "首页", "热门", "动态", "搜索", nav5 };
    for (int i = 0; i < 5; ++i) {
        int hh = (i == 4) ? (m->H - 4 * unit) : unit;
        lv_obj_t *b = lv_button_create(root);
        th_style_btn_compact(b, i == g_cur_tab ? TH_ACCENT : TH_CARD, 0);
        lv_obj_set_pos(b, 0, y);
        lv_obj_set_size(b, m->navW, hh);
        if (i < 4) {
            lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        }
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
    th_style_panel_flat(g_tape, TH_BG, 0, 0);
    lv_obj_add_flag(g_tape, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_tape, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(g_tape, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_pos(g_tape, m->navW, 0);
    lv_obj_set_size(g_tape, m->W - m->navW, m->H);

    populate_tape();
    return root;
}

void page_home_destroy(void)
{
    free_card_covers();
    for (int i = 0; i < 5; ++i) g_nav_btns[i] = NULL;
    g_tape = NULL;
    g_home_root = NULL;
    g_card_cnt = 0;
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
