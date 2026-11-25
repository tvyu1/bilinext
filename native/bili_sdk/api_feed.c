#include "bili_sdk/api_feed.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/http.h"
#include "bili_sdk/wbi.h"

#include <stdio.h>

int bs_feed_recommend(int page, char **out_json)
{
    if (!out_json) return -1;
    char query[128], signed_q[384], url[512];
    snprintf(query, sizeof query, "fresh_idx=%d&fresh_type=4&ps=12&version=1", page > 0 ? page : 1);
    if (bs_wbi_sign(query, signed_q, sizeof signed_q) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign(query, signed_q, sizeof signed_q) != 0) {
            return -2;
        }
    }
    snprintf(url, sizeof url, BS_EP_RECOMMEND_FMT, signed_q);
    return bs_http_get_json(url, NULL, out_json);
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
