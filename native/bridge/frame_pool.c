#include "bridge/frame_pool.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct FramePool {
    int w, h;
    size_t bytes;
    uint8_t *buf[2];
    int front, back;
    uint32_t seq;
    uint32_t last_copied_seq;
    uint32_t copy_count;
    uint32_t skip_count;
    pthread_mutex_t mtx;
};

FramePool *fp_create(int W, int H)
{
    FramePool *fp;
    int i;

    if (W <= 0 || H <= 0) return NULL;
    fp = (FramePool *)calloc(1, sizeof *fp);
    if (!fp) return NULL;

    fp->w = W;
    fp->h = H;
    fp->bytes = (size_t)W * (size_t)H * 4u;
    for (i = 0; i < 2; i++) {
        fp->buf[i] = (uint8_t *)calloc(1, fp->bytes);
        if (!fp->buf[i]) {
            fp_destroy(fp);
            return NULL;
        }
    }
    fp->front = 0;
    fp->back = 1;
    /* 注意：首帧序号从 1 开始，这样 pull 返回 0 只会出现在"尚未 init"的语义里 */
    fp->seq = 1;
    pthread_mutex_init(&fp->mtx, NULL);
    return fp;
}

void fp_destroy(FramePool *fp)
{
    int i;

    if (!fp) return;
    pthread_mutex_destroy(&fp->mtx);
    for (i = 0; i < 2; i++) free(fp->buf[i]);
    free(fp);
}

uint8_t *fp_begin_write(FramePool *fp)
{
    return fp ? fp->buf[fp->back] : NULL;
}

void fp_commit(FramePool *fp)
{
    int t;

    if (!fp) return;
    pthread_mutex_lock(&fp->mtx);
    t = fp->front;
    fp->front = fp->back;
    fp->back = t;
    fp->seq++;
    pthread_mutex_unlock(&fp->mtx);
}

uint32_t fp_seq(FramePool *fp)
{
    return fp ? fp->seq : 0;
}

uint32_t fp_copy_count(FramePool *fp)
{
    return fp ? fp->copy_count : 0;
}

uint32_t fp_skip_count(FramePool *fp)
{
    return fp ? fp->skip_count : 0;
}

int fp_copy_to(FramePool *fp, void *dst, size_t n)
{
    int rc;

    if (!fp || !dst) return -1;
    if (n < fp->bytes) return -2;              /* C-14：长度不足直接拒绝，不拷贝 */

    pthread_mutex_lock(&fp->mtx);
    if (fp->seq == fp->last_copied_seq) {
        fp->skip_count++;
        rc = (int)fp->seq;                     /* C-31：未变化不 memcpy */
    } else {
        memcpy(dst, fp->buf[fp->front], fp->bytes);
        fp->last_copied_seq = fp->seq;
        fp->copy_count++;
        rc = (int)fp->seq;
    }
    pthread_mutex_unlock(&fp->mtx);
    return rc;
}
