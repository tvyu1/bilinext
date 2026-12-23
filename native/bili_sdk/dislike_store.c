#include "bili_sdk/dislike_store.h"
#include "common/json_lite.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void ds_init(DislikeStore *s)
{
    if (!s) return;
    memset(s, 0, sizeof *s);
}

static size_t copy_trimmed(char *dst, size_t cap, const char *src)
{
    if (!dst || cap == 0) return 0;
    dst[0] = '\0';
    if (!src) return 0;
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') src++;
    size_t len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\r' || src[len - 1] == '\n')) {
        len--;
    }
    if (len == 0) return 0;
    if (len >= cap) {
        len = cap - 1;
        while (len > 0 && (((unsigned char)src[len]) & 0xC0u) == 0x80u) {
            len--;
        }
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
    return len;
}

int ds_add_bvid(DislikeStore *s, const char *bvid)
{
    if (!s || !bvid) return -1;
    char norm[DS_BVID_LEN];
    if (copy_trimmed(norm, sizeof norm, bvid) == 0) return 0;

    int found = -1;
    for (int i = 0; i < s->bvid_cnt; ++i) {
        if (strcmp(s->bvids[i], norm) == 0) {
            found = i;
            break;
        }
    }
    if (found >= 0) {
        for (int i = found; i > 0; --i) {
            memcpy(s->bvids[i], s->bvids[i - 1], DS_BVID_LEN);
        }
    } else {
        int top = s->bvid_cnt < DS_MAX_BVIDS ? s->bvid_cnt : (DS_MAX_BVIDS - 1);
        for (int i = top; i > 0; --i) {
            memcpy(s->bvids[i], s->bvids[i - 1], DS_BVID_LEN);
        }
        if (s->bvid_cnt < DS_MAX_BVIDS) s->bvid_cnt++;
    }
    memcpy(s->bvids[0], norm, DS_BVID_LEN);
    return 1;
}

int ds_add_up(DislikeStore *s, const char *up_name)
{
    if (!s || !up_name) return -1;
    char norm[DS_UP_LEN];
    if (copy_trimmed(norm, sizeof norm, up_name) == 0) return 0;

    int found = -1;
    for (int i = 0; i < s->up_cnt; ++i) {
        if (strcmp(s->ups[i], norm) == 0) {
            found = i;
            break;
        }
    }
    if (found >= 0) {
        for (int i = found; i > 0; --i) {
            memcpy(s->ups[i], s->ups[i - 1], DS_UP_LEN);
        }
    } else {
        int top = s->up_cnt < DS_MAX_UPS ? s->up_cnt : (DS_MAX_UPS - 1);
        for (int i = top; i > 0; --i) {
            memcpy(s->ups[i], s->ups[i - 1], DS_UP_LEN);
        }
        if (s->up_cnt < DS_MAX_UPS) s->up_cnt++;
    }
    memcpy(s->ups[0], norm, DS_UP_LEN);
    return 1;
}

int ds_is_blocked(const DislikeStore *s, const char *bvid, const char *up_name)
{
    if (!s) return 0;
    if (bvid && bvid[0]) {
        for (int i = 0; i < s->bvid_cnt; ++i) {
            if (strcmp(s->bvids[i], bvid) == 0) return 1;
        }
    }
    if (up_name && up_name[0]) {
        for (int i = 0; i < s->up_cnt; ++i) {
            if (strcmp(s->ups[i], up_name) == 0) return 1;
        }
    }
    return 0;
}

void ds_clear(DislikeStore *s)
{
    if (!s) return;
    s->bvid_cnt = 0;
    s->up_cnt = 0;
}

int ds_count(const DislikeStore *s, int *out_bvids, int *out_ups)
{
    if (!s) {
        if (out_bvids) *out_bvids = 0;
        if (out_ups) *out_ups = 0;
        return 0;
    }
    if (out_bvids) *out_bvids = s->bvid_cnt;
    if (out_ups) *out_ups = s->up_cnt;
    return s->bvid_cnt + s->up_cnt;
}

static int parse_str_array(const char *json, const char *key, char *dst_base,
                           size_t stride, int max_n)
{
    const char *rb = NULL;
    const char *lb = json_find_array_bounds(json, key, &rb);
    if (!lb || !rb) return 0;

    int cnt = 0;
    const char *p = lb + 1;
    while (p < rb && cnt < max_n) {
        while (p < rb && *p != '"') p++;
        if (p >= rb) break;
        p++;
        char tmp[128];
        size_t o = 0;
        while (p < rb && *p != '"') {
            if (*p == '\\' && p + 1 < rb) {
                p++;
                if (*p == '"' || *p == '\\' || *p == '/') {
                    if (o + 1 < sizeof tmp) tmp[o++] = *p;
                } else if (*p == 'n') {
                    if (o + 1 < sizeof tmp) tmp[o++] = ' ';
                }
                p++;
            } else {
                if (o + 1 < sizeof tmp) tmp[o++] = *p;
                p++;
            }
        }
        tmp[o] = '\0';
        if (p < rb && *p == '"') p++;
        json_unescape_utf8(tmp);
        if (copy_trimmed(dst_base + (size_t)cnt * stride, stride, tmp) > 0) {
            cnt++;
        }
    }
    return cnt;
}

int ds_load(DislikeStore *s, const char *path)
{
    if (!s) return -1;
    ds_init(s);
    if (!path || !path[0]) return -1;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || st.st_size <= 0 || st.st_size > 65536) {
        fclose(f);
        return 0;
    }
    char *buf = (char *)malloc((size_t)st.st_size + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    size_t n = fread(buf, 1, (size_t)st.st_size, f);
    fclose(f);
    buf[n] = '\0';

    s->bvid_cnt = parse_str_array(buf, "bvids", &s->bvids[0][0], DS_BVID_LEN, DS_MAX_BVIDS);
    s->up_cnt = parse_str_array(buf, "ups", &s->ups[0][0], DS_UP_LEN, DS_MAX_UPS);
    free(buf);
    return s->bvid_cnt + s->up_cnt;
}

static void write_json_escaped(FILE *f, const char *s)
{
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        if (*p == '"' || *p == '\\') {
            fputc('\\', f);
            fputc((int)*p, f);
        } else if (*p >= 0x20u) {
            fputc((int)*p, f);
        }
    }
    fputc('"', f);
}

int ds_save(const DislikeStore *s, const char *path)
{
    if (!s || !path || !path[0]) return -1;

    char dir[256];
    const char *sl = strrchr(path, '/');
    if (sl && sl > path && (size_t)(sl - path) < sizeof(dir)) {
        memcpy(dir, path, (size_t)(sl - path));
        dir[sl - path] = '\0';
        mkdir(dir, 0755);
    }

    char tmp[320];
    int r = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (r <= 0 || (size_t)r >= sizeof tmp) return -1;

    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;

    fputs("{\"bvids\":[", f);
    for (int i = 0; i < s->bvid_cnt; ++i) {
        if (i) fputc(',', f);
        write_json_escaped(f, s->bvids[i]);
    }
    fputs("],\"ups\":[", f);
    for (int i = 0; i < s->up_cnt; ++i) {
        if (i) fputc(',', f);
        write_json_escaped(f, s->ups[i]);
    }
    fputs("]}\n", f);

    int err = ferror(f);
    int crc = fclose(f);
    if (err || crc != 0) {
        unlink(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}
