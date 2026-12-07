#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "bridge/lifecycle.h"
#include "common/log_util.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifndef HOST_TEST
#include "player/demux.h"
#include "ui_lvgl/app_controller.h"
#endif

static int g_podcast_active = 0;
static int g_podcast_timer_min = 0;
static PlayConfig g_saved_cfg;
static int g_has_saved_cfg = 0;
static char g_pc_title[192] = "纯音频后台播客模式";
static char g_pc_up[64] = "哔哩哔哩听视频";

#ifndef HOST_TEST
static lv_obj_t *g_podcast_root = NULL;
static lv_obj_t *g_title_lbl = NULL;
static lv_obj_t *g_timer_lbl = NULL;
static lv_obj_t *g_pause_lbl = NULL;
static int g_pc_paused = 0;

static void pc_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static void pause_btn_cb(lv_event_t *e)
{
    (void)e;
    if (!pl_is_running()) {
        if (app_ctrl_resume_if_stopped() > 0) {
            g_pc_paused = 0;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "暂停");
        }
        return;
    }
    if (!g_pc_paused) {
        if (ls_transition(LS_PAUSED) == 0) {
            g_pc_paused = 1;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "继续");
        }
    } else {
        if (ls_transition(LS_APP_SHOW) == 0) {
            g_pc_paused = 0;
            if (g_pause_lbl) lv_label_set_text(g_pause_lbl, "暂停");
        }
    }
}

static void timer_btn_cb(lv_event_t *e)
{
    (void)e;
    int next = (g_podcast_timer_min + 15) % 75;
    pg_podcast_set_timer(next);
}

static void exit_btn_cb(lv_event_t *e)
{
    (void)e;
    pg_podcast_exit();
}

lv_obj_t *page_podcast_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *ft = fa_get(m->fontTitle);
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    int side = pg_podcast_cover_side();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_podcast_root = root;
    g_pc_paused = (ls_current() == LS_PAUSED) ? 1 : 0;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int cy = (m->H - side) / 2;
    lv_obj_t *cover = lv_obj_create(root);
    th_style_panel_flat(cover, TH_CARD, 6, 0);
    lv_obj_set_pos(cover, m->pad, cy);
    lv_obj_set_size(cover, side, side);
    lv_obj_set_style_border_color(cover, th_color(TH_ACCENT), 0);
    lv_obj_set_style_border_width(cover, 1, 0);
    lv_obj_t *cl = lv_label_create(cover);
    lv_label_set_text(cl, "听视频");
    lv_obj_set_style_text_font(cl, ft, 0);
    lv_obj_set_style_text_color(cl, lv_color_white(), 0);
    lv_obj_center(cl);
    ui_dbg_rect("PODCAST_COVER", cover);

    int px = m->pad * 2 + side;
    int pw = m->W - px - m->pad;
    if (pw < m->barH * 2) pw = m->barH * 2;
    int ph = m->H - 2 * m->pad;
    int inner_w = pw - 2 * m->pad;
    int inner_h = ph - 2 * m->pad;

    lv_obj_t *panel = lv_obj_create(root);
    th_style_panel_flat(panel, TH_CARD, 6, m->pad);
    lv_obj_set_pos(panel, px, m->pad);
    lv_obj_set_size(panel, pw, ph);

    g_title_lbl = lv_label_create(panel);
    lv_label_set_text(g_title_lbl, g_pc_title);
    lv_obj_set_pos(g_title_lbl, 0, 0);
    lv_obj_set_size(g_title_lbl, inner_w, m->fontTitle * 2 + 8);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_title_lbl, ft, 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_white(), 0);

    lv_obj_t *up_lbl = lv_label_create(panel);
    lv_label_set_text(up_lbl, g_pc_up);
    lv_obj_set_pos(up_lbl, 0, m->fontTitle * 2 + 12);
    lv_obj_set_width(up_lbl, inner_w);
    lv_label_set_long_mode(up_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(up_lbl, fb, 0);
    lv_obj_set_style_text_color(up_lbl, th_color(TH_INFO), 0);

    g_timer_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_timer_lbl, 0, m->fontTitle * 2 + m->fontBody + 20);
    if (g_podcast_timer_min > 0) {
        lv_label_set_text_fmt(g_timer_lbl, "纯音频省流中  |  定时关闭: %d 分钟", g_podcast_timer_min);
    } else {
        lv_label_set_text(g_timer_lbl, "纯音频省流中  |  定时关闭: 未开启");
    }
    lv_obj_set_style_text_font(g_timer_lbl, fm, 0);
    lv_obj_set_style_text_color(g_timer_lbl, lv_color_hex(0x9BA1B0u), 0);

    int gap = m->pad / 2;
    int btn_h = m->barH + 4;
    int btn_w = (inner_w - 2 * gap) / 3;
    int btn_y = inner_h - btn_h;

    lv_obj_t *b0 = lv_button_create(panel);
    th_style_btn_compact(b0, TH_ACCENT, 4);
    lv_obj_set_pos(b0, 0, btn_y);
    lv_obj_set_size(b0, btn_w, btn_h);
    g_pause_lbl = lv_label_create(b0);
    lv_label_set_text(g_pause_lbl, g_pc_paused ? "继续" : "暂停");
    lv_obj_set_style_text_font(g_pause_lbl, fm, 0);
    lv_obj_set_style_text_color(g_pause_lbl, lv_color_white(), 0);
    lv_obj_center(g_pause_lbl);
    lv_obj_add_event_cb(b0, pause_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b1 = lv_button_create(panel);
    th_style_btn_compact(b1, TH_BORDER, 4);
    lv_obj_set_pos(b1, btn_w + gap, btn_y);
    lv_obj_set_size(b1, btn_w, btn_h);
    lv_obj_t *l1 = lv_label_create(b1);
    lv_label_set_text(l1, "定时 +15分");
    lv_obj_set_style_text_font(l1, fm, 0);
    lv_obj_set_style_text_color(l1, lv_color_white(), 0);
    lv_obj_center(l1);
    lv_obj_add_event_cb(b1, timer_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b2 = lv_button_create(panel);
    th_style_btn_compact(b2, TH_BORDER, 4);
    lv_obj_set_pos(b2, (btn_w + gap) * 2, btn_y);
    lv_obj_set_size(b2, btn_w, btn_h);
    lv_obj_t *l2 = lv_label_create(b2);
    lv_label_set_text(l2, "返回视频");
    lv_obj_set_style_text_font(l2, fm, 0);
    lv_obj_set_style_text_color(l2, lv_color_white(), 0);
    lv_obj_center(l2);
    lv_obj_add_event_cb(b2, exit_btn_cb, LV_EVENT_CLICKED, NULL);
    return root;
}

void page_podcast_destroy(void)
{
    g_title_lbl = NULL;
    g_timer_lbl = NULL;
    g_pause_lbl = NULL;
    g_podcast_root = NULL;
}
#endif /* HOST_TEST */

void pg_podcast_set_meta(const char *title, const char *up)
{
    if (title && title[0]) snprintf(g_pc_title, sizeof g_pc_title, "%s", title);
    else snprintf(g_pc_title, sizeof g_pc_title, "纯音频后台播客模式");
    if (up && up[0]) snprintf(g_pc_up, sizeof g_pc_up, "%s", up);
    else snprintf(g_pc_up, sizeof g_pc_up, "哔哩哔哩听视频");
#ifndef HOST_TEST
    if (g_title_lbl) lv_label_set_text(g_title_lbl, g_pc_title);
#endif
}

int pg_podcast_cover_side(void)
{
    const LayoutMetrics *m = lm_get();
    return (int)lroundf((float)m->H * 0.72f);
}

int pg_podcast_enter(int64_t bvid, int64_t cid)
{
    (void)bvid;
    (void)cid;
    g_podcast_active = 1;
    ls_set_podcast_mode(1);
    ls_release_keep_screen_on();
#ifndef HOST_TEST
    pc_log("[T4.4] PODCAST_ENTER side=%d bvid=%lld cid=%lld",
           pg_podcast_cover_side(), (long long)bvid, (long long)cid);
    if (ui_current() >= 0) ui_show(PAGE_PODCAST);
#endif
    return 0;
}

int pg_podcast_enter_cfg(const PlayConfig *cfg)
{
    g_podcast_active = 1;
    ls_set_podcast_mode(1);
    ls_release_keep_screen_on();
    if (cfg && cfg->audio_url[0]) {
        g_saved_cfg = *cfg;
        g_has_saved_cfg = 1;
#ifndef HOST_TEST
        PlayConfig audio_cfg = *cfg;
        float sp = app_ctrl_speed();
        audio_cfg.has_video = 0;
        if (pl_is_running()) pl_stop();
        if (pl_start(&audio_cfg) == 0 && sp >= 0.5f && sp <= 2.0f && sp != 1.0f) {
            pl_set_speed(sp);
        }
#endif
    }
#ifndef HOST_TEST
    pc_log("[T4.4] PODCAST_ENTER side=%d src_kind=%d start_ms=%lld",
           pg_podcast_cover_side(), cfg ? cfg->src_kind : -1,
           cfg ? (long long)cfg->start_ms : 0LL);
    if (ui_current() >= 0) ui_show(PAGE_PODCAST);
#endif
    return 0;
}

int pg_podcast_exit(void)
{
    g_podcast_active = 0;
    ls_set_podcast_mode(0);
    if (ls_current() == LS_SCREEN_OFF_AUDIO) {
        ls_transition(LS_APP_SHOW);
    }
#ifndef HOST_TEST
    if (g_has_saved_cfg && g_saved_cfg.video_url[0]) {
        PlayConfig vcfg = g_saved_cfg;
        int64_t pos = pl_is_running() ? pl_master_pts_ms() : vcfg.start_ms;
        float sp = app_ctrl_speed();
        vcfg.has_video = 1;
        vcfg.start_ms = pos > 0 ? pos : 0;
        if (pl_is_running()) pl_stop();
        if (pl_start(&vcfg) == 0 && sp >= 0.5f && sp <= 2.0f && sp != 1.0f) {
            pl_set_speed(sp);
        }
    }
    pc_log("[T4.4] PODCAST_EXIT");
    if (ui_current() == PAGE_PODCAST) ui_show(PAGE_PLAYER);
#endif
    g_has_saved_cfg = 0;
    return 0;
}

int pg_podcast_set_timer(int minutes)
{
    if (minutes < 0) return -1;
    g_podcast_timer_min = minutes;
#ifndef HOST_TEST
    if (g_timer_lbl) {
        if (g_podcast_timer_min > 0) {
            lv_label_set_text_fmt(g_timer_lbl, "纯音频省流中  |  定时关闭: %d 分钟", g_podcast_timer_min);
        } else {
            lv_label_set_text(g_timer_lbl, "纯音频省流中  |  定时关闭: 未开启");
        }
    }
    pc_log("[T4.4] PODCAST_TIMER min=%d", minutes);
#endif
    return 0;
}

int pg_podcast_is_active(void)
{
    return g_podcast_active;
}

int pg_podcast_screen_off(void)
{
    return ls_transition(LS_SCREEN_OFF_AUDIO);
}

int pg_podcast_wake(void)
{
    return ls_transition(LS_APP_SHOW);
}
