/* T1.4：触摸归一化映射单测（纯函数，不依赖设备）。
 * 覆盖：同向直接映射、竖屏物理坐标 270° 旋转、量程为零、clamp 边界。 */
#include "test_main.h"
#include "bridge/touch_evdev.h"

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
}
