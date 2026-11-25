#include "bili_sdk/api_search.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/http.h"
#include "bili_sdk/wbi.h"

#include <stdio.h>

static void url_encode(const char *in, char *out, int cap)
{
    static const char hex[] = "0123456789ABCDEF";
    int pos = 0;
    for (int i = 0; in[i] && pos < cap - 4; ++i) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out[pos++] = (char)c;
        } else {
            out[pos++] = '%';
            out[pos++] = hex[(c >> 4) & 0xF];
            out[pos++] = hex[c & 0xF];
        }
    }
    out[pos] = '\0';
}

int bs_search(const char *keyword, int page, char **out_json)
{
    if (!keyword || !keyword[0] || !out_json) return -1;
    char enc[256], query[384], signed_q[640], url[768];
    url_encode(keyword, enc, sizeof enc);
    snprintf(query, sizeof query, "keyword=%s&page=%d", enc, page > 0 ? page : 1);
    if (bs_wbi_sign(query, signed_q, sizeof signed_q) != 0) {
        if (bs_wbi_refresh_keys(1) != 0 || bs_wbi_sign(query, signed_q, sizeof signed_q) != 0) {
            return -2;
        }
    }
    snprintf(url, sizeof url, BS_EP_SEARCH_FMT, signed_q);
    return bs_http_get_json(url, NULL, out_json);
}
