#include "player/viewport.h"
#include "ui_lvgl/layout_metrics.h"
#include "common/log_util.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>

static VpRect g_vp[2];
static int g_front = 0;
static int g_mode = 0;
static int g_crop_en = 0;
static int g_crop_off = 500;
static uint32_t g_mismatch = 0;
static pthread_mutex_t g_vpm = PTHREAD_MUTEX_INITIALIZER;

static void vp_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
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

void vp_calc_crop_rect_sar(int sw, int sh, int sar_num, int sar_den,
                           int tw, int th, int crop_enabled,
                           int offset_permille, VpRect *src_out)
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

    int64_t sn = (sar_num > 0 && sar_den > 0) ? (int64_t)sar_num : 1;
    int64_t sd = (sar_num > 0 && sar_den > 0) ? (int64_t)sar_den : 1;
    int64_t lhs = (int64_t)sw * sn * (int64_t)th;
    int64_t rhs = (int64_t)sh * sd * (int64_t)tw;
    if (lhs < rhs) {
        int64_t denom = sd * (int64_t)tw;
        int ch = (int)(((int64_t)sw * sn * (int64_t)th + denom / 2) / denom);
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
        int64_t denom = sn * (int64_t)th;
        int cw = (int)(((int64_t)sh * sd * (int64_t)tw + denom / 2) / denom);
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

void vp_calc_crop_rect(int sw, int sh, int tw, int th,
                       int crop_enabled, int offset_permille, VpRect *src_out)
{
    vp_calc_crop_rect_sar(sw, sh, 1, 1, tw, th, crop_enabled, offset_permille, src_out);
}

void vp_calc_fit_rect(int sw, int sh, int sar_num, int sar_den,
                      int vp_x, int vp_y, int vp_w, int vp_h, VpRect *dst_out)
{
    if (!dst_out) return;
    if (sw <= 0 || sh <= 0 || vp_w <= 0 || vp_h <= 0) {
        *dst_out = (VpRect){ vp_x, vp_y, 0, 0 };
        return;
    }

    int64_t sn = (sar_num > 0 && sar_den > 0) ? (int64_t)sar_num : 1;
    int64_t sd = (sar_num > 0 && sar_den > 0) ? (int64_t)sar_den : 1;
    int64_t dar_w = (int64_t)sw * sn;
    int64_t dar_h = (int64_t)sh * sd;
    int64_t lhs = dar_w * (int64_t)vp_h;
    int64_t rhs = dar_h * (int64_t)vp_w;

    int dw = vp_w;
    int dh = vp_h;
    if (lhs > rhs) {
        /* 源画面更宽（如 21:9 落入 16:9）：满宽，上下居中黑边 */
        dw = vp_w;
        dh = (int)(((int64_t)vp_w * dar_h + dar_w / 2) / dar_w);
        dh &= ~1;
        if (dh < 2) dh = (vp_h >= 2) ? 2 : vp_h;
        if (dh > vp_h) dh = vp_h;
    } else if (lhs < rhs) {
        /* 源画面更窄/竖屏（如 4:3、1:1、9:16 落入 16:9）：满高，左右居中黑边 */
        dh = vp_h;
        dw = (int)(((int64_t)vp_h * dar_w + dar_h / 2) / dar_h);
        dw &= ~1;
        if (dw < 2) dw = (vp_w >= 2) ? 2 : vp_w;
        if (dw > vp_w) dw = vp_w;
    }

    int dx = vp_x + (vp_w - dw) / 2;
    int dy = vp_y + (vp_h - dh) / 2;
    *dst_out = (VpRect){ dx, dy, dw, dh };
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
