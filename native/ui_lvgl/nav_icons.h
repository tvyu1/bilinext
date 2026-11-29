#ifndef UI_LVGL_NAV_ICONS_H
#define UI_LVGL_NAV_ICONS_H

#include <stdint.h>

#ifndef HOST_TEST
#include "lvgl.h"
#endif

typedef enum {
    NAV_ICON_HOME = 0,    /* 房子：推荐首页 */
    NAV_ICON_HOT,         /* 火焰：热门榜单 */
    NAV_ICON_DYN,         /* 四角星芒：关注动态 */
    NAV_ICON_SEARCH,      /* 放大镜：搜索 */
    NAV_ICON_USER,        /* 人像：我的 / 登录 */
    NAV_ICON_HISTORY,     /* 时钟回溯：历史记录 */
    NAV_ICON_LATER,       /* 队列播放：稍后再看 */
    NAV_ICON_FAV,         /* 五角星：我的收藏 */
    NAV_ICON_PGC,         /* 双天线小电视：我的追番/追剧 */
    NAV_ICON_CACHE,       /* 下载托盘：离线缓存 */
    NAV_ICON_COUNT
} NavIconId;

/* 纯 C 2x2 超采样有向距离场图标渲染，输出 ARGB8888 (BGRA 字节序)，宽高均为 sz 像素 */
int nav_icon_render_argb(NavIconId id, int sz, uint32_t rgb, uint8_t *out_bgra);

#ifndef HOST_TEST
const lv_image_dsc_t *nav_icon_get_dsc(NavIconId id, int sz, int active);
void                  nav_icons_clear_cache(void);
#endif

#endif /* UI_LVGL_NAV_ICONS_H */
