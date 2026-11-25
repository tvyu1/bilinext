#include "player/viewport.h"
#include "ui_lvgl/layout_metrics.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

static VpRect g_vp[2];
static int g_front = 0;
static int g_mode = 0;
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
