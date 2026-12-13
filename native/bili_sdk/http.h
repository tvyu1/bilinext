#ifndef BILI_SDK_HTTP_H
#define BILI_SDK_HTTP_H

#include <stddef.h>
#include <stdint.h>

/* HTTP/1.1 客户端（T3.7 / C-23 / C-39；兼容无 nghttp2 的精简固件 libcurl）
 * 返回：0 成功；-1 参数；-2 连接/已取消；-3 HTTP>=400；-4 非 JSON；-5 OOM */
int  bs_http_get_json(const char *url, const char *referer, char **out);
int  bs_http_get_json_status(const char *url, const char *referer, char **out, long *out_http_code);
int  bs_http_get_json_cancel(const char *url, const char *referer, char **out,
                             const uint32_t *gen_ptr, uint32_t expected_gen);
int  bs_http_get_json_cookies(const char *url, const char *referer, char **out,
                              char *cookie_hdrs, size_t cookie_cap);
int  bs_http_post_json(const char *url, const char *referer, const char *form, char **out);
int  bs_http_post_json_body(const char *url, const char *referer, const char *json_body, char **out);
int  bs_http_get_bytes(const char *url, const char *referer, uint8_t **out, size_t *out_len);
int  bs_http_get_bytes_cancel(const char *url, const char *referer, uint8_t **out, size_t *out_len,
                              const uint32_t *gen_ptr, uint32_t expected_gen);
void bs_http_pool_drain(void);
void bs_http_free(char *p);

#endif /* BILI_SDK_HTTP_H */
