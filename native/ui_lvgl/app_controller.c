#include "ui_lvgl/app_controller.h"

#ifdef HOST_TEST

void app_ctrl_start(void) {}
void app_ctrl_stop(void) {}
void app_ctrl_tick(void) {}
void app_ctrl_load_tab(int tab) { (void)tab; }
void app_ctrl_refresh_tab(void) {}
void app_ctrl_open_video(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)dur_s;
}
void app_ctrl_open_video_at(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s, int64_t start_ms)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)dur_s; (void)start_ms;
}
void app_ctrl_open_offline_video(const char *bvid, int64_t cid, const char *title, const char *up, int64_t dur_ms)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)dur_ms;
}
void app_ctrl_set_play_queue(const AppQueueItem *items, int n, int cur_idx, int kind)
{
    (void)items; (void)n; (void)cur_idx; (void)kind;
}
void app_ctrl_search(const char *keyword) { (void)keyword; }
void app_ctrl_cycle_speed(void) {}
void app_ctrl_set_temp_speed(float sp) { (void)sp; }
float app_ctrl_speed(void) { return 1.0f; }
void app_ctrl_toggle_danmaku(void) {}
int app_ctrl_danmaku_on(void) { return 1; }
void app_ctrl_enter_podcast(void) {}
void app_ctrl_triple(void) {}
void app_ctrl_toggle_like(void) {}
void app_ctrl_coin(void) {}
void app_ctrl_toview_add(void) {}
void app_ctrl_load_fav_folders(void) {}
void app_ctrl_fav_toggle(int64_t media_id, int add) { (void)media_id; (void)add; }
void app_ctrl_select_part(int idx) { (void)idx; }
void app_ctrl_open_related(int idx) { (void)idx; }
void app_ctrl_comments_set_sort(int sort_hot) { (void)sort_hot; }
void app_ctrl_comments_load_more(void) {}
void app_ctrl_comments_open_sub(int64_t rpid) { (void)rpid; }
void app_ctrl_comments_back_root(void) {}
void app_ctrl_cycle_dm_opacity(void) {}
void app_ctrl_cycle_dm_tracks(void) {}
void app_ctrl_cycle_dm_speed(void) {}
void app_ctrl_cycle_dm_font(void) {}
void app_ctrl_cycle_loop_mode(void) {}
void app_ctrl_cache_current(void) {}
int app_ctrl_clear_all_cache(void) { return -1; }
int64_t app_ctrl_cycle_cache_quota(void) { return 500LL * 1024LL * 1024LL; }
void app_ctrl_on_stop_video(void) {}
int app_ctrl_is_cached(void) { return 0; }
int app_ctrl_is_tripled(void) { return 0; }

#else

#include "ui_lvgl/pages.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/page_search.h"
#include "ui_lvgl/page_login.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/sprite_preview.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/api_feed.h"
#include "bili_sdk/api_interact.h"
#include "bili_sdk/api_player.h"
#include "bili_sdk/api_search.h"
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/cache_play.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/http.h"
#include "bili_sdk/image_url.h"
#include "bili_sdk/wbi.h"
#include "player/danmaku.h"
#include "player/demux.h"
#include "player/video_decode.h"
#include "common/json_lite.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define APP_MAX_ITEMS 12
#define APP_MAX_CMT   36
#define APP_MAX_QUEUE 32
#define APP_MAX_PROG  32
#define APP_DM_CFG_PATH   "/userdisk/bilipen/dm_cfg.json"
#define APP_PROG_PATH     "/userdisk/bilipen/progress.json"

typedef struct {
    long long cid;
    char bvid[32];
    char title[192];
    char cover[256];
    char up[64];
    int dur_s;
    int tab;
} AppVideoItem;

typedef struct {
    uint8_t *bgra;
    int w;
    int h;
    uint32_t accent;
    uint32_t gen;
    int ready;
    int delivered;
} CoverSlot;

static pthread_mutex_t g_app_mu = PTHREAD_MUTEX_INITIALIZER;
static AppVideoItem g_feed_items[APP_MAX_ITEMS];
static HomeItem g_home_view[APP_MAX_ITEMS];
static int g_feed_cnt = 0;
static int g_feed_tab = 0;
static int g_feed_dirty = 0;

static CoverSlot g_cov_slots[APP_MAX_ITEMS];
static pthread_t g_cov_th;
static int g_cov_th_active = 0;
static uint32_t g_cov_gen = 0;
static int g_cov_quit = 0;

static AppVideoItem g_search_items[APP_MAX_ITEMS];
static int g_search_cnt = 0;
static int g_search_dirty = 0;

static int g_player_dirty = 0;
static char g_pl_title[192] = { 0 };
static char g_pl_up[64] = { 0 };
static char g_pl_status[96] = { 0 };
static int64_t g_pl_dur_ms = 0;

static PlayerComment g_comments[APP_MAX_CMT];
static int g_comments_cnt = 0;
static int g_comments_dirty = 0;
static int g_comments_loaded = 0;
static int g_cmt_sort_hot = 1;
static int g_cmt_page = 1;
static int g_cmt_has_more = 1;
static int g_cmt_sub_mode = 0;
static int64_t g_cmt_sub_root = 0;
static int g_cmt_sub_total = 0;

static PlayerListEntry g_parts[BS_MAX_PARTS];
static int g_part_cnt = 0;
static int g_part_idx = 0;
static int g_parts_dirty = 0;

static PlayerListEntry g_related[APP_MAX_ITEMS];
static int g_related_cnt = 0;
static int g_related_dirty = 0;

static BsFavFolder g_fav_folders[24];
static int g_fav_cnt = 0;
static int g_fav_dirty = 0;

static int g_rel_like = 0;
static int g_rel_coin = 0;
static int g_rel_fav = 0;
static int g_rel_toview = 0;
static int g_interact_dirty = 0;
static int g_dm_settings_dirty = 0;
static int g_loop_mode = 0; /* 0=顺序连播 1=单曲循环 2=播完停止 */

static AppQueueItem g_queue[APP_MAX_QUEUE];
static int g_queue_cnt = 0;
static int g_queue_idx = 0;
static int g_queue_kind = 0;

typedef struct {
    char bvid[32];
    int64_t cid;
    int64_t pos_ms;
} ProgEntry;
static ProgEntry g_prog_cache[APP_MAX_PROG];
static int g_prog_cnt = 0;

static const float k_speeds[5] = { 1.0f, 1.25f, 1.5f, 2.0f, 0.75f };
static int g_speed_idx = 0;
static int g_buvid_checked = 0;

static pthread_t g_feed_th;
static int g_feed_th_active = 0;
static int g_feed_req_tab = 0;
static int g_feed_req_page = 1;
static int g_feed_page[3] = { 1, 1, 1 };

static pthread_t g_search_th;
static int g_search_th_active = 0;
static char g_search_kw[128] = { 0 };

static pthread_t g_play_th;
static int g_play_th_active = 0;
static char g_open_bvid[32] = { 0 };
static int64_t g_open_cid = 0;
static int64_t g_open_aid = 0;
static int64_t g_open_start_ms = 0;
static int g_open_offline = 0;
static int g_is_offline_play = 0;
static int g_triple_state = 0;
static int g_cache_state = 0; /* 0=未缓存 1=缓存中 2=已缓存 */
static int g_pl_err_shown = 0;
static int g_eof_handled = 0;
static uint32_t g_play_gen = 0;

static uint64_t g_dm_loaded_mask = 0;
static int g_dm_last_seg = 1;
static int g_dm_loading = 0;
static pthread_t g_dm_th;
static int g_dm_th_active = 0;

static char *g_vs_json = NULL;
static uint8_t *g_vs_jpg = NULL;
static size_t g_vs_jpg_len = 0;
static int g_vs_dirty = 0;

static pthread_t g_tri_th;
static int g_tri_th_active = 0;
static pthread_t g_cmt_th;
static int g_cmt_th_active = 0;
static pthread_t g_fav_th;
static int g_fav_th_active = 0;
static pthread_t g_cache_th;
static int g_cache_th_active = 0;
static pthread_t g_hb_th;
static int g_hb_th_active = 0;
static int g_hb_running = 0;

static uint32_t g_last_prog_ms = 0;
static uint32_t g_last_hb_ms = 0;

static void app_log(const char *fmt, ...)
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

static int hex_v(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int write_utf8(char *out, int cap, unsigned cp)
{
    if (cp < 0x80u && cap >= 1) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800u && cap >= 2) {
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp <= 0xFFFFu && cap >= 3) {
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    return 0;
}

static void strip_em_tags(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (*r == '<') {
            const char *gt = strchr(r, '>');
            if (gt) {
                r = (char *)(gt + 1);
                continue;
            }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

static int extract_str_span(const char *s, const char *end, const char *key, char *out, int cap)
{
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(s, pat);
    if (!p || p >= end) return -1;
    p += strlen(pat);
    while (p < end && (*p == ' ' || *p == '\t' || *p == ':')) p++;
    if (p >= end || *p != '"') return -1;
    p++;
    int i = 0;
    while (p < end && *p != '"' && i < cap - 4) {
        if (p[0] == '\\' && p + 1 < end) {
            if (p[1] == 'n' || p[1] == 'r') {
                out[i++] = ' ';
                p += 2;
                continue;
            }
            if (p[1] == 'u' && p + 5 < end) {
                int d0 = hex_v(p[2]), d1 = hex_v(p[3]), d2 = hex_v(p[4]), d3 = hex_v(p[5]);
                if (d0 >= 0 && d1 >= 0 && d2 >= 0 && d3 >= 0) {
                    unsigned cp = (unsigned)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
                    int n = write_utf8(out + i, cap - 1 - i, cp);
                    if (n > 0) i += n;
                    p += 6;
                    continue;
                }
            }
            p++;
        }
        out[i++] = *p++;
    }
    out[i] = '\0';
    strip_em_tags(out);
    return (i > 0) ? 0 : -1;
}

static int extract_int_span(const char *s, const char *end, const char *key, int64_t *out)
{
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(s, pat);
    if (!p || p >= end) return -1;
    p += strlen(pat);
    while (p < end && (*p == ' ' || *p == '\t' || *p == ':')) p++;
    if (p >= end) return -1;
    if (*p == '"') {
        int m = 0, sec = 0;
        if (sscanf(p + 1, "%d:%d", &m, &sec) == 2) {
            *out = (int64_t)m * 60 + sec;
            return 0;
        }
        return -1;
    }
    char *ep = NULL;
    long long v = strtoll(p, &ep, 10);
    if (ep == p) return -1;
    *out = (int64_t)v;
    return 0;
}

static const char *find_enclosing_obj(const char *root, const char *pos, const char **out_end)
{
    const char *l = pos;
    int depth = 0;
    while (l > root) {
        l--;
        if (*l == '}') depth++;
        else if (*l == '{') {
            if (depth == 0) break;
            depth--;
        }
    }
    if (*l != '{') return NULL;
    depth = 0;
    int in_str = 0;
    for (const char *p = l; *p; ++p) {
        if (in_str) {
            if (*p == '\\' && p[1]) { ++p; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '{') depth++;
        else if (*p == '}') {
            if (--depth == 0) {
                *out_end = p;
                return l;
            }
        }
    }
    return NULL;
}

static int parse_video_list(const char *json, int tab, AppVideoItem *out, int max_n)
{
    if (!json || !out || max_n <= 0) return 0;
    int cnt = 0;
    const char *cur = json;
    while (cnt < max_n) {
        const char *bv = strstr(cur, "\"bvid\"");
        if (!bv) break;
        const char *obj_end = NULL;
        const char *obj = find_enclosing_obj(json, bv, &obj_end);
        if (!obj || !obj_end || obj_end <= bv) {
            cur = bv + 6;
            continue;
        }
        AppVideoItem it;
        memset(&it, 0, sizeof it);
        it.tab = tab;
        if (extract_str_span(bv, obj_end, "bvid", it.bvid, sizeof it.bvid) == 0 &&
            strncmp(it.bvid, "BV", 2) == 0 &&
            extract_str_span(obj, obj_end, "title", it.title, sizeof it.title) == 0) {
            int dup = 0;
            for (int j = 0; j < cnt; ++j) {
                if (strcmp(out[j].bvid, it.bvid) == 0) { dup = 1; break; }
            }
            if (!dup) {
                int64_t v = 0;
                if (extract_int_span(obj, obj_end, "cid", &v) == 0) it.cid = v;
                if (extract_int_span(obj, obj_end, "duration", &v) == 0) it.dur_s = (int)v;
                if (extract_str_span(obj, obj_end, "name", it.up, sizeof it.up) != 0) {
                    if (extract_str_span(obj, obj_end, "author", it.up, sizeof it.up) != 0) {
                        snprintf(it.up, sizeof it.up, "UP主");
                    }
                }
                if (extract_str_span(obj, obj_end, "pic", it.cover, sizeof it.cover) != 0) {
                    extract_str_span(obj, obj_end, "cover", it.cover, sizeof it.cover);
                }
                out[cnt++] = it;
            }
        }
        cur = (obj_end > bv) ? (obj_end + 1) : (bv + 6);
    }
    return cnt;
}

static int parse_comments_json(const char *json, PlayerComment *out, int max_n)
{
    if (!json || !out || max_n <= 0) return 0;
    const char *arr = strstr(json, "\"replies\"");
    if (!arr) return 0;
    const char *cur = arr;
    int cnt = 0;
    while (cnt < max_n) {
        const char *rp = strstr(cur, "\"rpid\"");
        if (!rp) break;
        const char *obj_end = NULL;
        const char *obj = find_enclosing_obj(arr, rp, &obj_end);
        if (!obj || !obj_end || obj_end <= rp) {
            cur = rp + 6;
            continue;
        }
        const char *csec = strstr(obj, "\"content\"");
        const char *msec = strstr(obj, "\"member\"");
        if (csec && csec < obj_end && msec && msec < obj_end) {
            PlayerComment c;
            memset(&c, 0, sizeof c);
            int64_t rpid = 0, lk = 0, rc = 0;
            extract_int_span(obj, obj_end, "rpid", &rpid);
            extract_int_span(obj, obj_end, "rcount", &rc);
            if (rc <= 0) extract_int_span(obj, obj_end, "count", &rc);
            c.rpid = rpid;
            c.rcount = rc > 0 ? (int)rc : 0;
            if (extract_str_span(csec, obj_end, "message", c.text, sizeof c.text) == 0 && c.text[0]) {
                if (extract_str_span(msec, obj_end, "uname", c.user, sizeof c.user) != 0) {
                    snprintf(c.user, sizeof c.user, "观众");
                }
                if (extract_int_span(obj, obj_end, "like", &lk) == 0 && lk > 0) {
                    c.like = (int)lk;
                }
                out[cnt++] = c;
            }
        }
        cur = (obj_end > rp) ? (obj_end + 1) : (rp + 6);
    }
    return cnt;
}

static void load_local_progress(void)
{
    FILE *f = fopen(APP_PROG_PATH, "rb");
    if (!f) return;
    char *buf = (char *)calloc(4096, 1);
    if (!buf) { fclose(f); return; }
    size_t n = fread(buf, 1, 4095, f);
    fclose(f);
    buf[n] = '\0';

    pthread_mutex_lock(&g_app_mu);
    g_prog_cnt = 0;
    const char *cur = buf;
    while (g_prog_cnt < APP_MAX_PROG) {
        const char *obj = strchr(cur, '{');
        if (!obj) break;
        const char *end = strchr(obj, '}');
        if (!end) break;
        ProgEntry pe;
        memset(&pe, 0, sizeof pe);
        if (extract_str_span(obj, end, "b", pe.bvid, sizeof pe.bvid) == 0 &&
            extract_int_span(obj, end, "c", &pe.cid) == 0 &&
            extract_int_span(obj, end, "p", &pe.pos_ms) == 0 && pe.pos_ms > 0) {
            g_prog_cache[g_prog_cnt++] = pe;
        }
        cur = end + 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    free(buf);
}

static void save_local_progress_now(const char *bvid, int64_t cid, int64_t pos_ms, int64_t dur_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return;
    int64_t keep_ms = pos_ms;
    if (keep_ms < 3000 || (dur_ms > 5000 && keep_ms >= dur_ms - 5000)) {
        keep_ms = 0;
    }

    pthread_mutex_lock(&g_app_mu);
    int found = -1;
    for (int i = 0; i < g_prog_cnt; ++i) {
        if (strcmp(g_prog_cache[i].bvid, bvid) == 0 && g_prog_cache[i].cid == cid) {
            found = i;
            break;
        }
    }
    if (keep_ms <= 0) {
        if (found >= 0) {
            for (int i = found; i + 1 < g_prog_cnt; ++i) g_prog_cache[i] = g_prog_cache[i + 1];
            g_prog_cnt--;
        }
    } else {
        if (found >= 0) {
            for (int i = found; i > 0; --i) g_prog_cache[i] = g_prog_cache[i - 1];
        } else {
            int top = g_prog_cnt < APP_MAX_PROG ? g_prog_cnt : (APP_MAX_PROG - 1);
            for (int i = top; i > 0; --i) g_prog_cache[i] = g_prog_cache[i - 1];
            if (g_prog_cnt < APP_MAX_PROG) g_prog_cnt++;
        }
        snprintf(g_prog_cache[0].bvid, sizeof g_prog_cache[0].bvid, "%s", bvid);
        g_prog_cache[0].cid = cid;
        g_prog_cache[0].pos_ms = keep_ms;
    }

    mkdir("/userdisk/bilipen", 0755);
    FILE *f = fopen(APP_PROG_PATH, "wb");
    if (f) {
        fputc('[', f);
        for (int i = 0; i < g_prog_cnt; ++i) {
            fprintf(f, "%s{\"b\":\"%s\",\"c\":%lld,\"p\":%lld}",
                    i ? "," : "", g_prog_cache[i].bvid,
                    (long long)g_prog_cache[i].cid, (long long)g_prog_cache[i].pos_ms);
        }
        fputs("]\n", f);
        fclose(f);
    }
    pthread_mutex_unlock(&g_app_mu);
}

static int64_t lookup_local_progress(const char *bvid, int64_t cid, int64_t dur_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return 0;
    int64_t ret = 0;
    pthread_mutex_lock(&g_app_mu);
    for (int i = 0; i < g_prog_cnt; ++i) {
        if (strcmp(g_prog_cache[i].bvid, bvid) == 0 && g_prog_cache[i].cid == cid) {
            ret = g_prog_cache[i].pos_ms;
            break;
        }
    }
    pthread_mutex_unlock(&g_app_mu);
    if (ret <= 3000 || (dur_ms > 5000 && ret >= dur_ms - 5000)) return 0;
    return ret;
}

static void clear_cover_slots_locked(void)
{
    for (int i = 0; i < APP_MAX_ITEMS; ++i) {
        free(g_cov_slots[i].bgra);
        memset(&g_cov_slots[i], 0, sizeof g_cov_slots[i]);
    }
}

static uint8_t *resize_bgra_nn(const uint8_t *src, int sw, int sh, int dw, int dh)
{
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return NULL;
    uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4u);
    if (!dst) return NULL;
    for (int y = 0; y < dh; ++y) {
        int sy = (y * sh) / dh;
        const uint8_t *srow = src + (size_t)sy * (size_t)sw * 4u;
        uint8_t *drow = dst + (size_t)y * (size_t)dw * 4u;
        for (int x = 0; x < dw; ++x) {
            int sx = (x * sw) / dw;
            memcpy(drow + (size_t)x * 4u, srow + (size_t)sx * 4u, 4u);
        }
    }
    return dst;
}

static void *cover_worker_fn(void *arg)
{
    uint32_t my_gen = (uint32_t)(uintptr_t)arg;
    char urls[APP_MAX_ITEMS][256];
    int cnt = 0;

    pthread_mutex_lock(&g_app_mu);
    cnt = g_feed_cnt;
    for (int i = 0; i < cnt && i < APP_MAX_ITEMS; ++i) {
        snprintf(urls[i], sizeof urls[i], "%s", g_feed_items[i].cover);
    }
    pthread_mutex_unlock(&g_app_mu);

    const LayoutMetrics *m = lm_get();
    int cpad = m->pad / 2;
    int cw = m->cardW - cpad * 2;
    int ch = m->coverH - m->pad;
    if (ch < m->barH * 2) ch = m->coverH * 4 / 5;
    if (cw <= 0 || ch <= 0) return NULL;

    for (int i = 0; i < cnt && i < APP_MAX_ITEMS; ++i) {
        if (__atomic_load_n(&g_cov_quit, __ATOMIC_ACQUIRE) ||
            __atomic_load_n(&g_cov_gen, __ATOMIC_ACQUIRE) != my_gen) {
            break;
        }
        if (!urls[i][0]) continue;

        char base[280];
        if (urls[i][0] == '/' && urls[i][1] == '/') {
            snprintf(base, sizeof base, "http:%s", urls[i]);
        } else {
            snprintf(base, sizeof base, "%s", urls[i]);
        }

        char req_url[384];
        if (img_url_cover(req_url, sizeof req_url, base, cw, ch) != 0) continue;

        uint8_t *jpg = NULL;
        size_t jpg_len = 0;
        if (bs_http_get_bytes(req_url, NULL, &jpg, &jpg_len) != 0 || !jpg) continue;

        uint8_t *dec = NULL;
        int dw = 0, dh = 0;
        int drc = sp_decode_jpeg_bgra(jpg, jpg_len, &dec, &dw, &dh);
        free(jpg);
        if (drc != 0 || !dec || dw <= 0 || dh <= 0) {
            free(dec);
            continue;
        }

        uint8_t *final_px = dec;
        if (dw != cw || dh != ch) {
            uint8_t *scaled = resize_bgra_nn(dec, dw, dh, cw, ch);
            free(dec);
            if (!scaled) continue;
            final_px = scaled;
            dw = cw;
            dh = ch;
        }

        uint32_t accent = 0;
        img_dominant_color(final_px, dw, dh, dw * 4, &accent);

        pthread_mutex_lock(&g_app_mu);
        if (__atomic_load_n(&g_cov_gen, __ATOMIC_ACQUIRE) == my_gen &&
            !__atomic_load_n(&g_cov_quit, __ATOMIC_ACQUIRE)) {
            free(g_cov_slots[i].bgra);
            g_cov_slots[i].bgra = final_px;
            g_cov_slots[i].w = dw;
            g_cov_slots[i].h = dh;
            g_cov_slots[i].accent = accent;
            g_cov_slots[i].gen = my_gen;
            g_cov_slots[i].ready = 1;
            g_cov_slots[i].delivered = 0;
            final_px = NULL;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(final_px);
    }
    return NULL;
}

static void stop_cover_worker(void)
{
    __atomic_store_n(&g_cov_quit, 1, __ATOMIC_RELEASE);
    if (g_cov_th_active) {
        pthread_join(g_cov_th, NULL);
        g_cov_th_active = 0;
    }
    pthread_mutex_lock(&g_app_mu);
    clear_cover_slots_locked();
    pthread_mutex_unlock(&g_app_mu);
}

static void start_cover_worker(void)
{
    stop_cover_worker();
    __atomic_store_n(&g_cov_quit, 0, __ATOMIC_RELEASE);
    uint32_t gen = __atomic_add_fetch(&g_cov_gen, 1u, __ATOMIC_ACQ_REL);
    if (pthread_create(&g_cov_th, NULL, cover_worker_fn, (void *)(uintptr_t)gen) == 0) {
        g_cov_th_active = 1;
    }
}

static int app_feed_cb(int tab, int page, HomeItem **out, int *n)
{
    (void)tab;
    (void)page;
    pthread_mutex_lock(&g_app_mu);
    if (g_feed_cnt <= 0) {
        pthread_mutex_unlock(&g_app_mu);
        return -1;
    }
    for (int i = 0; i < g_feed_cnt; ++i) {
        g_home_view[i].id = g_feed_items[i].cid;
        g_home_view[i].bvid = g_feed_items[i].bvid;
        g_home_view[i].title = g_feed_items[i].title;
        g_home_view[i].cover = g_feed_items[i].cover;
        g_home_view[i].up = g_feed_items[i].up;
        g_home_view[i].dur_s = g_feed_items[i].dur_s;
        g_home_view[i].tab = g_feed_tab;
    }
    *out = g_home_view;
    *n = g_feed_cnt;
    pthread_mutex_unlock(&g_app_mu);
    return 0;
}

static void *feed_worker_fn(void *arg)
{
    int packed = (int)(intptr_t)arg;
    int tab = packed & 0xFF;
    int page = (packed >> 8) & 0xFF;
    if (page < 1) page = 1;
    char *js = NULL;
    int rc = -1;

    if (!g_buvid_checked) {
        g_buvid_checked = 1;
        bs_auth_ensure_buvid();
    }
    if (tab == 0) {
        bs_wbi_refresh_keys(0);
        rc = bs_feed_recommend(page, &js);
    } else if (tab == 1) {
        rc = bs_hot_list(page, &js);
    } else if (tab == 2) {
        rc = bs_dyn_list(page, 1, &js);
    }

    if (rc == 0 && js) {
        AppVideoItem parsed[APP_MAX_ITEMS];
        int cnt = parse_video_list(js, tab, parsed, APP_MAX_ITEMS);
        app_log("[APP] FEED tab=%d pg=%d rc=%d parsed=%d", tab, page, rc, cnt);
        if (cnt > 0) {
            pthread_mutex_lock(&g_app_mu);
            if (g_feed_req_tab == tab && g_feed_req_page == page) {
                memcpy(g_feed_items, parsed, (size_t)cnt * sizeof(AppVideoItem));
                g_feed_cnt = cnt;
                g_feed_tab = tab;
                g_feed_dirty = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
        } else if (page > 1 && tab >= 0 && tab <= 2) {
            g_feed_page[tab] = 1;
        }
        bs_http_free(js);
    } else {
        app_log("[APP] FEED_ERR tab=%d pg=%d rc=%d", tab, page, rc);
        if (js) bs_http_free(js);
    }
    return NULL;
}

static void start_feed_fetch(int tab, int page)
{
    if (tab < 0 || tab > 2) return;
    if (tab == 2 && !bs_auth_is_login()) {
        app_log("[APP] 动态需要登录，跳转扫码页");
        ui_show(PAGE_LOGIN);
        return;
    }
    stop_cover_worker();
    if (g_feed_th_active) {
        pthread_join(g_feed_th, NULL);
        g_feed_th_active = 0;
    }
    pthread_mutex_lock(&g_app_mu);
    g_feed_req_tab = tab;
    g_feed_req_page = page;
    g_feed_tab = tab;
    g_feed_cnt = 0;
    g_feed_dirty = 0;
    pthread_mutex_unlock(&g_app_mu);

    if (ui_current() == PAGE_HOME) {
        page_home_show_loading(tab);
    }
    int packed = (tab & 0xFF) | ((page & 0xFF) << 8);
    if (pthread_create(&g_feed_th, NULL, feed_worker_fn, (void *)(intptr_t)packed) == 0) {
        g_feed_th_active = 1;
    }
}

void app_ctrl_load_tab(int tab)
{
    if (tab < 0 || tab > 2) return;
    g_feed_page[tab] = 1;
    start_feed_fetch(tab, 1);
}

void app_ctrl_refresh_tab(void)
{
    int tab = g_feed_tab;
    if (tab < 0 || tab > 2) tab = 0;
    g_feed_page[tab]++;
    if (g_feed_page[tab] > 20) g_feed_page[tab] = 1;
    start_feed_fetch(tab, g_feed_page[tab]);
}

static void *search_worker_fn(void *arg)
{
    (void)arg;
    char kw[128];
    pthread_mutex_lock(&g_app_mu);
    snprintf(kw, sizeof kw, "%s", g_search_kw);
    pthread_mutex_unlock(&g_app_mu);

    char *js = NULL;
    int rc = bs_search(kw, 1, &js);
    if (rc == 0 && js) {
        AppVideoItem parsed[APP_MAX_ITEMS];
        int cnt = parse_video_list(js, 0, parsed, APP_MAX_ITEMS);
        app_log("[APP] SEARCH kw=%s rc=%d cnt=%d", kw, rc, cnt);
        pthread_mutex_lock(&g_app_mu);
        memcpy(g_search_items, parsed, (size_t)cnt * sizeof(AppVideoItem));
        g_search_cnt = cnt;
        g_search_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        bs_http_free(js);
    } else {
        app_log("[APP] SEARCH_ERR kw=%s rc=%d", kw, rc);
        if (js) bs_http_free(js);
    }
    return NULL;
}

void app_ctrl_search(const char *keyword)
{
    if (!keyword || !keyword[0]) return;
    if (g_search_th_active) {
        pthread_join(g_search_th, NULL);
        g_search_th_active = 0;
    }
    pthread_mutex_lock(&g_app_mu);
    snprintf(g_search_kw, sizeof g_search_kw, "%s", keyword);
    pthread_mutex_unlock(&g_app_mu);
    if (ui_current() != PAGE_SEARCH) {
        ui_show(PAGE_SEARCH);
    }
    pg_search_set_query_state(keyword, "正在搜索哔哩哔哩...");
    if (pthread_create(&g_search_th, NULL, search_worker_fn, NULL) == 0) {
        g_search_th_active = 1;
    }
}

static void extract_first_vs_image(const char *json, char *out, size_t cap)
{
    out[0] = '\0';
    const char *arr = strstr(json, "\"image\"");
    if (!arr) return;
    const char *p = strchr(arr, '[');
    const char *end = p ? strchr(p, ']') : NULL;
    if (!p || !end) return;
    const char *q1 = strchr(p + 1, '"');
    const char *q2 = (q1 && q1 < end) ? strchr(q1 + 1, '"') : NULL;
    if (!q1 || !q2 || q2 >= end) return;
    char raw[280];
    size_t n = (size_t)(q2 - (q1 + 1));
    if (n == 0 || n >= sizeof raw) return;
    size_t w = 0;
    for (size_t i = 0; i < n && w + 1 < sizeof raw; ++i) {
        if (q1[1 + i] == '\\' && i + 1 < n && q1[2 + i] == '/') continue;
        raw[w++] = q1[1 + i];
    }
    raw[w] = '\0';
    if (raw[0] == '/' && raw[1] == '/') {
        snprintf(out, cap, "%s%s", BS_HTTPS_PREFIX, raw);
    } else {
        snprintf(out, cap, "%s", raw);
    }
}

typedef struct {
    uint32_t gen;
    int64_t cid;
    int seg;
    int replace;
} DmJob;

static void *dm_seg_worker_fn(void *arg)
{
    DmJob *j = (DmJob *)arg;
    uint32_t gen = j->gen;
    int64_t cid = j->cid;
    int seg = j->seg;
    int replace = j->replace;
    free(j);

    char dm_url[256];
    snprintf(dm_url, sizeof dm_url, BS_EP_DM_SEG_FMT, (long long)cid, seg);
    uint8_t *dm_buf = NULL;
    size_t dm_len = 0;
    int hrc = bs_http_get_bytes(dm_url, NULL, &dm_buf, &dm_len);
    if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) && hrc == 0 && dm_buf && dm_len > 0) {
        int drc = replace ? dm_load_seg(dm_buf, dm_len) : dm_append_seg(dm_buf, dm_len);
        if (drc == 0) {
            pthread_mutex_lock(&g_app_mu);
            if (g_play_gen == gen && seg >= 1 && seg <= 60) {
                if (replace) g_dm_loaded_mask = 0;
                g_dm_loaded_mask |= (1ULL << (seg - 1));
                g_dm_last_seg = seg;
            }
            pthread_mutex_unlock(&g_app_mu);
        }
        app_log("[APP] DM_SEG cid=%lld seg=%d rep=%d bytes=%zu drc=%d",
                (long long)cid, seg, replace, dm_len, drc);
    }
    free(dm_buf);
    __atomic_store_n(&g_dm_loading, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void launch_dm_seg(int seg, int replace)
{
    if (seg < 1 || seg > 60) return;
    if (__atomic_load_n(&g_dm_loading, __ATOMIC_ACQUIRE)) return;

    pthread_mutex_lock(&g_app_mu);
    uint32_t gen = g_play_gen;
    int64_t cid = g_open_cid;
    int offline = g_open_offline;
    pthread_mutex_unlock(&g_app_mu);
    if (offline || cid <= 0) return;

    if (g_dm_th_active) {
        pthread_join(g_dm_th, NULL);
        g_dm_th_active = 0;
    }
    DmJob *j = (DmJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->gen = gen;
    j->cid = cid;
    j->seg = seg;
    j->replace = replace;
    __atomic_store_n(&g_dm_loading, seg, __ATOMIC_RELEASE);
    if (pthread_create(&g_dm_th, NULL, dm_seg_worker_fn, j) == 0) {
        g_dm_th_active = 1;
    } else {
        __atomic_store_n(&g_dm_loading, 0, __ATOMIC_RELEASE);
        free(j);
    }
}

static void *play_worker_fn(void *arg)
{
    uint32_t gen = (uint32_t)(uintptr_t)arg;
    char bvid[32];
    int64_t cid = 0;
    int64_t aid = 0;
    int64_t explicit_start_ms = 0;
    int64_t cur_dur_ms = 0;
    int offline = 0;
    pthread_mutex_lock(&g_app_mu);
    snprintf(bvid, sizeof bvid, "%s", g_open_bvid);
    cid = g_open_cid;
    explicit_start_ms = g_open_start_ms;
    cur_dur_ms = g_pl_dur_ms;
    offline = g_open_offline;
    pthread_mutex_unlock(&g_app_mu);

    if (offline) {
        int64_t start_ms = explicit_start_ms > 0 ? explicit_start_ms : lookup_local_progress(bvid, cid, cur_dur_ms);
        dm_clear();
        int rc = cp_play_offline(bvid, cid, start_ms);
        app_log("[APP] OFFLINE_PLAY bvid=%s cid=%lld start=%lld rc=%d",
                bvid, (long long)cid, (long long)start_ms, rc);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (rc == 0 && start_ms > 0) {
                char ts[16];
                pg_player_format_ms(start_ms, ts, sizeof ts);
                snprintf(g_pl_status, sizeof g_pl_status, "离线续播 %s", ts);
            } else {
                snprintf(g_pl_status, sizeof g_pl_status,
                         rc == 0 ? "离线播放 360P" : "离线缓存校验失败(%d)", rc);
            }
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        return NULL;
    }

    /* 优先级 1：拉取详情+分P（供 aid、cid 与选集） */
    BsVideoDetail detail;
    memset(&detail, 0, sizeof detail);
    if (bs_video_detail(bvid, &detail) == 0) {
        aid = detail.aid;
        if (cid <= 0) cid = detail.cid;
        if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (detail.title[0]) snprintf(g_pl_title, sizeof g_pl_title, "%s", detail.title);
            if (detail.up[0]) snprintf(g_pl_up, sizeof g_pl_up, "%s", detail.up);
            g_part_cnt = 0;
            g_part_idx = 0;
            int pc = detail.page_cnt < BS_MAX_PARTS ? detail.page_cnt : BS_MAX_PARTS;
            for (int i = 0; i < pc; ++i) {
                snprintf(g_parts[i].bvid, sizeof g_parts[i].bvid, "%s", bvid);
                g_parts[i].cid = detail.pages[i].cid;
                snprintf(g_parts[i].title, sizeof g_parts[i].title, "%s", detail.pages[i].part);
                snprintf(g_parts[i].sub, sizeof g_parts[i].sub, "P%d", detail.pages[i].page > 0 ? detail.pages[i].page : (i + 1));
                g_parts[i].dur_s = detail.pages[i].duration_s;
                if (g_parts[i].cid == cid) {
                    g_part_idx = i;
                    if (g_parts[i].dur_s > 0) cur_dur_ms = (int64_t)g_parts[i].dur_s * 1000LL;
                }
            }
            g_part_cnt = pc;
            if (cur_dur_ms <= 0 && detail.duration_s > 0) cur_dur_ms = (int64_t)detail.duration_s * 1000LL;
            g_pl_dur_ms = cur_dur_ms;
            g_parts_dirty = 1;
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }

    if (cid <= 0) {
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            snprintf(g_pl_status, sizeof g_pl_status, "获取视频信息失败");
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        return NULL;
    }

    int cst = 0;
    int64_t cbytes = 0;
    int cached = (cs_task_get(bvid, cid, &cst, &cbytes) == 0 && cst == 1) ? 2 : 0;

    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        g_open_cid = cid;
        g_open_aid = aid;
        if (g_cache_state == 0 && cached) g_cache_state = cached;
    }
    pthread_mutex_unlock(&g_app_mu);

    /* 优先级 2：读取断点续播位置（显式历史进度 -> play/wbi/v2 -> 本地记录） */
    int64_t start_ms = explicit_start_ms;
    if (start_ms <= 0) {
        BsPlayInfo pinfo;
        if (bs_play_info(bvid, cid, cur_dur_ms, &pinfo) == 0 && pinfo.last_play_time_ms > 3000) {
            if (pinfo.last_play_cid <= 0 || pinfo.last_play_cid == cid) {
                start_ms = pinfo.last_play_time_ms;
            }
        }
        if (start_ms <= 0) {
            start_ms = lookup_local_progress(bvid, cid, cur_dur_ms);
        }
    }
    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

    /* 优先级 3：起播视频流并拉取当前分段弹幕 */
    dm_clear();
    int rc = bs_play_begin(bvid, cid, 16, start_ms);
    app_log("[APP] PLAY bvid=%s aid=%lld cid=%lld start=%lld rc=%d",
            bvid, (long long)aid, (long long)cid, (long long)start_ms, rc);
    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        if (rc == 0 && start_ms > 0) {
            char ts[16];
            pg_player_format_ms(start_ms, ts, sizeof ts);
            snprintf(g_pl_status, sizeof g_pl_status, "续播 %s 360P", ts);
        } else if (rc == 0) {
            snprintf(g_pl_status, sizeof g_pl_status, "播放中 360P");
        } else if (rc == -2) {
            snprintf(g_pl_status, sizeof g_pl_status, "需要登录或风控拦截(%d)", rc);
        } else {
            snprintf(g_pl_status, sizeof g_pl_status, "起播失败 rc=%d", rc);
        }
        g_player_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);

    if (rc != 0 || gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

    /* 仅拉取起播所在弹幕分段 */
    int init_seg = (int)(start_ms / 360000LL) + 1;
    if (init_seg < 1) init_seg = 1;
    if (init_seg <= 60) {
        char dm_url[256];
        snprintf(dm_url, sizeof dm_url, BS_EP_DM_SEG_FMT, (long long)cid, init_seg);
        uint8_t *dm_buf = NULL;
        size_t dm_len = 0;
        int hrc = bs_http_get_bytes(dm_url, NULL, &dm_buf, &dm_len);
        int drc = -1;
        if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) && hrc == 0 && dm_buf && dm_len > 0) {
            drc = dm_load_seg(dm_buf, dm_len);
            if (drc == 0) {
                pthread_mutex_lock(&g_app_mu);
                if (gen == g_play_gen) {
                    g_dm_loaded_mask = (1ULL << (init_seg - 1));
                    g_dm_last_seg = init_seg;
                }
                pthread_mutex_unlock(&g_app_mu);
            }
        }
        free(dm_buf);
        app_log("[APP] DM cid=%lld seg=%d hrc=%d bytes=%zu drc=%d",
                (long long)cid, init_seg, hrc, dm_len, drc);
    }

    /* 严格等待首帧视频解码出画（至多 1500ms），再拉取互动状态、相关推荐、评论第 1 页、雪碧图 */
    for (int wi = 0; wi < 30; ++wi) {
        if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;
        if (!pl_is_running() || vdec_decoded_count() > 0) break;
        struct timespec ts = { 0, 50 * 1000000L };
        nanosleep(&ts, NULL);
    }
    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) || !pl_is_running()) return NULL;

    /* 1. 互动状态回显（赞/币/藏） */
    if (aid > 0 && bs_auth_is_login()) {
        BsVideoRelation rel;
        if (bs_video_relation(aid, bvid, &rel) == 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                g_rel_like = rel.like;
                g_rel_coin = rel.coin;
                g_rel_fav = rel.favorite;
                g_triple_state = (rel.like && rel.coin > 0 && rel.favorite) ? 1 : 0;
                g_interact_dirty = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
        }
    }

    /* 2. 相关推荐列表 */
    if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        char *rel_js = NULL;
        if (bs_related_videos(bvid, &rel_js) == 0 && rel_js) {
            AppVideoItem parsed[APP_MAX_ITEMS];
            int rcnt = parse_video_list(rel_js, 0, parsed, APP_MAX_ITEMS);
            bs_http_free(rel_js);
            if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
                pthread_mutex_lock(&g_app_mu);
                if (gen == g_play_gen) {
                    g_related_cnt = 0;
                    for (int i = 0; i < rcnt && i < APP_MAX_ITEMS; ++i) {
                        if (strcmp(parsed[i].bvid, bvid) == 0) continue;
                        int idx = g_related_cnt++;
                        snprintf(g_related[idx].bvid, sizeof g_related[idx].bvid, "%s", parsed[i].bvid);
                        g_related[idx].cid = parsed[i].cid;
                        snprintf(g_related[idx].title, sizeof g_related[idx].title, "%s", parsed[i].title);
                        snprintf(g_related[idx].sub, sizeof g_related[idx].sub, "%s", parsed[i].up);
                        g_related[idx].dur_s = parsed[i].dur_s;
                    }
                    g_related_dirty = 1;
                }
                pthread_mutex_unlock(&g_app_mu);
            }
        } else if (rel_js) {
            bs_http_free(rel_js);
        }
    }

    /* 3. 评论第 1 页（支持游客与登录态） */
    if (aid > 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        char *rjs = NULL;
        int rrc = bs_comment_page(aid, 1, 12, g_cmt_sort_hot, &rjs);
        PlayerComment cmts[12];
        int ccnt = 0;
        if (rrc == 0 && rjs) {
            ccnt = parse_comments_json(rjs, cmts, 12);
        }
        if (rjs) bs_http_free(rjs);
        app_log("[APP] REPLY aid=%lld rc=%d cnt=%d", (long long)aid, rrc, ccnt);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (ccnt > 0) memcpy(g_comments, cmts, (size_t)ccnt * sizeof(PlayerComment));
            g_comments_cnt = ccnt;
            g_cmt_page = 1;
            g_cmt_has_more = (ccnt >= 12) ? 1 : 0;
            g_cmt_sub_mode = 0;
            g_cmt_sub_root = 0;
            g_comments_dirty = 1;
            g_comments_loaded = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }

    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) || !pl_is_running()) return NULL;

    /* 4. 雪碧图预览 */
    char vs_url[256];
    snprintf(vs_url, sizeof vs_url, BS_EP_VIDEOSHOT_FMT, bvid, (long long)cid);
    char *vs_js = NULL;
    if (bs_http_get_json(vs_url, NULL, &vs_js) == 0 && vs_js) {
        char img_url[320] = { 0 };
        extract_first_vs_image(vs_js, img_url, sizeof img_url);
        uint8_t *sjpg = NULL;
        size_t slen = 0;
        if (img_url[0]) {
            bs_http_get_bytes(img_url, NULL, &sjpg, &slen);
        }
        app_log("[APP] VIDEOSHOT cid=%lld jpg=%zu", (long long)cid, slen);
        size_t vs_len = strlen(vs_js);
        char *vs_copy = (char *)malloc(vs_len + 1u);
        if (vs_copy) memcpy(vs_copy, vs_js, vs_len + 1u);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            free(g_vs_json);
            free(g_vs_jpg);
            g_vs_json = vs_copy;
            g_vs_jpg = sjpg;
            g_vs_jpg_len = slen;
            g_vs_dirty = 1;
            vs_copy = NULL;
            sjpg = NULL;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(vs_copy);
        free(sjpg);
        bs_http_free(vs_js);
    } else if (vs_js) {
        bs_http_free(vs_js);
    }
    return NULL;
}

static void open_video_internal(const char *bvid, int64_t cid, const char *title, const char *up,
                                int64_t dur_ms, int64_t start_ms, int offline, int preserve_queue)
{
    if (!bvid || !bvid[0]) return;
    if (pl_is_running()) {
        save_local_progress_now(g_open_bvid, g_open_cid, pl_master_pts_ms(), g_pl_dur_ms);
    }
    pl_stop();
    uint32_t gen = __atomic_add_fetch(&g_play_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_play_th_active) {
        pthread_join(g_play_th, NULL);
        g_play_th_active = 0;
    }
    if (g_dm_th_active) {
        pthread_join(g_dm_th, NULL);
        g_dm_th_active = 0;
    }

    g_speed_idx = 0;
    int cst = 0;
    int64_t cbytes = 0;
    int cached = (cid > 0 && cs_task_get(bvid, cid, &cst, &cbytes) == 0 && cst == 1) ? 2 : 0;

    pthread_mutex_lock(&g_app_mu);
    if (!preserve_queue) {
        g_queue_kind = 0;
        g_queue_cnt = 0;
        g_queue_idx = 0;
    }
    snprintf(g_open_bvid, sizeof g_open_bvid, "%s", bvid);
    g_open_cid = cid;
    g_open_aid = 0;
    g_open_start_ms = start_ms > 0 ? start_ms : 0;
    g_open_offline = offline ? 1 : 0;
    g_is_offline_play = offline ? 1 : 0;
    g_triple_state = 0;
    g_rel_like = 0;
    g_rel_coin = 0;
    g_rel_fav = 0;
    g_rel_toview = (preserve_queue && g_queue_kind == 1) ? 1 : 0;
    int init_toview = g_rel_toview;
    g_interact_dirty = 1;
    g_cache_state = offline ? 2 : cached;
    snprintf(g_pl_title, sizeof g_pl_title, "%s", title ? title : bvid);
    snprintf(g_pl_up, sizeof g_pl_up, "%s", up ? up : "UP主");
    snprintf(g_pl_status, sizeof g_pl_status, offline ? "正在加载离线缓存..." : "正在解析播放地址...");
    g_pl_dur_ms = dur_ms > 0 ? dur_ms : 0;
    g_player_dirty = 1;
    g_comments_cnt = 0;
    g_comments_dirty = 0;
    g_comments_loaded = 0;
    g_cmt_page = 1;
    g_cmt_has_more = 1;
    g_cmt_sub_mode = 0;
    g_cmt_sub_root = 0;
    g_part_cnt = 0;
    g_part_idx = 0;
    g_parts_dirty = 1;
    g_related_cnt = 0;
    g_related_dirty = 1;
    g_fav_cnt = 0;
    g_fav_dirty = 0;
    g_dm_loaded_mask = 0;
    g_dm_last_seg = 1;
    free(g_vs_json); g_vs_json = NULL;
    free(g_vs_jpg); g_vs_jpg = NULL;
    g_vs_jpg_len = 0;
    g_vs_dirty = 0;
    pthread_mutex_unlock(&g_app_mu);

    g_last_hb_ms = 0;
    g_pl_err_shown = 0;
    g_eof_handled = 0;
    page_cinema_set_meta(title ? title : bvid);
    pg_podcast_set_meta(title ? title : bvid, up ? up : "UP主");
    ui_show(PAGE_PLAYER);
    pg_player_set_video_ready(0);
    pg_player_set_speed(k_speeds[g_speed_idx]);
    pg_player_set_danmaku(vdec_danmaku_enabled());
    pg_player_set_interact_state(0, 0, 0, init_toview);
    pg_player_set_cache_state(offline ? 2 : cached);
    pg_player_set_parts(NULL, 0, 0);
    pg_player_set_related(NULL, 0);
    pg_player_set_meta(title ? title : bvid, up ? up : "UP主",
                       offline ? "正在加载离线缓存..." : "正在加载播放流...");
    pg_player_set_progress(0, dur_ms > 0 ? dur_ms : 0);

    DmConfig dm;
    dm_get_config(&dm);
    pg_player_set_dm_settings(dm.opacity_pct, dm.max_tracks, dm.speed_pct, dm.font_delta, g_loop_mode);

    if (pthread_create(&g_play_th, NULL, play_worker_fn, (void *)(uintptr_t)gen) == 0) {
        g_play_th_active = 1;
    }
}

void app_ctrl_open_video(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s)
{
    open_video_internal(bvid, cid, title, up, dur_s > 0 ? (int64_t)dur_s * 1000LL : 0, 0, 0, 0);
}

void app_ctrl_open_video_at(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s, int64_t start_ms)
{
    open_video_internal(bvid, cid, title, up, dur_s > 0 ? (int64_t)dur_s * 1000LL : 0, start_ms, 0, 0);
}

void app_ctrl_open_offline_video(const char *bvid, int64_t cid, const char *title, const char *up, int64_t dur_ms)
{
    open_video_internal(bvid, cid, title, up, dur_ms, 0, 1, 0);
}

void app_ctrl_set_play_queue(const AppQueueItem *items, int n, int cur_idx, int kind)
{
    if (!items || n <= 0 || cur_idx < 0 || cur_idx >= n) return;
    int cap = n < APP_MAX_QUEUE ? n : APP_MAX_QUEUE;
    pthread_mutex_lock(&g_app_mu);
    memcpy(g_queue, items, (size_t)cap * sizeof(AppQueueItem));
    g_queue_cnt = cap;
    g_queue_idx = cur_idx;
    g_queue_kind = kind;
    pthread_mutex_unlock(&g_app_mu);

    const AppQueueItem *it = &items[cur_idx];
    open_video_internal(it->bvid, it->cid, it->title, it->up,
                        it->dur_s > 0 ? (int64_t)it->dur_s * 1000LL : 0,
                        it->start_ms, it->offline, 1);
}

void app_ctrl_cycle_speed(void)
{
    g_speed_idx = (g_speed_idx + 1) % 5;
    float sp = k_speeds[g_speed_idx];
    pl_set_speed(sp);
    pg_player_set_speed(sp);
    page_cinema_set_speed(sp);
    app_log("[APP] SPEED %.2fx", sp);
}

void app_ctrl_set_temp_speed(float sp)
{
    if (sp < 0.25f) return;
    pl_set_speed(sp);
    pg_player_set_speed(sp);
    page_cinema_set_speed(sp);
}

float app_ctrl_speed(void)
{
    return k_speeds[g_speed_idx];
}

void app_ctrl_toggle_danmaku(void)
{
    int on = vdec_danmaku_enabled() ? 0 : 1;
    vdec_set_danmaku_enabled(on);
    pg_player_set_danmaku(on);
    page_cinema_set_danmaku(on);
    app_log("[APP] DANMAKU on=%d", on);
}

int app_ctrl_danmaku_on(void)
{
    return vdec_danmaku_enabled();
}

void app_ctrl_enter_podcast(void)
{
    PlayConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    bs_play_last_config(&cfg);
    pg_podcast_set_meta(g_pl_title, g_pl_up);
    pg_podcast_enter_cfg(&cfg);
}

typedef struct {
    int kind; /* 0=like 1=coin 2=toview 3=triple */
    int64_t aid;
    char bvid[32];
    int val;
    uint32_t gen;
} InteractJob;

static void *interact_worker_fn(void *arg)
{
    InteractJob *j = (InteractJob *)arg;
    int kind = j->kind, val = j->val;
    int64_t aid = j->aid;
    uint32_t gen = j->gen;
    char bv[32];
    snprintf(bv, sizeof bv, "%s", j->bvid);
    free(j);

    int rc = -1;
    if (kind == 0) rc = bs_like_video(aid, val);
    else if (kind == 1) rc = bs_coin_video(aid, 1, 0);
    else if (kind == 2) rc = val ? bs_toview_add(aid, bv) : bs_toview_del(aid);
    else if (kind == 3) rc = bs_triple(aid);

    app_log("[APP] INTERACT kind=%d aid=%lld val=%d rc=%d", kind, (long long)aid, val, rc);
    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        if (rc == 0) {
            if (kind == 0) {
                g_rel_like = val ? 1 : 0;
                snprintf(g_pl_status, sizeof g_pl_status, val ? "点赞成功!" : "已取消点赞");
            } else if (kind == 1) {
                g_rel_coin = (g_rel_coin < 2) ? (g_rel_coin + 1) : 2;
                snprintf(g_pl_status, sizeof g_pl_status, "投币成功!");
            } else if (kind == 2) {
                g_rel_toview = val ? 1 : 0;
                snprintf(g_pl_status, sizeof g_pl_status, val ? "已加入稍后再看" : "已取消稍后再看");
            } else if (kind == 3) {
                g_rel_like = 1;
                if (g_rel_coin == 0) g_rel_coin = 2;
                g_rel_fav = 1;
                g_triple_state = 1;
                snprintf(g_pl_status, sizeof g_pl_status, "一键三连成功!");
            }
            if (kind != 3) {
                g_triple_state = (g_rel_like && g_rel_coin > 0 && g_rel_fav) ? 1 : 0;
            }
            g_interact_dirty = 1;
        } else if (rc == -101) {
            snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        } else {
            snprintf(g_pl_status, sizeof g_pl_status, "操作失败(%d)", rc);
        }
        g_player_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    return NULL;
}

static void launch_interact(int kind, int val)
{
    if (!bs_auth_is_login()) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    pthread_mutex_lock(&g_app_mu);
    int64_t aid = g_open_aid;
    uint32_t gen = g_play_gen;
    char bv[32];
    snprintf(bv, sizeof bv, "%s", g_open_bvid);
    pthread_mutex_unlock(&g_app_mu);
    if (aid <= 0 && !bv[0]) return;

    if (g_tri_th_active) {
        pthread_join(g_tri_th, NULL);
        g_tri_th_active = 0;
    }
    InteractJob *j = (InteractJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->kind = kind;
    j->aid = aid;
    j->val = val;
    j->gen = gen;
    snprintf(j->bvid, sizeof j->bvid, "%s", bv);
    if (pthread_create(&g_tri_th, NULL, interact_worker_fn, j) == 0) {
        g_tri_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_toggle_like(void)
{
    int next = g_rel_like ? 0 : 1;
    launch_interact(0, next);
}

void app_ctrl_coin(void)
{
    launch_interact(1, 1);
}

void app_ctrl_toview_add(void)
{
    int next = g_rel_toview ? 0 : 1;
    launch_interact(2, next);
}

void app_ctrl_triple(void)
{
    launch_interact(3, 1);
}

typedef struct {
    int mode; /* 0=load folders, 1=toggle folder */
    int64_t uid;
    int64_t aid;
    int64_t media_id;
    int add;
    uint32_t gen;
} FavJob;

static void *fav_worker_fn(void *arg)
{
    FavJob *j = (FavJob *)arg;
    int mode = j->mode;
    int64_t uid = j->uid, aid = j->aid, mid = j->media_id;
    int add = j->add;
    uint32_t gen = j->gen;
    free(j);

    if (mode == 1) {
        int rc = bs_fav_deal(aid, add ? mid : 0, add ? 0 : mid);
        app_log("[APP] FAV_DEAL aid=%lld mid=%lld add=%d rc=%d",
                (long long)aid, (long long)mid, add, rc);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            snprintf(g_pl_status, sizeof g_pl_status,
                     rc == 0 ? (add ? "已移入收藏夹" : "已从收藏夹移出") : "收藏操作失败(%d)", rc);
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }

    BsFavFolder flds[24];
    int n = bs_fav_folders_all(uid, aid, flds, 24);
    if (n >= 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        int any_fav = 0;
        for (int i = 0; i < n; ++i) {
            if (flds[i].fav_state) { any_fav = 1; break; }
        }
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (n > 0) memcpy(g_fav_folders, flds, (size_t)n * sizeof(BsFavFolder));
            g_fav_cnt = n;
            g_fav_dirty = 1;
            g_rel_fav = any_fav;
            g_triple_state = (g_rel_like && g_rel_coin > 0 && g_rel_fav) ? 1 : 0;
            g_interact_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    return NULL;
}

static void launch_fav_job(int mode, int64_t media_id, int add)
{
    if (!bs_auth_is_login()) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    const char *uid_s = bs_auth_uid();
    int64_t uid = uid_s ? strtoll(uid_s, NULL, 10) : 0;
    pthread_mutex_lock(&g_app_mu);
    int64_t aid = g_open_aid;
    uint32_t gen = g_play_gen;
    pthread_mutex_unlock(&g_app_mu);
    if (uid <= 0 || aid <= 0) return;

    if (g_fav_th_active) {
        pthread_join(g_fav_th, NULL);
        g_fav_th_active = 0;
    }
    FavJob *j = (FavJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->mode = mode;
    j->uid = uid;
    j->aid = aid;
    j->media_id = media_id;
    j->add = add;
    j->gen = gen;
    if (pthread_create(&g_fav_th, NULL, fav_worker_fn, j) == 0) {
        g_fav_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_load_fav_folders(void)
{
    pg_player_open_fav_picker();
    launch_fav_job(0, 0, 0);
}

void app_ctrl_fav_toggle(int64_t media_id, int add)
{
    launch_fav_job(1, media_id, add);
}

void app_ctrl_select_part(int idx)
{
    PlayerListEntry p;
    char title[192], up[64];
    int pq_kind = 0, pq_idx = 0;
    pthread_mutex_lock(&g_app_mu);
    if (idx < 0 || idx >= g_part_cnt) {
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    p = g_parts[idx];
    snprintf(title, sizeof title, "%s - %s", p.sub[0] ? p.sub : p.title, g_pl_title);
    snprintf(up, sizeof up, "%s", g_pl_up);
    pq_kind = g_queue_kind;
    pq_idx = g_queue_idx;
    pthread_mutex_unlock(&g_app_mu);
    (void)pq_idx;
    open_video_internal(p.bvid, p.cid, p.title[0] ? p.title : title, up,
                        p.dur_s > 0 ? (int64_t)p.dur_s * 1000LL : 0, 0, 0, pq_kind != 0);
}

void app_ctrl_open_related(int idx)
{
    PlayerListEntry it;
    pthread_mutex_lock(&g_app_mu);
    if (idx < 0 || idx >= g_related_cnt) {
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    it = g_related[idx];
    pthread_mutex_unlock(&g_app_mu);
    app_ctrl_open_video(it.bvid, it.cid, it.title, it.sub, it.dur_s);
}

typedef struct {
    int mode; /* 0=root replace, 1=root append, 2=sub */
    int64_t aid;
    int64_t root_rpid;
    int page;
    int sort_hot;
    uint32_t gen;
} CmtJob;

static void *cmt_worker_fn(void *arg)
{
    CmtJob *j = (CmtJob *)arg;
    int mode = j->mode, page = j->page, sort_hot = j->sort_hot;
    int64_t aid = j->aid, root = j->root_rpid;
    uint32_t gen = j->gen;
    free(j);

    char *js = NULL;
    int rc = (mode == 2) ? bs_comment_sub(aid, root, page, 12, &js)
                         : bs_comment_page(aid, page, 12, sort_hot, &js);
    PlayerComment parsed[16];
    int n = 0;
    if (rc == 0 && js) {
        n = parse_comments_json(js, parsed, 16);
    }
    if (js) bs_http_free(js);

    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        if (mode == 1) {
            for (int i = 0; i < n && g_comments_cnt < APP_MAX_CMT; ++i) {
                g_comments[g_comments_cnt++] = parsed[i];
            }
            g_cmt_page = page;
            g_cmt_has_more = (n >= 12 && g_comments_cnt < APP_MAX_CMT) ? 1 : 0;
        } else {
            int copy_n = n < APP_MAX_CMT ? n : APP_MAX_CMT;
            if (copy_n > 0) memcpy(g_comments, parsed, (size_t)copy_n * sizeof(PlayerComment));
            g_comments_cnt = copy_n;
            g_cmt_page = page;
            g_cmt_has_more = (n >= 12) ? 1 : 0;
            g_cmt_sub_mode = (mode == 2) ? 1 : 0;
            g_cmt_sub_root = (mode == 2) ? root : 0;
            g_cmt_sub_total = n;
        }
        g_comments_dirty = 1;
        g_comments_loaded = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    return NULL;
}

static void launch_cmt_job(int mode, int page, int sort_hot, int64_t root_rpid)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t aid = g_open_aid;
    uint32_t gen = g_play_gen;
    pthread_mutex_unlock(&g_app_mu);
    if (aid <= 0) return;

    if (g_cmt_th_active) {
        pthread_join(g_cmt_th, NULL);
        g_cmt_th_active = 0;
    }
    CmtJob *j = (CmtJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->mode = mode;
    j->aid = aid;
    j->root_rpid = root_rpid;
    j->page = page;
    j->sort_hot = sort_hot;
    j->gen = gen;
    if (pthread_create(&g_cmt_th, NULL, cmt_worker_fn, j) == 0) {
        g_cmt_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_comments_set_sort(int sort_hot)
{
    pthread_mutex_lock(&g_app_mu);
    g_cmt_sort_hot = sort_hot ? 1 : 0;
    g_cmt_sub_mode = 0;
    pthread_mutex_unlock(&g_app_mu);
    launch_cmt_job(0, 1, g_cmt_sort_hot, 0);
}

void app_ctrl_comments_load_more(void)
{
    pthread_mutex_lock(&g_app_mu);
    int next_p = g_cmt_page + 1;
    int sub = g_cmt_sub_mode;
    int64_t root = g_cmt_sub_root;
    int sort = g_cmt_sort_hot;
    pthread_mutex_unlock(&g_app_mu);
    launch_cmt_job(sub ? 2 : 1, next_p, sort, root);
}

void app_ctrl_comments_open_sub(int64_t rpid)
{
    if (rpid <= 0) return;
    launch_cmt_job(2, 1, 1, rpid);
}

void app_ctrl_comments_back_root(void)
{
    launch_cmt_job(0, 1, g_cmt_sort_hot, 0);
}

static void apply_and_save_dm(const DmConfig *c)
{
    dm_set_config(c);
    dm_save_config(APP_DM_CFG_PATH);
    DmConfig cur;
    dm_get_config(&cur);
    pthread_mutex_lock(&g_app_mu);
    g_dm_settings_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
    if (ui_current() == PAGE_PLAYER) {
        pg_player_set_dm_settings(cur.opacity_pct, cur.max_tracks, cur.speed_pct, cur.font_delta, g_loop_mode);
    }
}

void app_ctrl_cycle_dm_opacity(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.opacity_pct <= 45) c.opacity_pct = 60;
    else if (c.opacity_pct <= 70) c.opacity_pct = 85;
    else if (c.opacity_pct <= 90) c.opacity_pct = 100;
    else c.opacity_pct = 40;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_dm_tracks(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.max_tracks <= 2) c.max_tracks = 4;
    else if (c.max_tracks <= 4) c.max_tracks = 6;
    else if (c.max_tracks <= 6) c.max_tracks = 8;
    else c.max_tracks = 2;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_dm_speed(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.speed_pct < 90) c.speed_pct = 100;
    else if (c.speed_pct < 115) c.speed_pct = 125;
    else c.speed_pct = 75;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_dm_font(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.font_delta < 0) c.font_delta = 0;
    else if (c.font_delta == 0) c.font_delta = 2;
    else c.font_delta = -2;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_loop_mode(void)
{
    g_loop_mode = (g_loop_mode + 1) % 3;
    DmConfig c;
    dm_get_config(&c);
    if (ui_current() == PAGE_PLAYER) {
        pg_player_set_dm_settings(c.opacity_pct, c.max_tracks, c.speed_pct, c.font_delta, g_loop_mode);
    }
}

typedef struct {
    char bvid[32];
    int64_t cid;
    char title[192];
    char up[64];
    PlayConfig cfg;
} CacheJob;

static void *cache_worker_fn(void *arg)
{
    CacheJob *job = (CacheJob *)arg;
    int rc = cp_cache_stream_meta(job->bvid, job->cid, job->title, job->up,
                                  &job->cfg, 64LL * 1024LL * 1024LL);
    app_log("[APP] CACHE bvid=%s cid=%lld rc=%d", job->bvid, (long long)job->cid, rc);
    pthread_mutex_lock(&g_app_mu);
    if (strcmp(g_open_bvid, job->bvid) == 0 && g_open_cid == job->cid) {
        if (rc == 0) {
            g_cache_state = 2;
            snprintf(g_pl_status, sizeof g_pl_status, "已缓存，可断网离线播放");
        } else {
            g_cache_state = 0;
            snprintf(g_pl_status, sizeof g_pl_status, "缓存失败，请检查网络");
        }
        g_player_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    free(job);
    return NULL;
}

void app_ctrl_cache_current(void)
{
    pthread_mutex_lock(&g_app_mu);
    int cur_st = g_cache_state;
    if (cur_st == 1) {
        snprintf(g_pl_status, sizeof g_pl_status, "正在缓存360P离线视频...");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    if (cur_st == 2) {
        snprintf(g_pl_status, sizeof g_pl_status, "本视频已缓存，可在我的-离线缓存查看");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    char bv[32], title[192], up[64];
    int64_t cid = g_open_cid;
    snprintf(bv, sizeof bv, "%s", g_open_bvid);
    snprintf(title, sizeof title, "%s", g_pl_title);
    snprintf(up, sizeof up, "%s", g_pl_up);
    pthread_mutex_unlock(&g_app_mu);

    PlayConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    if (!bv[0] || cid <= 0 || bs_play_last_config(&cfg) != 0) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请等待视频流就绪后再缓存");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }

    if (g_cache_th_active) {
        pthread_join(g_cache_th, NULL);
        g_cache_th_active = 0;
    }
    CacheJob *job = (CacheJob *)calloc(1, sizeof(CacheJob));
    if (!job) return;
    snprintf(job->bvid, sizeof job->bvid, "%s", bv);
    job->cid = cid;
    snprintf(job->title, sizeof job->title, "%s", title);
    snprintf(job->up, sizeof job->up, "%s", up);
    job->cfg = cfg;

    pthread_mutex_lock(&g_app_mu);
    g_cache_state = 1;
    snprintf(g_pl_status, sizeof g_pl_status, "正在缓存360P离线视频...");
    g_player_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);

    cp_abort_downloads(0);
    if (pthread_create(&g_cache_th, NULL, cache_worker_fn, job) == 0) {
        g_cache_th_active = 1;
    } else {
        free(job);
    }
}

int app_ctrl_clear_all_cache(void)
{
    cp_abort_downloads(1);
    if (g_cache_th_active) {
        pthread_join(g_cache_th, NULL);
        g_cache_th_active = 0;
    }
    if (g_is_offline_play && pl_is_running()) {
        pl_stop();
    }
    int rc = cs_clear_all();
    cp_abort_downloads(0);
    pthread_mutex_lock(&g_app_mu);
    g_cache_state = 0;
    pthread_mutex_unlock(&g_app_mu);
    app_log("[APP] CACHE_CLEAR_ALL rc=%d", rc);
    return rc;
}

int64_t app_ctrl_cycle_cache_quota(void)
{
    int64_t cur = cs_get_quota_bytes();
    int64_t mb = cur / (1024LL * 1024LL);
    int64_t next_mb = 500;
    if (mb < 350) next_mb = 500;
    else if (mb < 800) next_mb = 1024;
    else if (mb < 1500) next_mb = 2048;
    else next_mb = 200;
    int64_t next = next_mb * 1024LL * 1024LL;
    cs_set_quota_bytes(next);
    app_log("[APP] CACHE_QUOTA mb=%lld", (long long)next_mb);
    return next;
}

typedef struct {
    char bvid[32];
    int64_t cid;
    int64_t pos_ms;
} HbJob;

static void *hb_worker_fn(void *arg)
{
    HbJob *hb = (HbJob *)arg;
    int rc = bs_heartbeat(hb->bvid, hb->cid, hb->pos_ms);
    app_log("[APP] HEARTBEAT bvid=%s pos=%lld rc=%d", hb->bvid, (long long)hb->pos_ms, rc);
    free(hb);
    __atomic_store_n(&g_hb_running, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void launch_heartbeat(int64_t pos_ms)
{
    if (!bs_auth_is_login() || g_is_offline_play) return;
    if (__atomic_load_n(&g_hb_running, __ATOMIC_ACQUIRE)) return;

    pthread_mutex_lock(&g_app_mu);
    char bv[32];
    int64_t cid = g_open_cid;
    snprintf(bv, sizeof bv, "%s", g_open_bvid);
    pthread_mutex_unlock(&g_app_mu);
    if (!bv[0] || cid <= 0) return;

    if (g_hb_th_active) {
        pthread_join(g_hb_th, NULL);
        g_hb_th_active = 0;
    }
    HbJob *hb = (HbJob *)calloc(1, sizeof(HbJob));
    if (!hb) return;
    snprintf(hb->bvid, sizeof hb->bvid, "%s", bv);
    hb->cid = cid;
    hb->pos_ms = pos_ms > 0 ? pos_ms : 0;
    __atomic_store_n(&g_hb_running, 1, __ATOMIC_RELEASE);
    if (pthread_create(&g_hb_th, NULL, hb_worker_fn, hb) == 0) {
        g_hb_th_active = 1;
    } else {
        __atomic_store_n(&g_hb_running, 0, __ATOMIC_RELEASE);
        free(hb);
    }
}

void app_ctrl_on_stop_video(void)
{
    if (pl_is_running()) {
        int64_t pos = pl_master_pts_ms();
        save_local_progress_now(g_open_bvid, g_open_cid, pos, g_pl_dur_ms);
        launch_heartbeat(pos);
    }
}

int app_ctrl_is_cached(void)
{
    return g_cache_state;
}

int app_ctrl_is_tripled(void)
{
    return g_triple_state;
}

void app_ctrl_start(void)
{
    static const HomeFeedSource k_live_src = { app_feed_cb, NULL };
    dm_load_config(APP_DM_CFG_PATH);
    load_local_progress();
    page_home_bind(&k_live_src);
    ui_show(PAGE_HOME);
    ui_tick();
    app_ctrl_load_tab(0);
}

void app_ctrl_stop(void)
{
    stop_cover_worker();
    cp_abort_downloads(1);
    pl_stop();
    __atomic_add_fetch(&g_play_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_play_th_active) {
        pthread_join(g_play_th, NULL);
        g_play_th_active = 0;
    }
    if (g_dm_th_active) {
        pthread_join(g_dm_th, NULL);
        g_dm_th_active = 0;
    }
    if (g_cmt_th_active) {
        pthread_join(g_cmt_th, NULL);
        g_cmt_th_active = 0;
    }
    if (g_fav_th_active) {
        pthread_join(g_fav_th, NULL);
        g_fav_th_active = 0;
    }
    if (g_feed_th_active) {
        pthread_join(g_feed_th, NULL);
        g_feed_th_active = 0;
    }
    if (g_search_th_active) {
        pthread_join(g_search_th, NULL);
        g_search_th_active = 0;
    }
    if (g_tri_th_active) {
        pthread_join(g_tri_th, NULL);
        g_tri_th_active = 0;
    }
    if (g_cache_th_active) {
        pthread_join(g_cache_th, NULL);
        g_cache_th_active = 0;
    }
    if (g_hb_th_active) {
        pthread_join(g_hb_th, NULL);
        g_hb_th_active = 0;
    }
    pthread_mutex_lock(&g_app_mu);
    free(g_vs_json); g_vs_json = NULL;
    free(g_vs_jpg); g_vs_jpg = NULL;
    g_vs_jpg_len = 0;
    g_vs_dirty = 0;
    pthread_mutex_unlock(&g_app_mu);
    page_home_bind(NULL);
}

void app_ctrl_tick(void)
{
    int f_dirty = 0, s_dirty = 0, p_dirty = 0, c_dirty = 0, v_dirty = 0, c_loaded = 0;
    int parts_dirty = 0, rel_dirty = 0, fav_dirty = 0, inter_dirty = 0, dm_st_dirty = 0;
    int s_cnt = 0, c_cnt = 0, p_cnt = 0, p_idx = 0, r_cnt = 0, f_cnt = 0;
    int lk_st = 0, coin_st = 0, fav_st = 0, tv_st = 0, cache_st = 0;
    int cmt_sort = 1, cmt_more = 0, cmt_sub = 0, cmt_sub_tot = 0;
    char t[192], u[64], st[96];
    int64_t dur_ms = 0;
    PlayerComment c_copy[APP_MAX_CMT];
    PlayerListEntry p_copy[BS_MAX_PARTS];
    PlayerListEntry r_copy[APP_MAX_ITEMS];
    BsFavFolder f_copy[24];
    char *vs_js = NULL;
    uint8_t *vs_jpg = NULL;
    size_t vs_jpg_len = 0;

    pthread_mutex_lock(&g_app_mu);
    if (g_feed_dirty) {
        f_dirty = 1;
        g_feed_dirty = 0;
    }
    if (g_search_dirty) {
        s_dirty = 1;
        s_cnt = g_search_cnt;
        g_search_dirty = 0;
    }
    snprintf(t, sizeof t, "%s", g_pl_title);
    snprintf(u, sizeof u, "%s", g_pl_up);
    snprintf(st, sizeof st, "%s", g_pl_status);
    dur_ms = g_pl_dur_ms;
    lk_st = g_rel_like;
    coin_st = g_rel_coin;
    fav_st = g_rel_fav;
    tv_st = g_rel_toview;
    cache_st = g_cache_state;
    if (g_player_dirty) {
        p_dirty = 1;
        g_player_dirty = 0;
    }
    if (g_interact_dirty) {
        inter_dirty = 1;
        g_interact_dirty = 0;
    }
    if (g_dm_settings_dirty) {
        dm_st_dirty = 1;
        g_dm_settings_dirty = 0;
    }
    c_loaded = g_comments_loaded;
    c_cnt = g_comments_cnt;
    cmt_sort = g_cmt_sort_hot;
    cmt_more = g_cmt_has_more;
    cmt_sub = g_cmt_sub_mode;
    cmt_sub_tot = g_cmt_sub_total;
    if (c_cnt > 0) memcpy(c_copy, g_comments, (size_t)c_cnt * sizeof(PlayerComment));
    if (g_comments_dirty) {
        c_dirty = 1;
        g_comments_dirty = 0;
    }
    p_cnt = g_part_cnt;
    p_idx = g_part_idx;
    if (p_cnt > 0) memcpy(p_copy, g_parts, (size_t)p_cnt * sizeof(PlayerListEntry));
    if (g_parts_dirty) {
        parts_dirty = 1;
        g_parts_dirty = 0;
    }
    r_cnt = g_related_cnt;
    if (r_cnt > 0) memcpy(r_copy, g_related, (size_t)r_cnt * sizeof(PlayerListEntry));
    if (g_related_dirty) {
        rel_dirty = 1;
        g_related_dirty = 0;
    }
    f_cnt = g_fav_cnt;
    if (f_cnt > 0) memcpy(f_copy, g_fav_folders, (size_t)f_cnt * sizeof(BsFavFolder));
    if (g_fav_dirty) {
        fav_dirty = 1;
        g_fav_dirty = 0;
    }
    if (g_vs_dirty) {
        v_dirty = 1;
        vs_js = g_vs_json;
        vs_jpg = g_vs_jpg;
        vs_jpg_len = g_vs_jpg_len;
        g_vs_json = NULL;
        g_vs_jpg = NULL;
        g_vs_jpg_len = 0;
        g_vs_dirty = 0;
    }
    pthread_mutex_unlock(&g_app_mu);

    if (v_dirty) {
        if (vs_js) {
            sp_load_index(vs_js);
            if (vs_jpg && vs_jpg_len > 0) {
                sp_set_sheet_jpeg(0, vs_jpg, vs_jpg_len);
            }
        }
        free(vs_js);
        free(vs_jpg);
    }

    static int s_prev_page = -1;
    int cur_page = ui_current();
    if (cur_page == PAGE_HOME && s_prev_page != PAGE_HOME) {
        pthread_mutex_lock(&g_app_mu);
        for (int i = 0; i < APP_MAX_ITEMS; ++i) {
            if (g_cov_slots[i].ready && g_cov_slots[i].bgra) {
                g_cov_slots[i].delivered = 0;
            }
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    if (cur_page == PAGE_PLAYER && s_prev_page != PAGE_PLAYER && t[0]) {
        pg_player_set_meta(t, u, st);
        pg_player_set_speed(app_ctrl_speed());
        pg_player_set_danmaku(app_ctrl_danmaku_on());
        pg_player_set_interact_state(lk_st, coin_st, fav_st, tv_st);
        pg_player_set_cache_state(cache_st);
        pg_player_set_video_ready(vdec_decoded_count() > 0);
        pg_player_set_progress(pl_is_running() ? pl_master_pts_ms() : 0, dur_ms > 0 ? dur_ms : 180000LL);
        pg_player_set_parts(p_copy, p_cnt, p_idx);
        pg_player_set_related(r_copy, r_cnt);
        DmConfig dmc;
        dm_get_config(&dmc);
        pg_player_set_dm_settings(dmc.opacity_pct, dmc.max_tracks, dmc.speed_pct, dmc.font_delta, g_loop_mode);
        if (c_loaded) pg_player_set_comments_ex(c_copy, c_cnt, cmt_sort, cmt_more, cmt_sub, cmt_sub_tot);
    }
    if (cur_page == PAGE_CINEMA && s_prev_page != PAGE_CINEMA && t[0]) {
        page_cinema_set_meta(t);
        page_cinema_set_speed(app_ctrl_speed());
        page_cinema_set_danmaku(app_ctrl_danmaku_on());
        page_cinema_set_progress(pl_is_running() ? pl_master_pts_ms() : 0, dur_ms > 0 ? dur_ms : 180000LL);
    }
    s_prev_page = cur_page;

    if (f_dirty && cur_page == PAGE_HOME) {
        page_home_set_tab(g_feed_tab);
        start_cover_worker();
    }

    if (cur_page == PAGE_HOME) {
        uint32_t cur_gen = __atomic_load_n(&g_cov_gen, __ATOMIC_ACQUIRE);
        for (int i = 0; i < APP_MAX_ITEMS; ++i) {
            uint8_t *px_copy = NULL;
            int w = 0, h = 0;
            uint32_t acc = 0;
            pthread_mutex_lock(&g_app_mu);
            if (g_cov_slots[i].ready && !g_cov_slots[i].delivered &&
                g_cov_slots[i].gen == cur_gen && g_cov_slots[i].bgra) {
                size_t sz = (size_t)g_cov_slots[i].w * (size_t)g_cov_slots[i].h * 4u;
                px_copy = (uint8_t *)malloc(sz);
                if (px_copy) {
                    memcpy(px_copy, g_cov_slots[i].bgra, sz);
                    w = g_cov_slots[i].w;
                    h = g_cov_slots[i].h;
                    acc = g_cov_slots[i].accent;
                    g_cov_slots[i].delivered = 1;
                }
            }
            pthread_mutex_unlock(&g_app_mu);
            if (px_copy) {
                page_home_apply_cover(i, px_copy, w, h, acc);
                free(px_copy);
            }
        }
    }

    if (s_dirty && cur_page == PAGE_SEARCH) {
        HomeItem items[APP_MAX_ITEMS];
        pthread_mutex_lock(&g_app_mu);
        for (int i = 0; i < s_cnt; ++i) {
            items[i].id = g_search_items[i].cid;
            items[i].bvid = g_search_items[i].bvid;
            items[i].title = g_search_items[i].title;
            items[i].cover = g_search_items[i].cover;
            items[i].up = g_search_items[i].up;
            items[i].dur_s = g_search_items[i].dur_s;
            items[i].tab = 0;
        }
        pthread_mutex_unlock(&g_app_mu);
        pg_search_set_video_results(items, s_cnt);
    }
    if (p_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_meta(t, u, st);
        pg_player_set_cache_state(cache_st);
    }
    if (inter_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_interact_state(lk_st, coin_st, fav_st, tv_st);
    }
    if (parts_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_parts(p_copy, p_cnt, p_idx);
    }
    if (rel_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_related(r_copy, r_cnt);
    }
    if (fav_dirty && cur_page == PAGE_PLAYER) {
        const char *titles[24];
        int64_t ids[24];
        int cnts[24], sts[24];
        for (int i = 0; i < f_cnt; ++i) {
            titles[i] = f_copy[i].title;
            ids[i] = f_copy[i].id;
            cnts[i] = f_copy[i].media_count;
            sts[i] = f_copy[i].fav_state;
        }
        pg_player_set_fav_folders(titles, ids, cnts, sts, f_cnt);
    }
    if (dm_st_dirty && cur_page == PAGE_PLAYER) {
        DmConfig dmc;
        dm_get_config(&dmc);
        pg_player_set_dm_settings(dmc.opacity_pct, dmc.max_tracks, dmc.speed_pct, dmc.font_delta, g_loop_mode);
    }
    if (c_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_comments_ex(c_copy, c_cnt, cmt_sort, cmt_more, cmt_sub, cmt_sub_tot);
    }
    if (cur_page == PAGE_LOGIN) {
        page_login_tick();
    }
    if ((cur_page == PAGE_PLAYER || cur_page == PAGE_CINEMA || cur_page == PAGE_PODCAST) &&
        pl_is_running()) {
        if (pl_has_error() && !g_pl_err_shown) {
            g_pl_err_shown = 1;
            pthread_mutex_lock(&g_app_mu);
            snprintf(g_pl_status, sizeof g_pl_status, "视频流连接失败，请重试");
            pthread_mutex_unlock(&g_app_mu);
            if (cur_page == PAGE_PLAYER) {
                pg_player_set_meta(t, u, "视频流连接失败，请重试");
                pg_player_set_video_ready(0);
            }
        }
        if (cur_page == PAGE_PLAYER && !g_pl_err_shown && vdec_decoded_count() > 0) {
            pg_player_set_video_ready(1);
        }
        uint32_t now = lv_tick_get();
        int64_t pos = pl_master_pts_ms();
        if (now - g_last_prog_ms >= 500u) {
            g_last_prog_ms = now;
            int64_t dur = dur_ms > 0 ? dur_ms : 180000LL;
            if (cur_page == PAGE_PLAYER) {
                pg_player_set_progress(pos, dur);
            } else if (cur_page == PAGE_CINEMA) {
                page_cinema_set_progress(pos, dur);
            }

            /* 6分钟分段弹幕按进度加载与提前15秒预取 */
            if (!g_open_offline && g_open_cid > 0 && vdec_danmaku_enabled() && pos >= 0) {
                int seg_now = (int)(pos / 360000LL) + 1;
                int seg_pre = (int)((pos + 15000LL) / 360000LL) + 1;
                if (seg_now >= 1 && seg_now <= 60 && !(g_dm_loaded_mask & (1ULL << (seg_now - 1)))) {
                    int rep = (abs(seg_now - g_dm_last_seg) > 1) ? 1 : 0;
                    launch_dm_seg(seg_now, rep);
                } else if (seg_pre >= 1 && seg_pre <= 60 && seg_pre != seg_now &&
                           !(g_dm_loaded_mask & (1ULL << (seg_pre - 1)))) {
                    launch_dm_seg(seg_pre, 0);
                }
            }
        }
        if (now - g_last_hb_ms >= 15000u) {
            g_last_hb_ms = now;
            save_local_progress_now(g_open_bvid, g_open_cid, pos, dur_ms);
            launch_heartbeat(pos);
        }

        /* 播完检测：单曲循环 / 下一P -> 队列下一条 -> 相关推荐 */
        if (pl_is_eof() && !g_eof_handled) {
            g_eof_handled = 1;
            save_local_progress_now(g_open_bvid, g_open_cid, 0, dur_ms);
            if (g_loop_mode == 1) {
                g_eof_handled = 0;
                dm_clear();
                g_dm_loaded_mask = 0;
                pl_seek(0);
            } else if (g_loop_mode == 0) {
                if (!g_open_offline && p_idx + 1 < p_cnt) {
                    app_ctrl_select_part(p_idx + 1);
                } else if (g_queue_kind != 0 && g_queue_idx + 1 < g_queue_cnt) {
                    int nidx = ++g_queue_idx;
                    AppQueueItem nxt = g_queue[nidx];
                    open_video_internal(nxt.bvid, nxt.cid, nxt.title, nxt.up,
                                        nxt.dur_s > 0 ? (int64_t)nxt.dur_s * 1000LL : 0,
                                        nxt.start_ms, nxt.offline, 1);
                } else if (!g_open_offline && r_cnt > 0) {
                    app_ctrl_open_related(0);
                }
            }
        }
    }
}

#endif /* HOST_TEST */
