#ifndef PLAYER_SUBTITLE_H
#define PLAYER_SUBTITLE_H

#include <stdint.h>

#define SUB_MAX_CUES 2048

typedef struct {
    int64_t from_ms;
    int64_t to_ms;
    char    text[160];
} SubCue;

/* P1 CC / AI 字幕解析、UTF-8 折行与底部叠层绘制 */
void        sub_init(void);
void        sub_clear(void);
void        sub_set_enabled(int on);
int         sub_is_enabled(void);
int         sub_count(void);
int         sub_load_json(const char *json);
const char *sub_find_active(int64_t pos_ms, char *out_buf, int cap);
int         sub_wrap_utf8_lines(const char *text, int max_px, int glyph_w_ascii, int glyph_w_cjk,
                                char line1[160], char line2[160]);
void        sub_render(uint8_t *bgra, int stride, int w, int h, int64_t pos_ms);

#endif /* PLAYER_SUBTITLE_H */
