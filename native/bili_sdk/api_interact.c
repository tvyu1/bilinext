#include "bili_sdk/api_interact.h"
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

static int parse_bool_field(const char *json, const char *key)
{
    if (!json || !key) return 0;
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') p++;
    if (strncmp(p, "true", 4) == 0) return 1;
    if (*p >= '1' && *p <= '9') return 1;
    return 0;
}

static const char *skip_ws(const char *p)
{
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static const char *match_obj_end(const char *obj, const char *limit)
{
    if (!obj || obj >= limit || *obj != '{') return NULL;
    int depth = 0, in_str = 0;
    for (const char *p = obj; p < limit; ++p) {
        if (in_str) {
            if (*p == '\\' && p + 1 < limit) { ++p; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '{') depth++;
        else if (*p == '}') {
            if (--depth == 0) return p;
        }
    }
    return NULL;
}

int bs_parse_relation_json(const char *json, BsVideoRelation *out)
{
    if (!json || !out) return -1;
    memset(out, 0, sizeof *out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    out->like = parse_bool_field(root, "like");
    json_lite_get_int(root, "coin", &out->coin);
    out->favorite = parse_bool_field(root, "favorite");
    out->attention = parse_bool_field(root, "attention");
    return 0;
}

static const char *find_array_bounds(const char *json, const char *key, const char **out_rb)
{
    if (!json || !key || !out_rb) return NULL;
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return NULL;
    p += strlen(pat);
    p = skip_ws(p);
    if (!p || *p != ':') return NULL;
    p = skip_ws(p + 1);
    if (!p || *p != '[') return NULL;
    int depth = 0, in_str = 0;
    for (const char *q = p; *q; ++q) {
        if (in_str) {
            if (*q == '\\' && q[1]) { ++q; continue; }
            if (*q == '"') in_str = 0;
            continue;
        }
        if (*q == '"') in_str = 1;
        else if (*q == '[') depth++;
        else if (*q == ']') {
            if (--depth == 0) {
                *out_rb = q;
                return p;
            }
        }
    }
    return NULL;
}

static char *dup_sub_obj(const char *key_scope, const char *key, const char *limit)
{
    if (!key_scope || !key) return NULL;
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(key_scope, pat);
    if (!p || (limit && p >= limit)) return NULL;
    p += strlen(pat);
    p = skip_ws(p);
    if (!p || *p != ':') return NULL;
    p = skip_ws(p + 1);
    if (!p || *p != '{') return NULL;
    const char *lim = limit ? limit : (p + strlen(p));
    const char *end = match_obj_end(p, lim);
    if (!end) return NULL;
    size_t n = (size_t)(end - p + 1);
    char *buf = (char *)malloc(n + 1u);
    if (!buf) return NULL;
    memcpy(buf, p, n);
    buf[n] = '\0';
    return buf;
}

int bs_parse_fav_folders_json(const char *json, BsFavFolder *out, int max_n)
{
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return (code < 0) ? code : -2;
    const char *rb = NULL;
    const char *lb = find_array_bounds(json, "list", &rb);
    if (!lb || !rb) return 0;

    int cnt = 0;
    const char *cur = lb + 1;
    while (cur < rb && cnt < max_n) {
        const char *obj = strchr(cur, '{');
        if (!obj || obj >= rb) break;
        const char *end = match_obj_end(obj, rb);
        if (!end) break;

        size_t olen = (size_t)(end - obj + 1);
        char *sub = (char *)malloc(olen + 1u);
        if (!sub) break;
        memcpy(sub, obj, olen);
        sub[olen] = '\0';

        BsFavFolder f;
        memset(&f, 0, sizeof f);
        json_lite_get_i64(sub, "id", &f.id);
        json_lite_get_int(sub, "media_count", &f.media_count);
        json_lite_get_int(sub, "fav_state", &f.fav_state);
        json_lite_get_str(sub, "title", f.title, sizeof f.title);
        free(sub);

        if (f.id > 0) {
            out[cnt++] = f;
        }
        cur = end + 1;
    }
    return cnt;
}

int bs_parse_history_json(const char *json, BsMediaListItem *out, int max_n, BsHistoryCursor *cur_out)
{
    if (!json || !out || max_n <= 0) return -1;
    if (cur_out) memset(cur_out, 0, sizeof *cur_out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return (code < 0) ? code : -2;

    if (cur_out) {
        char *csub = dup_sub_obj(json, "cursor", NULL);
        if (csub) {
            json_lite_get_i64(csub, "max", &cur_out->max_id);
            json_lite_get_i64(csub, "view_at", &cur_out->view_at);
            free(csub);
        }
    }

    const char *rb = NULL;
    const char *lb = find_array_bounds(json, "list", &rb);
    if (!lb || !rb) return 0;

    int cnt = 0;
    const char *cur = lb + 1;
    while (cur < rb && cnt < max_n) {
        const char *obj = strchr(cur, '{');
        if (!obj || obj >= rb) break;
        const char *end = match_obj_end(obj, rb);
        if (!end) break;

        size_t olen = (size_t)(end - obj + 1);
        char *sub = (char *)malloc(olen + 1u);
        if (!sub) break;
        memcpy(sub, obj, olen);
        sub[olen] = '\0';

        BsMediaListItem it;
        memset(&it, 0, sizeof it);
        json_lite_get_str(sub, "title", it.title, sizeof it.title);
        json_lite_get_str(sub, "author_name", it.up, sizeof it.up);
        json_lite_get_int(sub, "duration", &it.dur_s);
        json_lite_get_int(sub, "progress", &it.progress_s);
        if (it.progress_s < 0) it.progress_s = 0;

        char *hsub = dup_sub_obj(sub, "history", sub + olen);
        if (hsub) {
            json_lite_get_str(hsub, "bvid", it.bvid, sizeof it.bvid);
            json_lite_get_i64(hsub, "cid", &it.cid);
            json_lite_get_i64(hsub, "oid", &it.aid);
            free(hsub);
        }
        if (it.bvid[0] == '\0') json_lite_get_str(sub, "bvid", it.bvid, sizeof it.bvid);
        free(sub);

        if (it.bvid[0] != '\0') {
            out[cnt++] = it;
        }
        cur = end + 1;
    }
    if (cur_out) {
        cur_out->has_more = (cnt > 0 && cur_out->max_id > 0) ? 1 : 0;
    }
    return cnt;
}

int bs_parse_media_list_json(const char *json, BsMediaListItem *out, int max_n, int *has_more)
{
    if (!json || !out || max_n <= 0) return -1;
    if (has_more) *has_more = 0;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return (code < 0) ? code : -2;

    if (has_more) {
        *has_more = parse_bool_field(json, "has_more");
    }

    const char *rb = NULL;
    const char *lb = find_array_bounds(json, "medias", &rb);
    if (!lb || !rb) lb = find_array_bounds(json, "list", &rb);
    if (!lb || !rb) return 0;

    int cnt = 0;
    const char *cur = lb + 1;
    while (cur < rb && cnt < max_n) {
        const char *obj = strchr(cur, '{');
        if (!obj || obj >= rb) break;
        const char *end = match_obj_end(obj, rb);
        if (!end) break;

        size_t olen = (size_t)(end - obj + 1);
        char *sub = (char *)malloc(olen + 1u);
        if (!sub) break;
        memcpy(sub, obj, olen);
        sub[olen] = '\0';

        BsMediaListItem it;
        memset(&it, 0, sizeof it);
        json_lite_get_str(sub, "bvid", it.bvid, sizeof it.bvid);
        json_lite_get_str(sub, "title", it.title, sizeof it.title);
        json_lite_get_int(sub, "duration", &it.dur_s);
        json_lite_get_int(sub, "progress", &it.progress_s);
        if (it.progress_s < 0) it.progress_s = 0;
        json_lite_get_i64(sub, "cid", &it.cid);
        if (json_lite_get_i64(sub, "aid", &it.aid) != 0 || it.aid <= 0) {
            json_lite_get_i64(sub, "id", &it.aid);
        }

        char *usub = dup_sub_obj(sub, "owner", sub + olen);
        if (!usub) usub = dup_sub_obj(sub, "upper", sub + olen);
        if (usub) {
            json_lite_get_str(usub, "name", it.up, sizeof it.up);
            free(usub);
        }
        free(sub);

        if (it.bvid[0] != '\0') {
            out[cnt++] = it;
        }
        cur = end + 1;
    }
    return cnt;
}

#ifndef HOST_TEST

static int parse_api_code_and_free(int http_rc, char *js)
{
    if (http_rc != 0) {
        if (js) bs_http_free(js);
        return -1;
    }
    int code = 0;
    if (js) {
        json_lite_get_int(js, "code", &code);
        bs_http_free(js);
    }
    if (code == 0) return 0;
    return (code < 0) ? code : -2;
}

int bs_triple(int64_t aid)
{
    if (aid <= 0) return -1;
    char form[256];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form,
             "aid=%" PRId64 "&eab_x=2&ramval=0&source=web_normal&ga=1&spmid=333.788.0.0&csrf=%s",
             aid, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_TRIPLE, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

int bs_fav_add(int64_t aid, int64_t folder_id)
{
    return bs_fav_deal(aid, folder_id, 0);
}

int bs_fav_deal(int64_t aid, int64_t add_media_id, int64_t del_media_id)
{
    if (aid <= 0 || (add_media_id <= 0 && del_media_id <= 0)) return -1;
    char add_s[32] = { 0 }, del_s[32] = { 0 }, form[320];
    if (add_media_id > 0) snprintf(add_s, sizeof add_s, "%" PRId64, add_media_id);
    if (del_media_id > 0) snprintf(del_s, sizeof del_s, "%" PRId64, del_media_id);
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form,
             "resources=%" PRId64 ":2&add_media_ids=%s&del_media_ids=%s&csrf=%s",
             aid, add_s, del_s, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_FAV_BATCH_DEAL, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

int bs_like_video(int64_t aid, int like)
{
    if (aid <= 0) return -1;
    char form[192];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "aid=%" PRId64 "&like=%d&csrf=%s",
             aid, like ? 1 : 2, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_LIKE_WEB, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

int bs_coin_video(int64_t aid, int multiply, int select_like)
{
    if (aid <= 0) return -1;
    int mul = (multiply == 2) ? 2 : 1;
    char form[192];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "aid=%" PRId64 "&multiply=%d&select_like=%d&csrf=%s",
             aid, mul, select_like ? 1 : 0, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_COIN_WEB, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

int bs_video_relation_cancel(int64_t aid, const char *bvid, BsVideoRelation *out,
                             const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!out || (aid <= 0 && (!bvid || !bvid[0]))) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_RELATION_FMT, (long long)(aid > 0 ? aid : 0), bvid ? bvid : "");
    char *js = NULL;
    if (bs_http_get_json_cancel(url, NULL, &js, gen_ptr, expected_gen) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_relation_json(js, out);
    bs_http_free(js);
    return rc;
}

int bs_video_relation(int64_t aid, const char *bvid, BsVideoRelation *out)
{
    return bs_video_relation_cancel(aid, bvid, out, NULL, 0);
}

int bs_comment_replies(int64_t oid, int64_t root, char **out_json)
{
    if (oid <= 0 || !out_json) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_REPLY_FMT, (long long)oid, (long long)(root > 0 ? root : 0));
    return bs_http_get_json(url, NULL, out_json);
}

int bs_comment_page_cancel(int64_t oid, int page, int ps, int sort_hot, char **out_json,
                           const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (oid <= 0 || !out_json) return -1;
    int pn = page > 0 ? page : 1;
    int pss = (ps > 0 && ps <= 30) ? ps : 20;
    char url[256];
    if (bs_auth_is_login()) {
        snprintf(url, sizeof url, BS_EP_REPLY_PAGE_FMT,
                 (long long)oid, pn, pss, sort_hot ? 2 : 0);
    } else {
        snprintf(url, sizeof url, BS_EP_REPLY_MAIN_FMT,
                 (long long)oid, sort_hot ? 3 : 2, pn - 1, pss);
    }
    return bs_http_get_json_cancel(url, NULL, out_json, gen_ptr, expected_gen);
}

int bs_comment_page(int64_t oid, int page, int ps, int sort_hot, char **out_json)
{
    return bs_comment_page_cancel(oid, page, ps, sort_hot, out_json, NULL, 0);
}

int bs_comment_sub(int64_t oid, int64_t root_rpid, int page, int ps, char **out_json)
{
    if (oid <= 0 || root_rpid <= 0 || !out_json) return -1;
    int pn = page > 0 ? page : 1;
    int pss = (ps > 0 && ps <= 30) ? ps : 20;
    char url[256];
    snprintf(url, sizeof url, BS_EP_REPLY_SUB_FMT,
             (long long)oid, (long long)root_rpid, pn, pss);
    return bs_http_get_json(url, NULL, out_json);
}

int bs_fav_folders_all(int64_t up_mid, int64_t rid, BsFavFolder *out, int max_n)
{
    if (up_mid <= 0 || !out || max_n <= 0) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_FAV_FOLDERS_ALL_FMT, (long long)up_mid, (long long)(rid > 0 ? rid : 0));
    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int n = bs_parse_fav_folders_json(js, out, max_n);
    bs_http_free(js);
    return n;
}

int bs_fav_folder_videos(int64_t media_id, int page, int ps, char **out_json)
{
    if (media_id <= 0 || !out_json) return -1;
    int pn = page > 0 ? page : 1;
    int pss = (ps > 0 && ps <= 30) ? ps : 20;
    char url[256];
    snprintf(url, sizeof url, BS_EP_FAV_RESOURCE_LIST_FMT, (long long)media_id, pn, pss);
    return bs_http_get_json(url, NULL, out_json);
}

int bs_history_list(int64_t max_id, int64_t view_at, int ps, char **out_json)
{
    if (!out_json) return -1;
    int pss = (ps > 0 && ps <= 30) ? ps : 20;
    char url[256];
    snprintf(url, sizeof url, BS_EP_HISTORY_CURSOR_FMT,
             pss, (long long)(max_id > 0 ? max_id : 0), (long long)(view_at > 0 ? view_at : 0));
    return bs_http_get_json(url, NULL, out_json);
}

int bs_toview_list(int page, int ps, char **out_json)
{
    if (!out_json) return -1;
    int pn = page > 0 ? page : 1;
    int pss = (ps > 0 && ps <= 30) ? ps : 20;
    char q[160], sq[512], url[640];
    snprintf(q, sizeof q, "pn=%d&ps=%d&viewed=0&asc=false&need_split=true&web_location=333.881", pn, pss);
    if (bs_wbi_sign(q, sq, sizeof sq) != 0) return -2;
    snprintf(url, sizeof url, BS_EP_TOVIEW_WBI_FMT, sq);
    int rc = bs_http_get_json(url, NULL, out_json);
    if (rc == 0 && *out_json) {
        int code = 0;
        if (json_lite_get_int(*out_json, "code", &code) == 0 && (code == -352 || code == -412)) {
            bs_http_free(*out_json);
            *out_json = NULL;
            bs_auth_refresh_buvid(1);
            if (bs_wbi_refresh_keys(1) == 0 && bs_wbi_sign(q, sq, sizeof sq) == 0) {
                snprintf(url, sizeof url, BS_EP_TOVIEW_WBI_FMT, sq);
                rc = bs_http_get_json(url, NULL, out_json);
            }
        }
    }
    return rc;
}

int bs_toview_add(int64_t aid, const char *bvid)
{
    if (aid <= 0 && (!bvid || !bvid[0])) return -1;
    char form[192];
    const char *jct = bs_auth_jct();
    if (aid > 0) {
        snprintf(form, sizeof form, "aid=%" PRId64 "&csrf=%s", aid, jct ? jct : "");
    } else {
        snprintf(form, sizeof form, "bvid=%s&csrf=%s", bvid, jct ? jct : "");
    }
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_TOVIEW_ADD, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

int bs_toview_del(int64_t aid)
{
    if (aid <= 0) return -1;
    char form[192];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "resources=%" PRId64 "&csrf=%s", aid, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_TOVIEW_DELS, NULL, form, &js);
    int prc = parse_api_code_and_free(rc, js);
    if (prc == 0) return 0;

    snprintf(form, sizeof form, "aid=%" PRId64 "&csrf=%s", aid, jct ? jct : "");
    js = NULL;
    rc = bs_http_post_json(BS_EP_TOVIEW_DEL, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

#endif /* HOST_TEST */
