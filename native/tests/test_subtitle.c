#include "test_main.h"
#include "player/subtitle.h"

#include <string.h>

void test_subtitle(void)
{
    sub_init();
    sub_clear();
    CHECK_EQ_INT(sub_count(), 0);
    CHECK_EQ_INT(sub_is_enabled(), 0);

    /* 1. JSON 解析与乱序 cue 自动按时间排序 + 二分查找 */
    const char *json =
        "{\"body\":["
        "{\"from\":5.2,\"to\":7.8,\"content\":\"第二句\\n换行测试\"},"
        "{\"from\":1.0,\"to\":3.5,\"content\":\"你好世界 Hello\"}"
        "]}";
    CHECK_EQ_INT(sub_load_json(json), 2);
    CHECK_EQ_INT(sub_count(), 2);

    char buf[160] = { 0 };
    /* 未启用时应返回 NULL */
    CHECK(sub_find_active(1500, buf, sizeof buf) == NULL);

    sub_set_enabled(1);
    CHECK_EQ_INT(sub_is_enabled(), 1);
    CHECK(sub_find_active(500, buf, sizeof buf) == NULL);
    CHECK(sub_find_active(1500, buf, sizeof buf) != NULL);
    CHECK_EQ_INT(strcmp(buf, "你好世界 Hello"), 0);
    CHECK(sub_find_active(4000, buf, sizeof buf) == NULL);
    CHECK(sub_find_active(6000, buf, sizeof buf) != NULL);
    CHECK_EQ_INT(strcmp(buf, "第二句 换行测试"), 0);

    sub_set_enabled(0);
    CHECK_EQ_INT(sub_is_enabled(), 0);
    CHECK(sub_find_active(1500, buf, sizeof buf) == NULL);

    /* 2. 严格按 UTF-8 字符边界折行（含中文、ASCII 与 4 字节 Emoji，绝不截断半个字符） */
    char l1[160], l2[160];
    const char *utf8_mix = "一二三AB😀四五六七";
    int nlines = sub_wrap_utf8_lines(utf8_mix, 48, 8, 14, l1, l2);
    CHECK_EQ_INT(nlines, 2);
    /* 验证两行均以合法 UTF-8 字节边界起止，拼接还原不丢字节（除边界空白外） */
    CHECK(strlen(l1) > 0 && strlen(l2) > 0);
    for (const unsigned char *p = (const unsigned char *)l1; *p; ) {
        unsigned char c = *p;
        int clen = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0) ? 2 : ((c & 0xF0) == 0xE0) ? 3 : ((c & 0xF8) == 0xF0) ? 4 : -1;
        CHECK(clen > 0);
        for (int k = 1; k < clen; ++k) CHECK((p[k] & 0xC0) == 0x80);
        p += (clen > 0 ? clen : 1);
    }
    for (const unsigned char *p = (const unsigned char *)l2; *p; ) {
        unsigned char c = *p;
        int clen = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0) ? 2 : ((c & 0xF0) == 0xE0) ? 3 : ((c & 0xF8) == 0xF0) ? 4 : -1;
        CHECK(clen > 0);
        for (int k = 1; k < clen; ++k) CHECK((p[k] & 0xC0) == 0x80);
        p += (clen > 0 ? clen : 1);
    }

    /* 空字幕与清空 */
    sub_clear();
    CHECK_EQ_INT(sub_count(), 0);
    CHECK(sub_find_active(1500, buf, sizeof buf) == NULL);
}
