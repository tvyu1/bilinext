#include "bili_sdk/api_interact.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/http.h"
#include "common/json_lite.h"

#include <inttypes.h>
#include <stdio.h>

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
    if (aid <= 0 || folder_id <= 0) return -1;
    char form[256];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "rid=%" PRId64 "&type=2&add_media_ids=%" PRId64 "&csrf=%s",
             aid, folder_id, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_FAV_ADD, NULL, form, &js);
    return parse_api_code_and_free(rc, js);
}

int bs_comment_replies(int64_t oid, int64_t root, char **out_json)
{
    if (oid <= 0 || !out_json) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_REPLY_FMT, (long long)oid, (long long)(root > 0 ? root : 0));
    return bs_http_get_json(url, NULL, out_json);
}
