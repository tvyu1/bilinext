#include "player/av_sync.h"

#define AV_AHEAD_HOLD_MS   15
#define AV_AHEAD_CAP_MS    300
#define AV_BEHIND_SKIP_MS  30
#define AV_BEHIND_DROP_MS  80

int pl_av_classify(int64_t video_ms, int64_t master_ms)
{
    int64_t d = video_ms - master_ms; /* 正 = 视频超前 */
    if (d > AV_AHEAD_CAP_MS)     return AV_RESEEK;
    if (d > AV_AHEAD_HOLD_MS)    return AV_WAIT;
    if (d >= -AV_BEHIND_SKIP_MS) return AV_RENDER;
    if (d >= -AV_BEHIND_DROP_MS) return AV_SKIP_SCALE;
    return AV_DROP_NONREF;
}

int pl_av_hold_ms(int64_t video_ms, int64_t master_ms)
{
    int64_t d = video_ms - master_ms;
    if (d <= AV_AHEAD_HOLD_MS) return 0;
    return (int)(d > AV_AHEAD_CAP_MS ? AV_AHEAD_CAP_MS : d);
}
