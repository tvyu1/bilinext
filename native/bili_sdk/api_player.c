#include "bili_sdk/api_player.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/wbi.h"
#include "common/json_lite.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/http.h"
#include "player/demux.h"
#endif

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int unescape_str_span(const char *s, const char *limit, char *out, int cap)
{
    int i = 0;
    const char *p = s;
    while (p < limit && *p != '"' && i < cap - 1) {
        if (*p == '\\' && p + 1 < limit) {
            if (p[1] == 'u' && p + 5 < limit) {
                int d0 = hex_nibble(p[2]), d1 = hex_nibble(p[3]);
                int d2 = hex_nibble(p[4]), d3 = hex_nibble(p[5]);
                if (d0 >= 0 && d1 >= 0 && d2 >= 0 && d3 >= 0) {
                    unsigned cp = (unsigned)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
                    if (cp >= 0x20 && cp <= 0x7E) {
                        out[i++] = (char)cp;
                        p += 6;
                        continue;
                    }
                }
            }
            p++;
        }
        out[i++] = *p++;
    }
    out[i] = '\0';
    return (i > 0) ? 0 : -1;
}

/* 从真实 B 站 dash 对象里提取 H.264 视频轨与音频轨，交由 pc_from_playurl_json 构造 PlayConfig */
static int extract_first_str_in(const char *start, const char *end, const char *key, char *out, int cap)
{
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(start, pat);
    if (!p || p >= end) return -1;
    p += strlen(pat);
    while (p < end && (*p == ' ' || *p == '\t' || *p == ':' || *p == '[')) p++;
    if (p >= end || *p != '"') return -1;
    p++;
    return unescape_str_span(p, end, out, cap);
}

static int url_cdn_score(const char *u)
{
    if (!u || !u[0]) return -1;
    if (strstr(u, ".mcdn.bilivideo.cn") || strstr(u, "mountaintoys.cn") ||
        strstr(u, "szbdyd.com") || strstr(u, ".pcdn.") ||
        strstr(u, ":8082/") || strstr(u, ":4483/") || strstr(u, ":4480/")) {
        return 0; /* PCDN 或非标端口容易超时/拒连 */
    }
    if (strstr(u, ".bilivideo.com/")) return 2; /* 官方自建 CDN 节点最稳 */
    return 1;
}

#define DASH_MAX_URLS 6

static int extract_all_urls_in(const char *obj, const char *obj_end,
                               char urls[DASH_MAX_URLS][PC_URL_MAX])
{
    int cnt = 0;
    if (extract_first_str_in(obj, obj_end, "baseUrl", urls[cnt], PC_URL_MAX) == 0 ||
        extract_first_str_in(obj, obj_end, "base_url", urls[cnt], PC_URL_MAX) == 0) {
        cnt++;
    }

    const char *bp = strstr(obj, "\"backupUrl\"");
    if (!bp || bp >= obj_end) bp = strstr(obj, "\"backup_url\"");
    if (bp && bp < obj_end) {
        const char *lb = strchr(bp, '[');
        const char *rb = (lb && lb < obj_end) ? strchr(lb, ']') : NULL;
        if (lb && rb && rb <= obj_end) {
            const char *cur = lb + 1;
            while (cur < rb && cnt < DASH_MAX_URLS) {
                const char *q1 = strchr(cur, '"');
                if (!q1 || q1 >= rb) break;
                const char *p = q1 + 1;
                if (unescape_str_span(p, rb, urls[cnt], PC_URL_MAX) == 0) {
                    cnt++;
                }
                while (p < rb && *p != '"') {
                    if (*p == '\\' && p + 1 < rb) p += 2;
                    else p++;
                }
                cur = (p < rb) ? (p + 1) : rb;
            }
        }
    }
    return cnt;
}

static int pick_best_pair(const char *obj, const char *obj_end,
                          char *primary, int cap1, char *backup, int cap2)
{
    char urls[DASH_MAX_URLS][PC_URL_MAX];
    memset(urls, 0, sizeof urls);
    int n = extract_all_urls_in(obj, obj_end, urls);
    if (n <= 0) return -1;

    int best = 0;
    int best_sc = url_cdn_score(urls[0]);
    for (int i = 1; i < n; ++i) {
        int sc = url_cdn_score(urls[i]);
        if (sc > best_sc) {
            best_sc = sc;
            best = i;
        }
    }
    snprintf(primary, (size_t)cap1, "%s", urls[best]);

    if (backup && cap2 > 0) {
        backup[0] = '\0';
        int bak = -1;
        int bak_sc = -1;
        for (int i = 0; i < n; ++i) {
            if (i == best || strcmp(urls[i], urls[best]) == 0) continue;
            int sc = url_cdn_score(urls[i]);
            if (sc > bak_sc) {
                bak_sc = sc;
                bak = i;
            }
        }
        if (bak >= 0) snprintf(backup, (size_t)cap2, "%s", urls[bak]);
    }
    return 0;
}

static const char *find_obj_end(const char *obj, const char *limit)
{
    if (!obj || obj >= limit || *obj != '{') return NULL;
    int depth = 0, in_str = 0;
    for (const char *p = obj; p < limit; ++p) {
        if (in_str) {
            if (*p == '\\' && p + 1 < limit) {
                ++p;
                continue;
            }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') {
            in_str = 1;
        } else if (*p == '{') {
            depth++;
        } else if (*p == '}') {
            if (--depth == 0) return p;
        }
    }
    return NULL;
}

static int parse_dash_to_norm(const char *json, int prefer_qn, char *norm, size_t cap)
{
    const char *dash = strstr(json, "\"dash\"");
    if (!dash) return -1;

    int tl = 0;
    json_lite_get_int(json, "timelength", &tl);

    char v_url[PC_URL_MAX] = { 0 }, v_bak[PC_URL_MAX] = { 0 };
    char a_url[PC_URL_MAX] = { 0 }, a_bak[PC_URL_MAX] = { 0 };

    const char *vsec = strstr(dash, "\"video\"");
    const char *asec = strstr(dash, "\"audio\"");

    if (vsec) {
        const char *vlimit = (asec && asec > vsec) ? asec : (json + strlen(json));
        const char *cur = strchr(vsec, '[');
        int want_id = (prefer_qn >= 480) ? 32 : 16;
        int got_best = 0;
        while (cur && cur < vlimit) {
            const char *obj = strchr(cur, '{');
            if (!obj || obj >= vlimit) break;
            const char *obj_end = find_obj_end(obj, vlimit);
            if (!obj_end) break;

            char codecs[64] = { 0 };
            int id = 0;
            json_lite_get_int(obj, "id", &id);
            extract_first_str_in(obj, obj_end, "codecs", codecs, sizeof codecs);
            int is_avc = (strncmp(codecs, "avc", 3) == 0);

            if (!v_url[0] || (is_avc && !got_best) || (is_avc && id == want_id)) {
                if (pick_best_pair(obj, obj_end, v_url, sizeof v_url, v_bak, sizeof v_bak) == 0) {
                    if (is_avc) got_best = 1;
                    if (is_avc && id == want_id) break;
                }
            }
            cur = obj_end + 1;
        }
    }

    if (asec) {
        const char *alimit = json + strlen(json);
        const char *obj = strchr(asec, '{');
        const char *obj_end = find_obj_end(obj, alimit);
        if (obj && obj_end) {
            pick_best_pair(obj, obj_end, a_url, sizeof a_url, a_bak, sizeof a_bak);
        }
    }

    if (!a_url[0]) return -1;
    int r = snprintf(norm, cap,
                     "{\"timelength\":%d,\"video_url\":\"%s\",\"video_backup\":\"%s\","
                     "\"audio_url\":\"%s\",\"audio_backup\":\"%s\"}",
                     tl, v_url, v_bak, a_url, a_bak);
    return (r > 0 && (size_t)r < cap) ? 0 : -1;
}

int bs_playurl_to_config(const char *playurl_json, int prefer_qn, PlayConfig *out, char *err, int cap)
{
    if (!playurl_json || !out) return -1;
    int code = 0;
    if (json_lite_get_int(playurl_json, "code", &code) == 0 && code != 0) {
        if (err && cap > 0) snprintf(err, (size_t)cap, "API_CODE_%d", code);
        return -2;
    }

    if (pc_from_playurl_json(playurl_json, prefer_qn, out, err, cap) == 0) {
        return 0;
    }

    char *norm = (char *)malloc(8192);
    if (!norm) return -1;
    int rc = -1;
    if (parse_dash_to_norm(playurl_json, prefer_qn, norm, 8192) == 0) {
        rc = pc_from_playurl_json(norm, prefer_qn, out, err, cap);
    }
    free(norm);
    return rc;
}

static PlayConfig g_last_play_cfg;
static int g_has_last_play_cfg = 0;

static void unescape_utf8_in_place(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '\\' && r[1] == 'u' && r[2] && r[3] && r[4] && r[5]) {
            int d0 = hex_nibble(r[2]), d1 = hex_nibble(r[3]);
            int d2 = hex_nibble(r[4]), d3 = hex_nibble(r[5]);
            if (d0 >= 0 && d1 >= 0 && d2 >= 0 && d3 >= 0) {
                unsigned cp = (unsigned)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
                if (cp < 0x80u) {
                    *w++ = (char)cp;
                } else if (cp < 0x800u) {
                    *w++ = (char)(0xC0u | (cp >> 6));
                    *w++ = (char)(0x80u | (cp & 0x3Fu));
                } else {
                    *w++ = (char)(0xE0u | (cp >> 12));
                    *w++ = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                    *w++ = (char)(0x80u | (cp & 0x3Fu));
                }
                r += 6;
                continue;
            }
        }
        if (r[0] == '\\' && r[1] == '/') {
            *w++ = '/';
            r += 2;
            continue;
        }
        *w++ = *r++;
    }
    *w = '\0';
}

static const char *find_arr_end(const char *arr)
{
    if (!arr || *arr != '[') return NULL;
    int depth = 0, in_str = 0;
    for (const char *p = arr; *p; ++p) {
        if (in_str) {
            if (*p == '\\' && p[1]) { ++p; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '[') depth++;
        else if (*p == ']') {
            if (--depth == 0) return p;
        }
    }
    return NULL;
}

int bs_parse_video_detail_json(const char *json, BsVideoDetail *out)
{
    if (!json || !out) return -1;
    memset(out, 0, sizeof *out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    json_lite_get_i64(root, "aid", &out->aid);
    json_lite_get_i64(root, "cid", &out->cid);
    json_lite_get_int(root, "duration", &out->duration_s);
    json_lite_get_str(root, "bvid", out->bvid, sizeof out->bvid);
    json_lite_get_str(root, "title", out->title, sizeof out->title);
    unescape_utf8_in_place(out->title);

    const char *own = strstr(root, "\"owner\"");
    if (own) {
        json_lite_get_str(own, "name", out->up, sizeof out->up);
        unescape_utf8_in_place(out->up);
    }

    const char *pages = strstr(root, "\"pages\"");
    const char *lb = pages ? strchr(pages, '[') : NULL;
    const char *rb = lb ? find_arr_end(lb) : NULL;
    if (lb && rb) {
        const char *cur = lb + 1;
        while (cur < rb && out->page_cnt < BS_MAX_PARTS) {
            const char *obj = strchr(cur, '{');
            if (!obj || obj >= rb) break;
            const char *end = find_obj_end(obj, rb);
            if (!end) break;

            size_t olen = (size_t)(end - obj + 1);
            char *sub = (char *)malloc(olen + 1u);
            if (!sub) break;
            memcpy(sub, obj, olen);
            sub[olen] = '\0';

            BsVideoPage *pg = &out->pages[out->page_cnt];
            memset(pg, 0, sizeof *pg);
            json_lite_get_i64(sub, "cid", &pg->cid);
            json_lite_get_int(sub, "page", &pg->page);
            json_lite_get_int(sub, "duration", &pg->duration_s);
            json_lite_get_str(sub, "part", pg->part, sizeof pg->part);
            unescape_utf8_in_place(pg->part);
            free(sub);

            if (pg->cid > 0) {
                if (!pg->part[0]) snprintf(pg->part, sizeof pg->part, "P%d", pg->page > 0 ? pg->page : (out->page_cnt + 1));
                out->page_cnt++;
            }
            cur = end + 1;
        }
    }
    if (out->cid <= 0 && out->page_cnt > 0) {
        out->cid = out->pages[0].cid;
    }
    return (out->aid > 0 || out->cid > 0) ? 0 : -1;
}

int bs_parse_playinfo_json(const char *json, int64_t dur_ms, BsPlayInfo *out)
{
    if (!json || !out) return -1;
    memset(out, 0, sizeof *out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    int64_t lpt = 0;
    if (json_lite_get_i64(root, "last_play_time", &lpt) == 0) {
        if (lpt <= 0 || (dur_ms > 5000 && lpt >= dur_ms - 5000)) {
            out->last_play_time_ms = 0;
        } else {
            out->last_play_time_ms = lpt;
        }
    }
    json_lite_get_i64(root, "last_play_cid", &out->last_play_cid);

    const char *sub = strstr(root, "\"subtitle\"");
    const char *subs = sub ? strstr(sub, "\"subtitles\"") : NULL;
    const char *lb = subs ? strchr(subs, '[') : NULL;
    const char *rb = lb ? find_arr_end(lb) : NULL;
    if (lb && rb) {
        const char *obj = strchr(lb + 1, '{');
        if (obj && obj < rb) {
            const char *end = find_obj_end(obj, rb);
            if (end && json_lite_get_str(obj, "subtitle_url", out->subtitle_url, sizeof out->subtitle_url) == 0 &&
                out->subtitle_url[0]) {
                unescape_utf8_in_place(out->subtitle_url);
                out->has_subtitle = 1;
            }
        }
    }
    return 0;
}

int bs_video_detail(const char *bvid, BsVideoDetail *out)
{
#ifdef HOST_TEST
    (void)bvid; (void)out;
    return -1;
#else
    if (!bvid || !bvid[0] || !out) return -1;
    char q[96], sq[384], url[512];
    snprintf(q, sizeof q, "bvid=%s", bvid);
    char *js = NULL;
    if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
        snprintf(url, sizeof url, BS_EP_VIEW_WBI_FMT, sq);
        if (bs_http_get_json(url, NULL, &js) != 0) js = NULL;
        else {
            int code = 0;
            if (json_lite_get_int(js, "code", &code) == 0 && (code == -352 || code == -412)) {
                bs_http_free(js); js = NULL;
                bs_wbi_refresh_keys(1);
                if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
                    snprintf(url, sizeof url, BS_EP_VIEW_WBI_FMT, sq);
                    if (bs_http_get_json(url, NULL, &js) != 0) js = NULL;
                }
            }
        }
    }
    if (!js) {
        snprintf(url, sizeof url, BS_EP_VIEW_FMT, bvid);
        if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
            if (js) bs_http_free(js);
            return -1;
        }
    }
    int rc = bs_parse_video_detail_json(js, out);
    bs_http_free(js);
    if (rc == 0 && out->page_cnt == 0) {
        snprintf(url, sizeof url, BS_EP_PAGELIST_FMT, bvid);
        char *pjs = NULL;
        if (bs_http_get_json(url, NULL, &pjs) == 0 && pjs) {
            /* 若 view 未带 pages，以 pagelist 兜底 */
            BsVideoDetail tmp;
            memset(&tmp, 0, sizeof tmp);
            const char *dp = strstr(pjs, "\"data\"");
            const char *lb = dp ? strchr(dp, '[') : NULL;
            const char *rb = lb ? find_arr_end(lb) : NULL;
            if (lb && rb) {
                const char *cur = lb + 1;
                while (cur < rb && out->page_cnt < BS_MAX_PARTS) {
                    const char *obj = strchr(cur, '{');
                    if (!obj || obj >= rb) break;
                    const char *end = find_obj_end(obj, rb);
                    if (!end) break;
                    BsVideoPage *pg = &out->pages[out->page_cnt];
                    memset(pg, 0, sizeof *pg);
                    json_lite_get_i64(obj, "cid", &pg->cid);
                    json_lite_get_int(obj, "page", &pg->page);
                    json_lite_get_int(obj, "duration", &pg->duration_s);
                    json_lite_get_str(obj, "part", pg->part, sizeof pg->part);
                    unescape_utf8_in_place(pg->part);
                    if (pg->cid > 0) out->page_cnt++;
                    cur = end + 1;
                }
            }
            bs_http_free(pjs);
        }
    }
    return rc;
#endif
}

int bs_play_info(const char *bvid, int64_t cid, int64_t dur_ms, BsPlayInfo *out)
{
#ifdef HOST_TEST
    (void)bvid; (void)cid; (void)dur_ms; (void)out;
    return -1;
#else
    if (!bvid || !bvid[0] || cid <= 0 || !out) return -1;
    char q[128], sq[512], url[640];
    snprintf(q, sizeof q, "bvid=%s&cid=%" PRId64, bvid, cid);
    if (bs_wbi_sign(q, sq, sizeof sq) != 0) return -1;
    snprintf(url, sizeof url, BS_EP_PLAYINFO_WBI_FMT, sq);
    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_playinfo_json(js, dur_ms, out);
    bs_http_free(js);
    return rc;
#endif
}

int bs_related_videos(const char *bvid, char **out_json)
{
#ifdef HOST_TEST
    (void)bvid; (void)out_json;
    return -1;
#else
    if (!bvid || !bvid[0] || !out_json) return -1;
    char url[192];
    snprintf(url, sizeof url, BS_EP_RELATED_FMT, bvid);
    return bs_http_get_json(url, NULL, out_json);
#endif
}

int bs_play_last_config(PlayConfig *out)
{
    if (!out || !g_has_last_play_cfg) return -1;
    *out = g_last_play_cfg;
    return 0;
}

int bs_play_begin(const char *bvid, int64_t cid, int prefer_qn, int64_t start_ms)
{
#ifdef HOST_TEST
    (void)bvid; (void)cid; (void)prefer_qn; (void)start_ms;
    return -1;
#else
    if (!bvid || !bvid[0] || cid <= 0) return -1;
    int qn = prefer_qn > 0 ? prefer_qn : 16;
    char q[192], sq[512], url[640];
    snprintf(q, sizeof q, "bvid=%s&cid=%" PRId64 "&qn=%d&fnval=16&fnver=0&fourk=0", bvid, cid, qn);

    char *json = NULL;
    int wbi_ok = 0;
    if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
        snprintf(url, sizeof url, BS_EP_PLAYURL_WBI_FMT, sq);
        if (bs_http_get_json(url, NULL, &json) == 0 && json) {
            int code = 0;
            if (json_lite_get_int(json, "code", &code) == 0 && (code == -352 || code == -412)) {
                bs_http_free(json);
                json = NULL;
                bs_wbi_refresh_keys(1);
                if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
                    snprintf(url, sizeof url, BS_EP_PLAYURL_WBI_FMT, sq);
                    if (bs_http_get_json(url, NULL, &json) == 0 && json) wbi_ok = 1;
                }
            } else {
                wbi_ok = 1;
            }
        }
    }
    if (!wbi_ok) {
        if (json) { bs_http_free(json); json = NULL; }
        snprintf(url, sizeof url, BS_EP_PLAYURL_FMT, bvid, (long long)cid, qn);
        if (bs_http_get_json(url, NULL, &json) != 0 || !json) {
            if (json) bs_http_free(json);
            return -1;
        }
    }

    PlayConfig cfg;
    char err[64] = { 0 };
    int rc = bs_playurl_to_config(json, qn, &cfg, err, sizeof err);
    bs_http_free(json);
    if (rc != 0) return rc;

    cfg.start_ms = start_ms > 0 ? start_ms : 0;
    if (pl_start(&cfg) != 0) return -3;
    g_last_play_cfg = cfg;
    g_has_last_play_cfg = 1;
    return 0;
#endif
}

int bs_heartbeat(const char *bvid, int64_t cid, int64_t progress_ms)
{
#ifdef HOST_TEST
    (void)bvid; (void)cid; (void)progress_ms;
    return -1;
#else
    if (!bvid || !bvid[0] || cid <= 0) return -1;
    char form[256];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "bvid=%s&cid=%" PRId64 "&played_time=%" PRId64 "&type=3&csrf=%s",
             bvid, cid, progress_ms / 1000LL, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_HEARTBEAT, NULL, form, &js);
    if (js) bs_http_free(js);
    return rc;
#endif
}
