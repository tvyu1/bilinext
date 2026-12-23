#include "ui_lvgl/page_login.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"
#include "ui_lvgl/sprite_preview.h"
#include "bili_sdk/image_url.h"
#include "common/clamp.h"

#ifndef HOST_TEST
#include "bili_sdk/api_interact.h"
#include "bili_sdk/api_pgc.h"
#include "bili_sdk/api_space.h"
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/http.h"
#include "bili_sdk/wbi.h"
#include "common/app_prefs.h"
#include "player/audio_out.h"
#include "player/danmaku.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LOGIN_MAX_CACHE     256
#define LOGIN_CACHE_PAGE_SZ 30
#define LOGIN_MAX_LIST      60

#ifndef APP_VERSION_STR
#define APP_VERSION_STR "1.0.9"
#endif

#define ABOUT_QR_ALIPAY "https://qr.alipay.com/fkx12654ukxwf0z1yaso8bc"
#define ABOUT_QR_WECHAT "wxp://f2f0NYw2oregNOmSERbTQZSwVXx9QqF0ieZ1_z2VQwz6dqlM6L1PSBV4rbU0IeoKvPd_"

static lv_obj_t *g_login_root = NULL;
static lv_obj_t *g_panel = NULL;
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

static lv_obj_t *g_about_view = NULL;
static lv_obj_t *g_set_view = NULL;
static lv_obj_t *g_set_msg_lbl = NULL;
static lv_obj_t *g_set_scroll = NULL;
static int g_set_confirm_op = 0; /* 0=none 1=hist 2=prog 3=cache 4=dislike 5=quota_evict */
static uint32_t g_set_confirm_tick = 0;
static char g_set_toast[96] = { 0 };
static int g_full_mode = 0;

static lv_obj_t *g_list_view = NULL;
static lv_obj_t *g_list_hdr = NULL;
static lv_obj_t *g_pgc_type_btn = NULL;
static lv_obj_t *g_pgc_type_lbl = NULL;
static lv_obj_t *g_list_scroll = NULL;

static lv_obj_t *g_cache_view = NULL;
static lv_obj_t *g_cache_hdr = NULL;
static lv_obj_t *g_cache_quota_btn = NULL;
static lv_obj_t *g_cache_quota_lbl = NULL;
static lv_obj_t *g_cache_stat_lbl = NULL;
static lv_obj_t *g_cache_bar_bg = NULL;
static lv_obj_t *g_cache_bar_fill = NULL;
static lv_obj_t *g_cache_clr_btn = NULL;
static lv_obj_t *g_cache_clr_lbl = NULL;
static lv_obj_t *g_cache_list = NULL;
static CacheTaskInfo *g_cache_items = NULL;
static int g_cache_cnt = 0;
static int g_cache_show_limit = LOGIN_CACHE_PAGE_SZ;
static int g_cache_bar_w = 0;
static int g_cache_has_active = 0;
static uint32_t g_cache_poll_tick = 0;
static int g_cache_clr_confirm = 0;
static uint32_t g_cache_clr_tick = 0;
static int g_cache_quota_confirm = 0;
static uint32_t g_cache_quota_tick = 0;

static int g_cur_view = LOGIN_VIEW_INFO;
static int g_pending_view = LOGIN_VIEW_INFO;
static int g_direct_entry = 0;
static int64_t g_user_mid = 0;

static BsMediaListItem g_list_items[LOGIN_MAX_LIST];
static int g_list_cnt = 0;
static int g_list_has_more = 0;
static int64_t g_hist_max_id = 0;
static int64_t g_hist_view_at = 0;
static BsFavFolder g_fav_dirs[LOGIN_MAX_LIST];
static int g_fav_dir_cnt = 0;
static int64_t g_cur_fav_id = 0;
static char g_cur_fav_title[96];
static int g_fav_vid_page = 1;

static BsPgcFollowItem g_pgc_items[LOGIN_MAX_LIST];
static int g_pgc_cnt = 0;
static int g_pgc_type = 1; /* 1=追番 2=追剧 */
static int g_pgc_page = 1;

static BsFollowingItem g_flw_items[LOGIN_MAX_LIST];
static int g_flw_cnt = 0;
static int g_flw_page = 1;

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

static pthread_t g_list_th;
static int g_list_th_running = 0;
static int g_list_quit = 0;
static int g_list_dirty = 0;
static int g_list_res_view = LOGIN_VIEW_INFO;
static int g_list_res_append = 0;
static int g_list_res_more = 0;
static int g_list_res_cnt = 0;
static int64_t g_list_res_max_id = 0;
static int64_t g_list_res_view_at = 0;
static BsMediaListItem g_list_res_items[LOGIN_MAX_LIST];
static BsFavFolder g_fav_res_dirs[LOGIN_MAX_LIST];
static int g_fav_res_cnt = 0;
static BsPgcFollowItem g_pgc_res_items[LOGIN_MAX_LIST];
static int g_pgc_res_cnt = 0;
static BsFollowingItem g_flw_res_items[LOGIN_MAX_LIST];
static int g_flw_res_cnt = 0;
static char g_list_err_msg[64] = { 0 };
static int g_list_res_relogin = 0;
static int g_list_need_relogin = 0;

static pthread_t g_ck_th;
static int g_ck_th_running = 0;
static int g_ck_dirty = 0;
static int g_ck_ok = 0;
static char g_ck_msg[96] = { 0 };

static CacheTaskInfo *ensure_cache_items(void)
{
    if (!g_cache_items) {
        g_cache_items = (CacheTaskInfo *)calloc(LOGIN_MAX_CACHE, sizeof(CacheTaskInfo));
    }
    return g_cache_items;
}

typedef struct {
    int   from_file;
    char *raw_cookie;
} CookieJob;

static void stop_cookie_worker(void)
{
    if (g_ck_th_running) {
        pthread_join(g_ck_th, NULL);
        g_ck_th_running = 0;
    }
}

static void *cookie_worker_fn(void *arg)
{
    CookieJob *cj = (CookieJob *)arg;
    char err[96] = { 0 };
    int rc = -1;
    if (cj) {
        if (cj->from_file) {
            rc = bs_auth_login_cookie_file("/userdisk/bilipen/cookie.txt", err, sizeof err);
        } else {
            rc = bs_auth_login_cookie(cj->raw_cookie ? cj->raw_cookie : "", err, sizeof err);
        }
        free(cj->raw_cookie);
        free(cj);
    }
    pthread_mutex_lock(&g_qr_mu);
    g_ck_ok = (rc == 0) ? 1 : 0;
    if (rc == 0) {
        snprintf(g_ck_msg, sizeof g_ck_msg, "Cookie 登录成功，正在刷新首页...");
    } else {
        snprintf(g_ck_msg, sizeof g_ck_msg, "%s", err[0] ? err : "Cookie 登录失败");
    }
    g_ck_dirty = 1;
    pthread_mutex_unlock(&g_qr_mu);
    return NULL;
}

static void start_cookie_job(int from_file, const char *raw_cookie)
{
    stop_cookie_worker();
    CookieJob *cj = (CookieJob *)calloc(1, sizeof *cj);
    if (!cj) return;
    cj->from_file = from_file ? 1 : 0;
    if (raw_cookie && raw_cookie[0]) {
        size_t len = strlen(raw_cookie);
        cj->raw_cookie = (char *)malloc(len + 1u);
        if (cj->raw_cookie) memcpy(cj->raw_cookie, raw_cookie, len + 1u);
    }
    if (pthread_create(&g_ck_th, NULL, cookie_worker_fn, cj) == 0) {
        g_ck_th_running = 1;
    } else {
        free(cj->raw_cookie);
        free(cj);
    }
}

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
        if (info->mid > 0) g_user_mid = info->mid;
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
static void populate_settings_view(void);

static void login_switch_view(int view)
{
    g_cur_view = view;
    const LayoutMetrics *m = lm_get();
    int side = m->H - 2 * m->pad;
    if (side < m->barH * 2) side = m->barH * 2;
    int use_full = (g_full_mode || view == LOGIN_VIEW_ABOUT || view == LOGIN_VIEW_SETTINGS);
    if (g_qr_box) {
        if (use_full) lv_obj_add_flag(g_qr_box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_qr_box, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_panel) {
        int px = use_full ? m->pad : (m->pad * 2 + side);
        int pw = m->W - px - m->pad;
        lv_obj_set_pos(g_panel, px, m->pad);
        lv_obj_set_size(g_panel, pw, side);
    }
    if (g_info_view) {
        if (view == LOGIN_VIEW_INFO) lv_obj_remove_flag(g_info_view, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_info_view, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_about_view) {
        if (view == LOGIN_VIEW_ABOUT) lv_obj_remove_flag(g_about_view, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_about_view, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_set_view) {
        if (view == LOGIN_VIEW_SETTINGS) lv_obj_remove_flag(g_set_view, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_set_view, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_list_view) {
        if ((view >= LOGIN_VIEW_HIST && view <= LOGIN_VIEW_FAV_VID) ||
            view == LOGIN_VIEW_PGC || view == LOGIN_VIEW_FOLLOW) {
            lv_obj_remove_flag(g_list_view, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_list_view, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_pgc_type_btn) {
        if (view == LOGIN_VIEW_PGC) lv_obj_remove_flag(g_pgc_type_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_pgc_type_btn, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_pgc_type_lbl) {
        lv_label_set_text(g_pgc_type_lbl, (g_pgc_type == 2) ? "追剧" : "追番");
    }
    if (g_cache_view) {
        if (view == LOGIN_VIEW_CACHE) lv_obj_remove_flag(g_cache_view, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_cache_view, LV_OBJ_FLAG_HIDDEN);
    }
}

static void add_scroll_empty_msg(lv_obj_t *scroll, const char *text)
{
    if (!scroll || !text) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *empty = lv_label_create(scroll);
    lv_label_set_text(empty, text);
    lv_obj_set_width(empty, lv_obj_get_width(scroll) - 8);
    lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(empty, fm, 0);
    lv_obj_set_style_text_color(empty, th_color(TH_INFO), 0);
}

static void add_list_row_btn_lbl(lv_obj_t *scroll, int list_w, const char *text,
                                 lv_event_cb_t on_play, lv_event_cb_t on_del, const char *del_txt, int idx)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    int del_w = on_del ? (m->barH + m->pad + (del_txt && strlen(del_txt) > 3 ? 8 : 0)) : 0;
    int play_w = on_del ? (list_w - del_w - 4) : list_w;
    int row_h = m->barH + 8;

    lv_obj_t *row = lv_obj_create(scroll);
    th_style_panel_flat(row, TH_BG, 4, 2);
    lv_obj_set_size(row, list_w, row_h);
    lv_obj_set_style_border_color(row, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(row, 1, 0);

    lv_obj_t *pb = lv_button_create(row);
    th_style_btn_compact(pb, TH_BG, 2);
    lv_obj_set_pos(pb, 2, 1);
    lv_obj_set_size(pb, play_w - 4, row_h - 6);
    lv_obj_t *pl = lv_label_create(pb);
    lv_label_set_text(pl, text);
    lv_obj_set_width(pl, play_w - 8);
    lv_label_set_long_mode(pl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(pl, fm, 0);
    lv_obj_set_style_text_color(pl, lv_color_white(), 0);
    lv_obj_align(pl, LV_ALIGN_LEFT_MID, 2, 0);
    if (on_play) lv_obj_add_event_cb(pb, on_play, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);

    if (on_del) {
        lv_obj_t *db = lv_button_create(row);
        th_style_btn_compact(db, TH_BORDER, 4);
        lv_obj_set_pos(db, play_w + 2, 2);
        lv_obj_set_size(db, del_w - 4, row_h - 8);
        lv_obj_t *dl = lv_label_create(db);
        lv_label_set_text(dl, (del_txt && del_txt[0]) ? del_txt : "删");
        lv_obj_set_style_text_font(dl, fm, 0);
        lv_obj_set_style_text_color(dl, th_color(TH_ACCENT), 0);
        lv_obj_center(dl);
        lv_obj_add_event_cb(db, on_del, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)idx);
    }
}

static void add_list_row_btn(lv_obj_t *scroll, int list_w, const char *text,
                             lv_event_cb_t on_play, lv_event_cb_t on_del, int idx)
{
    add_list_row_btn_lbl(scroll, list_w, text, on_play, on_del, "删", idx);
}

typedef struct {
    int op; /* 0=hist, 1=later, 2=fav_dirs, 3=fav_vids, 4=del_later, 5=del_fav_vid */
    int append;
    int page;
    int64_t mid;
    int64_t aid;
    int64_t folder_id;
    int64_t max_id;
    int64_t view_at;
} LoginListJob;

static void stop_list_worker(void)
{
    if (g_list_th_running) {
        __atomic_store_n(&g_list_quit, 1, __ATOMIC_RELEASE);
        pthread_join(g_list_th, NULL);
        g_list_th_running = 0;
    }
    pthread_mutex_lock(&g_qr_mu);
    g_list_dirty = 0;
    pthread_mutex_unlock(&g_qr_mu);
}

static void list_sleep_check(int ms)
{
    struct timespec ts = { 0, 50000000L };
    for (int el = 0; el < ms && !__atomic_load_n(&g_list_quit, __ATOMIC_ACQUIRE); el += 50) {
        nanosleep(&ts, NULL);
    }
}

static void *list_worker_fn(void *arg)
{
    LoginListJob *j = (LoginListJob *)arg;
    int op = j->op;
    int append = j->append;
    int page = j->page;
    int64_t mid = j->mid;
    int64_t aid = j->aid;
    int64_t folder_id = j->folder_id;
    int64_t max_id = j->max_id;
    int64_t view_at = j->view_at;
    free(j);

    /* 按需堆分配，避免在 uClibc 线程栈上放置 4 个巨型数组 */
    BsMediaListItem *items = NULL;
    BsFavFolder *dirs = NULL;
    BsPgcFollowItem *pitems = NULL;
    BsFollowingItem *fitems = NULL;
    int cnt = 0, more = 0, res_view = LOGIN_VIEW_INFO, need_relogin = 0;
    int64_t out_max = 0, out_vat = 0;
    char err[64] = { 0 };

    if (op == 4) {
        int drc = bs_toview_del(aid);
        if (drc != 0) snprintf(err, sizeof err, "删除失败(%d)", drc);
        op = 1;
        append = 0;
    } else if (op == 5) {
        int drc = bs_fav_deal(aid, 0, folder_id);
        if (drc != 0) snprintf(err, sizeof err, "移出失败(%d)", drc);
        op = 3;
        append = 0;
        page = 1;
    } else if (op == 8) {
        int drc = bs_relation_modify(aid, 0);
        if (drc != 0) snprintf(err, sizeof err, "取关失败(%d)", drc);
        op = 7;
        append = 0;
        page = 1;
    }

    if (op == 2 || op == 6 || op == 7) {
        if (mid <= 0) {
            const char *uids = bs_auth_uid();
            if (uids && uids[0]) mid = strtoll(uids, NULL, 10);
        }
        if (mid <= 0) {
            BsUserInfo ui;
            if (bs_auth_cached_profile(&ui) == 0 && ui.mid > 0) mid = ui.mid;
            else if (bs_auth_fetch_profile(&ui) == 0 && ui.mid > 0) mid = ui.mid;
        }
    }

    if (op == 0 || op == 1 || op == 3) {
        items = (BsMediaListItem *)calloc(LOGIN_MAX_LIST, sizeof *items);
    } else if (op == 2) {
        dirs = (BsFavFolder *)calloc(LOGIN_MAX_LIST, sizeof *dirs);
    } else if (op == 6) {
        pitems = (BsPgcFollowItem *)calloc(LOGIN_MAX_LIST, sizeof *pitems);
    } else if (op == 7) {
        fitems = (BsFollowingItem *)calloc(LOGIN_MAX_LIST, sizeof *fitems);
    }

    for (int attempt = 0; attempt < 2 && !__atomic_load_n(&g_list_quit, __ATOMIC_ACQUIRE); ++attempt) {
        int retry_net = 0, retry_risk = 0;
        if (attempt > 0) {
            err[0] = '\0';
            need_relogin = 0;
            cnt = 0;
            more = 0;
        }

        if (op == 0) {
            res_view = LOGIN_VIEW_HIST;
            char *js = NULL;
            int rc = bs_history_list(max_id, view_at, 16, &js);
            if (rc == 0 && js && items) {
                BsHistoryCursor cur;
                int prc = bs_parse_history_json(js, items, LOGIN_MAX_LIST, &cur);
                if (prc == -101) {
                    need_relogin = 1;
                    snprintf(err, sizeof err, "登录已失效，请重新扫码");
                } else if (prc == -352 || prc == -412) {
                    retry_risk = 1;
                    snprintf(err, sizeof err, "风控校验拦截(%d)，请重试", prc);
                } else if (prc < 0) {
                    snprintf(err, sizeof err, "读取历史失败(%d)", prc);
                } else {
                    cnt = prc;
                    more = cur.has_more;
                    out_max = cur.max_id;
                    out_vat = cur.view_at;
                }
            } else {
                retry_net = 1;
                snprintf(err, sizeof err, "读取历史失败(%d)", rc);
            }
            if (js) bs_http_free(js);
        } else if (op == 1) {
            res_view = LOGIN_VIEW_LATER;
            char *js = NULL;
            int rc = bs_toview_list(1, LOGIN_MAX_LIST, &js);
            if (rc == 0 && js && items) {
                int prc = bs_parse_media_list_json(js, items, LOGIN_MAX_LIST, &more);
                if (prc == -101) {
                    need_relogin = 1;
                    snprintf(err, sizeof err, "登录已失效，请重新扫码");
                } else if (prc == -352 || prc == -412) {
                    retry_risk = 1;
                    snprintf(err, sizeof err, "风控校验拦截(%d)，请重试", prc);
                } else if (prc < 0) {
                    if (!err[0]) snprintf(err, sizeof err, "读取稍后再看失败(%d)", prc);
                } else {
                    cnt = prc;
                }
                more = 0;
            } else {
                retry_net = 1;
                if (!err[0]) snprintf(err, sizeof err, "读取稍后再看失败(%d)", rc);
            }
            if (js) bs_http_free(js);
        } else if (op == 2) {
            res_view = LOGIN_VIEW_FAV_DIR;
            if (mid > 0 && dirs) {
                int prc = bs_fav_folders_all(mid, 0, dirs, LOGIN_MAX_LIST);
                if (prc == -101) {
                    need_relogin = 1;
                    snprintf(err, sizeof err, "登录已失效，请重新扫码");
                } else if (prc == -352 || prc == -412) {
                    retry_risk = 1;
                    snprintf(err, sizeof err, "风控校验拦截(%d)，请重试", prc);
                } else if (prc < 0) {
                    retry_net = (prc == -1);
                    snprintf(err, sizeof err, "读取收藏夹失败(%d)", prc);
                } else {
                    cnt = prc;
                }
            } else {
                need_relogin = 1;
                snprintf(err, sizeof err, "请先扫码登录");
            }
        } else if (op == 3) {
            res_view = LOGIN_VIEW_FAV_VID;
            char *js = NULL;
            int rc = bs_fav_folder_videos(folder_id, page > 0 ? page : 1, 16, &js);
            if (rc == 0 && js && items) {
                int prc = bs_parse_media_list_json(js, items, LOGIN_MAX_LIST, &more);
                if (prc == -101) {
                    need_relogin = 1;
                    snprintf(err, sizeof err, "登录已失效，请重新扫码");
                } else if (prc == -352 || prc == -412) {
                    retry_risk = 1;
                    snprintf(err, sizeof err, "风控校验拦截(%d)，请重试", prc);
                } else if (prc < 0) {
                    if (!err[0]) snprintf(err, sizeof err, "读取收藏内容失败(%d)", prc);
                } else {
                    cnt = prc;
                }
            } else {
                retry_net = 1;
                if (!err[0]) snprintf(err, sizeof err, "读取收藏内容失败(%d)", rc);
            }
            if (js) bs_http_free(js);
        } else if (op == 6) {
            res_view = LOGIN_VIEW_PGC;
            if (mid > 0 && pitems) {
                int prc = bs_pgc_follow_list(mid, (int)folder_id, page > 0 ? page : 1, 16, pitems, LOGIN_MAX_LIST, &more);
                if (prc < 0) {
                    retry_net = (prc == -1);
                    snprintf(err, sizeof err, "读取追番失败(%d)", prc);
                } else {
                    cnt = prc;
                }
            } else {
                need_relogin = 1;
                snprintf(err, sizeof err, "请先扫码登录");
            }
        } else if (op == 7) {
            res_view = LOGIN_VIEW_FOLLOW;
            if (mid > 0 && fitems) {
                int prc = bs_followings_list(mid, page > 0 ? page : 1, 16, fitems, LOGIN_MAX_LIST, &more);
                if (prc < 0) {
                    retry_net = (prc == -1);
                    snprintf(err, sizeof err, "读取关注失败(%d)", prc);
                } else {
                    cnt = prc;
                }
            } else {
                need_relogin = 1;
                snprintf(err, sizeof err, "请先扫码登录");
            }
        }

        if (attempt == 0 && retry_risk) {
            bs_auth_refresh_buvid(1);
            bs_wbi_refresh_keys(1);
            continue;
        }
        if (attempt == 0 && retry_net) {
            list_sleep_check(800);
            continue;
        }
        break;
    }

    if (__atomic_load_n(&g_list_quit, __ATOMIC_ACQUIRE)) {
        free(items); free(dirs); free(pitems); free(fitems);
        return NULL;
    }

    pthread_mutex_lock(&g_qr_mu);
    if (!__atomic_load_n(&g_list_quit, __ATOMIC_ACQUIRE)) {
        g_list_res_view = res_view;
        g_list_res_append = append;
        g_list_res_more = more;
        g_list_res_max_id = out_max;
        g_list_res_view_at = out_vat;
        g_list_res_relogin = need_relogin;
        snprintf(g_list_err_msg, sizeof g_list_err_msg, "%s", err);
        if (res_view == LOGIN_VIEW_FAV_DIR) {
            g_fav_res_cnt = cnt;
            if (cnt > 0 && dirs) memcpy(g_fav_res_dirs, dirs, (size_t)cnt * sizeof(BsFavFolder));
        } else if (res_view == LOGIN_VIEW_PGC) {
            g_pgc_res_cnt = cnt;
            if (cnt > 0 && pitems) memcpy(g_pgc_res_items, pitems, (size_t)cnt * sizeof(BsPgcFollowItem));
        } else if (res_view == LOGIN_VIEW_FOLLOW) {
            g_flw_res_cnt = cnt;
            if (cnt > 0 && fitems) memcpy(g_flw_res_items, fitems, (size_t)cnt * sizeof(BsFollowingItem));
        } else {
            g_list_res_cnt = cnt;
            if (cnt > 0 && items) memcpy(g_list_res_items, items, (size_t)cnt * sizeof(BsMediaListItem));
        }
        g_list_dirty = 1;
    }
    pthread_mutex_unlock(&g_qr_mu);
    free(items); free(dirs); free(pitems); free(fitems);
    return NULL;
}

static void start_list_job(int op, int append, int page, int64_t aid, int64_t folder_id,
                           int64_t max_id, int64_t view_at)
{
    stop_list_worker();
    LoginListJob *j = (LoginListJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->op = op;
    j->append = append;
    j->page = page;
    j->mid = g_user_mid;
    if (j->mid <= 0 && bs_auth_is_login()) {
        const char *uid = bs_auth_uid();
        if (uid && uid[0]) j->mid = (int64_t)strtoll(uid, NULL, 10);
    }
    j->aid = aid;
    j->folder_id = folder_id;
    j->max_id = max_id;
    j->view_at = view_at;
    __atomic_store_n(&g_list_quit, 0, __ATOMIC_RELEASE);
    if (pthread_create(&g_list_th, NULL, list_worker_fn, j) == 0) {
        g_list_th_running = 1;
    } else {
        free(j);
    }
}

static void list_open_item_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);

    if (g_cur_view == LOGIN_VIEW_FAV_DIR) {
        if (idx < 0 || idx >= g_fav_dir_cnt) return;
        g_cur_fav_id = g_fav_dirs[idx].id;
        snprintf(g_cur_fav_title, sizeof g_cur_fav_title, "%s", g_fav_dirs[idx].title);
        g_fav_vid_page = 1;
        g_list_cnt = 0;
        g_list_has_more = 0;
        login_switch_view(LOGIN_VIEW_FAV_VID);
        if (g_list_hdr) lv_label_set_text(g_list_hdr, g_cur_fav_title);
        if (g_list_scroll) {
            lv_obj_clean(g_list_scroll);
            add_scroll_empty_msg(g_list_scroll, "正在加载收藏夹内容...");
        }
        start_list_job(3, 0, 1, 0, g_cur_fav_id, 0, 0);
        return;
    }

    if (g_cur_view == LOGIN_VIEW_PGC) {
        if (idx < 0 || idx >= g_pgc_cnt) return;
        app_ctrl_open_pgc(g_pgc_items[idx].season_id, 0, g_pgc_items[idx].title);
        return;
    }

    if (g_cur_view == LOGIN_VIEW_FOLLOW) {
        if (idx < 0 || idx >= g_flw_cnt) return;
        app_ctrl_open_space(g_flw_items[idx].mid, g_flw_items[idx].uname);
        return;
    }

    if (idx < 0 || idx >= g_list_cnt) return;
    const BsMediaListItem *it = &g_list_items[idx];
    if (g_cur_view == LOGIN_VIEW_HIST) {
        int64_t start_ms = it->progress_s > 0 ? (int64_t)it->progress_s * 1000LL : 0;
        app_ctrl_open_video_at(it->bvid, it->cid, it->title, it->up, it->dur_s, start_ms);
    } else {
        AppQueueItem *q = (AppQueueItem *)calloc((size_t)g_list_cnt, sizeof *q);
        if (!q) return;
        for (int i = 0; i < g_list_cnt; ++i) {
            snprintf(q[i].bvid, sizeof q[i].bvid, "%s", g_list_items[i].bvid);
            q[i].cid = g_list_items[i].cid;
            q[i].aid = g_list_items[i].aid;
            q[i].start_ms = g_list_items[i].progress_s > 0 ? (int64_t)g_list_items[i].progress_s * 1000LL : 0;
            q[i].dur_s = g_list_items[i].dur_s;
            q[i].offline = 0;
            snprintf(q[i].title, sizeof q[i].title, "%s", g_list_items[i].title);
            snprintf(q[i].up, sizeof q[i].up, "%s", g_list_items[i].up);
        }
        int qkind = (g_cur_view == LOGIN_VIEW_LATER) ? 1 : 2;
        app_ctrl_set_play_queue(q, g_list_cnt, idx, qkind);
        free(q);
    }
}

static void list_del_item_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (g_cur_view == LOGIN_VIEW_FOLLOW) {
        if (idx < 0 || idx >= g_flw_cnt) return;
        int64_t fmid = g_flw_items[idx].mid;
        if (fmid <= 0) return;
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在取关...");
        start_list_job(8, 0, 1, fmid, 0, 0, 0);
        return;
    }

    if (idx < 0 || idx >= g_list_cnt) return;
    int64_t aid = g_list_items[idx].aid;
    if (aid <= 0) return;
    if (g_cur_view == LOGIN_VIEW_LATER) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在移出...");
        start_list_job(4, 0, 1, aid, 0, 0, 0);
    } else if (g_cur_view == LOGIN_VIEW_FAV_VID && g_cur_fav_id > 0) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在移出...");
        start_list_job(5, 0, 1, aid, g_cur_fav_id, 0, 0);
    }
}

static void list_more_cb(lv_event_t *e)
{
    (void)e;
    if (g_cur_view == LOGIN_VIEW_HIST && g_hist_max_id > 0) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在加载更多...");
        start_list_job(0, 1, 1, 0, 0, g_hist_max_id, g_hist_view_at);
    } else if (g_cur_view == LOGIN_VIEW_FAV_VID && g_cur_fav_id > 0) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在加载更多...");
        start_list_job(3, 1, g_fav_vid_page + 1, 0, g_cur_fav_id, 0, 0);
    } else if (g_cur_view == LOGIN_VIEW_PGC) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在加载更多...");
        start_list_job(6, 1, g_pgc_page + 1, 0, (int64_t)g_pgc_type, 0, 0);
    } else if (g_cur_view == LOGIN_VIEW_FOLLOW) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "正在加载更多...");
        start_list_job(7, 1, g_flw_page + 1, 0, 0, 0, 0);
    }
}

static void pgc_type_toggle_cb(lv_event_t *e)
{
    (void)e;
    g_pgc_type = (g_pgc_type == 1) ? 2 : 1;
    g_pgc_cnt = 0;
    g_pgc_page = 1;
    g_list_has_more = 0;
    if (g_pgc_type_lbl) lv_label_set_text(g_pgc_type_lbl, (g_pgc_type == 2) ? "追剧" : "追番");
    if (g_list_scroll) {
        lv_obj_clean(g_list_scroll);
        add_scroll_empty_msg(g_list_scroll, "正在加载...");
    }
    start_list_job(6, 0, 1, 0, (int64_t)g_pgc_type, 0, 0);
}

static void open_remote_list_view(int view);

static void list_retry_cb(lv_event_t *e)
{
    (void)e;
    if (g_cur_view == LOGIN_VIEW_FAV_VID && g_cur_fav_id > 0) {
        g_fav_vid_page = 1;
        g_list_cnt = 0;
        g_list_has_more = 0;
        g_list_need_relogin = 0;
        if (g_list_hdr) lv_label_set_text(g_list_hdr, g_cur_fav_title[0] ? g_cur_fav_title : "收藏夹");
        if (g_list_scroll) {
            lv_obj_clean(g_list_scroll);
            add_scroll_empty_msg(g_list_scroll, "正在重新加载...");
        }
        start_list_job(3, 0, 1, 0, g_cur_fav_id, 0, 0);
        return;
    }
    open_remote_list_view(g_cur_view);
}

static void list_relogin_cb(lv_event_t *e)
{
    (void)e;
    stop_list_worker();
    stop_profile_worker();
    bs_auth_clear();
    g_user_mid = 0;
    g_list_need_relogin = 0;
    ui_show(PAGE_HOME);
    page_login_open_view(LOGIN_VIEW_INFO, 0);
}

static void add_list_err_actions(lv_obj_t *parent, int list_w, const char *err_msg)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    add_scroll_empty_msg(parent, err_msg);
    lv_obj_t *row = lv_obj_create(parent);
    th_style_panel_flat(row, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_size(row, list_w, m->barH + 6);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, m->pad, 0);

    int bw = g_list_need_relogin ? ((list_w - m->pad) / 2) : list_w;
    lv_obj_t *rb = lv_button_create(row);
    th_style_btn_compact(rb, TH_INFO, 4);
    lv_obj_set_size(rb, bw, m->barH + 2);
    lv_obj_t *rl = lv_label_create(rb);
    lv_label_set_text(rl, "点击重试");
    lv_obj_set_style_text_font(rl, fm, 0);
    lv_obj_set_style_text_color(rl, lv_color_white(), 0);
    lv_obj_center(rl);
    lv_obj_add_event_cb(rb, list_retry_cb, LV_EVENT_SHORT_CLICKED, NULL);

    if (g_list_need_relogin) {
        lv_obj_t *lb = lv_button_create(row);
        th_style_btn_compact(lb, TH_ACCENT, 4);
        lv_obj_set_size(lb, bw, m->barH + 2);
        lv_obj_t *ll = lv_label_create(lb);
        lv_label_set_text(ll, "重新扫码登录");
        lv_obj_set_style_text_font(ll, fm, 0);
        lv_obj_set_style_text_color(ll, lv_color_white(), 0);
        lv_obj_center(ll);
        lv_obj_add_event_cb(lb, list_relogin_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
}

static void populate_remote_list(const char *err_msg)
{
    if (!g_list_scroll) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_clean(g_list_scroll);
    lv_obj_scroll_to_y(g_list_scroll, 0, LV_ANIM_OFF);

    if (g_list_hdr) {
        if (err_msg && err_msg[0]) {
            lv_label_set_text(g_list_hdr, err_msg);
        } else if (g_cur_view == LOGIN_VIEW_HIST) {
            lv_label_set_text_fmt(g_list_hdr, "历史记录 (%d)", g_list_cnt);
        } else if (g_cur_view == LOGIN_VIEW_LATER) {
            lv_label_set_text_fmt(g_list_hdr, "稍后再看 (%d)", g_list_cnt);
        } else if (g_cur_view == LOGIN_VIEW_FAV_DIR) {
            lv_label_set_text_fmt(g_list_hdr, "我的收藏夹 (%d)", g_fav_dir_cnt);
        } else if (g_cur_view == LOGIN_VIEW_FAV_VID) {
            lv_label_set_text_fmt(g_list_hdr, "%s (%d)",
                                  g_cur_fav_title[0] ? g_cur_fav_title : "收藏夹", g_list_cnt);
        } else if (g_cur_view == LOGIN_VIEW_PGC) {
            lv_label_set_text_fmt(g_list_hdr, "%s (%d)", g_pgc_type == 2 ? "我的追剧" : "我的追番", g_pgc_cnt);
        } else if (g_cur_view == LOGIN_VIEW_FOLLOW) {
            lv_label_set_text_fmt(g_list_hdr, "我的关注 (%d)", g_flw_cnt);
        }
    }

    int list_w = lv_obj_get_width(g_list_scroll) - 8;
    if (list_w < m->navW * 2) list_w = m->navW * 2;

    if (g_cur_view == LOGIN_VIEW_PGC) {
        if (g_pgc_cnt == 0) {
            if (err_msg && err_msg[0]) add_list_err_actions(g_list_scroll, list_w, err_msg);
            else add_scroll_empty_msg(g_list_scroll, "暂无追番/追剧");
            return;
        }
        for (int i = 0; i < g_pgc_cnt; ++i) {
            char line[256];
            snprintf(line, sizeof line, "%s · %s",
                     g_pgc_items[i].title,
                     g_pgc_items[i].progress[0] ? g_pgc_items[i].progress
                                                : (g_pgc_items[i].index_show[0] ? g_pgc_items[i].index_show : "点击观看"));
            add_list_row_btn(g_list_scroll, list_w, line, list_open_item_cb, NULL, i);
        }
        if (g_list_has_more && g_pgc_cnt < LOGIN_MAX_LIST) {
            lv_obj_t *mb = lv_button_create(g_list_scroll);
            th_style_btn_compact(mb, TH_BORDER, 4);
            lv_obj_set_size(mb, list_w, m->barH);
            lv_obj_t *ml = lv_label_create(mb);
            lv_label_set_text(ml, "加载更多");
            lv_obj_set_style_text_font(ml, fm, 0);
            lv_obj_set_style_text_color(ml, lv_color_white(), 0);
            lv_obj_center(ml);
            lv_obj_add_event_cb(mb, list_more_cb, LV_EVENT_SHORT_CLICKED, NULL);
        }
        return;
    }

    if (g_cur_view == LOGIN_VIEW_FOLLOW) {
        if (g_flw_cnt == 0) {
            if (err_msg && err_msg[0]) add_list_err_actions(g_list_scroll, list_w, err_msg);
            else add_scroll_empty_msg(g_list_scroll, "暂无关注 UP");
            return;
        }
        for (int i = 0; i < g_flw_cnt; ++i) {
            char line[224];
            snprintf(line, sizeof line, "%s · %s",
                     g_flw_items[i].uname, g_flw_items[i].sign[0] ? g_flw_items[i].sign : "进入空间");
            add_list_row_btn_lbl(g_list_scroll, list_w, line, list_open_item_cb, list_del_item_cb, "取关", i);
        }
        if (g_list_has_more && g_flw_cnt < LOGIN_MAX_LIST) {
            lv_obj_t *mb = lv_button_create(g_list_scroll);
            th_style_btn_compact(mb, TH_BORDER, 4);
            lv_obj_set_size(mb, list_w, m->barH);
            lv_obj_t *ml = lv_label_create(mb);
            lv_label_set_text(ml, "加载更多");
            lv_obj_set_style_text_font(ml, fm, 0);
            lv_obj_set_style_text_color(ml, lv_color_white(), 0);
            lv_obj_center(ml);
            lv_obj_add_event_cb(mb, list_more_cb, LV_EVENT_SHORT_CLICKED, NULL);
        }
        return;
    }

    if (g_cur_view == LOGIN_VIEW_FAV_DIR) {
        if (g_fav_dir_cnt == 0) {
            if (err_msg && err_msg[0]) add_list_err_actions(g_list_scroll, list_w, err_msg);
            else add_scroll_empty_msg(g_list_scroll, "暂无收藏夹");
            return;
        }
        for (int i = 0; i < g_fav_dir_cnt; ++i) {
            char line[160];
            snprintf(line, sizeof line, "%s (%d)", g_fav_dirs[i].title, g_fav_dirs[i].media_count);
            add_list_row_btn(g_list_scroll, list_w, line, list_open_item_cb, NULL, i);
        }
        return;
    }

    if (g_list_cnt == 0) {
        if (err_msg && err_msg[0]) add_list_err_actions(g_list_scroll, list_w, err_msg);
        else add_scroll_empty_msg(g_list_scroll, "列表为空");
        return;
    }
    int can_del = (g_cur_view == LOGIN_VIEW_LATER || g_cur_view == LOGIN_VIEW_FAV_VID);
    for (int i = 0; i < g_list_cnt; ++i) {
        char line[256];
        if (g_cur_view == LOGIN_VIEW_HIST && g_list_items[i].progress_s > 0) {
            int pm = g_list_items[i].progress_s / 60;
            int ps = g_list_items[i].progress_s % 60;
            snprintf(line, sizeof line, "%s · %s [%02d:%02d]",
                     g_list_items[i].title, g_list_items[i].up[0] ? g_list_items[i].up : "UP", pm, ps);
        } else {
            snprintf(line, sizeof line, "%s · %s",
                     g_list_items[i].title, g_list_items[i].up[0] ? g_list_items[i].up : "UP");
        }
        add_list_row_btn(g_list_scroll, list_w, line, list_open_item_cb,
                         can_del ? list_del_item_cb : NULL, i);
    }

    if (g_list_has_more && g_list_cnt < LOGIN_MAX_LIST) {
        lv_obj_t *mb = lv_button_create(g_list_scroll);
        th_style_btn_compact(mb, TH_BORDER, 4);
        lv_obj_set_size(mb, list_w, m->barH);
        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text(ml, "加载更多");
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, lv_color_white(), 0);
        lv_obj_center(ml);
        lv_obj_add_event_cb(mb, list_more_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
}

static void open_remote_list_view(int view)
{
    g_list_cnt = 0;
    g_list_has_more = 0;
    g_hist_max_id = 0;
    g_hist_view_at = 0;
    g_fav_dir_cnt = 0;
    login_switch_view(view);
    if (g_list_scroll) {
        lv_obj_clean(g_list_scroll);
        add_scroll_empty_msg(g_list_scroll, "正在从 B 站拉取列表...");
    }
    if (view == LOGIN_VIEW_HIST) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "历史记录");
        start_list_job(0, 0, 1, 0, 0, 0, 0);
    } else if (view == LOGIN_VIEW_LATER) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "稍后再看");
        start_list_job(1, 0, 1, 0, 0, 0, 0);
    } else if (view == LOGIN_VIEW_FAV_DIR) {
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "我的收藏夹");
        start_list_job(2, 0, 1, 0, 0, 0, 0);
    } else if (view == LOGIN_VIEW_PGC) {
        g_pgc_cnt = 0;
        g_pgc_page = 1;
        if (g_list_hdr) lv_label_set_text(g_list_hdr, g_pgc_type == 2 ? "我的追剧" : "我的追番");
        start_list_job(6, 0, 1, 0, (int64_t)g_pgc_type, 0, 0);
    } else if (view == LOGIN_VIEW_FOLLOW) {
        g_flw_cnt = 0;
        g_flw_page = 1;
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "我的关注");
        start_list_job(7, 0, 1, 0, 0, 0, 0);
    }
}

static void open_remote_list_cb(lv_event_t *e)
{
    int view = (int)(intptr_t)lv_event_get_user_data(e);
    if (!bs_auth_is_login()) {
        if (g_status_lbl) lv_label_set_text(g_status_lbl, "请先使用哔哩哔哩 App 扫码登录");
        return;
    }
    g_direct_entry = 0;
    open_remote_list_view(view);
}

static void close_list_cb(lv_event_t *e)
{
    (void)e;
    if (g_cur_view == LOGIN_VIEW_FAV_VID) {
        login_switch_view(LOGIN_VIEW_FAV_DIR);
        if (g_list_hdr) lv_label_set_text(g_list_hdr, "我的收藏夹");
        if (g_fav_dir_cnt > 0) {
            populate_remote_list(NULL);
        } else {
            start_list_job(2, 0, 1, 0, 0, 0, 0);
        }
        return;
    }
    stop_list_worker();
    if (g_direct_entry) {
        ui_show(PAGE_HOME);
        return;
    }
    login_switch_view(LOGIN_VIEW_INFO);
}

static void cache_play_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!g_cache_items || idx < 0 || idx >= g_cache_cnt) return;

    if (g_cache_items[idx].status == CS_ST_PARTIAL || g_cache_items[idx].status == CS_ST_FAILED) {
        app_ctrl_cache_resume_item(g_cache_items[idx].bvid, g_cache_items[idx].cid,
                                   g_cache_items[idx].title, g_cache_items[idx].up);
        populate_cache_list();
        return;
    }
    if (g_cache_items[idx].status != CS_ST_DONE) {
        return;
    }

    AppQueueItem *q = (AppQueueItem *)calloc((size_t)g_cache_cnt, sizeof *q);
    if (!q) return;
    int qn = 0, target = 0;
    for (int i = 0; i < g_cache_cnt; ++i) {
        if (g_cache_items[i].status != CS_ST_DONE) continue;
        if (i == idx) target = qn;
        snprintf(q[qn].bvid, sizeof q[qn].bvid, "%s", g_cache_items[i].bvid);
        q[qn].cid = g_cache_items[i].cid;
        q[qn].dur_s = (int)(g_cache_items[i].dur_ms / 1000LL);
        q[qn].offline = 1;
        snprintf(q[qn].title, sizeof q[qn].title, "%s", g_cache_items[i].title);
        snprintf(q[qn].up, sizeof q[qn].up, "%s", g_cache_items[i].up[0] ? g_cache_items[i].up : "离线缓存");
        qn++;
    }
    if (qn > 0) app_ctrl_set_play_queue(q, qn, target, 3);
    free(q);
}

static void cache_more_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    g_cache_show_limit += LOGIN_CACHE_PAGE_SZ;
    if (g_cache_show_limit > LOGIN_MAX_CACHE) g_cache_show_limit = LOGIN_MAX_CACHE;
    populate_cache_list();
}

static void cache_del_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!g_cache_items || idx < 0 || idx >= g_cache_cnt) return;
    cs_delete_task(g_cache_items[idx].bvid, g_cache_items[idx].cid);
    populate_cache_list();
    if (bs_auth_is_login()) {
        BsUserInfo info;
        apply_profile_to_ui(bs_auth_cached_profile(&info) == 0 ? &info : NULL);
    }
}

static void set_cache_clr_btn_state(int confirming)
{
    g_cache_clr_confirm = confirming ? 1 : 0;
    if (g_cache_clr_btn) {
        lv_obj_set_style_bg_color(g_cache_clr_btn, th_color(confirming ? TH_ACCENT : TH_BORDER), 0);
    }
    if (g_cache_clr_lbl) {
        lv_label_set_text(g_cache_clr_lbl, confirming ? "确认?" : "清空");
        lv_obj_set_style_text_color(g_cache_clr_lbl,
                                    confirming ? lv_color_white() : th_color(TH_ACCENT), 0);
    }
}

static void format_quota_btn_normal(int64_t quota_mb)
{
    if (!g_cache_quota_lbl) return;
    if (quota_mb <= 0) {
        int64_t qb = cs_get_quota_bytes();
        if (qb <= 0) qb = 500LL * 1024LL * 1024LL;
        quota_mb = qb / (1024LL * 1024LL);
    }
    if (quota_mb >= 1024 && (quota_mb % 1024) == 0) {
        lv_label_set_text_fmt(g_cache_quota_lbl, "配额 %lldG", (long long)(quota_mb / 1024));
    } else {
        lv_label_set_text_fmt(g_cache_quota_lbl, "配额 %lldM", (long long)quota_mb);
    }
}

static void set_cache_quota_btn_state(int confirming, int64_t next_mb, int will_evict)
{
    g_cache_quota_confirm = confirming ? 1 : 0;
    if (!confirming) {
        g_cache_quota_tick = 0;
        if (g_cache_quota_btn) {
            lv_obj_set_style_bg_color(g_cache_quota_btn, th_color(TH_BORDER), 0);
        }
        format_quota_btn_normal(0);
        if (g_cache_quota_lbl) {
            lv_obj_set_style_text_color(g_cache_quota_lbl, lv_color_white(), 0);
        }
        return;
    }

    g_cache_quota_tick = lv_tick_get();
    if (g_cache_quota_btn) {
        lv_obj_set_style_bg_color(g_cache_quota_btn, th_color(will_evict ? TH_ACCENT : TH_INFO), 0);
    }
    if (g_cache_quota_lbl) {
        lv_obj_set_style_text_color(g_cache_quota_lbl, lv_color_white(), 0);
        if (next_mb >= 1024 && (next_mb % 1024) == 0) {
            lv_label_set_text_fmt(g_cache_quota_lbl,
                                  will_evict ? "降%lldG删" : "改%lldG?",
                                  (long long)(next_mb / 1024));
        } else {
            lv_label_set_text_fmt(g_cache_quota_lbl,
                                  will_evict ? "降%lldM删" : "改%lldM?",
                                  (long long)next_mb);
        }
    }
}

static void cache_quota_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    if (g_cache_clr_confirm) set_cache_clr_btn_state(0);

    if (g_cache_quota_confirm && lv_tick_elaps(g_cache_quota_tick) < 4000u) {
        set_cache_quota_btn_state(0, 0, 0);
        app_ctrl_cycle_cache_quota();
        populate_cache_list();
        if (bs_auth_is_login()) {
            BsUserInfo info;
            apply_profile_to_ui(bs_auth_cached_profile(&info) == 0 ? &info : NULL);
        }
        return;
    }

    int64_t next_mb = app_ctrl_next_cache_quota_mb();
    int will_evict = (next_mb * 1024LL * 1024LL < cs_total_bytes());
    set_cache_quota_btn_state(1, next_mb, will_evict);
}

static void cache_clear_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    if (g_cache_quota_confirm) set_cache_quota_btn_state(0, 0, 0);

    if (g_cache_clr_confirm && lv_tick_elaps(g_cache_clr_tick) < 3000u) {
        set_cache_clr_btn_state(0);
        app_ctrl_clear_all_cache();
        populate_cache_list();
        if (bs_auth_is_login()) {
            BsUserInfo info;
            apply_profile_to_ui(bs_auth_cached_profile(&info) == 0 ? &info : NULL);
        }
        return;
    }
    set_cache_clr_btn_state(1);
    g_cache_clr_tick = lv_tick_get();
}

static void cache_list_scroll_cb(lv_event_t *e)
{
    (void)e;
    if (g_cache_quota_confirm) set_cache_quota_btn_state(0, 0, 0);
    if (g_cache_clr_confirm) set_cache_clr_btn_state(0);
}

static void populate_cache_list(void)
{
    if (!g_cache_list) return;
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    int32_t prev_sy = lv_obj_get_scroll_y(g_cache_list);
    lv_obj_clean(g_cache_list);

    CacheTaskInfo *items = ensure_cache_items();
    g_cache_cnt = items ? cs_list_tasks(items, LOGIN_MAX_CACHE) : 0;
    if (g_cache_cnt < 0) g_cache_cnt = 0;

    int64_t live_delta = 0;
    for (int i = 0; i < g_cache_cnt; ++i) {
        if (g_cache_items[i].status == CS_ST_DOWNLOADING || g_cache_items[i].status == CS_ST_QUEUED) {
            int64_t ld = 0, lt = 0;
            if (app_ctrl_cache_live_progress(g_cache_items[i].bvid, g_cache_items[i].cid, &ld, &lt)) {
                g_cache_items[i].status = CS_ST_DOWNLOADING;
                if (ld > g_cache_items[i].bytes) {
                    live_delta += (ld - g_cache_items[i].bytes);
                    g_cache_items[i].bytes = ld;
                }
                if (lt > 0) g_cache_items[i].total_bytes = lt;
            }
        }
    }

    int64_t used_bytes = cs_total_bytes() + live_delta;
    int64_t quota_bytes = cs_get_quota_bytes();
    if (quota_bytes <= 0) quota_bytes = 500LL * 1024LL * 1024LL;
    double used_mb = (double)used_bytes / (1024.0 * 1024.0);
    int64_t quota_mb = quota_bytes / (1024LL * 1024LL);

    if (g_cache_hdr) {
        lv_label_set_text_fmt(g_cache_hdr, "离线缓存 · %d 个", g_cache_cnt);
    }
    if (g_cache_quota_lbl && !g_cache_quota_confirm) {
        format_quota_btn_normal(quota_mb);
    }
    if (g_cache_stat_lbl) {
        char sbuf[48];
        snprintf(sbuf, sizeof sbuf, "%.1f / %lld MB", used_mb, (long long)quota_mb);
        lv_label_set_text(g_cache_stat_lbl, sbuf);
    }
    if (g_cache_bar_fill && g_cache_bar_w > 0) {
        int fw = (int)((used_bytes * (int64_t)g_cache_bar_w) / quota_bytes);
        if (used_bytes > 0 && fw < 4) fw = 4;
        if (fw > g_cache_bar_w) fw = g_cache_bar_w;
        if (fw < 0) fw = 0;
        lv_obj_set_width(g_cache_bar_fill, fw);
        int warn = (used_bytes * 100LL >= quota_bytes * 80LL);
        lv_obj_set_style_bg_color(g_cache_bar_fill, th_color(warn ? TH_ACCENT : TH_INFO), 0);
    }

    g_cache_has_active = 0;
    if (g_cache_cnt == 0) {
        lv_obj_t *box = lv_obj_create(g_cache_list);
        th_style_panel_flat(box, TH_BG, 6, m->pad);
        lv_obj_set_size(box, LV_PCT(100), lv_obj_get_height(g_cache_list) > 60 ? lv_obj_get_height(g_cache_list) - 4 : 76);
        lv_obj_set_style_border_color(box, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(box, 1, 0);

        lv_obj_t *t1 = lv_label_create(box);
        lv_label_set_text(t1, "暂无离线缓存视频");
        lv_obj_set_style_text_font(t1, fb, 0);
        lv_obj_set_style_text_color(t1, lv_color_white(), 0);
        lv_obj_align(t1, LV_ALIGN_CENTER, 0, -(m->fontMeta / 2 + 4));

        lv_obj_t *t2 = lv_label_create(box);
        lv_label_set_text(t2, "在视频播放页点击「缓存」即可下载 360P 离线观看");
        lv_obj_set_style_text_font(t2, fm, 0);
        lv_obj_set_style_text_color(t2, lv_color_hex(0x9BA1B0u), 0);
        lv_obj_align(t2, LV_ALIGN_CENTER, 0, m->fontBody / 2 + 4);
        return;
    }

    int list_w = lv_obj_get_width(g_cache_list);
    if (list_w <= 0) {
        lv_obj_update_layout(g_cache_list);
        list_w = lv_obj_get_width(g_cache_list);
    }
    list_w -= 8;
    if (list_w < m->navW * 4) list_w = m->navW * 4;

    int del_w = m->navW;
    int pb_w = list_w - del_w - 14;
    int row_h = m->fontBody + m->fontMeta + m->pad * 2 + 4;
    int badge_w = m->navW + 6;
    int badge_h = m->fontMeta + 5;

    for (int i = 0; i < g_cache_cnt; ++i) {
        if (g_cache_items[i].status == CS_ST_DOWNLOADING || g_cache_items[i].status == CS_ST_QUEUED) {
            g_cache_has_active = 1;
            break;
        }
    }
    int show_n = g_cache_cnt < g_cache_show_limit ? g_cache_cnt : g_cache_show_limit;
    for (int i = 0; i < show_n; ++i) {
        int st = g_cache_items[i].status;

        uint32_t st_col = th_rgb(TH_INFO);
        uint32_t pill_bg = 0x162936u;
        char badge_txt[24];
        if (st == CS_ST_DONE) {
            st_col = 0x46D160u;
            pill_bg = 0x152E1Eu;
            snprintf(badge_txt, sizeof badge_txt, "已存");
        } else if (st == CS_ST_DOWNLOADING) {
            st_col = th_rgb(TH_INFO);
            pill_bg = 0x162936u;
            if (g_cache_items[i].total_bytes > 0) {
                int pct = (int)((g_cache_items[i].bytes * 100LL) / g_cache_items[i].total_bytes);
                if (pct < 0) pct = 0;
                if (pct > 99) pct = 99;
                snprintf(badge_txt, sizeof badge_txt, "下载 %d%%", pct);
            } else if (g_cache_items[i].bytes > 0) {
                snprintf(badge_txt, sizeof badge_txt, "%.1fM",
                         (double)g_cache_items[i].bytes / (1024.0 * 1024.0));
            } else {
                snprintf(badge_txt, sizeof badge_txt, "下载中");
            }
        } else if (st == CS_ST_QUEUED) {
            st_col = th_rgb(TH_INFO);
            pill_bg = 0x162936u;
            snprintf(badge_txt, sizeof badge_txt, "排队中");
        } else if (st == CS_ST_PARTIAL) {
            st_col = 0xF5A623u;
            pill_bg = 0x332412u;
            snprintf(badge_txt, sizeof badge_txt, "点续传");
        } else {
            st_col = th_rgb(TH_ACCENT);
            pill_bg = 0x361824u;
            snprintf(badge_txt, sizeof badge_txt, "重试");
        }

        lv_obj_t *row = lv_obj_create(g_cache_list);
        th_style_panel_flat(row, TH_BG, 6, 0);
        lv_obj_set_size(row, list_w, row_h);
        lv_obj_set_style_border_color(row, th_color(TH_BORDER), 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_clip_corner(row, true, 0);

        lv_obj_t *bar = lv_obj_create(row);
        th_style_panel_flat(bar, TH_INFO, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(st_col), 0);
        lv_obj_set_pos(bar, 0, 0);
        lv_obj_set_size(bar, 3, row_h);
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *pb = lv_button_create(row);
        th_style_btn_compact(pb, TH_BG, 4);
        lv_obj_set_style_pad_all(pb, 0, 0);
        lv_obj_set_pos(pb, 5, 1);
        lv_obj_set_size(pb, pb_w, row_h - 2);
        lv_obj_add_event_cb(pb, cache_play_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *pill = lv_obj_create(pb);
        th_style_panel_flat(pill, TH_BG, 3, 0);
        lv_obj_set_style_bg_color(pill, lv_color_hex(pill_bg), 0);
        lv_obj_set_pos(pill, 4, 4);
        lv_obj_set_size(pill, badge_w, badge_h);
        lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *plbl = lv_label_create(pill);
        lv_label_set_text(plbl, badge_txt);
        lv_obj_set_style_text_font(plbl, fm, 0);
        lv_obj_set_style_text_color(plbl, lv_color_hex(st_col), 0);
        lv_obj_center(plbl);

        lv_obj_t *tlbl = lv_label_create(pb);
        lv_label_set_text(tlbl, g_cache_items[i].title[0] ? g_cache_items[i].title : g_cache_items[i].bvid);
        lv_obj_set_pos(tlbl, badge_w + 10, 4);
        lv_obj_set_width(tlbl, pb_w - badge_w - 14);
        lv_label_set_long_mode(tlbl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(tlbl, fb, 0);
        lv_obj_set_style_text_color(tlbl, lv_color_white(), 0);

        char mb_str[40];
        double mb = (double)g_cache_items[i].bytes / (1024.0 * 1024.0);
        if (g_cache_items[i].total_bytes > 0 && st != CS_ST_DONE) {
            double tmb = (double)g_cache_items[i].total_bytes / (1024.0 * 1024.0);
            snprintf(mb_str, sizeof mb_str, "%.1f / %.1f MB", mb, tmb);
        } else {
            snprintf(mb_str, sizeof mb_str, "%.1f MB", mb);
        }
        char meta[128];
        const char *up = g_cache_items[i].up[0] ? g_cache_items[i].up : "离线缓存";
        int ds = (int)(g_cache_items[i].dur_ms / 1000LL);
        if (ds > 0) {
            snprintf(meta, sizeof meta, "%s  ·  %02d:%02d  ·  %s", up, ds / 60, ds % 60, mb_str);
        } else {
            snprintf(meta, sizeof meta, "%s  ·  %s", up, mb_str);
        }

        lv_obj_t *mlbl = lv_label_create(pb);
        lv_label_set_text(mlbl, meta);
        lv_obj_set_pos(mlbl, 4, m->fontBody + 10);
        lv_obj_set_width(mlbl, pb_w - 8);
        lv_label_set_long_mode(mlbl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(mlbl, fm, 0);
        lv_obj_set_style_text_color(mlbl, lv_color_hex(0x9BA1B0u), 0);

        if ((st == CS_ST_DOWNLOADING || st == CS_ST_PARTIAL) && g_cache_items[i].total_bytes > 0) {
            int p_len = (int)((g_cache_items[i].bytes * (int64_t)(pb_w - 8)) / g_cache_items[i].total_bytes);
            if (p_len < 2) p_len = 2;
            if (p_len > pb_w - 8) p_len = pb_w - 8;
            lv_obj_t *ptrk = lv_obj_create(pb);
            th_style_panel_flat(ptrk, TH_BORDER, 1, 0);
            lv_obj_set_pos(ptrk, 4, row_h - 6);
            lv_obj_set_size(ptrk, pb_w - 8, 3);
            lv_obj_remove_flag(ptrk, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_t *pfil = lv_obj_create(ptrk);
            th_style_panel_flat(pfil, TH_INFO, 1, 0);
            lv_obj_set_pos(pfil, 0, 0);
            lv_obj_set_size(pfil, p_len, 3);
            lv_obj_remove_flag(pfil, LV_OBJ_FLAG_CLICKABLE);
        }

        lv_obj_t *db = lv_button_create(row);
        th_style_btn_compact(db, TH_BORDER, 4);
        lv_obj_set_size(db, del_w, row_h - 14);
        lv_obj_align(db, LV_ALIGN_RIGHT_MID, -6, 0);
        lv_obj_t *dl = lv_label_create(db);
        lv_label_set_text(dl, "删除");
        lv_obj_set_style_text_font(dl, fm, 0);
        lv_obj_set_style_text_color(dl, th_color(TH_ACCENT), 0);
        lv_obj_center(dl);
        lv_obj_add_event_cb(db, cache_del_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
    if (g_cache_cnt > show_n) {
        lv_obj_t *mb = lv_button_create(g_cache_list);
        th_style_btn_compact(mb, TH_BORDER, 4);
        lv_obj_set_size(mb, list_w, m->barH + 4);
        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text_fmt(ml, "显示更多（剩余 %d 个）", g_cache_cnt - show_n);
        lv_obj_set_style_text_font(ml, fm, 0);
        lv_obj_set_style_text_color(ml, th_color(TH_INFO), 0);
        lv_obj_center(ml);
        lv_obj_add_event_cb(mb, cache_more_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
    if (prev_sy > 0) {
        lv_obj_scroll_to_y(g_cache_list, prev_sy, LV_ANIM_OFF);
    }
}

static void open_cache_view(void)
{
    g_cache_show_limit = LOGIN_CACHE_PAGE_SZ;
    set_cache_clr_btn_state(0);
    set_cache_quota_btn_state(0, 0, 0);
    g_cache_poll_tick = lv_tick_get();
    login_switch_view(LOGIN_VIEW_CACHE);
    populate_cache_list();
}

static void close_cache_cb(lv_event_t *e)
{
    (void)e;
    set_cache_clr_btn_state(0);
    set_cache_quota_btn_state(0, 0, 0);
    if (g_direct_entry) {
        ui_show(PAGE_HOME);
        return;
    }
    login_switch_view(LOGIN_VIEW_INFO);
}

static void refresh_or_logout_cb(lv_event_t *e)
{
    (void)e;
    if (bs_auth_is_login()) {
        stop_profile_worker();
        stop_list_worker();
        bs_auth_logout();
        g_user_mid = 0;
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

static void open_about_cb(lv_event_t *e)
{
    (void)e;
    login_switch_view(LOGIN_VIEW_ABOUT);
}

static void close_about_cb(lv_event_t *e)
{
    (void)e;
    if (g_direct_entry && g_full_mode) {
        ui_show(PAGE_HOME);
        return;
    }
    login_switch_view(LOGIN_VIEW_INFO);
}

static void set_settings_msg(const char *msg)
{
    snprintf(g_set_toast, sizeof g_set_toast, "%s", msg ? msg : "");
    if (g_set_msg_lbl) {
        lv_label_set_text(g_set_msg_lbl, g_set_toast);
    }
}

static void open_settings_cb(lv_event_t *e)
{
    (void)e;
    g_set_confirm_op = 0;
    g_set_confirm_tick = 0;
    set_settings_msg("");
    login_switch_view(LOGIN_VIEW_SETTINGS);
    populate_settings_view();
}

static void close_settings_cb(lv_event_t *e)
{
    (void)e;
    g_set_confirm_op = 0;
    g_set_confirm_tick = 0;
    if (g_direct_entry && g_full_mode) {
        ui_show(PAGE_HOME);
        return;
    }
    login_switch_view(LOGIN_VIEW_INFO);
}

static void settings_action_cb(lv_event_t *e)
{
    lv_indev_t *ind = lv_indev_active();
    if (ind && lv_indev_get_scroll_obj(ind) != NULL) return;
    int act = (int)(intptr_t)lv_event_get_user_data(e);

    if (act == 1) {
        app_ctrl_cycle_loop_mode();
        g_set_confirm_op = 0;
    } else if (act == 2) {
        app_ctrl_cycle_default_cinema_mode();
        g_set_confirm_op = 0;
    } else if (act == 3) {
        app_ctrl_cycle_default_speed();
        g_set_confirm_op = 0;
    } else if (act == 4) {
        app_ctrl_toggle_default_danmaku();
        g_set_confirm_op = 0;
    } else if (act == 5) {
        app_ctrl_cycle_dm_opacity();
        g_set_confirm_op = 0;
    } else if (act == 6) {
        app_ctrl_cycle_dm_tracks();
        g_set_confirm_op = 0;
    } else if (act == 7) {
        app_ctrl_cycle_dm_speed();
        g_set_confirm_op = 0;
    } else if (act == 8) {
        app_ctrl_cycle_dm_font();
        g_set_confirm_op = 0;
    } else if (act == 9) {
        int64_t next_mb = app_ctrl_next_cache_quota_mb();
        int will_evict = (next_mb * 1024LL * 1024LL < cs_total_bytes());
        if (will_evict && !(g_set_confirm_op == 5 && lv_tick_elaps(g_set_confirm_tick) < 3500u)) {
            g_set_confirm_op = 5;
            g_set_confirm_tick = lv_tick_get();
            set_settings_msg("降低配额会清理旧缓存，再点一次确认");
        } else {
            g_set_confirm_op = 0;
            app_ctrl_cycle_cache_quota();
            set_settings_msg("已更新离线缓存配额");
        }
    } else if (act == 10) {
        if (g_set_confirm_op == 1 && lv_tick_elaps(g_set_confirm_tick) < 3500u) {
            g_set_confirm_op = 0;
            app_ctrl_search_history_clear();
            set_settings_msg("已清空搜索历史");
        } else {
            g_set_confirm_op = 1;
            g_set_confirm_tick = lv_tick_get();
            set_settings_msg("再点一次确认清空搜索历史");
        }
    } else if (act == 11) {
        if (g_set_confirm_op == 2 && lv_tick_elaps(g_set_confirm_tick) < 3500u) {
            g_set_confirm_op = 0;
            app_ctrl_clear_progress();
            set_settings_msg("已清空本地观看进度");
        } else {
            g_set_confirm_op = 2;
            g_set_confirm_tick = lv_tick_get();
            set_settings_msg("再点一次确认清空观看进度");
        }
    } else if (act == 12) {
        if (g_set_confirm_op == 3 && lv_tick_elaps(g_set_confirm_tick) < 3500u) {
            g_set_confirm_op = 0;
            app_ctrl_clear_all_cache();
            if (bs_auth_is_login()) {
                BsUserInfo info;
                apply_profile_to_ui(bs_auth_cached_profile(&info) == 0 ? &info : NULL);
            }
            set_settings_msg("已清空全部离线缓存");
        } else {
            g_set_confirm_op = 3;
            g_set_confirm_tick = lv_tick_get();
            set_settings_msg("再点一次确认清空全部离线缓存");
        }
    } else if (act == 13) {
        g_set_confirm_op = 0;
        set_settings_msg("正在呼出输入法，可粘贴 SESSDATA=...");
        app_ctrl_open_cookie_ime();
        return;
    } else if (act == 14) {
        g_set_confirm_op = 0;
        set_settings_msg("正在导入 /userdisk/bilipen/cookie.txt...");
        start_cookie_job(1, NULL);
        return;
    } else if (act == 15) {
        if (g_set_confirm_op == 4 && lv_tick_elaps(g_set_confirm_tick) < 3500u) {
            g_set_confirm_op = 0;
            app_ctrl_dislike_clear();
            set_settings_msg("已清空不感兴趣屏蔽列表");
        } else {
            g_set_confirm_op = 4;
            g_set_confirm_tick = lv_tick_get();
            set_settings_msg("再点一次确认清空屏蔽列表");
        }
    } else if (act == 16) {
        g_set_confirm_op = 0;
        set_settings_msg("已刷新音频路由状态");
    }

    populate_settings_view();
}

static void add_set_section(lv_obj_t *scroll, int list_w, const char *title)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);
    lv_obj_t *lbl = lv_label_create(scroll);
    lv_label_set_text(lbl, title);
    lv_obj_set_width(lbl, list_w);
    lv_obj_set_style_text_font(lbl, fm, 0);
    lv_obj_set_style_text_color(lbl, th_color(TH_INFO), 0);
    lv_obj_set_style_pad_top(lbl, 4, 0);
}

static void add_set_row(lv_obj_t *scroll, int list_w, const char *title, const char *btn_txt,
                        int accent_btn, int action_id)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fb = fa_get(m->fontBody);
    const lv_font_t *fm = fa_get(m->fontMeta);
    int row_h = m->barH + 6;
    int btn_w = lm_clampi(list_w * 28 / 100, 82, 156);

    lv_obj_t *row = lv_obj_create(scroll);
    th_style_panel_flat(row, TH_BG, 5, 0);
    lv_obj_set_size(row, list_w, row_h);
    lv_obj_set_style_border_color(row, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(row, 1, 0);

    lv_obj_t *tl = lv_label_create(row);
    lv_label_set_text(tl, title);
    lv_obj_set_width(tl, list_w - btn_w - 16);
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(tl, fb, 0);
    lv_obj_set_style_text_color(tl, lv_color_white(), 0);
    lv_obj_align(tl, LV_ALIGN_LEFT_MID, 6, 0);

    lv_obj_t *btn = lv_button_create(row);
    th_style_btn_compact(btn, accent_btn == 2 ? TH_ACCENT : (accent_btn == 1 ? TH_INFO : TH_BORDER), 4);
    lv_obj_set_size(btn, btn_w, row_h - 8);
    lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -4, 0);
    lv_obj_t *bl = lv_label_create(btn);
    lv_label_set_text(bl, btn_txt);
    lv_obj_set_style_text_font(bl, fm, 0);
    lv_obj_set_style_text_color(bl, lv_color_white(), 0);
    lv_obj_center(bl);
    lv_obj_add_event_cb(btn, settings_action_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)action_id);
}

static void populate_settings_view(void)
{
    if (!g_set_scroll) return;
    const LayoutMetrics *m = lm_get();
    int32_t prev_sy = lv_obj_get_scroll_y(g_set_scroll);
    lv_obj_clean(g_set_scroll);

    int list_w = lv_obj_get_width(g_set_scroll);
    if (list_w <= 0) {
        lv_obj_update_layout(g_set_scroll);
        list_w = lv_obj_get_width(g_set_scroll);
    }
    list_w -= 8;
    if (list_w < m->navW * 4) list_w = m->navW * 4;

    AppPrefs prefs;
    app_ctrl_get_prefs(&prefs);
    DmConfig dmc;
    dm_get_config(&dmc);

    static const char *k_loop_txt[3] = { "顺序连播", "单曲循环", "播完停止" };
    static const char *k_cin_txt[3]  = { "适应", "裁切", "拉伸" };
    static const char *k_spd_txt[5]  = { "1.0x", "1.25x", "1.5x", "2.0x", "0.75x" };

    add_set_section(g_set_scroll, list_w, "播放设置");
    add_set_row(g_set_scroll, list_w, "默认连播模式", k_loop_txt[prefs.loop_mode % 3], 1, 1);
    add_set_row(g_set_scroll, list_w, "默认全屏比例", k_cin_txt[prefs.cinema_mode % 3], 1, 2);
    add_set_row(g_set_scroll, list_w, "默认播放倍速", k_spd_txt[prefs.speed_idx % 5], 1, 3);
    add_set_row(g_set_scroll, list_w, "默认开启弹幕", prefs.dm_default_on ? "开启" : "关闭",
                prefs.dm_default_on ? 1 : 0, 4);

    add_set_section(g_set_scroll, list_w, "弹幕设置");
    char dm_opa[24], dm_trk[24], dm_spd[24];
    snprintf(dm_opa, sizeof dm_opa, "%d%%", dmc.opacity_pct);
    snprintf(dm_trk, sizeof dm_trk, "%d 行", dmc.max_tracks > 0 ? dmc.max_tracks : 4);
    snprintf(dm_spd, sizeof dm_spd, "%s %d%%",
             dmc.speed_pct < 90 ? "慢" : (dmc.speed_pct > 110 ? "快" : "中"), dmc.speed_pct);
    const char *dm_fnt = (dmc.font_delta < 0) ? "小字号" : ((dmc.font_delta > 0) ? "大字号" : "标准");
    add_set_row(g_set_scroll, list_w, "弹幕透明度", dm_opa, 0, 5);
    add_set_row(g_set_scroll, list_w, "弹幕最大行数", dm_trk, 0, 6);
    add_set_row(g_set_scroll, list_w, "弹幕滚动速度", dm_spd, 0, 7);
    add_set_row(g_set_scroll, list_w, "弹幕字号大小", dm_fnt, 0, 8);

    add_set_section(g_set_scroll, list_w, "缓存与清理");
    int64_t qmb = cs_get_quota_bytes() / (1024LL * 1024LL);
    char qtxt[32];
    if (g_set_confirm_op == 5) {
        snprintf(qtxt, sizeof qtxt, "确认降额?");
    } else if (qmb >= 1024 && (qmb % 1024) == 0) {
        snprintf(qtxt, sizeof qtxt, "%lldG (切换)", (long long)(qmb / 1024));
    } else {
        snprintf(qtxt, sizeof qtxt, "%lldM (切换)", (long long)qmb);
    }
    add_set_row(g_set_scroll, list_w, "离线缓存配额", qtxt, g_set_confirm_op == 5 ? 2 : 0, 9);
    add_set_row(g_set_scroll, list_w, "清空搜索历史", g_set_confirm_op == 1 ? "确认清空?" : "清空",
                g_set_confirm_op == 1 ? 2 : 0, 10);
    add_set_row(g_set_scroll, list_w, "清空本地观看进度", g_set_confirm_op == 2 ? "确认清空?" : "清空",
                g_set_confirm_op == 2 ? 2 : 0, 11);
    char cache_lbl[64];
    snprintf(cache_lbl, sizeof cache_lbl, "清空离线缓存（当前 %d 个）", cs_task_count());
    add_set_row(g_set_scroll, list_w, cache_lbl, g_set_confirm_op == 3 ? "确认清空?" : "清空",
                g_set_confirm_op == 3 ? 2 : 0, 12);

    add_set_section(g_set_scroll, list_w, "账号与屏蔽管理");
    add_set_row(g_set_scroll, list_w, "Cookie 登录（系统输入法粘贴）", "输入Cookie", 1, 13);
    add_set_row(g_set_scroll, list_w, "从 /userdisk/bilipen/cookie.txt 导入", "导入文件", 0, 14);
    int dbv = 0, dup = 0;
    app_ctrl_dislike_count(&dbv, &dup);
    char dis_lbl[80];
    snprintf(dis_lbl, sizeof dis_lbl, "不感兴趣屏蔽（%d 视频 · %d UP）", dbv, dup);
    add_set_row(g_set_scroll, list_w, dis_lbl, g_set_confirm_op == 4 ? "确认清空?" : "清空屏蔽",
                g_set_confirm_op == 4 ? 2 : 0, 15);
    char diag[96];
    ao_format_diag(diag, (int)sizeof diag);
    char diag_lbl[128];
    snprintf(diag_lbl, sizeof diag_lbl, "音频诊断：%s", diag);
    add_set_row(g_set_scroll, list_w, diag_lbl, "刷新", 0, 16);

    if (prev_sy > 0) {
        lv_obj_scroll_to_y(g_set_scroll, prev_sy, LV_ANIM_OFF);
    }
}

static void build_about_qr_card(lv_obj_t *parent, int x, int y, int card_w, int card_h,
                                int box_sz, const char *payload, const char *caption, uint32_t cap_hex)
{
    const LayoutMetrics *m = lm_get();
    const lv_font_t *fm = fa_get(m->fontMeta);

    lv_obj_t *card = lv_obj_create(parent);
    th_style_panel_flat(card, TH_BG, 6, 0);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, card_w, card_h);
    lv_obj_set_style_border_color(card, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    int bx = (card_w - box_sz) / 2;
    lv_obj_t *wbox = lv_obj_create(card);
    lv_obj_remove_style_all(wbox);
    lv_obj_set_style_bg_color(wbox, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(wbox, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(wbox, 4, 0);
    lv_obj_set_pos(wbox, bx, 2);
    lv_obj_set_size(wbox, box_sz, box_sz);
    lv_obj_remove_flag(wbox, LV_OBJ_FLAG_SCROLLABLE);

    int qr_sz = box_sz - 10;
    if (qr_sz < 40) qr_sz = box_sz - 4;
    lv_obj_t *qr = lv_qrcode_create(wbox);
    lv_qrcode_set_size(qr, qr_sz);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_qrcode_update(qr, payload, (uint32_t)strlen(payload));
    lv_obj_center(qr);

    lv_obj_t *lbl = lv_label_create(card);
    lv_label_set_text(lbl, caption);
    lv_obj_set_style_text_font(lbl, fm, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(cap_hex), 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -2);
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

    int init_view = g_pending_view;
    g_pending_view = LOGIN_VIEW_INFO;
    int logged_in = bs_auth_is_login();
    int full_mode = (g_direct_entry && init_view != LOGIN_VIEW_INFO &&
                     (init_view == LOGIN_VIEW_CACHE || init_view == LOGIN_VIEW_ABOUT ||
                      init_view == LOGIN_VIEW_SETTINGS || logged_in));
    g_full_mode = full_mode;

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
    if (full_mode) lv_obj_add_flag(g_qr_box, LV_OBJ_FLAG_HIDDEN);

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

    int rx = full_mode ? m->pad : (m->pad * 2 + side);
    int rw = m->W - rx - m->pad;
    int inner_w = rw - 2 * m->pad;
    int inner_h = side - 2 * m->pad;

    lv_obj_t *panel = lv_obj_create(root);
    g_panel = panel;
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
    int y_stat = m->fontTitle + 4;
    lv_obj_set_pos(g_status_lbl, 0, y_stat);
    lv_obj_set_width(g_status_lbl, inner_w);
    lv_label_set_long_mode(g_status_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_status_lbl, fb, 0);
    lv_obj_set_style_text_color(g_status_lbl, th_color(TH_INFO), 0);

    int gap = m->pad / 2;
    int btn_h = m->barH + 4;
    int row_y = inner_h - btn_h;
    int y_tip = y_stat + m->fontBody + 6;
    if (y_tip > row_y - m->fontMeta - 4) y_tip = row_y - m->fontMeta - 4;

    g_tip_lbl = lv_label_create(g_info_view);
    lv_label_set_text(g_tip_lbl, "历史/稍后/收藏/追番/缓存可在首页左侧栏滑动直达");
    lv_obj_set_pos(g_tip_lbl, 0, y_tip);
    lv_obj_set_width(g_tip_lbl, inner_w);
    lv_label_set_long_mode(g_tip_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_tip_lbl, fm, 0);
    lv_obj_set_style_text_color(g_tip_lbl, lv_color_hex(0x9BA1B0u), 0);

    int btn5_w = (inner_w - 4 * gap) / 5;
    lv_obj_t *b0 = lv_button_create(g_info_view);
    th_style_btn_compact(b0, TH_BORDER, 4);
    lv_obj_set_pos(b0, 0, row_y);
    lv_obj_set_size(b0, btn5_w, btn_h);
    lv_obj_t *b0_lbl = lv_label_create(b0);
    lv_label_set_text(b0_lbl, "我的关注");
    lv_obj_set_style_text_font(b0_lbl, fm, 0);
    lv_obj_set_style_text_color(b0_lbl, lv_color_white(), 0);
    lv_obj_center(b0_lbl);
    lv_obj_add_event_cb(b0, open_remote_list_cb, LV_EVENT_CLICKED,
                        (void *)(intptr_t)LOGIN_VIEW_FOLLOW);

    lv_obj_t *b_set = lv_button_create(g_info_view);
    th_style_btn_compact(b_set, TH_BORDER, 4);
    lv_obj_set_pos(b_set, btn5_w + gap, row_y);
    lv_obj_set_size(b_set, btn5_w, btn_h);
    lv_obj_t *b_set_lbl = lv_label_create(b_set);
    lv_label_set_text(b_set_lbl, "设置");
    lv_obj_set_style_text_font(b_set_lbl, fm, 0);
    lv_obj_set_style_text_color(b_set_lbl, th_color(TH_INFO), 0);
    lv_obj_center(b_set_lbl);
    lv_obj_add_event_cb(b_set, open_settings_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b_abt = lv_button_create(g_info_view);
    th_style_btn_compact(b_abt, TH_BORDER, 4);
    lv_obj_set_pos(b_abt, 2 * (btn5_w + gap), row_y);
    lv_obj_set_size(b_abt, btn5_w, btn_h);
    lv_obj_t *b_abt_lbl = lv_label_create(b_abt);
    lv_label_set_text(b_abt_lbl, "关于");
    lv_obj_set_style_text_font(b_abt_lbl, fm, 0);
    lv_obj_set_style_text_color(b_abt_lbl, th_color(TH_INFO), 0);
    lv_obj_center(b_abt_lbl);
    lv_obj_add_event_cb(b_abt, open_about_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b1 = lv_button_create(g_info_view);
    th_style_btn_compact(b1, TH_ACCENT, 4);
    lv_obj_set_pos(b1, 3 * (btn5_w + gap), row_y);
    lv_obj_set_size(b1, btn5_w, btn_h);
    g_btn_lbl = lv_label_create(b1);
    lv_label_set_text(g_btn_lbl, bs_auth_is_login() ? "退出登录" : "刷新码");
    lv_obj_set_style_text_font(g_btn_lbl, fm, 0);
    lv_obj_set_style_text_color(g_btn_lbl, lv_color_white(), 0);
    lv_obj_center(g_btn_lbl);
    lv_obj_add_event_cb(b1, refresh_or_logout_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b2 = lv_button_create(g_info_view);
    th_style_btn_compact(b2, TH_BORDER, 4);
    lv_obj_set_pos(b2, 4 * (btn5_w + gap), row_y);
    lv_obj_set_size(b2, inner_w - 4 * (btn5_w + gap), btn_h);
    lv_obj_t *b2_lbl = lv_label_create(b2);
    lv_label_set_text(b2_lbl, "返回");
    lv_obj_set_style_text_font(b2_lbl, fm, 0);
    lv_obj_set_style_text_color(b2_lbl, lv_color_white(), 0);
    lv_obj_center(b2_lbl);
    lv_obj_add_event_cb(b2, back_home_cb, LV_EVENT_CLICKED, NULL);

    /* 关于视图（全宽展开：左侧软件基本信息 + 右侧支付宝/微信赞赏收款码） */
    int about_w = m->W - 4 * m->pad;
    int about_h = inner_h;
    g_about_view = lv_obj_create(panel);
    th_style_panel_flat(g_about_view, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_about_view, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_about_view, 0, 0);
    lv_obj_set_size(g_about_view, about_w, about_h);
    lv_obj_remove_flag(g_about_view, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_about_view, LV_OBJ_FLAG_HIDDEN);

    int qr_gap = m->pad;
    int qr_box_sz = about_h - m->fontMeta - 5;
    int max_box = (about_w * 24) / 100;
    if (qr_box_sz > max_box) qr_box_sz = max_box;
    if (qr_box_sz < 80) qr_box_sz = 80;
    int qr_card_w = qr_box_sz + 6;
    int qr_area_w = qr_card_w * 2 + qr_gap;
    int info_col_w = about_w - qr_area_w - m->pad - 2;
    if (info_col_w < 160) info_col_w = 160;

    lv_obj_t *ab_title = lv_label_create(g_about_view);
    lv_label_set_text(ab_title, "笔上哔哩-N");
    lv_obj_set_pos(ab_title, 0, 0);
    lv_obj_set_style_text_font(ab_title, ft, 0);
    lv_obj_set_style_text_color(ab_title, lv_color_white(), 0);

    lv_obj_t *ab_ver = lv_obj_create(g_about_view);
    th_style_panel_flat(ab_ver, TH_INFO, 4, 0);
    lv_obj_set_size(ab_ver, m->fontMeta * 4 + 14, m->fontMeta + 6);
    lv_obj_set_pos(ab_ver, m->fontTitle * 5 + 14, (m->fontTitle - m->fontMeta - 4) / 2);
    lv_obj_remove_flag(ab_ver, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *ab_ver_lbl = lv_label_create(ab_ver);
    lv_label_set_text(ab_ver_lbl, "v" APP_VERSION_STR);
    lv_obj_set_style_text_font(ab_ver_lbl, fm, 0);
    lv_obj_set_style_text_color(ab_ver_lbl, lv_color_white(), 0);
    lv_obj_center(ab_ver_lbl);

    int ab_y = m->fontTitle + 6;
    int ab_step = m->fontMeta + 5;
    int ab_btn_h = m->barH;
    int ab_btn_y = about_h - ab_btn_h;

    lv_obj_t *ab_l1 = lv_label_create(g_about_view);
    lv_label_set_text(ab_l1, "词典笔原生轻量化 B 站客户端 · ARMv7 / LVGL 9");
    lv_obj_set_pos(ab_l1, 0, ab_y);
    lv_obj_set_width(ab_l1, info_col_w);
    lv_label_set_long_mode(ab_l1, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(ab_l1, fb, 0);
    lv_obj_set_style_text_color(ab_l1, lv_color_hex(0xE6E8F0u), 0);

    char res_line[128];
    snprintf(res_line, sizeof res_line, "屏幕：%dx%d · 360P 软解 · 弹幕 · 缓存 · 播客", m->W, m->H);
    lv_obj_t *ab_l2 = lv_label_create(g_about_view);
    lv_label_set_text(ab_l2, res_line);
    lv_obj_set_pos(ab_l2, 0, ab_y + m->fontBody + 6);
    lv_obj_set_width(ab_l2, info_col_w);
    lv_label_set_long_mode(ab_l2, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(ab_l2, fm, 0);
    lv_obj_set_style_text_color(ab_l2, lv_color_hex(0x9BA1B0u), 0);

    int ab_l3_y = ab_y + m->fontBody + 6 + ab_step;
    if (ab_l3_y > ab_btn_y - m->fontMeta - 4) ab_l3_y = ab_btn_y - m->fontMeta - 4;
    lv_obj_t *ab_l3 = lv_label_create(g_about_view);
    lv_label_set_text(ab_l3, "免费项目 · 若觉得好用欢迎右侧扫码赞赏支持");
    lv_obj_set_pos(ab_l3, 0, ab_l3_y);
    lv_obj_set_width(ab_l3, info_col_w);
    lv_label_set_long_mode(ab_l3, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(ab_l3, fm, 0);
    lv_obj_set_style_text_color(ab_l3, th_color(TH_ACCENT), 0);

    lv_obj_t *ab_bk = lv_button_create(g_about_view);
    th_style_btn_compact(ab_bk, TH_ACCENT, 4);
    lv_obj_set_pos(ab_bk, 0, ab_btn_y);
    lv_obj_set_size(ab_bk, m->navW * 2 + 8, ab_btn_h);
    lv_obj_t *ab_bk_lbl = lv_label_create(ab_bk);
    lv_label_set_text(ab_bk_lbl, "返回");
    lv_obj_set_style_text_font(ab_bk_lbl, fm, 0);
    lv_obj_set_style_text_color(ab_bk_lbl, lv_color_white(), 0);
    lv_obj_center(ab_bk_lbl);
    lv_obj_add_event_cb(ab_bk, close_about_cb, LV_EVENT_CLICKED, NULL);

    int qr1_x = about_w - qr_area_w;
    int qr2_x = qr1_x + qr_card_w + qr_gap;
    build_about_qr_card(g_about_view, qr1_x, 0, qr_card_w, about_h,
                        qr_box_sz, ABOUT_QR_ALIPAY, "支付宝", 0x1677FFu);
    build_about_qr_card(g_about_view, qr2_x, 0, qr_card_w, about_h,
                        qr_box_sz, ABOUT_QR_WECHAT, "微信支付", 0x07C160u);

    /* 设置视图（全宽展开，纵向可滚动） */
    int hdr_h = m->barH;
    g_set_view = lv_obj_create(panel);
    th_style_panel_flat(g_set_view, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_set_view, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_set_view, 0, 0);
    lv_obj_set_size(g_set_view, about_w, about_h);
    lv_obj_remove_flag(g_set_view, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_set_view, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *st_hdr = lv_label_create(g_set_view);
    lv_label_set_text(st_hdr, "设置");
    lv_obj_set_pos(st_hdr, 0, (hdr_h - m->fontBody) / 2);
    lv_obj_set_style_text_font(st_hdr, fb, 0);
    lv_obj_set_style_text_color(st_hdr, lv_color_white(), 0);

    g_set_msg_lbl = lv_label_create(g_set_view);
    lv_label_set_text(g_set_msg_lbl, "");
    lv_obj_set_pos(g_set_msg_lbl, m->fontBody * 2 + 16, (hdr_h - m->fontMeta) / 2);
    lv_obj_set_width(g_set_msg_lbl, about_w - m->fontBody * 2 - m->navW - 24);
    lv_label_set_long_mode(g_set_msg_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_set_msg_lbl, fm, 0);
    lv_obj_set_style_text_color(g_set_msg_lbl, th_color(TH_INFO), 0);

    lv_obj_t *st_bk = lv_button_create(g_set_view);
    th_style_btn_compact(st_bk, TH_ACCENT, 4);
    lv_obj_set_pos(st_bk, about_w - m->navW - 4, 0);
    lv_obj_set_size(st_bk, m->navW + 4, hdr_h);
    lv_obj_t *st_bkl = lv_label_create(st_bk);
    lv_label_set_text(st_bkl, "返回");
    lv_obj_set_style_text_font(st_bkl, fm, 0);
    lv_obj_set_style_text_color(st_bkl, lv_color_white(), 0);
    lv_obj_center(st_bkl);
    lv_obj_add_event_cb(st_bk, close_settings_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *sdiv = lv_obj_create(g_set_view);
    th_style_panel_flat(sdiv, TH_BORDER, 0, 0);
    lv_obj_set_pos(sdiv, 0, hdr_h + 4);
    lv_obj_set_size(sdiv, about_w, 1);
    lv_obj_remove_flag(sdiv, LV_OBJ_FLAG_CLICKABLE);

    g_set_scroll = lv_obj_create(g_set_view);
    th_style_panel_flat(g_set_scroll, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_set_scroll, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(g_set_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_set_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_set_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_set_scroll, 0, hdr_h + 8);
    lv_obj_set_size(g_set_scroll, about_w, about_h - hdr_h - 8);
    lv_obj_set_flex_flow(g_set_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_set_scroll, 4, 0);

    g_list_view = lv_obj_create(panel);
    th_style_panel_flat(g_list_view, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_list_view, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_list_view, 0, 0);
    lv_obj_set_size(g_list_view, inner_w, inner_h);
    lv_obj_add_flag(g_list_view, LV_OBJ_FLAG_HIDDEN);

    g_list_hdr = lv_label_create(g_list_view);
    lv_label_set_text(g_list_hdr, "列表");
    lv_obj_set_pos(g_list_hdr, 0, (hdr_h - m->fontBody) / 2);
    lv_obj_set_width(g_list_hdr, inner_w - 2 * m->navW - 12);
    lv_label_set_long_mode(g_list_hdr, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_list_hdr, fb, 0);
    lv_obj_set_style_text_color(g_list_hdr, lv_color_white(), 0);

    g_pgc_type_btn = lv_button_create(g_list_view);
    th_style_btn_compact(g_pgc_type_btn, TH_INFO, 4);
    lv_obj_set_pos(g_pgc_type_btn, inner_w - 2 * m->navW - 4, 0);
    lv_obj_set_size(g_pgc_type_btn, m->navW, hdr_h);
    g_pgc_type_lbl = lv_label_create(g_pgc_type_btn);
    lv_label_set_text(g_pgc_type_lbl, "追番");
    lv_obj_set_style_text_font(g_pgc_type_lbl, fm, 0);
    lv_obj_set_style_text_color(g_pgc_type_lbl, lv_color_white(), 0);
    lv_obj_center(g_pgc_type_lbl);
    lv_obj_add_event_cb(g_pgc_type_btn, pgc_type_toggle_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(g_pgc_type_btn, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *lbk = lv_button_create(g_list_view);
    th_style_btn_compact(lbk, TH_ACCENT, 4);
    lv_obj_set_pos(lbk, inner_w - m->navW, 0);
    lv_obj_set_size(lbk, m->navW, hdr_h);
    lv_obj_t *lbkl = lv_label_create(lbk);
    lv_label_set_text(lbkl, "返回");
    lv_obj_set_style_text_font(lbkl, fm, 0);
    lv_obj_set_style_text_color(lbkl, lv_color_white(), 0);
    lv_obj_center(lbkl);
    lv_obj_add_event_cb(lbk, close_list_cb, LV_EVENT_CLICKED, NULL);

    g_list_scroll = lv_obj_create(g_list_view);
    th_style_panel_flat(g_list_scroll, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_list_scroll, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(g_list_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_list_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_list_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_list_scroll, 0, hdr_h + 4);
    lv_obj_set_size(g_list_scroll, inner_w, inner_h - hdr_h - 4);
    lv_obj_set_flex_flow(g_list_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_list_scroll, 4, 0);

    g_cache_view = lv_obj_create(panel);
    th_style_panel_flat(g_cache_view, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_cache_view, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(g_cache_view, 0, 0);
    lv_obj_set_size(g_cache_view, inner_w, inner_h);
    lv_obj_add_flag(g_cache_view, LV_OBJ_FLAG_HIDDEN);

    int cgap = gap < 2 ? 2 : gap;
    int qbtn_w = m->navW + m->pad * 3;
    int hbtn_w = m->navW + 4;
    int left_w = inner_w - 2 * hbtn_w - qbtn_w - 2 * cgap - m->pad;
    if (left_w < m->navW * 3) left_w = m->navW * 3;
    int title_w = lm_clampi(left_w * 32 / 100, 92, 240);
    g_cache_bar_w = lm_clampi(left_w * 30 / 100, 68, 240);
    int cap_h = (m->barH >= 28) ? 8 : 6;
    int cap_r = cap_h / 2;

    g_cache_hdr = lv_label_create(g_cache_view);
    lv_label_set_text(g_cache_hdr, "离线缓存 · 0 个");
    lv_obj_set_pos(g_cache_hdr, 0, (hdr_h - m->fontBody) / 2);
    lv_obj_set_width(g_cache_hdr, title_w);
    lv_label_set_long_mode(g_cache_hdr, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_cache_hdr, fb, 0);
    lv_obj_set_style_text_color(g_cache_hdr, lv_color_white(), 0);

    g_cache_bar_bg = lv_obj_create(g_cache_view);
    th_style_panel_flat(g_cache_bar_bg, TH_BG, cap_r, 0);
    lv_obj_set_pos(g_cache_bar_bg, title_w + 4, (hdr_h - cap_h) / 2);
    lv_obj_set_size(g_cache_bar_bg, g_cache_bar_w, cap_h);
    lv_obj_set_style_border_color(g_cache_bar_bg, th_color(TH_BORDER), 0);
    lv_obj_set_style_border_width(g_cache_bar_bg, 1, 0);
    lv_obj_set_style_clip_corner(g_cache_bar_bg, true, 0);

    g_cache_bar_fill = lv_obj_create(g_cache_bar_bg);
    th_style_panel_flat(g_cache_bar_fill, TH_INFO, cap_r, 0);
    lv_obj_set_pos(g_cache_bar_fill, 0, 0);
    lv_obj_set_size(g_cache_bar_fill, 0, cap_h);

    int stat_x = title_w + 4 + g_cache_bar_w + 6;
    int stat_w = left_w - title_w - g_cache_bar_w - 10;
    if (stat_w < m->navW) stat_w = m->navW;
    g_cache_stat_lbl = lv_label_create(g_cache_view);
    lv_label_set_text(g_cache_stat_lbl, "0.0 / 500 MB");
    lv_obj_set_pos(g_cache_stat_lbl, stat_x, (hdr_h - m->fontMeta) / 2);
    lv_obj_set_width(g_cache_stat_lbl, stat_w);
    lv_label_set_long_mode(g_cache_stat_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(g_cache_stat_lbl, fm, 0);
    lv_obj_set_style_text_color(g_cache_stat_lbl, lv_color_hex(0x9BA1B0u), 0);

    g_cache_quota_btn = lv_button_create(g_cache_view);
    th_style_btn_compact(g_cache_quota_btn, TH_BORDER, 4);
    lv_obj_set_pos(g_cache_quota_btn, inner_w - 2 * hbtn_w - qbtn_w - 2 * cgap, 0);
    lv_obj_set_size(g_cache_quota_btn, qbtn_w, hdr_h);
    g_cache_quota_lbl = lv_label_create(g_cache_quota_btn);
    lv_label_set_text(g_cache_quota_lbl, "配额 500M");
    lv_obj_set_style_text_font(g_cache_quota_lbl, fm, 0);
    lv_obj_set_style_text_color(g_cache_quota_lbl, lv_color_white(), 0);
    lv_obj_center(g_cache_quota_lbl);
    lv_obj_add_event_cb(g_cache_quota_btn, cache_quota_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_cache_clr_btn = lv_button_create(g_cache_view);
    th_style_btn_compact(g_cache_clr_btn, TH_BORDER, 4);
    lv_obj_set_pos(g_cache_clr_btn, inner_w - 2 * hbtn_w - cgap, 0);
    lv_obj_set_size(g_cache_clr_btn, hbtn_w, hdr_h);
    g_cache_clr_lbl = lv_label_create(g_cache_clr_btn);
    lv_label_set_text(g_cache_clr_lbl, "清空");
    lv_obj_set_style_text_font(g_cache_clr_lbl, fm, 0);
    lv_obj_set_style_text_color(g_cache_clr_lbl, th_color(TH_ACCENT), 0);
    lv_obj_center(g_cache_clr_lbl);
    lv_obj_add_event_cb(g_cache_clr_btn, cache_clear_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t *cbk = lv_button_create(g_cache_view);
    th_style_btn_compact(cbk, TH_ACCENT, 4);
    lv_obj_set_pos(cbk, inner_w - hbtn_w, 0);
    lv_obj_set_size(cbk, hbtn_w, hdr_h);
    lv_obj_t *cbkl = lv_label_create(cbk);
    lv_label_set_text(cbkl, "返回");
    lv_obj_set_style_text_font(cbkl, fm, 0);
    lv_obj_set_style_text_color(cbkl, lv_color_white(), 0);
    lv_obj_center(cbkl);
    lv_obj_add_event_cb(cbk, close_cache_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *cdiv = lv_obj_create(g_cache_view);
    th_style_panel_flat(cdiv, TH_BORDER, 0, 0);
    lv_obj_set_pos(cdiv, 0, hdr_h + 4);
    lv_obj_set_size(cdiv, inner_w, 1);
    lv_obj_remove_flag(cdiv, LV_OBJ_FLAG_CLICKABLE);

    g_cache_list = lv_obj_create(g_cache_view);
    th_style_panel_flat(g_cache_list, TH_CARD, 0, 0);
    lv_obj_set_style_bg_opa(g_cache_list, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(g_cache_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_cache_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_cache_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_pos(g_cache_list, 0, hdr_h + 8);
    lv_obj_set_size(g_cache_list, inner_w, inner_h - hdr_h - 8);
    lv_obj_set_flex_flow(g_cache_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_cache_list, m->pad / 2 + 2, 0);
    lv_obj_add_event_cb(g_cache_list, cache_list_scroll_cb, LV_EVENT_SCROLL_BEGIN, NULL);

    if (full_mode) {
        if (init_view == LOGIN_VIEW_CACHE) {
            open_cache_view();
        } else if (init_view == LOGIN_VIEW_ABOUT) {
            login_switch_view(LOGIN_VIEW_ABOUT);
        } else if (init_view == LOGIN_VIEW_SETTINGS) {
            login_switch_view(LOGIN_VIEW_SETTINGS);
            populate_settings_view();
        } else {
            open_remote_list_view(init_view);
        }
    } else if (logged_in) {
        lv_obj_set_style_bg_color(g_qr_box, th_color(TH_ACCENT), 0);
        lv_obj_add_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
        BsUserInfo cached;
        apply_profile_to_ui(bs_auth_cached_profile(&cached) == 0 ? &cached : NULL);
        start_profile_worker(side);
        if (init_view == LOGIN_VIEW_CACHE) {
            open_cache_view();
        } else if (init_view == LOGIN_VIEW_ABOUT) {
            login_switch_view(LOGIN_VIEW_ABOUT);
        } else if (init_view == LOGIN_VIEW_SETTINGS) {
            login_switch_view(LOGIN_VIEW_SETTINGS);
            populate_settings_view();
        } else if (init_view != LOGIN_VIEW_INFO) {
            open_remote_list_view(init_view);
        }
    } else {
        lv_obj_set_style_bg_color(g_qr_box, lv_color_white(), 0);
        lv_obj_add_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
        if (init_view == LOGIN_VIEW_CACHE) {
            open_cache_view();
        } else if (init_view == LOGIN_VIEW_ABOUT) {
            login_switch_view(LOGIN_VIEW_ABOUT);
        } else if (init_view == LOGIN_VIEW_SETTINGS) {
            login_switch_view(LOGIN_VIEW_SETTINGS);
            populate_settings_view();
        } else if (init_view != LOGIN_VIEW_INFO) {
            g_direct_entry = 0;
            lv_label_set_text(g_status_lbl, "该功能需登录后使用，请扫码登录");
            start_qr_worker();
        } else {
            lv_label_set_text(g_status_lbl, "正在获取登录二维码...");
            start_qr_worker();
        }
    }
    return root;
}

void page_login_tick(void)
{
    if (!g_login_root) return;
    if (g_cache_clr_confirm && lv_tick_elaps(g_cache_clr_tick) >= 3000u) {
        set_cache_clr_btn_state(0);
    }
    if (g_cache_quota_confirm && lv_tick_elaps(g_cache_quota_tick) >= 4000u) {
        set_cache_quota_btn_state(0, 0, 0);
    }
    if (g_set_confirm_op != 0 && lv_tick_elaps(g_set_confirm_tick) >= 3500u) {
        g_set_confirm_op = 0;
        if (g_cur_view == LOGIN_VIEW_SETTINGS) populate_settings_view();
    }
    if (g_cur_view == LOGIN_VIEW_CACHE && g_cache_has_active &&
        lv_tick_elaps(g_cache_poll_tick) >= 1000u) {
        g_cache_poll_tick = lv_tick_get();
        populate_cache_list();
    }

    int dirty = 0, url_dirty = 0, done = 0;
    int ck_dirty = 0, ck_ok = 0;
    char ck_msg[96] = { 0 };
    int p_dirty = 0, av_dirty = 0, av_w = 0, av_h = 0;
    int l_dirty = 0, l_view = 0, l_append = 0, l_more = 0, l_cnt = 0, l_relogin = 0;
    int64_t l_max_id = 0, l_view_at = 0;
    char url[512] = { 0 };
    char status[128] = { 0 };
    char l_err[64] = { 0 };
    BsUserInfo p_copy;
    uint8_t *av_px = NULL;
    static BsMediaListItem l_items[LOGIN_MAX_LIST];
    static BsFavFolder l_dirs[LOGIN_MAX_LIST];
    static BsPgcFollowItem l_pgc[LOGIN_MAX_LIST];
    static BsFollowingItem l_flw[LOGIN_MAX_LIST];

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
    if (g_list_dirty) {
        l_dirty = 1;
        l_view = g_list_res_view;
        l_append = g_list_res_append;
        l_more = g_list_res_more;
        l_max_id = g_list_res_max_id;
        l_view_at = g_list_res_view_at;
        l_relogin = g_list_res_relogin;
        snprintf(l_err, sizeof l_err, "%s", g_list_err_msg);
        if (l_view == LOGIN_VIEW_FAV_DIR) {
            l_cnt = g_fav_res_cnt;
            if (l_cnt > 0) memcpy(l_dirs, g_fav_res_dirs, (size_t)l_cnt * sizeof(BsFavFolder));
        } else if (l_view == LOGIN_VIEW_PGC) {
            l_cnt = g_pgc_res_cnt;
            if (l_cnt > 0) memcpy(l_pgc, g_pgc_res_items, (size_t)l_cnt * sizeof(BsPgcFollowItem));
        } else if (l_view == LOGIN_VIEW_FOLLOW) {
            l_cnt = g_flw_res_cnt;
            if (l_cnt > 0) memcpy(l_flw, g_flw_res_items, (size_t)l_cnt * sizeof(BsFollowingItem));
        } else {
            l_cnt = g_list_res_cnt;
            if (l_cnt > 0) memcpy(l_items, g_list_res_items, (size_t)l_cnt * sizeof(BsMediaListItem));
        }
        g_list_dirty = 0;
    }
    if (g_ck_dirty) {
        ck_dirty = 1;
        ck_ok = g_ck_ok;
        snprintf(ck_msg, sizeof ck_msg, "%s", g_ck_msg);
        g_ck_dirty = 0;
    }
    pthread_mutex_unlock(&g_qr_mu);

    if (ck_dirty) {
        set_settings_msg(ck_msg);
        if (g_status_lbl) lv_label_set_text(g_status_lbl, ck_msg);
        if (ck_ok) {
            stop_qr_worker();
            ui_show(PAGE_HOME);
            app_ctrl_load_tab(0);
            return;
        }
    }

    if (l_dirty && g_cur_view == l_view) {
        g_list_need_relogin = l_relogin;
        if (l_view == LOGIN_VIEW_FAV_DIR) {
            g_fav_dir_cnt = l_cnt;
            if (l_cnt > 0) memcpy(g_fav_dirs, l_dirs, (size_t)l_cnt * sizeof(BsFavFolder));
        } else if (l_view == LOGIN_VIEW_PGC) {
            if (l_append) {
                g_pgc_page++;
                for (int i = 0; i < l_cnt && g_pgc_cnt < LOGIN_MAX_LIST; ++i) g_pgc_items[g_pgc_cnt++] = l_pgc[i];
            } else {
                g_pgc_cnt = l_cnt;
                if (l_cnt > 0) memcpy(g_pgc_items, l_pgc, (size_t)l_cnt * sizeof(BsPgcFollowItem));
            }
            g_list_has_more = l_more;
        } else if (l_view == LOGIN_VIEW_FOLLOW) {
            if (l_append) {
                g_flw_page++;
                for (int i = 0; i < l_cnt && g_flw_cnt < LOGIN_MAX_LIST; ++i) g_flw_items[g_flw_cnt++] = l_flw[i];
            } else {
                g_flw_cnt = l_cnt;
                if (l_cnt > 0) memcpy(g_flw_items, l_flw, (size_t)l_cnt * sizeof(BsFollowingItem));
            }
            g_list_has_more = l_more;
        } else {
            if (l_append) {
                if (l_view == LOGIN_VIEW_FAV_VID) g_fav_vid_page++;
                for (int i = 0; i < l_cnt && g_list_cnt < LOGIN_MAX_LIST; ++i) {
                    g_list_items[g_list_cnt++] = l_items[i];
                }
            } else {
                g_list_cnt = l_cnt;
                if (l_cnt > 0) memcpy(g_list_items, l_items, (size_t)l_cnt * sizeof(BsMediaListItem));
            }
            g_list_has_more = l_more;
            g_hist_max_id = l_max_id;
            g_hist_view_at = l_view_at;
        }
        populate_remote_list(l_err);
    }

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
    stop_list_worker();
    stop_cookie_worker();
    free_avatar_img();
    free(g_cache_items);
    g_cache_items = NULL;
    g_panel = NULL;
    g_qr_box = NULL;
    g_qr = NULL;
    g_avatar_img = NULL;
    g_badge_lbl = NULL;
    g_info_view = NULL;
    g_about_view = NULL;
    g_set_view = NULL;
    g_set_msg_lbl = NULL;
    g_set_scroll = NULL;
    g_set_confirm_op = 0;
    g_set_confirm_tick = 0;
    g_set_toast[0] = '\0';
    g_full_mode = 0;
    g_title_lbl = NULL;
    g_vip_lbl = NULL;
    g_status_lbl = NULL;
    g_tip_lbl = NULL;
    g_btn_lbl = NULL;
    g_list_view = NULL;
    g_list_hdr = NULL;
    g_pgc_type_btn = NULL;
    g_pgc_type_lbl = NULL;
    g_list_scroll = NULL;
    g_cache_view = NULL;
    g_cache_hdr = NULL;
    g_cache_quota_btn = NULL;
    g_cache_quota_lbl = NULL;
    g_cache_stat_lbl = NULL;
    g_cache_bar_bg = NULL;
    g_cache_bar_fill = NULL;
    g_cache_clr_btn = NULL;
    g_cache_clr_lbl = NULL;
    g_cache_list = NULL;
    g_cache_cnt = 0;
    g_cache_show_limit = LOGIN_CACHE_PAGE_SZ;
    g_cache_bar_w = 0;
    g_cache_has_active = 0;
    g_cache_poll_tick = 0;
    g_cache_clr_confirm = 0;
    g_cache_quota_confirm = 0;
    g_cache_quota_tick = 0;
    g_cur_view = LOGIN_VIEW_INFO;
    g_direct_entry = 0;
    g_login_root = NULL;
}

void page_login_open_view(int view, int direct_from_home)
{
    g_pending_view = view;
    g_direct_entry = direct_from_home ? 1 : 0;
    ui_show(PAGE_LOGIN);
}

void page_login_submit_cookie(const char *raw_cookie)
{
    if (!raw_cookie || !raw_cookie[0]) return;
    set_settings_msg("正在校验 Cookie...");
    if (g_status_lbl) lv_label_set_text(g_status_lbl, "正在校验 Cookie...");
    start_cookie_job(0, raw_cookie);
}

int page_login_handle_back(void)
{
    if (!g_login_root) {
        ui_show(PAGE_HOME);
        return 1;
    }
    if (g_cur_view == LOGIN_VIEW_CACHE) {
        close_cache_cb(NULL);
        return 1;
    }
    if (g_cur_view == LOGIN_VIEW_ABOUT) {
        close_about_cb(NULL);
        return 1;
    }
    if (g_cur_view == LOGIN_VIEW_SETTINGS) {
        close_settings_cb(NULL);
        return 1;
    }
    if (g_cur_view != LOGIN_VIEW_INFO) {
        close_list_cb(NULL);
        return 1;
    }
    ui_show(PAGE_HOME);
    return 1;
}
#else
void page_login_open_view(int view, int direct_from_home)
{
    (void)view;
    (void)direct_from_home;
}

void page_login_submit_cookie(const char *raw_cookie)
{
    (void)raw_cookie;
}

int page_login_handle_back(void) { return 1; }
#endif
