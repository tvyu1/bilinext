/* 宿主侧分位数统计工具（T1.7）。
 *
 * 从标准输入读毫秒值（每行一个，或空白分隔），排序后输出 p50/p95/p99（含 max、n）。
 * 算法要求（PLAN §T1.7 / 审计缺陷 12）：**必须收集 ≥300 个样本后排序取分位**
 * （sorted[int(n*p)]），禁止"遇大值即更新"的伪 p95。
 *
 * 用法：
 *   adb shell 'grep FRAME_MS /userdisk/bilipen/debug.log' | awk '{print $2}' > frames.txt
 *   gcc -O2 tools/frame_stat.c -o /tmp/frame_stat && /tmp/frame_stat < frames.txt
 * 退出码：0 成功；2 样本不足（<300）；3 读取错误。
 */
#include <stdio.h>
#include <stdlib.h>

#define MAX_SAMPLES 200000
#define MIN_SAMPLES 300

static int cmp_long(const void *a, const void *b)
{
    long x = *(const long *)a;
    long y = *(const long *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static long v[MAX_SAMPLES];
    int n = 0;
    long value;

    while (n < MAX_SAMPLES && scanf("%ld", &value) == 1) {
        v[n++] = value;
    }
    if (n < MIN_SAMPLES) {
        fprintf(stderr, "样本不足: %d（要求 >= %d）\n", n, MIN_SAMPLES);
        return 2;
    }

    qsort(v, (size_t)n, sizeof v[0], cmp_long);
    printf("n=%d p50=%ld p95=%ld p99=%ld max=%ld min=%ld\n",
           n,
           v[(int)(n * 0.50)],
           v[(int)(n * 0.95)],
           v[(int)(n * 0.99)],
           v[n - 1],
           v[0]);
    return 0;
}
