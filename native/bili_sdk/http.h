#ifndef BILI_SDK_HTTP_H
#define BILI_SDK_HTTP_H

/* HTTP/2 客户端（T3.7 / C-23 / C-39）
 * 返回：0 成功；-1 参数；-2 连接；-3 HTTP>=400；-4 非 JSON；-5 OOM */
int  bs_http_get_json(const char *url, const char *referer, char **out);
int  bs_http_post_json(const char *url, const char *referer, const char *form, char **out);
void bs_http_free(char *p);

#endif /* BILI_SDK_HTTP_H */
