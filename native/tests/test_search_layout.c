#include "test_main.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/page_search.h"

void test_search_layout(void)
{
    int topH = 0, leftW = 0, rightW = 0;

    lm_update(640, 172);
    CHECK_EQ_INT(pg_search_rects(&topH, &leftW, &rightW), 0);
    CHECK_EQ_INT(topH, 40);
    CHECK_EQ_INT(leftW + rightW, 640);
    double ratio = (double)leftW / (double)rightW;
    CHECK(ratio >= 1.15 && ratio <= 1.30);
}
