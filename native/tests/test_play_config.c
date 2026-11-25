#include "test_main.h"
#include "player/play_config.h"

#include <string.h>

void test_play_config(void)
{
    PlayConfig c;
    char err[64];

    /* 1. 纯音频合法配置 */
    CHECK_EQ_INT(pc_from_playurl_json(
        "{\"timelength\":180000,\"audio_url\":\"a.m4s\",\"audio_backup\":\"a2.m4s\",\"audio_size\":1024}",
        360, &c, err, sizeof err), 0);
    CHECK_EQ_INT(c.has_video, 0);
    CHECK_EQ_INT(c.prefer_qn, 360);
    CHECK_EQ_INT(c.dur_ms, 180000);
    CHECK(c.audio_url[0] != 0);
    CHECK_EQ_INT(strcmp(c.audio_url, "a.m4s"), 0);
    CHECK_EQ_INT(strcmp(c.audio_backup, "a2.m4s"), 0);
    CHECK_EQ_INT(c.audio_size, 1024);

    /* 纯音频下 want_video=1 仍回落到 audio */
    const char *u = NULL, *b = NULL;
    int64_t sz = 0;
    pc_first_url(&c, 1, &u, &b, &sz);
    CHECK(u != NULL && strcmp(u, "a.m4s") == 0);
    CHECK(b != NULL && strcmp(b, "a2.m4s") == 0);
    CHECK_EQ_INT(sz, 1024);

    /* 2. 缺音轨返回 -1 */
    err[0] = '\0';
    CHECK_EQ_INT(pc_from_playurl_json("{\"timelength\":1000}", 360, &c, err, sizeof err), -1);
    CHECK_EQ_INT(strcmp(err, "NO_AUDIO_STREAM"), 0);

    /* 3. 空指针与空串 */
    CHECK_EQ_INT(pc_from_playurl_json(0, 360, &c, err, sizeof err), -1);
    CHECK_EQ_INT(pc_from_playurl_json("{\"audio_url\":\"a.m4s\"}", 360, 0, err, sizeof err), -1);

    /* 4. 音视频双轨 + pc_first_url 选择 */
    CHECK_EQ_INT(pc_from_playurl_json(
        "{\"timelength\":240000,\"video_url\":\"v.m4s\",\"video_backup\":\"vb.m4s\",\"video_size\":4096,"
        "\"audio_url\":\"a.m4s\",\"audio_backup\":\"ab.m4s\",\"audio_size\":2048}",
        480, &c, err, sizeof err), 0);
    CHECK_EQ_INT(c.has_video, 1);
    CHECK_EQ_INT(c.prefer_qn, 480);
    CHECK_EQ_INT(c.dur_ms, 240000);

    pc_first_url(&c, 1, &u, &b, &sz);
    CHECK(u != NULL && strcmp(u, "v.m4s") == 0);
    CHECK(b != NULL && strcmp(b, "vb.m4s") == 0);
    CHECK_EQ_INT(sz, 4096);

    pc_first_url(&c, 0, &u, &b, &sz);
    CHECK(u != NULL && strcmp(u, "a.m4s") == 0);
    CHECK(b != NULL && strcmp(b, "ab.m4s") == 0);
    CHECK_EQ_INT(sz, 2048);
}
