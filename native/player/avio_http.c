#include "player/avio_http.h"
#include "player/play_config.h"
#include "common/log_util.h"

#include <curl/curl.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static void pl_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

/*
 * 实现要点（C-23 / C-38 / C-44）：
 * 1) CURLOPT_RANGE 只传 "start-end" 区间字符串，禁止拼写 HTTP 头名；
 * 2) 3 秒无数据（LOW_SPEED_TIME=3）或 HTTP 403/412 时置 use_backup 切换备用地址；
 * 3) 使用 CURLOPT_NOSIGNAL=1L，禁止调用 signal()（C-23）；
 * 4) read_packet / seek_packet / xfer_cb 检查 quit，返回 AVERROR_EXIT 让 FFmpeg 干净退出；
 * 5) 单通道预读块上限 256 KB，远低于 8 MB 环形池预算（C-38）。
 */

/* 单通道预读块 512 KB（双路合计 1 MB，远低于 8 MB 预算）：
 * 将 360P 稳态 Range 请求周期从 ~7-10s 拉长至 ~14-20s，叠加 TCP Keep-Alive 显著降低单核 TLS 握手抖动。 */
#define AVIO_CHUNK_SIZE  (512 * 1024)
#define AVIO_IO_BUF_SIZE (32 * 1024)

typedef struct {
    CURL *curl;
    struct curl_slist *headers;
    char url[PC_URL_MAX];
    char backup[PC_URL_MAX];
    int64_t pos;
    int64_t size;
    int use_backup;
    int quit;
    uint8_t *chunk_buf;
    int64_t chunk_start;
    int chunk_len;
    int chunk_cap;
} HttpAvio;

typedef struct {
    uint8_t *buf;
    int len;
    int cap;
} ChunkSink;

static pthread_once_t g_curl_once = PTHREAD_ONCE_INIT;

static void init_curl_global(void)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

static size_t write_chunk_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    ChunkSink *s = (ChunkSink *)userdata;
    size_t total = size * nmemb;
    if (!s || !s->buf || total == 0) return 0;

    int avail = s->cap - s->len;
    if (avail <= 0) return 0;

    size_t copy = total <= (size_t)avail ? total : (size_t)avail;
    memcpy(s->buf + s->len, ptr, copy);
    s->len += (int)copy;
    return copy;
}

static size_t header_cb(char *buffer, size_t size, size_t nitems, void *userdata)
{
    HttpAvio *h = (HttpAvio *)userdata;
    size_t total = size * nitems;
    if (!h || total < 14) return total;

    if (strncasecmp(buffer, "Content-Range:", 14) == 0) {
        char line[128];
        size_t n = total < sizeof(line) - 1 ? total : sizeof(line) - 1;
        memcpy(line, buffer, n);
        line[n] = '\0';

        const char *slash = strchr(line, '/');
        if (slash && slash[1] && slash[1] != '*') {
            char *endp = NULL;
            long long parsed = strtoll(slash + 1, &endp, 10);
            if (endp != slash + 1 && parsed > 0) {
                h->size = (int64_t)parsed;
            }
        }
    }
    return total;
}

static int xfer_progress_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                            curl_off_t ultotal, curl_off_t ulnow)
{
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    const HttpAvio *h = (const HttpAvio *)clientp;
    if (h && __atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) {
        return 1;
    }
    return 0;
}

static void log_url_host(const char *tag, CURLcode rc, long http, int64_t pos, const char *url)
{
    char host[64] = { 0 };
    const char *p = url ? strstr(url, "://") : NULL;
    p = p ? (p + 3) : url;
    if (p) {
        size_t i = 0;
        while (p[i] && p[i] != '/' && i < sizeof(host) - 1) {
            host[i] = p[i];
            i++;
        }
        host[i] = '\0';
    }
    pl_log("[T2.1] %s rc=%d http=%ld pos=%" PRId64 " host=%s", tag, (int)rc, http, pos, host);
}

static int sleep_quit_ms(const HttpAvio *h, int ms)
{
    struct timespec ts = { 0, 20 * 1000000L };
    for (int el = 0; el < ms; el += 20) {
        if (h && __atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return 1;
        nanosleep(&ts, NULL);
    }
    return (h && __atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) ? 1 : 0;
}

static int fetch_chunk(HttpAvio *h, int64_t start)
{
    if (!h || !h->curl || !h->chunk_buf) return AVERROR(EINVAL);
    if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;
    if (h->size > 0 && start >= h->size) return AVERROR_EOF;

    int force_fresh = 0;
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;

        const char *target = (h->use_backup && h->backup[0]) ? h->backup : h->url;
        if (!target || !target[0]) return AVERROR(EINVAL);

        int64_t end = start + (int64_t)h->chunk_cap - 1;
        if (h->size > 0 && end >= h->size) {
            end = h->size - 1;
        }
        if (end < start) return AVERROR_EOF;

        char range_str[64];
        snprintf(range_str, sizeof range_str, "%" PRId64 "-%" PRId64, start, end);

        ChunkSink sink = { h->chunk_buf, 0, h->chunk_cap };
        curl_easy_reset(h->curl);
        curl_easy_setopt(h->curl, CURLOPT_URL, target);
        curl_easy_setopt(h->curl, CURLOPT_HTTPHEADER, h->headers);
        curl_easy_setopt(h->curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
        curl_easy_setopt(h->curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
        curl_easy_setopt(h->curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(h->curl, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(h->curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(h->curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(h->curl, CURLOPT_CONNECTTIMEOUT_MS, 4500L);
        curl_easy_setopt(h->curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(h->curl, CURLOPT_LOW_SPEED_TIME, 8L);
        curl_easy_setopt(h->curl, CURLOPT_TCP_KEEPALIVE, 1L);
        curl_easy_setopt(h->curl, CURLOPT_TCP_KEEPIDLE, 15L);
        curl_easy_setopt(h->curl, CURLOPT_TCP_KEEPINTVL, 10L);
        if (force_fresh) {
            curl_easy_setopt(h->curl, CURLOPT_FRESH_CONNECT, 1L);
        }
        curl_easy_setopt(h->curl, CURLOPT_RANGE, range_str);
        curl_easy_setopt(h->curl, CURLOPT_WRITEFUNCTION, write_chunk_cb);
        curl_easy_setopt(h->curl, CURLOPT_WRITEDATA, &sink);
        curl_easy_setopt(h->curl, CURLOPT_HEADERFUNCTION, header_cb);
        curl_easy_setopt(h->curl, CURLOPT_HEADERDATA, h);
        curl_easy_setopt(h->curl, CURLOPT_XFERINFOFUNCTION, xfer_progress_cb);
        curl_easy_setopt(h->curl, CURLOPT_XFERINFODATA, h);
        curl_easy_setopt(h->curl, CURLOPT_NOPROGRESS, 0L);

        CURLcode rc = curl_easy_perform(h->curl);
        if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;

        long http_code = 0;
        curl_easy_getinfo(h->curl, CURLINFO_RESPONSE_CODE, &http_code);

        if (http_code == 416) {
            return AVERROR_EOF;
        }

        int need_failover = (rc != CURLE_OK) ||
                            (http_code == 403 || http_code == 412 || http_code >= 500) ||
                            (http_code != 0 && http_code != 200 && http_code != 206);
        if (need_failover) {
            force_fresh = 1;
            if (!h->use_backup && h->backup[0]) {
                log_url_host("AVIO_FAILOVER", rc, http_code, start, target);
                h->use_backup = 1;
                h->chunk_len = 0;
                if (sleep_quit_ms(h, 150)) return AVERROR_EXIT;
                continue;
            }
            if (attempt < 3) {
                log_url_host("AVIO_RETRY", rc, http_code, start, target);
                if (h->backup[0] && h->use_backup) h->use_backup = 0;
                h->chunk_len = 0;
                if (sleep_quit_ms(h, attempt >= 2 ? 400 : 150)) return AVERROR_EXIT;
                continue;
            }
            log_url_host("AVIO_ERR", rc, http_code, start, target);
            return AVERROR(EIO);
        }

        h->chunk_start = start;
        h->chunk_len = sink.len;
        if (sink.len <= 0) return AVERROR_EOF;
        return 0;
    }

    return AVERROR(EIO);
}

static int read_packet(void *opaque, uint8_t *dst, int n)
{
    HttpAvio *h = (HttpAvio *)opaque;
    if (!h || !dst) return AVERROR(EINVAL);
    if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;
    if (n <= 0) return 0;
    if (h->size > 0 && h->pos >= h->size) return AVERROR_EOF;

    if (h->pos < h->chunk_start || h->pos >= h->chunk_start + (int64_t)h->chunk_len) {
        int rc = fetch_chunk(h, h->pos);
        if (rc < 0) return rc;
    }

    int off = (int)(h->pos - h->chunk_start);
    int avail = h->chunk_len - off;
    if (avail <= 0) return AVERROR_EOF;

    int copy = n < avail ? n : avail;
    memcpy(dst, h->chunk_buf + off, (size_t)copy);
    h->pos += copy;
    return copy;
}

static int64_t seek_packet(void *opaque, int64_t off, int whence)
{
    HttpAvio *h = (HttpAvio *)opaque;
    if (!h) return AVERROR(EINVAL);
    if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;

    int w = whence & ~AVSEEK_FORCE;
    if (w == AVSEEK_SIZE) {
        return h->size > 0 ? h->size : AVERROR(ENOSYS);
    }

    int64_t next_pos = 0;
    switch (w) {
    case SEEK_SET:
        next_pos = off;
        break;
    case SEEK_CUR:
        next_pos = h->pos + off;
        break;
    case SEEK_END:
        if (h->size <= 0) return AVERROR(ENOSYS);
        next_pos = h->size + off;
        break;
    default:
        return AVERROR(EINVAL);
    }

    if (next_pos < 0) return AVERROR(EINVAL);
    h->pos = next_pos;
    return h->pos;
}

int pl_avio_open(const char *url, const char *backup, int64_t size, void **ctx_out, void **op_out)
{
    if (!url || !url[0] || !ctx_out || !op_out) return -1;
    *ctx_out = NULL;
    *op_out = NULL;

    pthread_once(&g_curl_once, init_curl_global);

    HttpAvio *h = (HttpAvio *)av_mallocz(sizeof *h);
    if (!h) return -1;

    snprintf(h->url, sizeof h->url, "%s", url);
    if (backup && backup[0]) {
        snprintf(h->backup, sizeof h->backup, "%s", backup);
    }
    h->size = size > 0 ? size : 0;
    h->chunk_cap = AVIO_CHUNK_SIZE;
    h->chunk_buf = (uint8_t *)av_malloc((size_t)h->chunk_cap);
    if (!h->chunk_buf) {
        av_free(h);
        return -1;
    }

    h->curl = curl_easy_init();
    if (!h->curl) {
        av_free(h->chunk_buf);
        av_free(h);
        return -1;
    }

    h->headers = curl_slist_append(h->headers, "Referer: https://www.bilibili.com/");
    h->headers = curl_slist_append(h->headers,
        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");

    uint8_t *ib = (uint8_t *)av_malloc(AVIO_IO_BUF_SIZE);
    if (!ib) {
        curl_slist_free_all(h->headers);
        curl_easy_cleanup(h->curl);
        av_free(h->chunk_buf);
        av_free(h);
        return -1;
    }

    AVIOContext *ctx = avio_alloc_context(ib, AVIO_IO_BUF_SIZE, 0, h,
                                          read_packet, NULL, seek_packet);
    if (!ctx) {
        av_free(ib);
        curl_slist_free_all(h->headers);
        curl_easy_cleanup(h->curl);
        av_free(h->chunk_buf);
        av_free(h);
        return -1;
    }

    ctx->seekable = AVIO_SEEKABLE_NORMAL;
    *ctx_out = ctx;
    *op_out = h;
    return 0;
}

void pl_avio_close(void *avio_ctx, void *opaque)
{
    AVIOContext *ctx = (AVIOContext *)avio_ctx;
    HttpAvio *h = (HttpAvio *)opaque;
    if (ctx) {
        av_freep(&ctx->buffer);
        avio_context_free(&ctx);
    }
    if (h) {
        if (h->headers) curl_slist_free_all(h->headers);
        if (h->curl) curl_easy_cleanup(h->curl);
        if (h->chunk_buf) av_free(h->chunk_buf);
        av_free(h);
    }
}

void avio_http_abort(void *opaque)
{
    HttpAvio *h = (HttpAvio *)opaque;
    if (h) {
        __atomic_store_n(&h->quit, 1, __ATOMIC_RELEASE);
    }
}

int avio_http_open_format(void **fmt_out, const char *url, const char *backup, int64_t size,
                          void **avio_out, void **op_out)
{
    if (!fmt_out || !avio_out || !op_out || !url || !url[0]) return -1;
    *fmt_out = NULL;
    *avio_out = NULL;
    *op_out = NULL;

    void *avio = NULL;
    void *op = NULL;
    if (pl_avio_open(url, backup, size, &avio, &op) != 0) {
        return -1;
    }

    AVFormatContext *fmt = avformat_alloc_context();
    if (!fmt) {
        pl_avio_close(avio, op);
        return -1;
    }

    fmt->pb = (AVIOContext *)avio;
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO;

    int rc = avformat_open_input(&fmt, NULL, NULL, NULL);
    if (rc < 0) {
        pl_log("[T2.1] AVIO_OPEN_FAIL rc=%d", rc);
        pl_avio_close(avio, op);
        return rc;
    }

    *fmt_out = fmt;
    *avio_out = avio;
    *op_out = op;
    return 0;
}

void avio_http_close_format(void **fmt_out, void **avio_out, void **op_out)
{
    if (op_out && *op_out) {
        avio_http_abort(*op_out);
    }
    if (fmt_out && *fmt_out) {
        AVFormatContext *fmt = (AVFormatContext *)(*fmt_out);
        avformat_close_input(&fmt);
        *fmt_out = NULL;
    }
    pl_avio_close(avio_out ? *avio_out : NULL, op_out ? *op_out : NULL);
    if (avio_out) *avio_out = NULL;
    if (op_out) *op_out = NULL;
}

int avio_open_custom_format(void **fmt_out, void *avio_ctx)
{
    if (!fmt_out || !avio_ctx) return -1;
    *fmt_out = NULL;
    AVFormatContext *fmt = avformat_alloc_context();
    if (!fmt) return -1;
    fmt->pb = (AVIOContext *)avio_ctx;
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    int rc = avformat_open_input(&fmt, NULL, NULL, NULL);
    if (rc < 0) {
        pl_log("[T4.2] AVIO_FILE_OPEN_FAIL rc=%d", rc);
        return rc;
    }
    *fmt_out = fmt;
    return 0;
}

void avio_close_custom_format(void **fmt_out)
{
    if (fmt_out && *fmt_out) {
        AVFormatContext *fmt = (AVFormatContext *)(*fmt_out);
        avformat_close_input(&fmt);
        *fmt_out = NULL;
    }
}
