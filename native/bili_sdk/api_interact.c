#include "bili_sdk/api_interact.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/http.h"

#include <inttypes.h>
#include <stdio.h>

int bs_triple(int64_t aid)
{
    if (aid <= 0) return -1;
    char form[256];
    const char *jct = bs_auth_jct();
    snprintf(form, sizeof form, "aid=%" PRId64 "&csrf=%s", aid, jct ? jct : "");
    char *js = NULL;
    int rc = bs_http_post_json(BS_EP_TRIPLE, NULL, form, &js);
    if (js) bs_http_free(js);
    return rc;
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
    if (js) bs_http_free(js);
    return rc;
}

int bs_comment_replies(int64_t oid, int64_t root, char **out_json)
{
    if (oid <= 0 || !out_json) return -1;
    char url[256];
    snprintf(url, sizeof url, BS_EP_REPLY_FMT, (long long)oid, (long long)(root > 0 ? root : 0));
    return bs_http_get_json(url, NULL, out_json);
}
