#ifndef BILI_SDK_CACHE_STORE_H
#define BILI_SDK_CACHE_STORE_H

#include <stddef.h>
#include <stdint.h>
#include "player/play_config.h"

typedef struct {
    char    bvid[32];
    int64_t cid;
    int     status;
    int64_t bytes;
    int64_t dur_ms;
    char    title[192];
    char    up[64];
} CacheTaskInfo;

/* 离线缓存索引与本地校验存储（T4.2 / C-08 / C-39 / C-42 / C-44） */
int  cs_open(const char *dir);
int  cs_close(void);
int  cs_task_upsert(const char *bvid, int64_t cid, int status, int64_t bytes);
int  cs_task_get(const char *bvid, int64_t cid, int *status, int64_t *bytes);
int  cs_list_tasks(CacheTaskInfo *out, int max_n);
int  cs_task_count(void);
int  cs_delete_task(const char *bvid, int64_t cid);
int64_t cs_total_bytes(void);
int  cs_clear_all(void);
int64_t cs_get_quota_bytes(void);
int  cs_set_quota_bytes(int64_t limit_bytes);
int  cs_write_segment(const char *bvid, int64_t cid, int kind, int64_t off, const uint8_t *data, int len);
int  cs_manifest_write(const char *bvid, int64_t cid, const char *json);
int  cs_manifest_read(const char *bvid, int64_t cid, char **out_json);
int  cs_verify(const char *bvid, int64_t cid);
int  cs_lru_evict(int64_t limit_bytes);
int  cs_build_play_config(const char *bvid, int64_t cid, int64_t start_ms, PlayConfig *out);

int  cs_compute_md5_file(const char *path, char out_hex[33], int64_t *out_size);
int  cs_segment_path(const char *bvid, int64_t cid, int kind, char *out, size_t cap);

#endif /* BILI_SDK_CACHE_STORE_H */
