#include "bili_sdk/auth_qr.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/http.h"
#include "bili_sdk/wbi.h"
#include "common/json_lite.h"
#include "common/log_util.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

typedef struct {
    char sessdata[512];
    char bili_jct[128];
    char dede_userid[64];
    char buvid3[128];
    char buvid4[128];
    char b_nut[32];
    char cookie[1536];
    char qr_key[128];
    int  buvid_spi_ok;
    int  n_cookies;
    int  logged_in;
    int  expire_streak;
} AuthState;

static AuthState g_auth;
static BsUserInfo g_profile;
static pthread_mutex_t g_prof_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_auth_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_auth_path[256] = "/userdisk/bilipen/auth.json";

static void auth_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static int64_t auth_mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static int64_t g_last_buvid_refresh_ms = 0;

static void rebuild_cookie(void)
{
    int cnt = 0;
    int pos = 0;
    g_auth.cookie[0] = '\0';

    const struct { const char *k; const char *v; } kv[6] = {
        { "SESSDATA",   g_auth.sessdata },
        { "bili_jct",   g_auth.bili_jct },
        { "DedeUserID", g_auth.dede_userid },
        { "buvid3",     g_auth.buvid3 },
        { "buvid4",     g_auth.buvid4 },
        { "b_nut",      g_auth.b_nut }
    };
    for (int i = 0; i < 6; ++i) {
        if (!kv[i].v[0]) continue;
        int r = snprintf(g_auth.cookie + pos, sizeof(g_auth.cookie) - (size_t)pos,
                         "%s%s=%s", pos ? "; " : "", kv[i].k, kv[i].v);
        if (r > 0 && pos + r < (int)sizeof(g_auth.cookie)) {
            pos += r;
            cnt++;
        }
    }
    g_auth.n_cookies = cnt;
    g_auth.logged_in = (g_auth.sessdata[0] && g_auth.dede_userid[0]) ? 1 : 0;
}

static void save_auth(void)
{
    FILE *f = fopen(g_auth_path, "wb");
    if (!f) return;
    fprintf(f,
            "{\"SESSDATA\":\"%s\",\"bili_jct\":\"%s\",\"DedeUserID\":\"%s\","
            "\"buvid3\":\"%s\",\"buvid4\":\"%s\",\"b_nut\":\"%s\",\"buvid_spi_ok\":%d}\n",
            g_auth.sessdata, g_auth.bili_jct, g_auth.dede_userid,
            g_auth.buvid3, g_auth.buvid4, g_auth.b_nut, g_auth.buvid_spi_ok);
    fclose(f);
    chmod(g_auth_path, 0600); /* T3.7 判据 5 */
}

static void gen_buvid(void)
{
    unsigned long t = (unsigned long)time(NULL);
    snprintf(g_auth.buvid3, sizeof g_auth.buvid3, "%08lX-4B11-4096-9A01-%012lXinfoc",
             t & 0xFFFFFFFFul, (t * 2654435761ul) & 0xFFFFFFFFFFFFul);
    snprintf(g_auth.buvid4, sizeof g_auth.buvid4, "%08lX-8F22-4190-B022-%012lX-001",
             (t ^ 0xA5A55A5Aul) & 0xFFFFFFFFul, (t * 1140071481ul) & 0xFFFFFFFFFFFFul);
    snprintf(g_auth.b_nut, sizeof g_auth.b_nut, "%lu", t);
    g_auth.buvid_spi_ok = 0;
}

static void extract_param(const char *url, const char *name, char *out, int cap)
{
    char pat[48];
    snprintf(pat, sizeof pat, "%s=", name);
    size_t plen = strlen(pat);
    const char *p = url;
    while ((p = strstr(p, pat)) != NULL) {
        if (p == url || p[-1] == '?' || p[-1] == '&') {
            p += plen;
            int i = 0;
            while (p[i] && p[i] != '&' && i < cap - 1) {
                out[i] = p[i];
                i++;
            }
            out[i] = '\0';
            return;
        }
        p += plen;
    }
}

static void extract_set_cookie(const char *hdrs, const char *name, char *out, int cap)
{
    if (!hdrs || !hdrs[0] || !name || !out || cap <= 1) return;
    char pat[48];
    snprintf(pat, sizeof pat, "%s=", name);
    size_t plen = strlen(pat);
    const char *line = hdrs;
    while (*line) {
        const char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line) : strlen(line);
        if (llen > plen && strncmp(line, pat, plen) == 0) {
            const char *v = line + plen;
            size_t rem = llen - plen;
            int i = 0;
            while ((size_t)i < rem && v[i] != ';' && v[i] != '\r' && v[i] != '\n' && i < cap - 1) {
                out[i] = v[i];
                i++;
            }
            out[i] = '\0';
            if (i > 0) return;
        }
        if (!nl) break;
        line = nl + 1;
    }
}

int bs_auth_init(const char *userdisk_dir)
{
    const char *dir = (userdisk_dir && userdisk_dir[0]) ? userdisk_dir : "/userdisk/bilipen";
    mkdir(dir, 0755);
    snprintf(g_auth_path, sizeof g_auth_path, "%s/auth.json", dir);
    memset(&g_auth, 0, sizeof g_auth);

    FILE *f = fopen(g_auth_path, "rb");
    if (f) {
        char buf[2048];
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = '\0';
        json_lite_get_str(buf, "SESSDATA", g_auth.sessdata, sizeof g_auth.sessdata);
        json_lite_get_str(buf, "bili_jct", g_auth.bili_jct, sizeof g_auth.bili_jct);
        json_lite_get_str(buf, "DedeUserID", g_auth.dede_userid, sizeof g_auth.dede_userid);
        json_lite_get_str(buf, "buvid3", g_auth.buvid3, sizeof g_auth.buvid3);
        json_lite_get_str(buf, "buvid4", g_auth.buvid4, sizeof g_auth.buvid4);
        json_lite_get_str(buf, "b_nut", g_auth.b_nut, sizeof g_auth.b_nut);
        json_lite_get_int(buf, "buvid_spi_ok", &g_auth.buvid_spi_ok);
        if (!g_auth.buvid3[0] || !g_auth.buvid4[0]) gen_buvid();
        else if (!g_auth.b_nut[0]) snprintf(g_auth.b_nut, sizeof g_auth.b_nut, "%lu", (unsigned long)time(NULL));
        rebuild_cookie();
        chmod(g_auth_path, 0600);
        auth_log("[T3.7] AUTH load cookies=%d logged=%d uid=%s",
                 g_auth.n_cookies, g_auth.logged_in, g_auth.dede_userid);
    } else {
        gen_buvid();
        rebuild_cookie();
        save_auth();
        auth_log("[T3.7] AUTH new buvid3=%s", g_auth.buvid3);
    }
    return 0;
}

static int qr_hex_nib(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void unescape_json_url(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '\\' && r[1] == 'u' && r[2] && r[3] && r[4] && r[5]) {
            int d0 = qr_hex_nib(r[2]), d1 = qr_hex_nib(r[3]);
            int d2 = qr_hex_nib(r[4]), d3 = qr_hex_nib(r[5]);
            if (d0 >= 0 && d1 >= 0 && d2 >= 0 && d3 >= 0) {
                unsigned cp = (unsigned)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
                if (cp >= 0x20 && cp <= 0x7E) {
                    *w++ = (char)cp;
                    r += 6;
                    continue;
                }
            }
        }
        if (r[0] == '\\' && r[1] == '/') {
            *w++ = '/';
            r += 2;
            continue;
        }
        *w++ = *r++;
    }
    *w = '\0';
}

int bs_auth_qr_start(char *url_out, size_t n)
{
    if (!url_out || n == 0) return -1;
    url_out[0] = '\0';
    char *js = NULL;
    int hrc = bs_http_get_json(BS_EP_QRCODE_GEN, NULL, &js);
    if (hrc != 0) {
        auth_log("[T3.7] QR_GEN http_rc=%d", hrc);
        return -1;
    }

    int rc = -1;
    if (json_lite_get_str(js, "url", url_out, (int)n) == 0 &&
        json_lite_get_str(js, "qrcode_key", g_auth.qr_key, sizeof g_auth.qr_key) == 0) {
        unescape_json_url(url_out);
        rc = 0;
    }
    auth_log("[T3.7] QR_GEN rc=%d key=%.8s url_len=%zu", rc, g_auth.qr_key, strlen(url_out));
    bs_http_free(js);
    return rc;
}

int bs_auth_qr_poll(int *state)
{
    if (!state || !g_auth.qr_key[0]) return -1;
    char url[384];
    snprintf(url, sizeof url, BS_EP_QRCODE_POLL_FMT, g_auth.qr_key);

    char *js = NULL;
    char cookie_hdrs[2048] = { 0 };
    int hrc = bs_http_get_json_cookies(url, NULL, &js, cookie_hdrs, sizeof cookie_hdrs);
    if (hrc != 0) {
        auth_log("[T3.7] QR_POLL http_rc=%d", hrc);
        *state = -1;
        return -1;
    }

    int code = -1;
    const char *dp = strstr(js, "\"data\"");
    if (dp) json_lite_get_int(dp, "code", &code);
    else json_lite_get_int(js, "code", &code);

    if (code == 0) {
        g_auth.expire_streak = 0;
        char s_val[512] = { 0 };
        char j_val[128] = { 0 };
        char u_val[64] = { 0 };

        extract_set_cookie(cookie_hdrs, "SESSDATA", s_val, sizeof s_val);
        extract_set_cookie(cookie_hdrs, "bili_jct", j_val, sizeof j_val);
        extract_set_cookie(cookie_hdrs, "DedeUserID", u_val, sizeof u_val);

        char *cb_url = (char *)calloc(4096, 1);
        if (cb_url) {
            if (json_lite_get_str(dp ? dp : js, "url", cb_url, 4096) == 0) {
                unescape_json_url(cb_url);
                if (!s_val[0]) extract_param(cb_url, "SESSDATA", s_val, sizeof s_val);
                if (!j_val[0]) extract_param(cb_url, "bili_jct", j_val, sizeof j_val);
                if (!u_val[0]) extract_param(cb_url, "DedeUserID", u_val, sizeof u_val);
            }
            free(cb_url);
        }

        if (s_val[0]) snprintf(g_auth.sessdata, sizeof g_auth.sessdata, "%s", s_val);
        if (j_val[0]) snprintf(g_auth.bili_jct, sizeof g_auth.bili_jct, "%s", j_val);
        if (u_val[0]) snprintf(g_auth.dede_userid, sizeof g_auth.dede_userid, "%s", u_val);
        rebuild_cookie();
        save_auth();
        bs_wbi_refresh_keys(1);
        auth_log("[T3.7] AUTH ok uid=%s logged=%d sess_len=%zu hdr_len=%zu",
                 g_auth.dede_userid, g_auth.logged_in, strlen(g_auth.sessdata), strlen(cookie_hdrs));
        *state = g_auth.logged_in ? 2 : -1;
        bs_http_free(js);
        return g_auth.logged_in ? 0 : -1;
    } else if (code == 86090) {
        *state = 1;
        g_auth.expire_streak = 0;
        auth_log("[T3.7] QR_POLL code=86090 (scanned, wait confirm)");
    } else if (code == 86038) {
        *state = 3;
        g_auth.expire_streak++;
        auth_log("[T3.7] QR_POLL code=86038 (expired streak=%d)", g_auth.expire_streak);
        if (g_auth.expire_streak >= 3) {
            bs_http_free(js);
            return -1;
        }
    } else {
        *state = 0;
    }

    bs_http_free(js);
    return 0;
}

int bs_auth_is_login(void)
{
    return g_auth.logged_in;
}

const char *bs_auth_cookie(void)
{
    return g_auth.cookie;
}

int bs_auth_copy_cookie(char *out, size_t cap)
{
    if (!out || cap == 0) return -1;
    out[0] = '\0';
    pthread_mutex_lock(&g_auth_mu);
    if (g_auth.cookie[0]) {
        snprintf(out, cap, "%s", g_auth.cookie);
    }
    pthread_mutex_unlock(&g_auth_mu);
    return out[0] ? 0 : -1;
}

const char *bs_auth_jct(void)
{
    return g_auth.bili_jct;
}

const char *bs_auth_uid(void)
{
    return g_auth.dede_userid;
}

int bs_auth_refresh(void)
{
    auth_log("[T3.7] AUTH_REFRESH clear stale session");
    bs_auth_clear();
    return 0;
}

int bs_auth_clear(void)
{
    pthread_mutex_lock(&g_auth_mu);
    g_auth.sessdata[0] = '\0';
    g_auth.bili_jct[0] = '\0';
    g_auth.dede_userid[0] = '\0';
    rebuild_cookie();
    save_auth();
    pthread_mutex_unlock(&g_auth_mu);
    pthread_mutex_lock(&g_prof_mu);
    memset(&g_profile, 0, sizeof g_profile);
    pthread_mutex_unlock(&g_prof_mu);
    return 0;
}

int bs_auth_logout(void)
{
    char form[192] = { 0 };
    pthread_mutex_lock(&g_auth_mu);
    if (g_auth.logged_in && g_auth.bili_jct[0]) {
        snprintf(form, sizeof form, "biliCSRF=%s", g_auth.bili_jct);
    }
    pthread_mutex_unlock(&g_auth_mu);
    if (form[0]) {
        char *js = NULL;
        int hrc = bs_http_post_json(BS_EP_LOGOUT, NULL, form, &js);
        int code = -1;
        if (hrc == 0 && js) json_lite_get_int(js, "code", &code);
        auth_log("[T3.7] LOGOUT hrc=%d code=%d", hrc, code);
        if (js) bs_http_free(js);
    }
    return bs_auth_clear();
}

int bs_auth_refresh_buvid(int force)
{
    int need_spi = 0;
    int64_t now_ms = auth_mono_ms();
    pthread_mutex_lock(&g_auth_mu);
    if (force) {
        /* 30s 冷却防并发 -352 风暴重复轰炸 ExClimbWuzhi */
        if (g_last_buvid_refresh_ms == 0 || (now_ms - g_last_buvid_refresh_ms) >= 30000LL) {
            need_spi = 1;
            g_last_buvid_refresh_ms = now_ms;
        }
    } else {
        need_spi = (!g_auth.buvid_spi_ok || !g_auth.buvid3[0] || !g_auth.buvid4[0]);
        if (need_spi) g_last_buvid_refresh_ms = now_ms;
    }
    pthread_mutex_unlock(&g_auth_mu);
    if (!need_spi) return 0;

    char *js = NULL;
    if (bs_http_get_json(BS_EP_SPI, NULL, &js) == 0 && js) {
        char b3[128] = { 0 }, b4[128] = { 0 };
        json_lite_get_str(js, "b_3", b3, sizeof b3);
        json_lite_get_str(js, "b_4", b4, sizeof b4);
        bs_http_free(js);
        if (b3[0] && b4[0]) {
            pthread_mutex_lock(&g_auth_mu);
            snprintf(g_auth.buvid3, sizeof g_auth.buvid3, "%s", b3);
            snprintf(g_auth.buvid4, sizeof g_auth.buvid4, "%s", b4);
            snprintf(g_auth.b_nut, sizeof g_auth.b_nut, "%lu", (unsigned long)time(NULL));
            g_auth.buvid_spi_ok = 1;
            rebuild_cookie();
            save_auth();
            pthread_mutex_unlock(&g_auth_mu);

            char act_body[512];
            snprintf(act_body, sizeof act_body,
                     "{\"payload\":\"{\\\"3064\\\":1,\\\"39c8\\\":\\\"333.1387.fp.risk\\\","
                     "\\\"3c43\\\":{\\\"adca\\\":\\\"Linux\\\"}}\"}");
            char *act_js = NULL;
            int arc = bs_http_post_json_body(BS_EP_BUVID_ACTIVATE, NULL, act_body, &act_js);
            int acode = -1;
            if (arc == 0 && act_js) json_lite_get_int(act_js, "code", &acode);
            if (act_js) bs_http_free(act_js);
            auth_log("[T3.7] SPI_BUVID ok force=%d b3=%.12s act_rc=%d code=%d", force, b3, arc, acode);
            return 0;
        }
    } else if (js) {
        bs_http_free(js);
    }
    return -1;
}

int bs_auth_ensure_buvid(void)
{
    return bs_auth_refresh_buvid(0);
}

static void unescape_json_utf8(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '\\' && r[1] == 'u' && r[2] && r[3] && r[4] && r[5]) {
            int d0 = qr_hex_nib(r[2]), d1 = qr_hex_nib(r[3]);
            int d2 = qr_hex_nib(r[4]), d3 = qr_hex_nib(r[5]);
            if (d0 >= 0 && d1 >= 0 && d2 >= 0 && d3 >= 0) {
                unsigned cp = (unsigned)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
                if (cp < 0x80u) {
                    *w++ = (char)cp;
                } else if (cp < 0x800u) {
                    *w++ = (char)(0xC0u | (cp >> 6));
                    *w++ = (char)(0x80u | (cp & 0x3Fu));
                } else {
                    *w++ = (char)(0xE0u | (cp >> 12));
                    *w++ = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                    *w++ = (char)(0x80u | (cp & 0x3Fu));
                }
                r += 6;
                continue;
            }
        }
        if (r[0] == '\\' && r[1] == '/') {
            *w++ = '/';
            r += 2;
            continue;
        }
        *w++ = *r++;
    }
    *w = '\0';
}

static int parse_coins_field(const char *dp)
{
    if (!dp) return 0;
    const char *mp = strstr(dp, "\"money\"");
    if (!mp) return 0;
    mp += 7;
    while (*mp == ' ' || *mp == '\t' || *mp == ':') mp++;
    return (int)strtod(mp, NULL);
}

int bs_auth_fetch_profile(BsUserInfo *out)
{
    if (!g_auth.logged_in) return -1;
    char *js = NULL;
    if (bs_http_get_json(BS_EP_NAV, NULL, &js) != 0 || !js) {
        if (js) bs_http_free(js);
        return -1;
    }

    int code = -1;
    json_lite_get_int(js, "code", &code);
    const char *dp = strstr(js, "\"data\"");
    int is_login = (dp && (strstr(dp, "\"isLogin\":true") || strstr(dp, "\"isLogin\": true"))) ? 1 : 0;
    if (code != 0 || !dp || !is_login) {
        bs_http_free(js);
        return -1;
    }

    BsUserInfo info;
    memset(&info, 0, sizeof info);
    info.valid = 1;
    json_lite_get_i64(dp, "mid", &info.mid);
    if (json_lite_get_str(dp, "uname", info.uname, sizeof info.uname) == 0) {
        unescape_json_utf8(info.uname);
    }
    if (json_lite_get_str(dp, "face", info.face, sizeof info.face) == 0) {
        unescape_json_url(info.face);
    }
    const char *lvp = strstr(dp, "\"level_info\"");
    if (lvp) json_lite_get_int(lvp, "current_level", &info.level);
    info.coins = parse_coins_field(dp);
    json_lite_get_int(dp, "vipStatus", &info.vip_status);
    const char *vp = strstr(dp, "\"vip\"");
    const char *lp = vp ? strstr(vp, "\"label\"") : NULL;
    if (lp && json_lite_get_str(lp, "text", info.vip_label, sizeof info.vip_label) == 0) {
        unescape_json_utf8(info.vip_label);
    }
    bs_http_free(js);

    char *sjs = NULL;
    if (bs_http_get_json(BS_EP_NAV_STAT, NULL, &sjs) == 0 && sjs) {
        const char *sdp = strstr(sjs, "\"data\"");
        const char *src = sdp ? sdp : sjs;
        json_lite_get_int(src, "following", &info.following);
        json_lite_get_int(src, "follower", &info.follower);
        json_lite_get_int(src, "dynamic_count", &info.dynamic_count);
    }
    if (sjs) bs_http_free(sjs);

    pthread_mutex_lock(&g_prof_mu);
    g_profile = info;
    pthread_mutex_unlock(&g_prof_mu);
    if (out) *out = info;
    auth_log("[T3.7] NAV mid=%lld lv=%d coins=%d vip=%d",
             (long long)info.mid, info.level, info.coins, info.vip_status);
    return 0;
}

int bs_auth_cached_profile(BsUserInfo *out)
{
    if (!out) return -1;
    pthread_mutex_lock(&g_prof_mu);
    *out = g_profile;
    int ok = g_profile.valid;
    pthread_mutex_unlock(&g_prof_mu);
    return ok ? 0 : -1;
}

int bs_auth_login_cookie(const char *raw_cookie, char *err_out, size_t err_cap)
{
    if (err_out && err_cap > 0) err_out[0] = '\0';
    char s_val[512] = { 0 };
    char j_val[128] = { 0 };
    char u_val[64]  = { 0 };
    char b3_val[128] = { 0 };
    char b4_val[128] = { 0 };

    if (bs_auth_parse_cookie_str(raw_cookie, s_val, sizeof s_val, j_val, sizeof j_val,
                                 u_val, sizeof u_val, b3_val, sizeof b3_val,
                                 b4_val, sizeof b4_val) != 0) {
        if (err_out && err_cap > 0) snprintf(err_out, err_cap, "未识别到 SESSDATA，请检查 Cookie 格式");
        return -1;
    }

    AuthState prev;
    pthread_mutex_lock(&g_auth_mu);
    prev = g_auth;
    snprintf(g_auth.sessdata, sizeof g_auth.sessdata, "%s", s_val);
    snprintf(g_auth.bili_jct, sizeof g_auth.bili_jct, "%s", j_val);
    snprintf(g_auth.dede_userid, sizeof g_auth.dede_userid, "%s", u_val);
    if (b3_val[0]) snprintf(g_auth.buvid3, sizeof g_auth.buvid3, "%s", b3_val);
    if (b4_val[0]) snprintf(g_auth.buvid4, sizeof g_auth.buvid4, "%s", b4_val);
    rebuild_cookie();
    g_auth.logged_in = 1; /* 允许 /x/web-interface/nav 校验并自动补齐 DedeUserID */
    pthread_mutex_unlock(&g_auth_mu);

    BsUserInfo info;
    if (bs_auth_fetch_profile(&info) != 0 || !info.valid || info.mid <= 0) {
        pthread_mutex_lock(&g_auth_mu);
        g_auth = prev;
        pthread_mutex_unlock(&g_auth_mu);
        if (err_out && err_cap > 0) snprintf(err_out, err_cap, "Cookie 校验失败或已过期");
        auth_log("[T3.7] COOKIE_LOGIN fail sess_len=%zu", strlen(s_val));
        return -2;
    }

    pthread_mutex_lock(&g_auth_mu);
    if (!g_auth.dede_userid[0]) {
        snprintf(g_auth.dede_userid, sizeof g_auth.dede_userid, "%lld", (long long)info.mid);
    }
    rebuild_cookie();
    save_auth();
    pthread_mutex_unlock(&g_auth_mu);
    bs_wbi_refresh_keys(1);
    auth_log("[T3.7] COOKIE_LOGIN ok uid=%s has_jct=%d", g_auth.dede_userid, g_auth.bili_jct[0] ? 1 : 0);
    return 0;
}

int bs_auth_login_cookie_file(const char *path, char *err_out, size_t err_cap)
{
    if (err_out && err_cap > 0) err_out[0] = '\0';
    const char *p = (path && path[0]) ? path : "/userdisk/bilipen/cookie.txt";
    FILE *f = fopen(p, "rb");
    if (!f) {
        if (err_out && err_cap > 0) snprintf(err_out, err_cap, "未找到 %s", p);
        return -1;
    }
    char *buf = (char *)calloc(4096, 1);
    if (!buf) {
        fclose(f);
        if (err_out && err_cap > 0) snprintf(err_out, err_cap, "内存不足");
        return -1;
    }
    size_t n = fread(buf, 1, 4095, f);
    fclose(f);
    buf[n] = '\0';
    int rc = bs_auth_login_cookie(buf, err_out, err_cap);
    free(buf);
    return rc;
}
