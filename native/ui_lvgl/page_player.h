#ifndef UI_LVGL_PAGE_PLAYER_H
#define UI_LVGL_PAGE_PLAYER_H

#include <stdint.h>

typedef struct {
    char user[48];
    char text[192];
    int  like;
} PlayerComment;

/* T3.3 播放器工作台态页（C-36 / C-42） */
int  pg_player_build(void);
void pg_player_destroy(void);
void pg_player_set_progress(int64_t pos_ms, int64_t dur_ms); /* 入参一律毫秒 */
void pg_player_set_meta(const char *title, const char *up, const char *status);
void pg_player_set_video_ready(int ready);
void pg_player_set_speed(float speed);
void pg_player_set_danmaku(int on);
void pg_player_set_triple_state(int done);
void pg_player_set_cache_state(int state);
void pg_player_set_comments(const PlayerComment *items, int n);
int  pg_player_bar_ratio_q10(void);                           /* 0..1024，供单测 */
int  pg_player_video_rect(int *x, int *y, int *w, int *h);    /* 代理 vp_current() */
void pg_player_seek_by_dx(int delta_ms);
int  pg_player_format_ms(int64_t ms, char *buf, int cap);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_player_create(lv_obj_t *parent);
#endif

#endif /* UI_LVGL_PAGE_PLAYER_H */
