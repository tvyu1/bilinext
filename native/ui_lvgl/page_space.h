#ifndef UI_LVGL_PAGE_SPACE_H
#define UI_LVGL_PAGE_SPACE_H

#include "bili_sdk/api_space.h"
#include <stdint.h>

/* P1 UP 主空间页：防风控（切合集才懒加载） + 投稿/合集顺序连播 */
int  pg_space_build(void);
void pg_space_destroy(void);
void pg_space_set_loading(int64_t mid, const char *name);
void pg_space_set_info(const BsSpaceInfo *info);
void pg_space_set_avatar(const uint8_t *bgra, int w, int h);
void pg_space_set_archives(const BsSpaceArchive *items, int n, int append, int has_more, const char *err);
void pg_space_set_seasons(const BsSpaceSeason *items, int n, const char *err);
void pg_space_set_season_archives(const char *season_name, const BsSpaceArchive *items, int n, const char *err);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_space_create(lv_obj_t *parent);
#endif

#endif /* UI_LVGL_PAGE_SPACE_H */
