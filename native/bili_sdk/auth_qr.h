#ifndef BILI_SDK_AUTH_QR_H
#define BILI_SDK_AUTH_QR_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int      valid;
    int64_t  mid;
    char     uname[96];
    char     face[256];
    int      level;
    int      coins;
    int      vip_status;
    char     vip_label[48];
    int      following;
    int      follower;
    int      dynamic_count;
} BsUserInfo;

/* T3.7 鉴权与扫码状态机（C-08 / C-39） */
int         bs_auth_init(const char *userdisk_dir);
int         bs_auth_qr_start(char *url_out, size_t n);
int         bs_auth_qr_poll(int *state); /* 0 待扫 1 已扫待确认 2 成功 3 过期 -1 网络错 */
int         bs_auth_is_login(void);
const char *bs_auth_cookie(void);
int         bs_auth_copy_cookie(char *out, size_t cap);
int         bs_auth_refresh(void);
int         bs_auth_clear(void);
int         bs_auth_logout(void);
int         bs_auth_ensure_buvid(void);
int         bs_auth_refresh_buvid(int force);
const char *bs_auth_jct(void);
const char *bs_auth_uid(void);
int         bs_auth_fetch_profile(BsUserInfo *out);
int         bs_auth_cached_profile(BsUserInfo *out);
int         bs_auth_login_cookie(const char *raw_cookie, char *err_out, size_t err_cap);
int         bs_auth_login_cookie_file(const char *path, char *err_out, size_t err_cap);

/* 纯函数：从用户粘贴的 Cookie 文本（支持 "SESSDATA=...; bili_jct=..." / 多行 KEY=VAL / 裸 SESSDATA）
 * 提取关键字段；至少提取到非空 SESSDATA 返回 0，否则返回 -1。 */
static inline int bs_auth_parse_cookie_str(const char *raw,
                                           char *sess, size_t sess_cap,
                                           char *jct, size_t jct_cap,
                                           char *uid, size_t uid_cap,
                                           char *b3, size_t b3_cap,
                                           char *b4, size_t b4_cap)
{
    const char *p;
    int has_eq = 0;
    if (sess && sess_cap > 0) sess[0] = '\0';
    if (jct && jct_cap > 0) jct[0] = '\0';
    if (uid && uid_cap > 0) uid[0] = '\0';
    if (b3 && b3_cap > 0) b3[0] = '\0';
    if (b4 && b4_cap > 0) b4[0] = '\0';
    if (!raw || !raw[0]) return -1;

    p = raw;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    /* 跳过常见 "Cookie:" 前缀 */
    if ((p[0] == 'C' || p[0] == 'c') && (p[1] == 'o' || p[1] == 'O') &&
        (p[2] == 'o' || p[2] == 'O') && (p[3] == 'k' || p[3] == 'K') &&
        (p[4] == 'i' || p[4] == 'I') && (p[5] == 'e' || p[5] == 'E') && p[6] == ':') {
        p += 7;
    }

    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ';' || *p == '\r' || *p == '\n' || *p == ',') p++;
        if (!*p) break;
        const char *k0 = p;
        while (*p && *p != '=' && *p != ';' && *p != '\r' && *p != '\n') p++;
        if (*p != '=') {
            while (*p && *p != ';' && *p != '\r' && *p != '\n') p++;
            continue;
        }
        has_eq = 1;
        const char *k1 = p;
        while (k1 > k0 && (k1[-1] == ' ' || k1[-1] == '\t' || k1[-1] == '"' || k1[-1] == '\'')) k1--;
        while (k0 < k1 && (*k0 == '"' || *k0 == '\'')) k0++;
        p++; /* skip '=' */
        while (*p == ' ' || *p == '\t') p++;
        const char *v0 = p;
        while (*p && *p != ';' && *p != '\r' && *p != '\n') p++;
        const char *v1 = p;
        while (v1 > v0 && (v1[-1] == ' ' || v1[-1] == '\t' || v1[-1] == '"' || v1[-1] == '\'' || v1[-1] == ',')) v1--;
        while (v0 < v1 && (*v0 == '"' || *v0 == '\'')) v0++;

        size_t klen = (size_t)(k1 - k0);
        size_t vlen = (size_t)(v1 - v0);
        if (klen == 0 || vlen == 0) continue;

        char *dst = NULL;
        size_t cap = 0;
        if (klen == 8 && k0[0]=='S'&&k0[1]=='E'&&k0[2]=='S'&&k0[3]=='S'&&k0[4]=='D'&&k0[5]=='A'&&k0[6]=='T'&&k0[7]=='A') {
            dst = sess; cap = sess_cap;
        } else if (klen == 8 && k0[0]=='b'&&k0[1]=='i'&&k0[2]=='l'&&k0[3]=='i'&&k0[4]=='_'&&k0[5]=='j'&&k0[6]=='c'&&k0[7]=='t') {
            dst = jct; cap = jct_cap;
        } else if (klen == 10 && k0[0]=='D'&&k0[1]=='e'&&k0[2]=='d'&&k0[3]=='e'&&k0[4]=='U'&&k0[5]=='s'&&k0[6]=='e'&&k0[7]=='r'&&k0[8]=='I'&&k0[9]=='D') {
            dst = uid; cap = uid_cap;
        } else if (klen == 6 && k0[0]=='b'&&k0[1]=='u'&&k0[2]=='v'&&k0[3]=='i'&&k0[4]=='d'&&k0[5]=='3') {
            dst = b3; cap = b3_cap;
        } else if (klen == 6 && k0[0]=='b'&&k0[1]=='u'&&k0[2]=='v'&&k0[3]=='i'&&k0[4]=='d'&&k0[5]=='4') {
            dst = b4; cap = b4_cap;
        }

        if (dst && cap > 1) {
            size_t n = vlen < (cap - 1) ? vlen : (cap - 1);
            for (size_t i = 0; i < n; ++i) dst[i] = v0[i];
            dst[n] = '\0';
        }
    }

    /* 兼容用户仅粘贴裸 SESSDATA 值（不含 '='，长度 >= 16 且不含空白） */
    if (!has_eq && sess && sess_cap > 1 && !sess[0]) {
        const char *s0 = raw;
        while (*s0 == ' ' || *s0 == '\t' || *s0 == '\r' || *s0 == '\n' || *s0 == '"' || *s0 == '\'') s0++;
        const char *s1 = s0;
        while (*s1 && *s1 != ' ' && *s1 != '\t' && *s1 != '\r' && *s1 != '\n' && *s1 != ';' && *s1 != '"' && *s1 != '\'') s1++;
        size_t slen = (size_t)(s1 - s0);
        if (slen >= 16) {
            size_t n = slen < (sess_cap - 1) ? slen : (sess_cap - 1);
            for (size_t i = 0; i < n; ++i) sess[i] = s0[i];
            sess[n] = '\0';
        }
    }

    return (sess && sess[0]) ? 0 : -1;
}

#endif /* BILI_SDK_AUTH_QR_H */
