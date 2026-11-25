#ifndef BILI_SDK_AUTH_QR_H
#define BILI_SDK_AUTH_QR_H

#include <stddef.h>

/* T3.7 鉴权与扫码状态机（C-08 / C-39） */
int         bs_auth_init(const char *userdisk_dir);
int         bs_auth_qr_start(char *url_out, size_t n);
int         bs_auth_qr_poll(int *state); /* 0 待扫 1 已扫待确认 2 成功 3 过期 -1 网络错 */
int         bs_auth_is_login(void);
const char *bs_auth_cookie(void);
int         bs_auth_refresh(void);
int         bs_auth_clear(void);
const char *bs_auth_jct(void);
const char *bs_auth_uid(void);

#endif /* BILI_SDK_AUTH_QR_H */
