#ifndef BILI_SDK_API_INTERACT_H
#define BILI_SDK_API_INTERACT_H

#include <stdint.h>

typedef struct {
    int like;      /* 0/1 */
    int coin;      /* 0/1/2 */
    int favorite;  /* 0/1 */
    int attention; /* P1 预留: 0/1 是否已关注 UP 主 */
} BsVideoRelation;

typedef struct {
    int64_t id;
    int     media_count;
    int     fav_state; /* 0/1 当前稿件是否已在该收藏夹内 */
    char    title[96];
} BsFavFolder;

typedef struct {
    char    bvid[32];
    int64_t aid;
    int64_t cid;
    int     dur_s;
    int     progress_s; /* >=0 (已播完的 -1 会被归一化为 0) */
    char    title[128];
    char    up[64];
} BsMediaListItem;

typedef struct {
    int64_t max_id;
    int64_t view_at;
    int     has_more;
} BsHistoryCursor;

int bs_parse_relation_json(const char *json, BsVideoRelation *out);
int bs_parse_fav_folders_json(const char *json, BsFavFolder *out, int max_n);
int bs_parse_history_json(const char *json, BsMediaListItem *out, int max_n, BsHistoryCursor *cur);
int bs_parse_media_list_json(const char *json, BsMediaListItem *out, int max_n, int *has_more);

int bs_triple(int64_t aid);
int bs_fav_add(int64_t aid, int64_t folder_id);
int bs_fav_deal(int64_t aid, int64_t add_media_id, int64_t del_media_id);
int bs_like_video(int64_t aid, int like);
int bs_coin_video(int64_t aid, int multiply, int select_like);
int bs_video_relation(int64_t aid, const char *bvid, BsVideoRelation *out);
int bs_video_relation_cancel(int64_t aid, const char *bvid, BsVideoRelation *out,
                             const uint32_t *gen_ptr, uint32_t expected_gen);

int bs_comment_replies(int64_t oid, int64_t root, char **out_json);
int bs_comment_page(int64_t oid, int page, int ps, int sort_hot, char **out_json);
int bs_comment_page_cancel(int64_t oid, int page, int ps, int sort_hot, char **out_json,
                           const uint32_t *gen_ptr, uint32_t expected_gen);
int bs_comment_sub(int64_t oid, int64_t root_rpid, int page, int ps, char **out_json);

int bs_fav_folders_all(int64_t up_mid, int64_t rid, BsFavFolder *out, int max_n);
int bs_fav_folder_videos(int64_t media_id, int page, int ps, char **out_json);
int bs_history_list(int64_t max_id, int64_t view_at, int ps, char **out_json);
int bs_toview_list(int page, int ps, char **out_json);
int bs_toview_add(int64_t aid, const char *bvid);
int bs_toview_del(int64_t aid);

#endif /* BILI_SDK_API_INTERACT_H */
