#include "player/perf_stat.h"

#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PERF_N 1024

static int64_t g_s[PERF_STAGE_N][PERF_N];
static int g_c[PERF_STAGE_N];
static int g_w[PERF_STAGE_N];
static int64_t g_last_commit_ms = 0;
static int g_commit_pending = 0;
static pthread_mutex_t g_pm = PTHREAD_MUTEX_INITIALIZER;

static int64_t now_mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static int cmp64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a;
    int64_t y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

void perf_reset(void)
{
    pthread_mutex_lock(&g_pm);
    memset(g_s, 0, sizeof g_s);
    memset(g_c, 0, sizeof g_c);
    memset(g_w, 0, sizeof g_w);
    g_last_commit_ms = 0;
    g_commit_pending = 0;
    pthread_mutex_unlock(&g_pm);
}

void perf_record(int stage, int64_t ms)
{
    if (stage < 0 || stage >= PERF_STAGE_N || ms < 0) return;
    pthread_mutex_lock(&g_pm);
    int idx = g_w[stage] % PERF_N;
    g_s[stage][idx] = ms;
    g_w[stage]++;
    if (g_c[stage] < PERF_N) g_c[stage]++;
    pthread_mutex_unlock(&g_pm);
}

void perf_mark(int stage)
{
    int64_t now = now_mono_ms();
    pthread_mutex_lock(&g_pm);
    if (stage == PERF_COMMIT) {
        g_last_commit_ms = now;
        g_commit_pending = 1;
    } else if (stage == PERF_PAINT && g_commit_pending) {
        int64_t e2e = now - g_last_commit_ms;
        if (e2e >= 0) {
            int idx = g_w[PERF_E2E] % PERF_N;
            g_s[PERF_E2E][idx] = e2e;
            g_w[PERF_E2E]++;
            if (g_c[PERF_E2E] < PERF_N) g_c[PERF_E2E]++;
        }
        g_commit_pending = 0;
    }
    pthread_mutex_unlock(&g_pm);
}

int64_t perf_p(int stage, double pct)
{
    if (stage < 0 || stage >= PERF_STAGE_N) return -1;
    pthread_mutex_lock(&g_pm);
    int n = g_c[stage];
    if (n < 10) {
        pthread_mutex_unlock(&g_pm);
        return -1;
    }
    int64_t tmp[PERF_N];
    memcpy(tmp, g_s[stage], sizeof(int64_t) * (size_t)n);
    pthread_mutex_unlock(&g_pm);

    qsort(tmp, (size_t)n, sizeof tmp[0], cmp64);
    int idx = (int)((double)n * pct);
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    return tmp[idx];
}

int perf_count(int stage)
{
    if (stage < 0 || stage >= PERF_STAGE_N) return 0;
    pthread_mutex_lock(&g_pm);
    int n = g_c[stage];
    pthread_mutex_unlock(&g_pm);
    return n;
}

int perf_format_json(char *buf, int cap)
{
    static const char *names[PERF_STAGE_N] = {
        "demux", "decode", "scale", "commit", "pull", "paint", "e2e"
    };
    if (!buf || cap <= 0) return -1;

    int pos = 0;
    int r = snprintf(buf, (size_t)cap, "{");
    if (r < 0 || r >= cap) return -1;
    pos = r;

    for (int i = 0; i < PERF_STAGE_N; i++) {
        int n = perf_count(i);
        int64_t p50 = perf_p(i, 0.50);
        int64_t p95 = perf_p(i, 0.95);
        int64_t p99 = perf_p(i, 0.99);
        r = snprintf(buf + pos, (size_t)(cap - pos),
                     "%s\"%s\":{\"n\":%d,\"p50\":%" PRId64 ",\"p95\":%" PRId64 ",\"p99\":%" PRId64 "}",
                     i == 0 ? "" : ",", names[i], n, p50, p95, p99);
        if (r < 0 || pos + r >= cap) return -1;
        pos += r;
    }
    r = snprintf(buf + pos, (size_t)(cap - pos), "}");
    if (r < 0 || pos + r >= cap) return -1;
    return 0;
}
