#include "test_main.h"
#include "bili_sdk/api_player.h"

#include <string.h>

void test_api_convert(void)
{
    PlayConfig cfg;
    char err[64] = { 0 };

    /* 1. 业务错误码拦截返回 -2 */
    CHECK_EQ_INT(bs_playurl_to_config("{\"code\":-352,\"message\":\"risk\"}", 360, &cfg, err, sizeof err), -2);
    CHECK_EQ_INT(strcmp(err, "API_CODE_-352"), 0);

    /* 2. 纯音频 JSON -> 0 且 has_video == 0 */
    CHECK_EQ_INT(bs_playurl_to_config("{\"code\":0,\"timelength\":60000,\"audio_url\":\"a.m4s\"}", 360, &cfg, err, sizeof err), 0);
    CHECK_EQ_INT(cfg.has_video, 0);
    CHECK_EQ_INT(strcmp(cfg.audio_url, "a.m4s"), 0);

    /* 3. 真实 B 站 dash 格式（含 \u0026 转义）-> 0 且 has_video == 1 */
    const char *dash_js =
        "{\"code\":0,\"data\":{\"timelength\":212393,\"dash\":{"
        "\"video\":[{\"id\":16,\"codecs\":\"avc1.64001E\",\"baseUrl\":\"https://v.m4s?a=1\\u0026b=2\",\"backupUrl\":[\"https://vb.m4s?x=1\\u0026y=2\"]}],"
        "\"audio\":[{\"id\":30216,\"codecs\":\"mp4a.40.5\",\"baseUrl\":\"https://a.m4s?c=3\\u0026d=4\",\"backupUrl\":[\"https://ab.m4s\"]}]"
        "}}}";
    CHECK_EQ_INT(bs_playurl_to_config(dash_js, 360, &cfg, err, sizeof err), 0);
    CHECK_EQ_INT(cfg.has_video, 1);
    CHECK_EQ_INT(cfg.dur_ms, 212393);
    CHECK_EQ_INT(strcmp(cfg.video_url, "https://v.m4s?a=1&b=2"), 0);
    CHECK_EQ_INT(strcmp(cfg.video_backup, "https://vb.m4s?x=1&y=2"), 0);
    CHECK_EQ_INT(strcmp(cfg.audio_url, "https://a.m4s?c=3&d=4"), 0);

    /* 4. PCDN 降权，优先选用 backupUrl 中的官方 bilivideo.com CDN 节点 */
    const char *pcdn_js =
        "{\"code\":0,\"data\":{\"timelength\":120000,\"dash\":{"
        "\"video\":[{\"id\":16,\"codecs\":\"avc1.640033\","
        "\"baseUrl\":\"https://xy171.mcdn.bilivideo.cn:8082/v.m4s\","
        "\"backupUrl\":[\"https://edge.mountaintoys.cn:4483/vb1.m4s\",\"https://cn-zjhz-cm-01-08.bilivideo.com/v_cdn.m4s?k=1\\u0026t=2\"]}],"
        "\"audio\":[{\"id\":30216,\"codecs\":\"mp4a.40.2\","
        "\"baseUrl\":\"https://xy220.mcdn.bilivideo.cn:8082/a.m4s\","
        "\"backupUrl\":[\"https://b.edge.mountaintoys.cn:4483/ab1.m4s\",\"https://cn-zjhz-cm-01-08.bilivideo.com/a_cdn.m4s\"]}]"
        "}}}";
    CHECK_EQ_INT(bs_playurl_to_config(pcdn_js, 360, &cfg, err, sizeof err), 0);
    CHECK_EQ_INT(strcmp(cfg.video_url, "https://cn-zjhz-cm-01-08.bilivideo.com/v_cdn.m4s?k=1&t=2"), 0);
    CHECK_EQ_INT(strcmp(cfg.audio_url, "https://cn-zjhz-cm-01-08.bilivideo.com/a_cdn.m4s"), 0);
}
