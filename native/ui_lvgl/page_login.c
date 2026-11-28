#include "ui_lvgl/page_login.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"
#include "ui_lvgl/sprite_preview.h"
#include "bili_sdk/image_url.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/http.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LOGIN_MAX_CACHE 16

static lv_obj_t *g_login_root = NULL;
static lv_obj_t *g_qr_box = NULL;
static lv_obj_t *g_qr = NULL;
static lv_obj_t *g_avatar_img = NULL;
static lv_obj_t *g_badge_lbl = NULL;

static lv_obj_t *g_info_view = NULL;
static lv_obj_t *g_title_lbl = NULL;
static lv_obj_t *g_vip_lbl = NULL;
static lv_obj_t *g_status_lbl = NULL;
static lv_obj_t *g_tip_lbl = NULL;
static lv_obj_t *g_btn_lbl = NULL;

static lv_obj_t *g_cache_view = NULL;
static lv_obj_t *g_cache_hdr = NULL;
static lv_obj_t *g_cache_list = NULL;
static CacheTaskInfo g_cache_items[LOGIN_MAX_CACHE];
static int g_cache_cnt = 0;

static lv_image_dsc_t g_avatar_dsc;
static uint8_t *g_avatar_px = NULL;

static pthread_mutex_t g_qr_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_qr_th;
static int g_qr_th_running = 0;
static int g_qr_quit = 0;
static int g_qr_dirty = 0;
static int g_qr_url_dirty = 0;
static int g_qr_done = 0;
static char g_qr_url[512] = { 0 };
static char g_qr_status[128] = { 0 };

static pthread_t g_prof_th;
static int g_prof_th_running = 0;
static int g_prof_quit = 0;
static int g_prof_dirty = 0;
static BsUserInfo g_prof_pending;
static uint8_t *g_prof_av_px = NULL;
static int g_prof_av_w = 0;
static int g_prof_av_h = 0;
static int g_prof_av_dirty = 0;

static void free_avatar_img(void)
{
    if (g_avatar_img) {
        lv_image_set_src(g_avatar_img, NULL);
        lv_obj_add_flag(g_avatar_img, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_avatar_px) {
        lv_image_cache_drop(&g_avatar_dsc);
        free(g_avatar_px);
        g_avatar_px = NULL;
    }
    memset(&g_avatar_dsc, 0, sizeof g_avatar_dsc);
}

static uint8_t *resize_bgra_nn(const uint8_t *src, int sw, int sh, int dw, int dh)
{
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return NULL;
    uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4u);
    if (!dst) return NULL;
    for (int y = 0; y < dh; ++y) {
        int sy = (y * sh) / dh;
        const uint8_t *srow = src + (size_t)sy * (size_t)sw * 4u;
        uint8_t *drow = dst + (size_t)y * (size_t)dw * 4u;
        for (int x = 0; x < dw; ++x) {
            int sx = (x * sw) / dw;
            memcpy(drow + (size_t)x * 4u, srow + (size_t)sx * 4u, 4u);
        }
    }
    return dst;
}

static void set_qr_state(const char *url, const char *status, int done)
{
    pthread_mutex_lock(&g_qr_mu);
    if (url && url[0]) {
        snprintf(g_qr_url, sizeof g_qr_url, "%s", url);
        g_qr_url_dirty = 1;
    }
    if (status) snprintf(g_qr_status, sizeof g_qr_status, "%s", status);
    g_qr_done = done;
    g_qr_dirty = 1;
    pthread_mutex_unlock(&g_qr_mu);
}

static void sleep_check(int ms)
{
    struct timespec ts = { 0, 100000000L };
    for (int el = 0; el < ms && !__atomic_load_n(&g_qr_quit, __ATOMIC_ACQUIRE); el += 100) {
        nanosleep(&ts, NULL);
    }
}

static void *qr_worker_fn(void *arg)
{
    (void)arg;
    char url[512] = { 0 };
    set_qr_state(NULL, "正在获取二维码...", 0);

    if (bs_auth_qr_start(url, sizeof url) != 0 || !url[0]) {
        set_qr_state(NULL, "获取二维码失败，请检查网络", 0);
        return NULL;
    }
    set_qr_state(url, "请打开手机 B 站扫码登录", 0);

    int err_cnt = 0;
    while (!__atomic_load_n(&g_qr_quit, __ATOMIC_ACQUIRE)) {
        sleep_check(1000);
        if (__atomic_load_n(&g_qr_quit, __ATOMIC_ACQUIRE)) break;

        int st = 0;
        int rc = bs_auth_qr_poll(&st);
        if (rc != 0) {
            if (st == -1 && err_cnt < 5) {
                err_cnt++;
                continue;
            }
            set_qr_state(NULL, "二维码已失效，请点击刷新", 0);
            break;
        }
        err_cnt = 0;
        if (st == 1) {
            set_qr_state(NULL, "已扫码，请在手机端确认登录", 0);
        } else if (st == 2) {
            set_qr_state(NULL, "登录成功，正在加载推荐页...", 1);
            break;
        } else if (st == 3) {
            set_qr_state(NULL, "二维码已过期，正在自动刷新...", 0);
            if (bs_auth_qr_start(url, sizeof url) == 0 && url[0]) {
                set_qr_state(url, "新二维码已就绪，请扫码", 0);
            }
        }
    }
    return NULL;
}

static void stop_qr_worker(void)
{
    if (g_qr_th_running) {
        __atomic_store_n(&g_qr_quit, 1, __ATOMIC_RELEASE);
        pthread_join(g_qr_th, NULL);
        g_qr_th_running = 0;
    }
}

static void start_qr_worker(void)
{
    stop_qr_worker();
    __atomic_store_n(&g_qr_quit, 0, __ATOMIC_RELEASE);
    if (pthread_create(&g_qr_th, NULL, qr_worker_fn, NULL) == 0) {
        g_qr_th_running = 1;
    }
}

static void *profile_worker_fn(void *arg)
{
    int side = (int)(intptr_t)arg;
    BsUserInfo info;
    if (bs_auth_fetch_profile(&info) != 0) return NULL;
    if (__atomic_load_n(&g_prof_quit, __ATOMIC_ACQUIRE)) return NULL;

    pthread_mutex_lock(&g_qr_mu);
    g_prof_pending = info;
    g_prof_dirty = 1;
    pthread_mutex_unlock(&g_qr_mu);

    if (info.face[0] && side > 0 && !__atomic_load_n(&g_prof_quit, __ATOMIC_ACQUIRE)) {
        char req[320];
        if (img_url_cover(req, sizeof req, info.face, side, side) == 0) {
            uint8_t *jpg = NULL;
            size_t jlen = 0;
            if (bs_http_get_bytes(req, NULL, &jpg, &jlen) == 0 && jpg && jlen > 0) {
                uint8_t *dec = NULL;
                int dw = 0, dh = 0;
                if (sp_decode_jpeg_bgra(jpg, jlen, &dec, &dw, &dh) == 0 && dec && dw > 0 && dh > 0) {
                    uint8_t *px = (dw == side && dh == side) ? dec : resize_bgra_nn(dec, dw, dh, side, side);
                    if (px != dec) free(dec);
                    if (px) {
                        pthread_mutex_lock(&g_qr_mu);
                        if (!__atomic_load_n(&g_prof_quit, __ATOMIC_ACQUIRE)) {
                            free(g_prof_av_px);
                            g_prof_av_px = px;
                            g_prof_av_w = side;
                            g_prof_av_h = side;
                            g_prof_av_dirty = 1;
                            px = NULL;
                        }
                        pthread_mutex_unlock(&g_qr_mu);
                        free(px);
                    }
                } else {
                    free(dec);
                }
            }
            free(jpg);
        }
    }
    return NULL;
}

static void stop_profile_worker(void)
{
    if (g_prof_th_running) {
        __atomic_store_n(&g_prof_quit, 1, __ATOMIC_RELEASE);
        pthread_join(g_prof_th, NULL);
        g_prof_th_running = 0;
    }
    pthread_mutex_lock(&g_qr_mu);
    free(g_prof_av_px);
    g_prof_av_px = NULL;
    g_prof_dirty = 0;
    g_prof_av_dirty = 0;
    pthread_mutex_unlock(&g_qr_mu);
}

static void start_profile_worker(int side)
{
    stop_profile_worker();
    __atomic_store_n(&g_prof_quit, 0, __ATOMIC_RELEASE);
    if (pthread_create(&g_prof_th, NULL, profile_worker_fn, (void *)(intptr_t)side) == 0) {
        g_prof_th_running = 1;
    }
}

static void apply_profile_to_ui(const BsUserInfo *info)
{
    const char *uid = bs_auth_uid();
    int cached_n = cs_task_count();
    if (info && info->valid) {
        if (g_title_lbl) {
            lv_label_set_text(g_title_lbl, info->uname[0] ? info->uname : "哔哩哔哩用户");
        }
        if (g_vip_lbl) {
            char vbuf[64];
            if (info->vip_label[0]) {
                snprintf(vbuf, sizeof vbuf, "LV%d %s", info->level, info->vip_label);
            } else if (info->vip_status > 0) {
                snprintf(vbuf, sizeof vbuf, "LV%d 大会员", info->level);
            } else {
                snprintf(vbuf, sizeof vbuf, "LV%d", info->level);
            }
            lv_label_set_text(g_vip_lbl, vbuf);
            lv_obj_set_style_text_color(g_vip_lbl,
                                        th_color(info->vip_status > 0 ? TH_ACCENT : TH_INFO), 0);
            lv_obj_remove_flag(g_vip_lbl, LV_OBJ_FLAG_HIDDEN);
        }
        if (g_status_lbl) {
            char sbuf[128];
            snprintf(sbuf, sizeof sbuf, "关注 %d  ·  粉丝 %d  ·  动态 %d",
                     info->following, info->follower, info->dynamic_count);
            lv_label_set_text(g_status_lbl, sbuf);
        }
        if (g_tip_lbl) {
            char tbuf[128];
            snprintf(tbuf, sizeof tbuf, "UID %lld  |  硬币 %d  |  离线缓存 %d 个",
                     (long long)(info->mid > 0 ? info->mid : 0), info->coins, cached_n);
            lv_label_set_text(g_tip_lbl, tbuf);
        }
        if (g_badge_lbl) {
            char btxt[96];
            snprintf(btxt, sizeof btxt, "%s\nLV%d",
                     info->uname[0] ? info->uname : "已登录", info->level);
            lv_label_set_text(g_badge_lbl, btxt);
        }
    } else {
        if (g_title_lbl) lv_label_set_text(g_title_lbl, "哔哩哔哩用户");
        if (g_vip_lbl) lv_obj_add_flag(g_vip_lbl, LV_OBJ_FLAG_HIDDEN);
        if (g_status_lbl) {
            char msg[128];
            snprintf(msg, sizeof msg, "UID: %s  |  正在加载个人资料...",
                     (uid && uid[0]) ? uid : "已认证");
            lv_label_set_text(g_status_lbl, msg);
        }
        if (g_tip_lbl) {
            char tbuf[128];
            snprintf(tbuf, sizeof tbuf, "固定 360P 省流 · 本地离线缓存 %d 个", cached_n);
            lv_label_set_text(g_tip_lbl, tbuf);
        }
        if (g_badge_lbl) {
            char btxt[96];
            snprintf(btxt, sizeof btxt, "已登录\nUID %s", (uid && uid[0]) ? uid : "会员");
            lv_label_set_text(g_badge_lbl, btxt);
        }
    }
}

static void populate_cache_list(void);

static void cache_play_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_cache_cnt) return;
    app_ctrl_open_offline_video(g_cache_items[idx].bvid, g_cache_items[idx].cid,
                                g_cache_items[idx].title, g_cache_items[idx].up,
                                g_cache_items[idx].dur_ms);
}

static void cache_del_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_cache_cnt) return;
    cs_delete_task(g_cache_items[idx].bvid, g_cache_items[idx].cid);
    populate_cache_list();
    if (bs_auth_is_login()) {
        BsUserInfo info;
        apply_profile_to_ui(bs_auth_cached_profile(&info) == 0 ? &info : NULL);
    }
}

static void populate_cache_list(void)
{
    if (!g_cache_list) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_cache_list);
    lv_obj_scroll_to_y(g_cache_list, 0, LV_ANIM_OFF);

    g_cache_cnt = cs_list_tasks(g_cache_items, LOGIN_MAX_CACHE);
    if (g_cache_cnt < 0) g_cache_cnt = 0;

    if (g_cache_hdr) {
        lv_label_set_text_fmt(g_cache_hdr, "本地离线缓存 (%d)", g_cache_cnt);
    }

    if (g_cache_cnt == 0) {
        lv_obj_t *empty = lv_label_create(g_cache_list);
        lv_label_set_text(empty, "暂无离线缓存，可在播放页点击「缓存」下载360P视频");
        lv_obj_set_width(empty, lv_obj_get_width(g_cache_list) - 8);
        lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(empty, fm, 0);
        lv_obj_set_style_text_color(empty, th_color(TH_INFO), 0);
        return;
    }

    int list_w = lv_obj_get_width(g_cache_list) - 8;
    if (list_w < m->navW * 2) list_w = m->navW * 2;
    int del_w = m->barH + m->pad;
    int play_w = list_w - del_w - 4;
    int row_h = m->barH + 8;

    for (int i = 0; i < g_cache_cnt; ++i) {
        lv_obj_t *row = lv_obj_create(g_cache_list);
        th_style_panel_flat(row, TH_BG, 4, 2);
        lv_obj_set_size(row, list_w, row_h);
        lv_obj_set_style_border_color(row, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(row, 1, 0);

        lv_obj_t *pb = lv_button_create(row);
        th_style_btn_compact(pb, TH_BG, 2);
        lv_obj_set_pos(pb, 2, 1);
        lv_obj_set_size(pb, play_w - 4, row_h - 6);
        lv_obj_t *pl = lv_label_create(pb);
        double mb = (double)g_cache_items[i].bytes / (1024.0 * 1024.0);
        char line[224];
        snprintf(line, sizeof line, "%s (%.1fMB)", g_cache_items[i].title, mb);
        lv_label_set_text(pl, line);
        lv_obj_set_width(pl, play_w - 8);
        lv_label_set_long_mode(pl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(pl, fm, 0);
        lv_obj_set_style_text_color(pl, lv_color_white(), 0);
        lv_obj_align(pl, LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_event_cb(pb, cache_play_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *db = lv_button_create(row);
        th_style_btn_compact(db, TH_BORDER, 4);
        lv_obj_set_pos(db, play_w + 2, 2);
        lv_obj_set_size(db, del_w - 4, row_h - 8);
        lv_obj_t *dl = lv_label_create(db);
        lv_label_set_text(dl, "删");
        lv_obj_set_style_text_font(dl, fm, 0);
        lv_obj_set_style_text_color(dl, th_color(TH_ACCENT), 0);
        lv_obj_center(dl);
        lv_obj_add_event_cb(db, cache_del_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

static void open_cache_cb(lv_event_t *e)
{
    (void)e;
    if (g_info_view) lv_obj_add_flag(g_info_view, LV_OBJ_FLAG_HIDDEN);
    if (g_cache_view) lv_obj_remove_flag(g_cache_view, LV_OBJ_FLAG_HIDDEN);
    populate_cache_list();
}

static void close_cache_cb(lv_event_t *e)
{
    (void)e;
    if (g_cache_view) lv_obj_add_flag(g_cache_view, LV_OBJ_FLAG_HIDDEN);
    if (g_info_view) lv_obj_remove_flag(g_info_view, LV_OBJ_FLAG_HIDDEN);
}

static void refresh_or_logout_cb(lv_event_t *e)
{
    (void)e;
    if (bs_auth_is_login()) {
        stop_profile_worker();
        bs_auth_clear();
        free_avatar_img();
        if (g_qr_box) lv_obj_set_style_bg_color(g_qr_box, lv_color_white(), 0);
        if (g_badge_lbl) lv_obj_add_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
        if (g_qr) lv_obj_remove_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
        if (g_title_lbl) lv_label_set_text(g_title_lbl, "哔哩哔哩账号登录");
        if (g_vip_lbl) lv_obj_add_flag(g_vip_lbl, LV_OBJ_FLAG_HIDDEN);
        if (g_tip_lbl) lv_label_set_text(g_tip_lbl, "登录后支持三连、动态、进度同步与本地缓存");
        if (g_btn_lbl) lv_label_set_text(g_btn_lbl, "刷新二维码");
        start_qr_worker();
    } else {
        start_qr_worker();
    }
}

static void back_home_cb(lv_event_t *e)
{
    (void)e;
    ui_show(PAGE_HOME);
}

lv_obj_t *page_login_create(lv_obj_t *parent)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *ft = fa_get(m->fontTitle);
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);

    pthread_mutex_lock(&g_qr_mu);
    g_qr_url[0] = '\0';
    g_qr_status[0] = '\0';
    g_qr_dirty = 0;
    g_qr_url_dirty = 0;
    g_qr_done = 0;
    g_prof_dirty = 0;
    g_prof_av_dirty = 0;
    pthread_mutex_unlock(&g_qr_mu);

    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_login_root = root;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int side = m->H - 2 * m->pad;
    if (side < m->barH * 2) side = m->barH * 2;
    int qr_sz = side - m->pad - 4;
    if (qr_sz < m->barH * 2) qr_sz = side - 4;

    g_qr_box = lv_obj_create(root);
    th_style_panel_flat(g_qr_box, TH_BG, 6, 0);
    lv_obj_set_pos(g_qr_box, m->pad, m->pad);
    lv_obj_set_size(g_qr_box, side, side);
    lv_obj_set_style_clip_corner(g_qr_box, true, 0);

    g_qr = lv_qrcode_create(g_qr_box);
    lv_qrcode_set_size(g_qr, qr_sz);
    lv_qrcode_set_dark_color(g_qr, lv_color_black());
    lv_qrcode_set_light_color(g_qr, lv_color_white());
    lv_obj_center(g_qr);

    g_badge_lbl = lv_label_create(g_qr_box);
    lv_obj_set_width(g_badge_lbl, side - m->pad);
    lv_label_set_long_mode(g_badge_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(g_badge_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(g_badge_lbl, ft, 0);
    lv_obj_set_style_text_color(g_badge_lbl, lv_color_white(), 0);
    lv_obj_center(g_badge_lbl);

    g_avatar_img = lv_image_create(g_qr_box);
    lv_obj_set_pos(g_avatar_img, 0, 0);
    lv_obj_set_size(g_avatar_img, side, side);
    lv_obj_add_flag(g_avatar_img, LV_OBJ_FLAG_HIDDEN);

    int rx = m->pad * 2 + side;
    int rw = m->W - rx - m->pad;
    int inner_w = rw - 2 * m->pad;
    int inner_h = side - 2 * m->pad;

    lv_obj_t *panel = lv_obj_create(root);
    th_style_panel_flat(panel, TH_CARD, 6, m->pad);
    lv_obj_set_pos(panel, rx, m->pad);
    lv_obj_set_size(panel, rw, side);
    lv_obj_set_style_border_color(panel, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(panel, 1, 0);

    g_info_view = lv_obj_create(panel);
    th_style_panel_flat(g_info_view, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_info_view, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_info_view, 0, 0);
    lv_obj_set_size(g_info_view, inner_w, inner_h);

    int vip_w = m->navW + m->pad * 2;
    g_title_lbl = lv_label_create(g_info_view);
    lv_label_set_text(g_title_lbl, "哔哩哔哩账号登录");
    lv_obj_set_pos(g_title_lbl, 0, 0);
    lv_obj_set_width(g_title_lbl, inner_w - vip_w - 4);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_title_lbl, ft, 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_white(), 0);

    g_vip_lbl = lv_label_create(g_info_view);
    lv_label_set_text(g_vip_lbl, "");
    lv_obj_set_style_text_font(g_vip_lbl, fm, 0);
    lv_obj_set_style_text_color(g_vip_lbl, th_color(TH_ACCENT), 0);
    lv_obj_align(g_vip_lbl, LV_ALIGN_TOP_RIGHT, 0, 2);
    lv_obj_add_flag(g_vip_lbl, LV_OBJ_FLAG_HIDDEN);

    g_status_lbl = lv_label_create(g_info_view);
    lv_obj_set_pos(g_status_lbl, 0, m->fontTitle + m->pad);
    lv_obj_set_width(g_status_lbl, inner_w);
    lv_label_set_long_mode(g_status_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(g_status_lbl, fb, 0);
    lv_obj_set_style_text_color(g_status_lbl, th_color(TH_INFO), 0);

    g_tip_lbl = lv_label_create(g_info_view);
    lv_label_set_text(g_tip_lbl, "登录后支持三连、动态、进度同步与离线缓存");
    lv_obj_set_pos(g_tip_lbl, 0, m->fontTitle + m->fontBody * 2 + m->pad + 4);
    lv_obj_set_width(g_tip_lbl, inner_w);
    lv_label_set_long_mode(g_tip_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_tip_lbl, fm, 0);
    lv_obj_set_style_text_color(g_tip_lbl, lv_color_hex(0x9BA1B0u), 0);

    int gap = m->pad / 2;
    int btn_h = m->barH + 4;
    int btn_w = (inner_w - 2 * gap) / 3;
    int btn_y = inner_h - btn_h;

    lv_obj_t *b0 = lv_button_create(g_info_view);
    th_style_btn_compact(b0, TH_BORDER, 4);
    lv_obj_set_pos(b0, 0, btn_y);
    lv_obj_set_size(b0, btn_w, btn_h);
    lv_obj_t *b0_lbl = lv_label_create(b0);
    lv_label_set_text(b0_lbl, "离线缓存");
    lv_obj_set_style_text_font(b0_lbl, fm, 0);
    lv_obj_set_style_text_color(b0_lbl, lv_color_white(), 0);
    lv_obj_center(b0_lbl);
    lv_obj_add_event_cb(b0, open_cache_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b1 = lv_button_create(g_info_view);
    th_style_btn_compact(b1, TH_ACCENT, 4);
    lv_obj_set_pos(b1, btn_w + gap, btn_y);
    lv_obj_set_size(b1, btn_w, btn_h);
    g_btn_lbl = lv_label_create(b1);
    lv_label_set_text(g_btn_lbl, bs_auth_is_login() ? "退出登录" : "刷新二维码");
    lv_obj_set_style_text_font(g_btn_lbl, fm, 0);
    lv_obj_set_style_text_color(g_btn_lbl, lv_color_white(), 0);
    lv_obj_center(g_btn_lbl);
    lv_obj_add_event_cb(b1, refresh_or_logout_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b2 = lv_button_create(g_info_view);
    th_style_btn_compact(b2, TH_BORDER, 4);
    lv_obj_set_pos(b2, (btn_w + gap) * 2, btn_y);
    lv_obj_set_size(b2, btn_w, btn_h);
    lv_obj_t *b2_lbl = lv_label_create(b2);
    lv_label_set_text(b2_lbl, "返回首页");
    lv_obj_set_style_text_font(b2_lbl, fm, 0);
    lv_obj_set_style_text_color(b2_lbl, lv_color_white(), 0);
    lv_obj_center(b2_lbl);
    lv_obj_add_event_cb(b2, back_home_cb, LV_EVENT_CLICKED, NULL);

    g_cache_view = lv_obj_create(panel);
    th_style_panel_flat(g_cache_view, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_cache_view, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_cache_view, 0, 0);
    lv_obj_set_size(g_cache_view, inner_w, inner_h);
    lv_obj_add_flag(g_cache_view, LV_OBJ_FLAG_HIDDEN);

    int hdr_h = m->barH;
    g_cache_hdr = lv_label_create(g_cache_view);
    lv_label_set_text(g_cache_hdr, "本地离线缓存 (0)");
    lv_obj_set_pos(g_cache_hdr, 0, (hdr_h - m->fontBody) / 2);
    lv_obj_set_style_text_font(g_cache_hdr, fb, 0);
    lv_obj_set_style_text_color(g_cache_hdr, lv_color_white(), 0);

    lv_obj_t *cbk = lv_button_create(g_cache_view);
    th_style_btn_compact(cbk, TH_ACCENT, 4);
    lv_obj_set_pos(cbk, inner_w - m->navW, 0);
    lv_obj_set_size(cbk, m->navW, hdr_h);
    lv_obj_t *cbkl = lv_label_create(cbk);
    lv_label_set_text(cbkl, "返回");
    lv_obj_set_style_text_font(cbkl, fm, 0);
    lv_obj_set_style_text_color(cbkl, lv_color_white(), 0);
    lv_obj_center(cbkl);
    lv_obj_add_event_cb(cbk, close_cache_cb, LV_EVENT_CLICKED, NULL);

    g_cache_list = lv_obj_create(g_cache_view);
    th_style_panel_flat(g_cache_list, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_cache_list, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(g_cache_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_cache_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_cache_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_cache_list, 0, hdr_h + 4);
    lv_obj_set_size(g_cache_list, inner_w, inner_h - hdr_h - 4);
    lv_obj_set_flex_flow(g_cache_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_cache_list, 4, 0);

    if (bs_auth_is_login()) {
        lv_obj_set_style_bg_color(g_qr_box, th_color(TH_ACCENT), 0);
        lv_obj_add_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
        BsUserInfo cached;
        apply_profile_to_ui(bs_auth_cached_profile(&cached) == 0 ? &cached : NULL);
        start_profile_worker(side);
    } else {
        lv_obj_set_style_bg_color(g_qr_box, lv_color_white(), 0);
        lv_obj_add_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(g_status_lbl, "正在获取登录二维码...");
        start_qr_worker();
    }
    return root;
}

void page_login_tick(void)
{
    if (!g_login_root) return;
    int dirty = 0, url_dirty = 0, done = 0;
    int p_dirty = 0, av_dirty = 0, av_w = 0, av_h = 0;
    char url[512] = { 0 };
    char status[128] = { 0 };
    BsUserInfo p_copy;
    uint8_t *av_px = NULL;

    pthread_mutex_lock(&g_qr_mu);
    if (g_qr_dirty) {
        dirty = 1;
        url_dirty = g_qr_url_dirty;
        done = g_qr_done;
        if (url_dirty) snprintf(url, sizeof url, "%s", g_qr_url);
        snprintf(status, sizeof status, "%s", g_qr_status);
        g_qr_dirty = 0;
        g_qr_url_dirty = 0;
        g_qr_done = 0;
    }
    if (g_prof_dirty) {
        p_dirty = 1;
        p_copy = g_prof_pending;
        g_prof_dirty = 0;
    }
    if (g_prof_av_dirty && g_prof_av_px) {
        av_dirty = 1;
        av_px = g_prof_av_px;
        av_w = g_prof_av_w;
        av_h = g_prof_av_h;
        g_prof_av_px = NULL;
        g_prof_av_dirty = 0;
    }
    pthread_mutex_unlock(&g_qr_mu);

    if (p_dirty && bs_auth_is_login()) {
        apply_profile_to_ui(&p_copy);
    }
    if (av_dirty && av_px && g_avatar_img && bs_auth_is_login()) {
        free_avatar_img();
        g_avatar_px = av_px;
        memset(&g_avatar_dsc, 0, sizeof g_avatar_dsc);
        g_avatar_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        g_avatar_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
        g_avatar_dsc.header.w = (uint32_t)av_w;
        g_avatar_dsc.header.h = (uint32_t)av_h;
        g_avatar_dsc.header.stride = (uint32_t)av_w * 4u;
        g_avatar_dsc.data_size = (uint32_t)av_w * (uint32_t)av_h * 4u;
        g_avatar_dsc.data = g_avatar_px;
        lv_image_set_src(g_avatar_img, &g_avatar_dsc);
        lv_obj_remove_flag(g_avatar_img, LV_OBJ_FLAG_HIDDEN);
        if (g_badge_lbl) lv_obj_add_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
    } else if (av_px) {
        free(av_px);
    }

    if (!dirty) return;
    if (g_status_lbl && status[0]) {
        lv_label_set_text(g_status_lbl, status);
    }
    if (url_dirty && g_qr && url[0]) {
        lv_qrcode_update(g_qr, url, (uint32_t)strlen(url));
    }
    if (done) {
        ui_show(PAGE_HOME);
        app_ctrl_load_tab(0);
    }
}

void page_login_destroy(void)
{
    stop_qr_worker();
    stop_profile_worker();
    free_avatar_img();
    g_qr_box = NULL;
    g_qr = NULL;
    g_avatar_img = NULL;
    g_badge_lbl = NULL;
    g_info_view = NULL;
    g_title_lbl = NULL;
    g_vip_lbl = NULL;
    g_status_lbl = NULL;
    g_tip_lbl = NULL;
    g_btn_lbl = NULL;
    g_cache_view = NULL;
    g_cache_hdr = NULL;
    g_cache_list = NULL;
    g_cache_cnt = 0;
    g_login_root = NULL;
}
#endif
