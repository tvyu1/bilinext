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

#endif /* BILI_SDK_AUTH_QR_H */
