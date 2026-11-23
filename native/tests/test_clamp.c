#include "common/clamp.h"
#include "test_main.h"

void test_clamp(void)
{
    CHECK(lm_clampf(1.0f, 0.85f, 2.2f) == 1.0f);
    CHECK(lm_clampf(0.10f, 0.85f, 2.2f) == 0.85f);
    CHECK(lm_clampf(9.00f, 0.85f, 2.2f) == 2.2f);
    CHECK_EQ_INT(lm_clampi(13, 12, 22), 13);
    CHECK_EQ_INT(lm_clampi(5, 12, 22), 12);
    CHECK_EQ_INT(lm_clampi(99, 12, 22), 22);
}
