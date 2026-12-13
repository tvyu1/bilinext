#ifndef BILI_SDK_API_PLAYER_H
#define BILI_SDK_API_PLAYER_H

#include "player/play_config.h"
#include <stdint.h>

#define BS_MAX_PARTS      256
#define BS_MAX_SUBTITLES  4
#define BS_MAX_AI_OUTLINE 16

typedef struct {
    int64_t cid;
    int     page;
    int     duration_s;
    char    part[96];
} BsVideoPage;

typedef struct {
    int64_t aid;
    int64_t cid;
    int64_t up_mid;
    int64_t redirect_ep_id;    /* 若 redirect_url 指向 /bangumi/play/epXXX 则自动转 PGC */
    int     duration_s;
    int64_t pubdate;
    char    bvid[32];
    char    title[192];
    char    up[64];
    char    desc[512];
    int     page_cnt;
    BsVideoPage pages[BS_MAX_PARTS];
} BsVideoDetail;

enum {
    BS_PLAY_OK            =  0,
    BS_PLAY_ERR_ARG       = -1,
    BS_PLAY_ERR_API_CODE  = -2, /* B站返回非 0 JSON code（需登录/风控/下架/地区限制） */
    BS_PLAY_ERR_PLAYER    = -3, /* pl_start() 启动失败 */
    BS_PLAY_ERR_NET       = -4, /* 网络连接失败/DNS/超时 */
    BS_PLAY_ERR_HTTP_WAF  = -5, /* HTTP 412/403 风控拦截 */
    BS_PLAY_ERR_HTTP_ERR  = -6, /* 其它 HTTP >= 400 错误 */
    BS_PLAY_ERR_NON_JSON  = -7, /* 非 JSON 响应（如 Wi-Fi 认证页/HTML） */
    BS_PLAY_ERR_NO_STREAM = -8, /* 返回无可用 dash/durl 流（试看/充电/风控凭证） */
    BS_PLAY_ERR_NO_AUDIO  = -9  /* 无音轨视频 */
};

typedef struct {
    char lan[24];
    char lan_doc[48];
    char subtitle_url[320];
} BsSubtitleTrack;

typedef struct {
    int64_t last_play_time_ms; /* 毫秒；<=0 或距结尾<=5s 归一化为 0 */
    int64_t last_play_cid;
    int     has_subtitle;      /* >=1 表示存在字幕轨 */
    char    subtitle_url[256]; /* 首轨原串（兼容既有契约） */
    int     subtitle_cnt;
    BsSubtitleTrack subtitles[BS_MAX_SUBTITLES];
} BsPlayInfo;

typedef struct {
    int64_t timestamp_s;
    char    title[128];
} BsAiOutline;

typedef struct {
    int         available;
    char        summary[512];
    int         outline_cnt;
    BsAiOutline outlines[BS_MAX_AI_OUTLINE];
} BsAiSummary;

/* T3.8 / P1 播放接口与唯一 PlayConfig 转换点（C-44 / C-42） */
int bs_playurl_to_config(const char *playurl_json, int prefer_qn, PlayConfig *out, char *err, int cap);
int bs_parse_video_detail_json(const char *json, BsVideoDetail *out);
int bs_parse_playinfo_json(const char *json, int64_t dur_ms, BsPlayInfo *out);
int bs_parse_ai_conclusion_json(const char *json, BsAiSummary *out);
int bs_parse_online_total_json(const char *json, char *out_total, int cap);
int bs_parse_video_tags_json(const char *json, char tags[][48], int max_n);

int bs_video_detail(const char *bvid, BsVideoDetail *out);
int bs_video_detail_by_aid(int64_t aid, BsVideoDetail *out);
int bs_play_info(const char *bvid, int64_t cid, int64_t dur_ms, BsPlayInfo *out);
int bs_related_videos(const char *bvid, char **out_json);
int bs_related_videos_cancel(const char *bvid, char **out_json, const uint32_t *gen_ptr, uint32_t expected_gen);
int bs_playurl_fetch(const char *bvid, int64_t cid, int prefer_qn, PlayConfig *out);
int bs_play_begin(const char *bvid, int64_t cid, int prefer_qn, int64_t start_ms);
void bs_play_error_text(int rc, char *buf, int cap);
int bs_play_last_config(PlayConfig *out);
int bs_play_last_config_for(const char *bvid, int64_t cid, PlayConfig *out);
void bs_play_set_last_config(const char *bvid, int64_t cid, const PlayConfig *cfg);
void bs_play_clear_last_config(void);
int bs_heartbeat(const char *bvid, int64_t cid, int64_t progress_ms);

/* P1 播放辅助接口 */
int bs_ai_conclusion(const char *bvid, int64_t cid, int64_t up_mid, BsAiSummary *out);
int bs_ai_conclusion_cancel(const char *bvid, int64_t cid, int64_t up_mid, BsAiSummary *out,
                            const uint32_t *gen_ptr, uint32_t expected_gen);
int bs_online_total(const char *bvid, int64_t cid, char *out_total, int cap);
int bs_online_total_cancel(const char *bvid, int64_t cid, char *out_total, int cap,
                           const uint32_t *gen_ptr, uint32_t expected_gen);
int bs_video_tags(const char *bvid, int64_t cid, char tags[][48], int max_n);
int bs_video_tags_cancel(const char *bvid, int64_t cid, char tags[][48], int max_n,
                         const uint32_t *gen_ptr, uint32_t expected_gen);
int bs_fetch_subtitle_json(const char *subtitle_url, char **out_json);
int bs_fetch_subtitle_json_cancel(const char *subtitle_url, char **out_json,
                                  const uint32_t *gen_ptr, uint32_t expected_gen);

#endif /* BILI_SDK_API_PLAYER_H */
