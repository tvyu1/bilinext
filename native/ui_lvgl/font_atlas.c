#include "ui_lvgl/font_atlas.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOST_TEST
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

#define FA_DEFAULT_BUDGET (2 * 1024 * 1024)
#define FA_SLOTS          1024
#define FA_HASH_SIZE      2048
#define FA_HASH_MASK      (FA_HASH_SIZE - 1)
#define FA_MAX_FONTS      8

static pthread_mutex_t g_fa_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_budget = FA_DEFAULT_BUDGET;
static int g_bytes = 0;

int fa_cache_bytes(void)
{
    pthread_mutex_lock(&g_fa_mu);
    int b = g_bytes;
    pthread_mutex_unlock(&g_fa_mu);
    return b;
}

int fa_set_budget(int bytes)
{
    if (bytes <= 0) return -1;
    pthread_mutex_lock(&g_fa_mu);
    g_budget = bytes;
    pthread_mutex_unlock(&g_fa_mu);
    return 0;
}

#ifndef HOST_TEST

typedef struct {
    uint32_t cp;
    int px;
    uint16_t w, h;
    int16_t ofs_x, ofs_y;
    uint16_t adv_w;
    uint8_t *alpha;
    uint32_t stamp;
    int used;
} FaGlyph;

typedef struct {
    int px;
    lv_font_t font;
} FaFontInst;

static FaGlyph g_slots[FA_SLOTS];
static int16_t g_ht[FA_HASH_SIZE]; /* -1=空 -2=墓碑 0..FA_SLOTS-1=槽位索引 */
static int g_ht_init = 0;
static int g_tombstones = 0;
static uint32_t g_stamp = 0;
static FT_Library g_ft = NULL;
static FT_Face g_face = NULL;
static int g_ft_init = 0;
static int g_ft_cur_px = 0;
static FaFontInst g_fonts[FA_MAX_FONTS];
static int g_font_cnt = 0;

static inline uint32_t fa_hash_key(uint32_t cp, int px)
{
    uint32_t h = cp * 2654435761u ^ ((uint32_t)px * 40503u);
    return (h ^ (h >> 11)) & FA_HASH_MASK;
}

static void fa_ht_rebuild_locked(void)
{
    for (int i = 0; i < FA_HASH_SIZE; ++i) g_ht[i] = -1;
    g_tombstones = 0;
    g_ht_init = 1;
    for (int s = 0; s < FA_SLOTS; ++s) {
        if (!g_slots[s].used) continue;
        uint32_t idx = fa_hash_key(g_slots[s].cp, g_slots[s].px);
        while (g_ht[idx] >= 0) {
            idx = (idx + 1u) & FA_HASH_MASK;
        }
        g_ht[idx] = (int16_t)s;
    }
}

static int fa_ht_find_locked(uint32_t cp, int px)
{
    if (!g_ht_init) fa_ht_rebuild_locked();
    uint32_t idx = fa_hash_key(cp, px);
    for (int probe = 0; probe < FA_HASH_SIZE; ++probe) {
        int16_t v = g_ht[idx];
        if (v == -1) return -1;
        if (v >= 0 && g_slots[v].used && g_slots[v].cp == cp && g_slots[v].px == px) {
            return (int)v;
        }
        idx = (idx + 1u) & FA_HASH_MASK;
    }
    return -1;
}

static void fa_ht_insert_locked(uint32_t cp, int px, int slot)
{
    if (!g_ht_init) fa_ht_rebuild_locked();
    uint32_t idx = fa_hash_key(cp, px);
    for (int probe = 0; probe < FA_HASH_SIZE; ++probe) {
        int16_t v = g_ht[idx];
        if (v < 0) {
            if (v == -2 && g_tombstones > 0) g_tombstones--;
            g_ht[idx] = (int16_t)slot;
            return;
        }
        idx = (idx + 1u) & FA_HASH_MASK;
    }
}

static void fa_ht_remove_locked(uint32_t cp, int px, int slot)
{
    if (!g_ht_init) return;
    uint32_t idx = fa_hash_key(cp, px);
    for (int probe = 0; probe < FA_HASH_SIZE; ++probe) {
        int16_t v = g_ht[idx];
        if (v == -1) break;
        if (v == (int16_t)slot) {
            g_ht[idx] = -2;
            g_tombstones++;
            if (g_tombstones >= FA_HASH_SIZE / 4) {
                fa_ht_rebuild_locked();
            }
            return;
        }
        idx = (idx + 1u) & FA_HASH_MASK;
    }
}

static int evict_one_locked(void)
{
    int best = -1;
    uint32_t min_s = 0xFFFFFFFFu;
    for (int i = 0; i < FA_SLOTS; ++i) {
        if (g_slots[i].used && g_slots[i].stamp < min_s) {
            min_s = g_slots[i].stamp;
            best = i;
        }
    }
    if (best >= 0) {
        fa_ht_remove_locked(g_slots[best].cp, g_slots[best].px, best);
        g_bytes -= (int)g_slots[best].w * (int)g_slots[best].h;
        if (g_bytes < 0) g_bytes = 0;
        free(g_slots[best].alpha);
        memset(&g_slots[best], 0, sizeof g_slots[best]);
    }
    return best;
}

static FaGlyph *lookup_or_render_locked(uint32_t cp, int px, int *out_slot)
{
    int hit = fa_ht_find_locked(cp, px);
    if (hit >= 0) {
        g_slots[hit].stamp = ++g_stamp;
        if (out_slot) *out_slot = hit;
        return &g_slots[hit];
    }

    if (!g_ft_init) {
        g_ft_init = 1;
        if (FT_Init_FreeType(&g_ft) == 0) {
            static const char *paths[] = {
                "/etc/miniapp/resources/fonts/HarmonyOS_Sans_SC_Regular.ttf",
                "/etc/miniapp/resources/fonts/Alibaba-PuHuiTi-Regular.otf",
                "/etc/miniapp/resources/fonts/NotoSans-Regular.ttf"
            };
            for (unsigned i = 0; i < sizeof paths / sizeof paths[0]; ++i) {
                if (FT_New_Face(g_ft, paths[i], 0, &g_face) == 0) break;
                g_face = NULL;
            }
        }
    }
    if (!g_face) return NULL;

    if (g_ft_cur_px != px) {
        FT_Set_Pixel_Sizes(g_face, 0, (FT_UInt)px);
        g_ft_cur_px = px;
    }
    FT_UInt gi = FT_Get_Char_Index(g_face, cp);
    if (gi == 0) return NULL;
    if (FT_Load_Glyph(g_face, gi, FT_LOAD_RENDER) != 0) return NULL;

    FT_GlyphSlot gs = g_face->glyph;
    int gw = (int)gs->bitmap.width;
    int gh = (int)gs->bitmap.rows;
    int bytes = gw * gh;

    while (g_bytes + bytes > g_budget && g_bytes > 0) {
        if (evict_one_locked() < 0) break;
    }

    int slot = -1;
    for (int i = 0; i < FA_SLOTS; ++i) {
        if (!g_slots[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        slot = evict_one_locked();
    }
    if (slot < 0) return NULL;

    uint8_t *buf = bytes > 0 ? (uint8_t *)malloc((size_t)bytes) : NULL;
    if (bytes > 0 && !buf) return NULL;
    for (int r = 0; r < gh; ++r) {
        memcpy(buf + r * gw, gs->bitmap.buffer + r * gs->bitmap.pitch, (size_t)gw);
    }

    g_slots[slot].cp = cp;
    g_slots[slot].px = px;
    g_slots[slot].w = (uint16_t)gw;
    g_slots[slot].h = (uint16_t)gh;
    g_slots[slot].ofs_x = (int16_t)gs->bitmap_left;
    g_slots[slot].ofs_y = (int16_t)(gs->bitmap_top - gh);
    g_slots[slot].adv_w = (uint16_t)(gs->advance.x >> 6);
    g_slots[slot].alpha = buf;
    g_slots[slot].stamp = ++g_stamp;
    g_slots[slot].used = 1;
    g_bytes += bytes;
    fa_ht_insert_locked(cp, px, slot);
    if (out_slot) *out_slot = slot;
    return &g_slots[slot];
}

static bool fa_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                             uint32_t letter, uint32_t letter_next)
{
    (void)letter_next;
    int px = (int)(intptr_t)font->dsc;
    int slot = -1;
    pthread_mutex_lock(&g_fa_mu);
    FaGlyph *g = lookup_or_render_locked(letter, px, &slot);
    if (!g) {
        pthread_mutex_unlock(&g_fa_mu);
        return false;
    }
    dsc_out->resolved_font = font;
    dsc_out->adv_w = g->adv_w;
    dsc_out->box_w = g->w;
    dsc_out->box_h = g->h;
    dsc_out->ofs_x = g->ofs_x;
    dsc_out->ofs_y = g->ofs_y;
    dsc_out->format = LV_FONT_GLYPH_FORMAT_A8;
    dsc_out->is_placeholder = 0;
    /* 高 11 位编码 slot+1（保证非零），低 21 位保留完整 Unicode 码位，供 bitmap O(1) 直取并校验 */
    dsc_out->gid.index = ((uint32_t)(slot + 1) << 21) | (letter & 0x1FFFFFu);
    pthread_mutex_unlock(&g_fa_mu);
    return true;
}

static const void *fa_get_glyph_bitmap(lv_font_glyph_dsc_t *g_dsc, lv_draw_buf_t *draw_buf)
{
    if (!g_dsc || !g_dsc->resolved_font || !draw_buf || !draw_buf->data) return NULL;
    int px = (int)(intptr_t)g_dsc->resolved_font->dsc;
    uint32_t raw = g_dsc->gid.index;
    uint32_t cp = raw & 0x1FFFFFu;
    int hint = (int)(raw >> 21) - 1;

    pthread_mutex_lock(&g_fa_mu);
    FaGlyph *g = NULL;
    if (hint >= 0 && hint < FA_SLOTS && g_slots[hint].used &&
        g_slots[hint].cp == cp && g_slots[hint].px == px) {
        g = &g_slots[hint];
        g->stamp = ++g_stamp;
    } else {
        g = lookup_or_render_locked(cp, px, NULL);
    }
    if (!g || !g->alpha || g->w == 0 || g->h == 0) {
        pthread_mutex_unlock(&g_fa_mu);
        return NULL;
    }
    uint32_t stride = draw_buf->header.stride
                          ? draw_buf->header.stride
                          : lv_draw_buf_width_to_stride(g->w, LV_COLOR_FORMAT_A8);
    if (stride < g->w || (draw_buf->data_size > 0 && (size_t)g->h * (size_t)stride > draw_buf->data_size)) {
        pthread_mutex_unlock(&g_fa_mu);
        return NULL;
    }
    uint8_t *dst = draw_buf->data;
    for (int r = 0; r < (int)g->h; ++r) {
        memcpy(dst + (size_t)r * stride, g->alpha + r * g->w, g->w);
        if (stride > g->w) {
            memset(dst + (size_t)r * stride + g->w, 0, stride - g->w);
        }
    }
    pthread_mutex_unlock(&g_fa_mu);
    return draw_buf;
}

static int fa_font_init_dummy = 0;
extern const lv_font_t bili_default_font;

const lv_font_t *fa_get(int px)
{
    if (px < 8) px = 8;
    if (px > 48) px = 48;

    pthread_mutex_lock(&g_fa_mu);
    for (int i = 0; i < g_font_cnt; ++i) {
        if (g_fonts[i].px == px) {
            pthread_mutex_unlock(&g_fa_mu);
            return &g_fonts[i].font;
        }
    }
    if (g_font_cnt >= FA_MAX_FONTS) {
        pthread_mutex_unlock(&g_fa_mu);
        return &bili_default_font;
    }

    FaFontInst *inst = &g_fonts[g_font_cnt++];
    memset(inst, 0, sizeof *inst);
    inst->px = px;
    inst->font.get_glyph_dsc = fa_get_glyph_dsc;
    inst->font.get_glyph_bitmap = fa_get_glyph_bitmap;
    inst->font.line_height = (int32_t)(px + ((px + 2) / 4));
    inst->font.base_line = (int32_t)((px + 2) / 5);
    inst->font.dsc = (const void *)(intptr_t)px;
    inst->font.fallback = NULL;
    pthread_mutex_unlock(&g_fa_mu);
    return &inst->font;
}

const lv_font_t bili_default_font = {
    .get_glyph_dsc = fa_get_glyph_dsc,
    .get_glyph_bitmap = fa_get_glyph_bitmap,
    .line_height = 15,
    .base_line = 3,
    .dsc = (const void *)(intptr_t)12,
    .fallback = NULL,
};

#endif /* HOST_TEST */
