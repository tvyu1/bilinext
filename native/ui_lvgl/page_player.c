#include "ui_lvgl/page_player.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/sprite_preview.h"

#include <stdio.h>

#ifndef HOST_TEST
#include "bridge/lifecycle.h"
#include "player/demux.h"
#include "player/viewport.h"
#endif

static int64_t g_bar_pos = 0;
static int64_t g_bar_dur = 0;

#ifndef HOST_TEST
static lv_obj_t *g_player_root = NULL;
static lv_obj_t *g_bar = NULL;
static lv_obj_t *g_time_lbl = NULL;
static lv_obj_t *g_title_lbl = NULL;
static lv_obj_t *g_meta_lbl = NULL;
static lv_obj_t *g_pause_lbl = NULL;
static lv_obj_t *g_buf_lbl = NULL;
static int g_paused = 0;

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

static void pause_btn_cb(lv_event_t *e)
{
    (void)e;
    if (!g_paused) {
        if (ls_transition(LS_PAUSED) == 0) {
            g_paused = 1;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "继续");
        }
    } else {
        if (ls_transition(LS_APP_SHOW) == 0) {
            g_paused = 0;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "暂停");
        }
    }
}

static void cinema_btn_cb(lv_event_t *e)
{
    (void)e;
    ui_show(PAGE_CINEMA);
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    ui_handle_back();
}

static void bar_click_cb(lv_event_t *e)
{
    if (!g_bar || g_bar_dur <= 0) return;
    lv_indev_t *ind = lv_indev_active();
    if (!ind) return;
    lv_point_t pt;
    lv_indev_get_point(ind, &pt);
    lv_area_t a;
    lv_obj_get_coords(g_bar, &a);
    int bw = (int)(a.x2 - a.x1);
    if (bw <= 0) return;
    int rx = (int)pt.x - (int)a.x1;
    if (rx < 0) rx = 0;
    if (rx > bw) rx = bw;
    int64_t target = (g_bar_dur * (int64_t)rx) / (int64_t)bw;
    pg_player_set_progress(target, g_bar_dur);
    if (pl_is_running()) pl_seek(target);
    (void)e;
}
#endif

void pg_player_set_video_ready(int ready)
{
#ifndef HOST_TEST
    if (!g_buf_lbl) return;
    if (ready) lv_obj_add_flag(g_buf_lbl, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(g_buf_lbl, LV_OBJ_FLAG_HIDDEN);
#else
    (void)ready;
#endif
}

void pg_player_set_meta(const char *title, const char *up, const char *status)
{
#ifndef HOST_TEST
    if (g_title_lbl && title) {
        lv_label_set_text(g_title_lbl, title);
    }
    if (g_meta_lbl) {
        char buf[192];
        snprintf(buf, sizeof buf, "%s | %s",
                 (up && up[0]) ? up : "UP主",
                 (status && status[0]) ? status : "就绪");
        lv_label_set_text(g_meta_lbl, buf);
    }
    if (g_buf_lbl && status && status[0]) {
        lv_label_set_text(g_buf_lbl, status);
    }
#else
    (void)title; (void)up; (void)status;
#endif
}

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
#ifndef HOST_TEST
        if (g_bar) {
            lv_bar_set_range(g_bar, 0, 100);
            lv_bar_set_value(g_bar, 0, LV_ANIM_OFF);
        }
        if (g_time_lbl) lv_label_set_text(g_time_lbl, "00:00 / 00:00");
#endif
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
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_player_root = root;
    g_paused = 0;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int vx = 0, vy = 0, vw = 0, vh = 0;
    lm_video_rect(0, &vx, &vy, &vw, &vh);
    pl_set_viewport(vw, vh, 0);

    lv_obj_t *vslot = lv_obj_create(root);
    th_style_panel_flat(vslot, TH_BG, 0, 0);
    lv_obj_set_pos(vslot, vx, vy);
    lv_obj_set_size(vslot, vw, vh);
    lv_obj_add_flag(vslot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(vslot, video_click_cb, LV_EVENT_CLICKED, NULL);
    ui_dbg_rect("PL_PLAYER", vslot);

    g_buf_lbl = lv_label_create(vslot);
    lv_label_set_text(g_buf_lbl, "正在加载视频流...");
    lv_obj_set_style_text_font(g_buf_lbl, fm, 0);
    lv_obj_set_style_text_color(g_buf_lbl, th_color(TH_INFO), 0);
    lv_obj_center(g_buf_lbl);

    int rw = m->W - vw;
    int inner_w = rw - 2 * m->pad;
    int inner_h = m->H - 2 * m->pad;
    lv_obj_t *panel = lv_obj_create(root);
    th_style_panel_flat(panel, TH_CARD, 0, m->pad);
    lv_obj_set_pos(panel, vw, 0);
    lv_obj_set_size(panel, rw, m->H);

    int gap = m->pad / 2;
    int btn_w = (inner_w - 2 * gap) / 3;
    const char *k_btns[3] = { "暂停", "全屏", "返回" };
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *tb = lv_button_create(panel);
        th_style_btn_compact(tb, i == 0 ? TH_ACCENT : TH_BORDER, 4);
        lv_obj_set_pos(tb, i * (btn_w + gap), 0);
        lv_obj_set_size(tb, btn_w, m->barH);
        lv_obj_t *tl = lv_label_create(tb);
        lv_label_set_text(tl, k_btns[i]);
        lv_obj_set_style_text_font(tl, fm, 0);
        lv_obj_set_style_text_color(tl, lv_color_white(), 0);
        lv_obj_center(tl);
        if (i == 0) {
            g_pause_lbl = tl;
            lv_obj_add_event_cb(tb, pause_btn_cb, LV_EVENT_CLICKED, NULL);
        } else if (i == 1) {
            lv_obj_add_event_cb(tb, cinema_btn_cb, LV_EVENT_CLICKED, NULL);
        } else {
            lv_obj_add_event_cb(tb, back_btn_cb, LV_EVENT_CLICKED, NULL);
        }
    }

    int title_y = m->barH + m->pad;
    int title_h = m->fontBody * 2 + m->pad + 4;
    g_title_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_title_lbl, 0, title_y);
    lv_obj_set_size(g_title_lbl, inner_w, title_h);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(g_title_lbl, "哔哩哔哩播放器");
    lv_obj_set_style_text_font(g_title_lbl, fb, 0);
    lv_obj_set_style_text_line_space(g_title_lbl, 2, 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_white(), 0);

    int meta_y = title_y + title_h + gap;
    g_meta_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_meta_lbl, 0, meta_y);
    lv_obj_set_size(g_meta_lbl, inner_w, m->fontMeta + 6);
    lv_label_set_long_mode(g_meta_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(g_meta_lbl, "等待选集...");
    lv_obj_set_style_text_font(g_meta_lbl, fm, 0);
    lv_obj_set_style_text_color(g_meta_lbl, th_color(TH_INFO), 0);

    /* 底部进度区严格按 panel 内部高度 inner_h 排版，绝不越界裁切 */
    int bar_h = m->barH / 2 > 8 ? m->barH / 2 : 8;
    int bar_y = inner_h - bar_h;
    int time_y = bar_y - m->fontMeta - gap - 2;

    g_time_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_time_lbl, 0, time_y);
    lv_label_set_text(g_time_lbl, "00:00 / 00:00");
    lv_obj_set_style_text_font(g_time_lbl, fm, 0);
    lv_obj_set_style_text_color(g_time_lbl, lv_color_white(), 0);

    g_bar = lv_bar_create(panel);
    lv_obj_set_pos(g_bar, 0, bar_y);
    lv_obj_set_size(g_bar, inner_w, bar_h);
    lv_obj_set_style_bg_color(g_bar, th_color(TH_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(g_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_bar, th_color(TH_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(g_bar, 4, LV_PART_INDICATOR);
    lv_obj_add_flag(g_bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_bar, bar_click_cb, LV_EVENT_CLICKED, NULL);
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
    g_paused = 0;
    g_pause_lbl = NULL;
    g_buf_lbl = NULL;
    g_title_lbl = NULL;
    g_meta_lbl = NULL;
    g_bar = NULL;
    g_time_lbl = NULL;
    g_player_root = NULL;
#endif
}
