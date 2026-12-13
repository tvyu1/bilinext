#include "bili_sdk/cache_play.h"
#include "bili_sdk/api_player.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/api_endpoints.h"
#include "common/log_util.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOST_TEST
#include <curl/curl.h>
#include "player/demux.h"
#include <stdarg.h>
#include <strings.h>
#include <sys/stat.h>

#define CP_CHUNK_BYTES (512LL * 1024LL)
#define CP_DEFAULT_MAX_TRACK_BYTES (1024LL * 1024LL * 1024LL)

static int g_cp_abort = 0;

static void cp_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

void cp_abort_downloads(int on)
{
    __atomic_store_n(&g_cp_abort, on ? 1 : 0, __ATOMIC_RELEASE);
}

static int cp_xfer_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                      curl_off_t ultotal, curl_off_t ulnow)
{
    (void)clientp; (void)dltotal; (void)dlnow; (void)ultotal; (void)ulnow;
    return __atomic_load_n(&g_cp_abort, __ATOMIC_ACQUIRE) ? 1 : 0;
}

typedef struct {
    uint8_t *buf;
    size_t len;
    size_t cap;
} CpBuf;

static size_t cp_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    CpBuf *b = (CpBuf *)userdata;
    size_t n = size * nmemb;
    if (!b || !b->buf || n == 0) return 0;
    size_t avail = b->cap - b->len;
    size_t take = n <= avail ? n : avail;
    memcpy(b->buf + b->len, ptr, take);
    b->len += take;
    return take;
}

int cp_download_range(const char *url, const char *bvid, int64_t cid, int kind,
                      int64_t off, int64_t want, int64_t total_size)
{
    if (!url || !url[0] || !bvid || !bvid[0] || cid <= 0 || want <= 0 || off < 0) return -1;

    int64_t end = off + want - 1;
    if (total_size > 0 && end >= total_size) end = total_size - 1;
    if (end < off) return -1;

    CURL *curl = curl_easy_init();
    if (!curl) return -1;

    uint8_t *buf = (uint8_t *)malloc((size_t)(end - off + 1));
    if (!buf) {
        curl_easy_cleanup(curl);
        return -1;
    }
    CpBuf sink = { buf, 0, (size_t)(end - off + 1) };

    char range[64];
    snprintf(range, sizeof range, "%lld-%lld", (long long)off, (long long)end);

    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Referer: " BS_REFERER_DEFAULT);
    hdrs = curl_slist_append(hdrs, "User-Agent: " BS_USER_AGENT);

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 15000L);
    curl_easy_setopt(curl, CURLOPT_RANGE, range);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, cp_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);

    CURLcode rc = curl_easy_perform(curl);
    long http = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);

    if (rc != CURLE_OK || (http != 200 && http != 206) || sink.len == 0) {
        free(buf);
        return -1;
    }

    int wrc = cs_write_segment(bvid, cid, kind, off, buf, (int)sink.len);
    free(buf);
    return (wrc == 0) ? (int)sink.len : -1;
}

static void sanitize_json_field(const char *src, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\' || c < 0x20u) dst[j++] = ' ';
        else dst[j++] = (char)c;
    }
    dst[j] = '\0';
}

typedef struct {
    int64_t total_size;
    int     http_status;
} CpHdrInfo;

typedef struct {
    FILE       *fp;
    const char *path;
    CpHdrInfo  *hdr;
    int64_t     req_off;
    int64_t     written;
    int64_t     limit;
    int         checked_http;
    int         rewound_200;
    CpProgressCb cb;
    void       *cb_ud;
    const char *bvid;
    int64_t     cid;
    int64_t     prog_base;
    int64_t     prog_total;
    int64_t     last_cb_bytes;
    int64_t     last_cb_total;
} CpFileSink;

static size_t cp_file_hdr_cb(char *buffer, size_t size, size_t nitems, void *userdata);

static size_t cp_probe_discard_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    (void)ptr; (void)userdata;
    return size * nmemb;
}

/* 发起轻量 Range: 0-0 探测，从 Content-Range 获取精确轨大小（失败返回 0，不阻塞主链路） */
static int64_t cp_probe_track_size(const char *primary_url, const char *backup_url)
{
    const char *urls[2] = { primary_url, backup_url };
    CURL *curl = curl_easy_init();
    if (!curl) return 0;
    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Referer: " BS_REFERER_DEFAULT);
    hdrs = curl_slist_append(hdrs, "User-Agent: " BS_USER_AGENT);
    int64_t found = 0;

    for (int i = 0; i < 2; ++i) {
        if (!urls[i] || !urls[i][0] || __atomic_load_n(&g_cp_abort, __ATOMIC_ACQUIRE)) continue;
        CpHdrInfo hinfo = { 0, 0 };
        curl_easy_reset(curl);
        curl_easy_setopt(curl, CURLOPT_URL, urls[i]);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
        curl_easy_setopt(curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 4000L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
        curl_easy_setopt(curl, CURLOPT_RANGE, "0-0");
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, cp_probe_discard_cb);
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, cp_file_hdr_cb);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &hinfo);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, cp_xfer_cb);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        if (curl_easy_perform(curl) == CURLE_OK && hinfo.total_size > 0) {
            found = hinfo.total_size;
            break;
        }
    }
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    return found;
}

static size_t cp_file_hdr_cb(char *buffer, size_t size, size_t nitems, void *userdata)
{
    CpHdrInfo *hi = (CpHdrInfo *)userdata;
    size_t total = size * nitems;
    if (!hi || total == 0) return total;

    if (total >= 5 && strncmp(buffer, "HTTP/", 5) == 0) {
        const char *sp = strchr(buffer, ' ');
        int sc = (sp && sp < buffer + total) ? atoi(sp + 1) : 0;
        hi->http_status = sc;
        if (sc >= 300 && sc < 400) {
            hi->total_size = 0;
        }
        return total;
    }
    if (total >= 14 && strncasecmp(buffer, "Content-Range:", 14) == 0) {
        char line[128];
        size_t n = total < sizeof(line) - 1 ? total : sizeof(line) - 1;
        memcpy(line, buffer, n);
        line[n] = '\0';
        const char *slash = strchr(line, '/');
        if (slash && slash[1] && slash[1] != '*') {
            char *endp = NULL;
            long long parsed = strtoll(slash + 1, &endp, 10);
            if (endp != slash + 1 && parsed > 0) {
                hi->total_size = (int64_t)parsed;
            }
        }
    } else if (total >= 15 && strncasecmp(buffer, "Content-Length:", 15) == 0 && hi->http_status == 200) {
        char line[128];
        size_t n = total < sizeof(line) - 1 ? total : sizeof(line) - 1;
        memcpy(line, buffer, n);
        line[n] = '\0';
        char *endp = NULL;
        long long parsed = strtoll(line + 15, &endp, 10);
        if (endp != line + 15 && parsed > 0 && hi->total_size <= 0) {
            hi->total_size = (int64_t)parsed;
        }
    }
    return total;
}

static size_t cp_file_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    CpFileSink *s = (CpFileSink *)userdata;
    size_t n = size * nmemb;
    if (!s || !s->fp || n == 0) return 0;

    if (!s->checked_http) {
        s->checked_http = 1;
        int st = s->hdr ? s->hdr->http_status : 0;
        if (s->req_off > 0 && st == 200) {
            /* 服务器忽略 Range 返回 200：回退到偏移 0 覆盖写，防止 .m4s 拼接损坏 */
            fclose(s->fp);
            s->fp = fopen(s->path, "wb");
            if (!s->fp) return 0;
            s->written = 0;
            s->req_off = 0;
            s->rewound_200 = 1;
            cp_log("[CP] RANGE_200_REWIND path=%s", s->path);
        } else if (s->req_off > 0 && st != 206) {
            return 0;
        }
    }

    if (s->limit > 0 && s->written >= s->limit) return 0;
    size_t want = n;
    if (s->limit > 0 && s->written + (int64_t)want > s->limit) {
        want = (size_t)(s->limit - s->written);
    }
    size_t w = fwrite(ptr, 1, want, s->fp);
    s->written += (int64_t)w;
    if (s->cb && w > 0) {
        int64_t est = s->prog_total;
        if (s->hdr && s->hdr->total_size > 0 && s->hdr->total_size + s->prog_base > est) {
            est = s->prog_base + s->hdr->total_size;
        }
        /* 节流回调（每 64 KB 或总大小首次更新时通知），避免单核高频持锁刷脏 */
        if (s->last_cb_bytes < 0 || s->written - s->last_cb_bytes >= 65536 || est != s->last_cb_total) {
            s->last_cb_bytes = s->written;
            s->last_cb_total = est;
            s->cb(s->bvid, s->cid, s->prog_base + s->written, est, s->cb_ud);
        }
    }
    return w;
}

static int64_t cp_download_track_file(const char *primary_url, const char *backup_url,
                                      const char *bvid, int64_t cid, int kind,
                                      int64_t max_bytes, int64_t total_size,
                                      int64_t *out_known_total,
                                      CpProgressCb cb, void *ud,
                                      int64_t prog_base, int64_t prog_total)
{
    if (out_known_total) *out_known_total = total_size > 0 ? total_size : 0;
    if (!primary_url || !primary_url[0] || !bvid || !bvid[0] || cid <= 0 || max_bytes <= 0) return -1;
    uint8_t dummy = 0;
    if (cs_write_segment(bvid, cid, kind, 0, &dummy, 0) != 0) return -1;
    char path[640];
    if (cs_segment_path(bvid, cid, kind, path, sizeof path) != 0) return -1;

    int64_t existing = cs_partial_file_size(bvid, cid, kind);
    int64_t cap_bytes = max_bytes;
    if (total_size > 0 && total_size < cap_bytes) cap_bytes = total_size;
    int64_t known_total = total_size > 0 ? total_size : 0;

    if (existing > cap_bytes || (known_total > 0 && existing > known_total)) {
        existing = 0;
    }
    if (known_total > 0 && existing >= known_total) {
        if (out_known_total) *out_known_total = known_total;
        cp_log("[CP] TRACK_ALREADY_DONE kind=%d bytes=%" PRId64, kind, existing);
        return existing;
    }

    FILE *f = (existing > 0) ? fopen(path, "r+b") : fopen(path, "wb");
    if (!f && existing > 0) {
        existing = 0;
        f = fopen(path, "wb");
    }
    if (!f) {
        cp_log("[CP] FAIL fopen kind=%d path=%s", kind, path);
        return -1;
    }

    CURL *curl = curl_easy_init();
    if (!curl) {
        fclose(f);
        return -1;
    }

    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Referer: " BS_REFERER_DEFAULT);
    hdrs = curl_slist_append(hdrs, "User-Agent: " BS_USER_AGENT);

    int64_t off = existing;
    int use_backup = 0;
    int failed = 0;
    int expired_403 = 0;

    if (off > 0) {
        cp_log("[CP] RESUME kind=%d off=%" PRId64 " total=%" PRId64, kind, off, known_total);
    }

    while (off < cap_bytes) {
        if (known_total > 0 && off >= known_total) break;
        if (__atomic_load_n(&g_cp_abort, __ATOMIC_ACQUIRE)) {
            failed = 1;
            break;
        }

        int64_t chunk_want = CP_CHUNK_BYTES;
        if (off + chunk_want > cap_bytes) chunk_want = cap_bytes - off;
        if (known_total > 0 && off + chunk_want > known_total) chunk_want = known_total - off;
        if (chunk_want <= 0) break;

        int chunk_ok = 0;
        int eof_done = 0;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (__atomic_load_n(&g_cp_abort, __ATOMIC_ACQUIRE)) break;
            const char *target = (use_backup && backup_url && backup_url[0]) ? backup_url : primary_url;
            if (!target || !target[0]) break;

            int64_t end = off + chunk_want - 1;
            char range[64];
            snprintf(range, sizeof range, "%" PRId64 "-%" PRId64, off, end);

            fseek(f, (long)off, SEEK_SET);
            CpHdrInfo hinfo = { known_total, 0 };
            CpFileSink sink = {
                f, path, &hinfo, off, off, cap_bytes, 0, 0,
                cb, ud, bvid, cid, prog_base, prog_total, off, prog_total
            };

            curl_easy_reset(curl);
            curl_easy_setopt(curl, CURLOPT_URL, target);
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
            curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
            curl_easy_setopt(curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
            curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
            curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
            curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 8000L);
            curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
            curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 8L);
            curl_easy_setopt(curl, CURLOPT_RANGE, range);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, cp_file_write_cb);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
            curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, cp_file_hdr_cb);
            curl_easy_setopt(curl, CURLOPT_HEADERDATA, &hinfo);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, cp_xfer_cb);
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

            CURLcode rc = curl_easy_perform(curl);
            f = sink.fp;
            long http = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
            if (hinfo.total_size > 0) {
                known_total = hinfo.total_size;
                if (known_total < cap_bytes) cap_bytes = known_total;
            }
            if (http == 403 || http == 410) {
                expired_403 = 1;
                cp_log("[CP] CDN_EXPIRED kind=%d off=%" PRId64 " http=%ld", kind, off, http);
                break;
            }
            if (http == 416 && off > 0) {
                if (known_total > 0 && off < known_total) {
                    /* 异常 416：重开归零 */
                    fclose(f);
                    f = fopen(path, "wb");
                    off = 0;
                    if (!f) break;
                    continue;
                }
                eof_done = 1;
                chunk_ok = 1;
                break;
            }

            int64_t base_before = sink.rewound_200 ? 0 : off;
            int64_t got = sink.written - base_before;
            if (rc == CURLE_OK && (http == 200 || http == 206) && got > 0) {
                off = sink.written;
                if (cb) {
                    int64_t est = prog_total;
                    if (known_total > 0 && prog_base + known_total > est) est = prog_base + known_total;
                    cb(bvid, cid, prog_base + off, est, ud);
                }
                if (http == 200 || (got < chunk_want && known_total <= 0) ||
                    (known_total > 0 && off >= known_total)) {
                    eof_done = 1;
                }
                chunk_ok = 1;
                break;
            }
            cp_log("[CP] CHUNK_ERR kind=%d off=%" PRId64 " att=%d rc=%d http=%ld got=%" PRId64,
                   kind, off, attempt, (int)rc, http, got);
            if (backup_url && backup_url[0]) use_backup = !use_backup;
        }

        if (expired_403) {
            failed = 1;
            break;
        }

        if (!chunk_ok && off == 0 && !__atomic_load_n(&g_cp_abort, __ATOMIC_ACQUIRE)) {
            fseek(f, 0L, SEEK_SET);
            CpHdrInfo hinfo = { known_total, 0 };
            CpFileSink sink = {
                f, path, &hinfo, 0, 0, cap_bytes, 0, 0,
                cb, ud, bvid, cid, prog_base, prog_total, -1, prog_total
            };
            curl_easy_reset(curl);
            curl_easy_setopt(curl, CURLOPT_URL, primary_url);
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
            curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
            curl_easy_setopt(curl, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
            curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
            curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
            curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 8000L);
            curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
            curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 8L);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, cp_file_write_cb);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
            curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, cp_file_hdr_cb);
            curl_easy_setopt(curl, CURLOPT_HEADERDATA, &hinfo);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, cp_xfer_cb);
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
            CURLcode rc = curl_easy_perform(curl);
            f = sink.fp;
            long http = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
            if (hinfo.total_size > 0) known_total = hinfo.total_size;
            if ((rc == CURLE_OK || sink.written == cap_bytes) && (http == 200 || http == 206) && sink.written > 0) {
                off = sink.written;
                chunk_ok = 1;
                eof_done = 1;
            } else {
                cp_log("[CP] GET_FALLBACK_ERR kind=%d rc=%d http=%ld got=%" PRId64,
                       kind, (int)rc, http, sink.written);
            }
        }

        if (!chunk_ok) {
            failed = 1;
            break;
        }
        if (eof_done) break;
    }

    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    if (f) fclose(f);

    if (out_known_total) *out_known_total = known_total;
    if (expired_403) return -403;
    if (failed || __atomic_load_n(&g_cp_abort, __ATOMIC_ACQUIRE) || off <= 0) {
        return -1;
    }
    if (known_total > 0 && off < known_total) {
        cp_log("[CP] INCOMPLETE kind=%d off=%" PRId64 " total=%" PRId64 " cap=%" PRId64,
               kind, off, known_total, cap_bytes);
        return -1;
    }
    return off;
}

int cp_cache_stream_ex(const char *bvid, int64_t cid, const char *title, const char *up,
                       const PlayConfig *online_cfg, int64_t max_bytes_per_track,
                       CpProgressCb cb, void *ud)
{
    if (!bvid || !bvid[0] || cid <= 0 || !online_cfg || !online_cfg->audio_url[0]) return -1;
    int64_t want = max_bytes_per_track > 0 ? max_bytes_per_track : CP_DEFAULT_MAX_TRACK_BYTES;
    int64_t a_total = online_cfg->audio_size;
    int64_t v_total = (online_cfg->has_video && online_cfg->video_url[0]) ? online_cfg->video_size : 0;
    /* 下载前对缺精确大小的轨道做轻量 Range: 0-0 探测，使进度条从首秒即显示精确百分比、不跳回 */
    if (a_total <= 0) {
        a_total = cp_probe_track_size(online_cfg->audio_url, online_cfg->audio_backup);
    }
    if (online_cfg->has_video && online_cfg->video_url[0] && v_total <= 0) {
        v_total = cp_probe_track_size(online_cfg->video_url, online_cfg->video_backup);
    }
    int64_t est_total = a_total + v_total;
    int64_t init_done = cs_partial_file_size(bvid, cid, 0) + cs_partial_file_size(bvid, cid, 1);

    cs_save_task_meta(bvid, cid, title, up, CS_ST_DOWNLOADING,
                      init_done, est_total, online_cfg->dur_ms);
    if (cb) cb(bvid, cid, init_done, est_total, ud);

    int64_t a_len = cp_download_track_file(online_cfg->audio_url, online_cfg->audio_backup,
                                           bvid, cid, 0, want, a_total,
                                           &a_total, cb, ud, 0, est_total);
    if (a_len <= 0) {
        int64_t part = cs_partial_file_size(bvid, cid, 0);
        cs_save_task_meta(bvid, cid, title, up, part > 0 ? CS_ST_PARTIAL : CS_ST_FAILED,
                          part, est_total, online_cfg->dur_ms);
        cp_log("[CP] FAIL audio bvid=%s cid=%lld rc=%" PRId64 " partial=%" PRId64,
               bvid, (long long)cid, a_len, part);
        return (a_len == -403) ? -403 : -1;
    }

    char ap[640], amd5[33];
    int64_t asz = 0;
    if (cs_segment_path(bvid, cid, 0, ap, sizeof ap) != 0 ||
        cs_compute_md5_file(ap, amd5, &asz) != 0) {
        cp_log("[CP] FAIL audio_md5 bvid=%s cid=%lld", bvid, (long long)cid);
        cs_save_task_meta(bvid, cid, title, up, CS_ST_FAILED, 0, est_total, online_cfg->dur_ms);
        return -1;
    }

    char vp[640] = { 0 }, vmd5[33] = { 0 };
    int64_t vsz = 0;
    int has_vid = 0;
    if (online_cfg->has_video && online_cfg->video_url[0]) {
        if (asz > 0 && v_total > 0) est_total = asz + v_total;
        cs_save_task_meta(bvid, cid, title, up, CS_ST_DOWNLOADING,
                          asz + cs_partial_file_size(bvid, cid, 1),
                          est_total, online_cfg->dur_ms);
        int64_t v_len = cp_download_track_file(online_cfg->video_url, online_cfg->video_backup,
                                               bvid, cid, 1, want, v_total,
                                               &v_total, cb, ud, asz, est_total);
        if (v_len == -403) {
            int64_t part = asz + cs_partial_file_size(bvid, cid, 1);
            cs_save_task_meta(bvid, cid, title, up, CS_ST_PARTIAL,
                              part, a_total + v_total, online_cfg->dur_ms);
            return -403;
        }
        if (v_len > 0 && cs_segment_path(bvid, cid, 1, vp, sizeof vp) == 0 &&
            cs_compute_md5_file(vp, vmd5, &vsz) == 0) {
            has_vid = 1;
        } else {
            int64_t part = asz + cs_partial_file_size(bvid, cid, 1);
            cs_save_task_meta(bvid, cid, title, up, CS_ST_PARTIAL,
                              part, a_total + v_total, online_cfg->dur_ms);
            cp_log("[CP] FAIL video bvid=%s cid=%lld v_len=%" PRId64 " partial=%" PRId64,
                   bvid, (long long)cid, v_len, part);
            return -1;
        }
    }

    char stitle[192], sup[64];
    sanitize_json_field((title && title[0]) ? title : bvid, stitle, sizeof stitle);
    sanitize_json_field((up && up[0]) ? up : "UP主", sup, sizeof sup);

    char *manifest = (char *)malloc(4096);
    if (!manifest) return -1;
    if (has_vid) {
        snprintf(manifest, 4096,
                 "{\"bvid\":\"%s\",\"cid\":%" PRId64 ",\"dur_ms\":%" PRId64 ","
                 "\"total_bytes\":%" PRId64 ",\"title\":\"%s\",\"up\":\"%s\","
                 "\"audio\":{\"path\":\"%s\",\"size\":%" PRId64 ",\"md5\":\"%s\"},"
                 "\"video\":{\"path\":\"%s\",\"size\":%" PRId64 ",\"md5\":\"%s\"},"
                 "\"danmaku\":null}",
                 bvid, cid, online_cfg->dur_ms, asz + vsz, stitle, sup,
                 ap, asz, amd5, vp, vsz, vmd5);
    } else {
        snprintf(manifest, 4096,
                 "{\"bvid\":\"%s\",\"cid\":%" PRId64 ",\"dur_ms\":%" PRId64 ","
                 "\"total_bytes\":%" PRId64 ",\"title\":\"%s\",\"up\":\"%s\","
                 "\"audio\":{\"path\":\"%s\",\"size\":%" PRId64 ",\"md5\":\"%s\"},"
                 "\"video\":null,\"danmaku\":null}",
                 bvid, cid, online_cfg->dur_ms, asz, stitle, sup, ap, asz, amd5);
    }
    int mw = cs_manifest_write(bvid, cid, manifest);
    free(manifest);
    if (mw != 0 || cs_task_upsert(bvid, cid, CS_ST_DONE, asz + vsz) != 0 || cs_verify(bvid, cid) != 0) {
        cp_log("[CP] FAIL verify_or_db bvid=%s cid=%lld mw=%d", bvid, (long long)cid, mw);
        cs_delete_task(bvid, cid);
        return -1;
    }
    cs_lru_evict(cs_get_quota_bytes());
    cp_log("[CP] OK bvid=%s cid=%lld audio=%lld video=%lld",
           bvid, (long long)cid, (long long)asz, (long long)vsz);
    return 0;
}

int cp_cache_stream_meta(const char *bvid, int64_t cid, const char *title, const char *up,
                         const PlayConfig *online_cfg, int64_t max_bytes_per_track)
{
    return cp_cache_stream_ex(bvid, cid, title, up, online_cfg, max_bytes_per_track, NULL, NULL);
}

int cp_cache_stream(const char *bvid, int64_t cid, const PlayConfig *online_cfg, int64_t max_bytes_per_track)
{
    return cp_cache_stream_ex(bvid, cid, NULL, NULL, online_cfg, max_bytes_per_track, NULL, NULL);
}

int cp_play_offline(const char *bvid, int64_t cid, int64_t start_ms)
{
    PlayConfig cfg;
    /* 下载落盘时已执行完整 MD5 校验，起播阶段采用毫秒级清单+文件大小校验，避免低速闪存卡顿数秒 */
    if (cs_verify_fast(bvid, cid) != 0) return -1;
    if (cs_build_play_config(bvid, cid, start_ms, &cfg) != 0) return -2;
    if (pl_start(&cfg) != 0) return -3;
    bs_play_set_last_config(bvid, cid, &cfg);
    return 0;
}

#else

int cp_download_range(const char *url, const char *bvid, int64_t cid, int kind,
                      int64_t off, int64_t want, int64_t total_size)
{
    (void)url; (void)bvid; (void)cid; (void)kind; (void)off; (void)want; (void)total_size;
    return -1;
}

int cp_cache_stream_ex(const char *bvid, int64_t cid, const char *title, const char *up,
                       const PlayConfig *online_cfg, int64_t max_bytes_per_track,
                       CpProgressCb cb, void *ud)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)online_cfg; (void)max_bytes_per_track;
    (void)cb; (void)ud;
    return -1;
}

int cp_cache_stream_meta(const char *bvid, int64_t cid, const char *title, const char *up,
                         const PlayConfig *online_cfg, int64_t max_bytes_per_track)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)online_cfg; (void)max_bytes_per_track;
    return -1;
}

int cp_cache_stream(const char *bvid, int64_t cid, const PlayConfig *online_cfg, int64_t max_bytes_per_track)
{
    (void)bvid; (void)cid; (void)online_cfg; (void)max_bytes_per_track;
    return -1;
}

void cp_abort_downloads(int on)
{
    (void)on;
}

int cp_play_offline(const char *bvid, int64_t cid, int64_t start_ms)
{
    (void)bvid; (void)cid; (void)start_ms;
    return -1;
}

#endif
