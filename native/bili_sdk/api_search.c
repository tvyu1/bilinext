#include "bili_sdk/api_search.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/wbi.h"
#include "common/json_lite.h"

#ifndef HOST_TEST
#include "bili_sdk/http.h"
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_alnum_c(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int parse_dur_mmss(const char *s)
{
    if (!s || !s[0]) return 0;
    int total = 0, cur = 0;
    for (const char *p = s; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            cur = cur * 10 + (*p - '0');
        } else if (*p == ':') {
            total = (total + cur) * 60;
            cur = 0;
        }
    }
    return total + cur;
}

int bs_parse_direct_id(const char *input, BsDirectTarget *out)
{
    if (!input || !out) return -1;
    memset(out, 0, sizeof *out);

    while (*input && (*input == ' ' || *input == '\t' || *input == '\r' || *input == '\n')) input++;
    size_t len = strlen(input);
    while (len > 0 && (input[len - 1] == ' ' || input[len - 1] == '\t' ||
                       input[len - 1] == '\r' || input[len - 1] == '\n')) {
        len--;
    }
    if (len < 3 || len > 30) return 0;

    if ((input[0] == 'B' || input[0] == 'b') && (input[1] == 'V' || input[1] == 'v') && len == 12) {
        for (size_t i = 2; i < 12; ++i) {
            if (!is_alnum_c(input[i])) return 0;
        }
        out->kind = BS_DIRECT_BVID;
        snprintf(out->bvid, sizeof out->bvid, "BV%.*s", 10, input + 2);
        return 1;
    }

    int kind = BS_DIRECT_NONE;
    if ((input[0] == 'a' || input[0] == 'A') && (input[1] == 'v' || input[1] == 'V')) kind = BS_DIRECT_AID;
    else if ((input[0] == 's' || input[0] == 'S') && (input[1] == 's' || input[1] == 'S')) kind = BS_DIRECT_SS;
    else if ((input[0] == 'e' || input[0] == 'E') && (input[1] == 'p' || input[1] == 'P')) kind = BS_DIRECT_EP;
    if (kind == BS_DIRECT_NONE) return 0;

    int64_t val = 0;
    for (size_t i = 2; i < len; ++i) {
        if (input[i] < '0' || input[i] > '9') return 0;
        val = val * 10 + (input[i] - '0');
    }
    if (val <= 0) return 0;
    out->kind = kind;
    out->id = val;
    return 1;
}

int bs_parse_trending_json(const char *json, BsSearchTerm *out, int max_n)
{
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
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

        BsSearchTerm *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_str(sub, "keyword", it->keyword, sizeof it->keyword);
        json_unescape_utf8(it->keyword);
        json_lite_get_str(sub, "show_name", it->show_name, sizeof it->show_name);
        json_unescape_utf8(it->show_name);
        if (!it->show_name[0]) snprintf(it->show_name, sizeof it->show_name, "%s", it->keyword);
        if (!it->keyword[0]) snprintf(it->keyword, sizeof it->keyword, "%s", it->show_name);
        free(sub);

        if (it->keyword[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

int bs_parse_default_json(const char *json, BsSearchTerm *out)
{
    if (!json || !out) return -1;
    memset(out, 0, sizeof *out);
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;
    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    json_lite_get_str(root, "name", out->keyword, sizeof out->keyword);
    json_unescape_utf8(out->keyword);
    json_lite_get_str(root, "show_name", out->show_name, sizeof out->show_name);
    json_unescape_utf8(out->show_name);
    if (!out->show_name[0]) snprintf(out->show_name, sizeof out->show_name, "%s", out->keyword);
    if (!out->keyword[0]) snprintf(out->keyword, sizeof out->keyword, "%s", out->show_name);
    return out->keyword[0] ? 0 : -1;
}

int bs_parse_suggest_json(const char *json, BsSearchTerm *out, int max_n)
{
    if (!json || !out || max_n <= 0) return -1;
    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) return -2;

    const char *res = strstr(json, "\"result\"");
    const char *root = res ? res : json;
    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "tag", &rb);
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

        BsSearchTerm *it = &out[cnt];
        memset(it, 0, sizeof *it);
        json_lite_get_str(sub, "value", it->keyword, sizeof it->keyword);
        json_unescape_utf8(it->keyword);
        json_strip_html(it->keyword);
        json_lite_get_str(sub, "name", it->show_name, sizeof it->show_name);
        json_unescape_utf8(it->show_name);
        json_strip_html(it->show_name);
        if (!it->keyword[0]) snprintf(it->keyword, sizeof it->keyword, "%s", it->show_name);
        if (!it->show_name[0]) snprintf(it->show_name, sizeof it->show_name, "%s", it->keyword);
        free(sub);

        if (it->keyword[0]) cnt++;
        cur = end + 1;
    }
    return cnt;
}

int bs_parse_search_type_json(const char *json, int search_kind, BsSearchResultItem *out,
                              int max_n, int *has_more, char *err, int err_cap)
{
    if (has_more) *has_more = 0;
    if (err && err_cap > 0) err[0] = '\0';
    if (!json || !out || max_n <= 0) return -1;

    int code = 0;
    if (json_lite_get_int(json, "code", &code) == 0 && code != 0) {
        if (err && err_cap > 0) snprintf(err, (size_t)err_cap, "API_CODE_%d", code);
        return -2;
    }

    const char *dp = strstr(json, "\"data\"");
    const char *root = dp ? dp : json;
    char vv[32] = { 0 };
    if (json_lite_get_str(root, "v_voucher", vv, sizeof vv) == 0 && vv[0]) {
        if (err && err_cap > 0) snprintf(err, (size_t)err_cap, "风控拦截，请稍后重试");
        return -2;
    }

    int page = 1, num_pages = 1;
    json_lite_get_int(root, "page", &page);
    json_lite_get_int(root, "numPages", &num_pages);
    if (has_more) *has_more = (page < num_pages) ? 1 : 0;

    const char *rb = NULL;
    const char *lb = json_find_array_bounds(root, "result", &rb);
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

        BsSearchResultItem *it = &out[cnt];
        memset(it, 0, sizeof *it);
        it->kind = search_kind;

        if (search_kind == BS_SEARCH_TYPE_VIDEO) {
            json_lite_get_str(sub, "bvid", it->bvid, sizeof it->bvid);
            json_lite_get_i64(sub, "aid", &it->aid);
            json_lite_get_i64(sub, "mid", &it->mid);
            json_lite_get_str(sub, "title", it->title, sizeof it->title);
            json_unescape_utf8(it->title);
            json_strip_html(it->title);
            json_lite_get_str(sub, "author", it->subtitle, sizeof it->subtitle);
            json_unescape_utf8(it->subtitle);
            json_lite_get_str(sub, "duration", it->badge, sizeof it->badge);
            it->dur_s = parse_dur_mmss(it->badge);
            json_lite_get_i64(sub, "play", &it->stat_num);
            json_lite_get_str(sub, "pic", it->cover, sizeof it->cover);
            json_unescape_utf8(it->cover);
        } else if (search_kind == BS_SEARCH_TYPE_UP) {
            json_lite_get_i64(sub, "mid", &it->mid);
            json_lite_get_str(sub, "uname", it->title, sizeof it->title);
            json_unescape_utf8(it->title);
            json_strip_html(it->title);
            json_lite_get_str(sub, "usign", it->subtitle, sizeof it->subtitle);
            json_unescape_utf8(it->subtitle);
            json_lite_get_i64(sub, "fans", &it->stat_num);
            json_lite_get_int(sub, "videos", &it->sub_num);
            json_lite_get_str(sub, "upic", it->cover, sizeof it->cover);
            json_unescape_utf8(it->cover);
            snprintf(it->badge, sizeof it->badge, "%d投稿", it->sub_num);
        } else {
            json_lite_get_i64(sub, "season_id", &it->season_id);
            json_lite_get_int(sub, "media_type", &it->sub_num);
            json_lite_get_str(sub, "title", it->title, sizeof it->title);
            json_unescape_utf8(it->title);
            json_strip_html(it->title);
            char areas[32] = { 0 }, styles[48] = { 0 };
            json_lite_get_str(sub, "areas", areas, sizeof areas);
            json_unescape_utf8(areas);
            json_lite_get_str(sub, "styles", styles, sizeof styles);
            json_unescape_utf8(styles);
            double score = 0.0;
            const char *ms = strstr(sub, "\"media_score\"");
            if (ms) json_lite_get_double(ms, "score", &score);
            if (score > 0.1) {
                snprintf(it->subtitle, sizeof it->subtitle, "%.1f分 %s %s", score, areas, styles);
            } else {
                snprintf(it->subtitle, sizeof it->subtitle, "%s %s", areas, styles);
            }
            json_lite_get_str(sub, "index_show", it->badge, sizeof it->badge);
            json_unescape_utf8(it->badge);
            json_lite_get_str(sub, "cover", it->cover, sizeof it->cover);
            json_unescape_utf8(it->cover);
        }

        free(sub);
        int valid = (search_kind == BS_SEARCH_TYPE_VIDEO && it->bvid[0]) ||
                    (search_kind == BS_SEARCH_TYPE_UP && it->mid > 0) ||
                    ((search_kind == BS_SEARCH_TYPE_BANGUMI || search_kind == BS_SEARCH_TYPE_FT) && it->season_id > 0);
        if (valid) cnt++;
        cur = end + 1;
    }
    return cnt;
}

#ifndef HOST_TEST

static const char *search_type_name(int kind)
{
    switch (kind) {
    case BS_SEARCH_TYPE_UP:      return "bili_user";
    case BS_SEARCH_TYPE_BANGUMI: return "media_bangumi";
    case BS_SEARCH_TYPE_FT:      return "media_ft";
    default:                     return "video";
    }
}

int bs_search(const char *keyword, int page, char **out_json)
{
    if (!keyword || !keyword[0] || !out_json) return -1;
    char enc[256], query[384], signed_q[640], url[768];
    json_url_encode(keyword, enc, sizeof enc);
    snprintf(query, sizeof query, "keyword=%s&page=%d", enc, page > 0 ? page : 1);
    if (bs_wbi_sign(query, signed_q, sizeof signed_q) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign(query, signed_q, sizeof signed_q) != 0) {
            return -2;
        }
    }
    snprintf(url, sizeof url, BS_EP_SEARCH_FMT, signed_q);
    return bs_http_get_json(url, BS_REFERER_SEARCH, out_json);
}

int bs_search_trending(BsSearchTerm *out, int max_n)
{
    if (!out || max_n <= 0) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_SEARCH_TRENDING_FMT, max_n > 20 ? 20 : max_n);
    char *js = NULL;
    if (bs_http_get_json(url, BS_REFERER_SEARCH, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int n = bs_parse_trending_json(js, out, max_n);
    bs_http_free(js);
    return n;
}

int bs_search_default(BsSearchTerm *out)
{
    if (!out) return -1;
    char sq[384], url[512];
    if (bs_wbi_sign("web_location=333.1365", sq, sizeof sq) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign("web_location=333.1365", sq, sizeof sq) != 0) return -2;
    }
    snprintf(url, sizeof url, BS_EP_SEARCH_DEFAULT_FMT, sq);
    char *js = NULL;
    if (bs_http_get_json(url, BS_REFERER_SEARCH, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int rc = bs_parse_default_json(js, out);
    bs_http_free(js);
    return rc;
}

int bs_search_suggest(const char *term, BsSearchTerm *out, int max_n)
{
    if (!term || !term[0] || !out || max_n <= 0) return -1;
    char enc[256], query[384], sq[640], url[896];
    json_url_encode(term, enc, sizeof enc);
    snprintf(query, sizeof query, "term=%s&highlight=0&spmid=333.1365&web_location=333.1365", enc);

    int n = -1;
    if (bs_wbi_sign(query, sq, sizeof sq) == 0) {
        snprintf(url, sizeof url, BS_EP_SEARCH_SUGGEST_FMT, sq);
        char *js = NULL;
        if (bs_http_get_json(url, BS_REFERER_SEARCH, &js) == 0 && js) {
            n = bs_parse_suggest_json(js, out, max_n);
            bs_http_free(js);
        }
    }
    if (n <= 0) {
        snprintf(url, sizeof url, BS_EP_SEARCH_SUGGEST_FB_FMT, enc);
        char *js = NULL;
        if (bs_http_get_json(url, BS_REFERER_SEARCH, &js) == 0 && js) {
            int fn = bs_parse_suggest_json(js, out, max_n);
            bs_http_free(js);
            if (fn > 0) n = fn;
        }
    }
    return n;
}

int bs_search_type(int search_kind, const char *keyword, const char *order, int page,
                   BsSearchResultItem *out, int max_n, int *has_more, char *err, int err_cap)
{
    if (!keyword || !keyword[0] || !out || max_n <= 0) return -1;
    const char *st = search_type_name(search_kind);
    char enc[256], query[512], sq[768], url[1024];
    json_url_encode(keyword, enc, sizeof enc);
    if (order && order[0] && search_kind == BS_SEARCH_TYPE_VIDEO) {
        snprintf(query, sizeof query,
                 "search_type=%s&keyword=%s&order=%s&page=%d&page_size=20&platform=pc&web_location=1430654",
                 st, enc, order, page > 0 ? page : 1);
    } else {
        snprintf(query, sizeof query,
                 "search_type=%s&keyword=%s&page=%d&page_size=20&platform=pc&web_location=1430654",
                 st, enc, page > 0 ? page : 1);
    }

    char *js = NULL;
    if (bs_wbi_sign(query, sq, sizeof sq) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign(query, sq, sizeof sq) != 0) return -2;
    }
    snprintf(url, sizeof url, BS_EP_SEARCH_TYPE_FMT, sq);
    if (bs_http_get_json(url, BS_REFERER_SEARCH, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }
    int code = 0;
    if (json_lite_get_int(js, "code", &code) == 0 && (code == -352 || code == -412)) {
        bs_http_free(js);
        js = NULL;
        if (bs_wbi_refresh_keys(1) == 0 && bs_wbi_sign(query, sq, sizeof sq) == 0) {
            snprintf(url, sizeof url, BS_EP_SEARCH_TYPE_FMT, sq);
            if (bs_http_get_json(url, BS_REFERER_SEARCH, &js) != 0) js = NULL;
        }
    }
    if (!js) return -1;
    int cnt = bs_parse_search_type_json(js, search_kind, out, max_n, has_more, err, err_cap);
    bs_http_free(js);
    return cnt;
}

#else

int bs_search(const char *keyword, int page, char **out_json) { (void)keyword; (void)page; (void)out_json; return -1; }
int bs_search_trending(BsSearchTerm *out, int max_n) { (void)out; (void)max_n; return -1; }
int bs_search_default(BsSearchTerm *out) { (void)out; return -1; }
int bs_search_suggest(const char *term, BsSearchTerm *out, int max_n) { (void)term; (void)out; (void)max_n; return -1; }
int bs_search_type(int search_kind, const char *keyword, const char *order, int page,
                   BsSearchResultItem *out, int max_n, int *has_more, char *err, int err_cap)
{ (void)search_kind; (void)keyword; (void)order; (void)page; (void)out; (void)max_n; (void)has_more; (void)err; (void)err_cap; return -1; }

#endif
