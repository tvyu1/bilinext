#include "ui_lvgl/page_space.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOST_TEST
#define SPACE_MAX_ARCS    40
#define SPACE_MAX_SEASONS 20

static lv_obj_t *g_sp_root = NULL;
static lv_obj_t *g_av_img = NULL;
static lv_obj_t *g_name_lbl = NULL;
static lv_obj_t *g_fans_lbl = NULL;
static lv_obj_t *g_sign_lbl = NULL;
static lv_obj_t *g_follow_btn = NULL;
static lv_obj_t *g_follow_lbl = NULL;

static lv_obj_t *g_tab_arc_btn = NULL;
static lv_obj_t *g_tab_sea_btn = NULL;
static lv_obj_t *g_sea_back_btn = NULL;
static lv_obj_t *g_list_scroll = NULL;

static lv_image_dsc_t g_av_dsc;
static uint8_t *g_av_px = NULL;

static int64_t g_cur_mid = 0;
static char g_cur_name[64] = { 0 };
static int g_is_followed = 0;
static int g_right_tab = 0;      /* 0=投稿, 1=合集 */
static int g_season_level = 0;   /* 0=合集列表, 1=合集内视频 */
static int g_seasons_loaded = 0; /* 防风控：仅首次切到合集 Tab 才请求 */

static BsSpaceArchive g_arcs[SPACE_MAX_ARCS];
static int g_arc_cnt = 0;
static BsSpaceSeason g_seasons[SPACE_MAX_SEASONS];
static int g_season_cnt = 0;
static BsSpaceArchive g_sarcs[SPACE_MAX_ARCS];
static int g_sarc_cnt = 0;
static char g_sarc_title[128] = { 0 };

static void free_sp_avatar(void)
{
    if (g_av_img) {
        lv_image_set_src(g_av_img, NULL);
        lv_obj_add_flag(g_av_img, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_av_px) {
        lv_image_cache_drop(&g_av_dsc);
        free(g_av_px);
        g_av_px = NULL;
    }
    memset(&g_av_dsc, 0, sizeof g_av_dsc);
}

static void refresh_tab_btns(void)
{
    if (g_tab_arc_btn) lv_obj_set_style_bg_color(g_tab_arc_btn, th_color(g_right_tab == 0 ? TH_ACCENT : TH_BORDER), 0);
    if (g_tab_sea_btn) lv_obj_set_style_bg_color(g_tab_sea_btn, th_color(g_right_tab == 1 ? TH_ACCENT : TH_BORDER), 0);
    if (g_sea_back_btn) {
        if (g_right_tab == 1 && g_season_level == 1) lv_obj_remove_flag(g_sea_back_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_sea_back_btn, LV_OBJ_FLAG_HIDDEN);
    }
}

static void back_cb(lv_event_t *e) { (void)e; ui_handle_back(); }
static void follow_cb(lv_event_t *e) { (void)e; app_ctrl_space_toggle_follow(); }
static void arc_more_cb(lv_event_t *e) { (void)e; app_ctrl_space_load_more_arcs(); }

static void arc_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_arc_cnt) return;
    app_ctrl_open_video(g_arcs[idx].bvid, g_arcs[idx].cid, g_arcs[idx].title, g_cur_name, g_arcs[idx].dur_s);
}

static void season_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_season_cnt) return;
    g_season_level = 1;
    refresh_tab_btns();
    if (g_list_scroll) {
        const LayoutMetrics *m = lm_get();
        const lv_font_t *fm = fa_get(m->fontMeta);
        lv_obj_clean(g_list_scroll);
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, "正在加载合集视频...");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
    }
    app_ctrl_space_open_season(g_seasons[idx].id, g_seasons[idx].is_series, g_seasons[idx].name);
}

static void sarc_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_sarc_cnt) return;
    app_ctrl_space_play_season_archive(idx);
}

static void render_seasons_list(const char *err);

static void sea_back_cb(lv_event_t *e)
{
    (void)e;
    g_season_level = 0;
    refresh_tab_btns();
    render_seasons_list(NULL);
}

static void render_archives_list(int has_more, const char *err)
{
    if (!g_list_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_list_scroll);
    lv_obj_scroll_to_y(g_list_scroll, 0, LV_ANIM_OFF);

    if (err && err[0] && g_arc_cnt == 0) {
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, err);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_ACCENT), 0);
        return;
    }
    if (g_arc_cnt == 0) {
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, "暂无投稿视频");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
        return;
    }

    int row_w = lv_obj_get_width(g_list_scroll) - m->pad;
    int row_h = m->fontMeta * 2 + 12;
    for (int i = 0; i < g_arc_cnt; ++i) {
        lv_obj_t *b = lv_button_create(g_list_scroll);
        th_style_btn_compact(b, TH_BG, 4);
        lv_obj_set_size(b, row_w, row_h);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad / 2, 0);

        lv_obj_t *l1 = lv_label_create(b);
        lv_label_set_text(l1, g_arcs[i].title);
        lv_obj_set_pos(l1, 0, 2);
        lv_obj_set_size(l1, row_w - m->pad, m->fontMeta + 3);
        lv_label_set_long_mode(l1, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l1, fm, 0);
        lv_obj_set_style_text_color(l1, lv_color_white(), 0);

        lv_obj_t *l2 = lv_label_create(b);
        lv_label_set_text_fmt(l2, "%02d:%02d  ·  播放 %lld",
                              g_arcs[i].dur_s / 60, g_arcs[i].dur_s % 60, (long long)g_arcs[i].play);
        lv_obj_set_pos(l2, 0, m->fontMeta + 6);
        lv_obj_set_size(l2, row_w - m->pad, m->fontMeta + 2);
        lv_obj_set_style_text_font(l2, fm, 0);
        lv_obj_set_style_text_color(l2, th_color(TH_INFO), 0);

        lv_obj_add_event_cb(b, arc_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }

    if (has_more && g_arc_cnt < SPACE_MAX_ARCS) {
        lv_obj_t *mb = lv_button_create(g_list_scroll);
        th_style_btn_compact(mb, TH_BORDER, 4);
        lv_obj_set_size(mb, row_w, m->barH);
        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text(ml, "加载更多投稿");
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, lv_color_white(), 0);
        lv_obj_center(ml);
        lv_obj_add_event_cb(mb, arc_more_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
}

static void render_seasons_list(const char *err)
{
    if (!g_list_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_list_scroll);
    lv_obj_scroll_to_y(g_list_scroll, 0, LV_ANIM_OFF);

    if (err && err[0] && g_season_cnt == 0) {
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, err);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_ACCENT), 0);
        return;
    }
    if (g_season_cnt == 0) {
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, "该 UP 暂无合集或系列");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
        return;
    }

    int row_w = lv_obj_get_width(g_list_scroll) - m->pad;
    int row_h = m->barH + 4;
    for (int i = 0; i < g_season_cnt; ++i) {
        lv_obj_t *b = lv_button_create(g_list_scroll);
        th_style_btn_compact(b, TH_BG, 4);
        lv_obj_set_size(b, row_w, row_h);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad / 2, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text_fmt(l, "[%s] %s (%d)",
                              g_seasons[i].is_series ? "系列" : "合集",
                              g_seasons[i].name, g_seasons[i].total);
        lv_obj_set_width(l, row_w - m->pad);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_event_cb(b, season_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
}

static void render_season_archives(const char *err)
{
    if (!g_list_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_list_scroll);
    lv_obj_scroll_to_y(g_list_scroll, 0, LV_ANIM_OFF);

    if (err && err[0] && g_sarc_cnt == 0) {
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, err);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_ACCENT), 0);
        return;
    }
    int row_w = lv_obj_get_width(g_list_scroll) - m->pad;
    if (g_sarc_title[0]) {
        lv_obj_t *tl = lv_label_create(g_list_scroll);
        lv_label_set_text_fmt(tl, "%s（共%d个·点任一即连播）", g_sarc_title, g_sarc_cnt);
        lv_obj_set_width(tl, row_w);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(tl, fm, 0);
        lv_obj_set_style_text_color(tl, th_color(TH_INFO), 0);
    }
    int row_h = m->barH + 4;
    for (int i = 0; i < g_sarc_cnt; ++i) {
        lv_obj_t *b = lv_button_create(g_list_scroll);
        th_style_btn_compact(b, TH_BG, 4);
        lv_obj_set_size(b, row_w, row_h);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_pad_hor(b, m->pad / 2, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text_fmt(l, "%d. %s (%02d:%02d)",
                              i + 1, g_sarcs[i].title, g_sarcs[i].dur_s / 60, g_sarcs[i].dur_s % 60);
        lv_obj_set_width(l, row_w - m->pad);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_event_cb(b, sarc_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
}

static void right_tab_cb(lv_event_t *e)
{
    int tab = (int)(intptr_t)lv_event_get_user_data(e);
    g_right_tab = tab;
    g_season_level = 0;
    refresh_tab_btns();
    if (tab == 0) {
        render_archives_list(0, NULL);
    } else {
        if (!g_seasons_loaded) {
            if (g_list_scroll) {
                const LayoutMetrics *m = lm_get();
                const lv_font_t *fm = fa_get(m->fontMeta);
                lv_obj_clean(g_list_scroll);
                lv_obj_t *l = lv_label_create(g_list_scroll);
                lv_label_set_text(l, "正在懒加载合集与系列...");
                lv_obj_set_style_text_font(l, fm, 0);
                lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
            }
            app_ctrl_space_load_seasons();
        } else {
            render_seasons_list(NULL);
        }
    }
}
#endif

void pg_space_set_loading(int64_t mid, const char *name)
{
#ifndef HOST_TEST
    g_cur_mid = mid;
    snprintf(g_cur_name, sizeof g_cur_name, "%s", (name && name[0]) ? name : "UP主");
    g_right_tab = 0;
    g_season_level = 0;
    g_seasons_loaded = 0;
    g_arc_cnt = 0;
    g_season_cnt = 0;
    g_sarc_cnt = 0;
    free_sp_avatar();
    if (g_name_lbl) lv_label_set_text(g_name_lbl, g_cur_name);
    if (g_fans_lbl) lv_label_set_text(g_fans_lbl, "加载资料中...");
    if (g_sign_lbl) lv_label_set_text(g_sign_lbl, "");
    refresh_tab_btns();
    if (g_list_scroll) {
        const LayoutMetrics *m = lm_get();
        const lv_font_t *fm = fa_get(m->fontMeta);
        lv_obj_clean(g_list_scroll);
        lv_obj_t *l = lv_label_create(g_list_scroll);
        lv_label_set_text(l, "正在加载投稿列表...");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
    }
#else
    (void)mid; (void)name;
#endif
}

void pg_space_set_info(const BsSpaceInfo *info)
{
#ifndef HOST_TEST
    if (!info) return;
    g_cur_mid = info->mid;
    if (info->name[0]) snprintf(g_cur_name, sizeof g_cur_name, "%s", info->name);
    g_is_followed = info->is_followed ? 1 : 0;
    if (g_name_lbl && info->name[0]) lv_label_set_text(g_name_lbl, info->name);
    if (g_fans_lbl) {
        if (info->fans >= 10000) {
            lv_label_set_text_fmt(g_fans_lbl, "粉丝 %.1f万  关注 %lld",
                                  (double)info->fans / 10000.0, (long long)info->following);
        } else {
            lv_label_set_text_fmt(g_fans_lbl, "粉丝 %lld  关注 %lld",
                                  (long long)info->fans, (long long)info->following);
        }
    }
    if (g_sign_lbl) lv_label_set_text(g_sign_lbl, info->sign[0] ? info->sign : "暂无签名");
    if (g_follow_lbl) lv_label_set_text(g_follow_lbl, g_is_followed ? "已关" : "+关注");
    if (g_follow_btn) lv_obj_set_style_bg_color(g_follow_btn, th_color(g_is_followed ? TH_BORDER : TH_ACCENT), 0);
#else
    (void)info;
#endif
}

void pg_space_set_avatar(const uint8_t *bgra, int w, int h)
{
#ifndef HOST_TEST
    if (!g_av_img || !bgra || w <= 0 || h <= 0) return;
    size_t sz = (size_t)w * (size_t)h * 4u;
    uint8_t *copy = (uint8_t *)malloc(sz);
    if (!copy) return;
    memcpy(copy, bgra, sz);
    free_sp_avatar();
    g_av_px = copy;
    memset(&g_av_dsc, 0, sizeof g_av_dsc);
    g_av_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    g_av_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    g_av_dsc.header.w = (uint32_t)w;
    g_av_dsc.header.h = (uint32_t)h;
    g_av_dsc.header.stride = (uint32_t)w * 4u;
    g_av_dsc.data_size = (uint32_t)sz;
    g_av_dsc.data = g_av_px;
    lv_image_set_src(g_av_img, &g_av_dsc);
    lv_obj_remove_flag(g_av_img, LV_OBJ_FLAG_HIDDEN);
#else
    (void)bgra; (void)w; (void)h;
#endif
}

void pg_space_set_archives(const BsSpaceArchive *items, int n, int append, int has_more, const char *err)
{
#ifndef HOST_TEST
    if (!append) g_arc_cnt = 0;
    if (items && n > 0) {
        for (int i = 0; i < n && g_arc_cnt < SPACE_MAX_ARCS; ++i) {
            g_arcs[g_arc_cnt++] = items[i];
        }
    }
    if (g_right_tab == 0) render_archives_list(has_more, err);
#else
    (void)items; (void)n; (void)append; (void)has_more; (void)err;
#endif
}

void pg_space_set_seasons(const BsSpaceSeason *items, int n, const char *err)
{
#ifndef HOST_TEST
    g_seasons_loaded = 1;
    g_season_cnt = (items && n > 0) ? (n < SPACE_MAX_SEASONS ? n : SPACE_MAX_SEASONS) : 0;
    if (g_season_cnt > 0) memcpy(g_seasons, items, (size_t)g_season_cnt * sizeof(BsSpaceSeason));
    if (g_right_tab == 1 && g_season_level == 0) render_seasons_list(err);
#else
    (void)items; (void)n; (void)err;
#endif
}

void pg_space_set_season_archives(const char *season_name, const BsSpaceArchive *items, int n, const char *err)
{
#ifndef HOST_TEST
    snprintf(g_sarc_title, sizeof g_sarc_title, "%s", season_name ? season_name : "");
    g_sarc_cnt = (items && n > 0) ? (n < SPACE_MAX_ARCS ? n : SPACE_MAX_ARCS) : 0;
    if (g_sarc_cnt > 0) memcpy(g_sarcs, items, (size_t)g_sarc_cnt * sizeof(BsSpaceArchive));
    if (g_right_tab == 1 && g_season_level == 1) render_season_archives(err);
#else
    (void)season_name; (void)items; (void)n; (void)err;
#endif
}

#ifndef HOST_TEST
lv_obj_t *page_space_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_sp_root = root;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int pad = m->pad;
    int leftW = (m->W * 30) / 100;
    int rightW = m->W - leftW;

    lv_obj_t *lcard = lv_obj_create(root);
    th_style_panel_flat(lcard, TH_CARD, 6, pad);
    lv_obj_set_pos(lcard, pad, pad);
    lv_obj_set_size(lcard, leftW - pad, m->H - 2 * pad);
    lv_obj_set_style_border_color(lcard, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(lcard, 1, 0);

    int liw = leftW - 3 * pad;
    int lih = m->H - 4 * pad;
    int av_sz = m->barH * 2;

    lv_obj_t *av_box = lv_obj_create(lcard);
    th_style_panel_flat(av_box, TH_BORDER, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_pos(av_box, 0, 0);
    lv_obj_set_size(av_box, av_sz, av_sz);
    lv_obj_set_style_clip_corner(av_box, true, 0);

    g_av_img = lv_image_create(av_box);
    lv_obj_set_pos(g_av_img, 0, 0);
    lv_obj_set_size(g_av_img, av_sz, av_sz);
    lv_obj_add_flag(g_av_img, LV_OBJ_FLAG_HIDDEN);

    g_name_lbl = lv_label_create(lcard);
    lv_label_set_text(g_name_lbl, g_cur_name[0] ? g_cur_name : "UP主空间");
    lv_obj_set_pos(g_name_lbl, av_sz + pad / 2, 2);
    lv_obj_set_width(g_name_lbl, liw - av_sz - pad / 2);
    lv_label_set_long_mode(g_name_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_name_lbl, fb, 0);
    lv_obj_set_style_text_color(g_name_lbl, lv_color_white(), 0);

    g_fans_lbl = lv_label_create(lcard);
    lv_label_set_text(g_fans_lbl, "加载资料中...");
    lv_obj_set_pos(g_fans_lbl, av_sz + pad / 2, m->fontBody + 6);
    lv_obj_set_width(g_fans_lbl, liw - av_sz - pad / 2);
    lv_label_set_long_mode(g_fans_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_fans_lbl, fm, 0);
    lv_obj_set_style_text_color(g_fans_lbl, th_color(TH_INFO), 0);

    int btn_h = m->barH;
    int btn_y = lih - btn_h;
    int sign_y = av_sz + 4;
    int sign_h = btn_y - sign_y - 4;
    g_sign_lbl = lv_label_create(lcard);
    lv_label_set_text(g_sign_lbl, "");
    lv_obj_set_pos(g_sign_lbl, 0, sign_y);
    lv_obj_set_size(g_sign_lbl, liw, sign_h);
    lv_label_set_long_mode(g_sign_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_sign_lbl, fm, 0);
    lv_obj_set_style_text_color(g_sign_lbl, lv_color_hex(0x9BA1B0u), 0);

    int bw = (liw - pad / 2) / 2;
    g_follow_btn = lv_button_create(lcard);
    th_style_btn_compact(g_follow_btn, TH_ACCENT, 4);
    lv_obj_set_pos(g_follow_btn, 0, btn_y);
    lv_obj_set_size(g_follow_btn, bw, btn_h);
    g_follow_lbl = lv_label_create(g_follow_btn);
    lv_label_set_text(g_follow_lbl, "+关注");
    lv_obj_set_style_text_font(g_follow_lbl, fm, 0);
    lv_obj_set_style_text_color(g_follow_lbl, lv_color_white(), 0);
    lv_obj_center(g_follow_lbl);
    lv_obj_add_event_cb(g_follow_btn, follow_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *bk = lv_button_create(lcard);
    th_style_btn_compact(bk, TH_BORDER, 4);
    lv_obj_set_pos(bk, bw + pad / 2, btn_y);
    lv_obj_set_size(bk, bw, btn_h);
    lv_obj_t *bkl = lv_label_create(bk);
    lv_label_set_text(bkl, "返回");
    lv_obj_set_style_text_font(bkl, fm, 0);
    lv_obj_set_style_text_color(bkl, lv_color_white(), 0);
    lv_obj_center(bkl);
    lv_obj_add_event_cb(bk, back_cb, LV_EVENT_CLICKED, NULL);

    /* 右侧面板：投稿 / 合集 */
    lv_obj_t *rpanel = lv_obj_create(root);
    th_style_panel_flat(rpanel, TH_CARD, 6, pad);
    lv_obj_set_pos(rpanel, leftW + pad, pad);
    lv_obj_set_size(rpanel, rightW - 2 * pad, m->H - 2 * pad);
    lv_obj_set_style_border_color(rpanel, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(rpanel, 1, 0);

    int riw = rightW - 4 * pad;
    int rih = m->H - 4 * pad;
    int gap = pad / 2;
    int tbw = (riw - gap * 2) / 3;

    g_tab_arc_btn = lv_button_create(rpanel);
    th_style_btn_compact(g_tab_arc_btn, TH_ACCENT, 4);
    lv_obj_set_pos(g_tab_arc_btn, 0, 0);
    lv_obj_set_size(g_tab_arc_btn, tbw, m->barH);
    lv_obj_t *tal = lv_label_create(g_tab_arc_btn);
    lv_label_set_text(tal, "投稿");
    lv_obj_set_style_text_font(tal, fm, 0);
    lv_obj_set_style_text_color(tal, lv_color_white(), 0);
    lv_obj_center(tal);
    lv_obj_add_event_cb(g_tab_arc_btn, right_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)0);

    g_tab_sea_btn = lv_button_create(rpanel);
    th_style_btn_compact(g_tab_sea_btn, TH_BORDER, 4);
    lv_obj_set_pos(g_tab_sea_btn, tbw + gap, 0);
    lv_obj_set_size(g_tab_sea_btn, tbw, m->barH);
    lv_obj_t *tsl = lv_label_create(g_tab_sea_btn);
    lv_label_set_text(tsl, "合集");
    lv_obj_set_style_text_font(tsl, fm, 0);
    lv_obj_set_style_text_color(tsl, lv_color_white(), 0);
    lv_obj_center(tsl);
    lv_obj_add_event_cb(g_tab_sea_btn, right_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    g_sea_back_btn = lv_button_create(rpanel);
    th_style_btn_compact(g_sea_back_btn, TH_INFO, 4);
    lv_obj_set_pos(g_sea_back_btn, (tbw + gap) * 2, 0);
    lv_obj_set_size(g_sea_back_btn, tbw, m->barH);
    lv_obj_t *sbl = lv_label_create(g_sea_back_btn);
    lv_label_set_text(sbl, "返回合集");
    lv_obj_set_style_text_font(sbl, fm, 0);
    lv_obj_set_style_text_color(sbl, lv_color_white(), 0);
    lv_obj_center(sbl);
    lv_obj_add_event_cb(g_sea_back_btn, sea_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(g_sea_back_btn, LV_OBJ_FLAG_HIDDEN);

    g_list_scroll = lv_obj_create(rpanel);
    th_style_panel_flat(g_list_scroll, TH_BG, 4, 4);
    lv_obj_add_flag(g_list_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_list_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_list_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_list_scroll, 0, m->barH + 4);
    lv_obj_set_size(g_list_scroll, riw, rih - m->barH - 4);
    lv_obj_set_flex_flow(g_list_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_list_scroll, 4, 0);

    return root;
}
#endif

int pg_space_build(void)
{
#ifndef HOST_TEST
    ui_show(PAGE_SPACE);
#endif
    return 0;
}

void pg_space_destroy(void)
{
#ifndef HOST_TEST
    free_sp_avatar();
    g_av_img = NULL;
    g_name_lbl = NULL;
    g_fans_lbl = NULL;
    g_sign_lbl = NULL;
    g_follow_btn = NULL;
    g_follow_lbl = NULL;
    g_tab_arc_btn = NULL;
    g_tab_sea_btn = NULL;
    g_sea_back_btn = NULL;
    g_list_scroll = NULL;
    g_sp_root = NULL;
#endif
}
