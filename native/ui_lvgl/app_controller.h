#ifndef UI_LVGL_APP_CONTROLLER_H
#define UI_LVGL_APP_CONTROLLER_H

#include <stdint.h>
#include "common/app_prefs.h"

typedef struct {
    char    bvid[32];
    int64_t cid;
    int64_t aid;
    int64_t ep_id;
    int64_t season_id;
    int     is_pgc;
    int64_t start_ms;
    int     dur_s;
    int     offline;
    char    title[192];
    char    up[64];
} AppQueueItem;

/* 正常用户模式业务控制器 */
void app_ctrl_start(void);
void app_ctrl_stop(void);
void app_ctrl_tick(void);

/* 首页 / 热门榜单 / 动态 UP 筛选 / 无缝翻页 */
void app_ctrl_load_tab(int tab);
void app_ctrl_refresh_tab(void);
void app_ctrl_load_more_home(void);
void app_ctrl_set_hot_sub(int sub);
void app_ctrl_set_dyn_up(int64_t mid);
void app_ctrl_home_viewport_changed(int vis_first, int vis_last);

/* 起播与连播队列 */
void app_ctrl_open_video(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s);
void app_ctrl_open_video_at(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s, int64_t start_ms);
void app_ctrl_open_video_by_aid(int64_t aid);
void app_ctrl_open_pgc(int64_t season_id, int64_t ep_id, const char *title);
void app_ctrl_open_offline_video(const char *bvid, int64_t cid, const char *title, const char *up, int64_t dur_ms);
void app_ctrl_set_play_queue(const AppQueueItem *items, int n, int cur_idx, int kind);

/* 搜索（热搜 / 历史 / 默认词 / 联想 / 分类排序翻页 / 直达 / 标签跳转） */
void app_ctrl_search(const char *keyword);
void app_ctrl_search_init(void);
void app_ctrl_search_enter_fresh(void);
void app_ctrl_search_back_discovery(void);
void app_ctrl_search_set_kind(int kind);
void app_ctrl_search_cycle_sort(void);
void app_ctrl_search_load_more(void);
void app_ctrl_search_reset_hot(void);
void app_ctrl_search_tag(const char *tag);
void app_ctrl_search_history_remove(int idx);
void app_ctrl_search_history_clear(void);
void app_ctrl_search_viewport_changed(int vis_first, int vis_last);

/* 播放器控制与 P1/PGC 辅助 */
void  app_ctrl_cycle_speed(void);
void  app_ctrl_set_temp_speed(float sp);
float app_ctrl_speed(void);
void  app_ctrl_toggle_danmaku(void);
int   app_ctrl_danmaku_on(void);
void  app_ctrl_enter_podcast(void);
void  app_ctrl_triple(void);
void  app_ctrl_toggle_like(void);
void  app_ctrl_coin(void);
void  app_ctrl_toview_add(void);
void  app_ctrl_load_fav_folders(void);
void  app_ctrl_fav_toggle(int64_t media_id, int add);
void  app_ctrl_select_part(int idx);
void  app_ctrl_open_related(int idx);
void  app_ctrl_comments_set_sort(int sort_hot);
void  app_ctrl_comments_load_more(void);
void  app_ctrl_comments_open_sub(int64_t rpid);
void  app_ctrl_comments_back_root(void);
void  app_ctrl_cycle_dm_opacity(void);
void  app_ctrl_cycle_dm_tracks(void);
void  app_ctrl_cycle_dm_speed(void);
void  app_ctrl_cycle_dm_font(void);
void  app_ctrl_cycle_loop_mode(void);
void  app_ctrl_cycle_subtitle(void);
void  app_ctrl_seek_ms(int64_t pos_ms);
void  app_ctrl_toggle_follow_up(void);
void  app_ctrl_toggle_pgc_follow(void);
void  app_ctrl_open_current_up(void);

/* UP 主空间 */
void  app_ctrl_open_space(int64_t mid, const char *name);
void  app_ctrl_space_load_more_arcs(void);
void  app_ctrl_space_load_seasons(void);
void  app_ctrl_space_open_season(int64_t id, int is_series, const char *name);
void  app_ctrl_space_play_season_archive(int idx);
void  app_ctrl_space_toggle_follow(void);

/* 离线缓存队列与续传 */
void  app_ctrl_cache_current(void);
void  app_ctrl_cache_enqueue_all_parts(void);
void  app_ctrl_cache_resume_item(const char *bvid, int64_t cid, const char *title, const char *up);
int   app_ctrl_cache_live_progress(const char *bvid, int64_t cid, int64_t *done_bytes, int64_t *total_bytes);
int   app_ctrl_clear_all_cache(void);
int64_t app_ctrl_next_cache_quota_mb(void);
int64_t app_ctrl_cycle_cache_quota(void);
void  app_ctrl_on_stop_video(void);
void  app_ctrl_on_app_hide(int prev_ls_state);
void  app_ctrl_on_app_show(void);
int   app_ctrl_resume_if_stopped(void);
int   app_ctrl_is_cached(void);
int   app_ctrl_is_tripled(void);

/* 设置与不感兴趣管理（v1.0.9） */
void  app_ctrl_get_prefs(AppPrefs *out);
void  app_ctrl_cycle_default_cinema_mode(void);
void  app_ctrl_cycle_default_speed(void);
void  app_ctrl_toggle_default_danmaku(void);
int   app_ctrl_clear_progress(void);
int   app_ctrl_dislike_video(const char *bvid);
int   app_ctrl_dislike_up(const char *up);
int   app_ctrl_dislike_count(int *out_bvids, int *out_ups);
void  app_ctrl_dislike_clear(void);
void  app_ctrl_open_cookie_ime(void);

#endif /* UI_LVGL_APP_CONTROLLER_H */
