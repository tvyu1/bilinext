#include "lvgl.h"
#include <stdio.h>
#include <string.h>

static bool stub_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                           uint32_t letter, uint32_t letter_next)
{
    (void)font; (void)dsc_out; (void)letter; (void)letter_next;
    return false;
}

const lv_font_t bili_default_font = {
    .get_glyph_dsc = stub_glyph_dsc,
    .get_glyph_bitmap = NULL,
    .line_height = 15,
    .base_line = 3,
    .dsc = NULL,
    .fallback = NULL,
};

int main(void)
{
    lv_init();
    lv_display_t *disp = lv_display_create(320, 120);
    if (!disp) {
        printf("[FAIL] lv_conf display_create\n");
        return 1;
    }
    lv_obj_t *l = lv_label_create(lv_screen_active());
    lv_label_set_text_fmt(l, "f=%.3f ll=%lld", 1.0f / 3.0f, (long long)9007199254740993LL);
    const char *txt = lv_label_get_text(l);
    int ok = txt && strcmp(txt, "f=0.333 ll=9007199254740993") == 0;
    printf("%s %s\n", ok ? "[PASS] lv_conf" : "[FAIL] lv_conf", txt ? txt : "(null)");
    lv_deinit();
    return ok ? 0 : 1;
}
