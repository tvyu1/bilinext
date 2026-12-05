#include "bili_sdk/api_feed.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/wbi.h"
#include "common/json_lite.h"

#ifndef HOST_TEST
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/http.h"
#endif

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int bs_parse_dyn_uplist_json(const char *json, BsDynUpItem *out, int max_n)
{
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    const char *rb = NULL;
    const char *lb = NULL;
    const char *up = strstr(root, "\"up_list\"");
    if (up) {
        const char *col = strchr(up + 9, ':');
        while (col && (*col == ':' || *col == ' ' || *col == '\t' || *col == '\r' || *col == '\n')) col++;
        if (col && *col == '[') {
            lb = json_find_array_bounds(root, "up_list", &rb);
        } else {
            lb = json_find_array_bounds(up, "items", &rb);
        }
    }
    if (!lb || !rb) {
        lb = json_find_array_bounds(root, "items", &rb);
    }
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

        BsDynUpItem *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_i64(sub, "mid", &it->mid);
        json_lite_get_str(sub, "uname", it->uname, sizeof it->uname);
        if (!it->uname[0]) {
            json_lite_get_str(sub, "name", it->uname, sizeof it->uname);
        }
        json_unescape_utf8(it->uname);
        json_lite_get_str(sub, "face", it->face, sizeof it->face);
        json_unescape_utf8(it->face);
        it->has_update = json_lite_get_bool(sub, "has_update");
        free(sub);

        if (it->mid > 0 && it->uname[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

#ifndef HOST_TEST

static int wbi_get_signed_url(const char *fmt, const char *raw_query, const char *referer, char **out_json)
{
    char sq[640], url[896];
    if (bs_wbi_sign(raw_query, sq, sizeof sq) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign(raw_query, sq, sizeof sq) != 0) {
            return -2;
        }
    }
    snprintf(url, sizeof url, fmt, sq);
    int rc = bs_http_get_json(url, referer, out_json);
    if (rc == 0 && *out_json) {
        int code = 0;
        if (json_lite_get_int(*out_json, "code", &code) == 0 && (code == -352 || code == -412)) {
            bs_http_free(*out_json);
            *out_json = NULL;
            bs_auth_refresh_buvid(1);
            if (bs_wbi_refresh_keys(1) == 0 && bs_wbi_sign(raw_query, sq, sizeof sq) == 0) {
                snprintf(url, sizeof url, fmt, sq);
                rc = bs_http_get_json(url, referer, out_json);
            }
        }
    }
    return rc;
}

int bs_feed_recommend(int page, char **out_json)
{
    if (!out_json) return -1;
    char query[128];
    snprintf(query, sizeof query, "fresh_idx=%d&fresh_type=4&ps=12&version=1", page > 0 ? page : 1);
    return wbi_get_signed_url(BS_EP_RECOMMEND_FMT, query, NULL, out_json);
}

int bs_dyn_list(int only_video, int page, char **out_json)
{
    if (!out_json) return -1;
    char url[512];
    snprintf(url, sizeof url, BS_EP_DYN_FMT, only_video ? "video" : "all", page > 0 ? page : 1);
    return bs_http_get_json(url, NULL, out_json);
}

int bs_hot_list(int page, char **out_json)
{
    if (!out_json) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_HOT_FMT, page > 0 ? page : 1);
    return bs_http_get_json(url, NULL, out_json);
}

int bs_bangumi_episodes(int64_t season_id, char **out_json)
{
    if (season_id <= 0 || !out_json) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_BANGUMI_FMT, (long long)season_id);
    return bs_http_get_json(url, NULL, out_json);
}

int bs_ranking_v2(char **out_json)
{
    if (!out_json) return -1;
    return wbi_get_signed_url(BS_EP_RANKING_V2_FMT, "rid=0&type=all&web_location=333.934", NULL, out_json);
}

int bs_weekly_latest(char **out_json, int *out_number, char *out_subject, int subj_cap)
{
    if (!out_json) return -1;
    *out_json = NULL;
    char *list_js = NULL;
    if (wbi_get_signed_url(BS_EP_WEEKLY_LIST_FMT, "web_location=333.934", NULL, &list_js) != 0 || !list_js) {
        if (list_js) bs_http_free(list_js);
        return -1;
    }

    int num = 0;
    const char *dp = strstr(list_js, "\"data\"");
    const char *rb = NULL;
    const char *lb = json_find_array_bounds(dp ? dp : list_js, "list", &rb);
    if (lb && rb) {
        const char *obj = strchr(lb + 1, '{');
        const char *end = obj ? json_find_obj_end(obj, rb) : NULL;
        if (obj && end) {
            json_lite_get_int(obj, "number", &num);
            if (out_subject && subj_cap > 0) {
                out_subject[0] = '\0';
                json_lite_get_str(obj, "subject", out_subject, subj_cap);
                json_unescape_utf8(out_subject);
            }
        }
    }
    bs_http_free(list_js);
    if (num <= 0) return -1;
    if (out_number) *out_number = num;

    char query[96];
    snprintf(query, sizeof query, "number=%d&web_location=333.934", num);
    return wbi_get_signed_url(BS_EP_WEEKLY_ONE_FMT, query, NULL, out_json);
}

int bs_precious_list(int page, char **out_json)
{
    if (!out_json) return -1;
    char query[96];
    snprintf(query, sizeof query, "page=%d&page_size=40&web_location=333.934", page > 0 ? page : 1);
    return wbi_get_signed_url(BS_EP_PRECIOUS_FMT, query, NULL, out_json);
}

int bs_dynamic_uplist(BsDynUpItem *out, int max_n)
{
    if (!out || max_n <= 0) return -1;
    char *js = NULL;
    int n = 0;
    if (bs_http_get_json(BS_EP_DYN_PORTAL, NULL, &js) == 0 && js) {
        n = bs_parse_dyn_uplist_json(js, out, max_n);
        bs_http_free(js);
        js = NULL;
    }
    if (n <= 0 && bs_http_get_json(BS_EP_DYN_UPLIST, NULL, &js) == 0 && js) {
        n = bs_parse_dyn_uplist_json(js, out, max_n);
        bs_http_free(js);
        js = NULL;
    }
    return n;
}

int bs_dynamic_feed_ext(int64_t host_mid, const char *offset, char **out_json,
                        char *next_offset, int next_cap, int *has_more)
{
    if (!out_json) return -1;
    *out_json = NULL;
    if (next_offset && next_cap > 0) next_offset[0] = '\0';
    if (has_more) *has_more = 0;

    char enc_off[128] = { 0 };
    if (offset && offset[0]) json_url_encode(offset, enc_off, sizeof enc_off);

    char url[512];
    if (host_mid > 0) {
        snprintf(url, sizeof url, BS_EP_DYN_HOST_FMT, (long long)host_mid, enc_off);
    } else {
        snprintf(url, sizeof url, BS_EP_DYN_OFFSET_FMT, enc_off);
    }
    int rc = bs_http_get_json(url, NULL, out_json);
    if (rc != 0 || !*out_json) return rc;

    int code = 0;
    if (json_lite_get_int(*out_json, "code", &code) == 0 && code == 4101132) {
        /* bilibili.md §动态：4101132 转成没有数据 */
        return 0;
    }

    const char *dp = strstr(*out_json, "\"data\"");
    const char *root = dp ? dp : *out_json;
    if (has_more) *has_more = json_lite_get_bool(root, "has_more");
    if (next_offset && next_cap > 0) {
        json_lite_get_str(root, "offset", next_offset, next_cap);
        json_unescape_utf8(next_offset);
    }
    return 0;
}

#else

int bs_feed_recommend(int page, char **out_json) { (void)page; (void)out_json; return -1; }
int bs_dyn_list(int only_video, int page, char **out_json) { (void)only_video; (void)page; (void)out_json; return -1; }
int bs_hot_list(int page, char **out_json) { (void)page; (void)out_json; return -1; }
int bs_bangumi_episodes(int64_t season_id, char **out_json) { (void)season_id; (void)out_json; return -1; }
int bs_ranking_v2(char **out_json) { (void)out_json; return -1; }
int bs_weekly_latest(char **out_json, int *out_number, char *out_subject, int subj_cap)
{ (void)out_json; (void)out_number; (void)out_subject; (void)subj_cap; return -1; }
int bs_precious_list(int page, char **out_json) { (void)page; (void)out_json; return -1; }
int bs_dynamic_uplist(BsDynUpItem *out, int max_n) { (void)out; (void)max_n; return -1; }
int bs_dynamic_feed_ext(int64_t host_mid, const char *offset, char **out_json,
                        char *next_offset, int next_cap, int *has_more)
{ (void)host_mid; (void)offset; (void)out_json; (void)next_offset; (void)next_cap; (void)has_more; return -1; }

#endif
