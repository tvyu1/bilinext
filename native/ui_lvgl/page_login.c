#include "ui_lvgl/page_login.h"
#include "ui_lvgl/pages.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "ui_lvgl/font_atlas.h"
#include "ui_lvgl/app_controller.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static lv_obj_t *g_login_root = NULL;
static lv_obj_t *g_qr_box = NULL;
static lv_obj_t *g_qr = NULL;
static lv_obj_t *g_badge_lbl = NULL;
static lv_obj_t *g_status_lbl = NULL;
static lv_obj_t *g_btn_lbl = NULL;

static pthread_mutex_t g_qr_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_qr_th;
static int g_qr_th_running = 0;
static int g_qr_quit = 0;
static int g_qr_dirty = 0;
static int g_qr_url_dirty = 0;
static int g_qr_done = 0;
static char g_qr_url[512] = { 0 };
static char g_qr_status[128] = { 0 };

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

static void refresh_or_logout_cb(lv_event_t *e)
{
    (void)e;
    if (bs_auth_is_login()) {
        bs_auth_clear();
        if (g_qr_box) lv_obj_set_style_bg_color(g_qr_box, lv_color_white(), 0);
        if (g_badge_lbl) lv_obj_add_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
        if (g_qr) lv_obj_remove_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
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
    pthread_mutex_unlock(&g_qr_mu);

    lv_obj_t *root = parent ? parent : lv_obj_create(NULL);
    g_login_root = root;
    th_style_panel_flat(root, TH_BG, 0, 0);

    int side = m->H - 2 * m->pad;
    if (side < m->barH * 2) side = m->barH * 2;
    int qr_sz = side - m->pad - 4;
    if (qr_sz < m->barH * 2) qr_sz = side - 4;

    g_qr_box = lv_obj_create(root);
    th_style_panel_flat(g_qr_box, TH_BG, 4, 0);
    lv_obj_set_pos(g_qr_box, m->pad, m->pad);
    lv_obj_set_size(g_qr_box, side, side);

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

    lv_obj_t *title = lv_label_create(panel);
    lv_label_set_text(title, "哔哩哔哩账号登录");
    lv_obj_set_pos(title, 0, 0);
    lv_obj_set_style_text_font(title, ft, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);

    g_status_lbl = lv_label_create(panel);
    lv_obj_set_pos(g_status_lbl, 0, m->fontTitle + m->pad);
    lv_obj_set_width(g_status_lbl, inner_w);
    lv_label_set_long_mode(g_status_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(g_status_lbl, fb, 0);
    lv_obj_set_style_text_color(g_status_lbl, th_color(TH_INFO), 0);

    lv_obj_t *tip = lv_label_create(panel);
    lv_label_set_text(tip, "登录凭证仅保存在本机，支持推荐、动态与高码率播放");
    lv_obj_set_pos(tip, 0, m->fontTitle + m->fontBody * 2 + m->pad + 6);
    lv_obj_set_width(tip, inner_w);
    lv_label_set_long_mode(tip, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(tip, fm, 0);
    lv_obj_set_style_text_color(tip, lv_color_hex(0x9BA1B0u), 0);

    int btn_h = m->barH + 4;
    int btn_w = (inner_w - m->pad) / 2;
    int btn_y = inner_h - btn_h;

    lv_obj_t *b1 = lv_button_create(panel);
    th_style_btn_compact(b1, TH_ACCENT, 4);
    lv_obj_set_pos(b1, 0, btn_y);
    lv_obj_set_size(b1, btn_w, btn_h);
    g_btn_lbl = lv_label_create(b1);
    lv_label_set_text(g_btn_lbl, bs_auth_is_login() ? "退出登录" : "刷新二维码");
    lv_obj_set_style_text_font(g_btn_lbl, fm, 0);
    lv_obj_set_style_text_color(g_btn_lbl, lv_color_white(), 0);
    lv_obj_center(g_btn_lbl);
    lv_obj_add_event_cb(b1, refresh_or_logout_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *b2 = lv_button_create(panel);
    th_style_btn_compact(b2, TH_BORDER, 4);
    lv_obj_set_pos(b2, btn_w + m->pad, btn_y);
    lv_obj_set_size(b2, btn_w, btn_h);
    lv_obj_t *b2_lbl = lv_label_create(b2);
    lv_label_set_text(b2_lbl, "返回首页");
    lv_obj_set_style_text_font(b2_lbl, fm, 0);
    lv_obj_set_style_text_color(b2_lbl, lv_color_white(), 0);
    lv_obj_center(b2_lbl);
    lv_obj_add_event_cb(b2, back_home_cb, LV_EVENT_CLICKED, NULL);

    if (bs_auth_is_login()) {
        char msg[128], btxt[96];
        const char *uid = bs_auth_uid();
        snprintf(msg, sizeof msg, "已登录 UID: %s", (uid && uid[0]) ? uid : "已认证");
        snprintf(btxt, sizeof btxt, "已登录\nUID %s", (uid && uid[0]) ? uid : "会员");
        lv_label_set_text(g_status_lbl, msg);
        lv_label_set_text(g_badge_lbl, btxt);
        lv_obj_set_style_bg_color(g_qr_box, th_color(TH_ACCENT), 0);
        lv_obj_add_flag(g_qr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_badge_lbl, LV_OBJ_FLAG_HIDDEN);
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
    char url[512] = { 0 };
    char status[128] = { 0 };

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
    pthread_mutex_unlock(&g_qr_mu);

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
    g_qr_box = NULL;
    g_qr = NULL;
    g_badge_lbl = NULL;
    g_status_lbl = NULL;
    g_btn_lbl = NULL;
    g_login_root = NULL;
}
#endif
