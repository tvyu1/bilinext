#include "player/audio_clock.h"

#include <pthread.h>

typedef struct {
    int64_t media_ms;
    int64_t acc_frames;
    float speed;
} Anchor;

static Anchor g_a = { 0, 0, 1.0f };
static int g_sr = 44100;
static int g_hw_delay = 0;
static int g_segments = 0;
static int g_started = 0;
static int64_t g_last = -1;
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;

static int64_t media_now_locked(void)
{
    double frames_ms = (double)g_a.acc_frames * 1000.0 / (double)(g_sr > 0 ? g_sr : 44100);
    return g_a.media_ms + (int64_t)(frames_ms * (double)g_a.speed);
}

int64_t ac_master_ms(void)
{
    pthread_mutex_lock(&g_m);
    if (!g_started) {
        pthread_mutex_unlock(&g_m);
        return -1;
    }
    int64_t v = media_now_locked() - (int64_t)g_hw_delay;
    if (v < 0) v = 0;
    if (g_last >= 0 && v < g_last) v = g_last; /* 单调保护 */
    g_last = v;
    pthread_mutex_unlock(&g_m);
    return v;
}

void ac_on_output(int frames, int sr)
{
    if (frames <= 0) return;
    pthread_mutex_lock(&g_m);
    if (sr > 0) g_sr = sr;
    g_a.acc_frames += (int64_t)frames;
    pthread_mutex_unlock(&g_m);
}

int ac_set_speed(float speed)
{
    if (speed < 0.5f || speed > 2.0f) return -1;
    pthread_mutex_lock(&g_m);
    g_a.media_ms = media_now_locked(); /* 先结算旧段，再换倍速 */
    g_a.acc_frames = 0;
    g_a.speed = speed;
    g_segments++;
    pthread_mutex_unlock(&g_m);
    return 0;
}

void ac_anchor(int64_t media_ms)
{
    pthread_mutex_lock(&g_m);
    g_a.media_ms = media_ms < 0 ? 0 : media_ms;
    g_a.acc_frames = 0;
    g_last = -1; /* seek 允许回退 */
    g_started = 1;
    pthread_mutex_unlock(&g_m);
}

void ac_set_hw_delay_ms(int ms)
{
    pthread_mutex_lock(&g_m);
    g_hw_delay = ms < 0 ? 0 : ms;
    pthread_mutex_unlock(&g_m);
}

int ac_segments(void)
{
    pthread_mutex_lock(&g_m);
    int s = g_segments;
    pthread_mutex_unlock(&g_m);
    return s;
}

float ac_speed(void)
{
    pthread_mutex_lock(&g_m);
    float sp = g_a.speed;
    pthread_mutex_unlock(&g_m);
    return sp;
}

void ac_reset(void)
{
    pthread_mutex_lock(&g_m);
    g_a.media_ms = 0;
    g_a.acc_frames = 0;
    g_a.speed = 1.0f;
    g_segments = 0;
    g_started = 0;
    g_last = -1;
    pthread_mutex_unlock(&g_m);
}
