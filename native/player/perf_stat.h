#ifndef PLAYER_PERF_STAT_H
#define PLAYER_PERF_STAT_H

#include <stdint.h>

/* T2.3 七阶段耗时统计（C-24 / C-42） */
enum {
    PERF_DEMUX = 0,
    PERF_DECODE,
    PERF_SCALE,
    PERF_COMMIT,
    PERF_PULL,
    PERF_PAINT,
    PERF_E2E,
    PERF_STAGE_N
};

void    perf_reset(void);
void    perf_record(int stage, int64_t ms);
void    perf_mark(int stage);
int64_t perf_p(int stage, double pct); /* 排序取分位；样本不足 10 返回 -1 */
int     perf_count(int stage);
int     perf_format_json(char *buf, int cap);

#endif /* PLAYER_PERF_STAT_H */
