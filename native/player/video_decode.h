#ifndef PLAYER_VIDEO_DECODE_H
#define PLAYER_VIDEO_DECODE_H

#include "bridge/frame_pool.h"
#include <libavcodec/avcodec.h>
#include <libavutil/rational.h>
#include <stdint.h>

/* T2.3 / T2.4 视频软解与 NEON 视口融合（C-07 / C-24 / C-42） */
int      vdec_set_target(int w, int h);
int      vdec_stats(char *buf, int cap);
void     vdec_set_frame_pool(FramePool *fp);
void     vdec_set_danmaku_enabled(int on);
int      vdec_danmaku_enabled(void);
int      vdec_open(const AVCodecParameters *par, AVRational tb);
int      vdec_decode_packet(const AVPacket *pkt, int *need_reseek_out);
void     vdec_flush(void);
void     vdec_abort_wait(int on);
void     vdec_close(void);
uint32_t vdec_wait_count(void);
uint32_t vdec_decoded_count(void);
int      vdec_blit_last_frame(uint8_t *dst_bgra, int fp_w, int fp_h);
int      vdec_rerender_last(void);

#endif /* PLAYER_VIDEO_DECODE_H */
