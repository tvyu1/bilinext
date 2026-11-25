#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "bridge/lifecycle.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifndef HOST_TEST
#include "player/demux.h"
#endif

static int g_podcast_active = 0;
static int g_podcast_timer_min = 0;
static PlayConfig g_saved_cfg;
static int g_has_saved_cfg = 0;

#ifndef HOST_TEST
static lv_obj_t *g_podcast_root = NULL;
static lv_obj_t *g_timer_lbl = NULL;

static void pc_log(const char *fmt, ...)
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

lv_obj_t *page_podcast_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    int side = pg_podcast_cover_side();
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_podcast_root = root;
    lv_obj_set_style_bg_color(root, th_color(TH_BG), 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    int cy = (m->H - side) / 2;
    lv_obj_t *cover = lv_obj_create(root);
    lv_obj_set_pos(cover, m->pad, cy);
    lv_obj_set_size(cover, side, side);
    lv_obj_set_style_bg_color(cover, th_color(TH_CARD), 0);
    lv_obj_set_style_border_color(cover, th_color(TH_ACCENT), 0);
    lv_obj_set_style_border_width(cover, 1, 0);
    lv_obj_t *cl = lv_label_create(cover);
    lv_label_set_text(cl, "Podcast");
    lv_obj_set_style_text_color(cl, lv_color_white(), 0);
    lv_obj_center(cl);
    ui_dbg_rect("PODCAST_COVER", cover);

    int px = m->pad * 2 + side;
    int pw = m->W - px - m->pad;
    lv_obj_t *panel = lv_obj_create(root);
    lv_obj_set_pos(panel, px, m->pad);
    lv_obj_set_size(panel, pw > m->barH ? pw : m->barH, m->H - 2 * m->pad);
    lv_obj_set_style_bg_color(panel, th_color(TH_CARD), 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, m->pad, 0);

    lv_obj_t *title = lv_label_create(panel);
    lv_label_set_text(title, "Audio Only Mode");
    lv_obj_set_pos(title, 0, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);

    g_timer_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_timer_lbl, 0, m->barH + m->pad);
    lv_label_set_text_fmt(g_timer_lbl, "Timer: %d min", g_podcast_timer_min);
    lv_obj_set_style_text_color(g_timer_lbl, th_color(TH_INFO), 0);
    return root;
}

void page_podcast_destroy(void)
{
    g_timer_lbl = NULL;
    g_podcast_root = NULL;
}
#endif /* HOST_TEST */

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
        audio_cfg.has_video = 0;
        if (pl_is_running()) pl_stop();
        pl_start(&audio_cfg);
#endif
    }
#ifndef HOST_TEST
    pc_log("[T4.4] PODCAST_ENTER side=%d", pg_podcast_cover_side());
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
        vcfg.has_video = 1;
        if (pl_is_running()) pl_stop();
        pl_start(&vcfg);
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
        lv_label_set_text_fmt(g_timer_lbl, "Timer: %d min", g_podcast_timer_min);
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
