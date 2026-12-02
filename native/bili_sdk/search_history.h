#ifndef BILI_SDK_SEARCH_HISTORY_H
#define BILI_SDK_SEARCH_HISTORY_H

#include <stddef.h>

#define SH_MAX_ITEMS 16
#define SH_MAX_LEN   96

typedef struct {
    char items[SH_MAX_ITEMS][SH_MAX_LEN];
    int  count;
} SearchHistory;

/* 初始化空历史表 */
void sh_init(SearchHistory *h);

/* UTF-8 字符边界安全的首尾去空白截断拷贝，返回写入字节数（不含 '\0'） */
size_t sh_copy_utf8_trimmed(char *dst, size_t dst_cap, const char *src);

/* 新增/置顶关键词（自动去空白、UTF-8 对齐截断、去重 LRU、超上限淘汰最旧）；
 * 返回 1 表示记录有效并写入，0 表示空串忽略，-1 表示参数无效 */
int  sh_add(SearchHistory *h, const char *keyword);

/* 删除指定索引（0..count-1），返回 0 成功，-1 越界 */
int  sh_remove_at(SearchHistory *h, int index);

/* 清空全部记录 */
void sh_clear(SearchHistory *h);

/* 从 JSON 字符串数组文件加载（损坏/缺失容错），返回加载条数（>=0），参数非法返回 -1 */
int  sh_load(SearchHistory *h, const char *path);

/* 原子持久化保存为 JSON 字符串数组（写 .tmp 后 rename），返回 0 成功，-1 失败 */
int  sh_save(const SearchHistory *h, const char *path);

#endif /* BILI_SDK_SEARCH_HISTORY_H */
