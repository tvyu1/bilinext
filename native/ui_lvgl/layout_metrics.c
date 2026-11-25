#include "ui_lvgl/layout_metrics.h"
#include "common/clamp.h"

#include <math.h>
#include <stdio.h>

#define LM_REF_H 172.0f /* C-06 唯一基准高豁免点 */

static LayoutMetrics g_lm;

const LayoutMetrics *lm_get(void)
{
    return &g_lm;
}

void lm_update(int W, int H)
{
    if (W <= 0 || H <= 0) {
        fprintf(stderr, "LM_REJECT W=%d H=%d\n", W, H);
        return;
    }

    LayoutMetrics m = g_lm;
    m.W = W;
    m.H = H;
    m.s = lm_clampf((float)H / LM_REF_H, 0.85f, 2.2f);

    int by_h = (int)lroundf((float)H * 16.0f / 9.0f);
    int by_w = (int)lroundf((float)W * 0.54f);
    m.videoW = by_h < by_w ? by_h : by_w;
    m.videoH = (int)lroundf((float)m.videoW * 9.0f / 16.0f);
    m.dmFont = lm_clampi((int)lroundf((float)H * 0.08f), 12, 20);
    m.trackCount = lm_clampi((int)floorf((float)m.videoH * 0.75f / (float)(m.dmFont + 4)), 4, 8);

    /* T3.1 补齐 UI 字段（上方 T2.5 四条公式禁止修改） */
    m.pad       = (int)lroundf(8.0f * m.s);
    m.navW      = (int)lroundf(44.0f * m.s);
    m.barH      = (int)lroundf(22.0f * m.s);
    m.topH      = (int)lroundf(40.0f * m.s);
    m.cardH     = H - 2 * m.pad;
    m.coverH    = (int)lroundf((float)m.cardH * 0.64f);
    int cw_lo   = (int)lroundf(170.0f * m.s);
    int cw_hi   = (int)lroundf((float)(W - m.navW) * 0.42f);
    if (cw_lo > cw_hi) cw_lo = cw_hi;
    m.cardW     = lm_clampi((int)lroundf((float)m.coverH * 16.0f / 9.0f), cw_lo, cw_hi);
    m.fontTitle = lm_clampi((int)lroundf(13.0f * m.s), 12, 22);
    m.fontBody  = lm_clampi((int)lroundf(12.0f * m.s), 11, 20);
    m.fontMeta  = lm_clampi((int)lroundf(10.0f * m.s), 10, 16);

    g_lm = m;
}

int lm_video_rect(int mode, int *x, int *y, int *w, int *h)
{
    if (!x || !y || !w || !h) return -1;
    if (g_lm.W <= 0 || g_lm.H <= 0) return -1;

    if (mode == 0) {
        *w = g_lm.videoW;
        *h = g_lm.videoH;
        *x = 0;
        *y = (g_lm.H - *h) / 2;
        return 0;
    }
    if (mode == 1) {
        int hh = (int)lroundf((float)g_lm.W * 9.0f / 16.0f);
        if (hh <= g_lm.H) {
            *w = g_lm.W;
            *h = hh;
            *x = 0;
            *y = (g_lm.H - hh) / 2;
        } else {
            *h = g_lm.H;
            *w = (int)lroundf((float)g_lm.H * 16.0f / 9.0f);
            *x = (g_lm.W - *w) / 2;
            *y = 0;
        }
        return 0;
    }
    if (mode == 2) {
        *x = 0;
        *y = 0;
        *w = g_lm.W;
        *h = g_lm.H;
        return 0;
    }
    return -1;
}
