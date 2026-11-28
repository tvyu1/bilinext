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

void th_style_btn_compact(lv_obj_t *b, int role, int radius)
{
    if (!b) return;
    lv_obj_set_style_bg_color(b, th_color(role), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, radius, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_outline_width(b, 0, 0);
    lv_obj_set_scrollbar_mode(b, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
}

void th_style_panel_flat(lv_obj_t *o, int role, int radius, int pad)
{
    if (!o) return;
    lv_obj_set_style_bg_color(o, th_color(role), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_pad_all(o, pad, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_shadow_width(o, 0, 0);
    lv_obj_set_style_outline_width(o, 0, 0);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}
#endif
