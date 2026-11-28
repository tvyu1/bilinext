#ifndef UI_LVGL_APP_CONTROLLER_H
#define UI_LVGL_APP_CONTROLLER_H

#include <stdint.h>

/* 正常用户模式业务控制器：驱动真机首页/热门/动态/搜索/播放/扫码全链路 */
void app_ctrl_start(void);
void app_ctrl_stop(void);
void app_ctrl_tick(void);
void app_ctrl_load_tab(int tab);
void app_ctrl_refresh_tab(void);
void app_ctrl_open_video(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s);
void app_ctrl_open_offline_video(const char *bvid, int64_t cid, const char *title, const char *up, int64_t dur_ms);
void app_ctrl_search(const char *keyword);
void  app_ctrl_cycle_speed(void);
void  app_ctrl_set_temp_speed(float sp);
float app_ctrl_speed(void);
void  app_ctrl_toggle_danmaku(void);
int   app_ctrl_danmaku_on(void);
void  app_ctrl_enter_podcast(void);
void  app_ctrl_triple(void);
void  app_ctrl_cache_current(void);
void  app_ctrl_on_stop_video(void);
int   app_ctrl_is_cached(void);
int   app_ctrl_is_tripled(void);

#endif /* UI_LVGL_APP_CONTROLLER_H */
