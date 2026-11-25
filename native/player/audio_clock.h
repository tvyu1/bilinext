#ifndef PLAYER_AUDIO_CLOCK_H
#define PLAYER_AUDIO_CLOCK_H

#include <stdint.h>

/* 分段积分主时钟（T2.2 / C-33 / C-42） */
int64_t ac_master_ms(void);               /* 单调不减；未起播返回 -1 */
void    ac_anchor(int64_t media_ms);      /* 起播 / seek / 恢复播放时建新 anchor */
int     ac_set_speed(float speed);        /* 0.5~2.0；先结算旧段再建新 anchor */
void    ac_on_output(int frames, int sr); /* 每写出一段 PCM 调用一次 */
void    ac_set_hw_delay_ms(int ms);       /* 来自 T1.6 实测 */
int     ac_segments(void);
float   ac_speed(void);
void    ac_reset(void);

#endif /* PLAYER_AUDIO_CLOCK_H */
