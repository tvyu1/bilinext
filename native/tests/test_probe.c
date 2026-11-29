/* T1.1：probe_display 单测——用路径注入验证三级降级链，不依赖真实设备文件。 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test_main.h"
#include "bridge/probe.h"

static char g_cfg[256];
static char g_sysfs[256];
static char g_fb_missing[256];

static int write_file(const char *path, const char *content)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fputs(content, f);
    fclose(f);
    return 0;
}

/* 设备实测 cfg.json 的 screen 段（逻辑值已是 640x172，无需旋转） */
static const char *CFG_CONTENT =
    "{\"screen\":{\"width\":640,\"height\":172,\"direction\":270,\"bpp\":16}}\n";

/* sysfs 的 virtual_size 是**物理**值 172,640；按 dir=270 应换算成 640x172 */
static const char *SYSFS_CONTENT = "172,640\n";

void test_probe(void)
{
    DisplayInfo di;
    int pid = (int)getpid();

    snprintf(g_cfg, sizeof g_cfg, "/tmp/bili_probe_cfg_%d.json", pid);
    snprintf(g_sysfs, sizeof g_sysfs, "/tmp/bili_probe_sysfs_%d.txt", pid);
    snprintf(g_fb_missing, sizeof g_fb_missing, "/tmp/bili_probe_no_fb_%d", pid);

    /* 第一级：cfg.json 命中 -> source=0，字段逐项核对 */
    CHECK_EQ_INT(write_file(g_cfg, CFG_CONTENT), 0);
    probe_set_paths(g_cfg, g_fb_missing, g_sysfs);
    CHECK_EQ_INT(probe_display(&di), 0);
    CHECK_EQ_INT(di.source, 0);
    CHECK_EQ_INT(di.w, 640);
    CHECK_EQ_INT(di.h, 172);
    CHECK_EQ_INT(di.dir, 270);
    CHECK_EQ_INT(di.bpp, 16);

    /* 第二级：cfg 缺失 -> fb ioctl 打不开 -> sysfs 命中，物理 172x640 按 270 旋转 */
    probe_set_paths("/nonexistent/cfg.json", g_fb_missing, g_sysfs);
    CHECK_EQ_INT(write_file(g_sysfs, SYSFS_CONTENT), 0);
    CHECK_EQ_INT(probe_display(&di), 0);
    CHECK_EQ_INT(di.source, 1);
    CHECK_EQ_INT(di.w, 640);
    CHECK_EQ_INT(di.h, 172);
    CHECK_EQ_INT(di.dir, 270);

    /* 第三级：全部不可用 -> 兜底 source=3 且仍是 640x172（C-06 允许的唯一字面量位置） */
    probe_set_paths("/nonexistent/cfg.json", g_fb_missing, "/nonexistent/virtual_size");
    CHECK_EQ_INT(probe_display(&di), 0);
    CHECK_EQ_INT(di.source, 3);
    CHECK_EQ_INT(di.w, 640);
    CHECK_EQ_INT(di.h, 172);

    /* 空指针：必须安全返回 -1 */
    CHECK_EQ_INT(probe_display(NULL), -1);

    /* A6PRO 560x170：cfg.json 与 sysfs 物理 170,560 探测 */
    CHECK_EQ_INT(write_file(g_cfg, "{\"screen\":{\"width\":560,\"height\":170,\"direction\":270,\"bpp\":16}}\n"), 0);
    probe_set_paths(g_cfg, g_fb_missing, g_sysfs);
    CHECK_EQ_INT(probe_display(&di), 0);
    CHECK_EQ_INT(di.source, 0);
    CHECK_EQ_INT(di.w, 560);
    CHECK_EQ_INT(di.h, 170);
    CHECK_EQ_INT(di.dir, 270);

    probe_set_paths("/nonexistent/cfg.json", g_fb_missing, g_sysfs);
    CHECK_EQ_INT(write_file(g_sysfs, "170,560\n"), 0);
    CHECK_EQ_INT(probe_display(&di), 0);
    CHECK_EQ_INT(di.source, 1);
    CHECK_EQ_INT(di.w, 560);
    CHECK_EQ_INT(di.h, 170);
    CHECK_EQ_INT(di.dir, 270);

    /* 还原默认路径，避免影响其它用例 */
    probe_set_paths(NULL, NULL, NULL);
    remove(g_cfg);
    remove(g_sysfs);
}
