#ifndef BILI_SDK_API_SEARCH_H
#define BILI_SDK_API_SEARCH_H

#include <stdint.h>

enum {
    BS_SEARCH_TYPE_VIDEO = 0,
    BS_SEARCH_TYPE_UP = 1,
    BS_SEARCH_TYPE_BANGUMI = 2,
    BS_SEARCH_TYPE_FT = 3
};

enum {
    BS_DIRECT_NONE = 0,
    BS_DIRECT_BVID = 1,
    BS_DIRECT_AID  = 2,
    BS_DIRECT_SS   = 3,
    BS_DIRECT_EP   = 4
};

typedef struct {
    int     kind;
    char    bvid[32];
    int64_t id;
} BsDirectTarget;

typedef struct {
    char keyword[96];
    char show_name[96];
} BsSearchTerm;

typedef struct {
    int     kind; /* BS_SEARCH_TYPE_* */
    char    bvid[32];
    int64_t aid;
    int64_t mid;       /* video up_mid or bili_user mid */
    int64_t season_id; /* bangumi/ft */
    int     dur_s;
    int64_t stat_num;  /* play count / fans */
    int     sub_num;   /* user videos count / media_type */
    char    title[192];
    char    subtitle[96]; /* up name / user sign / areas+score */
    char    badge[48];    /* index_show or duration */
    char    cover[256];
} BsSearchResultItem;

/* 纯解析与 ID 直达识别（HOST_TEST 可测） */
int bs_parse_direct_id(const char *input, BsDirectTarget *out);
int bs_parse_trending_json(const char *json, BsSearchTerm *out, int max_n);
int bs_parse_default_json(const char *json, BsSearchTerm *out);
int bs_parse_suggest_json(const char *json, BsSearchTerm *out, int max_n);
int bs_parse_search_type_json(const char *json, int search_kind, BsSearchResultItem *out,
                              int max_n, int *has_more, char *err, int err_cap);

/* 网络接口 */
int bs_search(const char *keyword, int page, char **out_json);
int bs_search_trending(BsSearchTerm *out, int max_n);
int bs_search_default(BsSearchTerm *out);
int bs_search_suggest(const char *term, BsSearchTerm *out, int max_n);
int bs_search_type(int search_kind, const char *keyword, const char *order, int page,
                   BsSearchResultItem *out, int max_n, int *has_more, char *err, int err_cap);

#endif /* BILI_SDK_API_SEARCH_H */
