#include "ui_lvgl/nav_icons.h"

#include <stdlib.h>
#include <string.h>

#define NI_RGB_ACTIVE   0xFFFFFFu
#define NI_RGB_INACTIVE 0xB8C2D4u

static float ni_fabsf(float v) { return v < 0.0f ? -v : v; }
static float ni_minf(float a, float b) { return a < b ? a : b; }
static float ni_maxf(float a, float b) { return a > b ? a : b; }
static float ni_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float ni_sqrtf(float x)
{
    if (x <= 0.0f) return 0.0f;
    float r = x > 1.0f ? x * 0.5f : 1.0f;
    for (int i = 0; i < 7; ++i) {
        r = 0.5f * (r + x / r);
    }
    return r;
}

static float sd_seg(float px, float py, float ax, float ay, float bx, float by)
{
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float denom = bax * bax + bay * bay;
    float h = denom > 1e-6f ? ni_clampf((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    float dx = pax - bax * h;
    float dy = pay - bay * h;
    return ni_sqrtf(dx * dx + dy * dy);
}

static float sd_poly_outline(float px, float py, const float *pts, int n, int closed)
{
    float d = 1e6f;
    int last = closed ? n : (n - 1);
    for (int i = 0; i < last; ++i) {
        int j = (i + 1) % n;
        d = ni_minf(d, sd_seg(px, py, pts[i * 2], pts[i * 2 + 1], pts[j * 2], pts[j * 2 + 1]));
    }
    return d;
}

static float sd_circle(float px, float py, float cx, float cy, float r)
{
    float dx = px - cx, dy = py - cy;
    return ni_sqrtf(dx * dx + dy * dy) - r;
}

static float sd_round_box(float px, float py, float bx, float by, float r)
{
    float qx = ni_fabsf(px) - bx + r;
    float qy = ni_fabsf(py) - by + r;
    float mx = ni_maxf(qx, 0.0f), my = ni_maxf(qy, 0.0f);
    return ni_sqrtf(mx * mx + my * my) + ni_minf(ni_maxf(qx, qy), 0.0f) - r;
}

static float sd_icon(NavIconId id, float x, float y)
{
    const float stroke = 0.095f;
    switch (id) {
    case NAV_ICON_HOME: {
        static const float roof[] = { -0.74f, -0.04f, 0.0f, -0.72f, 0.74f, -0.04f };
        static const float body[] = {
            -0.54f, 0.04f, -0.54f, 0.68f, -0.20f, 0.68f, -0.20f, 0.24f,
             0.20f, 0.24f,  0.20f, 0.68f,  0.54f, 0.68f,  0.54f, 0.04f
        };
        float d = sd_poly_outline(x, y, roof, 3, 0);
        d = ni_minf(d, sd_poly_outline(x, y, body, 8, 0));
        return d - stroke;
    }
    case NAV_ICON_HOT: {
        /* 锥形圆底火焰轮廓 + 底部小火苗反白点 */
        float t = ni_clampf((0.22f - y) / 0.96f, 0.0f, 1.0f);
        float r = 0.54f * (1.0f - 0.88f * t);
        float cx = 0.08f * t * (1.0f - t);
        float dy = y > 0.22f ? (y - 0.22f) : 0.0f;
        float d_outer = ni_sqrtf((x - cx) * (x - cx) + dy * dy) - r;
        float d_rim = ni_fabsf(d_outer) - stroke;
        float d_tongue = sd_circle(x, y, 0.02f, 0.34f, 0.14f);
        return ni_minf(d_rim, d_tongue);
    }
    case NAV_ICON_DYN: {
        static const float star4[] = {
            0.0f, -0.74f,  0.22f, -0.22f,  0.74f, 0.0f,  0.22f, 0.22f,
            0.0f,  0.74f, -0.22f,  0.22f, -0.74f, 0.0f, -0.22f, -0.22f
        };
        float d = sd_poly_outline(x, y, star4, 8, 1) - (stroke * 0.92f);
        d = ni_minf(d, sd_circle(x, y, 0.0f, 0.0f, 0.14f));
        return d;
    }
    case NAV_ICON_SEARCH: {
        float d_ring = ni_fabsf(sd_circle(x, y, -0.14f, -0.14f, 0.46f));
        float d_handle = sd_seg(x, y, 0.20f, 0.20f, 0.68f, 0.68f);
        return ni_minf(d_ring, d_handle) - stroke;
    }
    case NAV_ICON_USER: {
        float d_head = ni_fabsf(sd_circle(x, y, 0.0f, -0.34f, 0.27f));
        float d_sh = ni_fabsf(sd_circle(x, y, 0.0f, 0.86f, 0.68f));
        if (y < 0.14f || y > 0.72f) d_sh = 1e6f;
        float d_base = sd_seg(x, y, -0.60f, 0.70f, 0.60f, 0.70f);
        return ni_minf(ni_minf(d_head, d_sh), d_base) - stroke;
    }
    case NAV_ICON_HISTORY: {
        float d_ring = ni_fabsf(sd_circle(x, y, 0.04f, 0.04f, 0.58f));
        if (x < -0.10f && y < 0.02f) d_ring = 1e6f;
        float d_arr1 = sd_seg(x, y, -0.54f, -0.12f, -0.72f, -0.36f);
        float d_arr2 = sd_seg(x, y, -0.54f, -0.12f, -0.26f, -0.22f);
        float d_h1 = sd_seg(x, y, 0.04f, 0.04f, 0.04f, -0.32f);
        float d_h2 = sd_seg(x, y, 0.04f, 0.04f, 0.34f, 0.22f);
        float d = ni_minf(ni_minf(d_ring, d_arr1), d_arr2);
        d = ni_minf(d, ni_minf(d_h1, d_h2));
        return d - stroke;
    }
    case NAV_ICON_LATER: {
        float d1 = sd_seg(x, y, -0.66f, -0.48f, 0.52f, -0.48f);
        float d2 = sd_seg(x, y, -0.66f, -0.04f, 0.32f, -0.04f);
        float d3 = sd_seg(x, y, -0.66f,  0.40f, -0.02f, 0.40f);
        static const float tri[] = { 0.16f, 0.08f, 0.72f, 0.38f, 0.16f, 0.68f };
        float dt = sd_poly_outline(x, y, tri, 3, 1);
        float d = ni_minf(ni_minf(d1, d2), ni_minf(d3, dt));
        return d - (stroke * 0.92f);
    }
    case NAV_ICON_FAV: {
        static const float star5[] = {
             0.00f, -0.74f,  0.19f, -0.24f,  0.72f, -0.22f,  0.30f,  0.12f,
             0.45f,  0.66f,  0.00f,  0.35f, -0.45f,  0.66f, -0.30f,  0.12f,
            -0.72f, -0.22f, -0.19f, -0.24f
        };
        return sd_poly_outline(x, y, star5, 10, 1) - (stroke * 0.88f);
    }
    case NAV_ICON_PGC: {
        float d_tv = ni_fabsf(sd_round_box(x, y - 0.14f, 0.64f, 0.48f, 0.16f));
        float d_a1 = sd_seg(x, y, -0.36f, -0.68f, -0.12f, -0.36f);
        float d_a2 = sd_seg(x, y,  0.36f, -0.68f,  0.12f, -0.36f);
        static const float play_tri[] = { -0.14f, -0.06f, 0.24f, 0.14f, -0.14f, 0.34f };
        float d_play = sd_poly_outline(x, y, play_tri, 3, 1) * 0.90f;
        float d = ni_minf(ni_minf(d_tv, d_play), ni_minf(d_a1, d_a2));
        return d - (stroke * 0.88f);
    }
    case NAV_ICON_CACHE: {
        float d_stem = sd_seg(x, y, 0.0f, -0.66f, 0.0f, 0.24f);
        static const float tip[] = { -0.34f, -0.06f, 0.0f, 0.28f, 0.34f, -0.06f };
        static const float tray[] = { -0.62f, 0.26f, -0.62f, 0.64f, 0.62f, 0.64f, 0.62f, 0.26f };
        float d_tip = sd_poly_outline(x, y, tip, 3, 0);
        float d_tray = sd_poly_outline(x, y, tray, 4, 0);
        return ni_minf(d_stem, ni_minf(d_tip, d_tray)) - stroke;
    }
    default:
        return 1e6f;
    }
}

int nav_icon_render_argb(NavIconId id, int sz, uint32_t rgb, uint8_t *out_bgra)
{
    if (id < 0 || id >= NAV_ICON_COUNT || sz < 12 || sz > 64 || !out_bgra) return -1;

    uint8_t cr = (uint8_t)((rgb >> 16) & 0xFFu);
    uint8_t cg = (uint8_t)((rgb >> 8) & 0xFFu);
    uint8_t cb = (uint8_t)(rgb & 0xFFu);
    float aa = 2.0f / (float)sz; /* 约 1 像素过渡软边缘 */

    for (int py = 0; py < sz; ++py) {
        for (int px = 0; px < sz; ++px) {
            float cov = 0.0f;
            for (int sy = 0; sy < 2; ++sy) {
                float ny = (((float)py + 0.25f + 0.5f * (float)sy) / (float)sz) * 2.0f - 1.0f;
                for (int sx = 0; sx < 2; ++sx) {
                    float nx = (((float)px + 0.25f + 0.5f * (float)sx) / (float)sz) * 2.0f - 1.0f;
                    float d = sd_icon(id, nx, ny);
                    float s_cov = ni_clampf(0.5f - d / aa, 0.0f, 1.0f);
                    cov += s_cov;
                }
            }
            cov *= 0.25f;
            int a = (int)(cov * 255.0f + 0.5f);
            if (a < 0) a = 0;
            if (a > 255) a = 255;
            size_t off = ((size_t)py * (size_t)sz + (size_t)px) * 4u;
            out_bgra[off + 0] = cb;
            out_bgra[off + 1] = cg;
            out_bgra[off + 2] = cr;
            out_bgra[off + 3] = (uint8_t)a;
        }
    }
    return 0;
}

#ifndef HOST_TEST

typedef struct {
    lv_image_dsc_t dsc;
    uint8_t *px;
    int sz;
    int ready;
} NavIconSlot;

static NavIconSlot g_icon_cache[NAV_ICON_COUNT][2];

const lv_image_dsc_t *nav_icon_get_dsc(NavIconId id, int sz, int active)
{
    if (id < 0 || id >= NAV_ICON_COUNT || sz < 12 || sz > 64) return NULL;
    int a = active ? 1 : 0;
    NavIconSlot *sl = &g_icon_cache[id][a];
    if (sl->ready && sl->px && sl->sz == sz) {
        return &sl->dsc;
    }

    if (sl->px) {
        lv_image_cache_drop(&sl->dsc);
        free(sl->px);
        sl->px = NULL;
    }
    memset(&sl->dsc, 0, sizeof sl->dsc);
    sl->ready = 0;

    size_t bytes = (size_t)sz * (size_t)sz * 4u;
    uint8_t *buf = (uint8_t *)malloc(bytes);
    if (!buf) return NULL;
    if (nav_icon_render_argb(id, sz, a ? NI_RGB_ACTIVE : NI_RGB_INACTIVE, buf) != 0) {
        free(buf);
        return NULL;
    }

    sl->px = buf;
    sl->sz = sz;
    sl->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    sl->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    sl->dsc.header.w = (uint32_t)sz;
    sl->dsc.header.h = (uint32_t)sz;
    sl->dsc.header.stride = (uint32_t)sz * 4u;
    sl->dsc.data_size = (uint32_t)bytes;
    sl->dsc.data = buf;
    sl->ready = 1;
    return &sl->dsc;
}

void nav_icons_clear_cache(void)
{
    for (int i = 0; i < NAV_ICON_COUNT; ++i) {
        for (int a = 0; a < 2; ++a) {
            if (g_icon_cache[i][a].px) {
                lv_image_cache_drop(&g_icon_cache[i][a].dsc);
                free(g_icon_cache[i][a].px);
                g_icon_cache[i][a].px = NULL;
            }
            memset(&g_icon_cache[i][a].dsc, 0, sizeof g_icon_cache[i][a].dsc);
            g_icon_cache[i][a].sz = 0;
            g_icon_cache[i][a].ready = 0;
        }
    }
}

#endif /* HOST_TEST */
