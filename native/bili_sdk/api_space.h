#ifndef BILI_SDK_API_SPACE_H
#define BILI_SDK_API_SPACE_H

#include <stdint.h>

typedef struct {
    int64_t mid;
    char    name[64];
    char    sign[256];
    char    face[256];
    int     level;
    int64_t fans;
    int64_t following;
    int     is_followed;
} BsSpaceInfo;

typedef struct {
    char    bvid[32];
    int64_t aid;
    int64_t cid;
    char    title[192];
    int     dur_s;
    int64_t play;
    char    pic[256];
} BsSpaceArchive;

typedef struct {
    int64_t id;
    int     is_series; /* 0 = 合集(season), 1 = 系列(series) */
    char    name[128];
    int     total;
    char    cover[256];
} BsSpaceSeason;

typedef struct {
    int64_t mid;
    char    uname[64];
    char    sign[128];
    char    face[256];
    int     attribute;
} BsFollowingItem;

/* 纯解析函数（HOST_TEST 可测） */
int bs_parse_space_info_json(const char *json, BsSpaceInfo *out);
int bs_parse_space_stat_json(const char *json, BsSpaceInfo *out);
int bs_parse_up_relation_json(const char *json, int *is_followed);
int bs_parse_space_archives_json(const char *json, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more);
int bs_parse_space_seasons_json(const char *json, BsSpaceSeason *out, int max_n);
int bs_parse_season_archives_json(const char *json, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more);
int bs_parse_followings_json(const char *json, int page, int ps, BsFollowingItem *out, int max_n, int *has_more);

/* 网络接口 */
int bs_space_info(int64_t mid, BsSpaceInfo *out);
int bs_space_stat(int64_t mid, BsSpaceInfo *out);
int bs_space_archives(int64_t mid, int page, int ps, BsSpaceArchive *out, int max_n, int *has_more);
int bs_space_seasons_list(int64_t mid, int page, BsSpaceSeason *out, int max_n);
int bs_space_season_archives(int64_t mid, int64_t id, int is_series, int page,
                             BsSpaceArchive *out, int max_n, int *has_more);
int bs_relation_get(int64_t fid, int *is_followed);
int bs_relation_modify(int64_t fid, int follow);
int bs_followings_list(int64_t vmid, int page, int ps, BsFollowingItem *out, int max_n, int *has_more);

#endif /* BILI_SDK_API_SPACE_H */
