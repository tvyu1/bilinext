#ifndef PLAYER_AV_SYNC_H
#define PLAYER_AV_SYNC_H

#include <stdint.h>

#define AV_AHEAD_HOLD_MS   15
#define AV_AHEAD_CAP_MS    300
#define AV_BEHIND_SKIP_MS  30
#define AV_BEHIND_DROP_MS  80

/* T2.4 分级音画同步裁决（C-34 / C-42）：diff = video_ms - master_ms（正=视频超前） */
enum {
    AV_RENDER = 0,
    AV_WAIT = 1,
    AV_SKIP_SCALE = 2,
    AV_DROP_NONREF = 3,
    AV_RESEEK = 4
};

int pl_av_classify(int64_t video_ms, int64_t master_ms);
int pl_av_hold_ms(int64_t video_ms, int64_t master_ms); /* AV_WAIT 等待毫秒，上限 300 */

#endif /* PLAYER_AV_SYNC_H */
