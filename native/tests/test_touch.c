/* T1.4：触摸归一化映射与设备节点探测链单测（不依赖真机设备节点）。
 * 覆盖：同向直接映射、竖屏物理坐标 270° 旋转、A6PRO 560x170、量程为零、clamp 边界、
 *       cfg.json device.tp -> hyn_ts -> axs_ts -> event2 解析链。 */
#include "test_main.h"
#include "bridge/touch_evdev.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int make_dummy_file(const char *path, const char *content)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (content) fputs(content, f);
    fclose(f);
    return 0;
}

void test_probe_map_touch(void)
{
    int lx, ly;

    /* 1) maxX > maxY：与横向逻辑屏同向，直接等比映射 */
    probe_map_touch(0, 0, 800, 480, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 0);
    CHECK_EQ_INT(ly, 0);

    probe_map_touch(800, 480, 800, 480, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 639);   /* W-1（clamp） */
    CHECK_EQ_INT(ly, 171);   /* H-1（clamp） */

    probe_map_touch(400, 240, 800, 480, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 320);
    CHECK_EQ_INT(ly, 86);

    /* 2) maxX < maxY：竖屏物理坐标，先 270° 旋转
     *    lx = rawY * W / maxY ；ly = (maxX - rawX) * H / maxX
     *    Y09 实测：物理 172x640 量程、逻辑 640x172 */
    probe_map_touch(0, 0, 172, 640, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 0);
    CHECK_EQ_INT(ly, 171);   /* (172-0)*172/172 = 172 -> clamp 171 */

    probe_map_touch(172, 640, 172, 640, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 639);
    CHECK_EQ_INT(ly, 0);     /* (172-172)*172/172 = 0 */

    probe_map_touch(86, 320, 172, 640, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 320);   /* 320*640/640 */
    CHECK_EQ_INT(ly, 86);    /* (172-86)*172/172 */

    /* 3) 非法量程：输出 0,0 而不是除零 */
    lx = 99; ly = 99;
    probe_map_touch(10, 10, 0, 100, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 0);
    CHECK_EQ_INT(ly, 0);
    probe_map_touch(10, 10, 100, -5, 640, 172, &lx, &ly);
    CHECK_EQ_INT(lx, 0);
    CHECK_EQ_INT(ly, 0);

    /* 4) 越界原始值必须被 clamp 在 [0, W-1] x [0, H-1] */
    probe_map_touch(-50, -50, 800, 480, 640, 172, &lx, &ly);
    CHECK(lx >= 0 && lx < 640);
    CHECK(ly >= 0 && ly < 172);
    probe_map_touch(99999, 99999, 800, 480, 640, 172, &lx, &ly);
    CHECK(lx >= 0 && lx < 640);
    CHECK(ly >= 0 && ly < 172);

    /* 5) 空指针不得崩 */
    probe_map_touch(1, 2, 800, 480, 640, 172, NULL, &ly);
    probe_map_touch(1, 2, 800, 480, 640, 172, &lx, NULL);

    /* 6) A6PRO 560x170：横向同向 & 竖屏 170x560 270° 旋转 */
    probe_map_touch(280, 85, 560, 170, 560, 170, &lx, &ly);
    CHECK_EQ_INT(lx, 280);
    CHECK_EQ_INT(ly, 85);
    probe_map_touch(560, 170, 560, 170, 560, 170, &lx, &ly);
    CHECK_EQ_INT(lx, 559);
    CHECK_EQ_INT(ly, 169);

    probe_map_touch(0, 0, 170, 560, 560, 170, &lx, &ly);
    CHECK_EQ_INT(lx, 0);
    CHECK_EQ_INT(ly, 169);
    probe_map_touch(170, 560, 170, 560, 560, 170, &lx, &ly);
    CHECK_EQ_INT(lx, 559);
    CHECK_EQ_INT(ly, 0);
    probe_map_touch(85, 280, 170, 560, 560, 170, &lx, &ly);
    CHECK_EQ_INT(lx, 280);
    CHECK_EQ_INT(ly, 85);

    /* 7) 触摸设备路径解析链：cfg.json device.tp -> hyn_ts -> axs_ts -> event2 */
    {
        int pid = (int)getpid();
        char cfg[128], d0[128], d1[128], d2[128], missing_tp[128], out[128];
        char cfg_body[512];

        snprintf(cfg, sizeof cfg, "/tmp/bili_touch_cfg_%d.json", pid);
        snprintf(d0, sizeof d0, "/tmp/bili_touch_hyn_%d", pid);
        snprintf(d1, sizeof d1, "/tmp/bili_touch_axs_%d", pid);
        snprintf(d2, sizeof d2, "/tmp/bili_touch_ev2_%d", pid);
        snprintf(missing_tp, sizeof missing_tp, "/tmp/bili_touch_missing_tp_%d", pid);

        remove(cfg); remove(d0); remove(d1); remove(d2); remove(missing_tp);

        /* Case 1: cfg.json 含 tp_direction 且 device.tp 指向 axs -> 优先命中 cfg.json 的 tp，不与 tp_direction 混淆 */
        CHECK_EQ_INT(make_dummy_file(d0, ""), 0);
        CHECK_EQ_INT(make_dummy_file(d1, ""), 0);
        CHECK_EQ_INT(make_dummy_file(d2, ""), 0);
        snprintf(cfg_body, sizeof cfg_body,
                 "{\"screen\":{\"width\":560,\"height\":170,\"tp_direction\":0},"
                 "\"device\":{\"fb\":\"/dev/fb0\",\"tp\":\"%s\"}}",
                 d1);
        CHECK_EQ_INT(make_dummy_file(cfg, cfg_body), 0);
        touch_set_paths(cfg, d0, d1, d2);
        CHECK_EQ_INT(touch_resolve_device_path(out, (int)sizeof out), 0);
        CHECK(strcmp(out, d1) == 0);

        /* Case 2: cfg 缺失，dev0 (hyn_ts 槽位) 存在 -> 命中 dev0 */
        touch_set_paths("/tmp/nonexistent_cfg_for_touch.json", d0, d1, d2);
        CHECK_EQ_INT(touch_resolve_device_path(out, (int)sizeof out), 0);
        CHECK(strcmp(out, d0) == 0);

        /* Case 3: cfg 与 dev0 缺失，dev1 (axs_ts 槽位) 存在 -> 命中 dev1 */
        remove(d0);
        CHECK_EQ_INT(touch_resolve_device_path(out, (int)sizeof out), 0);
        CHECK(strcmp(out, d1) == 0);

        /* Case 4: cfg/dev0/dev1 全缺失，dev2 (event2 槽位) 存在 -> 命中 dev2 */
        remove(d1);
        CHECK_EQ_INT(touch_resolve_device_path(out, (int)sizeof out), 0);
        CHECK(strcmp(out, d2) == 0);

        /* Case 5: cfg.json 的 tp 指向不存在路径 -> 顺延命中 dev1 (axs_ts 槽位) */
        CHECK_EQ_INT(make_dummy_file(d1, ""), 0);
        snprintf(cfg_body, sizeof cfg_body, "{\"device\":{\"tp\":\"%s\"}}", missing_tp);
        CHECK_EQ_INT(make_dummy_file(cfg, cfg_body), 0);
        touch_set_paths(cfg, d0, d1, d2);
        CHECK_EQ_INT(touch_resolve_device_path(out, (int)sizeof out), 0);
        CHECK(strcmp(out, d1) == 0);

        /* Case 6: 全部候选缺失 -> 返回 -1 */
        remove(cfg); remove(d1); remove(d2);
        CHECK_EQ_INT(touch_resolve_device_path(out, (int)sizeof out), -1);

        touch_set_paths(NULL, NULL, NULL, NULL);
    }
}
