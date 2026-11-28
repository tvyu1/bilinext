#ifndef COMMON_JSON_LITE_H
#define COMMON_JSON_LITE_H

/*
 * 极简 JSON 取值（只为读设备 cfg.json 的少量整数字段，够用即止）。
 * 不引入任何三方 JSON 库，保持 gang.txt §2.2 的依赖清单不变（T1.1 接口契约）。
 *
 * 约束：只支持"平坦或嵌套对象里的唯一键名"这种朴素查找——同名键出现多次时取第一个。
 * cfg.json 里的 width/height/direction/bpp 均唯一，满足需求。
 */

#include <stdint.h>

/* 取整数：命中返回 0；键不存在或不是整数返回 -1。 */
int json_lite_get_int(const char *json, const char *key, int *out);

/* 取 64 位整数（现代 B 站 cid 超过 INT32_MAX 必须用 64 位）：命中返回 0；失败返回 -1。 */
int json_lite_get_i64(const char *json, const char *key, int64_t *out);

/* 取字符串（去引号）：命中返回 0；键不存在或不是字符串返回 -1。 */
int json_lite_get_str(const char *json, const char *key, char *buf, int cap);

#endif /* COMMON_JSON_LITE_H */
