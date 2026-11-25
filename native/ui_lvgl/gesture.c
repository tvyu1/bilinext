#include "ui_lvgl/gesture.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/sprite_preview.h"
#include "common/clamp.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

static int g_W = 0;
static int g_H = 0;
static int g_lp_ms = 400;
static int g_start_bright = 50;
static int g_start_vol = 50;
static int g_hold_ms = 0;
static int g_speed_on = 0;

static void gs_log(const char *fmt, ...)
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
#ifndef HOST_TEST
        static int s_seek_drag = 0;
        if (phase == 1) {
            if (!s_seek_drag) {
                sp_begin();
                s_seek_drag = 1;
            }
            int64_t t = (total_ms / 2) + (int64_t)out->delta_ms;
            if (t < 0) t = 0;
            if (t > total_ms) t = total_ms;
            sp_update(t, total_ms);
        } else if (phase == 2 && s_seek_drag) {
            sp_end();
            s_seek_drag = 0;
        }
#endif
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
static lv_obj_t *g_ind_fill = NULL;
static lv_timer_t *g_ind_timer = NULL;

static void ind_hide_cb(lv_timer_t *t)
{
    if (g_ind) lv_obj_add_flag(g_ind, LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(t);
}

int gs_indicator_draw(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    if (!parent) return -1;
    int bw = (int)lroundf(3.0f * m->s);
    if (bw < 2) bw = 2;
    int bh = (int)lroundf((float)m->H * 0.35f);

    g_ind = lv_obj_create(parent);
    lv_obj_set_size(g_ind, bw, bh);
    lv_obj_set_pos(g_ind, m->pad, (m->H - bh) / 2);
    lv_obj_set_style_bg_color(g_ind, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(g_ind, 0, 0);
    lv_obj_set_style_pad_all(g_ind, 0, 0);
    lv_obj_add_flag(g_ind, LV_OBJ_FLAG_HIDDEN);

    g_ind_fill = lv_obj_create(g_ind);
    lv_obj_set_size(g_ind_fill, bw, bh / 2);
    lv_obj_align(g_ind_fill, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(g_ind_fill, th_color(TH_ACCENT), 0);
    lv_obj_set_style_border_width(g_ind_fill, 0, 0);

    if (!g_ind_timer) {
        g_ind_timer = lv_timer_create(ind_hide_cb, 3000, NULL);
        lv_timer_pause(g_ind_timer);
    }
    return 0;
}

void gs_indicator_show(int is_bright, int val)
{
    const LayoutMetrics *m = lm_get();
    if (!g_ind || !g_ind_fill) return;
    int bw = lv_obj_get_width(g_ind);
    int bh = lv_obj_get_height(g_ind);
    int x = is_bright ? m->pad : (m->W - m->pad - bw);
    lv_obj_set_pos(g_ind, x, (m->H - bh) / 2);

    int v = lm_clampi(val, 0, 100);
    int fh = (bh * v) / 100;
    lv_obj_set_size(g_ind_fill, bw, fh);
    lv_obj_align(g_ind_fill, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(g_ind_fill, th_color(is_bright ? TH_INFO : TH_ACCENT), 0);
    lv_obj_remove_flag(g_ind, LV_OBJ_FLAG_HIDDEN);

    if (g_ind_timer) {
        lv_timer_reset(g_ind_timer);
        lv_timer_resume(g_ind_timer);
    }
}
#endif
