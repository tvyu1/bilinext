#include "bridge/action_queue.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define AQ_CAP 16
#define AQ_PAYLOAD_MAX 384

typedef struct {
    int kind;
    char payload[AQ_PAYLOAD_MAX];
} AqItem;

static pthread_mutex_t g_aq_mu = PTHREAD_MUTEX_INITIALIZER;
static AqItem g_q[AQ_CAP];
static int g_head = 0;
static int g_tail = 0;
static int g_cnt = 0;

int aq_push(int kind, const char *payload_json)
{
    if (kind < AQ_OPEN_KEYBOARD || kind > AQ_SET_BRIGHTNESS) return -1;
    const char *p = (payload_json && payload_json[0]) ? payload_json : "{}";

    pthread_mutex_lock(&g_aq_mu);
    if (g_cnt >= AQ_CAP) {
        pthread_mutex_unlock(&g_aq_mu);
        return -2;
    }
    g_q[g_tail].kind = kind;
    snprintf(g_q[g_tail].payload, AQ_PAYLOAD_MAX, "%s", p);
    g_tail = (g_tail + 1) % AQ_CAP;
    g_cnt++;
    pthread_mutex_unlock(&g_aq_mu);
    return 0;
}

int aq_pop(char *out_json, int cap)
{
    if (!out_json || cap <= 0) return -1;
    out_json[0] = '\0';

    pthread_mutex_lock(&g_aq_mu);
    if (g_cnt <= 0) {
        pthread_mutex_unlock(&g_aq_mu);
        return 0;
    }
    AqItem it = g_q[g_head];
    g_head = (g_head + 1) % AQ_CAP;
    g_cnt--;
    pthread_mutex_unlock(&g_aq_mu);

    int r = snprintf(out_json, (size_t)cap, "{\"kind\":%d,\"payload\":%s}", it.kind, it.payload);
    return (r > 0 && r < cap) ? 1 : -1;
}

void aq_clear(void)
{
    pthread_mutex_lock(&g_aq_mu);
    g_head = 0;
    g_tail = 0;
    g_cnt = 0;
    pthread_mutex_unlock(&g_aq_mu);
}

int aq_size(void)
{
    pthread_mutex_lock(&g_aq_mu);
    int n = g_cnt;
    pthread_mutex_unlock(&g_aq_mu);
    return n;
}
