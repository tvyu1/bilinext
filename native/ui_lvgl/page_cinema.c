#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "player/viewport.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

static int g_mode = 0;
static lv_obj_t *g_cinema_root = NULL;
static lv_obj_t *g_video = NULL;
static lv_obj_t *g_top = NULL;
static lv_obj_t *g_bot = NULL;
static lv_timer_t *g_fade = NULL;

static void cn_log(const char *fmt, ...)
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

static void fade_cb(lv_timer_t *t)
{
    if (g_top) lv_obj_set_style_opa(g_top, LV_OPA_TRANSP, 0);
    if (g_bot) lv_obj_set_style_opa(g_bot, LV_OPA_TRANSP, 0);
    cn_log("[T3.4] CINEMA_FADE opa=0");
    lv_timer_pause(t);
}

static void cinema_touch_cb(lv_event_t *e)
{
    static unsigned s_last_tick = 0;
    (void)e;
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
    page_cinema_set_mode(g_mode == 0 ? 1 : 0);
    page_cinema_touch();
}

int page_cinema_mode(void)
{
    return g_mode;
}

int page_cinema_set_mode(int mode)
{
    const LayoutMetrics *m = lm_get();
    int x = 0, y = 0, w = 0, h = 0;
    if (mode < 0 || mode > 1) return -1;
    g_mode = mode;
    lm_video_rect(mode + 1, &x, &y, &w, &h);
    pl_set_viewport(w, h, mode + 1);
    if (g_video) {
        lv_obj_set_pos(g_video, x, y);
        lv_obj_set_size(g_video, w, h);
    }
    if (mode == 0 && (w < m->W || h < m->H)) {
        cn_log("[T3.4] CINEMA_GLOW vp=%dx%d", w, h);
    }
    cn_log("[T3.4] CINEMA_MODE m=%d vp=%dx%d", mode, w, h);
    return 0;
}

void page_cinema_touch(void)
{
    if (g_top) lv_obj_set_style_opa(g_top, LV_OPA_COVER, 0);
    if (g_bot) lv_obj_set_style_opa(g_bot, LV_OPA_COVER, 0);
    if (g_fade) {
        lv_timer_reset(g_fade);
        lv_timer_resume(g_fade);
    }
}

void page_cinema_dblclick(void)
{
    int x = 0, y = 0, w = 0, h = 0;
    lm_video_rect(0, &x, &y, &w, &h);
    pl_set_viewport(w, h, 0);
    ui_show(PAGE_PLAYER);
}

lv_obj_t *page_cinema_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_cinema_root = root;
    lv_obj_set_style_bg_color(root, th_color(TH_BG), 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    g_video = lv_obj_create(root);
    lv_obj_set_style_bg_opa(g_video, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_video, 0, 0);
    lv_obj_add_event_cb(g_video, cinema_touch_cb, LV_EVENT_CLICKED, NULL);

    int top = (int)roundf(28.0f * m->s);
    int bot = (int)roundf(32.0f * m->s);

    g_top = lv_obj_create(root);
    lv_obj_set_pos(g_top, 0, 0);
    lv_obj_set_size(g_top, m->W, top);
    lv_obj_set_style_bg_color(g_top, th_color(TH_CARD), 0);
    lv_obj_set_style_border_width(g_top, 0, 0);
    lv_obj_add_flag(g_top, LV_OBJ_FLAG_CLICKABLE);
    ui_dbg_rect("CINEMA_TOP", g_top);

    g_bot = lv_obj_create(root);
    lv_obj_set_pos(g_bot, 0, m->H - bot);
    lv_obj_set_size(g_bot, m->W, bot);
    lv_obj_set_style_bg_color(g_bot, th_color(TH_CARD), 0);
    lv_obj_set_style_border_width(g_bot, 0, 0);
    lv_obj_add_flag(g_bot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *mbtn = lv_button_create(g_bot);
    lv_obj_set_size(mbtn, m->navW, bot - 4);
    lv_obj_align(mbtn, LV_ALIGN_RIGHT_MID, -m->pad, 0);
    lv_obj_add_event_cb(mbtn, mode_btn_cb, LV_EVENT_CLICKED, NULL);
    ui_dbg_rect("CINEMA_BOT", g_bot);

    page_cinema_set_mode(0);
    g_fade = lv_timer_create(fade_cb, 3000, NULL);
    return root;
}

void page_cinema_destroy(void)
{
    if (g_fade) {
        lv_timer_delete(g_fade);
        g_fade = NULL;
    }
    g_video = NULL;
    g_top = NULL;
    g_bot = NULL;
    g_cinema_root = NULL;
}
