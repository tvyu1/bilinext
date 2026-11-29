#ifndef BILI_SDK_API_PGC_H
#define BILI_SDK_API_PGC_H

#include "player/play_config.h"
#include <stdint.h>

#define BS_PGC_MAX_EPS 256

typedef struct {
    int64_t ep_id;
    int64_t aid;
    int64_t cid;
    char    bvid[32];
    char    title[96];
    char    long_title[128];
    char    badge[32];
    int     dur_s;
    int     status;
} BsPgcEpisode;

typedef struct {
    int64_t      season_id;
    int64_t      media_id;
    int          season_type;
    char         title[160];
    char         evaluate[512];
    char         cover[256];
    char         score_str[16];
    char         index_show[96];
    int          is_followed;
    int          ep_cnt;
    BsPgcEpisode eps[BS_PGC_MAX_EPS];
} BsPgcSeason;

typedef struct {
    int64_t season_id;
    char    title[160];
    char    cover[256];
    char    progress[64];
    char    index_show[64];
    int     season_type;
} BsPgcFollowItem;

/* 纯解析函数（HOST_TEST 可测） */
int bs_parse_pgc_season_json(const char *json, BsPgcSeason *out);
int bs_pgc_playurl_to_config(const char *json, int prefer_qn, PlayConfig *out,
                             int64_t *out_last_ms, char *err, int err_cap);
int bs_parse_pgc_follow_list_json(const char *json, int page, int ps,
                                  BsPgcFollowItem *out, int max_n, int *has_more);

/* 网络接口 */
int bs_pgc_season_detail(int64_t season_id, int64_t ep_id, BsPgcSeason *out);
int bs_pgc_playurl_fetch(int64_t ep_id, int64_t cid, int64_t aid, int prefer_qn,
                         PlayConfig *out, int64_t *out_last_ms, char *err_msg, int err_cap);
int bs_pgc_play_begin(int64_t ep_id, int64_t cid, int64_t aid, int prefer_qn,
                      int64_t start_ms, char *err_msg, int err_cap);
int bs_pgc_user_status(int64_t season_id, int *is_followed);
int bs_pgc_follow_modify(int64_t season_id, int follow);
int bs_pgc_follow_list(int64_t vmid, int type, int page, int ps,
                       BsPgcFollowItem *out, int max_n, int *has_more);

#endif /* BILI_SDK_API_PGC_H */
