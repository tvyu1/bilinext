#include "player/viewport.h"
#include "ui_lvgl/layout_metrics.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

static VpRect g_vp[2];
static int g_front = 0;
static int g_mode = 0;
static int g_crop_en = 0;
static int g_crop_off = 500;
static uint32_t g_mismatch = 0;
static pthread_mutex_t g_vpm = PTHREAD_MUTEX_INITIALIZER;

static void vp_log(const char *fmt, ...)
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

int pl_set_viewport(int w, int h, int mode)
{
    int x = 0, y = 0, lw = 0, lh = 0;
    if (lm_video_rect(mode, &x, &y, &lw, &lh) != 0) return -1;

    pthread_mutex_lock(&g_vpm);
    if (w != lw || h != lh) {
        g_mismatch++;
        vp_log("[T2.5] VP_MISMATCH in=%dx%d lm=%dx%d mode=%d", w, h, lw, lh, mode);
    }
    g_vp[1 - g_front] = (VpRect){ x, y, lw, lh };
    g_front = 1 - g_front;
    g_mode = mode;
    pthread_mutex_unlock(&g_vpm);
    return 0;
}

VpRect vp_current(void)
{
    pthread_mutex_lock(&g_vpm);
    VpRect r = g_vp[g_front];
    pthread_mutex_unlock(&g_vpm);
    return r;
}

int vp_current_mode(void)
{
    pthread_mutex_lock(&g_vpm);
    int m = g_mode;
    pthread_mutex_unlock(&g_vpm);
    return m;
}

void vp_set_crop(int enabled, int offset_permille)
{
    int off = offset_permille;
    if (off < 0) off = 0;
    if (off > 1000) off = 1000;
    pthread_mutex_lock(&g_vpm);
    g_crop_en = enabled ? 1 : 0;
    g_crop_off = off;
    pthread_mutex_unlock(&g_vpm);
}

void vp_get_crop(int *enabled, int *offset_permille)
{
    pthread_mutex_lock(&g_vpm);
    if (enabled) *enabled = g_crop_en;
    if (offset_permille) *offset_permille = g_crop_off;
    pthread_mutex_unlock(&g_vpm);
}

void vp_calc_crop_rect(int sw, int sh, int tw, int th,
                       int crop_enabled, int offset_permille, VpRect *src_out)
{
    if (!src_out) return;
    if (sw <= 0 || sh <= 0) {
        *src_out = (VpRect){ 0, 0, 0, 0 };
        return;
    }
    if (!crop_enabled || tw <= 0 || th <= 0) {
        *src_out = (VpRect){ 0, 0, sw, sh };
        return;
    }

    int off = offset_permille;
    if (off < 0) off = 0;
    if (off > 1000) off = 1000;

    int64_t lhs = (int64_t)sw * (int64_t)th;
    int64_t rhs = (int64_t)sh * (int64_t)tw;
    if (lhs < rhs) {
        int ch = (int)(((int64_t)sw * (int64_t)th + tw / 2) / tw);
        ch &= ~1;
        if (ch < 2) ch = 2;
        if (ch > sh) ch = sh & ~1;
        if (ch < 2) ch = sh;
        int max_y = (sh - ch) & ~1;
        if (max_y < 0) max_y = 0;
        int cy = (int)(((int64_t)max_y * (int64_t)off + 500) / 1000);
        cy &= ~1;
        if (cy < 0) cy = 0;
        if (cy > max_y) cy = max_y;
        *src_out = (VpRect){ 0, cy, sw, ch };
    } else if (lhs > rhs) {
        int cw = (int)(((int64_t)sh * (int64_t)tw + th / 2) / th);
        cw &= ~1;
        if (cw < 2) cw = 2;
        if (cw > sw) cw = sw & ~1;
        if (cw < 2) cw = sw;
        int cx = ((sw - cw) / 2) & ~1;
        if (cx < 0) cx = 0;
        *src_out = (VpRect){ cx, 0, cw, sh };
    } else {
        *src_out = (VpRect){ 0, 0, sw, sh };
    }
}

uint32_t vp_mismatch_count(void)
{
    pthread_mutex_lock(&g_vpm);
    uint32_t c = g_mismatch;
    pthread_mutex_unlock(&g_vpm);
    return c;
}

void vp_reset_mismatch(void)
{
    pthread_mutex_lock(&g_vpm);
    g_mismatch = 0;
    pthread_mutex_unlock(&g_vpm);
}
