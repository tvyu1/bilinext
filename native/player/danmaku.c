#include "player/danmaku.h"
#include "player/dm_seg.pb.h"
#include "ui_lvgl/layout_metrics.h"
#include "common/clamp.h"
#include "common/json_lite.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOST_TEST
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

#define DM_MAX_TRACKS     8
#define DM_DURATION_MS    5000
#define DM_LRU_BUDGET     (2 * 1024 * 1024)
#define DM_LRU_SLOTS      256
#define DM_HASH_SIZE      512
#define DM_HASH_MASK      (DM_HASH_SIZE - 1)

typedef struct {
    DmElem elem;
    int64_t start_ms;
    int track;
    int text_w;
    int active;
} DmActive;

typedef struct {
    uint32_t cp;
    int px;
    int w, h;
    int left, top;
    int advance;
    uint8_t *alpha;
    uint32_t stamp;
    int used;
} GlyphSlot;

static pthread_mutex_t g_dm_mu = PTHREAD_MUTEX_INITIALIZER;
static DmElem *g_heap = NULL;
static int g_heap_len = 0;
static int g_heap_cap = 0;
static DmActive g_active[DM_MAX_TRACKS];
static uint32_t g_missing_glyphs = 0;
static DmConfig g_dm_cfg = { 85, 0, 100, 0 }; /* max_tracks=0 跟随 lm->trackCount */
static int g_sub_avoid = 0;

static GlyphSlot g_lru[DM_LRU_SLOTS];
static int16_t g_dm_hash[DM_HASH_SIZE]; /* 0=空, -1=墓碑, >0=slot+1 */
static int g_dm_tombstones = 0;
static int g_lru_bytes = 0;
static uint32_t g_lru_tick = 0;

#ifndef HOST_TEST
static FT_Library g_ft_lib = NULL;
static FT_Face g_ft_face = NULL;
static int g_ft_tried = 0;
static int g_ft_cur_px = 0;
#endif

/* ---------------------------------------------------------------- 最小堆 */

static void heap_swap(DmElem *a, DmElem *b)
{
    DmElem t = *a;
    *a = *b;
    *b = t;
}

static void heap_push(const DmElem *el)
{
    if (g_heap_len >= g_heap_cap) {
        int ncap = g_heap_cap ? g_heap_cap * 2 : 64;
        DmElem *nh = (DmElem *)realloc(g_heap, (size_t)ncap * sizeof *nh);
        if (!nh) return;
        g_heap = nh;
        g_heap_cap = ncap;
    }
    int i = g_heap_len++;
    g_heap[i] = *el;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (g_heap[p].progress_ms <= g_heap[i].progress_ms) break;
        heap_swap(&g_heap[p], &g_heap[i]);
        i = p;
    }
}

static int heap_pop(DmElem *out)
{
    if (g_heap_len <= 0) return -1;
    *out = g_heap[0];
    g_heap[0] = g_heap[--g_heap_len];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1;
        int r = 2 * i + 2;
        int s = i;
        if (l < g_heap_len && g_heap[l].progress_ms < g_heap[s].progress_ms) s = l;
        if (r < g_heap_len && g_heap[r].progress_ms < g_heap[s].progress_ms) s = r;
        if (s == i) break;
        heap_swap(&g_heap[i], &g_heap[s]);
        i = s;
    }
    return 0;
}

/* ---------------------------------------------------------------- UTF-8 与像素图集 */

static uint32_t utf8_next(const char **p)
{
    const uint8_t *s = (const uint8_t *)(*p);
    if (!s || !*s) return 0;
    uint32_t cp;
    if (s[0] < 0x80) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (uint32_t)(s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
             ((uint32_t)(s[2] & 0x3F) << 6) | (uint32_t)(s[3] & 0x3F);
        *p += 4;
    } else {
        cp = '?';
        *p += 1;
    }
    return cp;
}

static inline uint32_t dm_hash_key(uint32_t cp, int px)
{
    return ((cp * 2654435761u) ^ ((uint32_t)px * 40503u)) & DM_HASH_MASK;
}

static void dm_hash_rebuild(void)
{
    memset(g_dm_hash, 0, sizeof g_dm_hash);
    g_dm_tombstones = 0;
    for (int i = 0; i < DM_LRU_SLOTS; i++) {
        if (!g_lru[i].used) continue;
        uint32_t idx = dm_hash_key(g_lru[i].cp, g_lru[i].px);
        for (int p = 0; p < DM_HASH_SIZE; p++) {
            if (g_dm_hash[idx] == 0) {
                g_dm_hash[idx] = (int16_t)(i + 1);
                break;
            }
            idx = (idx + 1u) & DM_HASH_MASK;
        }
    }
}

static int dm_hash_find(uint32_t cp, int px)
{
    uint32_t idx = dm_hash_key(cp, px);
    for (int p = 0; p < DM_HASH_SIZE; p++) {
        int16_t v = g_dm_hash[idx];
        if (v == 0) return -1;
        if (v > 0) {
            int s = v - 1;
            if (g_lru[s].used && g_lru[s].cp == cp && g_lru[s].px == px) return s;
        }
        idx = (idx + 1u) & DM_HASH_MASK;
    }
    return -1;
}

static void dm_hash_remove(uint32_t cp, int px)
{
    uint32_t idx = dm_hash_key(cp, px);
    for (int p = 0; p < DM_HASH_SIZE; p++) {
        int16_t v = g_dm_hash[idx];
        if (v == 0) break;
        if (v > 0) {
            int s = v - 1;
            if (g_lru[s].cp == cp && g_lru[s].px == px) {
                g_dm_hash[idx] = -1;
                g_dm_tombstones++;
                if (g_dm_tombstones >= DM_HASH_SIZE / 4) dm_hash_rebuild();
                break;
            }
        }
        idx = (idx + 1u) & DM_HASH_MASK;
    }
}

static void dm_hash_insert(uint32_t cp, int px, int slot)
{
    if (g_dm_tombstones >= DM_HASH_SIZE / 4) dm_hash_rebuild();
    uint32_t idx = dm_hash_key(cp, px);
    int first_tomb = -1;
    for (int p = 0; p < DM_HASH_SIZE; p++) {
        int16_t v = g_dm_hash[idx];
        if (v == 0) {
            if (first_tomb >= 0) {
                g_dm_hash[first_tomb] = (int16_t)(slot + 1);
                g_dm_tombstones--;
            } else {
                g_dm_hash[idx] = (int16_t)(slot + 1);
            }
            return;
        }
        if (v == -1 && first_tomb < 0) first_tomb = (int)idx;
        idx = (idx + 1u) & DM_HASH_MASK;
    }
    if (first_tomb >= 0) {
        g_dm_hash[first_tomb] = (int16_t)(slot + 1);
        g_dm_tombstones--;
    }
}

static void lru_evict_one(void)
{
    int best = -1;
    uint32_t min_st = 0xFFFFFFFFu;
    for (int i = 0; i < DM_LRU_SLOTS; i++) {
        if (g_lru[i].used && g_lru[i].stamp < min_st) {
            min_st = g_lru[i].stamp;
            best = i;
        }
    }
    if (best >= 0) {
        dm_hash_remove(g_lru[best].cp, g_lru[best].px);
        g_lru_bytes -= g_lru[best].w * g_lru[best].h;
        if (g_lru_bytes < 0) g_lru_bytes = 0;
        free(g_lru[best].alpha);
        memset(&g_lru[best], 0, sizeof g_lru[best]);
    }
}

static const GlyphSlot *get_glyph(uint32_t cp, int px)
{
    int hit = dm_hash_find(cp, px);
    if (hit >= 0) {
        g_lru[hit].stamp = ++g_lru_tick;
        return &g_lru[hit];
    }

#ifndef HOST_TEST
    if (!g_ft_tried) {
        g_ft_tried = 1;
        if (FT_Init_FreeType(&g_ft_lib) == 0) {
            static const char *fonts[] = {
                "/etc/miniapp/resources/fonts/HarmonyOS_Sans_SC_Regular.ttf",
                "/etc/miniapp/resources/fonts/Alibaba-PuHuiTi-Regular.otf",
                "/etc/miniapp/resources/fonts/NotoSans-Regular.ttf"
            };
            for (unsigned fi = 0; fi < sizeof fonts / sizeof fonts[0]; fi++) {
                if (FT_New_Face(g_ft_lib, fonts[fi], 0, &g_ft_face) == 0) break;
                g_ft_face = NULL;
            }
        }
    }

    if (g_ft_face) {
        if (g_ft_cur_px != px) {
            FT_Set_Pixel_Sizes(g_ft_face, 0, (FT_UInt)px);
            g_ft_cur_px = px;
        }
        FT_UInt gi = FT_Get_Char_Index(g_ft_face, cp);
        if (gi == 0) {
            g_missing_glyphs++;
            gi = FT_Get_Char_Index(g_ft_face, '?');
        }
        if (gi != 0 && FT_Load_Glyph(g_ft_face, gi, FT_LOAD_RENDER) == 0) {
            FT_GlyphSlot gs = g_ft_face->glyph;
            int gw = (int)gs->bitmap.width;
            int gh = (int)gs->bitmap.rows;
            int bytes = gw * gh;
            while (g_lru_bytes + bytes > DM_LRU_BUDGET) {
                lru_evict_one();
            }
            int slot = -1;
            for (int i = 0; i < DM_LRU_SLOTS; i++) {
                if (!g_lru[i].used) { slot = i; break; }
            }
            if (slot < 0) {
                lru_evict_one();
                for (int i = 0; i < DM_LRU_SLOTS; i++) {
                    if (!g_lru[i].used) { slot = i; break; }
                }
            }
            if (slot >= 0) {
                uint8_t *abuf = bytes > 0 ? (uint8_t *)malloc((size_t)bytes) : NULL;
                if (bytes == 0 || abuf) {
                    for (int r = 0; r < gh; r++) {
                        memcpy(abuf + r * gw, gs->bitmap.buffer + r * gs->bitmap.pitch, (size_t)gw);
                    }
                    g_lru[slot].cp = cp;
                    g_lru[slot].px = px;
                    g_lru[slot].w = gw;
                    g_lru[slot].h = gh;
                    g_lru[slot].left = gs->bitmap_left;
                    g_lru[slot].top = gs->bitmap_top;
                    g_lru[slot].advance = (int)(gs->advance.x >> 6);
                    g_lru[slot].alpha = abuf;
                    g_lru[slot].stamp = ++g_lru_tick;
                    g_lru[slot].used = 1;
                    g_lru_bytes += bytes;
                    dm_hash_insert(cp, px, slot);
                    return &g_lru[slot];
                }
            }
        }
    }
#endif
    return NULL;
}

static int measure_text_px(const char *s, int px)
{
    int w = 0;
    const char *p = s;
    while (p && *p) {
        uint32_t cp = utf8_next(&p);
        if (!cp) break;
        const GlyphSlot *g = get_glyph(cp, px);
        w += g ? (g->advance > 0 ? g->advance : px / 2) : (cp < 0x80 ? (px * 3) / 5 : px);
    }
    return w > 0 ? w : px;
}

static inline void blend_px(uint8_t *dst, uint8_t b, uint8_t g, uint8_t r, uint8_t a)
{
    if (a == 0) return;
    if (a == 255) {
        dst[0] = b; dst[1] = g; dst[2] = r; dst[3] = 255;
        return;
    }
    uint32_t ia = 255u - a;
    dst[0] = dm_div255(dst[0] * ia + b * a);
    dst[1] = dm_div255(dst[1] * ia + g * a);
    dst[2] = dm_div255(dst[2] * ia + r * a);
    dst[3] = 255;
}

static void draw_fallback_glyph(uint8_t *bgra, int buf_w, int buf_h, int stride,
                                int gx, int gy, int px, uint32_t color, int opacity_pct)
{
    int gw = (px * 3) / 5;
    int gh = (px * 4) / 5;
    if (gw < 3) gw = 3;
    if (gh < 4) gh = 4;
    uint8_t r = (uint8_t)((color >> 16) & 0xFF);
    uint8_t g = (uint8_t)((color >> 8) & 0xFF);
    uint8_t b = (uint8_t)(color & 0xFF);
    uint8_t fa = (uint8_t)((220 * opacity_pct) / 100);

    for (int row = 0; row < gh; row++) {
        int py = gy + row;
        if (py < 0 || py >= buf_h) continue;
        for (int col = 0; col < gw; col++) {
            int pxx = gx + col;
            if (pxx < 0 || pxx >= buf_w) continue;
            if (row == 0 || row == gh - 1 || col == 0 || col == gw - 1 || row == gh / 2) {
                blend_px(bgra + py * stride + pxx * 4, b, g, r, fa);
            }
        }
    }
}

/* ---------------------------------------------------------------- 显示设置 */

static DmConfig clamp_cfg(const DmConfig *in)
{
    DmConfig c = { 85, 0, 100, 0 };
    if (!in) return c;
    c.opacity_pct = lm_clampi(in->opacity_pct, 40, 100);
    if (in->max_tracks <= 0) c.max_tracks = 0;
    else c.max_tracks = lm_clampi(in->max_tracks, 1, DM_MAX_TRACKS);
    c.speed_pct = lm_clampi(in->speed_pct, 60, 160);
    c.font_delta = lm_clampi(in->font_delta, -4, 4);
    return c;
}

static int eff_duration_ms(const DmConfig *c)
{
    int sp = (c && c->speed_pct > 0) ? c->speed_pct : 100;
    int d = (DM_DURATION_MS * 100) / sp;
    return lm_clampi(d, 2500, 8000);
}

static int eff_font_px(const DmConfig *c)
{
    int base = lm_get()->dmFont > 0 ? lm_get()->dmFont : 14;
    int fd = c ? c->font_delta : 0;
    return lm_clampi(base + fd, 10, 22);
}

void dm_get_config(DmConfig *out)
{
    if (!out) return;
    pthread_mutex_lock(&g_dm_mu);
    *out = g_dm_cfg;
    if (out->max_tracks <= 0) {
        int tc = lm_get()->trackCount;
        out->max_tracks = (tc > 0 && tc <= DM_MAX_TRACKS) ? tc : 4;
    }
    pthread_mutex_unlock(&g_dm_mu);
}

void dm_set_config(const DmConfig *cfg)
{
    DmConfig c = clamp_cfg(cfg);
    pthread_mutex_lock(&g_dm_mu);
    g_dm_cfg = c;
    pthread_mutex_unlock(&g_dm_mu);
}

int dm_load_config(const char *path)
{
    if (!path || !path[0]) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char buf[256];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';

    DmConfig c = { 85, 0, 100, 0 };
    json_lite_get_int(buf, "opacity_pct", &c.opacity_pct);
    json_lite_get_int(buf, "max_tracks", &c.max_tracks);
    json_lite_get_int(buf, "speed_pct", &c.speed_pct);
    json_lite_get_int(buf, "font_delta", &c.font_delta);
    dm_set_config(&c);
    return 0;
}

int dm_save_config(const char *path)
{
    if (!path || !path[0]) return -1;
    DmConfig c;
    dm_get_config(&c);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "{\"opacity_pct\":%d,\"max_tracks\":%d,\"speed_pct\":%d,\"font_delta\":%d}\n",
            c.opacity_pct, c.max_tracks, c.speed_pct, c.font_delta);
    fclose(f);
    return 0;
}

/* ---------------------------------------------------------------- 公开接口 */

int dm_track_count(void)
{
    int mt = __atomic_load_n(&g_dm_cfg.max_tracks, __ATOMIC_RELAXED);
    if (mt > 0) return mt > DM_MAX_TRACKS ? DM_MAX_TRACKS : mt;
    int tc = lm_get()->trackCount;
    if (tc <= 0) tc = 4;
    if (__atomic_load_n(&g_sub_avoid, __ATOMIC_ACQUIRE) && tc >= 3) {
        tc -= 1; /* 字幕激活时自动模式预留底部轨道空间 */
    }
    return tc > DM_MAX_TRACKS ? DM_MAX_TRACKS : tc;
}

void dm_set_subtitle_active(int on)
{
    __atomic_store_n(&g_sub_avoid, on ? 1 : 0, __ATOMIC_RELEASE);
}

int dm_measure_text_px(const char *s, int px)
{
    if (!s || !s[0] || px <= 0) return 0;
    pthread_mutex_lock(&g_dm_mu);
    int w = measure_text_px(s, px);
    pthread_mutex_unlock(&g_dm_mu);
    return w;
}

static void draw_text_locked(uint8_t *bgra, int w, int h, int stride,
                             int x, int y, int px, uint32_t color, int opa_pct, const char *text)
{
    uint8_t r = (uint8_t)((color >> 16) & 0xFF);
    uint8_t g = (uint8_t)((color >> 8) & 0xFF);
    uint8_t b = (uint8_t)(color & 0xFF);
    uint32_t opa_q8 = (uint32_t)((opa_pct * 256 + 50) / 100);
    int cx = x;
    const char *p = text;
    while (p && *p) {
        uint32_t cp = utf8_next(&p);
        if (!cp) break;
        const GlyphSlot *gl = get_glyph(cp, px);
        if (gl && gl->alpha) {
            int gx = cx + gl->left;
            int gy = y + px - gl->top;
            int r0 = gy < 0 ? -gy : 0;
            int r1 = gy + gl->h > h ? h - gy : gl->h;
            int c0 = gx < 0 ? -gx : 0;
            int c1 = gx + gl->w > w ? w - gx : gl->w;
            for (int row = r0; row < r1; row++) {
                int py = gy + row;
                uint8_t *dst_row = bgra + py * stride;
                uint8_t *shd_row = (py + 1 < h) ? (bgra + (py + 1) * stride) : NULL;
                const uint8_t *arow = gl->alpha + row * gl->w;
                for (int col = c0; col < c1; col++) {
                    uint8_t al = arow[col];
                    if (al > 16) {
                        uint32_t sa = ((uint32_t)al * opa_q8) >> 8;
                        if (sa > 255u) sa = 255u;
                        if (sa > 8u) {
                            int pxx = gx + col;
                            if (shd_row && pxx + 1 < w) {
                                blend_px(shd_row + (pxx + 1) * 4, 0, 0, 0, (uint8_t)(sa >> 1));
                            }
                            blend_px(dst_row + pxx * 4, b, g, r, (uint8_t)sa);
                        }
                    }
                }
            }
            cx += gl->advance > 0 ? gl->advance : px / 2;
        } else {
            draw_fallback_glyph(bgra, w, h, stride, cx, y + 1, px, color, opa_pct);
            cx += (cp < 0x80 ? (px * 3) / 5 : px) + 1;
        }
    }
}

void dm_draw_text_bgra(uint8_t *bgra, int w, int h, int stride,
                       int x, int y, int px, uint32_t color, int opa_pct, const char *text)
{
    if (!bgra || w <= 0 || h <= 0 || stride < w * 4 || !text || !text[0] || px <= 0) return;
    pthread_mutex_lock(&g_dm_mu);
    draw_text_locked(bgra, w, h, stride, x, y, px, color, opa_pct, text);
    pthread_mutex_unlock(&g_dm_mu);
}

void dm_clear(void)
{
    pthread_mutex_lock(&g_dm_mu);
    free(g_heap);
    g_heap = NULL;
    g_heap_len = 0;
    g_heap_cap = 0;
    memset(g_active, 0, sizeof g_active);
    pthread_mutex_unlock(&g_dm_mu);
}

static int heap_contains(const DmElem *el)
{
    for (int i = 0; i < g_heap_len; ++i) {
        if (el->id > 0 && g_heap[i].id == el->id) return 1;
        if (g_heap[i].progress_ms == el->progress_ms &&
            strcmp(g_heap[i].content, el->content) == 0) {
            return 1;
        }
    }
    for (int t = 0; t < DM_MAX_TRACKS; ++t) {
        if (!g_active[t].active) continue;
        if (el->id > 0 && g_active[t].elem.id == el->id) return 1;
        if (g_active[t].elem.progress_ms == el->progress_ms &&
            strcmp(g_active[t].elem.content, el->content) == 0) {
            return 1;
        }
    }
    return 0;
}

int dm_load_seg(const uint8_t *buf, size_t len)
{
    DmElem *elems = NULL;
    int count = 0;
    if (dm_seg_decode(buf, len, &elems, &count) != 0) return -1;

    pthread_mutex_lock(&g_dm_mu);
    free(g_heap);
    g_heap = NULL;
    g_heap_len = 0;
    g_heap_cap = 0;
    memset(g_active, 0, sizeof g_active);
    for (int i = 0; i < count; i++) {
        heap_push(&elems[i]);
    }
    pthread_mutex_unlock(&g_dm_mu);

    free(elems);
    return 0;
}

int dm_append_seg(const uint8_t *buf, size_t len)
{
    DmElem *elems = NULL;
    int count = 0;
    if (dm_seg_decode(buf, len, &elems, &count) != 0) return -1;

    pthread_mutex_lock(&g_dm_mu);
    for (int i = 0; i < count; i++) {
        if (!heap_contains(&elems[i])) {
            heap_push(&elems[i]);
        }
    }
    pthread_mutex_unlock(&g_dm_mu);

    free(elems);
    return 0;
}

static int64_t g_last_tick_pts = 0;

int dm_tick(int64_t pts_ms)
{
    int max_tracks = dm_track_count();

    pthread_mutex_lock(&g_dm_mu);
    DmConfig cfg = g_dm_cfg;
    int dur_ms = eff_duration_ms(&cfg);
    int font_px = eff_font_px(&cfg);
    g_last_tick_pts = pts_ms;

    /* 清理过期弹幕 */
    for (int t = 0; t < DM_MAX_TRACKS; t++) {
        if (!g_active[t].active) continue;
        if (t >= max_tracks || pts_ms < g_active[t].start_ms ||
            (pts_ms - g_active[t].start_ms) > dur_ms) {
            g_active[t].active = 0;
        }
    }

    /* 到期出堆并严格从顶部轨道向下分配，兼顾底部字幕区域 */
    while (g_heap_len > 0 && (int64_t)g_heap[0].progress_ms <= pts_ms) {
        DmElem el;
        heap_pop(&el);
        if (pts_ms - (int64_t)el.progress_ms > dur_ms) {
            continue;
        }
        int free_t = -1;
        for (int t = 0; t < max_tracks; t++) {
            if (!g_active[t].active) {
                free_t = t;
                break;
            }
        }
        if (free_t >= 0) {
            g_active[free_t].elem = el;
            g_active[free_t].start_ms = (int64_t)el.progress_ms;
            g_active[free_t].track = free_t;
            g_active[free_t].text_w = measure_text_px(el.content, font_px);
            g_active[free_t].active = 1;
        }
    }

    int cnt = 0;
    for (int t = 0; t < max_tracks; t++) {
        if (g_active[t].active) {
            cnt++;
        }
    }
    pthread_mutex_unlock(&g_dm_mu);
    return cnt;
}

int dm_render(uint8_t *bgra, int w, int h, int stride)
{
    if (!bgra || w <= 0 || h <= 0 || stride < w * 4) return -1;
    int max_tracks = dm_track_count();
    int rendered = 0;

    pthread_mutex_lock(&g_dm_mu);
    DmConfig cfg = g_dm_cfg;
    int dur_ms = eff_duration_ms(&cfg);
    int font_px = eff_font_px(&cfg);
    int opa = cfg.opacity_pct;
    int row_h = font_px + 4;

    int eff_h = __atomic_load_n(&g_sub_avoid, __ATOMIC_ACQUIRE) ? ((h * 76) / 100) : h;

    for (int t = 0; t < max_tracks; t++) {
        if (!g_active[t].active) continue;
        const DmActive *a = &g_active[t];
        int64_t elapsed = g_last_tick_pts - a->start_ms;
        if (elapsed < 0) elapsed = 0;
        if (elapsed > dur_ms) elapsed = dur_ms;

        int span = w + a->text_w;
        int x0 = w - (int)((elapsed * (int64_t)span) / dur_ms);
        int y0 = t * row_h + 2;
        if (y0 + font_px > eff_h) continue;

        draw_text_locked(bgra, w, h, stride, x0, y0, font_px, a->elem.color, opa, a->elem.content);
        rendered++;
    }
    pthread_mutex_unlock(&g_dm_mu);
    return rendered;
}

int dm_active_count(void)
{
    int max_tracks = dm_track_count();
    int cnt = 0;
    pthread_mutex_lock(&g_dm_mu);
    for (int t = 0; t < max_tracks; t++) {
        if (g_active[t].active) cnt++;
    }
    pthread_mutex_unlock(&g_dm_mu);
    return cnt;
}

uint32_t dm_missing_glyphs(void)
{
    return g_missing_glyphs;
}
