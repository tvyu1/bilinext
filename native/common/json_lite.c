#include "common/json_lite.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 定位 key 对应的值的起始位置（已跳过冒号与空白）。找不到返回 NULL。 */
static const char *find_key(const char *json, const char *key)
{
    char pat[64];
    size_t n;
    const char *p;

    if (!json || !key) return NULL;
    n = strlen(key);
    if (n + 3 > sizeof pat) return NULL;

    snprintf(pat, sizeof pat, "\"%s\"", key);
    p = strstr(json, pat);
    if (!p) return NULL;
    p += n + 2;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != ':') return NULL;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static const char *skip_ws(const char *p)
{
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static int hex_nib(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int json_lite_get_int(const char *json, const char *key, int *out)
{
    const char *p = find_key(json, key);
    char *end = NULL;
    long v;

    if (!p || !out) return -1;
    v = strtol(p, &end, 10);
    if (end == p) return -1;
    *out = (int)v;
    return 0;
}

int json_lite_get_i64(const char *json, const char *key, int64_t *out)
{
    const char *p = find_key(json, key);
    char *end = NULL;
    long long v;

    if (!p || !out) return -1;
    v = strtoll(p, &end, 10);
    if (end == p) return -1;
    *out = (int64_t)v;
    return 0;
}

int json_lite_get_double(const char *json, const char *key, double *out)
{
    const char *p = find_key(json, key);
    char *end = NULL;
    double v;

    if (!p || !out) return -1;
    v = strtod(p, &end);
    if (end == p) return -1;
    *out = v;
    return 0;
}

int json_lite_get_bool(const char *json, const char *key)
{
    const char *p = find_key(json, key);
    if (!p) return 0;
    if (strncmp(p, "true", 4) == 0) return 1;
    if (*p >= '1' && *p <= '9') return 1;
    return 0;
}

int json_lite_get_str(const char *json, const char *key, char *buf, int cap)
{
    const char *p = find_key(json, key);
    int i = 0;

    if (!p || *p != '"' || !buf || cap <= 1) return -1;
    p++;
    while (*p && *p != '"' && i < cap - 1) {
        if (*p == '\\' && p[1]) {
            if (p[1] == '"' || p[1] == '\\' || p[1] == '/') {
                buf[i++] = p[1];
                p += 2;
                continue;
            }
            if (p[1] == 'n' || p[1] == 'r' || p[1] == 't') {
                buf[i++] = ' ';
                p += 2;
                continue;
            }
        }
        buf[i++] = *p++;
    }
    buf[i] = 0;
    /* 若超出 cap 而提前截断，仍保留已读内容；仅当末尾确实遇引号或合法截断时返回 0 */
    if (*p == '"') return 0;
    if (i == cap - 1) return 0;
    return -1;
}

const char *json_find_obj_end(const char *obj, const char *limit)
{
    if (!obj || (limit && obj >= limit) || *obj != '{') return NULL;
    int depth = 0, in_str = 0;
    for (const char *p = obj; (!limit || p < limit) && *p; ++p) {
        if (in_str) {
            if (*p == '\\' && (!limit || p + 1 < limit) && p[1]) {
                ++p;
                continue;
            }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') {
            in_str = 1;
        } else if (*p == '{') {
            depth++;
        } else if (*p == '}') {
            if (--depth == 0) return p;
        }
    }
    return NULL;
}

const char *json_find_arr_end(const char *arr)
{
    if (!arr || *arr != '[') return NULL;
    int depth = 0, in_str = 0;
    for (const char *p = arr; *p; ++p) {
        if (in_str) {
            if (*p == '\\' && p[1]) { ++p; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '[') depth++;
        else if (*p == ']') {
            if (--depth == 0) return p;
        }
    }
    return NULL;
}

const char *json_find_array_bounds(const char *json, const char *key, const char **out_rb)
{
    if (!json || !key || !out_rb) return NULL;
    const char *p = find_key(json, key);
    if (!p || *p != '[') return NULL;
    const char *rb = json_find_arr_end(p);
    if (!rb) return NULL;
    *out_rb = rb;
    return p;
}

char *json_dup_sub_obj(const char *key_scope, const char *key, const char *limit)
{
    if (!key_scope || !key) return NULL;
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(key_scope, pat);
    if (!p || (limit && p >= limit)) return NULL;
    p += strlen(pat);
    p = skip_ws(p);
    if (!p || *p != ':') return NULL;
    p = skip_ws(p + 1);
    if (!p || *p != '{') return NULL;
    const char *end = json_find_obj_end(p, limit);
    if (!end) return NULL;
    size_t n = (size_t)(end - p + 1);
    char *buf = (char *)malloc(n + 1u);
    if (!buf) return NULL;
    memcpy(buf, p, n);
    buf[n] = '\0';
    return buf;
}

void json_unescape_utf8(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '\\' && r[1] == 'u' && r[2] && r[3] && r[4] && r[5]) {
            int d0 = hex_nib(r[2]), d1 = hex_nib(r[3]);
            int d2 = hex_nib(r[4]), d3 = hex_nib(r[5]);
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
        if (r[0] == '\\' && r[1]) {
            if (r[1] == '/' || r[1] == '"' || r[1] == '\\') {
                *w++ = r[1];
                r += 2;
                continue;
            }
            if (r[1] == 'n' || r[1] == 'r' || r[1] == 't') {
                *w++ = ' ';
                r += 2;
                continue;
            }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

void json_strip_html(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (*r == '<') {
            const char *gt = strchr(r, '>');
            if (gt && (gt - r) < 32) {
                r = (char *)(gt + 1);
                continue;
            }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

void json_url_encode(const char *in, char *out, int cap)
{
    static const char hex[] = "0123456789ABCDEF";
    if (!out || cap <= 0) return;
    if (!in) {
        out[0] = '\0';
        return;
    }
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
