#include "ui_lvgl/pages.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/page_search.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/page_login.h"
#include "ui_lvgl/page_space.h"
#include "ui_lvgl/app_controller.h"
#include "ui_lvgl/gesture.h"
#include "ui_lvgl/layout_metrics.h"
#include "common/log_util.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef HOST_TEST
#include "player/demux.h"
#include "player/video_decode.h"
#endif

static int g_cur = -1;
static int g_prev_page = PAGE_HOME;
static int g_player_ret_page = PAGE_HOME;
static pthread_mutex_t g_comp_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_touch_mu = PTHREAD_MUTEX_INITIALIZER;

static void ui_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

void ui_composite_lock(void)
{
    pthread_mutex_lock(&g_comp_mu);
}

void ui_composite_unlock(void)
{
    pthread_mutex_unlock(&g_comp_mu);
}

int ui_is_video_page(void)
{
    return (g_cur == PAGE_PLAYER || g_cur == PAGE_CINEMA) ? 1 : 0;
}

void ui_video_overlay_insets(int *skip_top, int *skip_bot)
{
    int top = 0, bot = 0;
#ifndef HOST_TEST
    if (g_cur == PAGE_CINEMA) {
        page_cinema_visible_bars(&top, &bot);
    }
#endif
    if (skip_top) *skip_top = top;
    if (skip_bot) *skip_bot = bot;
}

int ui_video_has_overlay(void)
{
#ifndef HOST_TEST
    if (g_cur == PAGE_CINEMA) {
        return page_cinema_has_overlay();
    }
#endif
    return 1;
}

#ifndef HOST_TEST

#define TOUCH_Q_CAP 32

typedef struct {
    int x;
    int y;
    int pressed;
    int is_move;
} TouchEv;

static lv_obj_t *g_page[PAGE_COUNT];
static FramePool *g_ui_fp = NULL;
static lv_display_t *g_disp = NULL;
static lv_indev_t *g_indev = NULL;
static uint8_t *g_lv_buf = NULL;
static uint8_t *g_ui_snapshot = NULL;
static int g_ui_snapshot_valid = 0;
static int g_ui_w = 0;
static int g_ui_h = 0;

static TouchEv g_tq[TOUCH_Q_CAP];
static int g_tq_head = 0;
static int g_tq_tail = 0;
static int g_tq_cnt = 0;
static int g_last_tx = 0;
static int g_last_ty = 0;
static int g_last_tdown = 0;

static uint32_t lv_mono_tick(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L));
}

int ui_copy_snapshot(uint8_t *dst, int w, int h)
{
    if (!dst || w <= 0 || h <= 0 || !g_ui_snapshot || !g_ui_snapshot_valid || g_ui_w != w || g_ui_h != h) {
        return -1;
    }
    memcpy(dst, g_ui_snapshot, (size_t)w * (size_t)h * 4u);
    return 0;
}

static void ui_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    (void)area;
    /* LV_DISPLAY_RENDER_MODE_DIRECT 会按脏矩形多次调用 flush_cb，仅尾块统一上屏，杜绝半帧撕裂与重复 440KB 拷贝 */
    if (lv_display_flush_is_last(disp) && g_ui_fp && px_map && g_ui_w > 0 && g_ui_h > 0) {
        size_t bytes = (size_t)g_ui_w * (size_t)g_ui_h * 4u;
        int vid_page = ui_is_video_page();
        ui_composite_lock();
        /* 仅视频页需要 g_ui_snapshot 供解码线程合成底图，非视频页跳过 440KB 冗余拷贝 */
        if (vid_page && g_ui_snapshot) {
            memcpy(g_ui_snapshot, px_map, bytes);
            g_ui_snapshot_valid = 1;
        }
        uint8_t *back = fp_begin_write(g_ui_fp);
        if (back) {
            memcpy(back, px_map, bytes);
            if (vid_page && pl_is_running()) {
                vdec_blit_last_frame(back, g_ui_w, g_ui_h);
            }
            fp_commit(g_ui_fp);
        }
        ui_composite_unlock();
    }
    lv_display_flush_ready(disp);
}

static void ui_indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    pthread_mutex_lock(&g_touch_mu);
    if (g_tq_cnt > 0) {
        TouchEv ev = g_tq[g_tq_head];
        g_tq_head = (g_tq_head + 1) % TOUCH_Q_CAP;
        g_tq_cnt--;
        g_last_tx = ev.x;
        g_last_ty = ev.y;
        g_last_tdown = ev.pressed;
        data->continue_reading = (g_tq_cnt > 0);
    } else {
        data->continue_reading = false;
    }
    data->point.x = g_last_tx;
    data->point.y = g_last_ty;
    data->state = g_last_tdown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    pthread_mutex_unlock(&g_touch_mu);
}

void ui_dbg_rect(const char *tag, lv_obj_t *o)
{
    if (!tag || !o) return;
    lv_obj_update_layout(o);
    ui_log("%s x=%d y=%d w=%d h=%d",
           tag,
           (int)lv_obj_get_x(o),
           (int)lv_obj_get_y(o),
           (int)lv_obj_get_width(o),
           (int)lv_obj_get_height(o));
}

static void llog_lvgl_cb(lv_log_level_t level, const char *buf)
{
    (void)level;
    if (!buf) return;
    char msg[240];
    snprintf(msg, sizeof msg, "%s", buf);
    size_t len = strlen(msg);
    while (len > 0 && (msg[len - 1] == '\n' || msg[len - 1] == '\r')) {
        msg[--len] = '\0';
    }
    ui_log("LVGL %s", msg);
}

int ui_init(FramePool *fp, int w, int h)
{
    if (!fp || w <= 0 || h <= 0) return -1;
    if (g_disp) {
        g_ui_fp = fp;
        return 0;
    }

    lv_init();
    lv_log_register_print_cb(llog_lvgl_cb);
    lv_tick_set_cb(lv_mono_tick);

    size_t bytes = (size_t)w * (size_t)h * 4u;
    g_lv_buf = (uint8_t *)malloc(bytes);
    g_ui_snapshot = (uint8_t *)calloc(bytes, 1);
    if (!g_lv_buf || !g_ui_snapshot) {
        free(g_lv_buf); g_lv_buf = NULL;
        free(g_ui_snapshot); g_ui_snapshot = NULL;
        return -3;
    }

    g_ui_fp = fp;
    g_ui_w = w;
    g_ui_h = h;

    g_disp = lv_display_create(w, h);
    if (!g_disp) {
        free(g_lv_buf); g_lv_buf = NULL;
        free(g_ui_snapshot); g_ui_snapshot = NULL;
        return -3;
    }
    lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_ARGB8888);
    lv_display_set_buffers(g_disp, g_lv_buf, NULL, (uint32_t)bytes, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(g_disp, ui_flush_cb);
    {
        lv_timer_t *rt = lv_display_get_refr_timer(g_disp);
        if (rt) lv_timer_set_period(rt, 16);
    }
    g_ui_snapshot_valid = 0;

    g_indev = lv_indev_create();
    if (g_indev) {
        lv_indev_set_type(g_indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(g_indev, ui_indev_read_cb);
    }

    pthread_mutex_lock(&g_touch_mu);
    g_tq_head = g_tq_tail = g_tq_cnt = 0;
    g_last_tx = g_last_ty = g_last_tdown = 0;
    pthread_mutex_unlock(&g_touch_mu);

    gs_init();
    return 0;
}

void ui_deinit(void)
{
    if (!g_disp) return;
    if (g_cur == PAGE_HOME) page_home_destroy();
    else if (g_cur == PAGE_PLAYER) pg_player_destroy();
    else if (g_cur == PAGE_CINEMA) page_cinema_destroy();
    else if (g_cur == PAGE_SEARCH) pg_search_destroy();
    else if (g_cur == PAGE_PODCAST) page_podcast_destroy();
    else if (g_cur == PAGE_LOGIN) page_login_destroy();
    else if (g_cur == PAGE_SPACE) pg_space_destroy();

    memset(g_page, 0, sizeof g_page);
    g_cur = -1;
    g_prev_page = PAGE_HOME;
    g_player_ret_page = PAGE_HOME;
    lv_deinit();

    ui_composite_lock();
    g_ui_fp = NULL;
    g_ui_snapshot_valid = 0;
    free(g_lv_buf); g_lv_buf = NULL;
    free(g_ui_snapshot); g_ui_snapshot = NULL;
    g_ui_w = g_ui_h = 0;
    ui_composite_unlock();

    g_disp = NULL;
    g_indev = NULL;
}

void ui_tick(void)
{
    if (g_disp) {
        app_ctrl_tick();
        lv_timer_handler();
    }
}

void ui_invalidate_all(void)
{
    if (!g_disp) return;
    lv_obj_t *scr = lv_screen_active();
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

void ui_feed_touch(int x, int y, int phase)
{
    int pressed = (phase == 0 || phase == 1) ? 1 : 0;
    int is_move = (phase == 1) ? 1 : 0;

    pthread_mutex_lock(&g_touch_mu);
    if (is_move && g_tq_cnt > 0) {
        int prev = (g_tq_tail + TOUCH_Q_CAP - 1) % TOUCH_Q_CAP;
        if (g_tq[prev].is_move && g_tq[prev].pressed == pressed) {
            g_tq[prev].x = x;
            g_tq[prev].y = y;
            pthread_mutex_unlock(&g_touch_mu);
            return;
        }
    }
    if (g_tq_cnt >= TOUCH_Q_CAP) {
        g_tq_head = (g_tq_head + 1) % TOUCH_Q_CAP;
        g_tq_cnt--;
    }
    g_tq[g_tq_tail].x = x;
    g_tq[g_tq_tail].y = y;
    g_tq[g_tq_tail].pressed = pressed;
    g_tq[g_tq_tail].is_move = is_move;
    g_tq_tail = (g_tq_tail + 1) % TOUCH_Q_CAP;
    g_tq_cnt++;
    pthread_mutex_unlock(&g_touch_mu);
}

void ui_cancel_touch(void)
{
    pthread_mutex_lock(&g_touch_mu);
    g_tq_head = g_tq_tail = g_tq_cnt = 0;
    g_last_tdown = 0;
    pthread_mutex_unlock(&g_touch_mu);

    if (g_cur == PAGE_CINEMA) {
        page_cinema_cancel_gesture();
    } else if (g_cur == PAGE_PLAYER) {
        pg_player_cancel_gesture();
    }
    if (g_indev) {
        lv_indev_reset(g_indev, NULL);
    }
}

void ui_show(int id)
{
    if (id < 0 || id >= PAGE_COUNT) {
        ui_log("UI_BAD_PAGE id=%d", id);
        return;
    }
    if (!g_disp) return;
    if (id == g_cur) return;

    lv_obj_t *old = (g_cur >= 0 && g_cur < PAGE_COUNT) ? g_page[g_cur] : NULL;
    if (g_cur == PAGE_HOME) page_home_destroy();
    else if (g_cur == PAGE_PLAYER) pg_player_destroy();
    else if (g_cur == PAGE_CINEMA) page_cinema_destroy();
    else if (g_cur == PAGE_SEARCH) pg_search_destroy();
    else if (g_cur == PAGE_PODCAST) page_podcast_destroy();
    else if (g_cur == PAGE_LOGIN) page_login_destroy();
    else if (g_cur == PAGE_SPACE) pg_space_destroy();

    if (id == PAGE_SPACE) {
        if (g_cur == PAGE_SEARCH || g_cur == PAGE_LOGIN || g_cur == PAGE_HOME) {
            g_prev_page = g_cur;
        } else {
            g_prev_page = PAGE_HOME;
        }
    } else if (id == PAGE_PLAYER) {
        if (g_cur == PAGE_SEARCH) {
            g_player_ret_page = PAGE_SEARCH;
        } else if (g_cur != PAGE_CINEMA && g_cur != PAGE_PODCAST && g_cur != PAGE_PLAYER) {
            g_player_ret_page = PAGE_HOME;
        }
    }

    lv_obj_t *scr = lv_obj_create(NULL);
    switch (id) {
    case PAGE_HOME:    g_page[id] = page_home_create(scr); break;
    case PAGE_PLAYER:  g_page[id] = page_player_create(scr); break;
    case PAGE_CINEMA:  g_page[id] = page_cinema_create(scr); break;
    case PAGE_SEARCH:  g_page[id] = page_search_create(scr); break;
    case PAGE_PODCAST: g_page[id] = page_podcast_create(scr); break;
    case PAGE_LOGIN:   g_page[id] = page_login_create(scr); break;
    case PAGE_SPACE:   g_page[id] = page_space_create(scr); break;
    default:           lv_obj_delete(scr); return;
    }

    int prev_id = g_cur;
    lv_screen_load(g_page[id]);
    if (old && prev_id >= 0 && prev_id < PAGE_COUNT) {
        g_page[prev_id] = NULL;
        lv_obj_delete(old);
    }
    ui_composite_lock();
    g_cur = id;
    if (id == PAGE_PLAYER || id == PAGE_CINEMA) {
        /* 切入视频页时失效旧快照并强制重绘整页，防浏览器页或工作台残影渗入 */
        g_ui_snapshot_valid = 0;
    }
    ui_composite_unlock();
    if (id == PAGE_PLAYER || id == PAGE_CINEMA) {
        lv_obj_invalidate(g_page[id]);
        /* 仅在 g_cur 切至目标视频页之后重渲染末帧，使 g_last_bgra 立即匹配新视口尺寸（含暂停切全屏/退全屏） */
        if (pl_is_running() && (id == PAGE_CINEMA || prev_id == PAGE_CINEMA)) {
            vdec_rerender_last();
        }
    }
    ui_log("UI_SHOW id=%d", id);
}

#else

int ui_copy_snapshot(uint8_t *dst, int w, int h)
{
    (void)dst; (void)w; (void)h;
    return -1;
}

void ui_show(int id)
{
    if (id < 0 || id >= PAGE_COUNT) {
        ui_log("UI_BAD_PAGE id=%d", id);
        return;
    }
    if (id == PAGE_SPACE) {
        if (g_cur == PAGE_SEARCH || g_cur == PAGE_LOGIN || g_cur == PAGE_HOME) {
            g_prev_page = g_cur;
        } else {
            g_prev_page = PAGE_HOME;
        }
    } else if (id == PAGE_PLAYER) {
        if (g_cur == PAGE_SEARCH) {
            g_player_ret_page = PAGE_SEARCH;
        } else if (g_cur != PAGE_CINEMA && g_cur != PAGE_PODCAST && g_cur != PAGE_PLAYER) {
            g_player_ret_page = PAGE_HOME;
        }
    }
    g_cur = id;
    ui_log("UI_SHOW id=%d", id);
}

#endif /* HOST_TEST */

int ui_current(void)
{
    return g_cur;
}

int ui_handle_back(void)
{
    if (g_cur == PAGE_PODCAST) {
        pg_podcast_exit();
#ifdef HOST_TEST
        if (g_cur == PAGE_PODCAST) ui_show(PAGE_PLAYER);
#endif
        return 1;
    }
    if (g_cur == PAGE_CINEMA) {
        ui_show(PAGE_PLAYER);
        return 1;
    }
    if (g_cur == PAGE_PLAYER) {
        int dst = (g_player_ret_page == PAGE_SEARCH) ? PAGE_SEARCH : PAGE_HOME;
        g_player_ret_page = PAGE_HOME;
        app_ctrl_on_stop_video();
#ifndef HOST_TEST
        pl_stop();
#endif
        ui_show(dst);
        return 1;
    }
    if (g_cur == PAGE_SPACE) {
        int dst = (g_prev_page >= 0 && g_prev_page < PAGE_COUNT && g_prev_page != PAGE_SPACE) ? g_prev_page : PAGE_HOME;
        ui_show(dst);
        return 1;
    }
    if (g_cur == PAGE_HOME) {
#ifndef HOST_TEST
        return page_home_handle_back();
#else
        return 0;
#endif
    }
    if (g_cur == PAGE_SEARCH) {
        return page_search_handle_back();
    }
    if (g_cur == PAGE_LOGIN) {
#ifndef HOST_TEST
        return page_login_handle_back();
#else
        ui_show(PAGE_HOME);
        return 1;
#endif
    }
    return 0;
}
