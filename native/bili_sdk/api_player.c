#include "bili_sdk/api_player.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/wbi.h"
#include "common/json_lite.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/http.h"
#include "common/log_util.h"
#include "player/demux.h"
#endif

#include <inttypes.h>
#include <pthread.h>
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
        return 0;
    }
    if (strstr(u, ".bilivideo.com/")) return 2;
    return 1;
}

#define DASH_MAX_URLS 6

static int extract_all_urls_in(const char *obj, const char *obj_end,
                               char (*urls)[PC_URL_MAX], int include_durl_key)
{
    int cnt = 0;
    if (extract_first_str_in(obj, obj_end, "baseUrl", urls[cnt], PC_URL_MAX) == 0 ||
        extract_first_str_in(obj, obj_end, "base_url", urls[cnt], PC_URL_MAX) == 0 ||
        (include_durl_key && extract_first_str_in(obj, obj_end, "url", urls[cnt], PC_URL_MAX) == 0)) {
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

static int pick_best_pair_ex(const char *obj, const char *obj_end, int include_durl_key,
                             char *primary, int cap1, char *backup, int cap2)
{
    char (*urls)[PC_URL_MAX] = (char (*)[PC_URL_MAX])calloc(DASH_MAX_URLS, PC_URL_MAX);
    if (!urls) return -1;
    int n = extract_all_urls_in(obj, obj_end, urls, include_durl_key);
    if (n <= 0) {
        free(urls);
        return -1;
    }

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
    free(urls);
    return 0;
}

static int extract_int_in(const char *obj, const char *obj_end, const char *key, int64_t *out)
{
    if (!obj || !obj_end || !key || !out) return -1;
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p || p >= obj_end) return -1;
    p += strlen(pat);
    while (p < obj_end && (*p == ' ' || *p == '\t' || *p == ':')) p++;
    if (p >= obj_end) return -1;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (p >= obj_end || *p < '0' || *p > '9') return -1;
    int64_t v = 0;
    while (p < obj_end && *p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        p++;
    }
    *out = neg ? -v : v;
    return 0;
}

static int parse_dash_or_durl_to_config(const char *json, int prefer_qn, PlayConfig *out, char *err, int cap)
{
    int64_t tl = 0;
    json_lite_get_i64(json, "timelength", &tl);

    const char *dash = strstr(json, "\"dash\"");
    if (dash) {
        const char *dash_obj = strchr(dash, '{');
        const char *json_end = json + strlen(json);
        const char *dash_end = dash_obj ? json_find_obj_end(dash_obj, json_end) : NULL;
        if (!dash_obj || !dash_end) dash_end = json_end;

        memset(out, 0, sizeof *out);
        out->prefer_qn = prefer_qn;
        if (tl > 0) out->dur_ms = tl;

        const char *vrb = NULL;
        const char *vlb = json_find_array_bounds(dash_obj ? dash_obj : dash, "video", &vrb);
        int64_t best_v_bw = 0;
        if (vlb && vrb && vrb <= dash_end) {
            const char *cur = vlb + 1;
            int want_id = (prefer_qn >= 480) ? 32 : 16;
            int best_is_avc = 0;
            int best_id = 0;
            while (cur < vrb) {
                const char *obj = strchr(cur, '{');
                if (!obj || obj >= vrb) break;
                const char *obj_end = json_find_obj_end(obj, vrb);
                if (!obj_end) break;

                char codecs[64] = { 0 };
                int64_t id64 = 0, bw = 0;
                extract_int_in(obj, obj_end, "id", &id64);
                extract_int_in(obj, obj_end, "bandwidth", &bw);
                extract_first_str_in(obj, obj_end, "codecs", codecs, sizeof codecs);
                int id = (int)id64;
                int is_avc = (strncmp(codecs, "avc", 3) == 0);

                /* 选流策略：优先 exact want_id 的 AVC；缺省时选最接近 want_id 的最低清晰度 AVC，避免跳选 1080P */
                int take = 0;
                if (!out->video_url[0]) {
                    take = 1;
                } else if (is_avc && !best_is_avc) {
                    take = 1;
                } else if (is_avc && best_is_avc) {
                    if (id == want_id && best_id != want_id) {
                        take = 1;
                    } else if (best_id != want_id) {
                        int d_cur = id - want_id;
                        int d_best = best_id - want_id;
                        if (d_cur < 0) d_cur = -d_cur + 1000;
                        if (d_best < 0) d_best = -d_best + 1000;
                        if (d_cur < d_best) take = 1;
                    }
                }
                if (take && pick_best_pair_ex(obj, obj_end, 0,
                                              out->video_url, sizeof out->video_url,
                                              out->video_backup, sizeof out->video_backup) == 0) {
                    out->has_video = 1;
                    best_is_avc = is_avc;
                    best_id = id;
                    best_v_bw = bw;
                    if (is_avc && id == want_id) break;
                }
                cur = obj_end + 1;
            }
        }

        const char *arb = NULL;
        const char *alb = json_find_array_bounds(dash_obj ? dash_obj : dash, "audio", &arb);
        int64_t best_a_bw = 0;
        if (alb && arb && arb <= dash_end) {
            const char *cur = alb + 1;
            int got_aac = 0;
            while (cur < arb) {
                const char *obj = strchr(cur, '{');
                if (!obj || obj >= arb) break;
                const char *obj_end = json_find_obj_end(obj, arb);
                if (!obj_end) break;

                char codecs[64] = { 0 };
                int64_t bw = 0;
                extract_int_in(obj, obj_end, "bandwidth", &bw);
                extract_first_str_in(obj, obj_end, "codecs", codecs, sizeof codecs);
                int is_aac = (strncmp(codecs, "mp4a", 4) == 0);

                if (!out->audio_url[0] || (is_aac && !got_aac)) {
                    if (pick_best_pair_ex(obj, obj_end, 0,
                                          out->audio_url, sizeof out->audio_url,
                                          out->audio_backup, sizeof out->audio_backup) == 0) {
                        best_a_bw = bw;
                        if (is_aac) {
                            got_aac = 1;
                            break;
                        }
                    }
                }
                cur = obj_end + 1;
            }
        }

        /* DASH 的 video_size/audio_size 留 0 由 Range/Content-Range 获取精确字节数，
         * 避免带宽估算偏差导致 avio_http/cache_play 截断或误判 INCOMPLETE。 */
        (void)best_v_bw;
        (void)best_a_bw;

        if (out->audio_url[0]) {
            if (err && cap > 0) err[0] = '\0';
            return BS_PLAY_OK;
        }
        if (out->video_url[0]) {
            if (err && cap > 0) snprintf(err, (size_t)cap, "NO_AUDIO_STREAM");
            return BS_PLAY_ERR_NO_AUDIO;
        }
    }

    /* 兜底：durl 复用流（老视频 FLV/MP4、试看片段或回退 playurl 接口） */
    const char *drb = NULL;
    const char *dlb = json_find_array_bounds(json, "durl", &drb);
    if (dlb && drb) {
        const char *obj = strchr(dlb + 1, '{');
        const char *obj_end = (obj && obj < drb) ? json_find_obj_end(obj, drb) : NULL;
        if (obj && obj_end) {
            memset(out, 0, sizeof *out);
            out->prefer_qn = prefer_qn;
            if (pick_best_pair_ex(obj, obj_end, 1,
                                  out->audio_url, sizeof out->audio_url,
                                  out->audio_backup, sizeof out->audio_backup) == 0) {
                int64_t dsz = 0, dlen = 0;
                extract_int_in(obj, obj_end, "size", &dsz);
                extract_int_in(obj, obj_end, "length", &dlen);
                snprintf(out->video_url, sizeof out->video_url, "%s", out->audio_url);
                snprintf(out->video_backup, sizeof out->video_backup, "%s", out->audio_backup);
                out->muxed = 1;
                out->has_video = 1;
                out->dur_ms = (tl > 0) ? tl : (dlen > 0 ? dlen : 0);
                out->audio_size = dsz > 0 ? dsz : 0;
                out->video_size = 0;
                if (err && cap > 0) err[0] = '\0';
                return BS_PLAY_OK;
            }
        }
    }

    if (err && cap > 0) {
        if (strstr(json, "\"v_voucher\"")) snprintf(err, (size_t)cap, "V_VOUCHER_RISK");
        else if (strstr(json, "\"is_preview\":1") || strstr(json, "\"is_preview\":true")) snprintf(err, (size_t)cap, "PREVIEW_ONLY");
        else snprintf(err, (size_t)cap, "NO_PLAYABLE_STREAM");
    }
    return BS_PLAY_ERR_NO_STREAM;
}

int bs_playurl_to_config(const char *playurl_json, int prefer_qn, PlayConfig *out, char *err, int cap)
{
    if (!playurl_json || !out) return BS_PLAY_ERR_ARG;
    int code = 0;
    if (json_lite_get_int(playurl_json, "code", &code) == 0 && code != 0) {
        if (err && cap > 0) snprintf(err, (size_t)cap, "API_CODE_%d", code);
        return BS_PLAY_ERR_API_CODE;
    }

    if (pc_from_playurl_json(playurl_json, prefer_qn, out, err, cap) == 0) {
        return BS_PLAY_OK;
    }

    return parse_dash_or_durl_to_config(playurl_json, prefer_qn, out, err, cap);
}

void bs_play_error_text(int rc, char *buf, int cap)
{
    if (!buf || cap <= 0) return;
    switch (rc) {
    case BS_PLAY_OK:
        snprintf(buf, (size_t)cap, "播放中");
        break;
    case BS_PLAY_ERR_API_CODE:
        snprintf(buf, (size_t)cap, "需登录或受限/风控(-2)");
        break;
    case BS_PLAY_ERR_PLAYER:
        snprintf(buf, (size_t)cap, "播放器启动失败(-3)");
        break;
    case BS_PLAY_ERR_NET:
        snprintf(buf, (size_t)cap, "网络连接超时，请检查Wi-Fi");
        break;
    case BS_PLAY_ERR_HTTP_WAF:
        snprintf(buf, (size_t)cap, "触发B站风控(412)，请重试或登录");
        break;
    case BS_PLAY_ERR_HTTP_ERR:
        snprintf(buf, (size_t)cap, "服务器返回异常，请稍后重试");
        break;
    case BS_PLAY_ERR_NON_JSON:
        snprintf(buf, (size_t)cap, "网络异常(可能需Wi-Fi认证)");
        break;
    case BS_PLAY_ERR_NO_STREAM:
        snprintf(buf, (size_t)cap, "该视频需充电/会员或暂不支持");
        break;
    case BS_PLAY_ERR_NO_AUDIO:
        snprintf(buf, (size_t)cap, "无音轨视频暂不支持");
        break;
    default:
        snprintf(buf, (size_t)cap, "起播失败(%d)", rc);
        break;
    }
}

static pthread_mutex_t g_last_cfg_mu = PTHREAD_MUTEX_INITIALIZER;
static PlayConfig g_last_play_cfg;
static char g_last_play_bvid[32] = { 0 };
static int64_t g_last_play_cid = 0;
static int g_has_last_play_cfg = 0;

void bs_play_set_last_config(const char *bvid, int64_t cid, const PlayConfig *cfg)
{
    pthread_mutex_lock(&g_last_cfg_mu);
    if (!bvid || !bvid[0] || cid <= 0 || !cfg) {
        g_has_last_play_cfg = 0;
        g_last_play_bvid[0] = '\0';
        g_last_play_cid = 0;
        memset(&g_last_play_cfg, 0, sizeof g_last_play_cfg);
    } else {
        g_last_play_cfg = *cfg;
        snprintf(g_last_play_bvid, sizeof g_last_play_bvid, "%s", bvid);
        g_last_play_cid = cid;
        g_has_last_play_cfg = 1;
    }
    pthread_mutex_unlock(&g_last_cfg_mu);
}

void bs_play_clear_last_config(void)
{
    bs_play_set_last_config(NULL, 0, NULL);
}

int bs_play_last_config(PlayConfig *out)
{
    if (!out) return -1;
    pthread_mutex_lock(&g_last_cfg_mu);
    int ok = g_has_last_play_cfg;
    if (ok) *out = g_last_play_cfg;
    pthread_mutex_unlock(&g_last_cfg_mu);
    return ok ? 0 : -1;
}

int bs_play_last_config_for(const char *bvid, int64_t cid, PlayConfig *out)
{
    if (!bvid || !bvid[0] || cid <= 0 || !out) return -1;
    pthread_mutex_lock(&g_last_cfg_mu);
    int ok = (g_has_last_play_cfg &&
              g_last_play_cid == cid &&
              strcmp(g_last_play_bvid, bvid) == 0);
    if (ok) *out = g_last_play_cfg;
    pthread_mutex_unlock(&g_last_cfg_mu);
    return ok ? 0 : -1;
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
    json_lite_get_i64(root, "pubdate", &out->pubdate);
    json_lite_get_str(root, "bvid", out->bvid, sizeof out->bvid);
    json_lite_get_str(root, "title", out->title, sizeof out->title);
    json_unescape_utf8(out->title);
    json_lite_get_str(root, "desc", out->desc, sizeof out->desc);
    json_unescape_utf8(out->desc);
    {
        char redir[256] = { 0 };
        if (json_lite_get_str(root, "redirect_url", redir, sizeof redir) == 0 && redir[0]) {
            const char *ep = strstr(redir, "/bangumi/play/ep");
            if (ep) {
                ep += 16;
                int64_t eid = 0;
                while (*ep >= '0' && *ep <= '9') {
                    eid = eid * 10 + (*ep - '0');
                    ep++;
                }
                if (eid > 0) out->redirect_ep_id = eid;
            }
        }
    }

    const char *own = strstr(root, "\"owner\"");
    if (own) {
        const char *oend = json_find_obj_end(strchr(own, '{'), root + strlen(root));
        size_t olen = oend ? (size_t)(oend - own + 1) : 256u;
        char *osub = (char *)malloc(olen + 1u);
        if (osub) {
            memcpy(osub, own, olen);
            osub[olen] = '\0';
            json_lite_get_i64(osub, "mid", &out->up_mid);
            json_lite_get_str(osub, "name", out->up, sizeof out->up);
            json_unescape_utf8(out->up);
            free(osub);
        }
    }

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "pages", &rb);
    if (lb && rb) {
        const char *cur = lb + 1;
        while (cur < rb && out->page_cnt < BS_MAX_PARTS) {
            const char *obj = strchr(cur, '{');
            if (!obj || obj >= rb) break;
            const char *end = json_find_obj_end(obj, rb);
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
            json_unescape_utf8(pg->part);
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
    const char *rb = NULL;
    const char *lb = sub ? json_find_array_bounds(sub, "subtitles", &rb) : NULL;
    if (lb && rb) {
        const char *cur = lb + 1;
        while (cur < rb && out->subtitle_cnt < BS_MAX_SUBTITLES) {
            const char *obj = strchr(cur, '{');
            if (!obj || obj >= rb) break;
            const char *end = json_find_obj_end(obj, rb);
            if (!end) break;

            size_t len = (size_t)(end - obj + 1);
            char *item = (char *)malloc(len + 1u);
            if (!item) break;
            memcpy(item, obj, len);
            item[len] = '\0';

            BsSubtitleTrack *tr = &out->subtitles[out->subtitle_cnt];
            memset(tr, 0, sizeof *tr);
            json_lite_get_str(item, "lan", tr->lan, sizeof tr->lan);
            json_lite_get_str(item, "lan_doc", tr->lan_doc, sizeof tr->lan_doc);
            json_unescape_utf8(tr->lan_doc);
            json_lite_get_str(item, "subtitle_url", tr->subtitle_url, sizeof tr->subtitle_url);
            json_unescape_utf8(tr->subtitle_url);
            free(item);

            if (tr->subtitle_url[0]) {
                if (!tr->lan_doc[0]) snprintf(tr->lan_doc, sizeof tr->lan_doc, "%s", tr->lan[0] ? tr->lan : "字幕");
                if (out->subtitle_cnt == 0) {
                    out->has_subtitle = 1;
                    snprintf(out->subtitle_url, sizeof out->subtitle_url, "%.255s", tr->subtitle_url);
                }
                out->subtitle_cnt++;
            }
            cur = end + 1;
        }
    }
    return 0;
}

int bs_parse_ai_conclusion_json(const char *json, BsAiSummary *out)
{
    if (!json || !out) return -1;
    memset(out, 0, sizeof *out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    if (!dp) return -1;
    int dcode = -1;
    if (json_lite_get_int(dp, "code", &dcode) != 0 || dcode != 0) {
        return 0; /* 无总结：available == 0，不作为通信错误 */
    }

    const char *mr = strstr(dp, "\"model_result\"");
    if (!mr) return 0;
    json_lite_get_str(mr, "summary", out->summary, sizeof out->summary);
    json_unescape_utf8(out->summary);

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(mr, "outline", &rb);
    if (lb && rb) {
        const char *cur = lb + 1;
        while (cur < rb && out->outline_cnt < BS_MAX_AI_OUTLINE) {
            const char *obj = strchr(cur, '{');
            if (!obj || obj >= rb) break;
            const char *end = json_find_obj_end(obj, rb);
            if (!end) break;

            size_t len = (size_t)(end - obj + 1);
            char *sec = (char *)malloc(len + 1u);
            if (!sec) break;
            memcpy(sec, obj, len);
            sec[len] = '\0';

            BsAiOutline *ol = &out->outlines[out->outline_cnt];
            memset(ol, 0, sizeof *ol);
            json_lite_get_i64(sec, "timestamp", &ol->timestamp_s);
            json_lite_get_str(sec, "title", ol->title, sizeof ol->title);
            json_unescape_utf8(ol->title);
            if (ol->title[0]) {
                out->outline_cnt++;
            }

            /* 若含 part_outline 且仍有空余槽位，展开关键时间戳 */
            const char *prb = NULL;
            const char *plb = json_find_array_bounds(sec, "part_outline", &prb);
            if (plb && prb) {
                const char *pcur = plb + 1;
                while (pcur < prb && out->outline_cnt < BS_MAX_AI_OUTLINE) {
                    const char *pobj = strchr(pcur, '{');
                    if (!pobj || pobj >= prb) break;
                    const char *pend = json_find_obj_end(pobj, prb);
                    if (!pend) break;
                    size_t plen = (size_t)(pend - pobj + 1);
                    char *psub = (char *)malloc(plen + 1u);
                    if (!psub) break;
                    memcpy(psub, pobj, plen);
                    psub[plen] = '\0';
                    BsAiOutline *pol = &out->outlines[out->outline_cnt];
                    memset(pol, 0, sizeof *pol);
                    json_lite_get_i64(psub, "timestamp", &pol->timestamp_s);
                    json_lite_get_str(psub, "content", pol->title, sizeof pol->title);
                    json_unescape_utf8(pol->title);
                    free(psub);
                    if (pol->title[0]) out->outline_cnt++;
                    pcur = pend + 1;
                }
            }

            free(sec);
            cur = end + 1;
        }
    }
    if (out->summary[0] || out->outline_cnt > 0) out->available = 1;
    return 0;
}

int bs_parse_online_total_json(const char *json, char *out_total, int cap)
{
    if (!json || !out_total || cap <= 1) return -1;
    out_total[0] = '\0';
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    if (json_lite_get_str(root, "total", out_total, cap) == 0 && out_total[0]) {
        json_unescape_utf8(out_total);
        return 0;
    }
    int count = 0;
    if (json_lite_get_int(root, "count", &count) == 0 && count > 0) {
        snprintf(out_total, (size_t)cap, "%d", count);
        return 0;
    }
    return -1;
}

int bs_parse_video_tags_json(const char *json, char tags[][48], int max_n)
{
    if (!json || !tags || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *rb = NULL;
    const char *lb = json_find_array_bounds(json, "data", &rb);
    if (!lb || !rb) return 0;

    int cnt = 0;
    const char *cur = lb + 1;
    while (cur < rb && cnt < max_n) {
        const char *obj = strchr(cur, '{');
        if (!obj || obj >= rb) break;
        const char *end = json_find_obj_end(obj, rb);
        if (!end) break;

        size_t len = (size_t)(end - obj + 1);
        char *sub = (char *)malloc(len + 1u);
        if (!sub) break;
        memcpy(sub, obj, len);
        sub[len] = '\0';

        tags[cnt][0] = '\0';
        json_lite_get_str(sub, "tag_name", tags[cnt], 48);
        json_unescape_utf8(tags[cnt]);
        free(sub);

        if (tags[cnt][0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

#ifndef HOST_TEST

static int fetch_video_detail_common(const char *bvid, int64_t aid, BsVideoDetail *out)
{
    if (!out) return -1;
    char *js = NULL;
    char url[512];
    if (bvid && bvid[0]) {
        char q[96], sq[384];
        snprintf(q, sizeof q, "bvid=%s", bvid);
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
    } else if (aid > 0) {
        snprintf(url, sizeof url, BS_EP_VIEW_AID_FMT, (long long)aid);
        if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
            if (js) bs_http_free(js);
            return -1;
        }
    } else {
        return -1;
    }

    int rc = bs_parse_video_detail_json(js, out);
    bs_http_free(js);
    if (rc == 0 && out->page_cnt == 0 && out->bvid[0]) {
        snprintf(url, sizeof url, BS_EP_PAGELIST_FMT, out->bvid);
        char *pjs = NULL;
        if (bs_http_get_json(url, NULL, &pjs) == 0 && pjs) {
            const char *rb = NULL;
            const char *lb = json_find_array_bounds(pjs, "data", &rb);
            if (lb && rb) {
                const char *cur = lb + 1;
                while (cur < rb && out->page_cnt < BS_MAX_PARTS) {
                    const char *obj = strchr(cur, '{');
                    if (!obj || obj >= rb) break;
                    const char *end = json_find_obj_end(obj, rb);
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
                    json_unescape_utf8(pg->part);
                    free(sub);
                    if (pg->cid > 0) {
                        if (!pg->part[0]) snprintf(pg->part, sizeof pg->part, "P%d",
                                                   pg->page > 0 ? pg->page : (out->page_cnt + 1));
                        out->page_cnt++;
                    }
                    cur = end + 1;
                }
            }
            bs_http_free(pjs);
        }
    }
    return rc;
}

int bs_video_detail(const char *bvid, BsVideoDetail *out)
{
    return (bvid && bvid[0]) ? fetch_video_detail_common(bvid, 0, out) : -1;
}

int bs_video_detail_by_aid(int64_t aid, BsVideoDetail *out)
{
    return (aid > 0) ? fetch_video_detail_common(NULL, aid, out) : -1;
}

int bs_play_info(const char *bvid, int64_t cid, int64_t dur_ms, BsPlayInfo *out)
{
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
}

int bs_related_videos_cancel(const char *bvid, char **out_json, const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!bvid || !bvid[0] || !out_json) return -1;
    char url[192];
    snprintf(url, sizeof url, BS_EP_RELATED_FMT, bvid);
    return bs_http_get_json_cancel(url, NULL, out_json, gen_ptr, expected_gen);
}

int bs_related_videos(const char *bvid, char **out_json)
{
    return bs_related_videos_cancel(bvid, out_json, NULL, 0);
}

static int map_http_err_to_play_rc(int hrc, long http_code)
{
    if (hrc == -3) {
        if (http_code == 412 || http_code == 403 || http_code == 429) return BS_PLAY_ERR_HTTP_WAF;
        return BS_PLAY_ERR_HTTP_ERR;
    }
    if (hrc == -4) return BS_PLAY_ERR_NON_JSON;
    return BS_PLAY_ERR_NET;
}

int bs_playurl_fetch(const char *bvid, int64_t cid, int prefer_qn, PlayConfig *out)
{
    if (!bvid || !bvid[0] || cid <= 0 || !out) return BS_PLAY_ERR_ARG;
    int qn = prefer_qn > 0 ? prefer_qn : 16;
    char q[192], sq[512], url[640];
    snprintf(q, sizeof q, "bvid=%s&cid=%" PRId64 "&qn=%d&fnval=16&fnver=0&fourk=0", bvid, cid, qn);

    char *json = NULL;
    int wbi_ok = 0;
    int last_hrc = 0;
    long last_http = 0;
    if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
        snprintf(url, sizeof url, BS_EP_PLAYURL_WBI_FMT, sq);
        last_hrc = bs_http_get_json_status(url, NULL, &json, &last_http);
        int need_refresh = 0;
        if (last_hrc == 0 && json) {
            int code = 0;
            if (json_lite_get_int(json, "code", &code) == 0 && (code == -352 || code == -412)) {
                need_refresh = 1;
            } else {
                wbi_ok = 1;
            }
        } else if (last_hrc == -3 && (last_http == 412 || last_http == 403)) {
            need_refresh = 1;
        }

        if (need_refresh) {
            bili_log_fmt("[PLAYURL] WBI risk/http=%ld hrc=%d -> refresh BUVID+WBI", last_http, last_hrc);
            if (json) { bs_http_free(json); json = NULL; }
            bs_auth_refresh_buvid(1);
            bs_wbi_refresh_keys(1);
            if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
                snprintf(url, sizeof url, BS_EP_PLAYURL_WBI_FMT, sq);
                last_hrc = bs_http_get_json_status(url, NULL, &json, &last_http);
                if (last_hrc == 0 && json) wbi_ok = 1;
            }
        }
    }
    if (!wbi_ok) {
        if (json) { bs_http_free(json); json = NULL; }
        snprintf(url, sizeof url, BS_EP_PLAYURL_FMT, bvid, (long long)cid, qn);
        int fb_hrc = bs_http_get_json_status(url, NULL, &json, &last_http);
        if (fb_hrc != 0 || !json) {
            if (json) bs_http_free(json);
            int frc = map_http_err_to_play_rc(fb_hrc, last_http);
            bili_log_fmt("[PLAYURL] HTTP_FAIL bvid=%s cid=%" PRId64 " hrc=%d http=%ld -> rc=%d",
                         bvid, cid, fb_hrc, last_http, frc);
            return frc;
        }
    }

    char err[64] = { 0 };
    int rc = bs_playurl_to_config(json, qn, out, err, sizeof err);
    if (rc != 0) {
        bili_log_fmt("[PLAYURL] PARSE_FAIL bvid=%s cid=%" PRId64 " rc=%d err=%s", bvid, cid, rc, err);
    }
    bs_http_free(json);
    return rc;
}

int bs_play_begin(const char *bvid, int64_t cid, int prefer_qn, int64_t start_ms)
{
    PlayConfig cfg;
    int rc = bs_playurl_fetch(bvid, cid, prefer_qn, &cfg);
    if (rc != 0) return rc;

    cfg.start_ms = start_ms > 0 ? start_ms : 0;
    if (pl_start(&cfg) != 0) return -3;
    bs_play_set_last_config(bvid, cid, &cfg);
    return 0;
}

int bs_heartbeat(const char *bvid, int64_t cid, int64_t progress_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return -1;
    char form[256];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "bvid=%s&cid=%" PRId64 "&played_time=%" PRId64 "&type=3&csrf=%s",
             bvid, cid, progress_ms / 1000LL, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_HEARTBEAT, NULL, form, &js);
    if (js) bs_http_free(js);
    return rc;
}

int bs_ai_conclusion_cancel(const char *bvid, int64_t cid, int64_t up_mid, BsAiSummary *out,
                            const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!bvid || !bvid[0] || cid <= 0 || !out) return -1;
    memset(out, 0, sizeof *out);
    char q[192], sq[512], url[640];
    if (up_mid > 0) {
        snprintf(q, sizeof q, "bvid=%s&cid=%" PRId64 "&up_mid=%" PRId64, bvid, cid, up_mid);
    } else {
        snprintf(q, sizeof q, "bvid=%s&cid=%" PRId64, bvid, cid);
    }
    if (bs_wbi_sign(q, sq, sizeof sq) != 0) return -1;
    snprintf(url, sizeof url, BS_EP_AI_CONCLUSION_FMT, sq);
    char *js = NULL;
    if (bs_http_get_json_cancel(url, NULL, &js, gen_ptr, expected_gen) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_ai_conclusion_json(js, out);
    bs_http_free(js);
    return rc;
}

int bs_ai_conclusion(const char *bvid, int64_t cid, int64_t up_mid, BsAiSummary *out)
{
    return bs_ai_conclusion_cancel(bvid, cid, up_mid, out, NULL, 0);
}

int bs_online_total_cancel(const char *bvid, int64_t cid, char *out_total, int cap,
                           const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!bvid || !bvid[0] || cid <= 0 || !out_total) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_ONLINE_TOTAL_FMT, bvid, (long long)cid);
    char *js = NULL;
    if (bs_http_get_json_cancel(url, NULL, &js, gen_ptr, expected_gen) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_online_total_json(js, out_total, cap);
    bs_http_free(js);
    return rc;
}

int bs_online_total(const char *bvid, int64_t cid, char *out_total, int cap)
{
    return bs_online_total_cancel(bvid, cid, out_total, cap, NULL, 0);
}

int bs_video_tags_cancel(const char *bvid, int64_t cid, char tags[][48], int max_n,
                         const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!bvid || !bvid[0] || !tags || max_n <= 0) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_VIDEO_TAGS_FMT, bvid, (long long)(cid > 0 ? cid : 0));
    char *js = NULL;
    if (bs_http_get_json_cancel(url, NULL, &js, gen_ptr, expected_gen) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int n = bs_parse_video_tags_json(js, tags, max_n);
    bs_http_free(js);
    return n;
}

int bs_video_tags(const char *bvid, int64_t cid, char tags[][48], int max_n)
{
    return bs_video_tags_cancel(bvid, cid, tags, max_n, NULL, 0);
}

int bs_fetch_subtitle_json_cancel(const char *subtitle_url, char **out_json,
                                  const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!subtitle_url || !subtitle_url[0] || !out_json) return -1;
    char full_url[384];
    if (strncmp(subtitle_url, "//", 2) == 0) {
        snprintf(full_url, sizeof full_url, "%s%s", BS_HTTPS_PREFIX, subtitle_url);
    } else {
        snprintf(full_url, sizeof full_url, "%s", subtitle_url);
    }
    return bs_http_get_json_cancel(full_url, NULL, out_json, gen_ptr, expected_gen);
}

int bs_fetch_subtitle_json(const char *subtitle_url, char **out_json)
{
    return bs_fetch_subtitle_json_cancel(subtitle_url, out_json, NULL, 0);
}

#else

int bs_video_detail(const char *bvid, BsVideoDetail *out) { (void)bvid; (void)out; return -1; }
int bs_video_detail_by_aid(int64_t aid, BsVideoDetail *out) { (void)aid; (void)out; return -1; }
int bs_play_info(const char *bvid, int64_t cid, int64_t dur_ms, BsPlayInfo *out)
{ (void)bvid; (void)cid; (void)dur_ms; (void)out; return -1; }
int bs_related_videos(const char *bvid, char **out_json) { (void)bvid; (void)out_json; return -1; }
int bs_playurl_fetch(const char *bvid, int64_t cid, int prefer_qn, PlayConfig *out)
{ (void)bvid; (void)cid; (void)prefer_qn; (void)out; return -1; }
int bs_play_begin(const char *bvid, int64_t cid, int prefer_qn, int64_t start_ms)
{ (void)bvid; (void)cid; (void)prefer_qn; (void)start_ms; return -1; }
int bs_heartbeat(const char *bvid, int64_t cid, int64_t progress_ms)
{ (void)bvid; (void)cid; (void)progress_ms; return -1; }
int bs_ai_conclusion(const char *bvid, int64_t cid, int64_t up_mid, BsAiSummary *out)
{ (void)bvid; (void)cid; (void)up_mid; (void)out; return -1; }
int bs_online_total(const char *bvid, int64_t cid, char *out_total, int cap)
{ (void)bvid; (void)cid; (void)out_total; (void)cap; return -1; }
int bs_video_tags(const char *bvid, int64_t cid, char tags[][48], int max_n)
{ (void)bvid; (void)cid; (void)tags; (void)max_n; return -1; }
int bs_fetch_subtitle_json(const char *subtitle_url, char **out_json)
{ (void)subtitle_url; (void)out_json; return -1; }

#endif
