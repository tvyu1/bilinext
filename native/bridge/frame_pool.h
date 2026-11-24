#ifndef BRIDGE_FRAME_POOL_H
#define BRIDGE_FRAME_POOL_H

#include <stddef.h>
#include <stdint.h>

/*
 * 帧池：**双缓冲 + 互斥发布**（C-41），渲染线程只写 back，pull 只读 front；
 * seq 去重在原生侧完成（C-31），JS 只按返回值决定是否 putImageData。
 * 像素格式 BGRA8888，单帧 W*H*4 字节（C-14）。
 *
 * 线程模型：
 *   - 渲染线程：fp_begin_write() 拿 back -> 写入 -> fp_commit() 交换并 seq+1
 *   - 消费线程（pull）：fp_copy_to() 锁内读 front 并 memcpy
 *   - fp_begin_write 返回的指针**仅在下次 fp_commit 之前**有效，禁止跨帧持有（失败退路已列）
 */
typedef struct FramePool FramePool;

FramePool *fp_create(int W, int H);   /* 分配 2 个 W*H*4 缓冲；失败 NULL */
void       fp_destroy(FramePool *fp);
uint8_t   *fp_begin_write(FramePool *fp);              /* back 缓冲首地址 */
void       fp_commit(FramePool *fp);                   /* 锁内交换 front/back 并 seq+1 */
uint32_t   fp_seq(FramePool *fp);                      /* 已发布帧号 */
int        fp_copy_to(FramePool *fp, void *dst, size_t n);
uint32_t   fp_copy_count(FramePool *fp);               /* 诊断：累计 memcpy 次数 */
uint32_t   fp_skip_count(FramePool *fp);               /* 诊断：因 seq 未变而跳过的次数 */

#endif /* BRIDGE_FRAME_POOL_H */
