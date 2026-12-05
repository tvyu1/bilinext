#ifndef BILI_SDK_WBI_H
#define BILI_SDK_WBI_H

#include <stddef.h>
#include <stdint.h>

/* T3.7 WBI 签名与每日密钥缓存（C-02 / C-39） */
const uint8_t *bs_wbi_mix_table(void);
void           bs_wbi_set_keys(const char *img_key, const char *sub_key);
int            bs_wbi_keys_expired(int today, int64_t now_mono_ms);
int            bs_wbi_sign_at(const char *query, int64_t wts, char *out, size_t n);
int            bs_wbi_sign(const char *query, char *out, size_t n);
int            bs_wbi_refresh_keys(int force);

#endif /* BILI_SDK_WBI_H */
