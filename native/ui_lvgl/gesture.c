#include "ui_lvgl/gesture.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/sprite_preview.h"
#ifndef HOST_TEST
#include "ui_lvgl/font_atlas.h"
#endif
#include "common/clamp.h"
#include "common/log_util.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

static int g_W = 0;
static int g_H = 0;
static int g_lp_ms = 400;
static int g_start_bright = 50;
static int g_start_vol = 50;
static int g_hold_ms = 0;
static int g_speed_on = 0;

static void gs_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

int gs_init(void)
{
    const LayoutMetrics *m = lm_get();
    g_W = m->W;
    g_H = m->H;
    g_lp_ms = 400;
    g_speed_on = 0;
    g_hold_ms = 0;
    return 0;
}

void gs_set_bounds(int W, int H, int long_press_ms)
{
    g_W = W;
    g_H = H;
    if (long_press_ms > 0) g_lp_ms = long_press_ms;
    g_speed_on = 0;
    g_hold_ms = 0;
}

void gs_set_start_values(int bright, int vol)
{
    g_start_bright = lm_clampi(bright, 0, 100);
    g_start_vol = lm_clampi(vol, 0, 100);
}

void gs_set_hold_ms(int ms)
{
    g_hold_ms = ms < 0 ? 0 : ms;
}

static int gs_left(const LayoutMetrics *m, int phase, int dx, int dy, GsResult *out)
{
    int pad = m->pad > 0 ? m->pad : 8;
    int h = g_H > 0 ? g_H : m->H;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;

    if (phase == 1 && g_hold_ms >= g_lp_ms && adx < pad && ady < pad) {
        out->action = GS_PODCAST;
        out->value = 1;
        gs_log("[T3.6] GS_PODCAST");
        return 0;
    }

    if (ady >= pad && ady >= adx) {
        out->action = GS_BRIGHT;
        out->value = lm_clampi(g_start_bright + (int)lroundf(-(float)dy * 100.0f / (float)h), 0, 100);
        gs_log("[T3.6] GS_BRIGHT v=%d", out->value);
        return 0;
    }
    return 0;
}

static int gs_right(const LayoutMetrics *m, int phase, int dx, int dy, int64_t total_ms, GsResult *out)
{
    int pad = m->pad > 0 ? m->pad : 8;
    int w = g_W > 0 ? g_W : m->W;
    int h = g_H > 0 ? g_H : m->H;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;

    if (phase == 2 && g_speed_on) {
        out->action = GS_SPEED;
        out->value = 100;
        g_speed_on = 0;
        gs_log("[T3.6] GS_SPEED v=100");
        return 0;
    }
    if (phase == 1 && !g_speed_on && g_hold_ms >= g_lp_ms && adx < pad && ady < pad) {
        out->action = GS_SPEED;
        out->value = 200;
        g_speed_on = 1;
        gs_log("[T3.6] GS_SPEED v=200");
        return 0;
    }

    if (adx >= pad && adx > ady && w > 0 && total_ms > 0) {
        out->action = GS_SEEK;
        out->delta_ms = (int)(((int64_t)dx * total_ms) / (int64_t)w);
        gs_log("[T3.6] GS_SEEK delta=%d", out->delta_ms);
        return 0;
    }

    if (ady >= pad && ady >= adx && h > 0) {
        out->action = GS_VOLUME;
        out->value = lm_clampi(g_start_vol + (int)lroundf(-(float)dy * 100.0f / (float)h), 0, 100);
        gs_log("[T3.6] GS_VOLUME v=%d", out->value);
        return 0;
    }
    return 0;
}

int gs_handle(int x, int y, int phase, int dx, int dy, int64_t total_ms, GsResult *out)
{
    const LayoutMetrics *m = lm_get();
    int w = g_W > 0 ? g_W : m->W;
    int h = g_H > 0 ? g_H : m->H;
    int pad = m->pad > 0 ? m->pad : 8;
    int lim = (h * 10) / 100;
    int guard = (lim > 18) ? lim : 18;

    if (!out) return 0;
    out->action = GS_NONE;
    out->value = 0;
    out->delta_ms = 0;

    if (y < guard && dy > 0 && dx < pad && dx > -pad) {
        out->action = GS_PASS_SYS;
        gs_log("[T3.6] GS_PASS_SYS ly=%d", y);
        return 0;
    }

    if (x < w / 2) return gs_left(m, phase, dx, dy, out);
    return gs_right(m, phase, dx, dy, total_ms, out);
}

#ifndef HOST_TEST
static lv_obj_t *g_ind = NULL;
static lv_obj_t *g_ind_lbl = NULL;
static lv_obj_t *g_ind_track = NULL;
static lv_obj_t *g_ind_fill = NULL;
static lv_timer_t *g_ind_timer = NULL;
static int g_ind_visible = 0;

static void ind_hide_cb(lv_timer_t *t)
{
    if (g_ind) lv_obj_add_flag(g_ind, LV_OBJ_FLAG_HIDDEN);
    __atomic_store_n(&g_ind_visible, 0, __ATOMIC_RELEASE);
    lv_timer_pause(t);
}

int gs_indicator_draw(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    if (!parent) return -1;
    int pw = (int)lroundf(94.0f * m->s);
    if (pw < 80) pw = 80;
    int ph = (int)lroundf(30.0f * m->s);
    if (ph < 26) ph = 26;
    int px = (int)lroundf(8.0f * m->s);
    if (px < 6) px = 6;
    int th = (int)lroundf(4.0f * m->s);
    if (th < 3) th = 3;
    int tw = pw - px * 2;

    g_ind = lv_obj_create(parent);
    lv_obj_set_size(g_ind, pw, ph);
    lv_obj_set_pos(g_ind, m->pad, (m->H - ph) / 2);
    lv_obj_set_style_bg_color(g_ind, th_color(TH_CARD), 0);
    lv_obj_set_style_bg_opa(g_ind, LV_OPA_90, 0);
    lv_obj_set_style_border_color(g_ind, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(g_ind, 1, 0);
    lv_obj_set_style_radius(g_ind, 6, 0);
    lv_obj_set_style_pad_all(g_ind, 0, 0);
    lv_obj_remove_flag(g_ind, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(g_ind, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_ind, LV_OBJ_FLAG_HIDDEN);

    g_ind_lbl = lv_label_create(g_ind);
    lv_label_set_text(g_ind_lbl, "亮度 50%");
    lv_obj_set_style_text_font(g_ind_lbl, fa_get(m->fontMeta), 0);
    lv_obj_set_style_text_color(g_ind_lbl, lv_color_white(), 0);
    lv_obj_align(g_ind_lbl, LV_ALIGN_TOP_MID, 0, 3);

    g_ind_track = lv_obj_create(g_ind);
    lv_obj_set_size(g_ind_track, tw, th);
    lv_obj_align(g_ind_track, LV_ALIGN_BOTTOM_MID, 0, -5);
    lv_obj_set_style_bg_color(g_ind_track, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(g_ind_track, 0, 0);
    lv_obj_set_style_radius(g_ind_track, 2, 0);
    lv_obj_set_style_pad_all(g_ind_track, 0, 0);
    lv_obj_remove_flag(g_ind_track, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(g_ind_track, LV_OBJ_FLAG_CLICKABLE);

    g_ind_fill = lv_obj_create(g_ind_track);
    lv_obj_set_size(g_ind_fill, tw / 2, th);
    lv_obj_align(g_ind_fill, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_bg_color(g_ind_fill, th_color(TH_ACCENT), 0);
    lv_obj_set_style_border_width(g_ind_fill, 0, 0);
    lv_obj_set_style_radius(g_ind_fill, 2, 0);
    lv_obj_remove_flag(g_ind_fill, LV_OBJ_FLAG_CLICKABLE);

    if (!g_ind_timer) {
        g_ind_timer = lv_timer_create(ind_hide_cb, 1500, NULL);
        lv_timer_pause(g_ind_timer);
    }
    return 0;
}

void gs_indicator_show(int is_bright, int val)
{
    const LayoutMetrics *m = lm_get();
    if (!g_ind || !g_ind_fill || !g_ind_track) return;
    int pw = lv_obj_get_width(g_ind);
    int ph = lv_obj_get_height(g_ind);
    int tw = lv_obj_get_width(g_ind_track);
    int th = lv_obj_get_height(g_ind_track);
    int x = is_bright ? m->pad : (m->W - m->pad - pw);
    lv_obj_set_pos(g_ind, x, (m->H - ph) / 2);

    int v = lm_clampi(val, 0, 100);
    int fw = (tw * v) / 100;
    lv_obj_set_size(g_ind_fill, fw, th);
    lv_obj_set_style_bg_color(g_ind_fill, th_color(is_bright ? TH_INFO : TH_ACCENT), 0);
    if (g_ind_lbl) {
        lv_label_set_text_fmt(g_ind_lbl, "%s %d%%", is_bright ? "亮度" : "音量", v);
    }
    lv_obj_remove_flag(g_ind, LV_OBJ_FLAG_HIDDEN);
    __atomic_store_n(&g_ind_visible, 1, __ATOMIC_RELEASE);

    if (g_ind_timer) {
        lv_timer_reset(g_ind_timer);
        lv_timer_resume(g_ind_timer);
    }
}

void gs_indicator_detach(void)
{
    if (g_ind_timer) {
        lv_timer_pause(g_ind_timer);
    }
    __atomic_store_n(&g_ind_visible, 0, __ATOMIC_RELEASE);
    g_ind = NULL;
    g_ind_lbl = NULL;
    g_ind_track = NULL;
    g_ind_fill = NULL;
}

int gs_indicator_visible(void)
{
    return __atomic_load_n(&g_ind_visible, __ATOMIC_ACQUIRE);
}
#endif
