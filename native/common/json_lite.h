#ifndef COMMON_JSON_LITE_H
#define COMMON_JSON_LITE_H

/*
 * 极简 JSON 取值与轻量扫描辅助函数（无三方依赖）。
 */

#include <stddef.h>
#include <stdint.h>

/* 取整数：命中返回 0；键不存在或不是整数返回 -1。 */
int json_lite_get_int(const char *json, const char *key, int *out);

/* 取 64 位整数（现代 B 站 cid 超过 INT32_MAX 必须用 64 位）：命中返回 0；失败返回 -1。 */
int json_lite_get_i64(const char *json, const char *key, int64_t *out);

/* 取浮点数：命中返回 0；失败返回 -1。 */
int json_lite_get_double(const char *json, const char *key, double *out);

/* 取布尔值或非零整数：true/非0 返回 1，其余返回 0。 */
int json_lite_get_bool(const char *json, const char *key);

/* 取字符串（去引号）：命中返回 0；键不存在或不是字符串返回 -1。 */
int json_lite_get_str(const char *json, const char *key, char *buf, int cap);

/* 结构边界查找与子对象拷贝（返回 heap 分配，调用方 free；失败返回 NULL）。 */
const char *json_find_obj_end(const char *obj, const char *limit);
const char *json_find_arr_end(const char *arr);
const char *json_find_array_bounds(const char *json, const char *key, const char **out_rb);
char       *json_dup_sub_obj(const char *key_scope, const char *key, const char *limit);

/* 公共文本转义 / HTML 标签剥离 / URL 编码辅助函数（供各 api_* 共用，避免重复实现）。 */
void json_unescape_utf8(char *s);
void json_strip_html(char *s);
void json_url_encode(const char *in, char *out, int cap);

#endif /* COMMON_JSON_LITE_H */
