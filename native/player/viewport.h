#ifndef PLAYER_VIEWPORT_H
#define PLAYER_VIEWPORT_H

#include <stdint.h>

typedef struct {
    int x, y, w, h;
} VpRect;

int      pl_set_viewport(int w, int h, int mode);
VpRect   vp_current(void);
int      vp_current_mode(void);
void     vp_set_crop(int enabled, int offset_permille);
void     vp_get_crop(int *enabled, int *offset_permille);
void     vp_calc_crop_rect(int sw, int sh, int tw, int th,
                           int crop_enabled, int offset_permille, VpRect *src_out);
void     vp_calc_crop_rect_sar(int sw, int sh, int sar_num, int sar_den,
                               int tw, int th, int crop_enabled,
                               int offset_permille, VpRect *src_out);
void     vp_calc_fit_rect(int sw, int sh, int sar_num, int sar_den,
                          int vp_x, int vp_y, int vp_w, int vp_h, VpRect *dst_out);
uint32_t vp_mismatch_count(void);
void     vp_reset_mismatch(void);

#endif /* PLAYER_VIEWPORT_H */
