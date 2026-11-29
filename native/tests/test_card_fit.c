#include "test_main.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"

#include <stdio.h>
#include <string.h>

void test_card_fit(void)
{
    static const struct { int w, h; } k_res[8] = {
        { 640, 172 }, { 640, 200 }, { 720, 216 }, { 800, 240 },
        { 800, 216 }, { 854, 240 }, { 960, 270 }, { 1024, 280 }
    };

    for (int i = 0; i < 8; i++) {
        lm_update(k_res[i].w, k_res[i].h);
        const LayoutMetrics *m = lm_get();
        double cards = (double)(m->W - m->navW - m->pad) / (double)(m->cardW + m->pad);
        printf("cards=%.2f res=%dx%d\n", cards, m->W, m->H);
        CHECK(cards >= 2.3 && cards <= 3.2);

        HomeItem it = { 1, "BV1GJ411x7h7", "t", "http://i0.hdslb.com/a.jpg", "up", 60, 0 };
        char url[256];
        char exp_suf[64];
        snprintf(exp_suf, sizeof exp_suf, "@%dw_%dh_1c.jpg", m->cardW, m->coverH);
        CHECK(page_home_cover_url(url, sizeof url, &it, m->cardW, m->coverH) != NULL);
        size_t ulen = strlen(url);
        size_t slen = strlen(exp_suf);
        CHECK(ulen >= slen && strcmp(url + ulen - slen, exp_suf) == 0);
    }
    printf("CARD_PASS 8/8\n");

    /* A7 Pro 1020x240 横向卡片适配 */
    lm_update(1020, 240);
    {
        const LayoutMetrics *m = lm_get();
        double cards = (double)(m->W - m->navW - m->pad) / (double)(m->cardW + m->pad);
        CHECK(cards >= 3.0 && cards <= 4.0);
        HomeItem it = { 1, "BV1GJ411x7h7", "t", "http://i0.hdslb.com/a.jpg", "up", 60, 0 };
        char url[256];
        char exp_suf[64];
        snprintf(exp_suf, sizeof exp_suf, "@%dw_%dh_1c.jpg", m->cardW, m->coverH);
        CHECK(page_home_cover_url(url, sizeof url, &it, m->cardW, m->coverH) != NULL);
        size_t ulen = strlen(url);
        size_t slen = strlen(exp_suf);
        CHECK(ulen >= slen && strcmp(url + ulen - slen, exp_suf) == 0);
    }

    /* A6PRO 560x170 横向卡片适配 */
    lm_update(560, 170);
    {
        const LayoutMetrics *m = lm_get();
        double cards = (double)(m->W - m->navW - m->pad) / (double)(m->cardW + m->pad);
        CHECK(cards >= 2.3 && cards <= 3.2);
        HomeItem it = { 1, "BV1GJ411x7h7", "t", "http://i0.hdslb.com/a.jpg", "up", 60, 0 };
        char url[256];
        char exp_suf[64];
        snprintf(exp_suf, sizeof exp_suf, "@%dw_%dh_1c.jpg", m->cardW, m->coverH);
        CHECK(page_home_cover_url(url, sizeof url, &it, m->cardW, m->coverH) != NULL);
        size_t ulen = strlen(url);
        size_t slen = strlen(exp_suf);
        CHECK(ulen >= slen && strcmp(url + ulen - slen, exp_suf) == 0);
    }

    lm_update(640, 172);
}
