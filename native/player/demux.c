#include "player/demux.h"
#include "player/avio_http.h"

#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/mathematics.h>
#include <libavutil/rational.h>

#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void pl_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    mkdir("/userdisk/bilipen", 0755);
    FILE *f = fopen("/userdisk/bilipen/debug.log", "ab");
    if (!f) return;
    fputs(buf, f);
    fputc('\n', f);
    fclose(f);
}

/* 音频 2 MB + 视频 6 MB = 8 MB 环形包池上限（C-38） */
#define AUDIO_Q_MAX_BYTES (2 * 1024 * 1024)
#define VIDEO_Q_MAX_BYTES (6 * 1024 * 1024)

typedef struct PacketNode {
    AVPacket *pkt;
    struct PacketNode *next;
} PacketNode;

typedef struct {
    PacketNode *head;
    PacketNode *tail;
    int bytes;
    int max_bytes;
    int quit;
    int eof;
    pthread_mutex_t mu;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} PacketQueue;

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t net_cv;
    PlayConfig cfg;
    int running;
    int quit;
    int thread_count;
    int seek_req;
    int64_t seek_target_ms;
    int net_started;
    int audio_started;
    int video_started;
    pthread_t net_th;
    pthread_t audio_th;
    pthread_t video_th;
    void *audio_op;
    void *video_op;
    uint32_t a_pkts;
    uint32_t v_pkts;
    PacketQueue audio_q;
    PacketQueue video_q;
} PlayerState;

static PlayerState g_pl = {
    .mu = PTHREAD_MUTEX_INITIALIZER,
    .net_cv = PTHREAD_COND_INITIALIZER
};

static void pq_init(PacketQueue *q, int max_bytes)
{
    memset(q, 0, sizeof *q);
    q->max_bytes = max_bytes;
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
    pthread_cond_broadcast(&q->not_full);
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

static int pq_pop(PacketQueue *q, AVPacket **out)
{
    pthread_mutex_lock(&q->mu);
    while (!q->head && !q->quit && !q->eof) {
        pthread_cond_wait(&q->not_empty, &q->mu);
    }
    if (q->quit || (!q->head && q->eof)) {
        pthread_mutex_unlock(&q->mu);
        return -1;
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
    free(node);
    pthread_cond_signal(&q->not_full);
    pthread_mutex_unlock(&q->mu);
    return 0;
}

static int is_quit(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int q = g_pl.quit;
    pthread_mutex_unlock(&g_pl.mu);
    return q;
}

static void seek_format_ms(AVFormatContext *fmt, int stream_idx, int64_t ms)
{
    if (!fmt || stream_idx < 0 || (unsigned)stream_idx >= fmt->nb_streams) return;
    AVStream *st = fmt->streams[stream_idx];
    int64_t ts = av_rescale_q(ms, (AVRational){1, 1000}, st->time_base);
    av_seek_frame(fmt, stream_idx, ts, AVSEEK_FLAG_BACKWARD);
}

static void *net_thread_fn(void *arg)
{
    (void)arg;
    PlayConfig cfg;
    pthread_mutex_lock(&g_pl.mu);
    cfg = g_pl.cfg;
    pthread_mutex_unlock(&g_pl.mu);

    const char *a_url = NULL, *a_bak = NULL;
    int64_t a_size = 0;
    pc_first_url(&cfg, 0, &a_url, &a_bak, &a_size);

    void *a_fmt_v = NULL, *a_avio = NULL, *a_op = NULL;
    void *v_fmt_v = NULL, *v_avio = NULL, *v_op = NULL;

    if (avio_http_open_format(&a_fmt_v, a_url, a_bak, a_size, &a_avio, &a_op) != 0) {
        pl_log("[T2.1] DEMUX_OPEN_FAIL audio");
        pq_set_eof(&g_pl.audio_q);
        if (cfg.has_video) pq_set_eof(&g_pl.video_q);
        return NULL;
    }

    pthread_mutex_lock(&g_pl.mu);
    g_pl.audio_op = a_op;
    int aborted = g_pl.quit;
    pthread_mutex_unlock(&g_pl.mu);
    if (aborted) {
        goto cleanup;
    }

    AVFormatContext *a_fmt = (AVFormatContext *)a_fmt_v;
    if (avformat_find_stream_info(a_fmt, NULL) < 0) {
        pl_log("[T2.1] DEMUX_STREAM_INFO_FAIL audio");
        goto cleanup;
    }
    int a_idx = av_find_best_stream(a_fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);

    AVFormatContext *v_fmt = NULL;
    int v_idx = -1;
    if (cfg.has_video && cfg.video_url[0]) {
        const char *v_url = NULL, *v_bak = NULL;
        int64_t v_size = 0;
        pc_first_url(&cfg, 1, &v_url, &v_bak, &v_size);
        if (avio_http_open_format(&v_fmt_v, v_url, v_bak, v_size, &v_avio, &v_op) == 0) {
            pthread_mutex_lock(&g_pl.mu);
            g_pl.video_op = v_op;
            aborted = g_pl.quit;
            pthread_mutex_unlock(&g_pl.mu);
            if (aborted) goto cleanup;

            v_fmt = (AVFormatContext *)v_fmt_v;
            if (avformat_find_stream_info(v_fmt, NULL) >= 0) {
                v_idx = av_find_best_stream(v_fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
            }
        } else {
            pl_log("[T2.1] DEMUX_OPEN_FAIL video");
        }
    }

    {
        int a_codec = (a_idx >= 0 && a_fmt->streams[a_idx]->codecpar) ? (int)a_fmt->streams[a_idx]->codecpar->codec_id : -1;
        int v_codec = (v_fmt && v_idx >= 0 && v_fmt->streams[v_idx]->codecpar) ? (int)v_fmt->streams[v_idx]->codecpar->codec_id : -1;
        pl_log("[T2.1] DEMUX_OPEN a_idx=%d v_idx=%d a_codec=%d v_codec=%d", a_idx, v_idx, a_codec, v_codec);
    }

    if (cfg.start_ms > 0) {
        seek_format_ms(a_fmt, a_idx, cfg.start_ms);
        if (v_fmt && v_idx >= 0) seek_format_ms(v_fmt, v_idx, cfg.start_ms);
    }

    int a_eof = (a_idx < 0);
    int v_eof = (!v_fmt || v_idx < 0);
    if (a_eof) pq_set_eof(&g_pl.audio_q);
    if (cfg.has_video && v_eof) pq_set_eof(&g_pl.video_q);

    while (!is_quit()) {
        int do_seek = 0;
        int64_t seek_ms = 0;
        pthread_mutex_lock(&g_pl.mu);
        if (g_pl.seek_req) {
            do_seek = 1;
            seek_ms = g_pl.seek_target_ms;
            g_pl.seek_req = 0;
        }
        pthread_mutex_unlock(&g_pl.mu);

        if (do_seek) {
            pl_log("[T2.1] DEMUX_SEEK target_ms=%" PRId64, seek_ms);
            pq_flush(&g_pl.audio_q);
            seek_format_ms(a_fmt, a_idx, seek_ms);
            a_eof = (a_idx < 0);
            if (v_fmt && v_idx >= 0) {
                pq_flush(&g_pl.video_q);
                seek_format_ms(v_fmt, v_idx, seek_ms);
                v_eof = 0;
            }
        }

        if (a_eof && v_eof) {
            pthread_mutex_lock(&g_pl.mu);
            while (!g_pl.quit && !g_pl.seek_req) {
                pthread_cond_wait(&g_pl.net_cv, &g_pl.mu);
            }
            pthread_mutex_unlock(&g_pl.mu);
            continue;
        }

        if (!a_eof) {
            AVPacket *pkt = av_packet_alloc();
            if (!pkt) break;
            int rc = av_read_frame(a_fmt, pkt);
            if (rc < 0) {
                av_packet_free(&pkt);
                a_eof = 1;
                pq_set_eof(&g_pl.audio_q);
            } else if (pkt->stream_index == a_idx) {
                if (pq_push(&g_pl.audio_q, pkt) != 0) break;
            } else {
                av_packet_free(&pkt);
            }
        }

        if (!v_eof && !is_quit()) {
            AVPacket *pkt = av_packet_alloc();
            if (!pkt) break;
            int rc = av_read_frame(v_fmt, pkt);
            if (rc < 0) {
                av_packet_free(&pkt);
                v_eof = 1;
                pq_set_eof(&g_pl.video_q);
            } else if (pkt->stream_index == v_idx) {
                if (pq_push(&g_pl.video_q, pkt) != 0) break;
            } else {
                av_packet_free(&pkt);
            }
        }
    }

cleanup:
    pq_set_eof(&g_pl.audio_q);
    if (cfg.has_video) pq_set_eof(&g_pl.video_q);

    pthread_mutex_lock(&g_pl.mu);
    g_pl.audio_op = NULL;
    g_pl.video_op = NULL;
    pthread_mutex_unlock(&g_pl.mu);

    avio_http_close_format(&v_fmt_v, &v_avio, &v_op);
    avio_http_close_format(&a_fmt_v, &a_avio, &a_op);
    return NULL;
}

static void *audio_thread_fn(void *arg)
{
    (void)arg;
    AVPacket *pkt = NULL;
    while (pq_pop(&g_pl.audio_q, &pkt) == 0) {
        uint32_t c = __atomic_add_fetch(&g_pl.a_pkts, 1, __ATOMIC_RELAXED);
        if (c == 1) pl_log("[T2.1] FIRST_AUDIO_PKT size=%d", pkt->size);
        av_packet_free(&pkt);
    }
    return NULL;
}

static void *video_thread_fn(void *arg)
{
    (void)arg;
    AVPacket *pkt = NULL;
    while (pq_pop(&g_pl.video_q, &pkt) == 0) {
        uint32_t c = __atomic_add_fetch(&g_pl.v_pkts, 1, __ATOMIC_RELAXED);
        if (c == 1) pl_log("[T2.1] FIRST_VIDEO_PKT size=%d", pkt->size);
        av_packet_free(&pkt);
    }
    return NULL;
}

int pl_start(const PlayConfig *cfg)
{
    if (!cfg || !cfg->audio_url[0]) return -1;

    pthread_mutex_lock(&g_pl.mu);
    if (g_pl.running) {
        pthread_mutex_unlock(&g_pl.mu);
        return 0;
    }

    g_pl.cfg = *cfg;
    g_pl.quit = 0;
    g_pl.seek_req = 0;
    g_pl.seek_target_ms = 0;
    g_pl.audio_op = NULL;
    g_pl.video_op = NULL;
    __atomic_store_n(&g_pl.a_pkts, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_pl.v_pkts, 0, __ATOMIC_RELAXED);
    g_pl.net_started = 0;
    g_pl.audio_started = 0;
    g_pl.video_started = 0;
    pq_init(&g_pl.audio_q, AUDIO_Q_MAX_BYTES);
    pq_init(&g_pl.video_q, VIDEO_Q_MAX_BYTES);

    int tc = cfg->has_video ? 3 : 2;
    pl_log("[T2.1] PL_START video=%d qn=%d dur_ms=%" PRId64 " threads=%d",
           cfg->has_video ? 1 : 0, cfg->prefer_qn, cfg->dur_ms, tc);
    fprintf(stderr, "PL_START video=%d qn=%d dur_ms=%" PRId64 "\n",
            cfg->has_video ? 1 : 0, cfg->prefer_qn, cfg->dur_ms);

    if (pthread_create(&g_pl.net_th, NULL, net_thread_fn, NULL) != 0) {
        goto fail;
    }
    g_pl.net_started = 1;

    if (pthread_create(&g_pl.audio_th, NULL, audio_thread_fn, NULL) != 0) {
        goto fail;
    }
    g_pl.audio_started = 1;

    if (cfg->has_video) {
        if (pthread_create(&g_pl.video_th, NULL, video_thread_fn, NULL) != 0) {
            goto fail;
        }
        g_pl.video_started = 1;
    }

    g_pl.running = 1;
    g_pl.thread_count = cfg->has_video ? 3 : 2;
    pthread_mutex_unlock(&g_pl.mu);
    return 0;

fail:
    g_pl.quit = 1;
    pq_abort(&g_pl.audio_q);
    pq_abort(&g_pl.video_q);
    pthread_cond_broadcast(&g_pl.net_cv);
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

    pq_destroy(&g_pl.audio_q);
    pq_destroy(&g_pl.video_q);
    return -3;
}

int pl_stop(void)
{
    pthread_mutex_lock(&g_pl.mu);
    if (!g_pl.running && !g_pl.net_started && !g_pl.audio_started && !g_pl.video_started) {
        pthread_mutex_unlock(&g_pl.mu);
        return 0;
    }

    g_pl.quit = 1;
    if (g_pl.audio_op) avio_http_abort(g_pl.audio_op);
    if (g_pl.video_op) avio_http_abort(g_pl.video_op);
    pthread_cond_broadcast(&g_pl.net_cv);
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

    pq_destroy(&g_pl.audio_q);
    pq_destroy(&g_pl.video_q);
    pl_log("[T2.1] PL_STOP a_pkts=%u v_pkts=%u",
           __atomic_load_n(&g_pl.a_pkts, __ATOMIC_RELAXED),
           __atomic_load_n(&g_pl.v_pkts, __ATOMIC_RELAXED));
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
    pthread_cond_broadcast(&g_pl.net_cv);
    pthread_mutex_unlock(&g_pl.mu);
    return 0;
}

int pl_is_running(void)
{
    pthread_mutex_lock(&g_pl.mu);
    int r = g_pl.running;
    pthread_mutex_unlock(&g_pl.mu);
    return r;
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
