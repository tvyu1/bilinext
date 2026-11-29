#include "test_main.h"
#include "ui_lvgl/nav_icons.h"

#include <stdlib.h>

void test_nav_icons(void)
{
    uint8_t bad[16 * 16 * 4];
    CHECK_EQ_INT(nav_icon_render_argb((NavIconId)-1, 20, 0xFFFFFFu, bad), -1);
    CHECK_EQ_INT(nav_icon_render_argb(NAV_ICON_COUNT, 20, 0xFFFFFFu, bad), -1);
    CHECK_EQ_INT(nav_icon_render_argb(NAV_ICON_HOME, 8, 0xFFFFFFu, bad), -1);
    CHECK_EQ_INT(nav_icon_render_argb(NAV_ICON_HOME, 20, 0xFFFFFFu, NULL), -1);

    const int sizes[2] = { 20, 28 };
    for (int si = 0; si < 2; ++si) {
        int sz = sizes[si];
        uint8_t *buf = (uint8_t *)calloc((size_t)sz * (size_t)sz, 4u);
        CHECK(buf != NULL);
        if (!buf) continue;

        for (int id = 0; id < NAV_ICON_COUNT; ++id) {
            uint32_t rgb = (id % 2 == 0) ? 0xFFFFFFu : 0xB8C2D4u;
            CHECK_EQ_INT(nav_icon_render_argb((NavIconId)id, sz, rgb, buf), 0);

            int non_zero = 0;
            int total = sz * sz;
            for (int p = 0; p < total; ++p) {
                uint8_t b = buf[p * 4 + 0];
                uint8_t g = buf[p * 4 + 1];
                uint8_t r = buf[p * 4 + 2];
                uint8_t a = buf[p * 4 + 3];
                CHECK_EQ_INT(b, (uint8_t)(rgb & 0xFFu));
                CHECK_EQ_INT(g, (uint8_t)((rgb >> 8) & 0xFFu));
                CHECK_EQ_INT(r, (uint8_t)((rgb >> 16) & 0xFFu));
                if (a > 0) non_zero++;
            }
            /* 四角保留安全边距（alpha == 0） */
            CHECK_EQ_INT(buf[3], 0);
            CHECK_EQ_INT(buf[((sz - 1) * sz + (sz - 1)) * 4 + 3], 0);
            /* 覆盖率落在 5% ~ 60% 区间，确认无空图或全满块 */
            int pct = (non_zero * 100) / total;
            CHECK(pct >= 5 && pct <= 60);
        }
        free(buf);
    }
}
