#ifndef PLAYER_PLAY_CONFIG_H
#define PLAYER_PLAY_CONFIG_H

#include <stdint.h>

/* 全项目唯一播放入参（C-44） */
#define PC_URL_MAX 1024

typedef struct {
    int     has_video;                  /* 0 = 纯音频（播客/音乐） */
    int     prefer_qn;                  /* 360 / 480 */
    int64_t dur_ms;                     /* 毫秒（C-42） */
    int64_t start_ms;
    char    video_url[PC_URL_MAX], video_backup[PC_URL_MAX];
    char    audio_url[PC_URL_MAX], audio_backup[PC_URL_MAX];
    int64_t video_size, audio_size;     /* 供 Range 预读与 seek */
    int     muxed;                      /* 1 = 单路复用流（FLV/TS，T4.1 用） */
    int     src_kind;                   /* 0 = HTTP(range)，1 = 本地文件（T4.2 用） */
} PlayConfig;

/* 纯函数：playurl JSON + 期望清晰度 -> PlayConfig。
   0 成功；缺 video 轨时置 has_video=0 仍成功；缺 audio 轨返回 -1；非法入参 -1。 */
int  pc_from_playurl_json(const char *json, int prefer_qn, PlayConfig *out, char *err, int cap);
void pc_first_url(const PlayConfig *c, int want_video, const char **url, const char **backup, int64_t *size);

#endif /* PLAYER_PLAY_CONFIG_H */
