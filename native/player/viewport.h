#ifndef PLAYER_VIEWPORT_H
#define PLAYER_VIEWPORT_H

#include <stdint.h>

typedef struct {
    int x, y, w, h;
} VpRect;

int      pl_set_viewport(int w, int h, int mode);
VpRect   vp_current(void);
int      vp_current_mode(void);
uint32_t vp_mismatch_count(void);
void     vp_reset_mismatch(void);

#endif /* PLAYER_VIEWPORT_H */
