#include "test_main.h"
#include "bili_sdk/cache_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void test_cache_store(void)
{
    char dir[] = "/tmp/bilipen_cache_XXXXXX";
    CHECK(mkdtemp(dir) != NULL);

    CHECK_EQ_INT(cs_open(dir), 0);

    /* 1. 缺清单时 cs_build_play_config 返回 -1 */
    PlayConfig cfg;
    CHECK_EQ_INT(cs_build_play_config("BV1TEST00001", 101, 0, &cfg), -1);

    /* 2. 写分片 + 清单 + cs_verify + cs_build_play_config(src_kind==1) */
    const uint8_t aud[128] = { 0x49, 0x44, 0x33, 0x03, 0xAA, 0xBB };
    const uint8_t vid[64]  = { 0x00, 0x00, 0x00, 0x18, 0x66, 0x74 };
    CHECK_EQ_INT(cs_write_segment("BV1TEST00001", 101, 0, 0, aud, sizeof aud), 0);
    CHECK_EQ_INT(cs_write_segment("BV1TEST00001", 101, 1, 0, vid, sizeof vid), 0);

    char ap[512], vp[512], amd5[33], vmd5[33];
    int64_t asz = 0, vsz = 0;
    CHECK_EQ_INT(cs_segment_path("BV1TEST00001", 101, 0, ap, sizeof ap), 0);
    CHECK_EQ_INT(cs_segment_path("BV1TEST00001", 101, 1, vp, sizeof vp), 0);
    CHECK_EQ_INT(cs_compute_md5_file(ap, amd5, &asz), 0);
    CHECK_EQ_INT(cs_compute_md5_file(vp, vmd5, &vsz), 0);
    CHECK_EQ_INT(asz, sizeof aud);
    CHECK_EQ_INT(vsz, sizeof vid);

    char man[2048];
    snprintf(man, sizeof man,
             "{\"bvid\":\"BV1TEST00001\",\"cid\":101,\"dur_ms\":90000,"
             "\"audio\":{\"path\":\"%s\",\"size\":128,\"md5\":\"%s\"},"
             "\"video\":{\"path\":\"%s\",\"size\":64,\"md5\":\"%s\"},"
             "\"danmaku\":null}",
             ap, amd5, vp, vmd5);
    CHECK_EQ_INT(cs_manifest_write("BV1TEST00001", 101, man), 0);
    CHECK_EQ_INT(cs_task_upsert("BV1TEST00001", 101, 1, 192), 0);
    CHECK_EQ_INT(cs_verify("BV1TEST00001", 101), 0);
    CHECK_EQ_INT(cs_verify_fast("BV1TEST00001", 101), 0);

    CHECK_EQ_INT(cs_build_play_config("BV1TEST00001", 101, 5000, &cfg), 0);
    CHECK_EQ_INT(cfg.src_kind, 1);
    CHECK_EQ_INT(cfg.has_video, 1);
    CHECK_EQ_INT(cfg.dur_ms, 90000);
    CHECK_EQ_INT(cfg.start_ms, 5000);
    CHECK_EQ_INT(strcmp(cfg.audio_url, ap), 0);
    CHECK_EQ_INT(strcmp(cfg.video_url, vp), 0);

    /* 3. 篡改分片后 cs_verify 返回 -1；文件大小截断后 cs_verify_fast 也返回 -1 */
    const uint8_t bad[4] = { 0x12, 0x34, 0x56, 0x78 };
    CHECK_EQ_INT(cs_write_segment("BV1TEST00001", 101, 0, 10, bad, 4), 0);
    CHECK_EQ_INT(cs_verify("BV1TEST00001", 101), -1);
    CHECK_EQ_INT(cs_verify_fast("BV1TEST00001", 101), 0); /* 原位覆盖未改长度，快检仍通过 */
    CHECK_EQ_INT(truncate(vp, 16), 0);
    CHECK_EQ_INT(cs_verify_fast("BV1TEST00001", 101), -1); /* 长度不符，快检拒绝 */
    CHECK_EQ_INT(unlink(vp), 0);
    CHECK_EQ_INT(cs_verify_fast("BV1TEST00001", 101), -1); /* 缺文件，快检拒绝 */

    /* 4. LRU 超限淘汰最旧任务 */
    CHECK_EQ_INT(cs_task_upsert("BV1TEST00002", 102, 1, 300), 0);
    CHECK_EQ_INT(cs_lru_evict(350), 0); /* 192 + 300 = 492 > 350 -> 淘汰最旧 101 */
    int st = 0; int64_t b = 0;
    CHECK_EQ_INT(cs_task_get("BV1TEST00001", 101, &st, &b), -1);
    CHECK_EQ_INT(cs_task_get("BV1TEST00002", 102, &st, &b), 0);
    CHECK_EQ_INT(b, 300);

    /* 5. 任务列表、总字节与配额 LRU（最小配额 50MB）与一键清空 */
    CHECK_EQ_INT(cs_task_count(), 1);
    CHECK_EQ_INT(cs_total_bytes(), 300);
    CHECK(cs_get_quota_bytes() == 500LL * 1024LL * 1024LL);

    const int64_t q50 = 50LL * 1024LL * 1024LL;
    const int64_t sz35 = 35LL * 1024LL * 1024LL;
    CHECK_EQ_INT(cs_task_upsert("BV1TEST00003", 103, 1, sz35), 0);
    CHECK_EQ_INT(cs_task_upsert("BV1TEST00004", 104, 1, sz35), 0);
    CHECK(cs_total_bytes() == 300 + 2 * sz35);
    CHECK_EQ_INT(cs_set_quota_bytes(q50), 0); /* > 50MB -> LRU 淘汰最旧 102 与 103，保留 104 (35MB) */
    CHECK(cs_get_quota_bytes() == q50);
    CHECK_EQ_INT(cs_task_count(), 1);
    CHECK_EQ_INT(cs_task_get("BV1TEST00002", 102, &st, &b), -1);
    CHECK_EQ_INT(cs_task_get("BV1TEST00004", 104, &st, &b), 0);

    /* 确认重开目录后配额配置持久化 */
    CHECK_EQ_INT(cs_close(), 0);
    CHECK_EQ_INT(cs_open(dir), 0);
    CHECK(cs_get_quota_bytes() == q50);

    CacheTaskInfo list[4];
    CHECK_EQ_INT(cs_list_tasks(list, 4), 1);
    CHECK_EQ_INT(strcmp(list[0].bvid, "BV1TEST00004"), 0);

    /* 6. P1 断点续传元数据、状态枚举、部分文件长度与原子 manifest (.tmp 不残留) */
    CHECK_EQ_INT(cs_save_task_meta("BV1RESUME01", 201, "续传标题", "测试UP",
                                   CS_ST_PARTIAL, 1024, 4096, 125000), 0);
    uint8_t pchunk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    CHECK_EQ_INT(cs_write_segment("BV1RESUME01", 201, 0, 0, pchunk, 8), 0);
    CHECK_EQ_INT(cs_partial_file_size("BV1RESUME01", 201, 0), 8);
    CHECK_EQ_INT(cs_task_get("BV1RESUME01", 201, &st, &b), 0);
    CHECK_EQ_INT(st, CS_ST_PARTIAL);

    CHECK_EQ_INT(cs_manifest_write("BV1RESUME01", 201, "{\"bvid\":\"BV1RESUME01\",\"cid\":201}"), 0);
    char tmp_path[256];
    snprintf(tmp_path, sizeof tmp_path, "%s/BV1RESUME01_201/manifest.json.tmp", dir);
    FILE *ftmp = fopen(tmp_path, "rb");
    CHECK(ftmp == NULL);
    if (ftmp) fclose(ftmp);

    CHECK_EQ_INT(cs_task_upsert("BV1QUEUE002", 202, CS_ST_QUEUED, 0), 0);
    CHECK_EQ_INT(cs_list_tasks(list, 4), 3); /* QUEUED + PARTIAL + DONE 均应列出 */

    /* 7. 长时长 (>30min = 90min) 与超 64MB 元数据持久化及离线播放配置往返 */
    const int64_t long_dur_ms = 5400000LL;
    const int64_t big_total_bytes = 250LL * 1024LL * 1024LL;
    CHECK_EQ_INT(cs_write_segment("BV1LONGVID01", 301, 0, 0, aud, sizeof aud), 0);
    CHECK_EQ_INT(cs_write_segment("BV1LONGVID01", 301, 1, 0, vid, sizeof vid), 0);
    CHECK_EQ_INT(cs_segment_path("BV1LONGVID01", 301, 0, ap, sizeof ap), 0);
    CHECK_EQ_INT(cs_segment_path("BV1LONGVID01", 301, 1, vp, sizeof vp), 0);
    CHECK_EQ_INT(cs_compute_md5_file(ap, amd5, &asz), 0);
    CHECK_EQ_INT(cs_compute_md5_file(vp, vmd5, &vsz), 0);
    snprintf(man, sizeof man,
             "{\"bvid\":\"BV1LONGVID01\",\"cid\":301,\"dur_ms\":%lld,"
             "\"total_bytes\":%lld,\"title\":\"长视频测试\",\"up\":\"测试UP\","
             "\"audio\":{\"path\":\"%s\",\"size\":%lld,\"md5\":\"%s\"},"
             "\"video\":{\"path\":\"%s\",\"size\":%lld,\"md5\":\"%s\"},"
             "\"danmaku\":null}",
             (long long)long_dur_ms, (long long)big_total_bytes,
             ap, (long long)asz, amd5, vp, (long long)vsz, vmd5);
    CHECK_EQ_INT(cs_manifest_write("BV1LONGVID01", 301, man), 0);
    CHECK_EQ_INT(cs_task_upsert("BV1LONGVID01", 301, CS_ST_DONE, asz + vsz), 0);
    CHECK_EQ_INT(cs_verify("BV1LONGVID01", 301), 0);
    CHECK_EQ_INT(cs_build_play_config("BV1LONGVID01", 301, 0, &cfg), 0);
    CHECK(cfg.dur_ms == long_dur_ms);
    CacheTaskInfo list_long[8];
    int n_long = cs_list_tasks(list_long, 8);
    CHECK_EQ_INT(n_long, 4);
    int found_long = 0;
    for (int i = 0; i < n_long; ++i) {
        if (strcmp(list_long[i].bvid, "BV1LONGVID01") == 0) {
            found_long = 1;
            CHECK(list_long[i].dur_ms == long_dur_ms);
            CHECK(list_long[i].total_bytes == big_total_bytes);
        }
    }
    CHECK_EQ_INT(found_long, 1);

    CHECK_EQ_INT(cs_clear_all(), 0);
    CHECK_EQ_INT(cs_task_count(), 0);
    CHECK_EQ_INT(cs_total_bytes(), 0);

    CHECK_EQ_INT(cs_close(), 0);
}
