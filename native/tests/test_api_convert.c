#include "test_main.h"
#include "bili_sdk/api_player.h"
#include "bili_sdk/api_interact.h"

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

    /* 5. 视频详情 / 多P解析 */
    const char *view_js =
        "{\"code\":0,\"data\":{\"aid\":123456,\"bvid\":\"BV1VIEW00001\",\"cid\":901,"
        "\"title\":\"Test Video\",\"duration\":300,"
        "\"owner\":{\"name\":\"UPTest\"},"
        "\"stat\":{\"view\":1000,\"like\":200,\"coin\":50,\"favorite\":30},"
        "\"pages\":[{\"cid\":901,\"page\":1,\"part\":\"P1 Intro\",\"duration\":120},"
        "{\"cid\":902,\"page\":2,\"part\":\"P2 Body\",\"duration\":180}]}}";
    BsVideoDetail det;
    CHECK_EQ_INT(bs_parse_video_detail_json(view_js, &det), 0);
    CHECK(det.aid == 123456);
    CHECK_EQ_INT(strcmp(det.bvid, "BV1VIEW00001"), 0);
    CHECK_EQ_INT(strcmp(det.up, "UPTest"), 0);
    CHECK_EQ_INT(det.duration_s, 300);
    CHECK_EQ_INT(det.page_cnt, 2);
    CHECK_EQ_INT(det.pages[1].cid, 902);
    CHECK_EQ_INT(strcmp(det.pages[1].part, "P2 Body"), 0);

    /* 6. player/wbi/v2 断点毫秒与字幕预留解析 */
    BsPlayInfo pi;
    const char *pi_ok =
        "{\"code\":0,\"data\":{\"last_play_time\":45200,\"last_play_cid\":901,"
        "\"subtitle\":{\"subtitles\":[{\"lan\":\"zh-CN\",\"subtitle_url\":\"//aisub.bili/s.json\"}]}}}";
    CHECK_EQ_INT(bs_parse_playinfo_json(pi_ok, 120000, &pi), 0);
    CHECK(pi.last_play_time_ms == 45200);
    CHECK_EQ_INT(pi.has_subtitle, 1);
    CHECK_EQ_INT(strcmp(pi.subtitle_url, "//aisub.bili/s.json"), 0);

    /* -1 / 近尾 均归一化为 0 */
    CHECK_EQ_INT(bs_parse_playinfo_json("{\"code\":0,\"data\":{\"last_play_time\":-1,\"last_play_cid\":901}}", 120000, &pi), 0);
    CHECK(pi.last_play_time_ms == 0);
    CHECK_EQ_INT(bs_parse_playinfo_json("{\"code\":0,\"data\":{\"last_play_time\":117000,\"last_play_cid\":901}}", 120000, &pi), 0);
    CHECK(pi.last_play_time_ms == 0);

    /* 7. 关系状态（含 attention 预留）+ 收藏夹列表 */
    BsVideoRelation rel;
    CHECK_EQ_INT(bs_parse_relation_json("{\"code\":0,\"data\":{\"like\":true,\"coin\":2,\"favorite\":false,\"attention\":true}}", &rel), 0);
    CHECK_EQ_INT(rel.like, 1);
    CHECK_EQ_INT(rel.coin, 2);
    CHECK_EQ_INT(rel.favorite, 0);
    CHECK_EQ_INT(rel.attention, 1);

    BsFavFolder dirs[4];
    const char *fav_dir_js =
        "{\"code\":0,\"data\":{\"list\":[{\"id\":11,\"title\":\"默认收藏夹\",\"media_count\":8,\"fav_state\":1},"
        "{\"id\":22,\"title\":\"音乐\",\"media_count\":3,\"fav_state\":0}]}}";
    CHECK_EQ_INT(bs_parse_fav_folders_json(fav_dir_js, dirs, 4), 2);
    CHECK(dirs[0].id == 11 && dirs[0].fav_state == 1);
    CHECK(dirs[1].id == 22 && dirs[1].media_count == 3);

    /* 8. 历史记录（progress 秒级且 -1 -> 0）& 稍后再看 / 收藏夹视频列表 */
    BsMediaListItem items[4];
    BsHistoryCursor hcur;
    const char *hist_js =
        "{\"code\":0,\"data\":{\"cursor\":{\"max\":88,\"view_at\":170000},\"list\":["
        "{\"title\":\"H1\",\"author_name\":\"U1\",\"duration\":200,\"progress\":75,\"history\":{\"oid\":501,\"bvid\":\"BV1H1\",\"cid\":601}},"
        "{\"title\":\"H2\",\"author_name\":\"U2\",\"duration\":100,\"progress\":-1,\"history\":{\"oid\":502,\"bvid\":\"BV1H2\",\"cid\":602}}"
        "]}}";
    CHECK_EQ_INT(bs_parse_history_json(hist_js, items, 4, &hcur), 2);
    CHECK(hcur.max_id == 88 && hcur.has_more == 1);
    CHECK_EQ_INT(items[0].progress_s, 75);
    CHECK(items[0].aid == 501 && items[0].cid == 601);
    CHECK_EQ_INT(items[1].progress_s, 0);

    int more = 0;
    const char *fav_vid_js =
        "{\"code\":0,\"data\":{\"has_more\":true,\"medias\":["
        "{\"id\":701,\"bvid\":\"BV1FV1\",\"title\":\"Fav1\",\"duration\":90,\"upper\":{\"name\":\"UF1\"}}"
        "]}}";
    CHECK_EQ_INT(bs_parse_media_list_json(fav_vid_js, items, 4, &more), 1);
    CHECK_EQ_INT(more, 1);
    CHECK(items[0].aid == 701);
    CHECK_EQ_INT(strcmp(items[0].up, "UF1"), 0);
}
