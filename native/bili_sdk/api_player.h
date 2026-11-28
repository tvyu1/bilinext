#ifndef BILI_SDK_API_PLAYER_H
#define BILI_SDK_API_PLAYER_H

#include "player/play_config.h"
#include <stdint.h>

/* T3.8 播放接口与唯一 PlayConfig 转换点（C-44 / C-42） */
int bs_playurl_to_config(const char *playurl_json, int prefer_qn, PlayConfig *out, char *err, int cap);
int bs_play_begin(const char *bvid, int64_t cid, int prefer_qn, int64_t start_ms);
int bs_play_last_config(PlayConfig *out);
int bs_heartbeat(const char *bvid, int64_t cid, int64_t progress_ms);

#endif /* BILI_SDK_API_PLAYER_H */
