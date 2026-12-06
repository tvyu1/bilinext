#include "bili_sdk/cache_store.h"
#include "common/json_lite.h"

#include <openssl/evp.h>
#include <sqlite3.h>

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static sqlite3 *g_db = NULL;
static char g_cache_dir[512] = { 0 };
static int64_t g_lru_seq = 0;
static int64_t g_quota_bytes = 500LL * 1024LL * 1024LL;
static pthread_mutex_t g_cs_mu = PTHREAD_MUTEX_INITIALIZER;

static const char *kind_filename(int kind)
{
    switch (kind) {
    case 0: return "audio.m4s";
    case 1: return "video.m4s";
    case 2: return "danmaku.seg";
    default: return NULL;
    }
}

static int ensure_dir(const char *path)
{
    if (!path || !path[0]) return -1;
    if (mkdir(path, 0755) == 0 || errno == EEXIST) return 0;
    return -1;
}

static int task_dir(const char *bvid, int64_t cid, char *out, size_t cap)
{
    if (!g_cache_dir[0] || !bvid || !bvid[0] || cid <= 0) return -1;
    int r = snprintf(out, cap, "%s/%s_%" PRId64, g_cache_dir, bvid, cid);
    return (r > 0 && (size_t)r < cap) ? 0 : -1;
}

int cs_segment_path(const char *bvid, int64_t cid, int kind, char *out, size_t cap)
{
    const char *fn = kind_filename(kind);
    char dir[576];
    if (!fn || task_dir(bvid, cid, dir, sizeof dir) != 0) return -1;
    int r = snprintf(out, cap, "%s/%s", dir, fn);
    return (r > 0 && (size_t)r < cap) ? 0 : -1;
}

static int manifest_path(const char *bvid, int64_t cid, char *out, size_t cap)
{
    char dir[576];
    if (task_dir(bvid, cid, dir, sizeof dir) != 0) return -1;
    int r = snprintf(out, cap, "%s/manifest.json", dir);
    return (r > 0 && (size_t)r < cap) ? 0 : -1;
}

static void cs_close_unlocked(void)
{
    if (g_db) {
        sqlite3_close(g_db);
        g_db = NULL;
    }
    g_cache_dir[0] = '\0';
}

int cs_open(const char *dir)
{
    if (!dir || !dir[0]) return -1;
    pthread_mutex_lock(&g_cs_mu);
    if (g_db) cs_close_unlocked();
    if (ensure_dir(dir) != 0) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }

    snprintf(g_cache_dir, sizeof g_cache_dir, "%s", dir);
    char dbp[576];
    snprintf(dbp, sizeof dbp, "%s/index.db", g_cache_dir);
    if (sqlite3_open(dbp, &g_db) != SQLITE_OK) {
        if (g_db) sqlite3_close(g_db);
        g_db = NULL;
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }

    const char *ddl =
        "CREATE TABLE IF NOT EXISTS cache_tasks ("
        "bvid TEXT NOT NULL,"
        "cid INTEGER NOT NULL,"
        "status INTEGER NOT NULL,"
        "bytes INTEGER NOT NULL,"
        "last_access INTEGER NOT NULL,"
        "PRIMARY KEY (bvid, cid)"
        ");";
    if (sqlite3_exec(g_db, ddl, NULL, NULL, NULL) != SQLITE_OK) {
        sqlite3_close(g_db);
        g_db = NULL;
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }

    sqlite3_stmt *st = NULL;
    g_lru_seq = 0;
    if (sqlite3_prepare_v2(g_db, "SELECT COALESCE(MAX(last_access), 0) FROM cache_tasks;", -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            g_lru_seq = sqlite3_column_int64(st, 0);
        }
        sqlite3_finalize(st);
    }
    pthread_mutex_unlock(&g_cs_mu);
    return 0;
}

int cs_close(void)
{
    pthread_mutex_lock(&g_cs_mu);
    cs_close_unlocked();
    pthread_mutex_unlock(&g_cs_mu);
    return 0;
}

int cs_task_upsert(const char *bvid, int64_t cid, int status, int64_t bytes)
{
    if (!bvid || !bvid[0] || cid <= 0 || bytes < 0) return -1;
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    const char *sql =
        "INSERT INTO cache_tasks(bvid, cid, status, bytes, last_access) VALUES(?, ?, ?, ?, ?) "
        "ON CONFLICT(bvid, cid) DO UPDATE SET status=excluded.status, bytes=excluded.bytes, last_access=excluded.last_access;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) != SQLITE_OK) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    g_lru_seq++;
    sqlite3_bind_text(st, 1, bvid, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, (sqlite3_int64)cid);
    sqlite3_bind_int(st, 3, status);
    sqlite3_bind_int64(st, 4, (sqlite3_int64)bytes);
    sqlite3_bind_int64(st, 5, (sqlite3_int64)g_lru_seq);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    pthread_mutex_unlock(&g_cs_mu);
    return (rc == SQLITE_DONE) ? 0 : -1;
}

int cs_task_get(const char *bvid, int64_t cid, int *status, int64_t *bytes)
{
    if (!bvid || !bvid[0] || cid <= 0) return -1;
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    const char *sql = "SELECT status, bytes FROM cache_tasks WHERE bvid=? AND cid=?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) != SQLITE_OK) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    sqlite3_bind_text(st, 1, bvid, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, (sqlite3_int64)cid);
    int rc = sqlite3_step(st);
    int ret = -1;
    if (rc == SQLITE_ROW) {
        if (status) *status = sqlite3_column_int(st, 0);
        if (bytes) *bytes = (int64_t)sqlite3_column_int64(st, 1);
        ret = 0;
    }
    sqlite3_finalize(st);
    pthread_mutex_unlock(&g_cs_mu);
    return ret;
}

static void touch_access(const char *bvid, int64_t cid)
{
    if (!bvid || !bvid[0] || cid <= 0) return;
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return;
    }
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, "UPDATE cache_tasks SET last_access=? WHERE bvid=? AND cid=?;", -1, &st, NULL) == SQLITE_OK) {
        g_lru_seq++;
        sqlite3_bind_int64(st, 1, (sqlite3_int64)g_lru_seq);
        sqlite3_bind_text(st, 2, bvid, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 3, (sqlite3_int64)cid);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    pthread_mutex_unlock(&g_cs_mu);
}

int cs_write_segment(const char *bvid, int64_t cid, int kind, int64_t off, const uint8_t *data, int len)
{
    char dir[576], path[640];
    if (!data || len < 0 || off < 0) return -1;
    if (task_dir(bvid, cid, dir, sizeof dir) != 0) return -1;
    if (ensure_dir(dir) != 0) return -1;
    if (cs_segment_path(bvid, cid, kind, path, sizeof path) != 0) return -1;

    FILE *f = fopen(path, "r+b");
    if (!f) f = fopen(path, "w+b");
    if (!f) return -1;
    if (fseek(f, (long)off, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    size_t w = (len > 0) ? fwrite(data, 1, (size_t)len, f) : 0;
    fclose(f);
    return (w == (size_t)len) ? 0 : -1;
}

int cs_manifest_write(const char *bvid, int64_t cid, const char *json)
{
    char dir[576], path[640], tmp[656];
    if (!json || !json[0]) return -1;
    if (task_dir(bvid, cid, dir, sizeof dir) != 0) return -1;
    if (ensure_dir(dir) != 0) return -1;
    if (manifest_path(bvid, cid, path, sizeof path) != 0) return -1;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);

    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    size_t n = strlen(json);
    size_t w = fwrite(json, 1, n, f);
    int crc = fclose(f);
    if (w != n || crc != 0) {
        unlink(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

int64_t cs_partial_file_size(const char *bvid, int64_t cid, int kind)
{
    char path[640];
    if (cs_segment_path(bvid, cid, kind, path, sizeof path) != 0) return 0;
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0) return 0;
    return (int64_t)st.st_size;
}

int cs_save_task_meta(const char *bvid, int64_t cid, const char *title, const char *up,
                      int status, int64_t bytes, int64_t total_bytes, int64_t dur_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return -1;
    char stitle[192], sup[64];
    const char *ts = (title && title[0]) ? title : bvid;
    const char *us = (up && up[0]) ? up : "UP主";
    size_t j = 0;
    for (size_t i = 0; ts[i] && j + 1 < sizeof stitle; ++i) {
        unsigned char c = (unsigned char)ts[i];
        stitle[j++] = (c == '"' || c == '\\' || c < 0x20u) ? ' ' : (char)c;
    }
    stitle[j] = '\0';
    j = 0;
    for (size_t i = 0; us[i] && j + 1 < sizeof sup; ++i) {
        unsigned char c = (unsigned char)us[i];
        sup[j++] = (c == '"' || c == '\\' || c < 0x20u) ? ' ' : (char)c;
    }
    sup[j] = '\0';

    /* 仅当不存在完整清单或处于非 DONE 状态时写入元数据清单 */
    if (status != CS_ST_DONE) {
        char buf[512];
        snprintf(buf, sizeof buf,
                 "{\"bvid\":\"%s\",\"cid\":%" PRId64 ",\"dur_ms\":%" PRId64 ","
                 "\"total_bytes\":%" PRId64 ",\"title\":\"%s\",\"up\":\"%s\"}",
                 bvid, cid, dur_ms > 0 ? dur_ms : 0,
                 total_bytes > 0 ? total_bytes : 0, stitle, sup);
        cs_manifest_write(bvid, cid, buf);
    }
    return cs_task_upsert(bvid, cid, status, bytes);
}

int cs_manifest_read(const char *bvid, int64_t cid, char **out_json)
{
    char path[640];
    if (!out_json) return -1;
    *out_json = NULL;
    if (manifest_path(bvid, cid, path, sizeof path) != 0) return -1;

    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || st.st_size <= 0 || st.st_size > 262144) {
        fclose(f);
        return -1;
    }
    char *buf = (char *)malloc((size_t)st.st_size + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    size_t rd = fread(buf, 1, (size_t)st.st_size, f);
    fclose(f);
    buf[rd] = '\0';
    *out_json = buf;
    return 0;
}

int cs_compute_md5_file(const char *path, char out_hex[33], int64_t *out_size)
{
    if (!path || !path[0] || !out_hex) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx) {
        fclose(f);
        return -1;
    }
    if (EVP_DigestInit_ex(ctx, EVP_md5(), NULL) != 1) {
        EVP_MD_CTX_free(ctx);
        fclose(f);
        return -1;
    }

    uint8_t buf[8192];
    int64_t total = 0;
    size_t rd = 0;
    while ((rd = fread(buf, 1, sizeof buf, f)) > 0) {
        EVP_DigestUpdate(ctx, buf, rd);
        total += (int64_t)rd;
    }
    fclose(f);

    uint8_t dig[16];
    unsigned int dlen = 0;
    EVP_DigestFinal_ex(ctx, dig, &dlen);
    EVP_MD_CTX_free(ctx);

    for (int i = 0; i < 16; ++i) {
        snprintf(out_hex + i * 2, 3, "%02x", dig[i]);
    }
    out_hex[32] = '\0';
    if (out_size) *out_size = total;
    return 0;
}

static int parse_subobj(const char *json, const char *sec, char *path, size_t pcap, int64_t *sz, char *md5, size_t mcap)
{
    char pat[32];
    snprintf(pat, sizeof pat, "\"%s\"", sec);
    const char *p = strstr(json, pat);
    if (!p) return -1;
    const char *obj = strchr(p, '{');
    const char *nul = strstr(p, "null");
    if (nul && (!obj || nul < obj)) return 1; /* null section */
    if (!obj) return -1;
    const char *end = strchr(obj, '}');
    if (!end) return -1;

    size_t slen = (size_t)(end - obj + 1);
    char *sub = (char *)malloc(slen + 1u);
    if (!sub) return -1;
    memcpy(sub, obj, slen);
    sub[slen] = '\0';

    int r1 = json_lite_get_str(sub, "path", path, pcap);
    int64_t isz = 0;
    int r2 = json_lite_get_i64(sub, "size", &isz);
    int r3 = md5 ? json_lite_get_str(sub, "md5", md5, mcap) : 0;
    free(sub);

    if (r1 != 0 || r2 != 0 || isz <= 0) return -1;
    if (md5 && r3 != 0) return -1;
    *sz = isz;
    return 0;
}

static int verify_track(const char *path, int64_t expected_size, const char *expected_md5)
{
    char hex[33];
    int64_t actual = 0;
    if (cs_compute_md5_file(path, hex, &actual) != 0) return -1;
    if (actual != expected_size) return -1;
    if (strcmp(hex, expected_md5) != 0) return -1;
    return 0;
}

static int verify_track_fast(const char *path, int64_t expected_size)
{
    struct stat st;
    if (!path || !path[0] || expected_size <= 0) return -1;
    if (stat(path, &st) != 0) return -1;
    return ((int64_t)st.st_size == expected_size) ? 0 : -1;
}

int cs_verify_fast(const char *bvid, int64_t cid)
{
    char *js = NULL;
    if (cs_manifest_read(bvid, cid, &js) != 0 || !js) return -1;

    char ap[640] = { 0 };
    char vp[640] = { 0 };
    int64_t asz = 0, vsz = 0;

    int ra = parse_subobj(js, "audio", ap, sizeof ap, &asz, NULL, 0);
    if (ra != 0 || verify_track_fast(ap, asz) != 0) {
        free(js);
        return -1;
    }

    int rv = parse_subobj(js, "video", vp, sizeof vp, &vsz, NULL, 0);
    if (rv == 0) {
        if (verify_track_fast(vp, vsz) != 0) {
            free(js);
            return -1;
        }
    } else if (rv < 0 && strstr(js, "\"video\"") != NULL) {
        free(js);
        return -1;
    }

    free(js);
    return 0;
}

int cs_verify(const char *bvid, int64_t cid)
{
    char *js = NULL;
    if (cs_manifest_read(bvid, cid, &js) != 0 || !js) return -1;

    char ap[640] = { 0 }, am[40] = { 0 };
    char vp[640] = { 0 }, vm[40] = { 0 };
    int64_t asz = 0, vsz = 0;

    int ra = parse_subobj(js, "audio", ap, sizeof ap, &asz, am, sizeof am);
    if (ra != 0 || verify_track(ap, asz, am) != 0) {
        free(js);
        return -1;
    }

    int rv = parse_subobj(js, "video", vp, sizeof vp, &vsz, vm, sizeof vm);
    if (rv == 0) {
        if (verify_track(vp, vsz, vm) != 0) {
            free(js);
            return -1;
        }
    } else if (rv < 0 && strstr(js, "\"video\"") != NULL) {
        free(js);
        return -1;
    }

    free(js);
    return 0;
}

static void delete_task_files(const char *bvid, int64_t cid)
{
    char path[640], tmp[656], dir[576];
    for (int k = 0; k <= 2; ++k) {
        if (cs_segment_path(bvid, cid, k, path, sizeof path) == 0) unlink(path);
    }
    if (manifest_path(bvid, cid, path, sizeof path) == 0) {
        unlink(path);
        snprintf(tmp, sizeof tmp, "%s.tmp", path);
        unlink(tmp);
    }
    if (task_dir(bvid, cid, dir, sizeof dir) == 0) rmdir(dir);
}

int cs_lru_evict(int64_t limit_bytes)
{
    if (limit_bytes < 0) return -1;
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }

    int64_t total = 0;
    sqlite3_stmt *sum_st = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT COALESCE(SUM(bytes), 0) FROM cache_tasks;", -1, &sum_st, NULL) != SQLITE_OK) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    if (sqlite3_step(sum_st) == SQLITE_ROW) total = (int64_t)sqlite3_column_int64(sum_st, 0);
    sqlite3_finalize(sum_st);

    while (total > limit_bytes) {
        sqlite3_stmt *q = NULL;
        if (sqlite3_prepare_v2(g_db, "SELECT bvid, cid, bytes FROM cache_tasks ORDER BY last_access ASC LIMIT 1;", -1, &q, NULL) != SQLITE_OK) {
            pthread_mutex_unlock(&g_cs_mu);
            return -1;
        }
        int step = sqlite3_step(q);
        if (step != SQLITE_ROW) {
            sqlite3_finalize(q);
            break;
        }
        const unsigned char *bv = sqlite3_column_text(q, 0);
        char bvid[64];
        snprintf(bvid, sizeof bvid, "%s", bv ? (const char *)bv : "");
        int64_t cid = (int64_t)sqlite3_column_int64(q, 1);
        int64_t bytes = (int64_t)sqlite3_column_int64(q, 2);
        sqlite3_finalize(q);

        delete_task_files(bvid, cid);
        sqlite3_stmt *del = NULL;
        if (sqlite3_prepare_v2(g_db, "DELETE FROM cache_tasks WHERE bvid=? AND cid=?;", -1, &del, NULL) == SQLITE_OK) {
            sqlite3_bind_text(del, 1, bvid, -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(del, 2, (sqlite3_int64)cid);
            sqlite3_step(del);
            sqlite3_finalize(del);
        }
        total -= bytes;
        if (total < 0) total = 0;
    }
    pthread_mutex_unlock(&g_cs_mu);
    return 0;
}

int cs_task_count(void)
{
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return 0;
    }
    sqlite3_stmt *st = NULL;
    int cnt = 0;
    if (sqlite3_prepare_v2(g_db, "SELECT COUNT(*) FROM cache_tasks WHERE status=1;", -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) cnt = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
    }
    pthread_mutex_unlock(&g_cs_mu);
    return cnt;
}

int cs_list_tasks(CacheTaskInfo *out, int max_n)
{
    if (!out || max_n <= 0) return -1;
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return 0;
    }
    sqlite3_stmt *st = NULL;
    const char *sql =
        "SELECT bvid, cid, status, bytes FROM cache_tasks "
        "ORDER BY CASE status WHEN 2 THEN 0 WHEN 0 THEN 1 WHEN 3 THEN 2 WHEN 4 THEN 3 ELSE 4 END, "
        "last_access DESC LIMIT ?;";
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) != SQLITE_OK) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    sqlite3_bind_int(st, 1, max_n);
    int cnt = 0;
    while (cnt < max_n && sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *bv = sqlite3_column_text(st, 0);
        memset(&out[cnt], 0, sizeof out[cnt]);
        snprintf(out[cnt].bvid, sizeof out[cnt].bvid, "%s", bv ? (const char *)bv : "");
        out[cnt].cid = (int64_t)sqlite3_column_int64(st, 1);
        out[cnt].status = sqlite3_column_int(st, 2);
        out[cnt].bytes = (int64_t)sqlite3_column_int64(st, 3);
        snprintf(out[cnt].title, sizeof out[cnt].title, "%s", out[cnt].bvid);
        snprintf(out[cnt].up, sizeof out[cnt].up, "离线缓存");
        cnt++;
    }
    sqlite3_finalize(st);
    pthread_mutex_unlock(&g_cs_mu);

    for (int i = 0; i < cnt; ++i) {
        char *js = NULL;
        if (cs_manifest_read(out[i].bvid, out[i].cid, &js) == 0 && js) {
            char buf[192] = { 0 };
            if (json_lite_get_str(js, "title", buf, sizeof buf) == 0 && buf[0]) {
                snprintf(out[i].title, sizeof out[i].title, "%s", buf);
            }
            char ubuf[64] = { 0 };
            if (json_lite_get_str(js, "up", ubuf, sizeof ubuf) == 0 && ubuf[0]) {
                snprintf(out[i].up, sizeof out[i].up, "%s", ubuf);
            }
            int64_t dur = 0, tb = 0;
            if (json_lite_get_i64(js, "dur_ms", &dur) == 0 && dur > 0) {
                out[i].dur_ms = dur;
            }
            if (json_lite_get_i64(js, "total_bytes", &tb) == 0 && tb > 0) {
                out[i].total_bytes = tb;
            }
            free(js);
        }
        if (out[i].status != CS_ST_DONE && out[i].bytes == 0) {
            int64_t psz = cs_partial_file_size(out[i].bvid, out[i].cid, 0) +
                          cs_partial_file_size(out[i].bvid, out[i].cid, 1);
            if (psz > 0) out[i].bytes = psz;
        }
    }
    return cnt;
}

int cs_delete_task(const char *bvid, int64_t cid)
{
    if (!bvid || !bvid[0] || cid <= 0) return -1;
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    delete_task_files(bvid, cid);
    sqlite3_stmt *del = NULL;
    int ok = -1;
    if (sqlite3_prepare_v2(g_db, "DELETE FROM cache_tasks WHERE bvid=? AND cid=?;", -1, &del, NULL) == SQLITE_OK) {
        sqlite3_bind_text(del, 1, bvid, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(del, 2, (sqlite3_int64)cid);
        if (sqlite3_step(del) == SQLITE_DONE) ok = 0;
        sqlite3_finalize(del);
    }
    pthread_mutex_unlock(&g_cs_mu);
    return ok;
}

int64_t cs_total_bytes(void)
{
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return 0;
    }
    int64_t total = 0;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT COALESCE(SUM(bytes), 0) FROM cache_tasks;", -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) total = (int64_t)sqlite3_column_int64(st, 0);
        sqlite3_finalize(st);
    }
    pthread_mutex_unlock(&g_cs_mu);
    return total > 0 ? total : 0;
}

int cs_clear_all(void)
{
    pthread_mutex_lock(&g_cs_mu);
    if (!g_db) {
        pthread_mutex_unlock(&g_cs_mu);
        return -1;
    }
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT bvid, cid FROM cache_tasks;", -1, &q, NULL) == SQLITE_OK) {
        while (sqlite3_step(q) == SQLITE_ROW) {
            const unsigned char *bv = sqlite3_column_text(q, 0);
            int64_t cid = (int64_t)sqlite3_column_int64(q, 1);
            if (bv && bv[0] && cid > 0) {
                delete_task_files((const char *)bv, cid);
            }
        }
        sqlite3_finalize(q);
    }
    sqlite3_stmt *del = NULL;
    int ok = -1;
    if (sqlite3_prepare_v2(g_db, "DELETE FROM cache_tasks;", -1, &del, NULL) == SQLITE_OK) {
        if (sqlite3_step(del) == SQLITE_DONE) ok = 0;
        sqlite3_finalize(del);
    }
    pthread_mutex_unlock(&g_cs_mu);
    return ok;
}

static int64_t clamp_quota(int64_t limit_bytes)
{
    int64_t min_q = 50LL * 1024LL * 1024LL;
    int64_t max_q = 4096LL * 1024LL * 1024LL;
    if (limit_bytes < min_q) return min_q;
    if (limit_bytes > max_q) return max_q;
    return limit_bytes;
}

int64_t cs_get_quota_bytes(void)
{
    pthread_mutex_lock(&g_cs_mu);
    if (g_cache_dir[0]) {
        char path[576];
        snprintf(path, sizeof path, "%s/cache_cfg.json", g_cache_dir);
        FILE *f = fopen(path, "rb");
        if (f) {
            char buf[128];
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[n] = '\0';
            int64_t q = 0;
            if (json_lite_get_i64(buf, "quota_bytes", &q) == 0 && q > 0) {
                g_quota_bytes = clamp_quota(q);
            }
        }
    }
    int64_t ret = g_quota_bytes;
    pthread_mutex_unlock(&g_cs_mu);
    return ret;
}

int cs_set_quota_bytes(int64_t limit_bytes)
{
    int64_t q = clamp_quota(limit_bytes);
    pthread_mutex_lock(&g_cs_mu);
    g_quota_bytes = q;
    if (g_cache_dir[0]) {
        char path[576];
        snprintf(path, sizeof path, "%s/cache_cfg.json", g_cache_dir);
        FILE *f = fopen(path, "wb");
        if (f) {
            fprintf(f, "{\"quota_bytes\":%" PRId64 "}\n", q);
            fclose(f);
        }
    }
    int has_db = (g_db != NULL);
    pthread_mutex_unlock(&g_cs_mu);
    if (has_db) cs_lru_evict(q);
    return 0;
}

int cs_build_play_config(const char *bvid, int64_t cid, int64_t start_ms, PlayConfig *out)
{
    if (!out) return -1;
    char *js = NULL;
    if (cs_manifest_read(bvid, cid, &js) != 0 || !js) return -1;

    PlayConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.src_kind = 1;
    cfg.muxed = 0;
    cfg.start_ms = start_ms > 0 ? start_ms : 0;

    int64_t dur = 0;
    if (json_lite_get_i64(js, "dur_ms", &dur) == 0 && dur > 0) {
        cfg.dur_ms = dur;
    }

    int ra = parse_subobj(js, "audio", cfg.audio_url, sizeof cfg.audio_url, &cfg.audio_size, NULL, 0);
    if (ra != 0 || !cfg.audio_url[0]) {
        free(js);
        return -1;
    }

    int rv = parse_subobj(js, "video", cfg.video_url, sizeof cfg.video_url, &cfg.video_size, NULL, 0);
    if (rv == 0 && cfg.video_url[0]) {
        cfg.has_video = 1;
    } else {
        cfg.has_video = 0;
        cfg.video_url[0] = '\0';
        cfg.video_size = 0;
    }

    free(js);
    touch_access(bvid, cid);
    *out = cfg;
    return 0;
}
