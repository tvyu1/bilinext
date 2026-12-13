#include "player/demux.h"
#include "player/audio_clock.h"
#include "player/audio_out.h"
#include "player/avio_http.h"
#include "player/avio_file.h"
#include "player/perf_stat.h"
#include "player/video_decode.h"
#include "bridge/lifecycle.h"
#include "common/log_util.h"

#include <libavcodec/avcodec.h>
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libavutil/rational.h>
#include <libswresample/swresample.h>
#include <sonic.h>

#include <dlfcn.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void pl_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static void sleep_ms(int ms)
{
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* 通过 dlsym 动态调用 setpriority（不引入新的 uClibc 未定义符号）：
 * 对齐官方 CloudMusic/SoundPlayer，将音频线程提权至 nice=-10，同时对网络/视频线程适度降权，
 * 根除单核 RV1106（A7p 1020x240 + 46.4ms 硬件缓冲）上 TLS 握手与软解抢占音频线程引起的卡顿。 */
static void set_thread_nice(int prio)
{
    typedef int (*setprio_fn)(int which, unsigned int who, int prio);
    static setprio_fn s_fn = NULL;
    static int s_probed = 0;
    if (!s_probed) {
        s_probed = 1;
        void *h = dlopen(NULL, RTLD_LAZY);
        if (h) {
            s_fn = (setprio_fn)dlsym(h, "setpriority");
            dlclose(h);
        }
    }
    if (s_fn) {
        (void)s_fn(0 /* PRIO_PROCESS */, 0u, prio);
    }
}

/* 网络流 2 MB + 6 MB = 8 MB 环形包池上限（C-38）；
 * 本地离线缓存零网络抖动，收敛至 256 KB + 768 KB = 1 MB，避免 128 MiB 设备瞬时堆峰值 OOM 死机。 */
#define AUDIO_Q_MAX_BYTES      (2 * 1024 * 1024)
#define VIDEO_Q_MAX_BYTES      (6 * 1024 * 1024)
#define AUDIO_Q_FILE_MAX_BYTES (256 * 1024)
#define VIDEO_Q_FILE_MAX_BYTES (768 * 1024)

typedef struct PacketNode {
    AVPacket *pkt;
    uint32_t serial;
    struct PacketNode *next;
} PacketNode;

typedef struct {
    PacketNode *head;
    PacketNode *tail;
    int bytes;
    int max_bytes;
    int quit;
    int eof;
    uint32_t serial;
    pthread_mutex_t mu;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} PacketQueue;

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t net_cv;
    pthread_cond_t streams_cv;
    PlayConfig cfg;
    int running;
    int quit;
    int thread_count;
    int seek_req;
    int64_t seek_target_ms;
    int video_reseek_req;
    int64_t video_reseek_ms;
    int streams_ready;
    int streams_err;
    AVCodecParameters *a_par;
    AVRational a_tb;
    AVCodecParameters *v_par;
    AVRational v_tb;
    float target_speed;
    int net_started;
    int audio_started;
    int video_started;
    pthread_t net_th;
    pthread_t audio_th;
    pthread_t video_th;
    void *audio_op;
    void *video_op;
    int is_file_src;
    int net_eof;
    int reached_eof;
    uint32_t a_pkts;
    uint32_t v_pkts;
    PacketQueue audio_q;
    PacketQueue video_q;
} PlayerState;

static PlayerState g_pl = {
    .mu = PTHREAD_MUTEX_INITIALIZER,
    .net_cv = PTHREAD_COND_INITIALIZER,
    .streams_cv = PTHREAD_COND_INITIALIZER,
    .target_speed = 1.0f
};

static void pq_init(PacketQueue *q, int max_bytes)
{
    memset(q, 0, sizeof *q);
    q->max_bytes = max_bytes;
    q->serial = 1;
    pthread_mutex_init(&q->mu, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    pthread_cond_init(&q->not_full, NULL);
}

static void pq_flush(PacketQueue *q)
{
    pthread_mutex_lock(&q->mu);
    PacketNode *cur = q->head;
    while (cur) {
        PacketNode *nxt = cur->next;
        av_packet_free(&cur->pkt);
        free(cur);
        cur = nxt;
    }
    q->head = NULL;
    q->tail = NULL;
    q->bytes = 0;
    q->eof = 0;
    q->serial++;
    pthread_cond_broadcast(&q->not_full);
    pthread_cond_broadcast(&q->not_empty);
    pthread_mutex_unlock(&q->mu);
}

static void pq_abort(PacketQueue *q)
{
    pthread_mutex_lock(&q->mu);
    q->quit = 1;
    pthread_cond_broadcast(&q->not_empty);
    pthread_cond_broadcast(&q->not_full);
    pthread_mutex_unlock(&q->mu);
}

static void pq_set_eof(PacketQueue *q)
{
    pthread_mutex_lock(&q->mu);
    q->eof = 1;
    pthread_cond_broadcast(&q->not_empty);
    pthread_mutex_unlock(&q->mu);
}

static void pq_destroy(PacketQueue *q)
{
    pq_flush(q);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);
    pthread_mutex_destroy(&q->mu);
}

static int pq_push(PacketQueue *q, AVPacket *pkt)
{
    if (!pkt) return -1;
    PacketNode *node = (PacketNode *)malloc(sizeof *node);
    if (!node) {
        av_packet_free(&pkt);
        return -1;
    }
    node->pkt = pkt;
    node->next = NULL;

    pthread_mutex_lock(&q->mu);
    while (q->bytes >= q->max_bytes && !q->quit) {
        pthread_cond_wait(&q->not_full, &q->mu);
    }
    if (q->quit) {
        pthread_mutex_unlock(&q->mu);
        av_packet_free(&node->pkt);
        free(node);
        return -1;
    }

    node->serial = q->serial;
    if (q->tail) {
        q->tail->next = node;
    } else {
        q->head = node;
    }
    q->tail = node;
    q->bytes += pkt->size > 0 ? pkt->size : 0;
    q->eof = 0;
    pthread_cond_signal(&q->not_empty);
    pthread_mutex_unlock(&q->mu);
    return 0;
}

/* 返回 0 取到包，1 当前段 EOF，-1 退出 */
static int pq_pop(PacketQueue *q, AVPacket **out, uint32_t *serial_out)
{
    pthread_mutex_lock(&q->mu);
    while (!q->head && !q->quit && !q->eof) {
        pthread_cond_wait(&q->not_empty, &q->mu);
    }
    if (q->quit) {
        pthread_mutex_unlock(&q->mu);
        return -1;
    }
    if (!q->head && q->eof) {
        pthread_mutex_unlock(&q->mu);
        return 1;
    }

    PacketNode *node = q->head;
    q->head = node->next;
    if (!q->head) {
        q->tail = NULL;
    }
    int sz = node->pkt->size > 0 ? node->pkt->size : 0;
    q->bytes -= sz;
    if (q->bytes < 0) q->bytes = 0;
    *out = node->pkt;
    if (serial_out) *serial_out = node->serial;
    free(node);
    pthread_cond_signal(&q->not_full);
    pthread_mutex_unlock(&q->mu);
    return 0;
}

/* EOF 后挂起等待新包（seek）或退出 */
static int pq_wait_resume(PacketQueue *q)
{
    pthread_mutex_lock(&q->mu);
    while (!q->head && q->eof && !q->quit) {
        pthread_cond_wait(&q->not_empty, &q->mu);
    }
    int quit = q->quit;
    pthread_mutex_unlock(&q->mu);
    return quit ? -1 : 0;
}

static int is_quit(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int q = g_pl.quit;
    pthread_mutex_unlock(&g_pl.mu);
    return q;
}

static int pq_bytes(PacketQueue *q)
{
    pthread_mutex_lock(&q->mu);
    int b = q->bytes;
    pthread_mutex_unlock(&q->mu);
    return b;
}

static int has_pending_seek(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int pending = g_pl.quit || g_pl.seek_req || g_pl.video_reseek_req;
    pthread_mutex_unlock(&g_pl.mu);
    return pending;
}

static int seek_format_ms(AVFormatContext *fmt, int stream_idx, int64_t ms, int flags)
{
    if (!fmt || stream_idx < 0 || (unsigned)stream_idx >= fmt->nb_streams) return -1;
    if (fmt->pb) {
        fmt->pb->error = 0;
        fmt->pb->eof_reached = 0;
    }
    AVStream *st = fmt->streams[stream_idx];
    int64_t ts = av_rescale_q(ms > 0 ? ms : 0, (AVRational){ 1, 1000 }, st->time_base);
    return av_seek_frame(fmt, stream_idx, ts, flags);
}

static int sleep_interruptible_ms(int ms)
{
    for (int el = 0; el < ms; el += 20) {
        if (has_pending_seek()) return 1;
        int slice = (ms - el > 20) ? 20 : (ms - el);
        sleep_ms(slice);
    }
    return has_pending_seek() ? 1 : 0;
}

static void *net_thread_fn(void *arg)
{
    (void)arg;
    set_thread_nice(4);
    PlayConfig cfg;
    pthread_mutex_lock(&g_pl.mu);
    cfg = g_pl.cfg;
    pthread_mutex_unlock(&g_pl.mu);

    const char *a_url = NULL, *a_bak = NULL;
    int64_t a_size = 0;
    pc_first_url(&cfg, 0, &a_url, &a_bak, &a_size);

    void *a_fmt_v = NULL, *a_avio = NULL, *a_op = NULL;
    void *v_fmt_v = NULL, *v_avio = NULL, *v_op = NULL;
    int open_rc = -1;
    if (cfg.src_kind == 1) {
        if (pl_avio_file_open(a_url, cfg.audio_size, &a_avio, &a_op) == 0) {
            open_rc = avio_open_custom_format(&a_fmt_v, a_avio);
            if (open_rc != 0) {
                pl_avio_file_close(a_avio, a_op);
                a_avio = NULL; a_op = NULL;
            }
        }
    } else {
        open_rc = avio_http_open_format(&a_fmt_v, a_url, a_bak, a_size, &a_avio, &a_op);
    }

    if (open_rc != 0) {
        pl_log("[T2.1] DEMUX_OPEN_FAIL audio src_kind=%d", cfg.src_kind);
        pthread_mutex_lock(&g_pl.mu);
        g_pl.streams_err = 1;
        g_pl.streams_ready = 1;
        pthread_cond_broadcast(&g_pl.streams_cv);
        pthread_mutex_unlock(&g_pl.mu);
        pq_set_eof(&g_pl.audio_q);
        if (cfg.has_video) pq_set_eof(&g_pl.video_q);
        return NULL;
    }

    pthread_mutex_lock(&g_pl.mu);
    g_pl.audio_op = a_op;
    int aborted = g_pl.quit;
    pthread_mutex_unlock(&g_pl.mu);
    if (aborted) goto cleanup;

    AVFormatContext *a_fmt = (AVFormatContext *)a_fmt_v;
    a_fmt->probesize = 256 * 1024;
    a_fmt->max_analyze_duration = 500000;
    if (avformat_find_stream_info(a_fmt, NULL) < 0) {
        pl_log("[T2.1] DEMUX_STREAM_INFO_FAIL audio");
        goto fail_streams;
    }
    int a_idx = av_find_best_stream(a_fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);

    AVFormatContext *v_fmt = NULL;
    int v_idx = -1;
    if (cfg.muxed && cfg.has_video) {
        /* durl 单路复用流（FLV/MP4）：音频与视频共用 a_fmt，不再额外开第二条 HTTP 连接 */
        v_idx = av_find_best_stream(a_fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    } else if (cfg.has_video && cfg.video_url[0]) {
        const char *v_url = NULL, *v_bak = NULL;
        int64_t v_size = 0;
        pc_first_url(&cfg, 1, &v_url, &v_bak, &v_size);
        int vopen = -1;
        if (cfg.src_kind == 1) {
            if (pl_avio_file_open(v_url, cfg.video_size, &v_avio, &v_op) == 0) {
                vopen = avio_open_custom_format(&v_fmt_v, v_avio);
                if (vopen != 0) {
                    pl_avio_file_close(v_avio, v_op);
                    v_avio = NULL; v_op = NULL;
                }
            }
        } else {
            vopen = avio_http_open_format(&v_fmt_v, v_url, v_bak, v_size, &v_avio, &v_op);
        }
        if (vopen == 0) {
            pthread_mutex_lock(&g_pl.mu);
            g_pl.video_op = v_op;
            aborted = g_pl.quit;
            pthread_mutex_unlock(&g_pl.mu);
            if (aborted) goto cleanup;

            v_fmt = (AVFormatContext *)v_fmt_v;
            v_fmt->probesize = 256 * 1024;
            v_fmt->max_analyze_duration = 500000;
            if (avformat_find_stream_info(v_fmt, NULL) >= 0) {
                v_idx = av_find_best_stream(v_fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
            }
        } else {
            pl_log("[T2.1] DEMUX_OPEN_FAIL video src_kind=%d", cfg.src_kind);
        }
    }

    {
        AVFormatContext *vf = cfg.muxed ? a_fmt : v_fmt;
        int a_codec = (a_idx >= 0 && a_fmt->streams[a_idx]->codecpar) ? (int)a_fmt->streams[a_idx]->codecpar->codec_id : -1;
        int v_codec = (vf && v_idx >= 0 && vf->streams[v_idx]->codecpar) ? (int)vf->streams[v_idx]->codecpar->codec_id : -1;
        pl_log("[T2.1] DEMUX_OPEN muxed=%d a_idx=%d v_idx=%d a_codec=%d v_codec=%d", cfg.muxed, a_idx, v_idx, a_codec, v_codec);
    }

    pthread_mutex_lock(&g_pl.mu);
    if (a_idx >= 0 && a_fmt->streams[a_idx]->codecpar) {
        g_pl.a_par = avcodec_parameters_alloc();
        if (g_pl.a_par) {
            avcodec_parameters_copy(g_pl.a_par, a_fmt->streams[a_idx]->codecpar);
            g_pl.a_tb = a_fmt->streams[a_idx]->time_base;
        }
    }
    {
        AVFormatContext *vf = cfg.muxed ? a_fmt : v_fmt;
        if (vf && v_idx >= 0 && vf->streams[v_idx]->codecpar) {
            g_pl.v_par = avcodec_parameters_alloc();
            if (g_pl.v_par) {
                avcodec_parameters_copy(g_pl.v_par, vf->streams[v_idx]->codecpar);
                g_pl.v_tb = vf->streams[v_idx]->time_base;
            }
        }
    }
    g_pl.streams_ready = 1;
    pthread_cond_broadcast(&g_pl.streams_cv);
    pthread_mutex_unlock(&g_pl.mu);

    if (cfg.start_ms > 0) {
        seek_format_ms(a_fmt, a_idx, cfg.start_ms, AVSEEK_FLAG_BACKWARD);
        if (!cfg.muxed && v_fmt && v_idx >= 0) seek_format_ms(v_fmt, v_idx, cfg.start_ms, AVSEEK_FLAG_BACKWARD);
    }

    int a_eof = (a_idx < 0);
    int v_eof = cfg.muxed ? (v_idx < 0) : (!v_fmt || v_idx < 0);
    if (a_eof) pq_set_eof(&g_pl.audio_q);
    if (cfg.has_video && v_eof) pq_set_eof(&g_pl.video_q);
    int64_t last_vreseek_ms = 0;
    int64_t last_a_pts_ms = cfg.start_ms > 0 ? cfg.start_ms : 0;
    int64_t last_v_pts_ms = cfg.start_ms > 0 ? cfg.start_ms : 0;
    int a_err_streak = 0;
    int v_err_streak = 0;
    const int a_high = (g_pl.audio_q.max_bytes * 7) / 8;
    const int v_high = (g_pl.video_q.max_bytes * 7) / 8;

    while (!is_quit()) {
        int do_seek = 0;
        int64_t seek_ms = 0;
        int do_vreseek = 0;
        int64_t vseek_ms = 0;

        pthread_mutex_lock(&g_pl.mu);
        if (g_pl.seek_req) {
            do_seek = 1;
            seek_ms = g_pl.seek_target_ms;
            g_pl.seek_req = 0;
            g_pl.video_reseek_req = 0;
        } else if (g_pl.video_reseek_req) {
            int64_t now = mono_ms();
            if (last_vreseek_ms == 0 || now - last_vreseek_ms >= 4000) {
                do_vreseek = 1;
                vseek_ms = g_pl.video_reseek_ms;
                last_vreseek_ms = now;
            }
            g_pl.video_reseek_req = 0;
        }
        pthread_mutex_unlock(&g_pl.mu);

        if (do_seek) {
            pl_log("[T2.1] DEMUX_SEEK target_ms=%" PRId64, seek_ms);
            __atomic_store_n(&g_pl.net_eof, 0, __ATOMIC_RELEASE);
            __atomic_store_n(&g_pl.reached_eof, 0, __ATOMIC_RELEASE);
            vdec_abort_wait(1);
            pq_flush(&g_pl.audio_q);
            seek_format_ms(a_fmt, a_idx, seek_ms, AVSEEK_FLAG_BACKWARD);
            a_eof = (a_idx < 0);
            a_err_streak = 0;
            last_a_pts_ms = seek_ms > 0 ? seek_ms : 0;
            if (cfg.muxed) {
                if (v_idx >= 0) {
                    pq_flush(&g_pl.video_q);
                    v_eof = 0;
                    v_err_streak = 0;
                    last_v_pts_ms = seek_ms > 0 ? seek_ms : 0;
                }
            } else if (v_fmt && v_idx >= 0) {
                pq_flush(&g_pl.video_q);
                seek_format_ms(v_fmt, v_idx, seek_ms, AVSEEK_FLAG_BACKWARD);
                v_eof = 0;
                v_err_streak = 0;
                last_v_pts_ms = seek_ms > 0 ? seek_ms : 0;
            }
            vdec_abort_wait(0);
            last_vreseek_ms = mono_ms();
        } else if (do_vreseek && !cfg.muxed && v_fmt && v_idx >= 0) {
            pl_log("[T2.4] AVSYNC_RESEEK target_ms=%" PRId64, vseek_ms);
            vdec_abort_wait(1);
            pq_flush(&g_pl.video_q);
            /* 使用后向关键帧定位（DASH fMP4 前向 seek 易直接跳到 EOF 导致永久冻屏） */
            int src = seek_format_ms(v_fmt, v_idx, vseek_ms, AVSEEK_FLAG_BACKWARD);
            if (src < 0) {
                pl_log("[T2.4] AVSYNC_RESEEK fail rc=%d, keep decoding", src);
            } else {
                v_eof = 0;
                v_err_streak = 0;
                last_v_pts_ms = vseek_ms > 0 ? vseek_ms : 0;
            }
            vdec_abort_wait(0);
        }

        if (a_eof && v_eof) {
            __atomic_store_n(&g_pl.net_eof, 1, __ATOMIC_RELEASE);
            pthread_mutex_lock(&g_pl.mu);
            while (!g_pl.quit && !g_pl.seek_req && !g_pl.video_reseek_req) {
                pthread_cond_wait(&g_pl.net_cv, &g_pl.mu);
            }
            pthread_mutex_unlock(&g_pl.mu);
            continue;
        }

        int ab = pq_bytes(&g_pl.audio_q);
        int vb = pq_bytes(&g_pl.video_q);
        int a_need = (!a_eof && ab < a_high);
        int v_need = (!v_eof && !has_pending_seek() && vb < v_high);

        if (cfg.muxed) {
            if ((!a_eof && ab < a_high) || (!v_eof && vb < v_high)) {
                AVPacket *pkt = av_packet_alloc();
                if (!pkt) break;
                int64_t t0 = mono_ms();
                int rc = av_read_frame(a_fmt, pkt);
                perf_record(PERF_DEMUX, mono_ms() - t0);
                if (rc < 0) {
                    av_packet_free(&pkt);
                    if (rc == AVERROR_EOF || rc == AVERROR_EXIT || is_quit()) {
                        a_eof = 1;
                        v_eof = 1;
                        pq_set_eof(&g_pl.audio_q);
                        if (cfg.has_video) pq_set_eof(&g_pl.video_q);
                    } else if (a_err_streak < 5) {
                        a_err_streak++;
                        pl_log("[T2.1] STREAM_ERR muxed rc=%d streak=%d pts=%" PRId64,
                               rc, a_err_streak, last_a_pts_ms);
                        int wait_ms = (a_err_streak == 1) ? 200 : (a_err_streak == 2 ? 500 : 1000);
                        if (!sleep_interruptible_ms(wait_ms)) {
                            seek_format_ms(a_fmt, a_idx, last_a_pts_ms, AVSEEK_FLAG_BACKWARD);
                        }
                    } else {
                        a_eof = 1;
                        v_eof = 1;
                        pq_set_eof(&g_pl.audio_q);
                        if (cfg.has_video) pq_set_eof(&g_pl.video_q);
                    }
                } else if (pkt->stream_index == a_idx) {
                    a_err_streak = 0;
                    int64_t pts = (pkt->pts != AV_NOPTS_VALUE) ? pkt->pts : pkt->dts;
                    if (pts != AV_NOPTS_VALUE && a_idx >= 0) {
                        int64_t ms = av_rescale_q(pts, a_fmt->streams[a_idx]->time_base, (AVRational){ 1, 1000 });
                        if (ms >= 0) last_a_pts_ms = ms;
                    }
                    if (pq_push(&g_pl.audio_q, pkt) != 0) break;
                } else if (pkt->stream_index == v_idx && cfg.has_video) {
                    a_err_streak = 0;
                    int64_t pts = (pkt->pts != AV_NOPTS_VALUE) ? pkt->pts : pkt->dts;
                    if (pts != AV_NOPTS_VALUE && v_idx >= 0) {
                        int64_t ms = av_rescale_q(pts, a_fmt->streams[v_idx]->time_base, (AVRational){ 1, 1000 });
                        if (ms >= 0) last_v_pts_ms = ms;
                    }
                    if (pq_push(&g_pl.video_q, pkt) != 0) {
                        v_eof = 1;
                    }
                } else {
                    av_packet_free(&pkt);
                }
            } else {
                sleep_interruptible_ms(10);
            }
            continue;
        }

        if (a_need && (v_eof || !v_need || ab < 64 * 1024 || ab <= vb)) {
            AVPacket *pkt = av_packet_alloc();
            if (!pkt) break;
            int64_t t0 = mono_ms();
            int rc = av_read_frame(a_fmt, pkt);
            perf_record(PERF_DEMUX, mono_ms() - t0);
            if (rc < 0) {
                av_packet_free(&pkt);
                if (rc == AVERROR_EOF || rc == AVERROR_EXIT || is_quit()) {
                    a_eof = 1;
                    pq_set_eof(&g_pl.audio_q);
                } else if (a_err_streak < 5) {
                    a_err_streak++;
                    pl_log("[T2.1] STREAM_ERR audio rc=%d streak=%d pts=%" PRId64,
                           rc, a_err_streak, last_a_pts_ms);
                    int wait_ms = (a_err_streak == 1) ? 200 : (a_err_streak == 2 ? 500 : 1000);
                    if (!sleep_interruptible_ms(wait_ms)) {
                        seek_format_ms(a_fmt, a_idx, last_a_pts_ms, AVSEEK_FLAG_BACKWARD);
                    }
                } else {
                    pl_log("[T2.1] STREAM_EOF audio after %d errs", a_err_streak);
                    a_eof = 1;
                    pq_set_eof(&g_pl.audio_q);
                }
            } else if (pkt->stream_index == a_idx) {
                a_err_streak = 0;
                int64_t pts = (pkt->pts != AV_NOPTS_VALUE) ? pkt->pts : pkt->dts;
                if (pts != AV_NOPTS_VALUE && a_idx >= 0) {
                    int64_t ms = av_rescale_q(pts, a_fmt->streams[a_idx]->time_base, (AVRational){ 1, 1000 });
                    if (ms >= 0) last_a_pts_ms = ms;
                }
                if (pq_push(&g_pl.audio_q, pkt) != 0) break;
            } else {
                av_packet_free(&pkt);
            }
        }

        if (v_need && !has_pending_seek()) {
            int vburst = (vb < 256 * 1024) ? 4 : 1;
            for (int vi = 0; vi < vburst && !v_eof && !has_pending_seek(); ++vi) {
                if (pq_bytes(&g_pl.video_q) >= v_high) break;
                AVPacket *pkt = av_packet_alloc();
                if (!pkt) break;
                int64_t t0 = mono_ms();
                int rc = av_read_frame(v_fmt, pkt);
                perf_record(PERF_DEMUX, mono_ms() - t0);
                if (rc < 0) {
                    av_packet_free(&pkt);
                    if (rc == AVERROR_EOF || rc == AVERROR_EXIT || is_quit()) {
                        v_eof = 1;
                        pq_set_eof(&g_pl.video_q);
                    } else if (v_err_streak < 5) {
                        v_err_streak++;
                        pl_log("[T2.1] STREAM_ERR video rc=%d streak=%d pts=%" PRId64,
                               rc, v_err_streak, last_v_pts_ms);
                        int wait_ms = (v_err_streak == 1) ? 200 : (v_err_streak == 2 ? 500 : 1000);
                        if (!sleep_interruptible_ms(wait_ms)) {
                            seek_format_ms(v_fmt, v_idx, last_v_pts_ms, AVSEEK_FLAG_BACKWARD);
                        }
                        break;
                    } else {
                        pl_log("[T2.1] STREAM_EOF video after %d errs", v_err_streak);
                        v_eof = 1;
                        pq_set_eof(&g_pl.video_q);
                    }
                } else if (pkt->stream_index == v_idx) {
                    v_err_streak = 0;
                    int64_t pts = (pkt->pts != AV_NOPTS_VALUE) ? pkt->pts : pkt->dts;
                    if (pts != AV_NOPTS_VALUE && v_idx >= 0) {
                        int64_t ms = av_rescale_q(pts, v_fmt->streams[v_idx]->time_base, (AVRational){ 1, 1000 });
                        if (ms >= 0) last_v_pts_ms = ms;
                    }
                    if (pq_push(&g_pl.video_q, pkt) != 0) {
                        v_eof = 1;
                        break;
                    }
                } else {
                    av_packet_free(&pkt);
                }
            }
        }

        /* 双路均达高水位或缓冲充足时让出单核时间片，且可即时响应 quit/seek（C-24） */
        if (!a_need && !v_need) {
            sleep_interruptible_ms(10);
        } else if (pq_bytes(&g_pl.audio_q) > 256 * 1024 &&
                   (!cfg.has_video || pq_bytes(&g_pl.video_q) > 512 * 1024)) {
            sleep_interruptible_ms(5);
        }
    }

cleanup:
    pq_set_eof(&g_pl.audio_q);
    if (cfg.has_video) pq_set_eof(&g_pl.video_q);

    pthread_mutex_lock(&g_pl.mu);
    if (!g_pl.streams_ready) {
        g_pl.streams_err = 1;
        g_pl.streams_ready = 1;
        pthread_cond_broadcast(&g_pl.streams_cv);
    }
    g_pl.audio_op = NULL;
    g_pl.video_op = NULL;
    pthread_mutex_unlock(&g_pl.mu);

    if (cfg.src_kind == 1) {
        if (v_op) avio_file_abort(v_op);
        if (a_op) avio_file_abort(a_op);
        avio_close_custom_format(&v_fmt_v);
        pl_avio_file_close(v_avio, v_op);
        avio_close_custom_format(&a_fmt_v);
        pl_avio_file_close(a_avio, a_op);
    } else {
        avio_http_close_format(&v_fmt_v, &v_avio, &v_op);
        avio_http_close_format(&a_fmt_v, &a_avio, &a_op);
    }
    return NULL;

fail_streams:
    pthread_mutex_lock(&g_pl.mu);
    g_pl.streams_err = 1;
    g_pl.streams_ready = 1;
    pthread_cond_broadcast(&g_pl.streams_cv);
    pthread_mutex_unlock(&g_pl.mu);
    goto cleanup;
}

static int is_paused(void)
{
    return ls_current() == LS_PAUSED;
}

static int wait_while_paused(int *ao_ok, int *out_rate, int64_t *wall_anchor, int64_t *written_frames)
{
    if (!is_paused()) return 0;
    while (is_paused() && !is_quit()) {
        sleep_ms(15);
    }
    *wall_anchor = mono_ms();
    *written_frames = 0;
    if (is_quit()) return 1;
    /* 用户主动点击“继续”解除暂停时清除断连熔断标志，重新打开当前输出设备 */
    ao_clear_becoming_noisy();
    if (ao_ok && ls_audio_allowed()) {
        *ao_ok = (ao_open(44100, 2) == 0);
        if (*ao_ok && out_rate) *out_rate = ao_active_rate();
    }
    return 0;
}

static void write_pcm_paced(const int16_t *pcm, int frames, int *ao_ok, int *out_rate,
                            int64_t *wall_anchor_ms, int64_t *written_frames,
                            int64_t *last_ao_retry_ms, int *fast_write_streak)
{
    static int wr_samples = 0;
    static int64_t wr_sum_ms = 0;
    int rate = (out_rate && *out_rate > 0) ? *out_rate : 44100;
    int64_t last_dt = 0;
    if (frames <= 0) return;

    /* 外设（蓝牙/有线耳机）刚断开：立即暂停，绝不继续写或重开扬声器 */
    if (ao_peek_becoming_noisy() != 0) {
        if (ao_ok) *ao_ok = 0;
        ls_transition(LS_PAUSED);
        return;
    }

    if (is_paused()) {
        if (wait_while_paused(ao_ok, out_rate, wall_anchor_ms, written_frames)) return;
        if (fast_write_streak) *fast_write_streak = 0;
        rate = (out_rate && *out_rate > 0) ? *out_rate : 44100;
    }

    if (ao_ok && !(*ao_ok) && ls_audio_allowed() && ao_peek_becoming_noisy() == 0) {
        int64_t now_r = mono_ms();
        if (*last_ao_retry_ms == 0 || now_r - *last_ao_retry_ms >= 500) {
            *last_ao_retry_ms = now_r;
            if (ao_open(44100, 2) == 0) {
                *ao_ok = 1;
                if (out_rate) *out_rate = ao_active_rate();
                rate = (out_rate && *out_rate > 0) ? *out_rate : 44100;
                *wall_anchor_ms = mono_ms();
                *written_frames = 0;
                if (fast_write_streak) *fast_write_streak = 0;
                pl_log("[T2.2] AO_RECOVERED backend=%d rate=%d", ao_backend(), rate);
            }
        }
    }

    if (ao_ok && *ao_ok) {
        int64_t t0 = mono_ms();
        int wr = ao_write(pcm, frames);
        if (ao_peek_becoming_noisy() != 0) {
            *ao_ok = 0;
            ls_transition(LS_PAUSED);
            return;
        }
        /* 若写入失败且并非外设断连，允许单次重开恢复（蓝牙态留 60ms 给 BlueALSA 释放 FIFO） */
        if (wr < 0 && ls_audio_allowed()) {
            int was_bt = ao_is_bt_active();
            ao_close();
            if (was_bt) sleep_ms(60);
            if (ao_open(44100, 2) == 0) {
                if (out_rate) *out_rate = ao_active_rate();
                rate = (out_rate && *out_rate > 0) ? *out_rate : 44100;
                wr = ao_write(pcm, frames);
            }
        }
        if (ao_peek_becoming_noisy() != 0) {
            *ao_ok = 0;
            ls_transition(LS_PAUSED);
            return;
        }
        int64_t dt = mono_ms() - t0;
        last_dt = dt;
        if (wr == 0 && !ls_audio_allowed()) {
            return;
        }
        if (wr < 0) {
            *ao_ok = 0;
            *last_ao_retry_ms = mono_ms();
            ac_on_output(frames, rate);
            wr = frames;
        }
        if (wr > 0) {
            int reanchor_ms = ao_is_bt_active() ? 350 : 120;
            *written_frames += wr;
            if (dt > reanchor_ms) {
                *wall_anchor_ms = mono_ms();
                *written_frames = 0;
            }
            if (wr_samples < 10) {
                wr_sum_ms += dt;
                wr_samples++;
                if (wr_samples == 10) {
                    pl_log("[T2.2] AUDIO_WRITE_LATENCY avg_ms=%" PRId64 " samples=10", wr_sum_ms / 10);
                }
            }
        }
    } else {
        ac_on_output(frames, rate);
        *written_frames += frames;
    }

    int64_t now = mono_ms();
    if (*wall_anchor_ms == 0) *wall_anchor_ms = now;
    int64_t media_elapsed = (*written_frames * 1000LL) / (int64_t)rate;
    int64_t wall_elapsed = now - *wall_anchor_ms;
    /* 硬件后端（bluealsa 阻塞管道 / tinyalsa pcm_writei）自带硬件时钟背压，
     * 仅在无硬件设备或异常非阻塞飞跑时才触发软件休眠，彻底消除与蓝牙/晶振双重限速打架。 */
    int sp_ms = ao_compute_soft_pace_sleep_ms(ao_ok ? *ao_ok : 0, media_elapsed, wall_elapsed,
                                              last_dt, fast_write_streak);
    if (sp_ms > 0) {
        sleep_ms(sp_ms);
    }
}

static void flush_audio_coal(int16_t *coal_buf, int *coal_frames, int *ao_ok, int *out_rate,
                             int64_t *wall_anchor, int64_t *written_frames,
                             int64_t *last_ao_retry_ms, int *fast_write_streak)
{
    if (*coal_frames <= 0) return;
    write_pcm_paced(coal_buf, *coal_frames, ao_ok, out_rate, wall_anchor, written_frames,
                    last_ao_retry_ms, fast_write_streak);
    *coal_frames = 0;
}

static void append_audio_coal(int16_t *coal_buf, int *coal_frames, const int16_t *src, int frames,
                              int *ao_ok, int *out_rate, int64_t *wall_anchor, int64_t *written_frames,
                              int64_t *last_ao_retry_ms, int *fast_write_streak)
{
    int off = 0;
    /* 统一 1024 帧（4096 B，@48kHz=21.3ms），与 libydhal_audio 对 BT/外放的推荐块大小严格一致 */
    const int target_chunk = 1024;
    while (off < frames) {
        int avail = 4096 - *coal_frames;
        int take = frames - off;
        if (take > avail) take = avail;
        if (take > 0) {
            memcpy(coal_buf + (*coal_frames) * 2, src + off * 2, (size_t)take * 2u * sizeof(int16_t));
            *coal_frames += take;
            off += take;
        }
        if (*coal_frames >= target_chunk) {
            flush_audio_coal(coal_buf, coal_frames, ao_ok, out_rate, wall_anchor, written_frames,
                             last_ao_retry_ms, fast_write_streak);
            if (is_paused() || ao_peek_becoming_noisy() != 0) break;
        }
    }
}

static SwrContext *recreate_swr(SwrContext *old_swr, AVCodecContext *cc, int out_rate)
{
    if (old_swr) swr_free(&old_swr);
    SwrContext *swr = NULL;
    AVChannelLayout out_ch = AV_CHANNEL_LAYOUT_STEREO;
    if (swr_alloc_set_opts2(&swr, &out_ch, AV_SAMPLE_FMT_S16, out_rate,
                            &cc->ch_layout, cc->sample_fmt,
                            cc->sample_rate > 0 ? cc->sample_rate : 44100,
                            0, NULL) < 0 || !swr || swr_init(swr) < 0) {
        if (swr) swr_free(&swr);
        pl_log("[T2.2] SWR_INIT_FAIL out_rate=%d", out_rate);
        return NULL;
    }
    return swr;
}

static void *audio_thread_fn(void *arg)
{
    (void)arg;
    set_thread_nice(-10);
    pthread_mutex_lock(&g_pl.mu);
    while (!g_pl.streams_ready && !g_pl.quit) {
        pthread_cond_wait(&g_pl.streams_cv, &g_pl.mu);
    }
    int err = g_pl.streams_err || !g_pl.a_par;
    AVCodecParameters *par = g_pl.a_par;
    AVRational tb = g_pl.a_tb;
    pthread_mutex_unlock(&g_pl.mu);

    if (err) {
        AVPacket *pkt = NULL;
        while (pq_pop(&g_pl.audio_q, &pkt, NULL) == 0) av_packet_free(&pkt);
        return NULL;
    }

    const AVCodec *codec = avcodec_find_decoder(par->codec_id);
    AVCodecContext *cc = codec ? avcodec_alloc_context3(codec) : NULL;
    if (!cc || avcodec_parameters_to_context(cc, par) < 0 || avcodec_open2(cc, codec, NULL) < 0) {
        pl_log("[T2.2] ADEC_OPEN_FAIL codec=%d", (int)par->codec_id);
        if (cc) avcodec_free_context(&cc);
        AVPacket *pkt = NULL;
        while (pq_pop(&g_pl.audio_q, &pkt, NULL) == 0) av_packet_free(&pkt);
        return NULL;
    }

    AVFrame *fr = av_frame_alloc();
    int ao_ok = (ao_open(44100, 2) == 0);
    int out_rate = ao_ok ? ao_active_rate() : 44100;
    int swr_rate = out_rate;
    SwrContext *swr = recreate_swr(NULL, cc, swr_rate);
    sonicStream sonic = sonicCreateStream(swr_rate, 2);
    int64_t last_ao_retry_ms = mono_ms();
    pl_log("[T2.2] AUDIO_DEC_READY codec=%d sr=%d out_rate=%d ao_ok=%d route=%d",
           (int)par->codec_id, cc->sample_rate, out_rate, ao_ok, ao_current_route());

    int16_t *pcm_buf = (int16_t *)calloc(8192u * 2u, sizeof(int16_t));
    int16_t *sonic_out = (int16_t *)calloc(8192u * 2u, sizeof(int16_t));
    int16_t *coal_buf = (int16_t *)calloc(4096u * 2u, sizeof(int16_t));
    if (!pcm_buf || !sonic_out || !coal_buf) {
        free(pcm_buf);
        free(sonic_out);
        free(coal_buf);
        if (ao_ok) ao_close();
        if (sonic) sonicDestroyStream(sonic);
        if (swr) swr_free(&swr);
        if (fr) av_frame_free(&fr);
        avcodec_free_context(&cc);
        return NULL;
    }
    int coal_frames = 0;
    int fast_write_streak = 0;
    uint32_t last_serial = 0;
    int anchored = 0;
    int64_t wall_anchor = 0;
    int64_t written_frames = 0;
    float cur_speed = 1.0f;

    while (!is_quit()) {
        if (is_paused()) {
            flush_audio_coal(coal_buf, &coal_frames, &ao_ok, &out_rate, &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
            if (wait_while_paused(&ao_ok, &out_rate, &wall_anchor, &written_frames)) break;
            fast_write_streak = 0;
            continue;
        }
        AVPacket *pkt = NULL;
        uint32_t ser = 0;
        int prc = pq_pop(&g_pl.audio_q, &pkt, &ser);
        if (prc < 0) break;
        if (prc == 1) {
            flush_audio_coal(coal_buf, &coal_frames, &ao_ok, &out_rate, &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
            /* EOF 刷完尾帧后主动释放音频设备句柄，并置 ao_ok=0 与退出清理隔离，杜绝占位或双重关闭 */
            if (ao_ok) {
                ao_close();
                ao_ok = 0;
            }
            if (__atomic_load_n(&g_pl.net_eof, __ATOMIC_ACQUIRE)) {
                __atomic_store_n(&g_pl.reached_eof, 1, __ATOMIC_RELEASE);
            }
            if (pq_wait_resume(&g_pl.audio_q) != 0) break;
            continue;
        }

        uint32_t c = __atomic_add_fetch(&g_pl.a_pkts, 1, __ATOMIC_RELAXED);
        if (c == 1) pl_log("[T2.1] FIRST_AUDIO_PKT size=%d", pkt->size);

        if (last_serial != 0 && ser != last_serial) {
            avcodec_flush_buffers(cc);
            if (sonic) sonicFlushStream(sonic);
            coal_frames = 0;
            fast_write_streak = 0;
            anchored = 0;
            wall_anchor = 0;
            written_frames = 0;
            last_ao_retry_ms = 0;
        }
        last_serial = ser;

        if (avcodec_send_packet(cc, pkt) >= 0) {
            while (avcodec_receive_frame(cc, fr) == 0 && !is_quit()) {
                if (is_paused()) {
                    flush_audio_coal(coal_buf, &coal_frames, &ao_ok, &out_rate, &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
                    if (wait_while_paused(&ao_ok, &out_rate, &wall_anchor, &written_frames)) break;
                    fast_write_streak = 0;
                }
                /* 若插拔 USB-C 数字耳机或切换蓝牙导致硬件采样率在 44100/48000 间切换，即时重建重采样与变速器 */
                {
                    int cur_hw_rate = ao_ok ? ao_active_rate() : out_rate;
                    if (cur_hw_rate > 0 && cur_hw_rate != swr_rate) {
                        coal_frames = 0;
                        fast_write_streak = 0;
                        out_rate = cur_hw_rate;
                        swr_rate = cur_hw_rate;
                        swr = recreate_swr(swr, cc, swr_rate);
                        if (sonic) sonicDestroyStream(sonic);
                        sonic = sonicCreateStream(swr_rate, 2);
                        if (sonic) sonicSetSpeed(sonic, cur_speed);
                        wall_anchor = mono_ms();
                        written_frames = 0;
                        pl_log("[T2.2] SWR_RESYNC out_rate=%d", swr_rate);
                    }
                }
                if (!anchored) {
                    int64_t pts = fr->best_effort_timestamp;
                    if (pts == AV_NOPTS_VALUE) pts = fr->pts;
                    int64_t pts_ms = (pts != AV_NOPTS_VALUE)
                                         ? av_rescale_q(pts, tb, (AVRational){ 1, 1000 })
                                         : 0;
                    ac_anchor(pts_ms);
                    wall_anchor = mono_ms();
                    written_frames = 0;
                    fast_write_streak = 0;
                    anchored = 1;
                    pl_log("[T2.2] AC_ANCHOR media_ms=%" PRId64 " master=%" PRId64, pts_ms, ac_master_ms());
                }

                pthread_mutex_lock(&g_pl.mu);
                float sp = g_pl.target_speed;
                pthread_mutex_unlock(&g_pl.mu);
                if (sp != cur_speed) {
                    flush_audio_coal(coal_buf, &coal_frames, &ao_ok, &out_rate, &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
                    cur_speed = sp;
                    if (sonic) sonicSetSpeed(sonic, cur_speed);
                    wall_anchor = mono_ms();
                    written_frames = 0;
                    fast_write_streak = 0;
                }

                int out_frames = 0;
                if (swr) {
                    int max_out = (int)av_rescale_rnd(swr_get_delay(swr, cc->sample_rate) + fr->nb_samples,
                                                       swr_rate, cc->sample_rate > 0 ? cc->sample_rate : 44100, AV_ROUND_UP);
                    if (max_out > 8192) max_out = 8192;
                    uint8_t *dst[1] = { (uint8_t *)pcm_buf };
                    out_frames = swr_convert(swr, dst, max_out, (const uint8_t **)fr->extended_data, fr->nb_samples);
                }

                if (out_frames > 0) {
                    if (sonic && cur_speed != 1.0f) {
                        sonicWriteShortToStream(sonic, pcm_buf, out_frames);
                        int rd;
                        while ((rd = sonicReadShortFromStream(sonic, sonic_out, 8192)) > 0) {
                            if (is_paused()) {
                                flush_audio_coal(coal_buf, &coal_frames, &ao_ok, &out_rate, &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
                                if (wait_while_paused(&ao_ok, &out_rate, &wall_anchor, &written_frames)) break;
                                fast_write_streak = 0;
                            }
                            append_audio_coal(coal_buf, &coal_frames, sonic_out, rd, &ao_ok, &out_rate,
                                              &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
                        }
                    } else {
                        append_audio_coal(coal_buf, &coal_frames, pcm_buf, out_frames, &ao_ok, &out_rate,
                                          &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
                    }
                }
            }
        }
        av_packet_free(&pkt);
    }

    if (!is_quit() && coal_frames > 0) {
        flush_audio_coal(coal_buf, &coal_frames, &ao_ok, &out_rate, &wall_anchor, &written_frames, &last_ao_retry_ms, &fast_write_streak);
    }
    if (ao_ok) {
        ao_close();
        ao_ok = 0;
    }
    free(pcm_buf);
    free(sonic_out);
    free(coal_buf);
    if (sonic) sonicDestroyStream(sonic);
    if (swr) swr_free(&swr);
    if (fr) av_frame_free(&fr);
    avcodec_free_context(&cc);
    return NULL;
}

static void *video_thread_fn(void *arg)
{
    (void)arg;
    set_thread_nice(2);
    pthread_mutex_lock(&g_pl.mu);
    while (!g_pl.streams_ready && !g_pl.quit) {
        pthread_cond_wait(&g_pl.streams_cv, &g_pl.mu);
    }
    int err = g_pl.streams_err || !g_pl.v_par;
    AVCodecParameters *par = g_pl.v_par;
    AVRational tb = g_pl.v_tb;
    pthread_mutex_unlock(&g_pl.mu);

    if (err || vdec_open(par, tb) != 0) {
        AVPacket *pkt = NULL;
        while (pq_pop(&g_pl.video_q, &pkt, NULL) == 0) av_packet_free(&pkt);
        return NULL;
    }

    uint32_t last_serial = 0;
    while (!is_quit()) {
        if (is_paused()) {
            while (is_paused() && !is_quit()) sleep_ms(15);
            if (is_quit()) break;
            continue;
        }
        AVPacket *pkt = NULL;
        uint32_t ser = 0;
        int prc = pq_pop(&g_pl.video_q, &pkt, &ser);
        if (prc < 0) break;
        if (prc == 1) {
            if (pq_wait_resume(&g_pl.video_q) != 0) break;
            continue;
        }

        uint32_t c = __atomic_add_fetch(&g_pl.v_pkts, 1, __ATOMIC_RELAXED);
        if (c == 1) pl_log("[T2.1] FIRST_VIDEO_PKT size=%d", pkt->size);

        if ((last_serial != 0 && ser != last_serial) || (last_serial == 0 && ser > 1)) {
            vdec_flush();
        }
        last_serial = ser;

        int need_reseek = 0;
        vdec_decode_packet(pkt, &need_reseek);
        av_packet_free(&pkt);

        if (need_reseek) {
            int64_t target = ac_master_ms();
            if (target < 0) target = 0;
            pthread_mutex_lock(&g_pl.mu);
            g_pl.video_reseek_ms = target;
            g_pl.video_reseek_req = 1;
            pthread_cond_broadcast(&g_pl.net_cv);
            pthread_mutex_unlock(&g_pl.mu);
        }
    }

    vdec_close();
    return NULL;
}

int pl_start(const PlayConfig *cfg)
{
    if (!cfg || !cfg->audio_url[0]) return -1;
    if (ls_current() == LS_PAUSED) ls_transition(LS_APP_SHOW);

    pthread_mutex_lock(&g_pl.mu);
    if (g_pl.running) {
        pthread_mutex_unlock(&g_pl.mu);
        return 0;
    }

    g_pl.cfg = *cfg;
    g_pl.quit = 0;
    g_pl.seek_req = 0;
    g_pl.seek_target_ms = 0;
    g_pl.video_reseek_req = 0;
    g_pl.video_reseek_ms = 0;
    g_pl.streams_ready = 0;
    g_pl.streams_err = 0;
    g_pl.a_par = NULL;
    g_pl.v_par = NULL;
    g_pl.target_speed = 1.0f;
    g_pl.audio_op = NULL;
    g_pl.video_op = NULL;
    g_pl.is_file_src = (cfg->src_kind == 1) ? 1 : 0;
    __atomic_store_n(&g_pl.net_eof, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_pl.reached_eof, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_pl.a_pkts, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_pl.v_pkts, 0, __ATOMIC_RELAXED);
    g_pl.net_started = 0;
    g_pl.audio_started = 0;
    g_pl.video_started = 0;
    ao_clear_becoming_noisy();
    pq_init(&g_pl.audio_q, cfg->src_kind == 1 ? AUDIO_Q_FILE_MAX_BYTES : AUDIO_Q_MAX_BYTES);
    pq_init(&g_pl.video_q, cfg->src_kind == 1 ? VIDEO_Q_FILE_MAX_BYTES : VIDEO_Q_MAX_BYTES);
    ac_reset();
    perf_reset();

    int tc = cfg->has_video ? 3 : 2;
    pl_log("[T2.1] PL_START video=%d qn=%d dur_ms=%" PRId64 " threads=%d src_kind=%d",
           cfg->has_video ? 1 : 0, cfg->prefer_qn, cfg->dur_ms, tc, cfg->src_kind);

    if (pthread_create(&g_pl.net_th, NULL, net_thread_fn, NULL) != 0) goto fail;
    g_pl.net_started = 1;

    if (pthread_create(&g_pl.audio_th, NULL, audio_thread_fn, NULL) != 0) goto fail;
    g_pl.audio_started = 1;

    if (cfg->has_video) {
        if (pthread_create(&g_pl.video_th, NULL, video_thread_fn, NULL) != 0) goto fail;
        g_pl.video_started = 1;
    }

    g_pl.running = 1;
    g_pl.thread_count = tc;
    pthread_mutex_unlock(&g_pl.mu);
    return 0;

fail:
    g_pl.quit = 1;
    pq_abort(&g_pl.audio_q);
    pq_abort(&g_pl.video_q);
    pthread_cond_broadcast(&g_pl.net_cv);
    pthread_cond_broadcast(&g_pl.streams_cv);
    int join_net = g_pl.net_started;
    int join_audio = g_pl.audio_started;
    int join_video = g_pl.video_started;
    pthread_t net_th = g_pl.net_th;
    pthread_t audio_th = g_pl.audio_th;
    pthread_t video_th = g_pl.video_th;
    g_pl.net_started = 0;
    g_pl.audio_started = 0;
    g_pl.video_started = 0;
    g_pl.running = 0;
    g_pl.thread_count = 0;
    pthread_mutex_unlock(&g_pl.mu);

    if (join_video) pthread_join(video_th, NULL);
    if (join_audio) pthread_join(audio_th, NULL);
    if (join_net) pthread_join(net_th, NULL);

    if (g_pl.a_par) avcodec_parameters_free(&g_pl.a_par);
    if (g_pl.v_par) avcodec_parameters_free(&g_pl.v_par);
    pq_destroy(&g_pl.audio_q);
    pq_destroy(&g_pl.video_q);
    return -3;
}

int pl_stop(void)
{
    if (ls_current() == LS_PAUSED) ls_transition(LS_APP_SHOW);
    pthread_mutex_lock(&g_pl.mu);
    if (!g_pl.running && !g_pl.net_started && !g_pl.audio_started && !g_pl.video_started) {
        pthread_mutex_unlock(&g_pl.mu);
        return 0;
    }

    g_pl.quit = 1;
    vdec_abort_wait(1);
    if (g_pl.is_file_src) {
        if (g_pl.audio_op) avio_file_abort(g_pl.audio_op);
        if (g_pl.video_op) avio_file_abort(g_pl.video_op);
    } else {
        if (g_pl.audio_op) avio_http_abort(g_pl.audio_op);
        if (g_pl.video_op) avio_http_abort(g_pl.video_op);
    }
    pthread_cond_broadcast(&g_pl.net_cv);
    pthread_cond_broadcast(&g_pl.streams_cv);
    pq_abort(&g_pl.audio_q);
    pq_abort(&g_pl.video_q);

    int join_net = g_pl.net_started;
    int join_audio = g_pl.audio_started;
    int join_video = g_pl.video_started;
    pthread_t net_th = g_pl.net_th;
    pthread_t audio_th = g_pl.audio_th;
    pthread_t video_th = g_pl.video_th;

    g_pl.net_started = 0;
    g_pl.audio_started = 0;
    g_pl.video_started = 0;
    g_pl.running = 0;
    g_pl.thread_count = 0;
    pthread_mutex_unlock(&g_pl.mu);

    if (join_video) pthread_join(video_th, NULL);
    if (join_audio) pthread_join(audio_th, NULL);
    if (join_net) pthread_join(net_th, NULL);

    if (g_pl.a_par) avcodec_parameters_free(&g_pl.a_par);
    if (g_pl.v_par) avcodec_parameters_free(&g_pl.v_par);
    pq_destroy(&g_pl.audio_q);
    pq_destroy(&g_pl.video_q);
    pl_log("[T2.1] PL_STOP a_pkts=%u v_pkts=%u vdec=%u wait=%u",
           __atomic_load_n(&g_pl.a_pkts, __ATOMIC_RELAXED),
           __atomic_load_n(&g_pl.v_pkts, __ATOMIC_RELAXED),
           vdec_decoded_count(), vdec_wait_count());
    return 0;
}

int pl_seek(int64_t ms)
{
    pthread_mutex_lock(&g_pl.mu);
    if (!g_pl.running) {
        pthread_mutex_unlock(&g_pl.mu);
        return -1;
    }
    if (ms < 0) ms = 0;
    g_pl.seek_target_ms = ms;
    g_pl.seek_req = 1;
    __atomic_store_n(&g_pl.net_eof, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_pl.reached_eof, 0, __ATOMIC_RELEASE);
    vdec_abort_wait(1);
    pthread_cond_broadcast(&g_pl.net_cv);
    pthread_mutex_unlock(&g_pl.mu);
    return 0;
}

int pl_set_speed(float speed)
{
    int rc = ac_set_speed(speed);
    if (rc != 0) return rc;
    pthread_mutex_lock(&g_pl.mu);
    g_pl.target_speed = speed;
    pthread_mutex_unlock(&g_pl.mu);
    pl_log("[T2.2] AC_MASTER speed=%.2f master_ms=%" PRId64 " seg=%d",
           speed, ac_master_ms(), ac_segments());
    return 0;
}

int64_t pl_master_pts_ms(void)
{
    return ac_master_ms();
}

int pl_is_running(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int r = g_pl.running;
    pthread_mutex_unlock(&g_pl.mu);
    return r;
}

int pl_is_eof(void)
{
    return __atomic_load_n(&g_pl.reached_eof, __ATOMIC_ACQUIRE);
}

int pl_has_error(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int e = g_pl.streams_err;
    pthread_mutex_unlock(&g_pl.mu);
    return e;
}

int pl_thread_count(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int n = g_pl.thread_count;
    pthread_mutex_unlock(&g_pl.mu);
    return n;
}

void pl_get_stats(uint32_t *audio_pkts, uint32_t *video_pkts)
{
    if (audio_pkts) *audio_pkts = __atomic_load_n(&g_pl.a_pkts, __ATOMIC_RELAXED);
    if (video_pkts) *video_pkts = __atomic_load_n(&g_pl.v_pkts, __ATOMIC_RELAXED);
}
