#include "player/subtitle.h"
#include "player/danmaku.h"
#include "common/json_lite.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t g_sub_mu = PTHREAD_MUTEX_INITIALIZER;
static SubCue *g_cues = NULL;
static int g_cue_cnt = 0;
static int g_cue_cap = 0;
static int g_last_idx = 0;
static int g_sub_on = 0;

static void sync_danmaku_avoid(void)
{
    int active = (g_sub_on && g_cue_cnt > 0) ? 1 : 0;
    dm_set_subtitle_active(active);
}

void sub_init(void)
{
    sub_clear();
}

void sub_clear(void)
{
    pthread_mutex_lock(&g_sub_mu);
    free(g_cues);
    g_cues = NULL;
    g_cue_cnt = 0;
    g_cue_cap = 0;
    g_last_idx = 0;
    sync_danmaku_avoid();
    pthread_mutex_unlock(&g_sub_mu);
}

void sub_set_enabled(int on)
{
    pthread_mutex_lock(&g_sub_mu);
    g_sub_on = on ? 1 : 0;
    sync_danmaku_avoid();
    pthread_mutex_unlock(&g_sub_mu);
}

int sub_is_enabled(void)
{
    pthread_mutex_lock(&g_sub_mu);
    int on = g_sub_on;
    pthread_mutex_unlock(&g_sub_mu);
    return on;
}

int sub_count(void)
{
    pthread_mutex_lock(&g_sub_mu);
    int n = g_cue_cnt;
    pthread_mutex_unlock(&g_sub_mu);
    return n;
}

static int cmp_cue(const void *a, const void *b)
{
    const SubCue *ca = (const SubCue *)a;
    const SubCue *cb = (const SubCue *)b;
    if (ca->from_ms < cb->from_ms) return -1;
    if (ca->from_ms > cb->from_ms) return 1;
    return 0;
}

static void clean_cue_text(char *s)
{
    if (!s) return;
    json_unescape_utf8(s);
    for (int i = 0; s[i]; ++i) {
        if (s[i] == '\r' || s[i] == '\n' || s[i] == '\t') s[i] = ' ';
    }
}

int sub_load_json(const char *json)
{
    if (!json || !json[0]) return -1;
    const char *rb = NULL;
    const char *lb = json_find_array_bounds(json, "body", &rb);
    if (!lb || !rb) return -1;

    int cap = 64;
    SubCue *arr = (SubCue *)malloc((size_t)cap * sizeof *arr);
    if (!arr) return -1;
    int cnt = 0;

    const char *cur = lb + 1;
    while (cur < rb && cnt < SUB_MAX_CUES) {
        const char *obj = strchr(cur, '{');
        if (!obj || obj >= rb) break;
        const char *end = json_find_obj_end(obj, rb);
        if (!end) break;

        size_t len = (size_t)(end - obj + 1);
        char *sub = (char *)malloc(len + 1u);
        if (!sub) break;
        memcpy(sub, obj, len);
        sub[len] = '\0';

        double df = 0.0, dt = 0.0;
        char txt[160] = { 0 };
        int rf = json_lite_get_double(sub, "from", &df);
        int rt = json_lite_get_double(sub, "to", &dt);
        int rc = json_lite_get_str(sub, "content", txt, sizeof txt);
        free(sub);

        if (rf == 0 && rt == 0 && rc == 0 && dt > df && txt[0]) {
            clean_cue_text(txt);
            if (cnt >= cap) {
                int ncap = cap * 2;
                if (ncap > SUB_MAX_CUES) ncap = SUB_MAX_CUES;
                SubCue *narr = (SubCue *)realloc(arr, (size_t)ncap * sizeof *arr);
                if (!narr) break;
                arr = narr;
                cap = ncap;
            }
            arr[cnt].from_ms = (int64_t)(df * 1000.0 + 0.5);
            arr[cnt].to_ms   = (int64_t)(dt * 1000.0 + 0.5);
            snprintf(arr[cnt].text, sizeof arr[cnt].text, "%s", txt);
            cnt++;
        }
        cur = end + 1;
    }

    if (cnt > 1) qsort(arr, (size_t)cnt, sizeof *arr, cmp_cue);

    pthread_mutex_lock(&g_sub_mu);
    free(g_cues);
    g_cues = arr;
    g_cue_cnt = cnt;
    g_cue_cap = cap;
    g_last_idx = 0;
    sync_danmaku_avoid();
    pthread_mutex_unlock(&g_sub_mu);
    return cnt;
}

const char *sub_find_active(int64_t pos_ms, char *out_buf, int cap)
{
    if (out_buf && cap > 0) out_buf[0] = '\0';
    pthread_mutex_lock(&g_sub_mu);
    if (!g_sub_on || !g_cues || g_cue_cnt <= 0 || pos_ms < 0) {
        pthread_mutex_unlock(&g_sub_mu);
        return NULL;
    }

    int idx = -1;
    if (g_last_idx >= 0 && g_last_idx < g_cue_cnt) {
        for (int k = g_last_idx; k < g_cue_cnt && k <= g_last_idx + 2; ++k) {
            if (pos_ms >= g_cues[k].from_ms && pos_ms <= g_cues[k].to_ms) {
                idx = k;
                break;
            }
            if (g_cues[k].from_ms > pos_ms) break;
        }
    }

    if (idx < 0) {
        int lo = 0, hi = g_cue_cnt - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            if (pos_ms < g_cues[mid].from_ms) {
                hi = mid - 1;
            } else if (pos_ms > g_cues[mid].to_ms) {
                lo = mid + 1;
            } else {
                idx = mid;
                break;
            }
        }
        /* 若存在重叠时间条，向左回扫确保命中 */
        if (idx < 0 && lo > 0 && pos_ms >= g_cues[lo - 1].from_ms && pos_ms <= g_cues[lo - 1].to_ms) {
            idx = lo - 1;
        }
    }

    const char *ret = NULL;
    if (idx >= 0) {
        g_last_idx = idx;
        if (out_buf && cap > 0) {
            snprintf(out_buf, (size_t)cap, "%s", g_cues[idx].text);
            ret = out_buf;
        } else {
            ret = g_cues[idx].text;
        }
    }
    pthread_mutex_unlock(&g_sub_mu);
    return ret;
}

/* 严格按 UTF-8 码点字节长度步进，避免截断多字节中文或 emoji */
static int utf8_cp_bytes(const unsigned char *s)
{
    if (!s || !s[0]) return 0;
    if (s[0] < 0x80u) return 1;
    if ((s[0] & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) return 2;
    if ((s[0] & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) return 3;
    if ((s[0] & 0xF8u) == 0xF0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u && (s[3] & 0xC0u) == 0x80u) return 4;
    return 1;
}

int sub_wrap_utf8_lines(const char *text, int max_px, int glyph_w_ascii, int glyph_w_cjk,
                        char line1[160], char line2[160])
{
    if (line1) line1[0] = '\0';
    if (line2) line2[0] = '\0';
    if (!text || !text[0] || !line1 || !line2) return 0;
    if (max_px <= 0) max_px = 240;
    if (glyph_w_ascii <= 0) glyph_w_ascii = 7;
    if (glyph_w_cjk <= 0) glyph_w_cjk = 12;

    const unsigned char *p = (const unsigned char *)text;
    int n1 = 0, w1 = 0;
    while (*p) {
        int cblen = utf8_cp_bytes(p);
        int cw = (cblen == 1) ? glyph_w_ascii : glyph_w_cjk;
        if (n1 > 0 && (w1 + cw > max_px || n1 + cblen >= 159)) {
            break;
        }
        if (n1 + cblen >= 159) break;
        memcpy(line1 + n1, p, (size_t)cblen);
        n1 += cblen;
        w1 += cw;
        p += cblen;
    }
    line1[n1] = '\0';

    while (*p == ' ') p++;
    if (!*p) return 1;

    int n2 = 0, w2 = 0;
    while (*p) {
        int cblen = utf8_cp_bytes(p);
        int cw = (cblen == 1) ? glyph_w_ascii : glyph_w_cjk;
        if (n2 > 0 && (w2 + cw > max_px || n2 + cblen >= 159)) {
            break;
        }
        if (n2 + cblen >= 159) break;
        memcpy(line2 + n2, p, (size_t)cblen);
        n2 += cblen;
        w2 += cw;
        p += cblen;
    }
    line2[n2] = '\0';
    return line2[0] ? 2 : 1;
}

static void fill_pill_bg(uint8_t *bgra, int stride, int w, int h,
                         int rx, int ry, int rw, int rh, uint8_t alpha)
{
    uint32_t ia = 255u - alpha;
    for (int y = ry; y < ry + rh; ++y) {
        if (y < 0 || y >= h) continue;
        uint8_t *row = bgra + y * stride;
        for (int x = rx; x < rx + rw; ++x) {
            if (x < 0 || x >= w) continue;
            uint8_t *px = row + x * 4;
            px[0] = (uint8_t)((px[0] * ia) / 255u);
            px[1] = (uint8_t)((px[1] * ia) / 255u);
            px[2] = (uint8_t)((px[2] * ia) / 255u);
            px[3] = 255;
        }
    }
}

void sub_render(uint8_t *bgra, int stride, int w, int h, int64_t pos_ms)
{
    if (!bgra || w <= 40 || h <= 40 || stride < w * 4) return;
    char text[160];
    if (!sub_find_active(pos_ms, text, sizeof text) || !text[0]) return;

    int font_px = (h >= 140) ? 12 : 10;
    int max_px = w - 24;
    char l1[160], l2[160];
    int lines = sub_wrap_utf8_lines(text, max_px, (font_px * 3) / 5, font_px, l1, l2);
    if (lines <= 0) return;

    int w1 = dm_measure_text_px(l1, font_px);
    int w2 = (lines > 1 && l2[0]) ? dm_measure_text_px(l2, font_px) : 0;
    int box_w = (w1 > w2 ? w1 : w2) + 14;
    if (box_w > w - 12) box_w = w - 12;
    int line_h = font_px + 3;
    int box_h = lines * line_h + 6;
    int rx = (w - box_w) / 2;
    int ry = h - box_h - 6;
    if (ry < 2) ry = 2;

    fill_pill_bg(bgra, stride, w, h, rx, ry, box_w, box_h, 175);

    int x1 = (w - (w1 < box_w ? w1 : box_w)) / 2;
    dm_draw_text_bgra(bgra, w, h, stride, x1, ry + 3, font_px, 0xFFFFFFu, 100, l1);
    if (lines > 1 && l2[0]) {
        int x2 = (w - (w2 < box_w ? w2 : box_w)) / 2;
        dm_draw_text_bgra(bgra, w, h, stride, x2, ry + 3 + line_h, font_px, 0xFFFFFFu, 100, l2);
    }
}
