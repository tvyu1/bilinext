#include "bili_sdk/api_pgc.h"
#include "bili_sdk/api_player.h"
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

static void parse_episodes_array(const char *lb, const char *rb, BsPgcSeason *out)
{
    if (!lb || !rb || !out) return;
    const char *cur = lb + 1;
    while (cur < rb && out->ep_cnt < BS_PGC_MAX_EPS) {
        const char *obj = strchr(cur, '{');
        if (!obj || obj >= rb) break;
        const char *end = json_find_obj_end(obj, rb);
        if (!end) break;

        size_t len = (size_t)(end - obj + 1);
        char *sub = (char *)malloc(len + 1u);
        if (!sub) break;
        memcpy(sub, obj, len);
        sub[len] = '\0';

        BsPgcEpisode *ep = &out->eps[out->ep_cnt];
        memset(ep, 0, sizeof *ep);
        if (json_lite_get_i64(sub, "ep_id", &ep->ep_id) != 0 || ep->ep_id <= 0) {
            json_lite_get_i64(sub, "id", &ep->ep_id);
        }
        json_lite_get_i64(sub, "aid", &ep->aid);
        json_lite_get_i64(sub, "cid", &ep->cid);
        json_lite_get_str(sub, "bvid", ep->bvid, sizeof ep->bvid);
        json_lite_get_str(sub, "title", ep->title, sizeof ep->title);
        json_unescape_utf8(ep->title);
        json_lite_get_str(sub, "long_title", ep->long_title, sizeof ep->long_title);
        json_unescape_utf8(ep->long_title);
        json_lite_get_str(sub, "badge", ep->badge, sizeof ep->badge);
        json_unescape_utf8(ep->badge);
        int dur = 0;
        if (json_lite_get_int(sub, "duration", &dur) == 0 && dur > 0) {
            ep->dur_s = (dur > 20000) ? (dur / 1000) : dur;
        }
        json_lite_get_int(sub, "status", &ep->status);
        free(sub);

        if (ep->ep_id > 0 && ep->cid > 0) {
            out->ep_cnt++;
        }
        cur = end + 1;
    }
}

int bs_parse_pgc_season_json(const char *json, BsPgcSeason *out)
{
    if (!json || !out) return -1;
    memset(out, 0, sizeof *out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *res = strstr(json, "\"result\"");
    if (!res) res = strstr(json, "\"data\"");
    const char *root = res ? res : json;

    json_lite_get_i64(root, "season_id", &out->season_id);
    json_lite_get_i64(root, "media_id", &out->media_id);
    if (json_lite_get_int(root, "season_type", &out->season_type) != 0) {
        json_lite_get_int(root, "type", &out->season_type);
    }
    json_lite_get_str(root, "title", out->title, sizeof out->title);
    json_unescape_utf8(out->title);
    json_lite_get_str(root, "evaluate", out->evaluate, sizeof out->evaluate);
    json_unescape_utf8(out->evaluate);
    json_lite_get_str(root, "cover", out->cover, sizeof out->cover);
    json_unescape_utf8(out->cover);

    const char *rat = strstr(root, "\"rating\"");
    if (rat) {
        double sc = 0.0;
        if (json_lite_get_double(rat, "score", &sc) == 0 && sc > 0.1) {
            snprintf(out->score_str, sizeof out->score_str, "%.1f分", sc);
        }
    }
    const char *nep = strstr(root, "\"new_ep\"");
    if (nep) {
        json_lite_get_str(nep, "desc", out->index_show, sizeof out->index_show);
        if (!out->index_show[0]) {
            json_lite_get_str(nep, "index_show", out->index_show, sizeof out->index_show);
        }
        json_unescape_utf8(out->index_show);
    }
    const char *us = strstr(root, "\"user_status\"");
    if (us) {
        out->is_followed = json_lite_get_bool(us, "follow");
    }

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "episodes", &rb);
    if (lb && rb) {
        parse_episodes_array(lb, rb, out);
    }
    if (out->ep_cnt == 0) {
        const char *sec = strstr(root, "\"section\"");
        if (sec) {
            lb = json_find_array_bounds(sec, "episodes", &rb);
            if (lb && rb) parse_episodes_array(lb, rb, out);
        }
    }
    return (out->season_id > 0 || out->ep_cnt > 0) ? 0 : -1;
}

int bs_pgc_playurl_to_config(const char *json, int prefer_qn, PlayConfig *out,
                             int64_t *out_last_ms, char *err, int err_cap)
{
    if (out_last_ms) *out_last_ms = 0;
    if (err && err_cap > 0) err[0] = '\0';
    if (!json || !out) return -1;

    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) {
        char msg[128] = { 0 };
        json_lite_get_str(json, "message", msg, sizeof msg);
        json_unescape_utf8(msg);
        if (err && err_cap > 0) {
            if (msg[0]) snprintf(err, (size_t)err_cap, "%s (%d)", msg, code);
            else snprintf(err, (size_t)err_cap, "PGC_CODE_%d", code);
        }
        return -2;
    }

    if (out_last_ms) {
        int64_t wp = 0;
        const char *wp_sec = strstr(json, "\"watch_progress\"");
        if (wp_sec && json_lite_get_i64(wp_sec, "current_watch_progress", &wp) == 0 && wp > 0) {
            *out_last_ms = wp * 1000LL;
        }
    }

    const char *npr = strstr(json, "\"not_playable_reason\"");
    if (npr) {
        char msg[160] = { 0 };
        if (json_lite_get_str(npr, "message", msg, sizeof msg) == 0 && msg[0]) {
            json_unescape_utf8(msg);
            if (err && err_cap > 0) snprintf(err, (size_t)err_cap, "%s", msg);
            return -2;
        }
    }

    char *vinfo = json_dup_sub_obj(json, "video_info", NULL);
    if (!vinfo) {
        /* 某些返回直接在 result 下平铺 dash */
        if (strstr(json, "\"dash\"")) {
            return bs_playurl_to_config(json, prefer_qn, out, err, err_cap);
        }
        if (err && err_cap > 0) snprintf(err, (size_t)err_cap, "暂无可播放视频流（可能需大会员）");
        return -2;
    }

    int rc = bs_playurl_to_config(vinfo, prefer_qn, out, err, err_cap);
    free(vinfo);
    return rc;
}

int bs_parse_pgc_follow_list_json(const char *json, int page, int ps,
                                  BsPgcFollowItem *out, int max_n, int *has_more)
{
    if (has_more) *has_more = 0;
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    int total = 0;
    if (json_lite_get_int(root, "total", &total) == 0 && has_more) {
        int pn = page > 0 ? page : 1, pps = ps > 0 ? ps : 20;
        if (total > pn * pps) *has_more = 1;
    }

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "list", &rb);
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

        BsPgcFollowItem *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_i64(sub, "season_id", &it->season_id);
        json_lite_get_int(sub, "season_type", &it->season_type);
        json_lite_get_str(sub, "title", it->title, sizeof it->title);
        json_unescape_utf8(it->title);
        json_lite_get_str(sub, "cover", it->cover, sizeof it->cover);
        json_unescape_utf8(it->cover);
        json_lite_get_str(sub, "progress", it->progress, sizeof it->progress);
        json_unescape_utf8(it->progress);
        const char *nep = strstr(sub, "\"new_ep\"");
        if (nep) {
            json_lite_get_str(nep, "index_show", it->index_show, sizeof it->index_show);
            json_unescape_utf8(it->index_show);
        }
        free(sub);

        if (it->season_id > 0 && it->title[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

#ifndef HOST_TEST

int bs_pgc_season_detail(int64_t season_id, int64_t ep_id, BsPgcSeason *out)
{
    if (!out || (season_id <= 0 && ep_id <= 0)) return -1;
    char url[256];
    if (season_id > 0) snprintf(url, sizeof url, BS_EP_PGC_SEASON_SID_FMT, (long long)season_id);
    else snprintf(url, sizeof url, BS_EP_PGC_SEASON_EP_FMT, (long long)ep_id);

    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_pgc_season_json(js, out);
    bs_http_free(js);
    return rc;
}

int bs_pgc_playurl_fetch(int64_t ep_id, int64_t cid, int64_t aid, int prefer_qn,
                         PlayConfig *out, int64_t *out_last_ms, char *err_msg, int err_cap)
{
    if (ep_id <= 0 || cid <= 0 || !out) return -1;
    int qn = prefer_qn > 0 ? prefer_qn : 16;
    char q[320], sq[640], url[896];
    if (aid > 0) {
        snprintf(q, sizeof q,
                 "avid=%" PRId64 "&cid=%" PRId64 "&ep_id=%" PRId64
                 "&qn=%d&fnval=16&fnver=0&fourk=0&biz_type=ogv&scene=normal&from_client=BROWSER&drm_tech_type=0&app_id=100",
                 aid, cid, ep_id, qn);
    } else {
        snprintf(q, sizeof q,
                 "cid=%" PRId64 "&ep_id=%" PRId64
                 "&qn=%d&fnval=16&fnver=0&fourk=0&biz_type=ogv&scene=normal&from_client=BROWSER&drm_tech_type=0&app_id=100",
                 cid, ep_id, qn);
    }

    char *js = NULL;
    long http_code = 0;
    if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
        snprintf(url, sizeof url, BS_EP_PGC_PLAYURL_WBI_FMT, sq);
        int hrc = bs_http_get_json_status(url, NULL, &js, &http_code);
        int need_refresh = 0;
        if (hrc == 0 && js) {
            int code = 0;
            if (json_lite_get_int(js, "code", &code) == 0 && (code == -352 || code == -412)) {
                need_refresh = 1;
            }
        } else {
            if (js) { bs_http_free(js); js = NULL; }
            if (hrc == -3 && (http_code == 412 || http_code == 403)) need_refresh = 1;
        }
        if (need_refresh) {
            if (js) { bs_http_free(js); js = NULL; }
            bs_auth_refresh_buvid(1);
            bs_wbi_refresh_keys(1);
            if (bs_wbi_sign(q, sq, sizeof sq) == 0) {
                snprintf(url, sizeof url, BS_EP_PGC_PLAYURL_WBI_FMT, sq);
                if (bs_http_get_json_status(url, NULL, &js, &http_code) != 0) js = NULL;
            }
        }
    }
    int rc = -1;
    if (js) {
        rc = bs_pgc_playurl_to_config(js, qn, out, out_last_ms, err_msg, err_cap);
        bs_http_free(js);
        js = NULL;
    }
    if (rc != 0) {
        /* 回退 /ogv/player/playview */
        snprintf(url, sizeof url, BS_EP_PGC_PLAYVIEW_FMT, q);
        if (bs_http_get_json(url, NULL, &js) == 0 && js) {
            char fb_err[128] = { 0 };
            int frc = bs_pgc_playurl_to_config(js, qn, out, out_last_ms, fb_err, sizeof fb_err);
            bs_http_free(js);
            if (frc == 0) return 0;
            if (err_msg && err_cap > 0 && !err_msg[0] && fb_err[0]) {
                snprintf(err_msg, (size_t)err_cap, "%s", fb_err);
            }
            return frc;
        }
    }
    return rc;
}

int bs_pgc_play_begin(int64_t ep_id, int64_t cid, int64_t aid, int prefer_qn,
                      int64_t start_ms, char *err_msg, int err_cap)
{
    PlayConfig cfg;
    int64_t wp_ms = 0;
    int rc = bs_pgc_playurl_fetch(ep_id, cid, aid, prefer_qn, &cfg, &wp_ms, err_msg, err_cap);
    if (rc != 0) return rc;
    cfg.start_ms = (start_ms > 0) ? start_ms : wp_ms;
    if (cfg.dur_ms > 5000 && cfg.start_ms >= cfg.dur_ms - 5000) cfg.start_ms = 0;
    if (pl_start(&cfg) != 0) {
        if (err_msg && err_cap > 0 && !err_msg[0]) snprintf(err_msg, (size_t)err_cap, "播放器启动失败");
        return -3;
    }
    {
        char key[32];
        int64_t id_key = (cid > 0) ? cid : ep_id;
        snprintf(key, sizeof key, "ep_%lld", (long long)(ep_id > 0 ? ep_id : id_key));
        bs_play_set_last_config(key, id_key, &cfg);
    }
    return 0;
}

int bs_pgc_user_status(int64_t season_id, int *is_followed)
{
    if (season_id <= 0 || !is_followed) return -1;
    *is_followed = 0;
    char url[192];
    snprintf(url, sizeof url, BS_EP_PGC_USER_STATUS_FMT, (long long)season_id);
    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int code = 0;
    if (json_lite_get_int(js, "code", &code) == 0 && code == 0) {
        *is_followed = json_lite_get_bool(js, "follow");
    }
    bs_http_free(js);
    return 0;
}

int bs_pgc_follow_modify(int64_t season_id, int follow)
{
    if (season_id <= 0) return -1;
    const char *jct = bs_auth_jct();
    if (!jct || !jct[0]) return -2;
    char form[128];
    snprintf(form, sizeof form, "season_id=%" PRId64 "&csrf=%s", season_id, jct);
    char *js = NULL;
    int rc = bs_http_post_json(follow ? BS_EP_PGC_FOLLOW_ADD : BS_EP_PGC_FOLLOW_DEL, NULL, form, &js);
    if (rc == 0 && js) {
        int code = 0;
        if (json_lite_get_int(js, "code", &code) == 0 && code != 0) rc = -2;
    }
    if (js) bs_http_free(js);
    return rc;
}

int bs_pgc_follow_list(int64_t vmid, int type, int page, int ps,
                       BsPgcFollowItem *out, int max_n, int *has_more)
{
    if (vmid <= 0 || !out || max_n <= 0) return -1;
    int pn = page > 0 ? page : 1, pps = ps > 0 ? ps : 20;
    int tp = (type == 2) ? 2 : 1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_PGC_FOLLOW_LIST_FMT, (long long)vmid, tp, pn, pps);
    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int cnt = bs_parse_pgc_follow_list_json(js, pn, pps, out, max_n, has_more);
    bs_http_free(js);
    return cnt;
}

#else

int bs_pgc_season_detail(int64_t season_id, int64_t ep_id, BsPgcSeason *out)
{ (void)season_id; (void)ep_id; (void)out; return -1; }
int bs_pgc_playurl_fetch(int64_t ep_id, int64_t cid, int64_t aid, int prefer_qn,
                         PlayConfig *out, int64_t *out_last_ms, char *err_msg, int err_cap)
{ (void)ep_id; (void)cid; (void)aid; (void)prefer_qn; (void)out; (void)out_last_ms; (void)err_msg; (void)err_cap; return -1; }
int bs_pgc_play_begin(int64_t ep_id, int64_t cid, int64_t aid, int prefer_qn,
                      int64_t start_ms, char *err_msg, int err_cap)
{ (void)ep_id; (void)cid; (void)aid; (void)prefer_qn; (void)start_ms; (void)err_msg; (void)err_cap; return -1; }
int bs_pgc_user_status(int64_t season_id, int *is_followed)
{ (void)season_id; (void)is_followed; return -1; }
int bs_pgc_follow_modify(int64_t season_id, int follow)
{ (void)season_id; (void)follow; return -1; }
int bs_pgc_follow_list(int64_t vmid, int type, int page, int ps,
                       BsPgcFollowItem *out, int max_n, int *has_more)
{ (void)vmid; (void)type; (void)page; (void)ps; (void)out; (void)max_n; (void)has_more; return -1; }

#endif
