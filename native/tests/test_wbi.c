#include "test_main.h"
#include "bili_sdk/wbi.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static int is_lower_hex32(const char *s)
{
    if (!s || strlen(s) != 32) return 0;
    for (int i = 0; i < 32; ++i) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
    }
    return 1;
}

void test_wbi(void)
{
    /* 1. 64 项重排表是 0..63 的排列 */
    const uint8_t *tab = bs_wbi_mix_table();
    int used[64] = { 0 };
    for (int i = 0; i < 64; ++i) {
        CHECK(tab[i] < 64);
        used[tab[i]]++;
    }
    for (int i = 0; i < 64; ++i) CHECK_EQ_INT(used[i], 1);
    printf("WBI_TAB perm ok\n");

    /* 2. 缺 key 返回 -2 */
    bs_wbi_set_keys(NULL, NULL);
    char out1[256], out2[256], out3[256];
    CHECK_EQ_INT(bs_wbi_sign_at("foo=1&bar=2", 1700000000LL, out1, sizeof out1), -2);

    /* 3. 同 query 同 wts 稳定；wts 改变必变；末尾 w_rid 恰 32 位小写 hex */
    bs_wbi_set_keys("7cd084941338484aae1ad9425b84077c", "4932caff0ff746eab6f01bf08b70ac45");
    CHECK_EQ_INT(bs_wbi_sign_at("foo=1&bar=2", 1700000000LL, out1, sizeof out1), 0);
    CHECK_EQ_INT(bs_wbi_sign_at("foo=1&bar=2", 1700000000LL, out2, sizeof out2), 0);
    CHECK_EQ_INT(strcmp(out1, out2), 0);

    CHECK(strstr(out1, "&wts=1700000000&w_rid=") != NULL);
    const char *rid = strstr(out1, "&w_rid=");
    CHECK(rid != NULL && is_lower_hex32(rid + 7));
    printf("WBI_SIGN stable 32 hex\n");

    CHECK_EQ_INT(bs_wbi_sign_at("foo=1&bar=2", 1700000001LL, out3, sizeof out3), 0);
    CHECK(strcmp(out1, out3) != 0);

    /* 4. 跨日与 4 小时单调时钟 TTL 过期判定 */
    {
        time_t now = time(NULL);
        struct tm tmv;
        gmtime_r(&now, &tmv);
        int today = (tmv.tm_year + 1900) * 1000 + tmv.tm_yday;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        int64_t now_mono = (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);

        CHECK_EQ_INT(bs_wbi_keys_expired(today, now_mono + 60000LL), 0);
        CHECK_EQ_INT(bs_wbi_keys_expired(today + 1, now_mono + 60000LL), 1);
        CHECK_EQ_INT(bs_wbi_keys_expired(today, now_mono + 4LL * 3600LL * 1000LL + 1000LL), 2);
        bs_wbi_set_keys(NULL, NULL);
        CHECK_EQ_INT(bs_wbi_keys_expired(today, now_mono), 1);
    }
    printf("WBI_PASS\n");
}
