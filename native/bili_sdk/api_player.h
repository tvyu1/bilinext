#ifndef BILI_SDK_API_PLAYER_H
#define BILI_SDK_API_PLAYER_H

#include "player/play_config.h"
#include <stdint.h>

#define BS_MAX_PARTS 32

typedef struct {
    int64_t cid;
    int     page;
    int     duration_s;
    char    part[96];
} BsVideoPage;

typedef struct {
    int64_t aid;
    int64_t cid;
    int     duration_s;
    char    bvid[32];
    char    title[192];
    char    up[64];
    int     page_cnt;
    BsVideoPage pages[BS_MAX_PARTS];
} BsVideoDetail;

typedef struct {
    int64_t last_play_time_ms; /* 毫秒；<=0 或距结尾<=5s 归一化为 0 */
    int64_t last_play_cid;
    int     has_subtitle;      /* P1 预留 */
    char    subtitle_url[256]; /* P1 预留 */
} BsPlayInfo;

/* T3.8 播放接口与唯一 PlayConfig 转换点（C-44 / C-42） */
int bs_playurl_to_config(const char *playurl_json, int prefer_qn, PlayConfig *out, char *err, int cap);
int bs_parse_video_detail_json(const char *json, BsVideoDetail *out);
int bs_parse_playinfo_json(const char *json, int64_t dur_ms, BsPlayInfo *out);
int bs_video_detail(const char *bvid, BsVideoDetail *out);
int bs_play_info(const char *bvid, int64_t cid, int64_t dur_ms, BsPlayInfo *out);
int bs_related_videos(const char *bvid, char **out_json);
int bs_play_begin(const char *bvid, int64_t cid, int prefer_qn, int64_t start_ms);
int bs_play_last_config(PlayConfig *out);
int bs_heartbeat(const char *bvid, int64_t cid, int64_t progress_ms);

#endif /* BILI_SDK_API_PLAYER_H */
