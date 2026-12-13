#ifndef UI_LVGL_PAGE_PLAYER_H
#define UI_LVGL_PAGE_PLAYER_H

#include "bili_sdk/api_player.h"
#include <stdint.h>

typedef struct {
    int64_t rpid;
    int     rcount;
    char    user[48];
    char    text[192];
    int     like;
} PlayerComment;

typedef struct {
    char    bvid[32];
    int64_t cid;
    int64_t ep_id;
    char    title[192];
    char    sub[64];
    int     dur_s;
} PlayerListEntry;

/* T3.3 / P1 / PGC 播放器工作台态页（C-36 / C-42） */
int  pg_player_build(void);
void pg_player_destroy(void);
void pg_player_set_progress(int64_t pos_ms, int64_t dur_ms); /* 入参一律毫秒 */
void pg_player_set_meta(const char *title, const char *up, const char *status);
void pg_player_set_video_ready(int ready);
void pg_player_set_speed(float speed);
void pg_player_set_danmaku(int on);
void pg_player_set_triple_state(int done);
void pg_player_set_interact_state(int like, int coin, int fav, int toview);
void pg_player_set_cache_state(int state);
void pg_player_set_comments(const PlayerComment *items, int n);
void pg_player_set_comments_ex(const PlayerComment *items, int n, int sort_hot,
                               int has_more, int is_sub_mode, int sub_total);
void pg_player_set_parts(const PlayerListEntry *parts, int n, int cur_idx);
void pg_player_set_related(const PlayerListEntry *items, int n);
void pg_player_set_fav_folders(const char * const *titles, const int64_t *ids,
                               const int *counts, const int *states, int n);
void pg_player_set_dm_settings(int opacity_pct, int max_tracks, int speed_pct, int font_delta, int loop_mode);
void pg_player_set_follow_state(int followed, int is_pgc);
void pg_player_set_pgc_mode(int is_pgc, int followed, const char *badge_info);
void pg_player_set_aux_info(const char *desc, const BsAiSummary *ai,
                            const char tags[][48], int tag_cnt);
void pg_player_set_subtitle_label(const char *label, int available);
void pg_player_open_fav_picker(void);
void pg_player_close_fav_picker(void);
int  pg_player_bar_ratio_q10(void);                           /* 0..1024，供单测 */
int  pg_player_video_rect(int *x, int *y, int *w, int *h);    /* 代理 vp_current() */
void pg_player_seek_by_dx(int delta_ms);
int  pg_player_format_ms(int64_t ms, char *buf, int cap);

#ifndef HOST_TEST
#include "lvgl.h"
lv_obj_t *page_player_create(lv_obj_t *parent);
void      pg_player_cancel_gesture(void);
#endif

#endif /* UI_LVGL_PAGE_PLAYER_H */
