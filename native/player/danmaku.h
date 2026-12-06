#ifndef PLAYER_DANMAKU_H
#define PLAYER_DANMAKU_H

#include <stddef.h>
#include <stdint.h>

/* T2.6 弹幕解析与直绘（C-35 / C-24 / C-42） */
typedef struct {
    int opacity_pct; /* 40 / 60 / 80 / 100 (默认 85) */
    int max_tracks;  /* 0=自动, 2 / 4 / 6 / 8（严格顶部向下） */
    int speed_pct;   /* 75 / 100 / 125（默认 100） */
    int font_delta;  /* -2 / 0 / +2（默认 0） */
} DmConfig;

int  dm_load_seg(const uint8_t *buf, size_t len);
int  dm_append_seg(const uint8_t *buf, size_t len);
int  dm_tick(int64_t pts_ms);
int  dm_render(uint8_t *bgra, int w, int h, int stride);
int  dm_track_count(void);
void dm_clear(void);
int  dm_active_count(void);
uint32_t dm_missing_glyphs(void);

void dm_get_config(DmConfig *out);
void dm_set_config(const DmConfig *cfg);
int  dm_load_config(const char *path);
int  dm_save_config(const char *path);

/* P1 字幕避让与复用文字绘制（无循环依赖） */
void dm_set_subtitle_active(int on);
int  dm_measure_text_px(const char *s, int px);
void dm_draw_text_bgra(uint8_t *bgra, int w, int h, int stride,
                       int x, int y, int px, uint32_t color, int opa_pct, const char *text);

/* 无除法精确 /255（对 0..65025 全区间与 x/255u 等价） */
static inline uint8_t dm_div255(uint32_t x)
{
    return (uint8_t)((x + 1u + (x >> 8)) >> 8);
}

#endif /* PLAYER_DANMAKU_H */
