#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/dither.h"
#include "bili_sdk/image_url.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static const HomeFeedSource *g_feed_src = NULL;
static int g_cur_tab = 0;

#ifndef HOST_TEST
static lv_obj_t *g_home_root = NULL;
static lv_obj_t *g_tape = NULL;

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

static void nav_click_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx <= 2) {
        page_home_set_tab(idx);
    } else if (idx == 3) {
        ui_show(PAGE_SEARCH);
    } else if (idx == 4) {
        ui_show(PAGE_PLAYER);
    }
}

static void populate_tape(void)
{
    if (!g_tape) return;
    lv_obj_clean(g_tape);

    if (!g_feed_src || !g_feed_src->feed) {
        home_log("HOME_EMPTY tab=%d", g_cur_tab);
        return;
    }

    HomeItem *items = NULL;
    int n = 0;
    if (g_feed_src->feed(g_cur_tab, 1, &items, &n) != 0 || !items || n <= 0) {
        home_log("HOME_EMPTY tab=%d", g_cur_tab);
        if (items && g_feed_src->release) g_feed_src->release(items);
        return;
    }

    const LayoutMetrics *m = lm_get();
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

    for (int i = 0; i < n; ++i) {
        if (items[i].cover && items[i].cover[0]) {
            char curl[512];
            if (img_url_cover(curl, sizeof curl, items[i].cover, m->cardW, m->coverH) == 0) {
                home_log("[T4.5] IMG_URL w=%d h=%d url=%s accent=0x%06x",
                         m->cardW, m->coverH, curl, g_accent);
            }
        }
        lv_obj_t *c = lv_obj_create(g_tape);
        lv_obj_set_pos(c, m->pad + i * (m->cardW + m->pad), m->pad);
        lv_obj_set_size(c, m->cardW, m->cardH);
        lv_obj_set_style_bg_color(c, th_color(TH_CARD), 0);
        lv_obj_set_style_border_color(c, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(c, 1, 0);
        lv_obj_set_style_pad_all(c, m->pad / 2, 0);

        if (items[i].title && items[i].title[0]) {
            lv_obj_t *lbl = lv_label_create(c);
            lv_label_set_text(lbl, items[i].title);
            lv_obj_set_pos(lbl, 0, m->coverH);
            lv_obj_set_width(lbl, m->cardW - m->pad);
            lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
        }
        ui_dbg_rect("HOME_CARD", c);
    }

    if (g_feed_src->release) g_feed_src->release(items);
}

lv_obj_t *page_home_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_home_root = root;
    lv_obj_set_style_bg_color(root, th_color(TH_BG), 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    int unit = m->H / 5;
    int y = 0;
    static const char *k_nav[5] = { "H", "D", "L", "S", "P" };
    for (int i = 0; i < 5; ++i) {
        int hh = (i == 4) ? (m->H - 4 * unit) : unit;
        lv_obj_t *b = lv_button_create(root);
        lv_obj_set_pos(b, 0, y);
        lv_obj_set_size(b, m->navW, hh);
        lv_obj_set_style_bg_color(b, th_color(i == g_cur_tab ? TH_ACCENT : TH_CARD), 0);
        lv_obj_set_style_radius(b, 0, 0);
        lv_obj_t *lbl = lv_label_create(b);
        lv_label_set_text(lbl, k_nav[i]);
        lv_obj_center(lbl);
        lv_obj_add_event_cb(b, nav_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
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
    g_tape = NULL;
    g_home_root = NULL;
}

void page_home_set_tab(int tab)
{
    if (tab < 0 || tab > 2) return;
    g_cur_tab = tab;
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
