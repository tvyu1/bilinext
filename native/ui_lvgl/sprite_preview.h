#ifndef UI_LVGL_SPRITE_PREVIEW_H
#define UI_LVGL_SPRITE_PREVIEW_H

#include <stddef.h>
#include <stdint.h>

#ifndef HOST_TEST
#include "lvgl.h"
#endif

/* 雪碧图进度预览与纯 C baseline JPEG 解码（T4.3 / C-06 / C-18 / C-36） */
int  sp_load_index(const char *videoshot_json);
int  sp_begin(void);
int  sp_update(int64_t seek_ms, int64_t duration_ms);
int  sp_end(void);
int  sp_is_active(void);
int  sp_cell_of(int64_t seek_ms, int64_t duration_ms, int *col, int *row);

int  sp_decode_jpeg_bgra(const uint8_t *jpg, size_t len, uint8_t **out_bgra, int *out_w, int *out_h);
int  sp_set_sheet_jpeg(int sheet_idx, const uint8_t *jpg, size_t len);
void sp_calc_box(int *x, int *y, int *w, int *h);
int  sp_cached_cells(void);
int  sp_decode_count(void);
const char *sp_sheet_url(int sheet_idx);
void sp_set_centered(int centered);

#ifndef HOST_TEST
int  sp_attach(lv_obj_t *page_root);
void sp_detach(void);
#endif

#endif /* UI_LVGL_SPRITE_PREVIEW_H */
