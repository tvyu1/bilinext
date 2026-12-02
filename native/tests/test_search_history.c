#include "test_main.h"
#include "bili_sdk/search_history.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int is_valid_utf8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        if (*p < 0x80u) {
            p += 1;
        } else if (*p >= 0xC2u && *p <= 0xDFu) {
            if ((p[1] & 0xC0u) != 0x80u) return 0;
            p += 2;
        } else if (*p >= 0xE0u && *p <= 0xEFu) {
            if ((p[1] & 0xC0u) != 0x80u || (p[2] & 0xC0u) != 0x80u) return 0;
            if (*p == 0xE0u && p[1] < 0xA0u) return 0;
            if (*p == 0xEDu && p[1] >= 0xA0u) return 0;
            p += 3;
        } else if (*p >= 0xF0u && *p <= 0xF4u) {
            if ((p[1] & 0xC0u) != 0x80u || (p[2] & 0xC0u) != 0x80u ||
                (p[3] & 0xC0u) != 0x80u) return 0;
            if (*p == 0xF0u && p[1] < 0x90u) return 0;
            if (*p == 0xF4u && p[1] >= 0x90u) return 0;
            p += 4;
        } else {
            return 0;
        }
    }
    return 1;
}

void test_search_history(void)
{
    SearchHistory h;
    sh_init(&h);
    CHECK_EQ_INT(h.count, 0);

    /* 空串与纯空白应忽略 */
    CHECK_EQ_INT(sh_add(&h, ""), 0);
    CHECK_EQ_INT(sh_add(&h, "   \t\r\n  "), 0);
    CHECK_EQ_INT(h.count, 0);

    /* 基本插入、去空白与 LRU 置顶去重 */
    CHECK_EQ_INT(sh_add(&h, "  鬼畜  "), 1);
    CHECK_EQ_INT(sh_add(&h, "科技美学"), 1);
    CHECK_EQ_INT(sh_add(&h, "BV1xx411c7mD"), 1);
    CHECK_EQ_INT(h.count, 3);
    CHECK_EQ_INT(strcmp(h.items[0], "BV1xx411c7mD"), 0);
    CHECK_EQ_INT(strcmp(h.items[1], "科技美学"), 0);
    CHECK_EQ_INT(strcmp(h.items[2], "鬼畜"), 0);

    /* 再次搜索已有词，移动到队首且不增加总数 */
    CHECK_EQ_INT(sh_add(&h, "鬼畜"), 1);
    CHECK_EQ_INT(h.count, 3);
    CHECK_EQ_INT(strcmp(h.items[0], "鬼畜"), 0);
    CHECK_EQ_INT(strcmp(h.items[1], "BV1xx411c7mD"), 0);

    /* 单条删除与越界保护 */
    CHECK_EQ_INT(sh_remove_at(&h, -1), -1);
    CHECK_EQ_INT(sh_remove_at(&h, 3), -1);
    CHECK_EQ_INT(sh_remove_at(&h, 1), 0);
    CHECK_EQ_INT(h.count, 2);
    CHECK_EQ_INT(strcmp(h.items[0], "鬼畜"), 0);
    CHECK_EQ_INT(strcmp(h.items[1], "科技美学"), 0);

    /* 超过 SH_MAX_ITEMS(16) 时淘汰最旧项 */
    sh_clear(&h);
    for (int i = 0; i < 20; ++i) {
        char kw[32];
        snprintf(kw, sizeof kw, "kw_%02d", i);
        CHECK_EQ_INT(sh_add(&h, kw), 1);
    }
    CHECK_EQ_INT(h.count, SH_MAX_ITEMS);
    CHECK_EQ_INT(strcmp(h.items[0], "kw_19"), 0);
    CHECK_EQ_INT(strcmp(h.items[SH_MAX_ITEMS - 1], "kw_04"), 0);

    /* UTF-8 字符边界对齐截断测试（3 字节中文 / 2 字节拉丁 / 4 字节 Emoji） */
    char long_cn[256];
    long_cn[0] = '\0';
    for (int i = 0; i < 40; ++i) strcat(long_cn, "测"); /* 40 * 3 = 120 字节 */
    sh_clear(&h);
    CHECK_EQ_INT(sh_add(&h, long_cn), 1);
    CHECK_EQ_INT((int)strlen(h.items[0]), 93); /* 31 * 3 = 93 <= 95 */
    CHECK(is_valid_utf8(h.items[0]));

    char mix_cn[256];
    strcpy(mix_cn, "A");
    for (int i = 0; i < 40; ++i) strcat(mix_cn, "汉"); /* 1 + 120 字节 */
    CHECK_EQ_INT(sh_add(&h, mix_cn), 1);
    CHECK_EQ_INT((int)strlen(h.items[0]), 94); /* 1 + 31 * 3 = 94 <= 95 */
    CHECK(is_valid_utf8(h.items[0]));

    char long_emoji[256];
    strcpy(long_emoji, "ab");
    for (int i = 0; i < 30; ++i) strcat(long_emoji, "\xF0\x9F\x98\x80"); /* 2 + 120 字节 */
    CHECK_EQ_INT(sh_add(&h, long_emoji), 1);
    CHECK_EQ_INT((int)strlen(h.items[0]), 94); /* 2 + 23 * 4 = 94 <= 95 */
    CHECK(is_valid_utf8(h.items[0]));

    char long_2b[256];
    strcpy(long_2b, "x");
    for (int i = 0; i < 60; ++i) strcat(long_2b, "\xC3\xA9"); /* 1 + 120 字节 */
    CHECK_EQ_INT(sh_add(&h, long_2b), 1);
    CHECK_EQ_INT((int)strlen(h.items[0]), 95); /* 1 + 47 * 2 = 95 */
    CHECK(is_valid_utf8(h.items[0]));

    /* JSON 持久化往返（含引号、反斜杠、中文、直达号） */
    const char *path = "/tmp/bilipen_test_search_hist.json";
    const char *tmp_path = "/tmp/bilipen_test_search_hist.json.tmp";
    unlink(path);
    unlink(tmp_path);

    sh_clear(&h);
    sh_add(&h, "a\"b\\c");
    sh_add(&h, "番剧 ss12345");
    sh_add(&h, "影视飓风");
    CHECK_EQ_INT(sh_save(&h, path), 0);
    CHECK(access(tmp_path, F_OK) != 0); /* 原子 rename 后不遗留 .tmp */

    SearchHistory h2;
    CHECK_EQ_INT(sh_load(&h2, path), 3);
    CHECK_EQ_INT(h2.count, 3);
    CHECK_EQ_INT(strcmp(h2.items[0], "影视飓风"), 0);
    CHECK_EQ_INT(strcmp(h2.items[1], "番剧 ss12345"), 0);
    CHECK_EQ_INT(strcmp(h2.items[2], "a\"b\\c"), 0);

    /* 损坏文件与缺失文件容错 */
    FILE *bad = fopen(path, "wb");
    CHECK(bad != NULL);
    if (bad) {
        fputs("{corrupted_json", bad);
        fclose(bad);
    }
    CHECK_EQ_INT(sh_load(&h2, path), 0);
    CHECK_EQ_INT(h2.count, 0);

    unlink(path);
    CHECK_EQ_INT(sh_load(&h2, path), 0);
    CHECK_EQ_INT(h2.count, 0);
    printf("[PASS] search_history all checks\n");
}
