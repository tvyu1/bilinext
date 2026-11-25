#include "test_main.h"
#include "player/perf_stat.h"

#include <string.h>

void test_perf_stat(void)
{
    char buf[512];
    perf_reset();
    CHECK_EQ_INT(perf_p(PERF_DECODE, 0.95), -1); /* 样本 < 10 返回 -1 */

    for (int i = 1; i <= 100; i++) {
        perf_record(PERF_DEMUX, i % 5);
        perf_record(PERF_DECODE, i);
        perf_record(PERF_SCALE, 2);
        perf_record(PERF_COMMIT, 1);
        perf_record(PERF_PULL, 3);
        perf_record(PERF_PAINT, 4);
        perf_record(PERF_E2E, i <= 95 ? 15 : 21);
    }

    CHECK_EQ_INT(perf_p(PERF_DECODE, 0.50), 51);
    CHECK_EQ_INT(perf_p(PERF_DECODE, 0.95), 96);
    CHECK_EQ_INT(perf_p(PERF_DECODE, 0.99), 100);
    CHECK_EQ_INT(perf_p(PERF_E2E, 0.95), 21);

    CHECK_EQ_INT(perf_format_json(buf, sizeof buf), 0);
    CHECK(strstr(buf, "\"demux\"") != NULL);
    CHECK(strstr(buf, "\"decode\"") != NULL);
    CHECK(strstr(buf, "\"scale\"") != NULL);
    CHECK(strstr(buf, "\"commit\"") != NULL);
    CHECK(strstr(buf, "\"pull\"") != NULL);
    CHECK(strstr(buf, "\"paint\"") != NULL);
    CHECK(strstr(buf, "\"e2e\"") != NULL);
    CHECK(strstr(buf, "\"p50\"") != NULL);
    CHECK(strstr(buf, "\"p95\"") != NULL);
    CHECK(strstr(buf, "\"p99\"") != NULL);
}
