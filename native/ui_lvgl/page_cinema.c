#include "ui_lvgl/pages.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/gesture.h"
#include "ui_lvgl/sprite_preview.h"
#include "ui_lvgl/app_controller.h"
#include "bridge/action_queue.h"
#include "bridge/lifecycle.h"
#include "player/audio_out.h"
#include "player/demux.h"
#include "player/video_decode.h"
#include "player/viewport.h"
#include "common/log_util.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

static int g_mode = 0;
static lv_obj_t *g_cinema_root = NULL;
static lv_obj_t *g_video = NULL;
static lv_obj_t *g_top = NULL;
static lv_obj_t *g_bot = NULL;
static lv_obj_t *g_title_lbl = NULL;
static lv_obj_t *g_time_lbl = NULL;
static lv_obj_t *g_mode_lbl = NULL;
static lv_obj_t *g_pause_lbl = NULL;
static lv_obj_t *g_spd_lbl = NULL;
static lv_obj_t *g_dm_btn = NULL;
static lv_obj_t *g_dm_lbl = NULL;
static lv_obj_t *g_crop_bar = NULL;
static lv_obj_t *g_crop_thumb = NULL;
static lv_obj_t *g_crop_pill = NULL;
static lv_obj_t *g_crop_lbl = NULL;
static lv_timer_t *g_crop_fade = NULL;
static lv_timer_t *g_fade = NULL;
static int g_bars_visible = 1;
static int g_crop_bar_visible = 0;
static int g_top_h = 0;
static int g_bot_h = 0;
static int g_paused = 0;
static int64_t g_cn_pos = 0;
static int64_t g_cn_dur = 0;
static char g_cached_title[192] = "影院播放";

static lv_point_t g_cn_p0;
static uint32_t g_cn_t0 = 0;
static uint32_t g_cn_aq_t = 0;
static uint32_t g_cn_crop_t = 0;
static int g_cn_mode = 0; /* 0=none 1=bright 2=vol 3=seek 4=speed 5=podcast 6=crop_pan */
static int g_cn_suppress_click = 0;
static int g_cn_bright = 80;
static int g_cn_vol = 80;
static int g_crop_off = 500;
static int g_cn_crop_base = 500;
static int64_t g_cn_seek_base = 0;
static int64_t g_cn_seek_target = 0;

static void cn_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static void fade_cb(lv_timer_t *t)
{
    __atomic_store_n(&g_bars_visible, 0, __ATOMIC_RELEASE);
    if (g_top) lv_obj_add_flag(g_top, LV_OBJ_FLAG_HIDDEN);
    if (g_bot) lv_obj_add_flag(g_bot, LV_OBJ_FLAG_HIDDEN);
    cn_log("[T3.4] CINEMA_FADE opa=0");
    lv_timer_pause(t);
}

static void crop_fade_cb(lv_timer_t *t)
{
    if (g_crop_bar) lv_obj_add_flag(g_crop_bar, LV_OBJ_FLAG_HIDDEN);
    if (g_crop_pill) lv_obj_add_flag(g_crop_pill, LV_OBJ_FLAG_HIDDEN);
    __atomic_store_n(&g_crop_bar_visible, 0, __ATOMIC_RELEASE);
    lv_timer_pause(t);
}

static void show_crop_indicator(int offset_permille, const char *hint)
{
    int off = offset_permille < 0 ? 0 : (offset_permille > 1000 ? 1000 : offset_permille);
    if (g_crop_bar && g_crop_thumb) {
        int bh = lv_obj_get_height(g_crop_bar);
        int th = lv_obj_get_height(g_crop_thumb);
        int travel = bh - th;
        if (travel < 0) travel = 0;
        int ty = (travel * off + 500) / 1000;
        lv_obj_set_y(g_crop_thumb, ty);
        lv_obj_remove_flag(g_crop_bar, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_crop_pill && g_crop_lbl) {
        if (hint && hint[0]) {
            lv_label_set_text(g_crop_lbl, hint);
        } else {
            lv_label_set_text_fmt(g_crop_lbl, "画面位置 %d%%", (off + 5) / 10);
        }
        lv_obj_remove_flag(g_crop_pill, LV_OBJ_FLAG_HIDDEN);
    }
    __atomic_store_n(&g_crop_bar_visible, 1, __ATOMIC_RELEASE);
    if (g_crop_fade) {
        lv_timer_reset(g_crop_fade);
        lv_timer_resume(g_crop_fade);
    }
}

void page_cinema_cancel_gesture(void)
{
    if (g_cn_mode == 3) {
        sp_end();
    } else if (g_cn_mode == 4) {
        app_ctrl_set_temp_speed(app_ctrl_speed());
    }
    g_cn_mode = 0;
    g_cn_suppress_click = 1;
}

static void cinema_gesture_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *ind = lv_indev_active();
    lv_point_t pt = { 0, 0 };
    if (ind) lv_indev_get_point(ind, &pt);

    const LayoutMetrics *m = lm_get();
    int w = m->W, h = m->H;
    int64_t dur = g_cn_dur > 0 ? g_cn_dur : 180000LL;

    if (code == LV_EVENT_PRESSED) {
        g_cn_p0 = pt;
        g_cn_t0 = lv_tick_get();
        g_cn_aq_t = 0;
        g_cn_mode = 0;
        g_cn_suppress_click = 0;
        g_cn_crop_base = g_crop_off;
        g_cn_seek_base = g_cn_pos;
        g_cn_seek_target = g_cn_pos;
        int sv = ao_system_volume();
        if (sv >= 0) g_cn_vol = sv;
        gs_set_bounds(w, h, 400);
        gs_set_start_values(g_cn_bright, g_cn_vol);
        return;
    }

    if (code == LV_EVENT_PRESSING) {
        int dx = (int)pt.x - (int)g_cn_p0.x;
        int dy = (int)pt.y - (int)g_cn_p0.y;
        int adx = dx < 0 ? -dx : dx;
        int ady = dy < 0 ? -dy : dy;
        int pad = m->pad > 0 ? m->pad : 8;
        uint32_t hold = lv_tick_elaps(g_cn_t0);

        int lim = (h * 10) / 100;
        int guard = (lim > 18) ? lim : 18;
        int top_pass = ((int)g_cn_p0.y < guard && dy > 0 && adx < pad);
        if (top_pass && g_cn_mode == 0) {
            return;
        }

        /* 方案 A：裁切模式（g_mode == 1）下，全屏上下滑专用于移画面，与亮度/音量彻底解耦 */
        if (g_mode == 1) {
            if (g_cn_mode == 6 || (g_cn_mode == 0 && ady >= pad && ady >= adx)) {
                g_cn_mode = 6;
                g_cn_suppress_click = 1;
                int denom = (h > 0) ? h : 1;
                int next_off = g_cn_crop_base - (dy * 1000) / denom;
                if (next_off < 0) next_off = 0;
                if (next_off > 1000) next_off = 1000;
                g_crop_off = next_off;
                vp_set_crop(1, g_crop_off);
                show_crop_indicator(g_crop_off, NULL);
                if (g_paused || ls_current() == LS_PAUSED || lv_tick_elaps(g_cn_crop_t) >= 30u) {
                    vdec_rerender_last();
                    g_cn_crop_t = lv_tick_get();
                }
                return;
            }
        }

        gs_set_hold_ms((g_cn_mode == 0) ? (int)hold : 0);
        int gx = (int)g_cn_p0.x;
        int gy = (int)g_cn_p0.y;
        if (g_cn_mode == 1) {
            gx = w / 4;
        } else if (g_cn_mode == 2 || g_cn_mode == 3 || (g_cn_mode == 0 && adx >= pad && adx > ady)) {
            gx = (w * 3) / 4;
        }
        GsResult res;
        gs_handle(gx, gy, 1, dx, dy, dur, &res);

        if (g_mode == 1 && (res.action == GS_BRIGHT || res.action == GS_VOLUME)) {
            return;
        }

        if (res.action == GS_BRIGHT && (g_cn_mode == 0 || g_cn_mode == 1)) {
            int changed = (g_cn_mode == 0 || res.value != g_cn_bright);
            g_cn_mode = 1;
            g_cn_suppress_click = 1;
            g_cn_bright = res.value;
            gs_indicator_show(1, res.value);
            if (changed && (g_cn_aq_t == 0u || lv_tick_elaps(g_cn_aq_t) >= 100u)) {
                char pay[48];
                snprintf(pay, sizeof pay, "{\"value\":%d}", res.value);
                aq_push(AQ_SET_BRIGHTNESS, pay);
                g_cn_aq_t = lv_tick_get() ? lv_tick_get() : 1u;
            }
        } else if (res.action == GS_VOLUME && (g_cn_mode == 0 || g_cn_mode == 2)) {
            int changed = (g_cn_mode == 0 || res.value != g_cn_vol);
            g_cn_mode = 2;
            g_cn_suppress_click = 1;
            g_cn_vol = res.value;
            if (changed) ao_set_volume_percent(res.value);
            gs_indicator_show(0, res.value);
            if (changed && (g_cn_aq_t == 0u || lv_tick_elaps(g_cn_aq_t) >= 100u)) {
                char pay[48];
                snprintf(pay, sizeof pay, "{\"value\":%d}", res.value);
                aq_push(AQ_SET_VOLUME, pay);
                g_cn_aq_t = lv_tick_get() ? lv_tick_get() : 1u;
            }
        } else if (res.action == GS_SEEK && (g_cn_mode == 0 || g_cn_mode == 3)) {
            if (g_cn_mode != 3) {
                sp_begin();
                g_cn_mode = 3;
                g_cn_suppress_click = 1;
            }
            int64_t next = g_cn_seek_base + (int64_t)res.delta_ms;
            if (next < 0) next = 0;
            if (next > dur) next = dur;
            g_cn_seek_target = next;
            sp_update(next, dur);
            page_cinema_set_progress(next, g_cn_dur);
        } else if (res.action == GS_SPEED && res.value == 200 && g_cn_mode == 0) {
            g_cn_mode = 4;
            g_cn_suppress_click = 1;
            app_ctrl_set_temp_speed(2.0f);
        } else if (res.action == GS_PODCAST && g_cn_mode == 0) {
            g_cn_mode = 5;
            g_cn_suppress_click = 1;
            app_ctrl_enter_podcast();
        }
        return;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        GsResult res;
        gs_handle((int)pt.x, (int)pt.y, 2, 0, 0, dur, &res);
        if (g_cn_mode == 1) {
            char pay[48];
            snprintf(pay, sizeof pay, "{\"value\":%d}", g_cn_bright);
            aq_push(AQ_SET_BRIGHTNESS, pay);
        } else if (g_cn_mode == 2) {
            char pay[48];
            ao_set_volume_percent(g_cn_vol);
            snprintf(pay, sizeof pay, "{\"value\":%d}", g_cn_vol);
            aq_push(AQ_SET_VOLUME, pay);
        } else if (g_cn_mode == 3) {
            sp_end();
            if (pl_is_running()) pl_seek(g_cn_seek_target);
        } else if (g_cn_mode == 4) {
            app_ctrl_set_temp_speed(app_ctrl_speed());
        }
        g_cn_mode = 0;
    }
}

static void cinema_touch_cb(lv_event_t *e)
{
    static unsigned s_last_tick = 0;
    (void)e;
    if (g_cn_suppress_click) {
        g_cn_suppress_click = 0;
        return;
    }
    page_cinema_touch();
    unsigned now = (unsigned)lv_tick_get();
    if (s_last_tick && (unsigned)(now - s_last_tick) < 350u) {
        s_last_tick = 0;
        page_cinema_dblclick();
    } else {
        s_last_tick = now ? now : 1u;
    }
}

static void mode_btn_cb(lv_event_t *e)
{
    (void)e;
    page_cinema_set_mode((g_mode + 1) % 3);
    page_cinema_touch();
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    page_cinema_dblclick();
}

static void pause_btn_cb(lv_event_t *e)
{
    (void)e;
    if (!g_paused && pl_is_running()) {
        if (ls_transition(LS_PAUSED) == 0) {
            g_paused = 1;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "继续");
        }
    } else {
        if (ls_transition(LS_APP_SHOW) == 0) {
            g_paused = 0;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "暂停");
        }
        if (!pl_is_running()) {
            app_ctrl_resume_if_stopped();
        }
    }
    page_cinema_touch();
}

static void speed_btn_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_cycle_speed();
    page_cinema_touch();
}

static void dm_btn_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_toggle_danmaku();
    page_cinema_touch();
}

int page_cinema_mode(void)
{
    return g_mode;
}

void page_cinema_visible_bars(int *top_h, int *bot_h)
{
    int vis = __atomic_load_n(&g_bars_visible, __ATOMIC_ACQUIRE);
    if (top_h) *top_h = vis ? g_top_h : 0;
    if (bot_h) *bot_h = vis ? g_bot_h : 0;
}

int page_cinema_has_overlay(void)
{
    if (__atomic_load_n(&g_bars_visible, __ATOMIC_ACQUIRE)) return 1;
    if (__atomic_load_n(&g_crop_bar_visible, __ATOMIC_ACQUIRE)) return 1;
    if (gs_indicator_visible()) return 1;
    if (sp_is_active()) return 1;
    return 0;
}

void page_cinema_set_meta(const char *title)
{
    if (title && title[0]) {
        snprintf(g_cached_title, sizeof g_cached_title, "%s", title);
    }
    if (g_title_lbl) {
        lv_label_set_text(g_title_lbl, g_cached_title);
    }
}

void page_cinema_set_progress(int64_t pos_ms, int64_t dur_ms)
{
    g_cn_pos = pos_ms > 0 ? pos_ms : 0;
    g_cn_dur = dur_ms > 0 ? dur_ms : 0;
    int lp = (ls_current() == LS_PAUSED) ? 1 : 0;
    if (lp != g_paused) {
        g_paused = lp;
        if (g_pause_lbl) lv_label_set_text(g_pause_lbl, g_paused ? "继续" : "暂停");
    }
    if (!g_time_lbl) return;
    char t1[16], t2[16], full[40];
    pg_player_format_ms(pos_ms, t1, sizeof t1);
    pg_player_format_ms(dur_ms, t2, sizeof t2);
    snprintf(full, sizeof full, "%s / %s", t1, t2);
    lv_label_set_text(g_time_lbl, full);
}

void page_cinema_set_speed(float speed)
{
    if (!g_spd_lbl) return;
    int x100 = (int)(speed * 100.0f + 0.5f);
    if (x100 % 10 == 0) {
        lv_label_set_text_fmt(g_spd_lbl, "%d.%dx", x100 / 100, (x100 % 100) / 10);
    } else {
        lv_label_set_text_fmt(g_spd_lbl, "%d.%02dx", x100 / 100, x100 % 100);
    }
}

void page_cinema_set_danmaku(int on)
{
    if (g_dm_lbl) lv_label_set_text(g_dm_lbl, on ? "弹幕" : "无弹");
    if (g_dm_btn) lv_obj_set_style_bg_color(g_dm_btn, th_color(on ? TH_INFO : TH_BORDER), 0);
}

void page_cinema_reset_crop(void)
{
    g_crop_off = 500;
    if (g_mode == 1) vp_set_crop(1, g_crop_off);
}

static int page_cinema_apply_mode(int mode, int rerender)
{
    const LayoutMetrics *m = lm_get();
    int x = 0, y = 0, w = 0, h = 0;
    int lm_mode;
    if (mode < 0 || mode > 2) return -1;
    g_mode = mode;
    lm_mode = (mode == 0) ? 1 : 2;
    lm_video_rect(lm_mode, &x, &y, &w, &h);
    vp_set_crop(mode == 1 ? 1 : 0, g_crop_off);
    pl_set_viewport(w, h, lm_mode);
    if (g_video) {
        lv_obj_set_pos(g_video, x, y);
        lv_obj_set_size(g_video, w, h);
    }
    if (g_mode_lbl) {
        const char *txt = (mode == 0) ? "适应" : ((mode == 1) ? "裁切" : "拉伸");
        lv_label_set_text(g_mode_lbl, txt);
    }
    if (mode == 1) {
        show_crop_indicator(g_crop_off, rerender ? "裁切模式：上下滑移画面" : NULL);
    } else {
        if (g_crop_bar) lv_obj_add_flag(g_crop_bar, LV_OBJ_FLAG_HIDDEN);
        if (g_crop_pill) lv_obj_add_flag(g_crop_pill, LV_OBJ_FLAG_HIDDEN);
        __atomic_store_n(&g_crop_bar_visible, 0, __ATOMIC_RELEASE);
    }
    if (mode == 0 && (w < m->W || h < m->H)) {
        cn_log("[T3.4] CINEMA_GLOW vp=%dx%d", w, h);
    }
    cn_log("[T3.4] CINEMA_MODE m=%d crop_off=%d vp=%dx%d", mode, g_crop_off, w, h);
    if (rerender) vdec_rerender_last();
    return 0;
}

int page_cinema_set_mode(int mode)
{
    return page_cinema_apply_mode(mode, 1);
}

void page_cinema_set_default_mode(int mode)
{
    if (mode < 0 || mode > 2) return;
    if (g_cinema_root) {
        page_cinema_apply_mode(mode, 1);
    } else {
        g_mode = mode;
    }
}

void page_cinema_touch(void)
{
    __atomic_store_n(&g_bars_visible, 1, __ATOMIC_RELEASE);
    if (g_top) lv_obj_remove_flag(g_top, LV_OBJ_FLAG_HIDDEN);
    if (g_bot) lv_obj_remove_flag(g_bot, LV_OBJ_FLAG_HIDDEN);
    if (g_fade) {
        lv_timer_reset(g_fade);
        lv_timer_resume(g_fade);
    }
}

void page_cinema_dblclick(void)
{
    int x = 0, y = 0, w = 0, h = 0;
    vp_set_crop(0, 500);
    lm_video_rect(0, &x, &y, &w, &h);
    pl_set_viewport(w, h, 0);
    ui_show(PAGE_PLAYER);
}

lv_obj_t *page_cinema_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    const lv_font_t *fb = fa_get(m->fontBody);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_cinema_root = root;
    __atomic_store_n(&g_bars_visible, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_crop_bar_visible, 0, __ATOMIC_RELEASE);
    g_paused = (ls_current() == LS_PAUSED) ? 1 : 0;
    g_cn_mode = 0;
    g_cn_suppress_click = 0;
    th_style_panel_flat(root, TH_BG, 0, 0);

    g_video = lv_obj_create(root);
    th_style_panel_flat(g_video, TH_BG, 0, 0);
    lv_obj_set_style_bg_opa(g_video, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(g_video, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_video, cinema_gesture_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_video, cinema_gesture_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_video, cinema_gesture_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_video, cinema_gesture_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_video, cinema_touch_cb, LV_EVENT_CLICKED, NULL);

    int top = (int)roundf(28.0f * m->s);
    int bot = (int)roundf(32.0f * m->s);
    g_top_h = top;
    g_bot_h = bot;

    g_top = lv_obj_create(root);
    th_style_panel_flat(g_top, TH_CARD, 0, 0);
    lv_obj_set_pos(g_top, 0, 0);
    lv_obj_set_size(g_top, m->W, top);
    lv_obj_add_flag(g_top, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *bk = lv_button_create(g_top);
    th_style_btn_compact(bk, TH_BORDER, 4);
    lv_obj_set_size(bk, m->navW, top - 6);
    lv_obj_align(bk, LV_ALIGN_LEFT_MID, m->pad / 2, 0);
    lv_obj_t *bkl = lv_label_create(bk);
    lv_label_set_text(bkl, "返回");
    lv_obj_set_style_text_font(bkl, fm, 0);
    lv_obj_set_style_text_color(bkl, lv_color_white(), 0);
    lv_obj_center(bkl);
    lv_obj_add_event_cb(bk, back_btn_cb, LV_EVENT_CLICKED, NULL);

    g_title_lbl = lv_label_create(g_top);
    lv_label_set_text(g_title_lbl, g_cached_title);
    lv_obj_set_width(g_title_lbl, m->W - m->navW - m->pad * 2);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_title_lbl, fb, 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_white(), 0);
    lv_obj_align(g_title_lbl, LV_ALIGN_LEFT_MID, m->navW + m->pad, 0);
    ui_dbg_rect("CINEMA_TOP", g_top);

    g_bot = lv_obj_create(root);
    th_style_panel_flat(g_bot, TH_CARD, 0, 0);
    lv_obj_set_pos(g_bot, 0, m->H - bot);
    lv_obj_set_size(g_bot, m->W, bot);
    lv_obj_add_flag(g_bot, LV_OBJ_FLAG_CLICKABLE);

    int x0 = m->pad / 2;
    int bw = m->navW;
    int bh = bot - 8;
    int gap = m->pad / 2;

    lv_obj_t *pbtn = lv_button_create(g_bot);
    th_style_btn_compact(pbtn, TH_ACCENT, 4);
    lv_obj_set_size(pbtn, bw, bh);
    lv_obj_align(pbtn, LV_ALIGN_LEFT_MID, x0, 0);
    g_pause_lbl = lv_label_create(pbtn);
    lv_label_set_text(g_pause_lbl, g_paused ? "继续" : "暂停");
    lv_obj_set_style_text_font(g_pause_lbl, fm, 0);
    lv_obj_set_style_text_color(g_pause_lbl, lv_color_white(), 0);
    lv_obj_center(g_pause_lbl);
    lv_obj_add_event_cb(pbtn, pause_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *sbtn = lv_button_create(g_bot);
    th_style_btn_compact(sbtn, TH_BORDER, 4);
    lv_obj_set_size(sbtn, bw, bh);
    lv_obj_align(sbtn, LV_ALIGN_LEFT_MID, x0 + bw + gap, 0);
    g_spd_lbl = lv_label_create(sbtn);
    lv_label_set_text(g_spd_lbl, "1.0x");
    lv_obj_set_style_text_font(g_spd_lbl, fm, 0);
    lv_obj_set_style_text_color(g_spd_lbl, lv_color_white(), 0);
    lv_obj_center(g_spd_lbl);
    lv_obj_add_event_cb(sbtn, speed_btn_cb, LV_EVENT_CLICKED, NULL);

    g_dm_btn = lv_button_create(g_bot);
    th_style_btn_compact(g_dm_btn, TH_INFO, 4);
    lv_obj_set_size(g_dm_btn, bw, bh);
    lv_obj_align(g_dm_btn, LV_ALIGN_LEFT_MID, x0 + (bw + gap) * 2, 0);
    g_dm_lbl = lv_label_create(g_dm_btn);
    lv_label_set_text(g_dm_lbl, "弹幕");
    lv_obj_set_style_text_font(g_dm_lbl, fm, 0);
    lv_obj_set_style_text_color(g_dm_lbl, lv_color_white(), 0);
    lv_obj_center(g_dm_lbl);
    lv_obj_add_event_cb(g_dm_btn, dm_btn_cb, LV_EVENT_CLICKED, NULL);

    g_time_lbl = lv_label_create(g_bot);
    lv_label_set_text(g_time_lbl, "00:00 / 00:00");
    lv_obj_set_style_text_font(g_time_lbl, fm, 0);
    lv_obj_set_style_text_color(g_time_lbl, lv_color_white(), 0);
    lv_obj_align(g_time_lbl, LV_ALIGN_CENTER, bw / 2, 0);

    lv_obj_t *mbtn = lv_button_create(g_bot);
    th_style_btn_compact(mbtn, TH_BORDER, 4);
    lv_obj_set_size(mbtn, m->navW + m->pad, bh);
    lv_obj_align(mbtn, LV_ALIGN_RIGHT_MID, -m->pad / 2, 0);
    g_mode_lbl = lv_label_create(mbtn);
    lv_label_set_text(g_mode_lbl, "满屏");
    lv_obj_set_style_text_font(g_mode_lbl, fm, 0);
    lv_obj_set_style_text_color(g_mode_lbl, lv_color_white(), 0);
    lv_obj_center(g_mode_lbl);
    lv_obj_add_event_cb(mbtn, mode_btn_cb, LV_EVENT_CLICKED, NULL);
    ui_dbg_rect("CINEMA_BOT", g_bot);

    page_cinema_set_speed(app_ctrl_speed());
    page_cinema_set_danmaku(app_ctrl_danmaku_on());
    {
        int cbh = (int)lroundf((float)m->H * 0.42f);
        int cbw = (int)lroundf(4.0f * m->s);
        if (cbw < 3) cbw = 3;
        int cth = cbh / 4;
        if (cth < 10) cth = 10;
        g_crop_bar = lv_obj_create(root);
        th_style_panel_flat(g_crop_bar, TH_BORDER, 2, 0);
        lv_obj_set_size(g_crop_bar, cbw, cbh);
        lv_obj_set_pos(g_crop_bar, m->W - m->pad - cbw, (m->H - cbh) / 2);
        lv_obj_remove_flag(g_crop_bar, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(g_crop_bar, LV_OBJ_FLAG_HIDDEN);

        g_crop_thumb = lv_obj_create(g_crop_bar);
        th_style_panel_flat(g_crop_thumb, TH_INFO, 2, 0);
        lv_obj_set_size(g_crop_thumb, cbw, cth);
        lv_obj_set_pos(g_crop_thumb, 0, (cbh - cth) / 2);
        lv_obj_remove_flag(g_crop_thumb, LV_OBJ_FLAG_CLICKABLE);

        int pill_h = (int)lroundf(22.0f * m->s);
        if (pill_h < 20) pill_h = 20;
        g_crop_pill = lv_obj_create(root);
        lv_obj_set_size(g_crop_pill, LV_SIZE_CONTENT, pill_h);
        lv_obj_set_style_bg_color(g_crop_pill, th_color(TH_CARD), 0);
        lv_obj_set_style_bg_opa(g_crop_pill, LV_OPA_90, 0);
        lv_obj_set_style_border_color(g_crop_pill, th_color(TH_INFO), 0);
        lv_obj_set_style_border_width(g_crop_pill, 1, 0);
        lv_obj_set_style_radius(g_crop_pill, 6, 0);
        lv_obj_set_style_pad_hor(g_crop_pill, 8, 0);
        lv_obj_set_style_pad_ver(g_crop_pill, 2, 0);
        lv_obj_remove_flag(g_crop_pill, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(g_crop_pill, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(g_crop_pill, LV_ALIGN_TOP_MID, 0, g_top_h + m->pad / 2);
        lv_obj_add_flag(g_crop_pill, LV_OBJ_FLAG_HIDDEN);

        g_crop_lbl = lv_label_create(g_crop_pill);
        lv_label_set_text(g_crop_lbl, "画面位置 50%");
        lv_obj_set_style_text_font(g_crop_lbl, fm, 0);
        lv_obj_set_style_text_color(g_crop_lbl, lv_color_white(), 0);
        lv_obj_center(g_crop_lbl);

        g_crop_fade = lv_timer_create(crop_fade_cb, 1800, NULL);
        lv_timer_pause(g_crop_fade);
    }
    page_cinema_apply_mode(g_mode >= 0 && g_mode <= 2 ? g_mode : 0, 0);
    sp_set_centered(1);
    sp_attach(root);
    gs_indicator_draw(root);
    g_fade = lv_timer_create(fade_cb, 3000, NULL);
    return root;
}

void page_cinema_destroy(void)
{
    int x = 0, y = 0, w = 0, h = 0;
    vp_set_crop(0, 500);
    lm_video_rect(0, &x, &y, &w, &h);
    pl_set_viewport(w, h, 0);
    sp_detach();
    gs_indicator_detach();
    if (g_crop_fade) {
        lv_timer_delete(g_crop_fade);
        g_crop_fade = NULL;
    }
    if (g_fade) {
        lv_timer_delete(g_fade);
        g_fade = NULL;
    }
    __atomic_store_n(&g_bars_visible, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_crop_bar_visible, 0, __ATOMIC_RELEASE);
    g_top_h = 0;
    g_bot_h = 0;
    g_cn_mode = 0;
    g_cn_suppress_click = 0;
    g_crop_bar = NULL;
    g_crop_thumb = NULL;
    g_crop_pill = NULL;
    g_crop_lbl = NULL;
    g_video = NULL;
    g_top = NULL;
    g_bot = NULL;
    g_title_lbl = NULL;
    g_time_lbl = NULL;
    g_mode_lbl = NULL;
    g_pause_lbl = NULL;
    g_spd_lbl = NULL;
    g_dm_btn = NULL;
    g_dm_lbl = NULL;
    g_cinema_root = NULL;
}
