#ifndef BILI_SDK_API_FEED_H
#define BILI_SDK_API_FEED_H

#include <stdint.h>

typedef struct {
    int64_t mid;
    char    uname[64];
    char    face[256];
    int     has_update;
} BsDynUpItem;

int bs_feed_recommend(int page, char **out_json);
int bs_dyn_list(int only_video, int page, char **out_json);
int bs_hot_list(int page, char **out_json);
int bs_bangumi_episodes(int64_t season_id, char **out_json);

/* P1 榜单与动态 UP 筛选 */
int bs_parse_dyn_uplist_json(const char *json, BsDynUpItem *out, int max_n);
int bs_ranking_v2(char **out_json);
int bs_weekly_latest(char **out_json, int *out_number, char *out_subject, int subj_cap);
int bs_precious_list(int page, char **out_json);
int bs_dynamic_uplist(BsDynUpItem *out, int max_n);
int bs_dynamic_feed_ext(int64_t host_mid, const char *offset, char **out_json,
                        char *next_offset, int next_cap, int *has_more);

#endif /* BILI_SDK_API_FEED_H */
