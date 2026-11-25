#ifndef PLAYER_DANMAKU_H
#define PLAYER_DANMAKU_H

#include <stddef.h>
#include <stdint.h>

/* T2.6 弹幕解析与直绘（C-35 / C-24 / C-42） */
int  dm_load_seg(const uint8_t *buf, size_t len);
int  dm_tick(int64_t pts_ms);
int  dm_render(uint8_t *bgra, int w, int h, int stride);
int  dm_track_count(void);
void dm_clear(void);
int  dm_active_count(void);
uint32_t dm_missing_glyphs(void);

#endif /* PLAYER_DANMAKU_H */
