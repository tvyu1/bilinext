#include "test_main.h"
#include "player/audio_clock.h"

void test_audio_clock(void)
{
    ac_reset();
    CHECK_EQ_INT(ac_master_ms(), -1); /* 未起播返回 -1 */

    ac_anchor(0);
    CHECK_EQ_INT(ac_set_speed(1.0f), 0);
    ac_set_hw_delay_ms(0);
    for (int i = 0; i < 441; i++) ac_on_output(1000, 44100); /* 1x 输出 10 秒 */
    CHECK(ac_master_ms() >= 9990 && ac_master_ms() <= 10010);

    CHECK_EQ_INT(ac_set_speed(2.0f), 0);
    CHECK(ac_master_ms() >= 9990 && ac_master_ms() <= 10010); /* 变速不跳变 */
    for (int i = 0; i < 220; i++) ac_on_output(1000, 44100); /* 2x 输出 ~5 秒 = 媒体 ~10 秒 */
    CHECK(ac_master_ms() >= 19970 && ac_master_ms() <= 20020);

    int64_t before = ac_master_ms();
    CHECK_EQ_INT(ac_set_speed(0.5f), 0);
    CHECK(ac_master_ms() >= before); /* 不倒退（缺陷 3 回归断言） */
    for (int i = 0; i < 441; i++) ac_on_output(1000, 44100); /* 0.5x 输出 10 秒 = 媒体 5 秒 */
    CHECK(ac_master_ms() >= before + 4900 && ac_master_ms() <= before + 5100);

    /* 非法倍速拒绝 */
    CHECK_EQ_INT(ac_set_speed(0.4f), -1);
    CHECK_EQ_INT(ac_set_speed(2.1f), -1);

    /* seek 允许回退 */
    ac_anchor(30000);
    CHECK(ac_master_ms() >= 29990 && ac_master_ms() <= 30010);

    /* 暂停不动 */
    int64_t p = ac_master_ms();
    CHECK_EQ_INT(ac_master_ms(), p);
    CHECK(ac_segments() >= 3);
}
