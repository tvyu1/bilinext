#include "bili_sdk/api_space.h"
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

static int parse_len_to_s(const char *s)
{
    if (!s || !s[0]) return 0;
    int total = 0, cur = 0;
    for (const char *p = s; *p; ++p) {
        if (*p >= '0' && *p <= '9') cur = cur * 10 + (*p - '0');
        else if (*p == ':') { total = (total + cur) * 60; cur = 0; }
    }
    return total + cur;
}

int bs_parse_space_info_json(const char *json, BsSpaceInfo *out)
{
    if (!json || !out) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    json_lite_get_i64(root, "mid", &out->mid);
    json_lite_get_str(root, "name", out->name, sizeof out->name);
    json_unescape_utf8(out->name);
    json_lite_get_str(root, "sign", out->sign, sizeof out->sign);
    json_unescape_utf8(out->sign);
    json_lite_get_str(root, "face", out->face, sizeof out->face);
    json_unescape_utf8(out->face);
    json_lite_get_int(root, "level", &out->level);
    if (json_lite_get_bool(root, "is_followed")) out->is_followed = 1;
    return out->mid > 0 ? 0 : -1;
}

int bs_parse_space_stat_json(const char *json, BsSpaceInfo *out)
{
    if (!json || !out) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    json_lite_get_i64(root, "follower", &out->fans);
    json_lite_get_i64(root, "following", &out->following);
    return 0;
}

int bs_parse_up_relation_json(const char *json, int *is_followed)
{
    if (is_followed) *is_followed = 0;
    if (!json || !is_followed) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    int attr = 0;
    if (json_lite_get_int(root, "attribute", &attr) == 0) {
        *is_followed = (attr == 1 || attr == 2 || attr == 6) ? 1 : 0;
        return 0;
    }
    return -1;
}

int bs_parse_space_archives_json(const char *json, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more)
{
    if (has_more) *has_more = 0;
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;

    int total_cnt = 0;
    const char *pg = strstr(root, "\"page\"");
    if (pg) {
        json_lite_get_int(pg, "count", &total_cnt);
        int pn = page > 0 ? page : 1, pps = ps > 0 ? ps : 20;
        json_lite_get_int(pg, "pn", &pn);
        json_lite_get_int(pg, "ps", &pps);
        if (has_more && total_cnt > pn * pps) *has_more = 1;
    }

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "vlist", &rb);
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

        BsSpaceArchive *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_str(sub, "bvid", it->bvid, sizeof it->bvid);
        json_lite_get_i64(sub, "aid", &it->aid);
        json_lite_get_str(sub, "title", it->title, sizeof it->title);
        json_unescape_utf8(it->title);
        char lbuf[24] = { 0 };
        if (json_lite_get_str(sub, "length", lbuf, sizeof lbuf) == 0 && lbuf[0]) {
            it->dur_s = parse_len_to_s(lbuf);
        } else {
            json_lite_get_int(sub, "duration", &it->dur_s);
        }
        json_lite_get_i64(sub, "play", &it->play);
        json_lite_get_str(sub, "pic", it->pic, sizeof it->pic);
        json_unescape_utf8(it->pic);
        free(sub);

        if (it->bvid[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

static int parse_seasons_arr(const char *root, const char *arr_key, int is_series,
                             BsSpaceSeason *out, int cnt, int max_n)
{
    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, arr_key, &rb);
    if (!lb || !rb) return cnt;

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

        const char *meta = strstr(sub, "\"meta\"");
        const char *mroot = meta ? meta : sub;
        BsSpaceSeason *it = &out[cnt];
        memset(it, 0, sizeof *it);
        it->is_series = is_series;
        json_lite_get_i64(mroot, is_series ? "series_id" : "season_id", &it->id);
        json_lite_get_str(mroot, "name", it->name, sizeof it->name);
        json_unescape_utf8(it->name);
        json_lite_get_int(mroot, "total", &it->total);
        json_lite_get_str(mroot, "cover", it->cover, sizeof it->cover);
        json_unescape_utf8(it->cover);
        free(sub);

        if (it->id > 0 && it->name[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

int bs_parse_space_seasons_json(const char *json, BsSpaceSeason *out, int max_n)
{
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *il = dp ? strstr(dp, "\"items_lists\"") : strstr(json, "\"items_lists\"");
    const char *root = il ? il : (dp ? dp : json);
    int cnt = 0;
    cnt = parse_seasons_arr(root, "seasons_list", 0, out, cnt, max_n);
    cnt = parse_seasons_arr(root, "series_list", 1, out, cnt, max_n);
    return cnt;
}

int bs_parse_season_archives_json(const char *json, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more)
{
    if (has_more) *has_more = 0;
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    const char *pg = strstr(root, "\"page\"");
    if (pg && has_more) {
        int total = 0, pnum = page > 0 ? page : 1, psize = ps > 0 ? ps : 30;
        json_lite_get_int(pg, "total", &total);
        if (json_lite_get_int(pg, "page_num", &pnum) != 0) json_lite_get_int(pg, "num", &pnum);
        if (json_lite_get_int(pg, "page_size", &psize) != 0) json_lite_get_int(pg, "size", &psize);
        if (total > pnum * psize) *has_more = 1;
    }

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "archives", &rb);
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

        BsSpaceArchive *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_str(sub, "bvid", it->bvid, sizeof it->bvid);
        json_lite_get_i64(sub, "aid", &it->aid);
        json_lite_get_str(sub, "title", it->title, sizeof it->title);
        json_unescape_utf8(it->title);
        json_lite_get_int(sub, "duration", &it->dur_s);
        json_lite_get_str(sub, "pic", it->pic, sizeof it->pic);
        json_unescape_utf8(it->pic);
        const char *st = strstr(sub, "\"stat\"");
        if (st) json_lite_get_i64(st, "view", &it->play);
        free(sub);

        if (it->bvid[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

int bs_parse_followings_json(const char *json, int page, int ps, BsFollowingItem *out, int max_n, int *has_more)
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

        BsFollowingItem *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_i64(sub, "mid", &it->mid);
        json_lite_get_str(sub, "uname", it->uname, sizeof it->uname);
        json_unescape_utf8(it->uname);
        json_lite_get_str(sub, "sign", it->sign, sizeof it->sign);
        json_unescape_utf8(it->sign);
        json_lite_get_str(sub, "face", it->face, sizeof it->face);
        json_unescape_utf8(it->face);
        json_lite_get_int(sub, "attribute", &it->attribute);
        free(sub);

        if (it->mid > 0 && it->uname[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

#ifndef HOST_TEST

static int space_wbi_get(int64_t mid, const char *fmt, const char *raw_q, char **out_json)
{
    char ref[128], sq[512], url[768];
    snprintf(ref, sizeof ref, BS_REFERER_SPACE_FMT, (long long)mid);
    if (bs_wbi_sign(raw_q, sq, sizeof sq) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign(raw_q, sq, sizeof sq) != 0) return -2;
    }
    snprintf(url, sizeof url, fmt, sq);
    int rc = bs_http_get_json(url, ref, out_json);
    if (rc == 0 && *out_json) {
        int code = 0;
        if (json_lite_get_int(*out_json, "code", &code) == 0 && (code == -352 || code == -412)) {
            bs_http_free(*out_json);
            *out_json = NULL;
            if (bs_wbi_refresh_keys(1) == 0 && bs_wbi_sign(raw_q, sq, sizeof sq) == 0) {
                snprintf(url, sizeof url, fmt, sq);
                rc = bs_http_get_json(url, ref, out_json);
            }
        }
    }
    return rc;
}

int bs_space_info(int64_t mid, BsSpaceInfo *out)
{
    if (mid <= 0 || !out) return -1;
    memset(out, 0, sizeof *out);
    char q[128];
    snprintf(q, sizeof q, "mid=%" PRId64 "&platform=web&web_location=1550101", mid);
    char *js = NULL;
    if (space_wbi_get(mid, BS_EP_SPACE_INFO_FMT, q, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_space_info_json(js, out);
    bs_http_free(js);
    return rc;
}

int bs_space_stat(int64_t mid, BsSpaceInfo *out)
{
    if (mid <= 0 || !out) return -1;
    char url[192], ref[128];
    snprintf(url, sizeof url, BS_EP_SPACE_STAT_FMT, (long long)mid);
    snprintf(ref, sizeof ref, BS_REFERER_SPACE_FMT, (long long)mid);
    char *js = NULL;
    if (bs_http_get_json(url, ref, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_space_stat_json(js, out);
    bs_http_free(js);
    return rc;
}

int bs_space_archives(int64_t mid, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more)
{
    if (mid <= 0 || !out || max_n <= 0) return -1;
    int pn = page > 0 ? page : 1, pps = ps > 0 ? ps : 20;
    char q[192];
    snprintf(q, sizeof q,
             "mid=%" PRId64 "&pn=%d&ps=%d&tid=0&order=pubdate&platform=web&web_location=1550101",
             mid, pn, pps);
    char *js = NULL;
    if (space_wbi_get(mid, BS_EP_SPACE_ARCS_FMT, q, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int cnt = bs_parse_space_archives_json(js, pn, pps, out, max_n, has_more);
    bs_http_free(js);
    return cnt;
}

int bs_space_seasons_list(int64_t mid, int page, BsSpaceSeason *out, int max_n)
{
    if (mid <= 0 || !out || max_n <= 0) return -1;
    char url[256], ref[128];
    snprintf(url, sizeof url, BS_EP_SPACE_SEASONS_FMT, (long long)mid, page > 0 ? page : 1);
    snprintf(ref, sizeof ref, BS_REFERER_SPACE_FMT, (long long)mid);
    char *js = NULL;
    if (bs_http_get_json(url, ref, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int cnt = bs_parse_space_seasons_json(js, out, max_n);
    bs_http_free(js);
    return cnt;
}

int bs_space_season_archives(int64_t mid, int64_t id, int is_series, int page,
                             BsSpaceArchive *out, int max_n, int *has_more)
{
    if (mid <= 0 || id <= 0 || !out || max_n <= 0) return -1;
    char url[320], ref[128];
    int pn = page > 0 ? page : 1;
    if (is_series) {
        snprintf(url, sizeof url, BS_EP_SPACE_SERIES_ARCS_FMT, (long long)mid, (long long)id, pn);
    } else {
        snprintf(url, sizeof url, BS_EP_SPACE_SEASON_ARCS_FMT, (long long)mid, (long long)id, pn);
    }
    snprintf(ref, sizeof ref, BS_REFERER_SPACE_FMT, (long long)mid);
    char *js = NULL;
    if (bs_http_get_json(url, ref, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int cnt = bs_parse_season_archives_json(js, pn, 30, out, max_n, has_more);
    bs_http_free(js);
    return cnt;
}

int bs_relation_get(int64_t fid, int *is_followed)
{
    if (fid <= 0 || !is_followed) return -1;
    char url[192], ref[128];
    snprintf(url, sizeof url, BS_EP_RELATION_GET_FMT, (long long)fid);
    snprintf(ref, sizeof ref, BS_REFERER_SPACE_FMT, (long long)fid);
    char *js = NULL;
    if (bs_http_get_json(url, ref, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_up_relation_json(js, is_followed);
    bs_http_free(js);
    return rc;
}

int bs_relation_modify(int64_t fid, int follow)
{
    if (fid <= 0) return -1;
    const char *jct = bs_auth_jct();
    if (!jct || !jct[0]) return -2;
    char form[256], ref[128];
    snprintf(form, sizeof form, "fid=%" PRId64 "&act=%d&re_src=11&csrf=%s",
             fid, follow ? 1 : 2, jct);
    snprintf(ref, sizeof ref, BS_REFERER_SPACE_FMT, (long long)fid);
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_RELATION_MODIFY, ref, form, &js);
    if (rc == 0 && js) {
        int code = 0;
        if (json_lite_get_int(js, "code", &code) == 0 && code != 0) rc = -2;
    }
    if (js) bs_http_free(js);
    return rc;
}

int bs_followings_list(int64_t vmid, int page, int ps, BsFollowingItem *out, int max_n, int *has_more)
{
    if (vmid <= 0 || !out || max_n <= 0) return -1;
    int pn = page > 0 ? page : 1, pps = ps > 0 ? ps : 20;
    char url[256];
    snprintf(url, sizeof url, BS_EP_FOLLOWINGS_FMT, (long long)vmid, pn, pps);
    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int cnt = bs_parse_followings_json(js, pn, pps, out, max_n, has_more);
    bs_http_free(js);
    return cnt;
}

#else

int bs_space_info(int64_t mid, BsSpaceInfo *out) { (void)mid; (void)out; return -1; }
int bs_space_stat(int64_t mid, BsSpaceInfo *out) { (void)mid; (void)out; return -1; }
int bs_space_archives(int64_t mid, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more)
{ (void)mid; (void)page; (void)ps; (void)out; (void)max_n; (void)has_more; return -1; }
int bs_space_seasons_list(int64_t mid, int page, BsSpaceSeason *out, int max_n)
{ (void)mid; (void)page; (void)out; (void)max_n; return -1; }
int bs_space_season_archives(int64_t mid, int64_t id, int is_series, int page,
                             BsSpaceArchive *out, int max_n, int *has_more)
{ (void)mid; (void)id; (void)is_series; (void)page; (void)out; (void)max_n; (void)has_more; return -1; }
int bs_relation_get(int64_t fid, int *is_followed) { (void)fid; (void)is_followed; return -1; }
int bs_relation_modify(int64_t fid, int follow) { (void)fid; (void)follow; return -1; }
int bs_followings_list(int64_t vmid, int page, int ps, BsFollowingItem *out, int max_n, int *has_more)
{ (void)vmid; (void)page; (void)ps; (void)out; (void)max_n; (void)has_more; return -1; }

#endif
