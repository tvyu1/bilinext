#include "bili_sdk/http.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/auth_qr.h"

#include <curl/curl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define BS_HTTP_TIMEOUT_S  10L
#define BS_HTTP_CONNECT_MS 3000L
#define BS_HTTP_MAX_BODY   (4 * 1024 * 1024)

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    int oom;
} MemBuf;

static pthread_once_t g_http_once = PTHREAD_ONCE_INIT;

static void init_curl(void)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

static size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    MemBuf *m = (MemBuf *)userdata;
    size_t add = size * nmemb;
    if (!m || add == 0) return 0;
    if (m->len + add + 1 > BS_HTTP_MAX_BODY) {
        m->oom = 1;
        return 0;
    }
    if (m->len + add + 1 > m->cap) {
        size_t ncap = m->cap ? m->cap * 2 : 4096;
        while (ncap < m->len + add + 1) ncap *= 2;
        char *nb = (char *)realloc(m->buf, ncap);
        if (!nb) {
            m->oom = 1;
            return 0;
        }
        m->buf = nb;
        m->cap = ncap;
    }
    memcpy(m->buf + m->len, ptr, add);
    m->len += add;
    m->buf[m->len] = '\0';
    return add;
}

static int is_json_body(const char *s, size_t len)
{
    size_t i = 0;
    while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
    if (i >= len) return 0;
    return (s[i] == '{' || s[i] == '[');
}

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} HdrBuf;

static int ascii_ci_prefix(const char *s, size_t n, const char *pre)
{
    size_t plen = strlen(pre);
    if (n < plen) return 0;
    for (size_t i = 0; i < plen; ++i) {
        char a = s[i];
        char b = pre[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static size_t cookie_hdr_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    HdrBuf *hb = (HdrBuf *)userdata;
    size_t add = size * nmemb;
    if (hb && hb->buf && hb->cap > 1 && ascii_ci_prefix(ptr, add, "set-cookie:")) {
        const char *v = ptr + 11;
        size_t vlen = add - 11;
        while (vlen > 0 && (*v == ' ' || *v == '\t')) { v++; vlen--; }
        while (vlen > 0 && (v[vlen - 1] == '\r' || v[vlen - 1] == '\n')) vlen--;
        if (vlen > 0 && hb->len + vlen + 2 < hb->cap) {
            if (hb->len > 0) hb->buf[hb->len++] = '\n';
            memcpy(hb->buf + hb->len, v, vlen);
            hb->len += vlen;
            hb->buf[hb->len] = '\0';
        }
    }
    return add;
}

typedef struct {
    const uint32_t *gen_ptr;
    uint32_t expected;
} HttpCancelCtx;

static int http_xfer_cancel_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                               curl_off_t ultotal, curl_off_t ulnow)
{
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    const HttpCancelCtx *ctx = (const HttpCancelCtx *)clientp;
    if (ctx && ctx->gen_ptr &&
        __atomic_load_n(ctx->gen_ptr, __ATOMIC_ACQUIRE) != ctx->expected) {
        return 1;
    }
    return 0;
}

static int perform_req_ex(const char *url, const char *referer, const char *post_body, int is_json_req,
                          char **out, char *cookie_hdrs, size_t cookie_cap,
                          const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!url || !url[0] || !out) return -1;
    *out = NULL;
    if (cookie_hdrs && cookie_cap > 0) cookie_hdrs[0] = '\0';
    if (gen_ptr && __atomic_load_n(gen_ptr, __ATOMIC_ACQUIRE) != expected_gen) return -2;
    pthread_once(&g_http_once, init_curl);

    CURL *curl = curl_easy_init();
    if (!curl) return -5;

    MemBuf mem = { NULL, 0, 0, 0 };
    HdrBuf hbuf = { cookie_hdrs, 0, cookie_cap };
    HttpCancelCtx cctx = { gen_ptr, expected_gen };
    struct curl_slist *hdr = NULL;
    char ref_hdr[512];
    snprintf(ref_hdr, sizeof ref_hdr, "Referer: %s", (referer && referer[0]) ? referer : BS_REFERER_DEFAULT);
    hdr = curl_slist_append(hdr, ref_hdr);
    hdr = curl_slist_append(hdr, "User-Agent: " BS_USER_AGENT);
    if (is_json_req) {
        hdr = curl_slist_append(hdr, "Content-Type: application/json");
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdr);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, BS_HTTP_CONNECT_MS);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, BS_HTTP_TIMEOUT_S);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &mem);
    if (cookie_hdrs && cookie_cap > 1) {
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, cookie_hdr_cb);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &hbuf);
    }
    if (gen_ptr) {
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, http_xfer_cancel_cb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &cctx);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    }

    char ck[1536];
    if (bs_auth_copy_cookie(ck, sizeof ck) == 0) {
        curl_easy_setopt(curl, CURLOPT_COOKIE, ck);
    }
    if (post_body) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post_body);
    }

    CURLcode rc = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);

    curl_slist_free_all(hdr);
    curl_easy_cleanup(curl);

    if (mem.oom) {
        free(mem.buf);
        return -5;
    }
    if (rc != CURLE_OK) {
        free(mem.buf);
        return -2;
    }
    if (code >= 400) {
        free(mem.buf);
        return -3;
    }
    if (!mem.buf || !is_json_body(mem.buf, mem.len)) {
        free(mem.buf);
        return -4;
    }

    *out = mem.buf;
    return 0;
}

int bs_http_get_json(const char *url, const char *referer, char **out)
{
    return perform_req_ex(url, referer, NULL, 0, out, NULL, 0, NULL, 0);
}

int bs_http_get_json_cancel(const char *url, const char *referer, char **out,
                            const uint32_t *gen_ptr, uint32_t expected_gen)
{
    return perform_req_ex(url, referer, NULL, 0, out, NULL, 0, gen_ptr, expected_gen);
}

int bs_http_get_json_cookies(const char *url, const char *referer, char **out,
                             char *cookie_hdrs, size_t cookie_cap)
{
    return perform_req_ex(url, referer, NULL, 0, out, cookie_hdrs, cookie_cap, NULL, 0);
}

int bs_http_post_json(const char *url, const char *referer, const char *form, char **out)
{
    if (!form) return -1;
    return perform_req_ex(url, referer, form, 0, out, NULL, 0, NULL, 0);
}

int bs_http_post_json_body(const char *url, const char *referer, const char *json_body, char **out)
{
    if (!json_body) return -1;
    return perform_req_ex(url, referer, json_body, 1, out, NULL, 0, NULL, 0);
}

int bs_http_get_bytes_cancel(const char *url, const char *referer, uint8_t **out, size_t *out_len,
                             const uint32_t *gen_ptr, uint32_t expected_gen)
{
    if (!url || !url[0] || !out || !out_len) return -1;
    *out = NULL;
    *out_len = 0;
    if (gen_ptr && __atomic_load_n(gen_ptr, __ATOMIC_ACQUIRE) != expected_gen) return -2;
    pthread_once(&g_http_once, init_curl);

    CURL *curl = curl_easy_init();
    if (!curl) return -5;

    MemBuf mem = { NULL, 0, 0, 0 };
    HttpCancelCtx cctx = { gen_ptr, expected_gen };
    struct curl_slist *hdr = NULL;
    char ref_hdr[512];
    snprintf(ref_hdr, sizeof ref_hdr, "Referer: %s", (referer && referer[0]) ? referer : BS_REFERER_DEFAULT);
    hdr = curl_slist_append(hdr, ref_hdr);
    hdr = curl_slist_append(hdr, "User-Agent: " BS_USER_AGENT);

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdr);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, BS_HTTP_CONNECT_MS);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &mem);
    if (gen_ptr) {
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, http_xfer_cancel_cb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &cctx);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    }

    CURLcode rc = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(hdr);
    curl_easy_cleanup(curl);

    if (mem.oom || rc != CURLE_OK || code >= 400 || !mem.buf || mem.len == 0) {
        free(mem.buf);
        return (rc != CURLE_OK) ? -2 : (code >= 400 ? -3 : -5);
    }
    *out = (uint8_t *)mem.buf;
    *out_len = mem.len;
    return 0;
}

int bs_http_get_bytes(const char *url, const char *referer, uint8_t **out, size_t *out_len)
{
    return bs_http_get_bytes_cancel(url, referer, out, out_len, NULL, 0);
}

void bs_http_free(char *p)
{
    free(p);
}
