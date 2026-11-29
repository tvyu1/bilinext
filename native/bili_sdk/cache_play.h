#ifndef BILI_SDK_CACHE_PLAY_H
#define BILI_SDK_CACHE_PLAY_H

#include <stdint.h>
#include "player/play_config.h"

typedef void (*CpProgressCb)(const char *bvid, int64_t cid,
                             int64_t done_bytes, int64_t total_bytes, void *ud);

/* 离线缓存分片下载、断点续传与断网起播（T4.2 / P1） */
int  cp_download_range(const char *url, const char *bvid, int64_t cid, int kind,
                       int64_t off, int64_t want, int64_t total_size);
int  cp_cache_stream(const char *bvid, int64_t cid, const PlayConfig *online_cfg, int64_t max_bytes_per_track);
int  cp_cache_stream_meta(const char *bvid, int64_t cid, const char *title, const char *up,
                          const PlayConfig *online_cfg, int64_t max_bytes_per_track);
int  cp_cache_stream_ex(const char *bvid, int64_t cid, const char *title, const char *up,
                        const PlayConfig *online_cfg, int64_t max_bytes_per_track,
                        CpProgressCb cb, void *ud);
void cp_abort_downloads(int on);
int  cp_play_offline(const char *bvid, int64_t cid, int64_t start_ms);

#endif /* BILI_SDK_CACHE_PLAY_H */
