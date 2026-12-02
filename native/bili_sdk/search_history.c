#include "bili_sdk/search_history.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int is_ascii_ws(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t utf8_char_len(const unsigned char *s, size_t rem)
{
    if (rem == 0) return 0;
    unsigned char b0 = s[0];
    if (b0 < 0x80u) return 1u;
    if (b0 >= 0xC2u && b0 <= 0xDFu) {
        if (rem >= 2u && (s[1] & 0xC0u) == 0x80u) return 2u;
        return 0u;
    }
    if (b0 >= 0xE0u && b0 <= 0xEFu) {
        if (rem >= 3u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
            if (b0 == 0xE0u && s[1] < 0xA0u) return 0u;
            if (b0 == 0xEDu && s[1] >= 0xA0u) return 0u;
            return 3u;
        }
        return 0u;
    }
    if (b0 >= 0xF0u && b0 <= 0xF4u) {
        if (rem >= 4u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u &&
            (s[3] & 0xC0u) == 0x80u) {
            if (b0 == 0xF0u && s[1] < 0x90u) return 0u;
            if (b0 == 0xF4u && s[1] >= 0x90u) return 0u;
            return 4u;
        }
        return 0u;
    }
    return 0u;
}

static size_t encode_utf8_cp(uint32_t cp, char *out, size_t cap)
{
    if (cp <= 0x7Fu) {
        if (cap < 1u) return 0u;
        out[0] = (char)cp;
        return 1u;
    }
    if (cp <= 0x7FFu) {
        if (cap < 2u) return 0u;
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2u;
    }
    if (cp <= 0xFFFFu) {
        if (cap < 3u) return 0u;
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3u;
    }
    if (cp <= 0x10FFFFu) {
        if (cap < 4u) return 0u;
        out[0] = (char)(0xF0u | (cp >> 18));
        out[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[3] = (char)(0x80u | (cp & 0x3Fu));
        return 4u;
    }
    return 0u;
}

void sh_init(SearchHistory *h)
{
    if (!h) return;
    memset(h, 0, sizeof *h);
}

size_t sh_copy_utf8_trimmed(char *dst, size_t dst_cap, const char *src)
{
    if (!dst || dst_cap == 0u) return 0u;
    dst[0] = '\0';
    if (!src) return 0u;

    const unsigned char *s = (const unsigned char *)src;
    size_t len = strlen(src);
    size_t start = 0u;
    while (start < len && is_ascii_ws(s[start])) start++;
    while (len > start && is_ascii_ws(s[len - 1u])) len--;
    if (len <= start) return 0u;

    size_t max_bytes = dst_cap - 1u;
    size_t out_n = 0u;
    size_t i = start;
    while (i < len) {
        size_t clen = utf8_char_len(s + i, len - i);
        if (clen == 0u) {
            /* 跳过非法字节，保证输出始终为合法 UTF-8 */
            i++;
            continue;
        }
        if (out_n + clen > max_bytes) {
            /* 严格按完整 UTF-8 字符边界停止，不截断多字节字符 */
            break;
        }
        memcpy(dst + out_n, s + i, clen);
        out_n += clen;
        i += clen;
    }

    /* 截断后如尾部产生空白，一并修剪 */
    while (out_n > 0u && is_ascii_ws((unsigned char)dst[out_n - 1u])) {
        out_n--;
    }
    dst[out_n] = '\0';
    return out_n;
}

int sh_add(SearchHistory *h, const char *keyword)
{
    if (!h || !keyword) return -1;

    char norm[SH_MAX_LEN];
    if (sh_copy_utf8_trimmed(norm, sizeof norm, keyword) == 0u) {
        return 0;
    }

    int found = -1;
    for (int i = 0; i < h->count && i < SH_MAX_ITEMS; ++i) {
        if (strcmp(h->items[i], norm) == 0) {
            found = i;
            break;
        }
    }

    if (found >= 0) {
        for (int i = found; i > 0; --i) {
            memcpy(h->items[i], h->items[i - 1], SH_MAX_LEN);
        }
        memcpy(h->items[0], norm, SH_MAX_LEN);
        return 1;
    }

    int top = (h->count < SH_MAX_ITEMS) ? h->count : (SH_MAX_ITEMS - 1);
    for (int i = top; i > 0; --i) {
        memcpy(h->items[i], h->items[i - 1], SH_MAX_LEN);
    }
    memcpy(h->items[0], norm, SH_MAX_LEN);
    if (h->count < SH_MAX_ITEMS) {
        h->count++;
    }
    return 1;
}

int sh_remove_at(SearchHistory *h, int index)
{
    if (!h || index < 0 || index >= h->count) return -1;
    for (int i = index; i + 1 < h->count; ++i) {
        memcpy(h->items[i], h->items[i + 1], SH_MAX_LEN);
    }
    h->count--;
    memset(h->items[h->count], 0, SH_MAX_LEN);
    return 0;
}

void sh_clear(SearchHistory *h)
{
    if (!h) return;
    memset(h, 0, sizeof *h);
}

static const char *parse_json_str(const char *p, char *out, size_t out_cap)
{
    if (!p || *p != '"' || !out || out_cap == 0u) return NULL;
    p++;
    size_t w = 0u;
    while (*p && *p != '"') {
        if (*p == '\\') {
            p++;
            if (!*p) return NULL;
            char c = *p++;
            char decoded = 0;
            if (c == '"' || c == '\\' || c == '/') decoded = c;
            else if (c == 'b') decoded = '\b';
            else if (c == 'f') decoded = '\f';
            else if (c == 'n') decoded = '\n';
            else if (c == 'r') decoded = '\r';
            else if (c == 't') decoded = '\t';
            else if (c == 'u') {
                int h0 = hex_val(p[0]);
                int h1 = p[0] ? hex_val(p[1]) : -1;
                int h2 = (p[0] && p[1]) ? hex_val(p[2]) : -1;
                int h3 = (p[0] && p[1] && p[2]) ? hex_val(p[3]) : -1;
                if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0) return NULL;
                p += 4;
                uint32_t cp = (uint32_t)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                if (cp >= 0xD800u && cp <= 0xDBFFu && p[0] == '\\' && p[1] == 'u') {
                    int l0 = hex_val(p[2]);
                    int l1 = p[2] ? hex_val(p[3]) : -1;
                    int l2 = (p[2] && p[3]) ? hex_val(p[4]) : -1;
                    int l3 = (p[2] && p[3] && p[4]) ? hex_val(p[5]) : -1;
                    if (l0 >= 0 && l1 >= 0 && l2 >= 0 && l3 >= 0) {
                        uint32_t lo = (uint32_t)((l0 << 12) | (l1 << 8) | (l2 << 4) | l3);
                        if (lo >= 0xDC00u && lo <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                            p += 6;
                        }
                    }
                }
                if (w + 4u < out_cap) {
                    w += encode_utf8_cp(cp, out + w, out_cap - 1u - w);
                }
                continue;
            } else {
                decoded = c;
            }
            if (w + 1u < out_cap) out[w++] = decoded;
        } else {
            if (w + 1u < out_cap) out[w++] = *p;
            p++;
        }
    }
    if (*p != '"') return NULL;
    out[w] = '\0';
    return p + 1;
}

int sh_load(SearchHistory *h, const char *path)
{
    if (!h || !path || !path[0]) return -1;
    sh_init(h);

    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    size_t cap = 16384u;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        fclose(f);
        return 0;
    }
    size_t n = fread(buf, 1u, cap - 1u, f);
    fclose(f);
    buf[n] = '\0';

    const char *p = buf;
    while (*p && is_ascii_ws((unsigned char)*p)) p++;
    if (*p != '[') {
        free(buf);
        return 0;
    }
    p++;

    while (*p && h->count < SH_MAX_ITEMS) {
        while (*p && (is_ascii_ws((unsigned char)*p) || *p == ',')) p++;
        if (!*p || *p == ']') break;
        if (*p != '"') break;

        char raw[256];
        const char *next = parse_json_str(p, raw, sizeof raw);
        if (!next) break;
        p = next;

        char norm[SH_MAX_LEN];
        if (sh_copy_utf8_trimmed(norm, sizeof norm, raw) == 0u) continue;

        int dup = 0;
        for (int i = 0; i < h->count; ++i) {
            if (strcmp(h->items[i], norm) == 0) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            memcpy(h->items[h->count], norm, SH_MAX_LEN);
            h->count++;
        }
    }

    free(buf);
    return h->count;
}

static int write_json_escaped(FILE *f, const char *s)
{
    if (fputc('"', f) == EOF) return -1;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        unsigned char c = *p;
        if (c == '"') {
            if (fputs("\\\"", f) == EOF) return -1;
        } else if (c == '\\') {
            if (fputs("\\\\", f) == EOF) return -1;
        } else if (c == '\b') {
            if (fputs("\\b", f) == EOF) return -1;
        } else if (c == '\f') {
            if (fputs("\\f", f) == EOF) return -1;
        } else if (c == '\n') {
            if (fputs("\\n", f) == EOF) return -1;
        } else if (c == '\r') {
            if (fputs("\\r", f) == EOF) return -1;
        } else if (c == '\t') {
            if (fputs("\\t", f) == EOF) return -1;
        } else if (c < 0x20u) {
            if (fprintf(f, "\\u%04x", (unsigned)c) < 0) return -1;
        } else {
            if (fputc((int)c, f) == EOF) return -1;
        }
    }
    if (fputc('"', f) == EOF) return -1;
    return 0;
}

int sh_save(const SearchHistory *h, const char *path)
{
    if (!h || !path || !path[0]) return -1;

    char tmp[320];
    int tn = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (tn <= 0 || (size_t)tn >= sizeof tmp) return -1;

    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;

    int ok = 1;
    if (fputc('[', f) == EOF) ok = 0;
    int cnt = h->count < SH_MAX_ITEMS ? h->count : SH_MAX_ITEMS;
    for (int i = 0; ok && i < cnt; ++i) {
        if (i > 0 && fputc(',', f) == EOF) { ok = 0; break; }
        if (write_json_escaped(f, h->items[i]) != 0) { ok = 0; break; }
    }
    if (ok && fputs("]\n", f) == EOF) ok = 0;
    if (ferror(f)) ok = 0;
    if (fclose(f) != 0) ok = 0;

    if (!ok) {
        unlink(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}
