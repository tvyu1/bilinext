#ifndef BILI_SDK_DISLIKE_STORE_H
#define BILI_SDK_DISLIKE_STORE_H

#include <stddef.h>

#define DS_MAX_BVIDS   128
#define DS_BVID_LEN    32
#define DS_MAX_UPS     64
#define DS_UP_LEN      64

typedef struct {
    char bvids[DS_MAX_BVIDS][DS_BVID_LEN];
    int  bvid_cnt;
    char ups[DS_MAX_UPS][DS_UP_LEN];
    int  up_cnt;
} DislikeStore;

void ds_init(DislikeStore *s);
int  ds_add_bvid(DislikeStore *s, const char *bvid);
int  ds_add_up(DislikeStore *s, const char *up_name);
int  ds_is_blocked(const DislikeStore *s, const char *bvid, const char *up_name);
void ds_clear(DislikeStore *s);
int  ds_count(const DislikeStore *s, int *out_bvids, int *out_ups);
int  ds_load(DislikeStore *s, const char *path);
int  ds_save(const DislikeStore *s, const char *path);

#endif /* BILI_SDK_DISLIKE_STORE_H */
