#include "ui_lvgl/page_player.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/sprite_preview.h"
#include "ui_lvgl/gesture.h"
#include "ui_lvgl/app_controller.h"
#include "common/clamp.h"

#include <stdio.h>
#include <string.h>

#ifndef HOST_TEST
#include "bridge/action_queue.h"
#include "bridge/lifecycle.h"
#include "player/audio_out.h"
#include "player/demux.h"
#include "player/viewport.h"
#endif

static int64_t g_bar_pos = 0;
static int64_t g_bar_dur = 0;

#ifndef HOST_TEST
#define PP_VIEW_DETAIL 0
#define PP_VIEW_LIST   1
#define PP_VIEW_CMT    2
#define PP_VIEW_MORE   3
#define PP_VIEW_FAV    4

static lv_obj_t *g_player_root = NULL;
static lv_obj_t *g_vslot = NULL;
static lv_obj_t *g_bar = NULL;
static lv_obj_t *g_time_lbl = NULL;
static lv_obj_t *g_title_lbl = NULL;
static lv_obj_t *g_up_btn = NULL;
static lv_obj_t *g_up_lbl = NULL;
static lv_obj_t *g_meta_lbl = NULL;
static lv_obj_t *g_follow_btn = NULL;
static lv_obj_t *g_follow_lbl = NULL;
static lv_obj_t *g_pause_lbl = NULL;
static lv_obj_t *g_spd_lbl = NULL;

static lv_obj_t *g_tab_btns[5]; /* 详情 / 选集 / 评论 / 弹幕 / 更多 */
static lv_obj_t *g_dm_lbl = NULL;

static lv_obj_t *g_like_btn = NULL;
static lv_obj_t *g_like_lbl = NULL;
static lv_obj_t *g_coin_btn = NULL;
static lv_obj_t *g_coin_lbl = NULL;
static lv_obj_t *g_fav_btn = NULL;
static lv_obj_t *g_fav_lbl = NULL;
static lv_obj_t *g_toview_btn = NULL;
static lv_obj_t *g_toview_lbl = NULL;
static lv_obj_t *g_cache_btn = NULL;
static lv_obj_t *g_cache_lbl = NULL;

static lv_obj_t *g_detail_box = NULL;
static lv_obj_t *g_list_box = NULL;
static lv_obj_t *g_list_part_btn = NULL;
static lv_obj_t *g_list_part_lbl = NULL;
static lv_obj_t *g_list_rel_btn = NULL;
static lv_obj_t *g_list_rel_lbl = NULL;
static lv_obj_t *g_list_ai_btn = NULL;
static lv_obj_t *g_list_ai_lbl = NULL;
static lv_obj_t *g_list_scroll = NULL;

static lv_obj_t *g_cmt_box = NULL;
static lv_obj_t *g_cmt_hdr_btn0 = NULL;
static lv_obj_t *g_cmt_hdr_lbl0 = NULL;
static lv_obj_t *g_cmt_hdr_btn1 = NULL;
static lv_obj_t *g_cmt_hdr_lbl1 = NULL;
static lv_obj_t *g_cmt_scroll = NULL;

static lv_obj_t *g_more_box = NULL;
static lv_obj_t *g_dm_opa_lbl = NULL;
static lv_obj_t *g_dm_trk_lbl = NULL;
static lv_obj_t *g_dm_spd_lbl = NULL;
static lv_obj_t *g_dm_fnt_lbl = NULL;
static lv_obj_t *g_loop_lbl = NULL;
static lv_obj_t *g_sub_btn = NULL;
static lv_obj_t *g_sub_lbl = NULL;
static lv_obj_t *g_cache_all_btn = NULL;

static lv_obj_t *g_fav_box = NULL;
static lv_obj_t *g_fav_scroll = NULL;
static lv_obj_t *g_buf_lbl = NULL;

static int g_paused = 0;
static int g_cur_view = PP_VIEW_DETAIL;
static int g_list_mode = 0; /* 0=分P/选集 1=推荐 2=AI/简介 */
static int g_pgc_mode = 0;
static int g_cmt_sub_mode = 0;
static int g_dm_lp_sup = 0;
static int g_like_lp_sup = 0;

static PlayerListEntry g_parts_cache[BS_MAX_PARTS];
static int g_parts_cnt = 0;
static int g_parts_cur = 0;
static PlayerListEntry g_rel_cache[12];
static int g_rel_cnt = 0;

static char        g_aux_desc[512] = { 0 };
static BsAiSummary g_aux_ai;
static char        g_aux_tags[12][48];
static int         g_aux_tag_cnt = 0;

static int64_t g_fav_ids[24];
static int g_fav_states[24];
static int g_fav_n = 0;

static int64_t g_cmt_rpids[64];
static int g_cmt_rpid_cnt = 0;

static lv_point_t g_gest_p0;
static uint32_t g_gest_t0 = 0;
static uint32_t g_gest_aq_t = 0;
static int g_gest_mode = 0; /* 0=none 1=bright 2=vol 3=seek 4=speed 5=podcast */
static int g_gest_suppress_click = 0;
static int g_cur_bright = 80;
static int g_cur_vol = 80;
static int64_t g_seek_base = 0;
static int64_t g_seek_target = 0;

static void switch_view(int v)
{
    g_cur_view = v;
    if (g_detail_box) {
        if (v == PP_VIEW_DETAIL) lv_obj_remove_flag(g_detail_box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_detail_box, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_list_box) {
        if (v == PP_VIEW_LIST) lv_obj_remove_flag(g_list_box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_list_box, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_cmt_box) {
        if (v == PP_VIEW_CMT) lv_obj_remove_flag(g_cmt_box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_cmt_box, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_more_box) {
        if (v == PP_VIEW_MORE) lv_obj_remove_flag(g_more_box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_more_box, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_fav_box) {
        if (v == PP_VIEW_FAV) lv_obj_remove_flag(g_fav_box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_fav_box, LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < 5; ++i) {
        if (!g_tab_btns[i] || i == 3) continue; /* idx 3=弹幕，由开关独立着色 */
        int on = ((i == 0 && (v == PP_VIEW_DETAIL || v == PP_VIEW_FAV)) ||
                  (i == 1 && v == PP_VIEW_LIST) ||
                  (i == 2 && v == PP_VIEW_CMT) ||
                  (i == 4 && v == PP_VIEW_MORE));
        lv_obj_set_style_bg_color(g_tab_btns[i], th_color(on ? TH_ACCENT : TH_BORDER), 0);
    }
}

static void video_gesture_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *ind = lv_indev_active();
    lv_point_t pt = { 0, 0 };
    if (ind) lv_indev_get_point(ind, &pt);

    lv_area_t va = { 0, 0, 0, 0 };
    if (g_vslot) lv_obj_get_coords(g_vslot, &va);
    int vw = (int)(va.x2 - va.x1);
    int vh = (int)(va.y2 - va.y1);
    if (vw <= 0 || vh <= 0) {
        const LayoutMetrics *m = lm_get();
        vw = m->videoW;
        vh = m->videoH;
    }
    int lx = (int)pt.x - (int)va.x1;
    int ly = (int)pt.y - (int)va.y1;
    int64_t dur = g_bar_dur > 0 ? g_bar_dur : 180000LL;

    if (code == LV_EVENT_PRESSED) {
        g_gest_p0 = pt;
        g_gest_t0 = lv_tick_get();
        g_gest_aq_t = 0;
        g_gest_mode = 0;
        g_gest_suppress_click = 0;
        g_seek_base = g_bar_pos;
        g_seek_target = g_bar_pos;
        int sv = ao_system_volume();
        if (sv >= 0) g_cur_vol = sv;
        gs_set_bounds(vw, vh, 400);
        gs_set_start_values(g_cur_bright, g_cur_vol);
        return;
    }

    if (code == LV_EVENT_PRESSING) {
        int dx = (int)pt.x - (int)g_gest_p0.x;
        int dy = (int)pt.y - (int)g_gest_p0.y;
        int adx = dx < 0 ? -dx : dx;
        int ady = dy < 0 ? -dy : dy;
        const LayoutMetrics *m = lm_get();
        int pad = m->pad > 0 ? m->pad : 8;
        uint32_t hold = lv_tick_elaps(g_gest_t0);

        gs_set_hold_ms((g_gest_mode == 0) ? (int)hold : 0);
        int lx0 = (int)g_gest_p0.x - (int)va.x1;
        int ly0 = (int)g_gest_p0.y - (int)va.y1;
        int gx = lx0;
        if (g_gest_mode == 1) {
            gx = vw / 4;
        } else if (g_gest_mode == 2 || g_gest_mode == 3 || (g_gest_mode == 0 && adx >= pad && adx > ady)) {
            gx = (vw * 3) / 4;
        }
        GsResult res;
        gs_handle(gx, ly0, 1, dx, dy, dur, &res);

        if (res.action == GS_BRIGHT && (g_gest_mode == 0 || g_gest_mode == 1)) {
            int changed = (g_gest_mode == 0 || res.value != g_cur_bright);
            g_gest_mode = 1;
            g_gest_suppress_click = 1;
            g_cur_bright = res.value;
            gs_indicator_show(1, res.value);
            if (changed && (g_gest_aq_t == 0u || lv_tick_elaps(g_gest_aq_t) >= 100u)) {
                char pay[48];
                snprintf(pay, sizeof pay, "{\"value\":%d}", res.value);
                aq_push(AQ_SET_BRIGHTNESS, pay);
                g_gest_aq_t = lv_tick_get() ? lv_tick_get() : 1u;
            }
        } else if (res.action == GS_VOLUME && (g_gest_mode == 0 || g_gest_mode == 2)) {
            int changed = (g_gest_mode == 0 || res.value != g_cur_vol);
            g_gest_mode = 2;
            g_gest_suppress_click = 1;
            g_cur_vol = res.value;
            if (changed) ao_set_volume_percent(res.value);
            gs_indicator_show(0, res.value);
            if (changed && (g_gest_aq_t == 0u || lv_tick_elaps(g_gest_aq_t) >= 100u)) {
                char pay[48];
                snprintf(pay, sizeof pay, "{\"value\":%d}", res.value);
                aq_push(AQ_SET_VOLUME, pay);
                g_gest_aq_t = lv_tick_get() ? lv_tick_get() : 1u;
            }
        } else if (res.action == GS_SEEK && (g_gest_mode == 0 || g_gest_mode == 3)) {
            if (g_gest_mode != 3) {
                sp_begin();
                g_gest_mode = 3;
                g_gest_suppress_click = 1;
            }
            int64_t next = g_seek_base + (int64_t)res.delta_ms;
            if (next < 0) next = 0;
            if (next > dur) next = dur;
            g_seek_target = next;
            sp_update(next, dur);
            pg_player_set_progress(next, g_bar_dur);
        } else if (res.action == GS_SPEED && res.value == 200 && g_gest_mode == 0) {
            g_gest_mode = 4;
            g_gest_suppress_click = 1;
            app_ctrl_set_temp_speed(2.0f);
        } else if (res.action == GS_PODCAST && g_gest_mode == 0) {
            g_gest_mode = 5;
            g_gest_suppress_click = 1;
            app_ctrl_enter_podcast();
        }
        return;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        GsResult res;
        gs_handle(lx, ly, 2, 0, 0, dur, &res);
        if (g_gest_mode == 1) {
            char pay[48];
            snprintf(pay, sizeof pay, "{\"value\":%d}", g_cur_bright);
            aq_push(AQ_SET_BRIGHTNESS, pay);
        } else if (g_gest_mode == 2) {
            char pay[48];
            ao_set_volume_percent(g_cur_vol);
            snprintf(pay, sizeof pay, "{\"value\":%d}", g_cur_vol);
            aq_push(AQ_SET_VOLUME, pay);
        } else if (g_gest_mode == 3) {
            sp_end();
            if (pl_is_running()) pl_seek(g_seek_target);
        } else if (g_gest_mode == 4) {
            app_ctrl_set_temp_speed(app_ctrl_speed());
        }
        g_gest_mode = 0;
    }
}

void pg_player_cancel_gesture(void)
{
    if (g_gest_mode == 3) {
        sp_end();
    } else if (g_gest_mode == 4) {
        app_ctrl_set_temp_speed(app_ctrl_speed());
    }
    g_gest_mode = 0;
    g_gest_suppress_click = 1;
}

static void video_click_cb(lv_event_t *e)
{
    static uint32_t s_last_tick = 0;
    (void)e;
    if (g_gest_suppress_click) {
        g_gest_suppress_click = 0;
        return;
    }
    uint32_t now = lv_tick_get();
    if (s_last_tick && lv_tick_elaps(s_last_tick) < 450) {
        s_last_tick = 0;
        ui_show(PAGE_CINEMA);
    } else {
        s_last_tick = now ? now : 1;
    }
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
}

static void speed_btn_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_cycle_speed();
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

static void tab_btn_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx == 0) switch_view(PP_VIEW_DETAIL);
    else if (idx == 1) switch_view(PP_VIEW_LIST);
    else if (idx == 2) switch_view(PP_VIEW_CMT);
    else if (idx == 4) switch_view(PP_VIEW_MORE);
}

static void dm_btn_evt_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_LONG_PRESSED) {
        g_dm_lp_sup = 1;
        switch_view(PP_VIEW_MORE);
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        if (g_dm_lp_sup) { g_dm_lp_sup = 0; return; }
        app_ctrl_toggle_danmaku();
    }
}

static void like_btn_evt_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_LONG_PRESSED) {
        g_like_lp_sup = 1;
        app_ctrl_triple();
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        if (g_like_lp_sup) { g_like_lp_sup = 0; return; }
        app_ctrl_toggle_like();
    }
}

static void coin_btn_cb(lv_event_t *e) { (void)e; app_ctrl_coin(); }
static void fav_btn_cb(lv_event_t *e) { (void)e; app_ctrl_load_fav_folders(); }
static void toview_btn_cb(lv_event_t *e) { (void)e; app_ctrl_toview_add(); }
static void cache_btn_cb(lv_event_t *e) { (void)e; app_ctrl_cache_current(); }
static void podcast_btn_cb(lv_event_t *e) { (void)e; app_ctrl_enter_podcast(); }
static void dm_opa_cb(lv_event_t *e) { (void)e; app_ctrl_cycle_dm_opacity(); }
static void dm_trk_cb(lv_event_t *e) { (void)e; app_ctrl_cycle_dm_tracks(); }
static void dm_spd_cb(lv_event_t *e) { (void)e; app_ctrl_cycle_dm_speed(); }
static void dm_fnt_cb(lv_event_t *e) { (void)e; app_ctrl_cycle_dm_font(); }
static void loop_mode_cb(lv_event_t *e) { (void)e; app_ctrl_cycle_loop_mode(); }
static void fav_back_cb(lv_event_t *e) { (void)e; switch_view(PP_VIEW_DETAIL); }
static void up_btn_cb(lv_event_t *e) { (void)e; if (!g_pgc_mode) app_ctrl_open_current_up(); }
static void follow_btn_cb(lv_event_t *e)
{
    (void)e;
    if (g_pgc_mode) app_ctrl_toggle_pgc_follow();
    else app_ctrl_toggle_follow_up();
}
static void sub_cycle_cb(lv_event_t *e) { (void)e; app_ctrl_cycle_subtitle(); }
static void cache_all_cb(lv_event_t *e) { (void)e; app_ctrl_cache_enqueue_all_parts(); }

static void ai_chapter_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_aux_ai.outline_cnt) return;
    app_ctrl_seek_ms(g_aux_ai.outlines[idx].timestamp_s * 1000LL);
}

static void tag_pill_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_aux_tag_cnt) return;
    app_ctrl_search_tag(g_aux_tags[idx]);
}

static void refresh_list_tabs_geometry(void)
{
    if (!g_list_box || !g_list_part_btn || !g_list_ai_btn) return;
    const LayoutMetrics *m = lm_get();
    int inner_w = lv_obj_get_width(g_list_box);
    int gap = m->pad / 2;
    int sub_h = m->barH - 4;
    if (g_pgc_mode) {
        int sub2_w = (inner_w - gap) / 2;
        if (g_list_rel_btn) lv_obj_add_flag(g_list_rel_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(g_list_part_btn, 0, 0);
        lv_obj_set_size(g_list_part_btn, sub2_w, sub_h);
        lv_obj_set_pos(g_list_ai_btn, sub2_w + gap, 0);
        lv_obj_set_size(g_list_ai_btn, sub2_w, sub_h);
        if (g_list_ai_lbl) lv_label_set_text(g_list_ai_lbl, "简介");
    } else {
        int sub3_w = (inner_w - 2 * gap) / 3;
        if (g_list_rel_btn) {
            lv_obj_remove_flag(g_list_rel_btn, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(g_list_rel_btn, sub3_w + gap, 0);
            lv_obj_set_size(g_list_rel_btn, sub3_w, sub_h);
        }
        lv_obj_set_pos(g_list_part_btn, 0, 0);
        lv_obj_set_size(g_list_part_btn, sub3_w, sub_h);
        lv_obj_set_pos(g_list_ai_btn, (sub3_w + gap) * 2, 0);
        lv_obj_set_size(g_list_ai_btn, inner_w - (sub3_w + gap) * 2, sub_h);
        if (g_list_ai_lbl) lv_label_set_text(g_list_ai_lbl, "AI/简介");
    }
}

static void populate_ai_desc_scroll(void)
{
    if (!g_list_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int row_w = lv_obj_get_width(g_list_scroll) - 10;
    if (row_w < m->navW * 2) row_w = m->navW * 2;

    if (!g_pgc_mode) {
        lv_obj_t *ahdr = lv_label_create(g_list_scroll);
        lv_label_set_text(ahdr, g_aux_ai.available ? "AI 视频总结" : "AI 总结：暂无");
        lv_obj_set_width(ahdr, row_w);
        lv_obj_set_style_text_font(ahdr, fm, 0);
        lv_obj_set_style_text_color(ahdr, th_color(TH_ACCENT), 0);

        if (g_aux_ai.available) {
            if (g_aux_ai.summary[0]) {
                lv_obj_t *sl = lv_label_create(g_list_scroll);
                lv_label_set_text(sl, g_aux_ai.summary);
                lv_obj_set_width(sl, row_w);
                lv_label_set_long_mode(sl, LV_LABEL_LONG_WRAP);
                lv_obj_set_style_text_font(sl, fm, 0);
                lv_obj_set_style_text_color(sl, lv_color_white(), 0);
            }
            for (int i = 0; i < g_aux_ai.outline_cnt; ++i) {
                lv_obj_t *cb = lv_button_create(g_list_scroll);
                th_style_btn_compact(cb, TH_CARD, 4);
                lv_obj_set_size(cb, row_w, m->barH);
                lv_obj_set_style_border_color(cb, th_color(TH_INFO), 0);
                lv_obj_set_style_border_width(cb, 1, 0);
                lv_obj_t *cl = lv_label_create(cb);
                int64_t ts = g_aux_ai.outlines[i].timestamp_s;
                lv_label_set_text_fmt(cl, "[%02d:%02d] %s",
                                      (int)(ts / 60), (int)(ts % 60), g_aux_ai.outlines[i].title);
                lv_obj_set_width(cl, row_w - 8);
                lv_label_set_long_mode(cl, LV_LABEL_LONG_DOT);
                lv_obj_set_style_text_font(cl, fm, 0);
                lv_obj_set_style_text_color(cl, th_color(TH_INFO), 0);
                lv_obj_align(cl, LV_ALIGN_LEFT_MID, 4, 0);
                lv_obj_add_event_cb(cb, ai_chapter_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
            }
        }
    }

    if (g_aux_tag_cnt > 0) {
        lv_obj_t *thdr = lv_label_create(g_list_scroll);
        lv_label_set_text(thdr, "标签（点直搜）");
        lv_obj_set_style_text_font(thdr, fm, 0);
        lv_obj_set_style_text_color(thdr, th_color(TH_INFO), 0);

        lv_obj_t *wrap = lv_obj_create(g_list_scroll);
        th_style_panel_flat(wrap, TH_BG, 0, 0);
        lv_obj_set_width(wrap, row_w);
        lv_obj_set_height(wrap, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_row(wrap, 3, 0);
        lv_obj_set_style_pad_column(wrap, 4, 0);
        for (int i = 0; i < g_aux_tag_cnt; ++i) {
            lv_obj_t *tb = lv_button_create(wrap);
            th_style_btn_compact(tb, TH_CARD, m->barH / 2);
            lv_obj_set_style_border_color(tb, th_color(TH_BORDER), 0);
            lv_obj_set_style_border_width(tb, 1, 0);
            lv_obj_set_style_pad_hor(tb, 6, 0);
            lv_obj_set_style_pad_ver(tb, 2, 0);
            lv_obj_t *tl = lv_label_create(tb);
            lv_label_set_text(tl, g_aux_tags[i]);
            lv_obj_set_style_text_font(tl, fm, 0);
            lv_obj_set_style_text_color(tl, lv_color_white(), 0);
            lv_obj_add_event_cb(tb, tag_pill_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        }
    }

    lv_obj_t *dhdr = lv_label_create(g_list_scroll);
    lv_label_set_text(dhdr, g_pgc_mode ? "作品简介" : "视频简介");
    lv_obj_set_style_text_font(dhdr, fm, 0);
    lv_obj_set_style_text_color(dhdr, th_color(TH_INFO), 0);

    lv_obj_t *dl = lv_label_create(g_list_scroll);
    lv_label_set_text(dl, g_aux_desc[0] ? g_aux_desc : "暂无简介");
    lv_obj_set_width(dl, row_w);
    lv_label_set_long_mode(dl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(dl, fm, 0);
    lv_obj_set_style_text_color(dl, lv_color_hex(0xC8CDD8u), 0);
}

static void populate_list_scroll(void)
{
    if (!g_list_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_list_scroll);
    lv_obj_scroll_to_y(g_list_scroll, 0, LV_ANIM_OFF);

    if (g_list_part_btn) lv_obj_set_style_bg_color(g_list_part_btn, th_color(g_list_mode == 0 ? TH_ACCENT : TH_BORDER), 0);
    if (g_list_rel_btn) lv_obj_set_style_bg_color(g_list_rel_btn, th_color(g_list_mode == 1 ? TH_ACCENT : TH_BORDER), 0);
    if (g_list_ai_btn) lv_obj_set_style_bg_color(g_list_ai_btn, th_color(g_list_mode == 2 ? TH_ACCENT : TH_BORDER), 0);

    if (g_list_mode == 2) {
        populate_ai_desc_scroll();
        return;
    }

    const PlayerListEntry *arr = (g_list_mode == 0) ? g_parts_cache : g_rel_cache;
    int cnt = (g_list_mode == 0) ? g_parts_cnt : g_rel_cnt;
    if (cnt <= 0) {
        lv_obj_t *el = lv_label_create(g_list_scroll);
        lv_label_set_text(el, g_list_mode == 0
                                  ? (g_pgc_mode ? "暂无可播剧集" : "单P视频，可切换「推荐」或「AI/简介」")
                                  : "暂无相关推荐");
        lv_obj_set_style_text_font(el, fm, 0);
        lv_obj_set_style_text_color(el, th_color(TH_INFO), 0);
        return;
    }

    int row_w = lv_obj_get_width(g_list_scroll) - 8;
    if (row_w < m->navW * 2) row_w = m->navW * 2;
    lv_obj_t *active_btn = NULL;
    for (int i = 0; i < cnt; ++i) {
        lv_obj_t *b = lv_button_create(g_list_scroll);
        int active = (g_list_mode == 0 && i == g_parts_cur);
        if (active) active_btn = b;
        th_style_btn_compact(b, active ? TH_ACCENT : TH_CARD, 4);
        lv_obj_set_size(b, row_w, m->barH + 4);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_t *l = lv_label_create(b);
        char line[224];
        if (g_list_mode == 0) {
            snprintf(line, sizeof line, "%s %s", arr[i].sub, arr[i].title);
        } else {
            snprintf(line, sizeof line, "%s · %s", arr[i].title, arr[i].sub);
        }
        lv_label_set_text(l, line);
        lv_obj_set_width(l, row_w - 8);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_set_user_data(b, (void *)(intptr_t)i);
    }
    if (active_btn && g_list_mode == 0 && g_parts_cur > 0) {
        lv_obj_update_layout(g_list_scroll);
        lv_obj_scroll_to_view(active_btn, LV_ANIM_OFF);
    }
}

static void list_item_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (g_list_mode == 0) app_ctrl_select_part(idx);
    else app_ctrl_open_related(idx);
}

static void rebuild_list_scroll(void)
{
    populate_list_scroll();
    if (!g_list_scroll || g_list_mode == 2) return;
    uint32_t cc = lv_obj_get_child_count(g_list_scroll);
    int cnt = (g_list_mode == 0) ? g_parts_cnt : g_rel_cnt;
    if (cnt <= 0) return;
    for (uint32_t i = 0; i < cc && (int)i < cnt; ++i) {
        lv_obj_t *ch = lv_obj_get_child(g_list_scroll, (int32_t)i);
        if (ch) lv_obj_add_event_cb(ch, list_item_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
}

static void list_tab_cb(lv_event_t *e)
{
    g_list_mode = (int)(intptr_t)lv_event_get_user_data(e);
    rebuild_list_scroll();
}

static void cmt_hdr0_cb(lv_event_t *e)
{
    (void)e;
    if (g_cmt_sub_mode) app_ctrl_comments_back_root();
    else app_ctrl_comments_set_sort(1);
}

static void cmt_hdr1_cb(lv_event_t *e)
{
    (void)e;
    if (!g_cmt_sub_mode) app_ctrl_comments_set_sort(0);
}

static void cmt_card_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!g_cmt_sub_mode && idx >= 0 && idx < g_cmt_rpid_cnt && g_cmt_rpids[idx] > 0) {
        app_ctrl_comments_open_sub(g_cmt_rpids[idx]);
    }
}

static void cmt_more_cb(lv_event_t *e)
{
    (void)e;
    app_ctrl_comments_load_more();
}

static void fav_row_click_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_fav_n) return;
    app_ctrl_fav_toggle(g_fav_ids[idx], g_fav_states[idx] ? 0 : 1);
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

void pg_player_set_speed(float speed)
{
#ifndef HOST_TEST
    if (!g_spd_lbl) return;
    int x100 = (int)(speed * 100.0f + 0.5f);
    if (x100 % 10 == 0) {
        lv_label_set_text_fmt(g_spd_lbl, "%d.%dx", x100 / 100, (x100 % 100) / 10);
    } else {
        lv_label_set_text_fmt(g_spd_lbl, "%d.%02dx", x100 / 100, x100 % 100);
    }
#else
    (void)speed;
#endif
}

void pg_player_set_danmaku(int on)
{
#ifndef HOST_TEST
    if (g_dm_lbl) lv_label_set_text(g_dm_lbl, on ? "弹幕" : "无弹");
    if (g_tab_btns[3]) lv_obj_set_style_bg_color(g_tab_btns[3], th_color(on ? TH_INFO : TH_BORDER), 0);
#else
    (void)on;
#endif
}

void pg_player_set_triple_state(int done)
{
    pg_player_set_interact_state(done ? 1 : 0, done ? 2 : 0, done ? 1 : 0, 0);
}

void pg_player_set_interact_state(int like, int coin, int fav, int toview)
{
#ifndef HOST_TEST
    if (g_like_lbl) lv_label_set_text(g_like_lbl, like ? "已赞" : "赞");
    if (g_like_btn) lv_obj_set_style_bg_color(g_like_btn, th_color(like ? TH_ACCENT : TH_BORDER), 0);
    if (g_coin_lbl) lv_label_set_text_fmt(g_coin_lbl, coin > 0 ? "币%d" : "投币", coin);
    if (g_coin_btn) lv_obj_set_style_bg_color(g_coin_btn, th_color(coin > 0 ? TH_ACCENT : TH_BORDER), 0);
    if (g_fav_lbl) lv_label_set_text(g_fav_lbl, fav ? "已藏" : "收藏");
    if (g_fav_btn) lv_obj_set_style_bg_color(g_fav_btn, th_color(fav ? TH_ACCENT : TH_BORDER), 0);
    if (g_toview_lbl) lv_label_set_text(g_toview_lbl, toview ? "已加" : "稍后");
    if (g_toview_btn) lv_obj_set_style_bg_color(g_toview_btn, th_color(toview ? TH_INFO : TH_BORDER), 0);
#else
    (void)like; (void)coin; (void)fav; (void)toview;
#endif
}

void pg_player_set_cache_state(int state)
{
#ifndef HOST_TEST
    if (g_cache_lbl) {
        lv_label_set_text(g_cache_lbl, state == 2 ? "已存" : (state == 1 ? "存中" : "缓存"));
    }
    if (g_cache_btn) {
        int col = (state == 2) ? TH_INFO : ((state == 1) ? TH_ACCENT : TH_BORDER);
        lv_obj_set_style_bg_color(g_cache_btn, th_color(col), 0);
    }
#else
    (void)state;
#endif
}

void pg_player_set_parts(const PlayerListEntry *parts, int n, int cur_idx)
{
#ifndef HOST_TEST
    g_parts_cnt = (parts && n > 0) ? (n < BS_MAX_PARTS ? n : BS_MAX_PARTS) : 0;
    if (g_parts_cnt > 0) memcpy(g_parts_cache, parts, (size_t)g_parts_cnt * sizeof(PlayerListEntry));
    g_parts_cur = (cur_idx >= 0 && cur_idx < g_parts_cnt) ? cur_idx : 0;
    if (g_list_part_lbl) lv_label_set_text_fmt(g_list_part_lbl, g_pgc_mode ? "选集(%d)" : "分P(%d)", g_parts_cnt);
    if (g_cache_all_btn) {
        if (!g_pgc_mode && g_parts_cnt > 1) lv_obj_remove_flag(g_cache_all_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_cache_all_btn, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_pgc_mode || g_parts_cnt > 1) g_list_mode = 0;
    else if (g_rel_cnt > 0 && g_list_mode == 0) g_list_mode = 1;
    rebuild_list_scroll();
#else
    (void)parts; (void)n; (void)cur_idx;
#endif
}

void pg_player_set_follow_state(int followed, int is_pgc)
{
#ifndef HOST_TEST
    if (g_follow_lbl) {
        if (is_pgc) lv_label_set_text(g_follow_lbl, followed ? "已追" : "+追番");
        else lv_label_set_text(g_follow_lbl, followed ? "已关" : "+关注");
    }
    if (g_follow_btn) {
        lv_obj_set_style_bg_color(g_follow_btn, th_color(followed ? TH_BORDER : TH_ACCENT), 0);
    }
#else
    (void)followed; (void)is_pgc;
#endif
}

void pg_player_set_pgc_mode(int is_pgc, int followed, const char *badge_info)
{
#ifndef HOST_TEST
    g_pgc_mode = is_pgc ? 1 : 0;
    refresh_list_tabs_geometry();
    pg_player_set_follow_state(followed, g_pgc_mode);
    if (g_coin_btn) {
        if (g_pgc_mode) lv_obj_add_flag(g_coin_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_coin_btn, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_toview_btn) {
        if (g_pgc_mode) lv_obj_add_flag(g_toview_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_toview_btn, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_cache_all_btn && g_pgc_mode) lv_obj_add_flag(g_cache_all_btn, LV_OBJ_FLAG_HIDDEN);
    if (g_up_lbl && g_pgc_mode) {
        lv_label_set_text(g_up_lbl, (badge_info && badge_info[0]) ? badge_info : "番剧/影视");
    }
    if (g_list_part_lbl) lv_label_set_text_fmt(g_list_part_lbl, g_pgc_mode ? "选集(%d)" : "分P(%d)", g_parts_cnt);
    rebuild_list_scroll();
#else
    (void)is_pgc; (void)followed; (void)badge_info;
#endif
}

void pg_player_set_aux_info(const char *desc, const BsAiSummary *ai,
                            const char tags[][48], int tag_cnt)
{
#ifndef HOST_TEST
    snprintf(g_aux_desc, sizeof g_aux_desc, "%s", (desc && desc[0]) ? desc : "");
    if (ai) g_aux_ai = *ai;
    else memset(&g_aux_ai, 0, sizeof g_aux_ai);
    g_aux_tag_cnt = (tags && tag_cnt > 0) ? (tag_cnt < 12 ? tag_cnt : 12) : 0;
    for (int i = 0; i < g_aux_tag_cnt; ++i) {
        snprintf(g_aux_tags[i], sizeof g_aux_tags[i], "%s", tags[i]);
    }
    if (g_list_mode == 2) rebuild_list_scroll();
#else
    (void)desc; (void)ai; (void)tags; (void)tag_cnt;
#endif
}

void pg_player_set_subtitle_label(const char *label, int available)
{
#ifndef HOST_TEST
    if (g_sub_lbl) lv_label_set_text(g_sub_lbl, (label && label[0]) ? label : "字幕 关");
    if (g_sub_btn) lv_obj_set_style_bg_color(g_sub_btn, th_color(available ? TH_INFO : TH_BORDER), 0);
#else
    (void)label; (void)available;
#endif
}

void pg_player_set_related(const PlayerListEntry *items, int n)
{
#ifndef HOST_TEST
    g_rel_cnt = (items && n > 0) ? (n < 12 ? n : 12) : 0;
    if (g_rel_cnt > 0) memcpy(g_rel_cache, items, (size_t)g_rel_cnt * sizeof(PlayerListEntry));
    if (g_list_rel_lbl) lv_label_set_text_fmt(g_list_rel_lbl, "推荐(%d)", g_rel_cnt);
    if (g_parts_cnt <= 1 && g_rel_cnt > 0) g_list_mode = 1;
    rebuild_list_scroll();
#else
    (void)items; (void)n;
#endif
}

void pg_player_set_fav_folders(const char * const *titles, const int64_t *ids,
                               const int *counts, const int *states, int n)
{
#ifndef HOST_TEST
    if (!g_fav_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_fav_scroll);
    lv_obj_scroll_to_y(g_fav_scroll, 0, LV_ANIM_OFF);
    g_fav_n = (titles && ids && n > 0) ? (n < 24 ? n : 24) : 0;
    if (g_fav_n == 0) {
        lv_obj_t *el = lv_label_create(g_fav_scroll);
        lv_label_set_text(el, "暂无收藏夹（或未登录）");
        lv_obj_set_style_text_font(el, fm, 0);
        lv_obj_set_style_text_color(el, th_color(TH_INFO), 0);
        return;
    }
    int row_w = lv_obj_get_width(g_fav_scroll) - 8;
    if (row_w < m->navW * 2) row_w = m->navW * 2;
    for (int i = 0; i < g_fav_n; ++i) {
        g_fav_ids[i] = ids[i];
        g_fav_states[i] = states ? (states[i] ? 1 : 0) : 0;
        lv_obj_t *b = lv_button_create(g_fav_scroll);
        th_style_btn_compact(b, g_fav_states[i] ? TH_ACCENT : TH_CARD, 4);
        lv_obj_set_size(b, row_w, m->barH + 2);
        lv_obj_set_style_border_color(b, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_t *l = lv_label_create(b);
        char line[128];
        snprintf(line, sizeof line, "%s %s (%d)",
                 g_fav_states[i] ? "[已藏]" : "[+]",
                 (titles[i] && titles[i][0]) ? titles[i] : "默认收藏夹",
                 counts ? counts[i] : 0);
        lv_label_set_text(l, line);
        lv_obj_set_width(l, row_w - 8);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_add_event_cb(b, fav_row_click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
#else
    (void)titles; (void)ids; (void)counts; (void)states; (void)n;
#endif
}

void pg_player_set_dm_settings(int opacity_pct, int max_tracks, int speed_pct, int font_delta, int loop_mode)
{
#ifndef HOST_TEST
    if (g_dm_opa_lbl) lv_label_set_text_fmt(g_dm_opa_lbl, "透明 %d%%", opacity_pct);
    if (g_dm_trk_lbl) lv_label_set_text_fmt(g_dm_trk_lbl, "行数 %d行", max_tracks);
    if (g_dm_spd_lbl) {
        const char *st = speed_pct < 90 ? "慢" : (speed_pct > 115 ? "快" : "标准");
        lv_label_set_text_fmt(g_dm_spd_lbl, "速度 %s", st);
    }
    if (g_dm_fnt_lbl) {
        const char *ft = font_delta < 0 ? "小" : (font_delta > 0 ? "大" : "标准");
        lv_label_set_text_fmt(g_dm_fnt_lbl, "字号 %s", ft);
    }
    if (g_loop_lbl) {
        const char *lm = loop_mode == 1 ? "单曲" : (loop_mode == 2 ? "停止" : "顺序");
        lv_label_set_text_fmt(g_loop_lbl, "连播 %s", lm);
    }
#else
    (void)opacity_pct; (void)max_tracks; (void)speed_pct; (void)font_delta; (void)loop_mode;
#endif
}

void pg_player_open_fav_picker(void)
{
#ifndef HOST_TEST
    switch_view(PP_VIEW_FAV);
    if (g_fav_scroll) {
        const LayoutMetrics *m = lm_get();
        const lv_font_t *fm = fa_get(m->fontMeta);
        lv_obj_clean(g_fav_scroll);
        lv_obj_t *l = lv_label_create(g_fav_scroll);
        lv_label_set_text(l, "正在读取收藏夹列表...");
        lv_obj_set_style_text_font(l, fm, 0);
        lv_obj_set_style_text_color(l, th_color(TH_INFO), 0);
    }
#endif
}

void pg_player_close_fav_picker(void)
{
#ifndef HOST_TEST
    switch_view(PP_VIEW_DETAIL);
#endif
}

void pg_player_set_comments_ex(const PlayerComment *items, int n, int sort_hot,
                               int has_more, int is_sub_mode, int sub_total)
{
#ifndef HOST_TEST
    if (!g_cmt_scroll) return;
    g_cmt_sub_mode = is_sub_mode ? 1 : 0;
    if (g_cmt_hdr_btn0 && g_cmt_hdr_lbl0 && g_cmt_hdr_btn1 && g_cmt_hdr_lbl1) {
        if (g_cmt_sub_mode) {
            lv_label_set_text(g_cmt_hdr_lbl0, "返回评论");
            lv_obj_set_style_bg_color(g_cmt_hdr_btn0, th_color(TH_ACCENT), 0);
            lv_label_set_text_fmt(g_cmt_hdr_lbl1, "楼中楼(%d)", sub_total);
            lv_obj_set_style_bg_color(g_cmt_hdr_btn1, th_color(TH_CARD), 0);
        } else {
            lv_label_set_text(g_cmt_hdr_lbl0, "最热");
            lv_label_set_text(g_cmt_hdr_lbl1, "最新");
            lv_obj_set_style_bg_color(g_cmt_hdr_btn0, th_color(sort_hot ? TH_ACCENT : TH_BORDER), 0);
            lv_obj_set_style_bg_color(g_cmt_hdr_btn1, th_color(sort_hot ? TH_BORDER : TH_ACCENT), 0);
        }
    }

    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_cmt_scroll);
    lv_obj_scroll_to_y(g_cmt_scroll, 0, LV_ANIM_OFF);
    if (!items || n <= 0) {
        lv_obj_t *empty = lv_label_create(g_cmt_scroll);
        lv_label_set_text(empty, g_cmt_sub_mode ? "暂无楼中楼回复" : "暂无评论");
        lv_obj_set_style_text_font(empty, fm, 0);
        lv_obj_set_style_text_color(empty, th_color(TH_INFO), 0);
        return;
    }
    int card_w = lv_obj_get_width(g_cmt_scroll) - 10;
    if (card_w < 80) card_w = 80;
    g_cmt_rpid_cnt = 0;
    for (int i = 0; i < n; ++i) {
        if (i < 64) {
            g_cmt_rpids[i] = items[i].rpid;
            g_cmt_rpid_cnt = i + 1;
        }
        lv_obj_t *card = lv_obj_create(g_cmt_scroll);
        th_style_panel_flat(card, TH_CARD, 4, 4);
        lv_obj_set_width(card, card_w);
        lv_obj_set_height(card, LV_SIZE_CONTENT);
        lv_obj_set_style_border_color(card, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(card, 2, 0);

        char hdr[96];
        if (!g_cmt_sub_mode && items[i].rcount > 0) {
            snprintf(hdr, sizeof hdr, "%s  赞%d  [回复%d]",
                     items[i].user[0] ? items[i].user : "用户", items[i].like, items[i].rcount);
        } else {
            snprintf(hdr, sizeof hdr, "%s  赞%d",
                     items[i].user[0] ? items[i].user : "用户", items[i].like);
        }
        lv_obj_t *ul = lv_label_create(card);
        lv_label_set_text(ul, hdr);
        lv_obj_set_width(ul, card_w - 8);
        lv_label_set_long_mode(ul, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(ul, fm, 0);
        lv_obj_set_style_text_color(ul, th_color(TH_INFO), 0);

        lv_obj_t *tl = lv_label_create(card);
        lv_label_set_text(tl, items[i].text);
        lv_obj_set_width(tl, card_w - 8);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(tl, fm, 0);
        lv_obj_set_style_text_color(tl, lv_color_white(), 0);

        if (!g_cmt_sub_mode && items[i].rpid > 0 && items[i].rcount > 0 && i < 64) {
            lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(card, cmt_card_click_cb, LV_EVENT_SHORT_CLICKED,
                                (void *)(intptr_t)i);
        }
    }
    if (has_more) {
        lv_obj_t *mb = lv_button_create(g_cmt_scroll);
        th_style_btn_compact(mb, TH_BORDER, 4);
        lv_obj_set_size(mb, card_w, m->barH);
        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text(ml, "加载更多评论");
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, lv_color_white(), 0);
        lv_obj_center(ml);
        lv_obj_add_event_cb(mb, cmt_more_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
#else
    (void)items; (void)n; (void)sort_hot; (void)has_more; (void)is_sub_mode; (void)sub_total;
#endif
}

void pg_player_set_comments(const PlayerComment *items, int n)
{
    pg_player_set_comments_ex(items, n, 1, 0, 0, 0);
}

void pg_player_set_meta(const char *title, const char *up, const char *status)
{
#ifndef HOST_TEST
    if (g_title_lbl && title) {
        lv_label_set_text(g_title_lbl, title);
    }
    if (g_up_lbl && up && up[0]) {
        lv_label_set_text(g_up_lbl, up);
    }
    if (g_meta_lbl) {
        lv_label_set_text(g_meta_lbl, (status && status[0]) ? status : "就绪");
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
    int lp = (ls_current() == LS_PAUSED) ? 1 : 0;
    if (lp != g_paused) {
        g_paused = lp;
        if (g_pause_lbl) lv_label_set_text(g_pause_lbl, g_paused ? "继续" : "暂停");
    }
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
static lv_obj_t *make_compact_btn(lv_obj_t *parent, int x, int y, int w, int h,
                                  int theme_col, const char *txt, const lv_font_t *font,
                                  lv_obj_t **lbl_out)
{
    lv_obj_t *b = lv_button_create(parent);
    th_style_btn_compact(b, theme_col, 4);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_center(l);
    if (lbl_out) *lbl_out = l;
    return b;
}

lv_obj_t *page_player_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_player_root = root;
    g_paused = (ls_current() == LS_PAUSED) ? 1 : 0;
    g_cur_view = PP_VIEW_DETAIL;
    g_list_mode = 0;
    g_pgc_mode = 0;
    g_cmt_sub_mode = 0;
    g_aux_desc[0] = '\0';
    memset(&g_aux_ai, 0, sizeof g_aux_ai);
    g_aux_tag_cnt = 0;
    g_dm_lp_sup = 0;
    g_like_lp_sup = 0;
    g_gest_mode = 0;
    g_gest_suppress_click = 0;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int vx = 0, vy = 0, vw = 0, vh = 0;
    lm_video_rect(0, &vx, &vy, &vw, &vh);
    pl_set_viewport(vw, vh, 0);

    lv_obj_t *vslot = lv_obj_create(root);
    g_vslot = vslot;
    th_style_panel_flat(vslot, TH_BG, 0, 0);
    lv_obj_set_pos(vslot, vx, vy);
    lv_obj_set_size(vslot, vw, vh);
    lv_obj_add_flag(vslot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(vslot, video_gesture_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(vslot, video_gesture_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(vslot, video_gesture_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(vslot, video_gesture_cb, LV_EVENT_PRESS_LOST, NULL);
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
    int btn4_w = (inner_w - 3 * gap) / 4;
    const char *k_row1[4] = { g_paused ? "继续" : "暂停", "1.0x", "全屏", "返回" };
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *tl = NULL;
        lv_obj_t *tb = make_compact_btn(panel, i * (btn4_w + gap), 0, btn4_w, m->barH,
                                        i == 0 ? TH_ACCENT : TH_BORDER, k_row1[i], fm, &tl);
        if (i == 0) {
            g_pause_lbl = tl;
            lv_obj_add_event_cb(tb, pause_btn_cb, LV_EVENT_CLICKED, NULL);
        } else if (i == 1) {
            g_spd_lbl = tl;
            lv_obj_add_event_cb(tb, speed_btn_cb, LV_EVENT_CLICKED, NULL);
        } else if (i == 2) {
            lv_obj_add_event_cb(tb, cinema_btn_cb, LV_EVENT_CLICKED, NULL);
        } else {
            lv_obj_add_event_cb(tb, back_btn_cb, LV_EVENT_CLICKED, NULL);
        }
    }

    int row2_y = m->barH + gap;
    int btn5_w = (inner_w - 4 * gap) / 5;
    const char *k_row2[5] = { "详情", "选集", "评论", "弹幕", "更多" };
    for (int i = 0; i < 5; ++i) {
        lv_obj_t *tl = NULL;
        lv_obj_t *tb = make_compact_btn(panel, i * (btn5_w + gap), row2_y, btn5_w, m->barH,
                                        i == 0 ? TH_ACCENT : TH_BORDER, k_row2[i], fm, &tl);
        g_tab_btns[i] = tb;
        if (i == 3) {
            g_dm_lbl = tl;
            lv_obj_add_event_cb(tb, dm_btn_evt_cb, LV_EVENT_SHORT_CLICKED, NULL);
            lv_obj_add_event_cb(tb, dm_btn_evt_cb, LV_EVENT_LONG_PRESSED, NULL);
        } else {
            lv_obj_add_event_cb(tb, tab_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
    }

    int content_y = row2_y + m->barH + gap;
    int content_h = inner_h - content_y;

    /* 视图 0：详情 + 5键轻互动条（赞长按=三连）+ 进度条 */
    g_detail_box = lv_obj_create(panel);
    th_style_panel_flat(g_detail_box, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_detail_box, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_detail_box, 0, content_y);
    lv_obj_set_size(g_detail_box, inner_w, content_h);

    int title_h = m->fontBody * 2 + 4;
    g_title_lbl = lv_label_create(g_detail_box);
    lv_obj_set_pos(g_title_lbl, 0, 0);
    lv_obj_set_size(g_title_lbl, inner_w, title_h);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(g_title_lbl, "哔哩哔哩播放器");
    lv_obj_set_style_text_font(g_title_lbl, fb, 0);
    lv_obj_set_style_text_line_space(g_title_lbl, 1, 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_white(), 0);

    int meta_y = title_h + 1;
    int meta_h = m->barH - 4;
    if (meta_h < m->fontMeta + 4) meta_h = m->fontMeta + 4;
    int up_w = (inner_w * 36) / 100;
    int flw_w = m->navW + 8;
    int st_x = up_w + gap;
    int st_w = inner_w - up_w - flw_w - gap * 2;

    g_up_btn = make_compact_btn(g_detail_box, 0, meta_y, up_w, meta_h, TH_BG, "UP主", fm, &g_up_lbl);
    lv_obj_set_width(g_up_lbl, up_w - 8);
    lv_label_set_long_mode(g_up_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(g_up_lbl, th_color(TH_INFO), 0);
    lv_obj_add_event_cb(g_up_btn, up_btn_cb, LV_EVENT_CLICKED, NULL);

    g_meta_lbl = lv_label_create(g_detail_box);
    lv_obj_set_pos(g_meta_lbl, st_x, meta_y + 2);
    lv_obj_set_size(g_meta_lbl, st_w, meta_h - 2);
    lv_label_set_long_mode(g_meta_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(g_meta_lbl, "就绪");
    lv_obj_set_style_text_font(g_meta_lbl, fm, 0);
    lv_obj_set_style_text_color(g_meta_lbl, lv_color_hex(0x9BA1B0u), 0);

    g_follow_btn = make_compact_btn(g_detail_box, inner_w - flw_w, meta_y, flw_w, meta_h,
                                    TH_ACCENT, "+关注", fm, &g_follow_lbl);
    lv_obj_add_event_cb(g_follow_btn, follow_btn_cb, LV_EVENT_CLICKED, NULL);

    int ibtn_y = meta_y + meta_h + 2;
    int ibtn_h = m->barH - 4;
    if (ibtn_h < m->fontMeta + 6) ibtn_h = m->fontMeta + 6;
    const char *k_act[5] = { "赞", "投币", "收藏", "稍后", "缓存" };
    for (int i = 0; i < 5; ++i) {
        lv_obj_t *lbl = NULL;
        lv_obj_t *b = make_compact_btn(g_detail_box, i * (btn5_w + gap), ibtn_y, btn5_w, ibtn_h,
                                       TH_BORDER, k_act[i], fm, &lbl);
        if (i == 0) {
            g_like_btn = b; g_like_lbl = lbl;
            lv_obj_add_event_cb(b, like_btn_evt_cb, LV_EVENT_SHORT_CLICKED, NULL);
            lv_obj_add_event_cb(b, like_btn_evt_cb, LV_EVENT_LONG_PRESSED, NULL);
        } else if (i == 1) {
            g_coin_btn = b; g_coin_lbl = lbl;
            lv_obj_add_event_cb(b, coin_btn_cb, LV_EVENT_CLICKED, NULL);
        } else if (i == 2) {
            g_fav_btn = b; g_fav_lbl = lbl;
            lv_obj_add_event_cb(b, fav_btn_cb, LV_EVENT_CLICKED, NULL);
        } else if (i == 3) {
            g_toview_btn = b; g_toview_lbl = lbl;
            lv_obj_add_event_cb(b, toview_btn_cb, LV_EVENT_CLICKED, NULL);
        } else {
            g_cache_btn = b; g_cache_lbl = lbl;
            lv_obj_add_event_cb(b, cache_btn_cb, LV_EVENT_CLICKED, NULL);
        }
    }

    int bar_h = m->barH / 2 > 8 ? m->barH / 2 : 8;
    int bar_y = content_h - bar_h;
    int time_y = bar_y - m->fontMeta - 2;

    g_time_lbl = lv_label_create(g_detail_box);
    lv_obj_set_pos(g_time_lbl, 0, time_y);
    lv_label_set_text(g_time_lbl, "00:00 / 00:00");
    lv_obj_set_style_text_font(g_time_lbl, fm, 0);
    lv_obj_set_style_text_color(g_time_lbl, lv_color_white(), 0);

    g_bar = lv_bar_create(g_detail_box);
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

    /* 视图 1：选集 / 相关推荐 / AI与简介 */
    g_list_box = lv_obj_create(panel);
    th_style_panel_flat(g_list_box, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_list_box, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_list_box, 0, content_y);
    lv_obj_set_size(g_list_box, inner_w, content_h);
    lv_obj_add_flag(g_list_box, LV_OBJ_FLAG_HIDDEN);

    int sub_h = m->barH - 4;
    int sub2_w = (inner_w - gap) / 2;
    g_list_part_btn = make_compact_btn(g_list_box, 0, 0, 80, sub_h, TH_ACCENT, "分P(0)", fm, &g_list_part_lbl);
    g_list_rel_btn = make_compact_btn(g_list_box, 84, 0, 80, sub_h, TH_BORDER, "推荐(0)", fm, &g_list_rel_lbl);
    g_list_ai_btn = make_compact_btn(g_list_box, 168, 0, 80, sub_h, TH_BORDER, "AI/简介", fm, &g_list_ai_lbl);
    lv_obj_add_event_cb(g_list_part_btn, list_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)0);
    lv_obj_add_event_cb(g_list_rel_btn, list_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    lv_obj_add_event_cb(g_list_ai_btn, list_tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)2);
    refresh_list_tabs_geometry();

    g_list_scroll = lv_obj_create(g_list_box);
    th_style_panel_flat(g_list_scroll, TH_BG, 4, 4);
    lv_obj_add_flag(g_list_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_list_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_list_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_list_scroll, 0, sub_h + gap);
    lv_obj_set_size(g_list_scroll, inner_w, content_h - sub_h - gap);
    lv_obj_set_flex_flow(g_list_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_list_scroll, 4, 0);

    /* 视图 2：评论只读（排序 + 分页 + 楼中楼） */
    g_cmt_box = lv_obj_create(panel);
    th_style_panel_flat(g_cmt_box, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_cmt_box, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_cmt_box, 0, content_y);
    lv_obj_set_size(g_cmt_box, inner_w, content_h);
    lv_obj_add_flag(g_cmt_box, LV_OBJ_FLAG_HIDDEN);

    g_cmt_hdr_btn0 = make_compact_btn(g_cmt_box, 0, 0, sub2_w, sub_h, TH_ACCENT, "最热", fm, &g_cmt_hdr_lbl0);
    g_cmt_hdr_btn1 = make_compact_btn(g_cmt_box, sub2_w + gap, 0, sub2_w, sub_h, TH_BORDER, "最新", fm, &g_cmt_hdr_lbl1);
    lv_obj_add_event_cb(g_cmt_hdr_btn0, cmt_hdr0_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(g_cmt_hdr_btn1, cmt_hdr1_cb, LV_EVENT_CLICKED, NULL);

    g_cmt_scroll = lv_obj_create(g_cmt_box);
    th_style_panel_flat(g_cmt_scroll, TH_BG, 4, 4);
    lv_obj_add_flag(g_cmt_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_cmt_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_cmt_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_cmt_scroll, 0, sub_h + gap);
    lv_obj_set_size(g_cmt_scroll, inner_w, content_h - sub_h - gap);
    lv_obj_set_flex_flow(g_cmt_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_cmt_scroll, 4, 0);

    lv_obj_t *wait_cmt = lv_label_create(g_cmt_scroll);
    lv_label_set_text(wait_cmt, "正在加载评论...");
    lv_obj_set_style_text_font(wait_cmt, fm, 0);
    lv_obj_set_style_text_color(wait_cmt, th_color(TH_INFO), 0);

    /* 视图 3：更多（弹幕显示设置 + 连播 + 听视频 + 字幕 + 全P缓存） */
    g_more_box = lv_obj_create(panel);
    th_style_panel_flat(g_more_box, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_more_box, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_more_box, 0, content_y);
    lv_obj_set_size(g_more_box, inner_w, content_h);
    lv_obj_add_flag(g_more_box, LV_OBJ_FLAG_HIDDEN);

    int mgap = 3;
    int mrow_h = (content_h - 3 * mgap) / 4;
    lv_obj_t *mb0 = make_compact_btn(g_more_box, 0, 0, sub2_w, mrow_h, TH_BORDER, "透明 85%", fm, &g_dm_opa_lbl);
    lv_obj_t *mb1 = make_compact_btn(g_more_box, sub2_w + gap, 0, sub2_w, mrow_h, TH_BORDER, "行数 4行", fm, &g_dm_trk_lbl);
    lv_obj_t *mb2 = make_compact_btn(g_more_box, 0, mrow_h + mgap, sub2_w, mrow_h, TH_BORDER, "速度 标准", fm, &g_dm_spd_lbl);
    lv_obj_t *mb3 = make_compact_btn(g_more_box, sub2_w + gap, mrow_h + mgap, sub2_w, mrow_h, TH_BORDER, "字号 标准", fm, &g_dm_fnt_lbl);
    lv_obj_t *mb4 = make_compact_btn(g_more_box, 0, (mrow_h + mgap) * 2, sub2_w, mrow_h, TH_BORDER, "连播 顺序", fm, &g_loop_lbl);
    lv_obj_t *mb5 = make_compact_btn(g_more_box, sub2_w + gap, (mrow_h + mgap) * 2, sub2_w, mrow_h, TH_INFO, "听视频", fm, NULL);
    g_sub_btn = make_compact_btn(g_more_box, 0, (mrow_h + mgap) * 3, sub2_w, mrow_h, TH_BORDER, "无字幕", fm, &g_sub_lbl);
    g_cache_all_btn = make_compact_btn(g_more_box, sub2_w + gap, (mrow_h + mgap) * 3, sub2_w, mrow_h, TH_ACCENT, "全P缓存", fm, NULL);
    lv_obj_add_flag(g_cache_all_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(mb0, dm_opa_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(mb1, dm_trk_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(mb2, dm_spd_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(mb3, dm_fnt_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(mb4, loop_mode_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(mb5, podcast_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(g_sub_btn, sub_cycle_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(g_cache_all_btn, cache_all_cb, LV_EVENT_CLICKED, NULL);

    /* 视图 4：收藏夹选择器（移入/移出） */
    g_fav_box = lv_obj_create(panel);
    th_style_panel_flat(g_fav_box, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_fav_box, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_fav_box, 0, content_y);
    lv_obj_set_size(g_fav_box, inner_w, content_h);
    lv_obj_add_flag(g_fav_box, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *ftit = lv_label_create(g_fav_box);
    lv_label_set_text(ftit, "点击移入或移出收藏夹");
    lv_obj_set_pos(ftit, 0, (sub_h - m->fontMeta) / 2);
    lv_obj_set_style_text_font(ftit, fm, 0);
    lv_obj_set_style_text_color(ftit, th_color(TH_INFO), 0);

    lv_obj_t *fbk = make_compact_btn(g_fav_box, inner_w - m->navW - m->pad, 0, m->navW + m->pad, sub_h,
                                     TH_ACCENT, "返回", fm, NULL);
    lv_obj_add_event_cb(fbk, fav_back_cb, LV_EVENT_CLICKED, NULL);

    g_fav_scroll = lv_obj_create(g_fav_box);
    th_style_panel_flat(g_fav_scroll, TH_BG, 4, 4);
    lv_obj_add_flag(g_fav_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_fav_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_fav_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_fav_scroll, 0, sub_h + gap);
    lv_obj_set_size(g_fav_scroll, inner_w, content_h - sub_h - gap);
    lv_obj_set_flex_flow(g_fav_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_fav_scroll, 4, 0);

    pg_player_set_speed(app_ctrl_speed());
    pg_player_set_danmaku(app_ctrl_danmaku_on());
    pg_player_set_interact_state(0, 0, 0, 0);
    pg_player_set_cache_state(app_ctrl_is_cached());

    sp_set_centered(0);
    sp_attach(root);
    gs_indicator_draw(root);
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
    sp_detach();
    gs_indicator_detach();
    g_paused = 0;
    g_cur_view = PP_VIEW_DETAIL;
    g_list_mode = 0;
    g_cmt_sub_mode = 0;
    g_dm_lp_sup = 0;
    g_like_lp_sup = 0;
    g_gest_mode = 0;
    g_gest_suppress_click = 0;
    g_vslot = NULL;
    g_pause_lbl = NULL;
    g_spd_lbl = NULL;
    for (int i = 0; i < 5; ++i) g_tab_btns[i] = NULL;
    g_dm_lbl = NULL;
    g_like_btn = NULL; g_like_lbl = NULL;
    g_coin_btn = NULL; g_coin_lbl = NULL;
    g_fav_btn = NULL; g_fav_lbl = NULL;
    g_toview_btn = NULL; g_toview_lbl = NULL;
    g_cache_btn = NULL; g_cache_lbl = NULL;
    g_detail_box = NULL;
    g_list_box = NULL;
    g_list_part_btn = NULL; g_list_part_lbl = NULL;
    g_list_rel_btn = NULL; g_list_rel_lbl = NULL;
    g_list_ai_btn = NULL; g_list_ai_lbl = NULL;
    g_list_scroll = NULL;
    g_cmt_box = NULL;
    g_cmt_hdr_btn0 = NULL; g_cmt_hdr_lbl0 = NULL;
    g_cmt_hdr_btn1 = NULL; g_cmt_hdr_lbl1 = NULL;
    g_cmt_scroll = NULL;
    g_more_box = NULL;
    g_dm_opa_lbl = NULL; g_dm_trk_lbl = NULL; g_dm_spd_lbl = NULL; g_dm_fnt_lbl = NULL; g_loop_lbl = NULL;
    g_sub_btn = NULL; g_sub_lbl = NULL; g_cache_all_btn = NULL;
    g_fav_box = NULL; g_fav_scroll = NULL;
    g_buf_lbl = NULL;
    g_title_lbl = NULL;
    g_up_btn = NULL; g_up_lbl = NULL;
    g_meta_lbl = NULL;
    g_follow_btn = NULL; g_follow_lbl = NULL;
    g_bar = NULL;
    g_time_lbl = NULL;
    g_player_root = NULL;
#endif
}
