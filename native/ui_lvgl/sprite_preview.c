#include "ui_lvgl/sprite_preview.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/theme.h"
#include "common/json_lite.h"
#include "common/log_util.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SP_MAX_CELLS  256
#define SP_MAX_SHEETS 8
#define SP_MAX_URL    256
#define SP_MAX_LRU    64

typedef struct {
    int x_len, y_len, cell_w, cell_h;
    char url[SP_MAX_SHEETS][SP_MAX_URL];
    int url_n;
    int loaded;
} SpriteIndex;

typedef struct {
    uint8_t *bgra;
    int w, h;
} SheetDec;

typedef struct {
    int used;
    int idx;
    uint32_t stamp;
    int w, h;
    uint8_t *bgra;
} SpLruCell;

typedef struct {
    SpriteIndex si;
    int dragging;
    int shown_cell;
    int decode_cnt;
    uint32_t stamp;
    int cap;
    SpLruCell lru[SP_MAX_LRU];
    uint8_t *sheet_raw[SP_MAX_SHEETS];
    size_t sheet_raw_len[SP_MAX_SHEETS];
    SheetDec sheet_dec[SP_MAX_SHEETS];
    int centered;
#ifndef HOST_TEST
    lv_obj_t *box;
    lv_obj_t *img;
    lv_image_dsc_t img_dsc;
#endif
} SpriteState;

static SpriteState g_sp;

#ifndef HOST_TEST
static void sp_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}
#else
static void sp_log(const char *fmt, ...) { (void)fmt; }
#endif

/* ========================================================================
 * 纯 C Baseline JPEG (SOF0) 解码器 + 8x8 纯整数 IDCT（无 libjpeg，无浮点）
 * ======================================================================== */

static const uint8_t k_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

typedef struct {
    int valid;
    uint8_t bits[17];
    uint8_t hval[256];
    int32_t maxcode[18];
    int32_t valptr[17];
    int32_t mincode[17];
} JpgHuff;

typedef struct {
    uint8_t id;
    uint8_t hs, vs;
    uint8_t qt_id;
    uint8_t dc_id, ac_id;
    int dc_pred;
} JpgComp;

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
    uint32_t bitbuf;
    int bitcnt;
    int restart_interval;
    int width, height;
    int ncomp;
    uint16_t qt[4][64];
    int qt_valid[4];
    JpgHuff huff_dc[4];
    JpgHuff huff_ac[4];
    JpgComp comp[3];
    int max_hs, max_vs;
} JpgCtx;

static int clamp_u8(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
}

static void huff_build(JpgHuff *h)
{
    int code = 0, p = 0;
    for (int l = 1; l <= 16; ++l) {
        if (h->bits[l] == 0) {
            h->maxcode[l] = -1;
            h->mincode[l] = 0;
            h->valptr[l] = 0;
        } else {
            h->valptr[l] = p;
            h->mincode[l] = code;
            p += h->bits[l];
            code += h->bits[l];
            h->maxcode[l] = code - 1;
        }
        code <<= 1;
    }
    h->valid = 1;
}

static int jpg_next_scan_byte(JpgCtx *c)
{
    if (c->pos >= c->len) return -1;
    uint8_t b = c->data[c->pos++];
    if (b == 0xFF) {
        while (c->pos < c->len && c->data[c->pos] == 0xFF) c->pos++;
        if (c->pos >= c->len) return -1;
        uint8_t m = c->data[c->pos++];
        if (m == 0x00) return 0xFF;
        if (m >= 0xD0 && m <= 0xD7) return -2; /* restart marker */
        return -3; /* EOI or unexpected marker */
    }
    return (int)b;
}

static int jpg_fill_bits(JpgCtx *c, int nbits)
{
    while (c->bitcnt < nbits) {
        int b = jpg_next_scan_byte(c);
        if (b < 0) b = 0;
        c->bitbuf = (c->bitbuf << 8) | (uint32_t)(b & 0xFF);
        c->bitcnt += 8;
    }
    return 0;
}

static int jpg_read_bits(JpgCtx *c, int nbits)
{
    if (nbits == 0) return 0;
    jpg_fill_bits(c, nbits);
    int v = (int)((c->bitbuf >> (c->bitcnt - nbits)) & ((1u << nbits) - 1u));
    c->bitcnt -= nbits;
    return v;
}

static int jpg_huff_decode(JpgCtx *c, const JpgHuff *h)
{
    int code = 0;
    for (int l = 1; l <= 16; ++l) {
        code = (code << 1) | jpg_read_bits(c, 1);
        if (h->maxcode[l] >= 0 && code <= h->maxcode[l]) {
            int idx = h->valptr[l] + (code - h->mincode[l]);
            return h->hval[idx & 255];
        }
    }
    return -1;
}

static int jpg_extend(int v, int t)
{
    if (t <= 0) return 0;
    int vt = 1 << (t - 1);
    return (v < vt) ? (v + ((-1) << t) + 1) : v;
}

/* 8x8 纯整数 IDCT（定标因子 12-bit 整数） */
static void idct8x8_int(const int32_t coef[64], uint8_t out[64])
{
    static const int32_t W1 = 2841;
    static const int32_t W2 = 2676;
    static const int32_t W3 = 2408;
    static const int32_t W5 = 1609;
    static const int32_t W6 = 1108;
    static const int32_t W7 = 565;

    int32_t ws[64];

    for (int i = 0; i < 8; ++i) {
        const int32_t *s = coef + i * 8;
        int32_t *d = ws + i * 8;
        if (!s[1] && !s[2] && !s[3] && !s[4] && !s[5] && !s[6] && !s[7]) {
            int32_t dc = s[0] << 3;
            for (int j = 0; j < 8; ++j) d[j] = dc;
            continue;
        }
        int32_t x0 = (s[0] << 11) + 128;
        int32_t x1 = s[4] << 11;
        int32_t x2 = s[6];
        int32_t x3 = s[2];
        int32_t x4 = s[1];
        int32_t x5 = s[7];
        int32_t x6 = s[5];
        int32_t x7 = s[3];

        int32_t x8 = W7 * (x4 + x5);
        x4 = x8 + (W1 - W7) * x4;
        x5 = x8 - (W1 + W7) * x5;
        x8 = W3 * (x6 + x7);
        x6 = x8 - (W3 - W5) * x6;
        x7 = x8 - (W3 + W5) * x7;

        x8 = x0 + x1;
        x0 -= x1;
        x1 = W6 * (x3 + x2);
        x2 = x1 - (W2 + W6) * x2;
        x3 = x1 + (W2 - W6) * x3;
        x1 = x4 + x6;
        x4 -= x6;
        x6 = x5 + x7;
        x5 -= x7;

        x7 = x8 + x3;
        x8 -= x3;
        x3 = x0 + x2;
        x0 -= x2;
        x2 = (181 * (x4 + x5) + 128) >> 8;
        x4 = (181 * (x4 - x5) + 128) >> 8;

        d[0] = (x7 + x1) >> 8;
        d[1] = (x3 + x2) >> 8;
        d[2] = (x0 + x4) >> 8;
        d[3] = (x8 + x6) >> 8;
        d[4] = (x8 - x6) >> 8;
        d[5] = (x0 - x4) >> 8;
        d[6] = (x3 - x2) >> 8;
        d[7] = (x7 - x1) >> 8;
    }

    for (int i = 0; i < 8; ++i) {
        int32_t x0 = (ws[i + 0 * 8] << 8) + 8192;
        int32_t x1 = ws[i + 4 * 8] << 8;
        int32_t x2 = ws[i + 6 * 8];
        int32_t x3 = ws[i + 2 * 8];
        int32_t x4 = ws[i + 1 * 8];
        int32_t x5 = ws[i + 7 * 8];
        int32_t x6 = ws[i + 5 * 8];
        int32_t x7 = ws[i + 3 * 8];

        int32_t x8 = W7 * (x4 + x5) + 4;
        x4 = (x8 + (W1 - W7) * x4) >> 3;
        x5 = (x8 - (W1 + W7) * x5) >> 3;
        x8 = W3 * (x6 + x7) + 4;
        x6 = (x8 - (W3 - W5) * x6) >> 3;
        x7 = (x8 - (W3 + W5) * x7) >> 3;

        x8 = x0 + x1;
        x0 -= x1;
        x1 = W6 * (x3 + x2) + 4;
        x2 = (x1 - (W2 + W6) * x2) >> 3;
        x3 = (x1 + (W2 - W6) * x3) >> 3;
        x1 = x4 + x6;
        x4 -= x6;
        x6 = x5 + x7;
        x5 -= x7;

        x7 = x8 + x3;
        x8 -= x3;
        x3 = x0 + x2;
        x0 -= x2;
        x2 = (181 * (x4 + x5) + 128) >> 8;
        x4 = (181 * (x4 - x5) + 128) >> 8;

        out[i + 0 * 8] = (uint8_t)clamp_u8(((x7 + x1) >> 14) + 128);
        out[i + 1 * 8] = (uint8_t)clamp_u8(((x3 + x2) >> 14) + 128);
        out[i + 2 * 8] = (uint8_t)clamp_u8(((x0 + x4) >> 14) + 128);
        out[i + 3 * 8] = (uint8_t)clamp_u8(((x8 + x6) >> 14) + 128);
        out[i + 4 * 8] = (uint8_t)clamp_u8(((x8 - x6) >> 14) + 128);
        out[i + 5 * 8] = (uint8_t)clamp_u8(((x0 - x4) >> 14) + 128);
        out[i + 6 * 8] = (uint8_t)clamp_u8(((x3 - x2) >> 14) + 128);
        out[i + 7 * 8] = (uint8_t)clamp_u8(((x7 - x1) >> 14) + 128);
    }
}

static int decode_block(JpgCtx *c, JpgComp *cp, uint8_t out[64])
{
    int32_t coef[64];
    memset(coef, 0, sizeof coef);

    const JpgHuff *hdc = &c->huff_dc[cp->dc_id & 3];
    const JpgHuff *hac = &c->huff_ac[cp->ac_id & 3];
    const uint16_t *qt = c->qt[cp->qt_id & 3];
    if (!hdc->valid || !hac->valid || !c->qt_valid[cp->qt_id & 3]) return -1;

    int t = jpg_huff_decode(c, hdc);
    if (t < 0 || t > 15) return -1;
    int diff = jpg_extend(jpg_read_bits(c, t), t);
    cp->dc_pred += diff;
    coef[0] = cp->dc_pred * (int32_t)qt[0];

    int k = 1;
    while (k < 64) {
        int rs = jpg_huff_decode(c, hac);
        if (rs < 0) return -1;
        if (rs == 0) break;
        int r = (rs >> 4) & 0xF;
        int s = rs & 0xF;
        if (s == 0) {
            if (r == 15) {
                k += 16;
                continue;
            }
            break;
        }
        k += r;
        if (k >= 64) break;
        int val = jpg_extend(jpg_read_bits(c, s), s);
        coef[k_zigzag[k]] = val * (int32_t)qt[k];
        k++;
    }

    idct8x8_int(coef, out);
    return 0;
}

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int sp_jpeg_baseline_ds(const uint8_t *jpg, size_t len, uint8_t **out_bgra, int *out_w, int *out_h, int max_out_w)
{
    if (!jpg || len < 4 || !out_bgra || !out_w || !out_h) return -1;
    if (jpg[0] != 0xFF || jpg[1] != 0xD8) return -1;

    JpgCtx c;
    memset(&c, 0, sizeof c);
    c.data = jpg;
    c.len = len;
    c.pos = 2;

    int got_sos = 0;
    while (c.pos + 1 < c.len && !got_sos) {
        while (c.pos < c.len && c.data[c.pos] != 0xFF) c.pos++;
        while (c.pos < c.len && c.data[c.pos] == 0xFF) c.pos++;
        if (c.pos >= c.len) break;
        uint8_t m = c.data[c.pos++];
        if (m == 0xD9) break;
        if (m == 0x00 || (m >= 0xD0 && m <= 0xD8)) continue;

        if (m == 0xC2 || (m >= 0xC1 && m <= 0xCF && m != 0xC4 && m != 0xCC)) {
            sp_log("[T4.3] SP_SOFMT unsupported=0x%02x", m);
            return -3;
        }

        if (c.pos + 2 > c.len) return -1;
        uint16_t seglen = be16(c.data + c.pos);
        if (seglen < 2 || c.pos + seglen > c.len) return -1;
        const uint8_t *seg = c.data + c.pos + 2;
        size_t pay = seglen - 2;

        if (m == 0xDB) { /* DQT */
            size_t p = 0;
            while (p < pay) {
                uint8_t pq = seg[p] >> 4;
                uint8_t tq = seg[p] & 0x0F;
                p++;
                if (pq != 0 || tq >= 4 || p + 64 > pay) return -1;
                for (int i = 0; i < 64; ++i) c.qt[tq][i] = seg[p + (size_t)i];
                c.qt_valid[tq] = 1;
                p += 64;
            }
        } else if (m == 0xC0) { /* SOF0 */
            if (pay < 6) return -1;
            if (seg[0] != 8) return -3;
            c.height = (int)be16(seg + 1);
            c.width = (int)be16(seg + 3);
            c.ncomp = (int)seg[5];
            if (c.width <= 0 || c.height <= 0 || c.width > 8192 || c.height > 8192) return -1;
            if ((c.ncomp != 1 && c.ncomp != 3) || pay < (size_t)(6 + c.ncomp * 3)) return -3;
            c.max_hs = 1;
            c.max_vs = 1;
            for (int i = 0; i < c.ncomp; ++i) {
                c.comp[i].id = seg[6 + i * 3];
                c.comp[i].hs = (uint8_t)(seg[6 + i * 3 + 1] >> 4);
                c.comp[i].vs = (uint8_t)(seg[6 + i * 3 + 1] & 0x0F);
                c.comp[i].qt_id = seg[6 + i * 3 + 2];
                if (c.comp[i].hs == 0 || c.comp[i].hs > 2 || c.comp[i].vs == 0 || c.comp[i].vs > 2) return -3;
                if (c.comp[i].hs > c.max_hs) c.max_hs = c.comp[i].hs;
                if (c.comp[i].vs > c.max_vs) c.max_vs = c.comp[i].vs;
            }
        } else if (m == 0xC4) { /* DHT */
            size_t p = 0;
            while (p < pay) {
                uint8_t tc = seg[p] >> 4;
                uint8_t th = seg[p] & 0x0F;
                p++;
                if (th >= 4 || p + 16 > pay) return -1;
                JpgHuff *h = (tc == 0) ? &c.huff_dc[th] : &c.huff_ac[th];
                int sum = 0;
                for (int l = 1; l <= 16; ++l) {
                    h->bits[l] = seg[p++];
                    sum += h->bits[l];
                }
                if (sum > 256 || p + (size_t)sum > pay) return -1;
                for (int i = 0; i < sum; ++i) h->hval[i] = seg[p++];
                huff_build(h);
            }
        } else if (m == 0xDD) { /* DRI */
            if (pay >= 2) c.restart_interval = (int)be16(seg);
        } else if (m == 0xDA) { /* SOS */
            if (pay < 1 || c.width <= 0 || c.height <= 0) return -1;
            int ns = seg[0];
            if (ns != c.ncomp || pay < (size_t)(1 + ns * 2 + 3)) return -3;
            for (int i = 0; i < ns; ++i) {
                uint8_t cs = seg[1 + i * 2];
                uint8_t ta = seg[1 + i * 2 + 1];
                for (int j = 0; j < c.ncomp; ++j) {
                    if (c.comp[j].id == cs) {
                        c.comp[j].dc_id = (uint8_t)(ta >> 4);
                        c.comp[j].ac_id = (uint8_t)(ta & 0x0F);
                    }
                }
            }
            got_sos = 1;
        }
        c.pos += seglen;
    }

    if (!got_sos) return -1;

    int ds = 1;
    if (max_out_w > 0) {
        while ((c.width / ds) > max_out_w) ds++;
    }
    int dw = (c.width + ds - 1) / ds;
    int dh = (c.height + ds - 1) / ds;

    uint8_t *bgra = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4u);
    if (!bgra) return -1;

    int mcu_w = 8 * c.max_hs;
    int mcu_h = 8 * c.max_vs;
    int mcu_cols = (c.width + mcu_w - 1) / mcu_w;
    int mcu_rows = (c.height + mcu_h - 1) / mcu_h;
    int mcu_cnt = 0;

    for (int my = 0; my < mcu_rows; ++my) {
        for (int mx = 0; mx < mcu_cols; ++mx) {
            if (c.restart_interval > 0 && mcu_cnt > 0 && (mcu_cnt % c.restart_interval) == 0) {
                c.bitbuf = 0;
                c.bitcnt = 0;
                for (int k = 0; k < c.ncomp; ++k) c.comp[k].dc_pred = 0;
            }
            uint8_t yblk[4][64];
            uint8_t cbblk[64];
            uint8_t crblk[64];
            memset(yblk, 128, sizeof yblk);
            memset(cbblk, 128, sizeof cbblk);
            memset(crblk, 128, sizeof crblk);

            int nb_y = c.comp[0].hs * c.comp[0].vs;
            for (int b = 0; b < nb_y && b < 4; ++b) {
                if (decode_block(&c, &c.comp[0], yblk[b]) != 0) {
                    free(bgra);
                    return -1;
                }
            }
            if (c.ncomp == 3) {
                if (decode_block(&c, &c.comp[1], cbblk) != 0 ||
                    decode_block(&c, &c.comp[2], crblk) != 0) {
                    free(bgra);
                    return -1;
                }
            }

            for (int py = 0; py < mcu_h; ++py) {
                int iy = my * mcu_h + py;
                if (iy >= c.height) break;
                if (ds > 1 && (iy % ds) != 0) continue;
                int dy = iy / ds;
                for (int px = 0; px < mcu_w; ++px) {
                    int ix = mx * mcu_w + px;
                    if (ix >= c.width) break;
                    if (ds > 1 && (ix % ds) != 0) continue;
                    int dx = ix / ds;

                    int bx = px >> 3;
                    int by = py >> 3;
                    int bidx = by * c.comp[0].hs + bx;
                    int Y = (int)yblk[bidx][((py & 7) << 3) | (px & 7)];
                    int R = Y, G = Y, B = Y;
                    if (c.ncomp == 3) {
                        int cx = (px * c.comp[1].hs) / c.max_hs;
                        int cy = (py * c.comp[1].vs) / c.max_vs;
                        int cb = (int)cbblk[((cy & 7) << 3) | (cx & 7)] - 128;
                        int cr = (int)crblk[((cy & 7) << 3) | (cx & 7)] - 128;
                        R = clamp_u8(Y + ((359 * cr) >> 8));
                        G = clamp_u8(Y - ((88 * cb + 183 * cr) >> 8));
                        B = clamp_u8(Y + ((454 * cb) >> 8));
                    }
                    uint8_t *dst = bgra + ((size_t)dy * (size_t)dw + (size_t)dx) * 4u;
                    dst[0] = (uint8_t)B;
                    dst[1] = (uint8_t)G;
                    dst[2] = (uint8_t)R;
                    dst[3] = 255;
                }
            }
            mcu_cnt++;
        }
    }

    *out_bgra = bgra;
    *out_w = dw;
    *out_h = dh;
    return 0;
}

int sp_decode_jpeg_bgra(const uint8_t *jpg, size_t len, uint8_t **out_bgra, int *out_w, int *out_h)
{
    return sp_jpeg_baseline_ds(jpg, len, out_bgra, out_w, out_h, 0);
}

/* ========================================================================
 * 索引解析、坐标映射、LRU 缓存与 LVGL 悬浮窗
 * ======================================================================== */

static void sp_clear_lru(void)
{
    for (int i = 0; i < SP_MAX_LRU; ++i) {
        if (g_sp.lru[i].bgra) {
            free(g_sp.lru[i].bgra);
        }
        memset(&g_sp.lru[i], 0, sizeof g_sp.lru[i]);
    }
    g_sp.shown_cell = -1;
}

static void sp_clear_sheets(void)
{
    for (int i = 0; i < SP_MAX_SHEETS; ++i) {
        free(g_sp.sheet_raw[i]);
        g_sp.sheet_raw[i] = NULL;
        g_sp.sheet_raw_len[i] = 0;
        free(g_sp.sheet_dec[i].bgra);
        g_sp.sheet_dec[i].bgra = NULL;
        g_sp.sheet_dec[i].w = 0;
        g_sp.sheet_dec[i].h = 0;
    }
}

int sp_load_index(const char *videoshot_json)
{
    sp_clear_lru();
    sp_clear_sheets();
    memset(&g_sp.si, 0, sizeof g_sp.si);
    g_sp.dragging = 0;
    g_sp.decode_cnt = 0;

    if (!videoshot_json || !videoshot_json[0]) return -1;
    if (!strchr(videoshot_json, '{')) return -1;

    SpriteIndex si;
    memset(&si, 0, sizeof si);
    if (json_lite_get_int(videoshot_json, "img_x_len", &si.x_len) != 0 ||
        json_lite_get_int(videoshot_json, "img_y_len", &si.y_len) != 0 ||
        json_lite_get_int(videoshot_json, "img_x_size", &si.cell_w) != 0 ||
        json_lite_get_int(videoshot_json, "img_y_size", &si.cell_h) != 0) {
        return -2;
    }
    if (si.x_len <= 0 || si.y_len <= 0 || si.cell_w <= 0 || si.cell_h <= 0) {
        return -2;
    }

    const char *arr = strstr(videoshot_json, "\"image\"");
    if (arr) {
        const char *p = strchr(arr, '[');
        const char *end = p ? strchr(p, ']') : NULL;
        if (p && end) {
            p++;
            while (p < end && si.url_n < SP_MAX_SHEETS) {
                const char *q1 = strchr(p, '"');
                if (!q1 || q1 >= end) break;
                const char *q2 = strchr(q1 + 1, '"');
                if (!q2 || q2 >= end) break;
                size_t n = (size_t)(q2 - (q1 + 1));
                if (n > 0 && n < SP_MAX_URL) {
                    size_t w = 0;
                    for (size_t k = 0; k < n && w + 1 < SP_MAX_URL; ++k) {
                        if (q1[1 + k] == '\\' && k + 1 < n && q1[2 + k] == '/') continue;
                        si.url[si.url_n][w++] = q1[1 + k];
                    }
                    si.url[si.url_n][w] = '\0';
                    si.url_n++;
                }
                p = q2 + 1;
            }
        }
    }

    si.loaded = 1;
    g_sp.si = si;
    g_sp.cap = 2 * si.x_len + 2;
    if (g_sp.cap > SP_MAX_LRU) g_sp.cap = SP_MAX_LRU;
    return 0;
}

int sp_set_sheet_jpeg(int sheet_idx, const uint8_t *jpg, size_t len)
{
    if (sheet_idx < 0 || sheet_idx >= SP_MAX_SHEETS || !jpg || len == 0) return -1;
    free(g_sp.sheet_raw[sheet_idx]);
    g_sp.sheet_raw[sheet_idx] = (uint8_t *)malloc(len);
    if (!g_sp.sheet_raw[sheet_idx]) return -1;
    memcpy(g_sp.sheet_raw[sheet_idx], jpg, len);
    g_sp.sheet_raw_len[sheet_idx] = len;
    free(g_sp.sheet_dec[sheet_idx].bgra);
    g_sp.sheet_dec[sheet_idx].bgra = NULL;
    g_sp.sheet_dec[sheet_idx].w = 0;
    g_sp.sheet_dec[sheet_idx].h = 0;
    return 0;
}

int sp_cell_of(int64_t seek_ms, int64_t duration_ms, int *col, int *row)
{
    if (!col || !row || !g_sp.si.loaded || g_sp.si.x_len <= 0 || g_sp.si.y_len <= 0) return -1;
    int64_t ix = (int64_t)g_sp.si.x_len;
    int64_t iy = (int64_t)g_sp.si.y_len;
    int64_t total = ix * iy;
    int64_t dur = duration_ms > 0 ? duration_ms : 1;
    int64_t s = seek_ms < 0 ? 0 : seek_ms;
    int64_t idx = (s * total) / dur;
    if (idx < 0) idx = 0;
    if (idx >= total) idx = total - 1;
    *col = (int)(idx % ix);
    *row = (int)(idx / ix);
    return 0;
}

void sp_set_centered(int centered)
{
    g_sp.centered = centered ? 1 : 0;
}

const char *sp_sheet_url(int sheet_idx)
{
    if (!g_sp.si.loaded || sheet_idx < 0 || sheet_idx >= g_sp.si.url_n) return NULL;
    return g_sp.si.url[sheet_idx][0] ? g_sp.si.url[sheet_idx] : NULL;
}

void sp_calc_box(int *x, int *y, int *w, int *h)
{
    const LayoutMetrics *m = lm_get();
    int cell_w = g_sp.si.loaded && g_sp.si.cell_w > 0 ? g_sp.si.cell_w : 80;
    int cell_h = g_sp.si.loaded && g_sp.si.cell_h > 0 ? g_sp.si.cell_h : 45;
    int cw = (int)lroundf((float)cell_w * m->s);
    int ch = (int)lroundf((float)cell_h * m->s);
    int max_w = (int)lroundf(96.0f * m->s);
    int max_h = (int)lroundf(54.0f * m->s);
    if (cw > max_w && cw > 0 && ch > 0) {
        ch = (ch * max_w) / cw;
        cw = max_w;
    }
    if (ch > max_h && cw > 0 && ch > 0) {
        cw = (cw * max_h) / ch;
        ch = max_h;
    }
    int bx = 0, by = 0;
    if (g_sp.centered) {
        bx = (m->W - cw) / 2;
        by = m->H - m->barH - m->pad * 2 - ch;
    } else {
        int bar_bw = m->W - m->videoW - 2 * m->pad;
        bx = m->videoW + m->pad + (bar_bw - cw) / 2;
        by = m->H - m->pad - m->barH - m->pad / 2 - ch;
    }
    if (x) *x = bx;
    if (y) *y = by;
    if (w) *w = cw;
    if (h) *h = ch;
}

static SpLruCell *lru_find(int idx)
{
    for (int i = 0; i < g_sp.cap; ++i) {
        if (g_sp.lru[i].used && g_sp.lru[i].idx == idx) {
            g_sp.lru[i].stamp = ++g_sp.stamp;
            return &g_sp.lru[i];
        }
    }
    return NULL;
}

static SpLruCell *lru_alloc_slot(void)
{
    int cap = g_sp.cap > 0 ? g_sp.cap : SP_MAX_LRU;
    for (int i = 0; i < cap; ++i) {
        if (!g_sp.lru[i].used) return &g_sp.lru[i];
    }
    int best = 0;
    uint32_t ms = g_sp.lru[0].stamp;
    for (int i = 1; i < cap; ++i) {
        if (g_sp.lru[i].stamp < ms) {
            ms = g_sp.lru[i].stamp;
            best = i;
        }
    }
    free(g_sp.lru[best].bgra);
    memset(&g_sp.lru[best], 0, sizeof g_sp.lru[best]);
    return &g_sp.lru[best];
}

int sp_cached_cells(void)
{
    int cnt = 0;
    for (int i = 0; i < SP_MAX_LRU; ++i) {
        if (g_sp.lru[i].used) cnt++;
    }
    return cnt;
}

int sp_decode_count(void)
{
    return g_sp.decode_cnt;
}

#ifndef HOST_TEST
int sp_attach(lv_obj_t *page_root)
{
    if (!page_root) return -1;
    int x = 0, y = 0, cw = 0, ch = 0;
    sp_calc_box(&x, &y, &cw, &ch);

    g_sp.box = lv_obj_create(page_root);
    lv_obj_set_pos(g_sp.box, x, y);
    lv_obj_set_size(g_sp.box, cw, ch);
    lv_obj_set_style_bg_color(g_sp.box, th_color(TH_CARD), 0);
    lv_obj_set_style_border_color(g_sp.box, th_color(TH_ACCENT), 0);
    lv_obj_set_style_border_width(g_sp.box, 1, 0);
    lv_obj_set_style_pad_all(g_sp.box, 0, 0);
    lv_obj_add_flag(g_sp.box, LV_OBJ_FLAG_HIDDEN);

    g_sp.img = lv_image_create(g_sp.box);
    lv_obj_set_size(g_sp.img, cw, ch);
    lv_obj_center(g_sp.img);
    sp_log("[T4.3] SP_BOX x=%d y=%d w=%d h=%d bottom=%d", x, y, cw, ch, y + ch);
    return 0;
}
#endif

int sp_begin(void)
{
    __atomic_store_n(&g_sp.dragging, 1, __ATOMIC_RELEASE);
    g_sp.shown_cell = -1;
    return 0;
}

int sp_update(int64_t seek_ms, int64_t duration_ms)
{
    if (!g_sp.dragging) return -1;
    if (!g_sp.si.loaded) return -1;

    int col = 0, row = 0;
    if (sp_cell_of(seek_ms, duration_ms, &col, &row) != 0) return -1;
    int idx = row * g_sp.si.x_len + col;
    if (idx == g_sp.shown_cell) return 0;

    SpLruCell *hit = lru_find(idx);
    if (!hit) {
        int sheet_per = g_sp.si.x_len * g_sp.si.y_len;
        int sidx = (sheet_per > 0) ? (idx / sheet_per) : 0;
        if (sidx >= SP_MAX_SHEETS) sidx = 0;
        if (!g_sp.sheet_dec[sidx].bgra && g_sp.sheet_raw[sidx]) {
            int drc = sp_jpeg_baseline_ds(g_sp.sheet_raw[sidx], g_sp.sheet_raw_len[sidx],
                                          &g_sp.sheet_dec[sidx].bgra,
                                          &g_sp.sheet_dec[sidx].w,
                                          &g_sp.sheet_dec[sidx].h, 1280);
            if (drc != 0) return drc;
        }
        int bx = 0, by = 0, bw = 0, bh = 0;
        sp_calc_box(&bx, &by, &bw, &bh);
        int cw = bw > 0 ? bw : g_sp.si.cell_w;
        int ch = bh > 0 ? bh : g_sp.si.cell_h;
        uint8_t *cell_buf = (uint8_t *)calloc((size_t)cw * (size_t)ch * 4u, 1);
        if (!cell_buf) return -1;
        if (g_sp.sheet_dec[sidx].bgra) {
            int sw = g_sp.sheet_dec[sidx].w;
            int sh = g_sp.sheet_dec[sidx].h;
            int src_cw = (sw / g_sp.si.x_len) > 0 ? (sw / g_sp.si.x_len) : g_sp.si.cell_w;
            int src_ch = (sh / g_sp.si.y_len) > 0 ? (sh / g_sp.si.y_len) : g_sp.si.cell_h;
            int sx0 = (col * src_cw) < sw ? (col * src_cw) : 0;
            int sy0 = (row * src_ch) < sh ? (row * src_ch) : 0;
            for (int y = 0; y < ch; ++y) {
                int sy = sy0 + (y * src_ch) / ch;
                if (sy >= sh) break;
                const uint8_t *srow = g_sp.sheet_dec[sidx].bgra + (size_t)sy * (size_t)sw * 4u;
                uint8_t *drow = cell_buf + (size_t)y * (size_t)cw * 4u;
                for (int x = 0; x < cw; ++x) {
                    int sx = sx0 + (x * src_cw) / cw;
                    if (sx < sw) memcpy(drow + (size_t)x * 4u, srow + (size_t)sx * 4u, 4u);
                }
            }
        }
        hit = lru_alloc_slot();
        hit->used = 1;
        hit->idx = idx;
        hit->stamp = ++g_sp.stamp;
        hit->w = cw;
        hit->h = ch;
        hit->bgra = cell_buf;
        g_sp.decode_cnt++;
        sp_log("[T4.3] SP_DECODE idx=%d col=%d row=%d", idx, col, row);
    }

    g_sp.shown_cell = idx;
#ifndef HOST_TEST
    if (g_sp.box && g_sp.img && hit && hit->bgra) {
        int bx = 0, by = 0, bw = 0, bh = 0;
        sp_calc_box(&bx, &by, &bw, &bh);
        lv_obj_set_pos(g_sp.box, bx, by);
        lv_obj_set_size(g_sp.box, bw, bh);
        lv_image_set_src(g_sp.img, NULL);
        lv_image_cache_drop(&g_sp.img_dsc);
        memset(&g_sp.img_dsc, 0, sizeof g_sp.img_dsc);
        g_sp.img_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        g_sp.img_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
        g_sp.img_dsc.header.w = (uint32_t)hit->w;
        g_sp.img_dsc.header.h = (uint32_t)hit->h;
        g_sp.img_dsc.header.stride = (uint32_t)hit->w * 4u;
        g_sp.img_dsc.data_size = (uint32_t)(hit->w * hit->h * 4);
        g_sp.img_dsc.data = hit->bgra;
        lv_image_set_src(g_sp.img, &g_sp.img_dsc);
        lv_obj_remove_flag(g_sp.box, LV_OBJ_FLAG_HIDDEN);
    }
#endif
    return 0;
}

int sp_end(void)
{
    __atomic_store_n(&g_sp.dragging, 0, __ATOMIC_RELEASE);
    /* 拖拽结束后释放整张解码大图（保留压缩 JPEG，避免 5.76 MB BGRA 长期驻留） */
    for (int i = 0; i < SP_MAX_SHEETS; ++i) {
        free(g_sp.sheet_dec[i].bgra);
        g_sp.sheet_dec[i].bgra = NULL;
        g_sp.sheet_dec[i].w = 0;
        g_sp.sheet_dec[i].h = 0;
    }
#ifndef HOST_TEST
    if (g_sp.img) {
        lv_image_set_src(g_sp.img, NULL);
        lv_image_cache_drop(&g_sp.img_dsc);
    }
    sp_clear_lru();
    if (g_sp.box) {
        lv_obj_add_flag(g_sp.box, LV_OBJ_FLAG_HIDDEN);
        int hidden = lv_obj_has_flag(g_sp.box, LV_OBJ_FLAG_HIDDEN) ? 1 : 0;
        sp_log("[T4.3] SP_RELEASE cells=%d hidden=%d", sp_cached_cells(), hidden);
    } else {
        sp_log("[T4.3] SP_RELEASE cells=%d hidden=1", sp_cached_cells());
    }
#else
    sp_clear_lru();
#endif
    return 0;
}

#ifndef HOST_TEST
void sp_detach(void)
{
    sp_end();
    g_sp.box = NULL;
    g_sp.img = NULL;
}
#endif

int sp_is_active(void)
{
    return __atomic_load_n(&g_sp.dragging, __ATOMIC_ACQUIRE) ? 1 : 0;
}
