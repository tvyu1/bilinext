#include "bili_sdk/cache_play.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/api_endpoints.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOST_TEST
#include <curl/curl.h>
#include "player/demux.h"

#define CP_DEFAULT_LIMIT_BYTES (500LL * 1024LL * 1024LL)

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
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_2_0);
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

int cp_cache_stream(const char *bvid, int64_t cid, const PlayConfig *online_cfg, int64_t max_bytes_per_track)
{
    if (!bvid || !bvid[0] || cid <= 0 || !online_cfg || !online_cfg->audio_url[0]) return -1;
    int64_t want = max_bytes_per_track > 0 ? max_bytes_per_track : (512LL * 1024LL);

    int a_len = cp_download_range(online_cfg->audio_url, bvid, cid, 0, 0, want, online_cfg->audio_size);
    if (a_len <= 0 && online_cfg->audio_backup[0]) {
        a_len = cp_download_range(online_cfg->audio_backup, bvid, cid, 0, 0, want, online_cfg->audio_size);
    }
    if (a_len <= 0) return -1;

    char ap[640], amd5[33];
    int64_t asz = 0;
    if (cs_segment_path(bvid, cid, 0, ap, sizeof ap) != 0) return -1;
    if (cs_compute_md5_file(ap, amd5, &asz) != 0) return -1;

    char vp[640] = { 0 }, vmd5[33] = { 0 };
    int64_t vsz = 0;
    int has_vid = 0;
    if (online_cfg->has_video && online_cfg->video_url[0]) {
        int v_len = cp_download_range(online_cfg->video_url, bvid, cid, 1, 0, want, online_cfg->video_size);
        if (v_len <= 0 && online_cfg->video_backup[0]) {
            v_len = cp_download_range(online_cfg->video_backup, bvid, cid, 1, 0, want, online_cfg->video_size);
        }
        if (v_len > 0 && cs_segment_path(bvid, cid, 1, vp, sizeof vp) == 0 &&
            cs_compute_md5_file(vp, vmd5, &vsz) == 0) {
            has_vid = 1;
        }
    }

    char *manifest = (char *)malloc(4096);
    if (!manifest) return -1;
    if (has_vid) {
        snprintf(manifest, 4096,
                 "{\"bvid\":\"%s\",\"cid\":%" PRId64 ",\"dur_ms\":%" PRId64 ","
                 "\"audio\":{\"path\":\"%s\",\"size\":%" PRId64 ",\"md5\":\"%s\"},"
                 "\"video\":{\"path\":\"%s\",\"size\":%" PRId64 ",\"md5\":\"%s\"},"
                 "\"danmaku\":null}",
                 bvid, cid, online_cfg->dur_ms, ap, asz, amd5, vp, vsz, vmd5);
    } else {
        snprintf(manifest, 4096,
                 "{\"bvid\":\"%s\",\"cid\":%" PRId64 ",\"dur_ms\":%" PRId64 ","
                 "\"audio\":{\"path\":\"%s\",\"size\":%" PRId64 ",\"md5\":\"%s\"},"
                 "\"video\":null,\"danmaku\":null}",
                 bvid, cid, online_cfg->dur_ms, ap, asz, amd5);
    }
    int mw = cs_manifest_write(bvid, cid, manifest);
    free(manifest);
    if (mw != 0) return -1;

    if (cs_task_upsert(bvid, cid, 1, asz + vsz) != 0) return -1;
    if (cs_verify(bvid, cid) != 0) return -1;
    cs_lru_evict(CP_DEFAULT_LIMIT_BYTES);
    return 0;
}

int cp_play_offline(const char *bvid, int64_t cid, int64_t start_ms)
{
    PlayConfig cfg;
    if (cs_verify(bvid, cid) != 0) return -1;
    if (cs_build_play_config(bvid, cid, start_ms, &cfg) != 0) return -1;
    return pl_start(&cfg);
}

#else

int cp_download_range(const char *url, const char *bvid, int64_t cid, int kind,
                      int64_t off, int64_t want, int64_t total_size)
{
    (void)url; (void)bvid; (void)cid; (void)kind; (void)off; (void)want; (void)total_size;
    return -1;
}

int cp_cache_stream(const char *bvid, int64_t cid, const PlayConfig *online_cfg, int64_t max_bytes_per_track)
{
    (void)bvid; (void)cid; (void)online_cfg; (void)max_bytes_per_track;
    return -1;
}

int cp_play_offline(const char *bvid, int64_t cid, int64_t start_ms)
{
    (void)bvid; (void)cid; (void)start_ms;
    return -1;
}

#endif
