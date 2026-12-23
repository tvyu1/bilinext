#ifndef UI_LVGL_PAGES_H
#define UI_LVGL_PAGES_H

#include <stddef.h>
#include <stdint.h>

#ifndef HOST_TEST
#include "lvgl.h"
#include "bridge/frame_pool.h"
#endif

enum {
    PAGE_HOME = 0,
    PAGE_PLAYER,
    PAGE_CINEMA,
    PAGE_SEARCH,
    PAGE_PODCAST,
    PAGE_LOGIN,
    PAGE_SPACE,
    PAGE_COUNT
};

enum {
    HOT_SUB_POPULAR = 0,
    HOT_SUB_RANK    = 1,
    HOT_SUB_WEEKLY  = 2,
    HOT_SUB_PRECIOUS = 3
};

typedef struct {
    long long   id;
    const char *bvid;
    const char *title;
    const char *cover;
    const char *up;
    int         dur_s;
    int         tab;
    int64_t     up_mid;
} HomeItem;

typedef struct {
    int (*feed)(int tab, int page, HomeItem **out, int *n);
    void (*release)(HomeItem *p);
} HomeFeedSource;

void        page_home_bind(const HomeFeedSource *src);
const char *page_home_cover_url(char *buf, size_t n, const HomeItem *it, int cardW, int coverH);

void ui_show(int page_id);
int  ui_current(void);
int  ui_handle_back(void);
void ui_composite_lock(void);
void ui_composite_unlock(void);
int  ui_copy_snapshot(uint8_t *dst, int w, int h);
int  ui_is_video_page(void);
void ui_video_overlay_insets(int *skip_top, int *skip_bot);
int  ui_video_has_overlay(void);

#ifndef HOST_TEST
int       ui_init(FramePool *fp, int w, int h);
void      ui_deinit(void);
void      ui_tick(void);
void      ui_invalidate_all(void);
void      ui_feed_touch(int x, int y, int phase);
void      ui_cancel_touch(void);
void      ui_dbg_rect(const char *tag, lv_obj_t *o);

lv_obj_t *page_home_create(lv_obj_t *parent);
void      page_home_destroy(void);
int       page_home_handle_back(void);
void      page_home_set_tab(int tab);
void      page_home_show_loading(int tab);
void      page_home_show_error(int tab, const char *msg);
int       page_home_apply_cover(int idx, const uint8_t *bgra, int w, int h, uint32_t accent);
void      page_home_visible_range(int *first_out, int *last_out);
int       page_home_has_cover(int idx);
int       page_home_cur_tab(void);
void      page_home_append_items(const HomeItem *items, int n, int has_more);
void      page_home_set_hot_sub(int sub);
void      page_home_set_dyn_ups(const char * const *names, const int64_t *mids, int n, int64_t active_mid);
void      page_home_set_load_more_state(int loading, int has_more);

lv_obj_t *page_cinema_create(lv_obj_t *parent);
void      page_cinema_destroy(void);
int       page_cinema_mode(void);
int       page_cinema_set_mode(int mode);
void      page_cinema_set_default_mode(int mode);
void      page_cinema_reset_crop(void);
void      page_cinema_touch(void);
void      page_cinema_cancel_gesture(void);
void      page_cinema_dblclick(void);
void      page_cinema_visible_bars(int *top_h, int *bot_h);
int       page_cinema_has_overlay(void);
void      page_cinema_set_meta(const char *title);
void      page_cinema_set_progress(int64_t pos_ms, int64_t dur_ms);
void      page_cinema_set_speed(float speed);
void      page_cinema_set_danmaku(int on);

lv_obj_t *page_login_create(lv_obj_t *parent);
void      page_login_destroy(void);
#endif

/* T3.6 手势枚举（C-37） */
enum {
    GS_NONE = 0,
    GS_BRIGHT,
    GS_VOLUME,
    GS_SPEED,
    GS_SEEK,
    GS_PASS_SYS,
    GS_PODCAST
};

typedef struct {
    int action;
    int value;
    int delta_ms;
} GsResult;

#endif /* UI_LVGL_PAGES_H */
