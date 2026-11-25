#include "ui_lvgl/pages.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/page_search.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/gesture.h"
#include "ui_lvgl/layout_metrics.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static int g_cur = -1;

static void ui_log(const char *fmt, ...)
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

#ifndef HOST_TEST

static lv_obj_t *g_page[PAGE_COUNT];
static FramePool *g_ui_fp = NULL;
static lv_display_t *g_disp = NULL;
static lv_indev_t *g_indev = NULL;
static uint8_t *g_lv_buf = NULL;
static int g_ui_w = 0;
static int g_ui_h = 0;
static int g_tx = 0;
static int g_ty = 0;
static int g_tdown = 0;

static uint32_t lv_mono_tick(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L));
}

static void ui_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    (void)area;
    if (g_ui_fp && px_map && g_ui_w > 0 && g_ui_h > 0) {
        uint8_t *back = fp_begin_write(g_ui_fp);
        if (back) {
            memcpy(back, px_map, (size_t)g_ui_w * (size_t)g_ui_h * 4u);
            fp_commit(g_ui_fp);
        }
    }
    lv_display_flush_ready(disp);
}

static void ui_indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point.x = g_tx;
    data->point.y = g_ty;
    data->state = g_tdown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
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
    if (!g_lv_buf) return -3;

    g_ui_fp = fp;
    g_ui_w = w;
    g_ui_h = h;

    g_disp = lv_display_create(w, h);
    if (!g_disp) {
        free(g_lv_buf);
        g_lv_buf = NULL;
        return -3;
    }
    lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_ARGB8888);
    lv_display_set_buffers(g_disp, g_lv_buf, NULL, (uint32_t)bytes, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(g_disp, ui_flush_cb);

    g_indev = lv_indev_create();
    if (g_indev) {
        lv_indev_set_type(g_indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(g_indev, ui_indev_read_cb);
    }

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

    memset(g_page, 0, sizeof g_page);
    g_cur = -1;
    g_ui_fp = NULL;
    lv_deinit();
    free(g_lv_buf);
    g_lv_buf = NULL;
    g_disp = NULL;
    g_indev = NULL;
}

void ui_tick(void)
{
    if (g_disp) {
        lv_timer_handler();
    }
}

void ui_feed_touch(int x, int y, int phase)
{
    g_tx = x;
    g_ty = y;
    g_tdown = (phase == 0 || phase == 1) ? 1 : 0;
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

    lv_obj_t *scr = lv_obj_create(NULL);
    switch (id) {
    case PAGE_HOME:    g_page[id] = page_home_create(scr); break;
    case PAGE_PLAYER:  g_page[id] = page_player_create(scr); break;
    case PAGE_CINEMA:  g_page[id] = page_cinema_create(scr); break;
    case PAGE_SEARCH:  g_page[id] = page_search_create(scr); break;
    case PAGE_PODCAST: g_page[id] = page_podcast_create(scr); break;
    default:           lv_obj_delete(scr); return;
    }

    lv_screen_load(g_page[id]);
    if (old) {
        g_page[g_cur] = NULL;
        lv_obj_delete(old);
    }
    g_cur = id;
    ui_log("UI_SHOW id=%d", id);
}

#else

void ui_show(int id)
{
    if (id < 0 || id >= PAGE_COUNT) {
        ui_log("UI_BAD_PAGE id=%d", id);
        return;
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
    if (g_cur == PAGE_PODCAST || g_cur == PAGE_CINEMA) {
        ui_show(PAGE_PLAYER);
        return 1;
    }
    if (g_cur == PAGE_PLAYER || g_cur == PAGE_SEARCH) {
        ui_show(PAGE_HOME);
        return 1;
    }
    return 0;
}
