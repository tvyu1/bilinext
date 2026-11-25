#include "ui_lvgl/theme.h"

static const uint32_t k_palette[TH_COUNT] = {
    0x0D0E12u, /* TH_BG */
    0x181A22u, /* TH_CARD */
    0x282C38u, /* TH_BORDER */
    0xFB7299u, /* TH_ACCENT */
    0x00AEECu  /* TH_INFO */
};

uint32_t th_rgb(int role)
{
    if (role < 0 || role >= TH_COUNT) return k_palette[TH_BG];
    return k_palette[role];
}

#ifndef HOST_TEST
lv_color_t th_color(int role)
{
    return lv_color_hex(th_rgb(role));
}
#endif
