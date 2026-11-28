#ifndef UI_LVGL_PAGE_PODCAST_H
#define UI_LVGL_PAGE_PODCAST_H

#include <stdint.h>
#include "player/play_config.h"

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_podcast_create(lv_obj_t *parent);
void      page_podcast_destroy(void);
#endif

int pg_podcast_enter(int64_t bvid, int64_t cid);
int pg_podcast_enter_cfg(const PlayConfig *cfg);
int pg_podcast_exit(void);
void pg_podcast_set_meta(const char *title, const char *up);
int pg_podcast_set_timer(int minutes);
int pg_podcast_cover_side(void);
int pg_podcast_is_active(void);
int pg_podcast_screen_off(void);
int pg_podcast_wake(void);

#endif /* UI_LVGL_PAGE_PODCAST_H */
