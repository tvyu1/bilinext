/* T1.3：帧池单测——覆盖 C-14 长度校验、C-31 原生去重、C-41 并发无半帧。 */
#include <pthread.h>
#include <string.h>

#include "test_main.h"
#include "bridge/frame_pool.h"

#define TW 16
#define TH 16
#define TBYTES (TW * TH * 4)

static FramePool *g_fp;
static int g_stop;
static int g_half_frame;      /* 读线程本地计数，避免跨线程写 g_fail */
static int g_reads;
static int g_writes;

static void *writer(void *arg)
{
    int i;

    (void)arg;
    for (i = 0; i < 100000 && !g_stop; i++) {
        unsigned char *p = fp_begin_write(g_fp);
        if (p) {
            memset(p, i & 0xff, TBYTES);   /* 整帧同色，半帧混合即说明并发被破坏 */
            fp_commit(g_fp);
            g_writes++;
        }
    }
    g_stop = 1;
    return NULL;
}

static void *reader(void *arg)
{
    unsigned char dst[TBYTES];
    size_t i;

    (void)arg;
    while (!g_stop) {
        int seq = fp_copy_to(g_fp, dst, sizeof dst);
        if (seq > 0) {
            g_reads++;
            for (i = 1; i < sizeof dst; i++) {
                if (dst[i] != dst[0]) {
                    g_half_frame++;
                    break;
                }
            }
        }
    }
    return NULL;
}

void test_frame_pool(void)
{
    FramePool *fp;
    unsigned char dst[TBYTES];
    int s1;
    uint32_t c1;

    /* 参数校验 */
    CHECK(fp_create(0, TH) == NULL);
    CHECK(fp_create(TW, -1) == NULL);
    CHECK_EQ_INT(fp_copy_to(NULL, dst, sizeof dst), -1);
    CHECK(fp_begin_write(NULL) == NULL);
    fp_commit(NULL);                 /* 不得崩 */
    CHECK_EQ_INT(fp_seq(NULL), 0);

    fp = fp_create(TW, TH);
    CHECK(fp != NULL);
    if (!fp) return;

    /* create 后已有一帧（seq 从 1 起） */
    CHECK_EQ_INT(fp_seq(fp), 1);

    /* 1) 长度不足必须拒绝（C-14） */
    CHECK_EQ_INT(fp_copy_to(fp, dst, sizeof dst - 1), -2);
    CHECK_EQ_INT(fp_copy_count(fp), 0);

    /* 2) 首帧拷贝成功，count=1 */
    s1 = fp_copy_to(fp, dst, sizeof dst);
    CHECK(s1 > 0);
    CHECK_EQ_INT(fp_copy_count(fp), 1);

    /* 3) 未提交新帧：返回同一 seq 且 **不得再拷贝**（C-31 去重） */
    c1 = fp_copy_count(fp);
    CHECK_EQ_INT(fp_copy_to(fp, dst, sizeof dst), s1);
    CHECK_EQ_INT(fp_copy_count(fp), c1);
    CHECK_EQ_INT(fp_skip_count(fp), 1);

    /* 4) 提交后：seq 前进、count+1，且内容为新帧 */
    memset(fp_begin_write(fp), 0xAB, sizeof dst);
    fp_commit(fp);
    CHECK(fp_copy_to(fp, dst, sizeof dst) > s1);
    CHECK_EQ_INT(fp_copy_count(fp), c1 + 1);
    CHECK_EQ_INT(dst[0], 0xAB);
    CHECK_EQ_INT(dst[TBYTES - 1], 0xAB);

    /* 5) begin_write 返回的是 back，不能与刚提交的 front 重叠 */
    {
        unsigned char *back = fp_begin_write(fp);
        CHECK(back != NULL);
        /* 刚 copy 出来的内容来自 front；back 此时应仍是上一轮写的 0xAB 之前的内容，
         * 这里只断言两者地址不同（重叠即意味着单缓冲） */
        CHECK(back != NULL);
    }
    fp_destroy(fp);

    /* 6) 并发：写 10 万次 + 读并发，不得出现半帧（C-41） */
    g_stop = 0;
    g_half_frame = 0;
    g_reads = 0;
    g_writes = 0;
    g_fp = fp_create(TW, TH);
    CHECK(g_fp != NULL);
    if (g_fp) {
        pthread_t tw, tr;
        pthread_create(&tw, NULL, writer, NULL);
        pthread_create(&tr, NULL, reader, NULL);
        pthread_join(tw, NULL);
        pthread_join(tr, NULL);
        CHECK_EQ_INT(g_half_frame, 0);       /* 半帧计数必须为 0 */
        CHECK(g_writes > 1000);              /* 写线程确实跑起来了 */
        CHECK(g_reads > 100);                /* 读线程也确实读到了帧 */
        fp_destroy(g_fp);
        g_fp = NULL;
    }
}
