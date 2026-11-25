#include "test_main.h"
#include "player/av_sync.h"

static const struct {
    int64_t v, m;
    int want;
} k_cases[] = {
    { 1000, 1000, AV_RENDER },
    { 1015, 1000, AV_RENDER },
    { 1016, 1000, AV_WAIT },
    { 1300, 1000, AV_WAIT },
    { 1301, 1000, AV_RESEEK },
    {  970, 1000, AV_RENDER },
    {  969, 1000, AV_SKIP_SCALE },
    {  920, 1000, AV_SKIP_SCALE },
    {  919, 1000, AV_DROP_NONREF },
};

void test_av_sync(void)
{
    for (unsigned i = 0; i < sizeof k_cases / sizeof k_cases[0]; i++) {
        CHECK_EQ_INT(pl_av_classify(k_cases[i].v, k_cases[i].m), k_cases[i].want);
    }
    CHECK_EQ_INT(pl_av_hold_ms(1016, 1000), 16);
    CHECK_EQ_INT(pl_av_hold_ms(9999, 1000), 300);
    CHECK_EQ_INT(pl_av_hold_ms(1000, 1000), 0);
}
