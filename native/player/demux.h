#ifndef PLAYER_DEMUX_H
#define PLAYER_DEMUX_H

#include "player/play_config.h"
#include <stdint.h>

/* T2.1~T2.4 播放管线入口与自定义 AVIO（C-22 / C-38 / C-42 / C-44） */
int     pl_start(const PlayConfig *cfg);   /* 0 成功；-1 参数非法；-3 线程创建失败 */
int     pl_stop(void);                     /* join 全部线程，可重入（C-22） */
int     pl_seek(int64_t ms);
int     pl_set_speed(float speed);         /* 0.5~2.0 */
int64_t pl_master_pts_ms(void);
int     pl_avio_open(const char *url, const char *backup, int64_t size, void **ctx, void **opaque);
void    pl_avio_close(void *ctx, void *opaque);

int     pl_is_running(void);
int     pl_is_eof(void);
int     pl_has_error(void);
int     pl_thread_count(void);
void    pl_get_stats(uint32_t *audio_pkts, uint32_t *video_pkts);

#endif /* PLAYER_DEMUX_H */
