/* T1.1：json_lite 单测——用设备实测的 cfg.json 片段作为输入，避免"自造格式自测自过"。 */
#include <string.h>

#include "test_main.h"
#include "common/json_lite.h"

/* 与设备 /etc/miniapp/resources/cfg.json 的 screen 段同构（实测内容，2026-11-24）。 */
static const char *CFG_LIKE =
    "{\n"
    "\t\"screen\": {\n"
    "\t\t\"width\": 640,\n"
    "\t\t\"height\": 172,\n"
    "\t\t\"xoffset\": 0,\n"
    "\t\t\"yoffset\": 0,\n"
    "\t\t\"dbuffer\": true,\n"
    "\t\t\"direction\": 270,\n"
    "\t\t\"tp_direction\": 0,\n"
    "\t\t\"fps_max\": 45,\n"
    "\t\t\"bpp\": 16\n"
    "\t},\n"
    "\t\"device\": {\n"
    "\t\t\"fb\": \"/dev/fb0\",\n"
    "\t\t\"tp\": \"/dev/input/by-path/hyn_ts\"\n"
    "\t}\n"
    "}\n";

void test_json_lite(void)
{
    int v = 0;
    char s[64];

    /* 命中：整数 */
    CHECK_EQ_INT(json_lite_get_int(CFG_LIKE, "width", &v), 0);
    CHECK_EQ_INT(v, 640);
    CHECK_EQ_INT(json_lite_get_int(CFG_LIKE, "height", &v), 0);
    CHECK_EQ_INT(v, 172);
    CHECK_EQ_INT(json_lite_get_int(CFG_LIKE, "direction", &v), 0);
    CHECK_EQ_INT(v, 270);
    CHECK_EQ_INT(json_lite_get_int(CFG_LIKE, "bpp", &v), 0);
    CHECK_EQ_INT(v, 16);

    /* 命中：字符串（去引号） */
    CHECK_EQ_INT(json_lite_get_str(CFG_LIKE, "fb", s, (int)sizeof s), 0);
    CHECK(strcmp(s, "/dev/fb0") == 0);

    /* 未命中与非法输入 */
    CHECK_EQ_INT(json_lite_get_int(CFG_LIKE, "no_such_key", &v), -1);
    CHECK_EQ_INT(json_lite_get_int(NULL, "width", &v), -1);
    CHECK_EQ_INT(json_lite_get_int(CFG_LIKE, "width", NULL), -1);
    /* 键存在但不是字符串（width 是整数） */
    CHECK_EQ_INT(json_lite_get_str(CFG_LIKE, "width", s, (int)sizeof s), -1);
    /* 缓冲区过小必须安全失败而不是越界写 */
    CHECK_EQ_INT(json_lite_get_str(CFG_LIKE, "fb", s, 1), -1);

    /* 64 位整数（现代 B 站 cid 超过 INT32_MAX） */
    int64_t c64 = 0;
    CHECK_EQ_INT(json_lite_get_i64("{\"cid\":25876543210}", "cid", &c64), 0);
    CHECK(c64 == 25876543210LL);
    CHECK_EQ_INT(json_lite_get_i64("{\"cid\":25876543210}", "missing", &c64), -1);
}
