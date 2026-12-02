#include "test_main.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/page_search.h"
#include "ui_lvgl/pages.h"

#include <string.h>

static int font_lh_ref(int px)
{
    if (px < 8) px = 8;
    return px + ((px + 2) / 4);
}

void test_search_layout(void)
{
    int topH = 0, leftW = 0, rightW = 0;
    int rowH = 0, thumbW = 0, thumbH = 0;

    /* 1. Y09 (640x172) */
    lm_update(640, 172);
    const LayoutMetrics *m = lm_get();
    CHECK_EQ_INT(pg_search_rects(&topH, &leftW, &rightW), 0);
    CHECK_EQ_INT(topH, 30);
    CHECK_EQ_INT(leftW + rightW, 640);
    CHECK(leftW >= 280 && leftW <= 310);

    CHECK_EQ_INT(pg_search_row_metrics(BS_SEARCH_TYPE_VIDEO, &rowH, &thumbW, &thumbH), 0);
    CHECK_EQ_INT(rowH, 50);
    CHECK(rowH >= font_lh_ref(m->fontBody) * 2 - 1 + font_lh_ref(m->fontMeta) + 7);
    CHECK(thumbW > thumbH && thumbH >= 40);
    CHECK_EQ_INT(pg_search_row_metrics(BS_SEARCH_TYPE_UP, &rowH, &thumbW, &thumbH), 0);
    CHECK_EQ_INT(thumbW, thumbH);

    /* 2. A6PRO (560x170) */
    lm_update(560, 170);
    m = lm_get();
    CHECK_EQ_INT(pg_search_rects(&topH, &leftW, &rightW), 0);
    CHECK_EQ_INT(topH, 30);
    CHECK_EQ_INT(leftW + rightW, 560);
    CHECK_EQ_INT(pg_search_row_metrics(BS_SEARCH_TYPE_VIDEO, &rowH, &thumbW, &thumbH), 0);
    CHECK(rowH >= font_lh_ref(m->fontBody) * 2 - 1 + font_lh_ref(m->fontMeta) + 7);
    CHECK(thumbW <= 560 / 4);

    /* 3. A7P (1020x240) */
    lm_update(1020, 240);
    m = lm_get();
    CHECK_EQ_INT(pg_search_rects(&topH, &leftW, &rightW), 0);
    CHECK_EQ_INT(topH, 42);
    CHECK_EQ_INT(leftW + rightW, 1020);
    CHECK_EQ_INT(pg_search_row_metrics(BS_SEARCH_TYPE_VIDEO, &rowH, &thumbW, &thumbH), 0);
    CHECK(rowH >= font_lh_ref(m->fontBody) * 2 - 1 + font_lh_ref(m->fontMeta) + 7);
    CHECK(thumbW > thumbH && thumbH >= 56);

    /* 4. 数字格式化测试 */
    char num[32];
    CHECK_EQ_INT(pg_search_format_count(-5, num, sizeof num), 0);
    CHECK_EQ_INT(strcmp(num, "0"), 0);
    CHECK_EQ_INT(pg_search_format_count(8560, num, sizeof num), 0);
    CHECK_EQ_INT(strcmp(num, "8560"), 0);
    CHECK_EQ_INT(pg_search_format_count(123456, num, sizeof num), 0);
    CHECK_EQ_INT(strcmp(num, "12.3万"), 0);
    CHECK_EQ_INT(pg_search_format_count(125000000LL, num, sizeof num), 0);
    CHECK_EQ_INT(strcmp(num, "1.2亿"), 0);

    /* 5. 搜索页 → 播放器（经影院/播客）→ 返回 应回到 PAGE_SEARCH */
    ui_show(PAGE_HOME);
    ui_show(PAGE_SEARCH);
    ui_show(PAGE_PLAYER);
    ui_show(PAGE_CINEMA);
    CHECK_EQ_INT(ui_handle_back(), 1);
    CHECK_EQ_INT(ui_current(), PAGE_PLAYER);
    CHECK_EQ_INT(ui_handle_back(), 1);
    CHECK_EQ_INT(ui_current(), PAGE_SEARCH);

    /* 搜索页 → UP 空间 → 返回 应回到 PAGE_SEARCH */
    ui_show(PAGE_SPACE);
    CHECK_EQ_INT(ui_handle_back(), 1);
    CHECK_EQ_INT(ui_current(), PAGE_SEARCH);

    /* 首页 → 播放器 → 返回 仍回到 PAGE_HOME */
    ui_show(PAGE_HOME);
    ui_show(PAGE_PLAYER);
    CHECK_EQ_INT(ui_handle_back(), 1);
    CHECK_EQ_INT(ui_current(), PAGE_HOME);
}
