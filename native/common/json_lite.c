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

int json_lite_get_str(const char *json, const char *key, char *buf, int cap)
{
    const char *p = find_key(json, key);
    int i = 0;

    if (!p || *p != '"' || !buf || cap <= 1) return -1;
    p++;
    while (*p && *p != '"' && i < cap - 1) buf[i++] = *p++;
    buf[i] = 0;
    return (*p == '"') ? 0 : -1;
}
