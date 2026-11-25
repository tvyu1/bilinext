#include "bili_sdk/auth_qr.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/http.h"
#include "bili_sdk/wbi.h"
#include "common/json_lite.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

typedef struct {
    char sessdata[256];
    char bili_jct[128];
    char dede_userid[64];
    char buvid3[128];
    char buvid4[128];
    char cookie[768];
    char qr_key[128];
    int  n_cookies;
    int  logged_in;
    int  expire_streak;
} AuthState;

static AuthState g_auth;
static char g_auth_path[256] = "/userdisk/bilipen/auth.json";

static void auth_log(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    mkdir("/userdisk/bilipen", 0755);
    FILE *f = fopen("/userdisk/bilipen/debug.log", "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

static void rebuild_cookie(void)
{
    int cnt = 0;
    int pos = 0;
    g_auth.cookie[0] = '\0';

    const struct { const char *k; const char *v; } kv[5] = {
        { "SESSDATA",   g_auth.sessdata },
        { "bili_jct",   g_auth.bili_jct },
        { "DedeUserID", g_auth.dede_userid },
        { "buvid3",     g_auth.buvid3 },
        { "buvid4",     g_auth.buvid4 }
    };
    for (int i = 0; i < 5; ++i) {
        if (!kv[i].v[0]) continue;
        int r = snprintf(g_auth.cookie + pos, sizeof(g_auth.cookie) - (size_t)pos,
                         "%s%s=%s", pos ? "; " : "", kv[i].k, kv[i].v);
        if (r > 0 && pos + r < (int)sizeof(g_auth.cookie)) {
            pos += r;
            cnt++;
        }
    }
    g_auth.n_cookies = cnt;
    g_auth.logged_in = (g_auth.sessdata[0] && g_auth.bili_jct[0] && g_auth.dede_userid[0]) ? 1 : 0;
}

static void save_auth(void)
{
    FILE *f = fopen(g_auth_path, "wb");
    if (!f) return;
    fprintf(f,
            "{\"SESSDATA\":\"%s\",\"bili_jct\":\"%s\",\"DedeUserID\":\"%s\","
            "\"buvid3\":\"%s\",\"buvid4\":\"%s\"}\n",
            g_auth.sessdata, g_auth.bili_jct, g_auth.dede_userid,
            g_auth.buvid3, g_auth.buvid4);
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
}

static void extract_param(const char *url, const char *name, char *out, int cap)
{
    char pat[48];
    snprintf(pat, sizeof pat, "%s=", name);
    const char *p = strstr(url, pat);
    if (!p) return;
    p += strlen(pat);
    int i = 0;
    while (p[i] && p[i] != '&' && i < cap - 1) {
        out[i] = p[i];
        i++;
    }
    out[i] = '\0';
}

int bs_auth_init(const char *userdisk_dir)
{
    const char *dir = (userdisk_dir && userdisk_dir[0]) ? userdisk_dir : "/userdisk/bilipen";
    mkdir(dir, 0755);
    snprintf(g_auth_path, sizeof g_auth_path, "%s/auth.json", dir);
    memset(&g_auth, 0, sizeof g_auth);

    FILE *f = fopen(g_auth_path, "rb");
    if (f) {
        char buf[1536];
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = '\0';
        json_lite_get_str(buf, "SESSDATA", g_auth.sessdata, sizeof g_auth.sessdata);
        json_lite_get_str(buf, "bili_jct", g_auth.bili_jct, sizeof g_auth.bili_jct);
        json_lite_get_str(buf, "DedeUserID", g_auth.dede_userid, sizeof g_auth.dede_userid);
        json_lite_get_str(buf, "buvid3", g_auth.buvid3, sizeof g_auth.buvid3);
        json_lite_get_str(buf, "buvid4", g_auth.buvid4, sizeof g_auth.buvid4);
        if (!g_auth.buvid3[0] || !g_auth.buvid4[0]) gen_buvid();
        rebuild_cookie();
        chmod(g_auth_path, 0600);
        auth_log("[T3.7] AUTH load cookies=%d", g_auth.n_cookies);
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
    if (bs_http_get_json(BS_EP_QRCODE_GEN, NULL, &js) != 0) return -1;

    int rc = -1;
    if (json_lite_get_str(js, "url", url_out, (int)n) == 0 &&
        json_lite_get_str(js, "qrcode_key", g_auth.qr_key, sizeof g_auth.qr_key) == 0) {
        unescape_json_url(url_out);
        rc = 0;
    }
    bs_http_free(js);
    return rc;
}

int bs_auth_qr_poll(int *state)
{
    if (!state || !g_auth.qr_key[0]) return -1;
    char url[384];
    snprintf(url, sizeof url, BS_EP_QRCODE_POLL_FMT, g_auth.qr_key);

    char *js = NULL;
    if (bs_http_get_json(url, NULL, &js) != 0) {
        *state = -1;
        return -1;
    }

    int code = -1;
    const char *dp = strstr(js, "\"data\"");
    if (dp) json_lite_get_int(dp, "code", &code);
    else json_lite_get_int(js, "code", &code);

    if (code == 0) {
        *state = 2;
        g_auth.expire_streak = 0;
        char cb_url[1024] = { 0 };
        if (json_lite_get_str(js, "url", cb_url, sizeof cb_url) == 0) {
            unescape_json_url(cb_url);
            extract_param(cb_url, "SESSDATA", g_auth.sessdata, sizeof g_auth.sessdata);
            extract_param(cb_url, "bili_jct", g_auth.bili_jct, sizeof g_auth.bili_jct);
            extract_param(cb_url, "DedeUserID", g_auth.dede_userid, sizeof g_auth.dede_userid);
            rebuild_cookie();
            save_auth();
        }
        bs_wbi_refresh_keys(1);
        auth_log("[T3.7] AUTH ok uid=%s", g_auth.dede_userid);
    } else if (code == 86090) {
        *state = 1;
        g_auth.expire_streak = 0;
    } else if (code == 86038) {
        *state = 3;
        g_auth.expire_streak++;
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
    g_auth.sessdata[0] = '\0';
    g_auth.bili_jct[0] = '\0';
    g_auth.dede_userid[0] = '\0';
    rebuild_cookie();
    save_auth();
    return 0;
}
