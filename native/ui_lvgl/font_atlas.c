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
static uint32_t g_stamp = 0;
static FT_Library g_ft = NULL;
static FT_Face g_face = NULL;
static int g_ft_init = 0;
static FaFontInst g_fonts[FA_MAX_FONTS];
static int g_font_cnt = 0;

static void evict_one_locked(void)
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
        g_bytes -= (int)g_slots[best].w * (int)g_slots[best].h;
        if (g_bytes < 0) g_bytes = 0;
        free(g_slots[best].alpha);
        memset(&g_slots[best], 0, sizeof g_slots[best]);
    }
}

static FaGlyph *lookup_or_render_locked(uint32_t cp, int px)
{
    for (int i = 0; i < FA_SLOTS; ++i) {
        if (g_slots[i].used && g_slots[i].cp == cp && g_slots[i].px == px) {
            g_slots[i].stamp = ++g_stamp;
            return &g_slots[i];
        }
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

    FT_Set_Pixel_Sizes(g_face, 0, (FT_UInt)px);
    FT_UInt gi = FT_Get_Char_Index(g_face, cp);
    if (gi == 0) return NULL;
    if (FT_Load_Glyph(g_face, gi, FT_LOAD_RENDER) != 0) return NULL;

    FT_GlyphSlot gs = g_face->glyph;
    int gw = (int)gs->bitmap.width;
    int gh = (int)gs->bitmap.rows;
    int bytes = gw * gh;

    while (g_bytes + bytes > g_budget && g_bytes > 0) {
        evict_one_locked();
    }

    int slot = -1;
    for (int i = 0; i < FA_SLOTS; ++i) {
        if (!g_slots[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        evict_one_locked();
        for (int i = 0; i < FA_SLOTS; ++i) {
            if (!g_slots[i].used) { slot = i; break; }
        }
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
    return &g_slots[slot];
}

static bool fa_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                             uint32_t letter, uint32_t letter_next)
{
    (void)letter_next;
    int px = (int)(intptr_t)font->dsc;
    pthread_mutex_lock(&g_fa_mu);
    FaGlyph *g = lookup_or_render_locked(letter, px);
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
    dsc_out->gid.index = letter;
    pthread_mutex_unlock(&g_fa_mu);
    return true;
}

static const void *fa_get_glyph_bitmap(lv_font_glyph_dsc_t *g_dsc, lv_draw_buf_t *draw_buf)
{
    if (!g_dsc || !g_dsc->resolved_font || !draw_buf || !draw_buf->data) return NULL;
    int px = (int)(intptr_t)g_dsc->resolved_font->dsc;
    uint32_t cp = g_dsc->gid.index;

    pthread_mutex_lock(&g_fa_mu);
    FaGlyph *g = lookup_or_render_locked(cp, px);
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
