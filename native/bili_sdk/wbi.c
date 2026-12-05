#include "bili_sdk/wbi.h"
#include "bili_sdk/api_endpoints.h"
#include "common/json_lite.h"
#include "common/log_util.h"

#ifndef HOST_TEST
#include "bili_sdk/http.h"
#endif

#include <openssl/evp.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define WBI_TTL_MS (4LL * 3600LL * 1000LL)

static const uint8_t k_mix[64] = {
    46, 47, 18,  2, 53,  8, 23, 32, 15, 50, 10, 31, 58,  3, 45, 35,
    27, 43,  5, 49, 33,  9, 42, 19, 29, 28, 14, 39, 12, 38, 41, 13,
    37, 48,  7, 16, 24, 55, 40, 61, 26, 17,  0,  1, 60, 51, 30,  4,
    22, 25, 54, 21, 56, 59,  6, 63, 57, 62, 11, 36, 20, 34, 44, 52
};

static pthread_mutex_t g_wbi_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_img_key[64] = { 0 };
static char g_sub_key[64] = { 0 };
static int  g_key_day = -1;
static int64_t g_key_mono_ms = 0;

static void wbi_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static int64_t wbi_mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static int wbi_utc_today(void)
{
    time_t now = time(NULL);
    struct tm tmv;
    gmtime_r(&now, &tmv);
    return (tmv.tm_year + 1900) * 1000 + tmv.tm_yday;
}

const uint8_t *bs_wbi_mix_table(void)
{
    return k_mix;
}

void bs_wbi_set_keys(const char *img_key, const char *sub_key)
{
    int today = wbi_utc_today();
    int64_t now_ms = wbi_mono_ms();
    pthread_mutex_lock(&g_wbi_mu);
    if (img_key && img_key[0]) snprintf(g_img_key, sizeof g_img_key, "%s", img_key);
    else g_img_key[0] = '\0';
    if (sub_key && sub_key[0]) snprintf(g_sub_key, sizeof g_sub_key, "%s", sub_key);
    else g_sub_key[0] = '\0';
    if (g_img_key[0] && g_sub_key[0]) {
        g_key_day = today;
        g_key_mono_ms = now_ms;
    } else {
        g_key_day = -1;
        g_key_mono_ms = 0;
    }
    pthread_mutex_unlock(&g_wbi_mu);
}

int bs_wbi_keys_expired(int today, int64_t now_mono_ms)
{
    int expired = 0;
    pthread_mutex_lock(&g_wbi_mu);
    if (!g_img_key[0] || !g_sub_key[0]) {
        expired = 1;
    } else if (g_key_day >= 0 && g_key_day != today) {
        expired = 1;
    } else if (g_key_mono_ms > 0 && now_mono_ms > g_key_mono_ms &&
               (now_mono_ms - g_key_mono_ms) >= WBI_TTL_MS) {
        expired = 2; /* 单调时钟超 4 小时，需强制远端刷新 */
    }
    pthread_mutex_unlock(&g_wbi_mu);
    return expired;
}

static void mixin_key(const char *img, const char *sub, char out[33])
{
    char raw[128];
    snprintf(raw, sizeof raw, "%s%s", img, sub);
    size_t rlen = strlen(raw);
    for (int i = 0; i < 32; ++i) {
        out[i] = (k_mix[i] < rlen) ? raw[k_mix[i]] : '0';
    }
    out[32] = '\0';
}

static int cmp_str_ptr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void build_sorted_for_hash(const char *query, int64_t wts, char *out, size_t cap)
{
    char copy[1024];
    snprintf(copy, sizeof copy, "%s", query ? query : "");
    char wts_kv[48];
    snprintf(wts_kv, sizeof wts_kv, "wts=%" PRId64, wts);

    const char *parts[32];
    int n = 0;
    char *p = copy;
    while (p && *p && n < 31) {
        char *amp = strchr(p, '&');
        if (amp) *amp = '\0';
        if (*p) parts[n++] = p;
        if (!amp) break;
        p = amp + 1;
    }
    parts[n++] = wts_kv;
    qsort(parts, (size_t)n, sizeof parts[0], cmp_str_ptr);

    size_t pos = 0;
    out[0] = '\0';
    for (int i = 0; i < n; ++i) {
        int r = snprintf(out + pos, cap - pos, "%s%s", i ? "&" : "", parts[i]);
        if (r > 0 && pos + (size_t)r < cap) pos += (size_t)r;
    }
}

int bs_wbi_sign_at(const char *query, int64_t wts, char *out, size_t n)
{
    if (!query || !out || n == 0) return -1;
    char ik[64], sk[64];
    pthread_mutex_lock(&g_wbi_mu);
    snprintf(ik, sizeof ik, "%s", g_img_key);
    snprintf(sk, sizeof sk, "%s", g_sub_key);
    pthread_mutex_unlock(&g_wbi_mu);
    if (!ik[0] || !sk[0]) return -2;

    char mix[33];
    mixin_key(ik, sk, mix);

    char sorted[1152];
    build_sorted_for_hash(query, wts, sorted, sizeof sorted);

    char to_hash[1280];
    int hlen = snprintf(to_hash, sizeof to_hash, "%s%s", sorted, mix);
    if (hlen <= 0 || (size_t)hlen >= sizeof to_hash) return -1;

    unsigned char digest[16];
    unsigned int dlen = 0;
    if (EVP_Digest(to_hash, (size_t)hlen, digest, &dlen, EVP_md5(), NULL) != 1 || dlen != 16) {
        return -1;
    }

    char hex[33];
    for (int i = 0; i < 16; ++i) {
        snprintf(hex + i * 2, 3, "%02x", digest[i]);
    }
    hex[32] = '\0';

    int r = snprintf(out, n, "%s%swts=%" PRId64 "&w_rid=%s",
                     query, query[0] ? "&" : "", wts, hex);
    if (r < 0 || (size_t)r >= n) return -1;
    return 0;
}

int bs_wbi_sign(const char *query, char *out, size_t n)
{
    int exp = bs_wbi_keys_expired(wbi_utc_today(), wbi_mono_ms());
    if (exp != 0) {
        if (bs_wbi_refresh_keys(exp == 2 ? 1 : 0) != 0) {
            /* 刷新失败但内存仍有旧 key 时可尝试降级继续，无 key 时返回 -2 */
            int has_key = 0;
            pthread_mutex_lock(&g_wbi_mu);
            has_key = (g_img_key[0] && g_sub_key[0]) ? 1 : 0;
            pthread_mutex_unlock(&g_wbi_mu);
            if (!has_key) return -2;
        }
    }
    return bs_wbi_sign_at(query, (int64_t)time(NULL), out, n);
}

#ifndef HOST_TEST
static void extract_stem(const char *url, char *out, int cap)
{
    out[0] = '\0';
    if (!url) return;
    const char *slash = strrchr(url, '/');
    const char *start = slash ? slash + 1 : url;
    const char *dot = strchr(start, '.');
    size_t len = dot ? (size_t)(dot - start) : strlen(start);
    if (len >= (size_t)cap) len = (size_t)cap - 1;
    memcpy(out, start, len);
    out[len] = '\0';
}
#endif

int bs_wbi_refresh_keys(int force)
{
#ifdef HOST_TEST
    (void)force;
    int ok = 0;
    pthread_mutex_lock(&g_wbi_mu);
    ok = (g_img_key[0] && g_sub_key[0]) ? 1 : 0;
    pthread_mutex_unlock(&g_wbi_mu);
    return ok ? 0 : -2;
#else
    int today = wbi_utc_today();
    int64_t now_ms = wbi_mono_ms();
    const char *cache_path = "/userdisk/bilipen/wbi_keys.json";

    if (!force && bs_wbi_keys_expired(today, now_ms) == 0) return 0;

    /* 严禁持 g_wbi_mu 读盘或发网络请求，仅更新内存字段时加锁 */
    if (!force) {
        FILE *f = fopen(cache_path, "rb");
        if (f) {
            char buf[512];
            size_t nr = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[nr] = '\0';
            int day = -1;
            char ik[64] = { 0 }, sk[64] = { 0 };
            if (json_lite_get_int(buf, "day", &day) == 0 && day == today &&
                json_lite_get_str(buf, "img_key", ik, sizeof ik) == 0 &&
                json_lite_get_str(buf, "sub_key", sk, sizeof sk) == 0 &&
                ik[0] && sk[0]) {
                bs_wbi_set_keys(ik, sk);
                return 0;
            }
        }
    }

    char *js = NULL;
    if (bs_http_get_json(BS_EP_NAV, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -2;
    }

    char img_u[256] = { 0 }, sub_u[256] = { 0 };
    char ik[64] = { 0 }, sk[64] = { 0 };
    json_lite_get_str(js, "img_url", img_u, sizeof img_u);
    json_lite_get_str(js, "sub_url", sub_u, sizeof sub_u);
    bs_http_free(js);

    extract_stem(img_u, ik, sizeof ik);
    extract_stem(sub_u, sk, sizeof sk);
    if (!ik[0] || !sk[0]) return -2;

    bs_wbi_set_keys(ik, sk);

    mkdir("/userdisk/bilipen", 0755);
    FILE *wf = fopen(cache_path, "wb");
    if (wf) {
        fprintf(wf, "{\"day\":%d,\"img_key\":\"%s\",\"sub_key\":\"%s\"}\n", today, ik, sk);
        fclose(wf);
    }
    wbi_log("[T3.7] WBI keys img=%.8s force=%d", ik, force);
    return 0;
#endif
}
