#include "ui_lvgl/page_player.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/sprite_preview.h"

#include <stdio.h>

#ifndef HOST_TEST
#include "player/demux.h"
#include "player/viewport.h"
#endif

static int64_t g_bar_pos = 0;
static int64_t g_bar_dur = 0;

#ifndef HOST_TEST
static lv_obj_t *g_player_root = NULL;
static lv_obj_t *g_bar = NULL;
static lv_obj_t *g_time_lbl = NULL;

static void video_click_cb(lv_event_t *e)
{
    static uint32_t s_last_tick = 0;
    (void)e;
    uint32_t now = lv_tick_get();
    if (s_last_tick && lv_tick_elaps(s_last_tick) < 350) {
        s_last_tick = 0;
        ui_show(PAGE_CINEMA);
    } else {
        s_last_tick = now ? now : 1;
    }
}
#endif

int pg_player_format_ms(int64_t ms, char *buf, int cap)
{
    static const int64_t k_ms_per_sec = 1000;
    if (!buf || cap <= 0) return -1;
    if (ms < 0) ms = 0;
    int64_t total_sec = ms / k_ms_per_sec;
    int min = (int)(total_sec / 60);
    int sec = (int)(total_sec % 60);
    return snprintf(buf, (size_t)cap, "%02d:%02d", min, sec);
}

void pg_player_set_progress(int64_t pos_ms, int64_t dur_ms)
{
    if (dur_ms <= 0) {
        g_bar_pos = 0;
        g_bar_dur = 0;
        return;
    }
    int64_t p = pos_ms < 0 ? 0 : (pos_ms > dur_ms ? dur_ms : pos_ms);
    g_bar_pos = p;
    g_bar_dur = dur_ms;

#ifndef HOST_TEST
    if (g_bar) {
        lv_bar_set_range(g_bar, 0, (int32_t)dur_ms);
        lv_bar_set_value(g_bar, (int32_t)p, LV_ANIM_OFF);
    }
    if (g_time_lbl) {
        char t1[16], t2[16], full[40];
        pg_player_format_ms(p, t1, sizeof t1);
        pg_player_format_ms(dur_ms, t2, sizeof t2);
        snprintf(full, sizeof full, "%s / %s", t1, t2);
        lv_label_set_text(g_time_lbl, full);
    }
#endif
}

int pg_player_bar_ratio_q10(void)
{
    return (g_bar_dur > 0) ? (int)((g_bar_pos * 1024) / g_bar_dur) : 0;
}

int pg_player_video_rect(int *x, int *y, int *w, int *h)
{
    if (!x || !y || !w || !h) return -1;
#ifndef HOST_TEST
    VpRect vp = vp_current();
    if (vp.w > 0 && vp.h > 0) {
        *x = vp.x;
        *y = vp.y;
        *w = vp.w;
        *h = vp.h;
        return 0;
    }
#endif
    return lm_video_rect(0, x, y, w, h);
}

void pg_player_seek_by_dx(int delta_ms)
{
    int64_t next = g_bar_pos + (int64_t)delta_ms;
    if (next < 0) next = 0;
    if (g_bar_dur > 0 && next > g_bar_dur) next = g_bar_dur;
    pg_player_set_progress(next, g_bar_dur);
#ifndef HOST_TEST
    if (pl_is_running()) pl_seek(next);
#endif
}

#ifndef HOST_TEST
lv_obj_t *page_player_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_player_root = root;
    lv_obj_set_style_bg_color(root, th_color(TH_BG), 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    int vx = 0, vy = 0, vw = 0, vh = 0;
    lm_video_rect(0, &vx, &vy, &vw, &vh);
    pl_set_viewport(vw, vh, 0);

    lv_obj_t *vslot = lv_obj_create(root);
    lv_obj_set_pos(vslot, vx, vy);
    lv_obj_set_size(vslot, vw, vh);
    lv_obj_set_style_bg_opa(vslot, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(vslot, 0, 0);
    lv_obj_add_event_cb(vslot, video_click_cb, LV_EVENT_CLICKED, NULL);
    ui_dbg_rect("PL_PLAYER", vslot);

    int rw = m->W - vw;
    lv_obj_t *panel = lv_obj_create(root);
    lv_obj_set_pos(panel, vw, 0);
    lv_obj_set_size(panel, rw, m->H);
    lv_obj_set_style_bg_color(panel, th_color(TH_CARD), 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, m->pad, 0);

    int tab_w = (rw - 2 * m->pad) / 4;
    static const char *k_tabs[4] = { "Info", "Ep", "Hot", "Rel" };
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *tb = lv_button_create(panel);
        lv_obj_set_pos(tb, i * tab_w, 0);
        lv_obj_set_size(tb, tab_w - 2, m->barH);
        lv_obj_set_style_bg_color(tb, th_color(i == 0 ? TH_ACCENT : TH_BORDER), 0);
        lv_obj_t *tl = lv_label_create(tb);
        lv_label_set_text(tl, k_tabs[i]);
        lv_obj_center(tl);
    }

    g_time_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_time_lbl, 0, m->H - m->barH - m->pad * 2 - m->fontMeta);
    lv_label_set_text(g_time_lbl, "00:00 / 00:00");
    lv_obj_set_style_text_color(g_time_lbl, lv_color_white(), 0);

    g_bar = lv_bar_create(panel);
    lv_obj_set_pos(g_bar, 0, m->H - m->barH - m->pad);
    lv_obj_set_size(g_bar, rw - 2 * m->pad, m->barH / 2 > 4 ? m->barH / 2 : 4);
    lv_obj_set_style_bg_color(g_bar, th_color(TH_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_bar, th_color(TH_ACCENT), LV_PART_INDICATOR);
    ui_dbg_rect("PLAYER_BAR", g_bar);

    sp_attach(root);
    return root;
}
#endif

int pg_player_build(void)
{
#ifndef HOST_TEST
    ui_show(PAGE_PLAYER);
#endif
    return 0;
}

void pg_player_destroy(void)
{
#ifndef HOST_TEST
    sp_end();
    g_bar = NULL;
    g_time_lbl = NULL;
    g_player_root = NULL;
#endif
}
