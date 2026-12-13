#include "test_main.h"
#include "bili_sdk/api_player.h"
#include "bili_sdk/api_interact.h"
#include "bili_sdk/api_feed.h"
#include "bili_sdk/api_search.h"
#include "bili_sdk/api_space.h"
#include "bili_sdk/api_pgc.h"

#include <stdio.h>
#include <stdlib.h>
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
    BsVideoDetail *det = (BsVideoDetail *)calloc(1, sizeof *det);
    CHECK(det != NULL);
    CHECK_EQ_INT(bs_parse_video_detail_json(view_js, det), 0);
    CHECK(det->aid == 123456);
    CHECK_EQ_INT(strcmp(det->bvid, "BV1VIEW00001"), 0);
    CHECK_EQ_INT(strcmp(det->up, "UPTest"), 0);
    CHECK_EQ_INT(det->duration_s, 300);
    CHECK_EQ_INT(det->page_cnt, 2);
    CHECK_EQ_INT(det->pages[1].cid, 902);
    CHECK_EQ_INT(strcmp(det->pages[1].part, "P2 Body"), 0);

    /* 5b. 超过 32P 的多P解析（验证 100P 可完整保留，上限 256P） */
    {
        size_t cap = 16384;
        char *big_js = (char *)malloc(cap);
        CHECK(big_js != NULL);
        if (big_js) {
            int off = snprintf(big_js, cap,
                               "{\"code\":0,\"data\":{\"aid\":777,\"bvid\":\"BV1BIGPART01\",\"cid\":1001,\"title\":\"100P\",\"duration\":6000,\"pages\":[");
            for (int pi = 1; pi <= 100; ++pi) {
                off += snprintf(big_js + off, cap - (size_t)off,
                                "%s{\"cid\":%d,\"page\":%d,\"part\":\"Part%d\",\"duration\":60}",
                                pi > 1 ? "," : "", 1000 + pi, pi, pi);
            }
            snprintf(big_js + off, cap - (size_t)off, "]}}");
            CHECK_EQ_INT(bs_parse_video_detail_json(big_js, det), 0);
            CHECK_EQ_INT(det->page_cnt, 100);
            CHECK_EQ_INT(det->pages[99].cid, 1100);
            CHECK_EQ_INT(det->pages[99].page, 100);
            CHECK_EQ_INT(strcmp(det->pages[99].part, "Part100"), 0);
            free(big_js);
        }
    }
    free(det);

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

    /* 8b. 历史/收藏/稍后接口业务错误码 (-101 未登录 / -352 风控) 原样透出，不再吞为 0 或 -2 */
    CHECK_EQ_INT(bs_parse_history_json("{\"code\":-101,\"message\":\"账号未登录\"}", items, 4, &hcur), -101);
    CHECK_EQ_INT(bs_parse_history_json("{\"code\":-352,\"message\":\"风控校验失败\"}", items, 4, &hcur), -352);
    CHECK_EQ_INT(bs_parse_fav_folders_json("{\"code\":-101,\"message\":\"账号未登录\"}", dirs, 4), -101);
    CHECK_EQ_INT(bs_parse_media_list_json("{\"code\":-412,\"message\":\"请求被拦截\"}", items, 4, &more), -412);

    /* 9. ID 直达识别 (BV / av / ss / ep) 与搜索联想词（data.result.tag 与 根 result.tag） */
    BsDirectTarget dt;
    CHECK_EQ_INT(bs_parse_direct_id("BV1xx411c7mD", &dt), 1);
    CHECK_EQ_INT(dt.kind, BS_DIRECT_BVID);
    CHECK_EQ_INT(strcmp(dt.bvid, "BV1xx411c7mD"), 0);
    CHECK_EQ_INT(bs_parse_direct_id("av170001", &dt), 1);
    CHECK(dt.kind == BS_DIRECT_AID && dt.id == 170001);
    CHECK_EQ_INT(bs_parse_direct_id("ss28281", &dt), 1);
    CHECK(dt.kind == BS_DIRECT_SS && dt.id == 28281);
    CHECK_EQ_INT(bs_parse_direct_id("ep45678", &dt), 1);
    CHECK(dt.kind == BS_DIRECT_EP && dt.id == 45678);
    CHECK_EQ_INT(bs_parse_direct_id("普通关键字", &dt), 0);

    BsSearchTerm sterms[4];
    const char *sug_wbi = "{\"code\":0,\"data\":{\"result\":{\"tag\":[{\"value\":\"<em class=\\\"suggest_high_light\\\">原神</em>\",\"name\":\"原神攻略\"}]}}}";
    CHECK_EQ_INT(bs_parse_suggest_json(sug_wbi, sterms, 4), 1);
    CHECK_EQ_INT(strcmp(sterms[0].keyword, "原神"), 0);
    CHECK_EQ_INT(strcmp(sterms[0].show_name, "原神攻略"), 0);

    const char *sug_legacy = "{\"code\":0,\"result\":{\"tag\":[{\"value\":\"嵌入式\",\"name\":\"嵌入式开发\"}]}}";
    CHECK_EQ_INT(bs_parse_suggest_json(sug_legacy, sterms, 4), 1);
    CHECK_EQ_INT(strcmp(sterms[0].keyword, "嵌入式"), 0);

    /* 10. 分类搜索（video / up / bangumi）与 v_voucher 风控拦截 */
    BsSearchResultItem sres[4];
    int smore = 0;
    char serr[64] = { 0 };
    const char *svid_js =
        "{\"code\":0,\"data\":{\"page\":1,\"numPages\":3,\"result\":["
        "{\"bvid\":\"BV1SR1\",\"aid\":91,\"mid\":1001,\"title\":\"<em class=\\\"keyword\\\">LVGL</em>教程\","
        "\"author\":\"作者A\",\"duration\":\"12:34\",\"play\":5200,\"pic\":\"//i0.hdslb.com/a.jpg\"}]}}";
    CHECK_EQ_INT(bs_parse_search_type_json(svid_js, BS_SEARCH_TYPE_VIDEO, sres, 4, &smore, serr, sizeof serr), 1);
    CHECK_EQ_INT(smore, 1);
    CHECK_EQ_INT(sres[0].dur_s, 754);
    CHECK_EQ_INT(strcmp(sres[0].title, "LVGL教程"), 0);
    CHECK(sres[0].mid == 1001);

    const char *sup_js = "{\"code\":0,\"data\":{\"page\":1,\"numPages\":1,\"result\":[{\"mid\":2002,\"uname\":\"UP主甲\",\"usign\":\"简介\",\"fans\":33000,\"videos\":18}]}}";
    CHECK_EQ_INT(bs_parse_search_type_json(sup_js, BS_SEARCH_TYPE_UP, sres, 4, &smore, serr, sizeof serr), 1);
    CHECK(sres[0].mid == 2002 && sres[0].stat_num == 33000 && sres[0].sub_num == 18);

    const char *sbgm_js = "{\"code\":0,\"data\":{\"page\":1,\"numPages\":2,\"result\":[{\"season_id\":3344,\"media_type\":1,\"title\":\"<em>凡人</em>\",\"areas\":\"中国大陆\",\"media_score\":{\"score\":9.6},\"index_show\":\"全100话\"}]}}";
    CHECK_EQ_INT(bs_parse_search_type_json(sbgm_js, BS_SEARCH_TYPE_BANGUMI, sres, 4, &smore, serr, sizeof serr), 1);
    CHECK(sres[0].season_id == 3344 && strcmp(sres[0].badge, "全100话") == 0);

    const char *vouch_js = "{\"code\":0,\"data\":{\"v_voucher\":\"voucher_123\"}}";
    CHECK_EQ_INT(bs_parse_search_type_json(vouch_js, BS_SEARCH_TYPE_VIDEO, sres, 4, &smore, serr, sizeof serr), -2);
    CHECK(strlen(serr) > 0);

    /* 11. AI 总结（data.code==0 与 data.code==-1）、在看人数、标签、动态 UP 列表 */
    BsAiSummary ai;
    const char *ai_ok = "{\"code\":0,\"data\":{\"code\":0,\"model_result\":{\"summary\":\"核心总结\",\"outline\":[{\"timestamp\":65,\"title\":\"第一章\"}]}}}";
    CHECK_EQ_INT(bs_parse_ai_conclusion_json(ai_ok, &ai), 0);
    CHECK_EQ_INT(ai.available, 1);
    CHECK_EQ_INT(strcmp(ai.summary, "核心总结"), 0);
    CHECK_EQ_INT(ai.outline_cnt, 1);
    CHECK_EQ_INT(ai.outlines[0].timestamp_s, 65);

    const char *ai_none = "{\"code\":0,\"data\":{\"code\":-1}}";
    CHECK_EQ_INT(bs_parse_ai_conclusion_json(ai_none, &ai), 0);
    CHECK_EQ_INT(ai.available, 0);

    char onl[32];
    CHECK_EQ_INT(bs_parse_online_total_json("{\"code\":0,\"data\":{\"total\":\"1.2万\"}}", onl, sizeof onl), 0);
    CHECK_EQ_INT(strcmp(onl, "1.2万"), 0);

    char tags[6][48];
    CHECK_EQ_INT(bs_parse_video_tags_json("{\"code\":0,\"data\":[{\"tag_name\":\"嵌入式\"},{\"tag_name\":\"C11\"}]}", tags, 6), 2);
    CHECK_EQ_INT(strcmp(tags[0], "嵌入式"), 0);

    BsDynUpItem dups[4];
    const char *du_js = "{\"code\":0,\"data\":{\"up_list\":{\"items\":[{\"mid\":5566,\"uname\":\"动态UP\",\"has_update\":true}]}}}";
    CHECK_EQ_INT(bs_parse_dyn_uplist_json(du_js, dups, 4), 1);
    CHECK(dups[0].mid == 5566 && dups[0].has_update == 1);

    const char *du_arr = "{\"code\":0,\"data\":{\"up_list\":[{\"mid\":7788,\"name\":\"数组UP\",\"has_update\":false}]}}";
    CHECK_EQ_INT(bs_parse_dyn_uplist_json(du_arr, dups, 4), 1);
    CHECK(dups[0].mid == 7788 && strcmp(dups[0].uname, "数组UP") == 0);

    /* 12. UP 主空间与关注列表 */
    BsSpaceInfo sp;
    memset(&sp, 0, sizeof sp);
    CHECK_EQ_INT(bs_parse_space_info_json("{\"code\":0,\"data\":{\"mid\":888,\"name\":\"测主\",\"sign\":\"签名\",\"level\":6,\"is_followed\":true}}", &sp), 0);
    CHECK_EQ_INT(bs_parse_space_stat_json("{\"code\":0,\"data\":{\"follower\":12345,\"following\":20}}", &sp), 0);
    CHECK(sp.mid == 888 && sp.fans == 12345 && sp.is_followed == 1);

    int fol = 0;
    CHECK_EQ_INT(bs_parse_up_relation_json("{\"code\":0,\"data\":{\"attribute\":2}}", &fol), 0);
    CHECK_EQ_INT(fol, 1);

    BsSpaceSeason seas[4];
    const char *sea_js = "{\"code\":0,\"data\":{\"items_lists\":{\"seasons_list\":[{\"meta\":{\"season_id\":77,\"name\":\"合集A\",\"total\":5}}],\"series_list\":[{\"meta\":{\"series_id\":88,\"name\":\"系列B\",\"total\":3}}]}}}";
    CHECK_EQ_INT(bs_parse_space_seasons_json(sea_js, seas, 4), 2);
    CHECK(seas[0].id == 77 && seas[0].is_series == 0);
    CHECK(seas[1].id == 88 && seas[1].is_series == 1);

    BsFollowingItem fws[4];
    int fmore = 0;
    CHECK_EQ_INT(bs_parse_followings_json("{\"code\":0,\"data\":{\"total\":25,\"list\":[{\"mid\":99,\"uname\":\"关注UP\",\"attribute\":2}]}}", 1, 20, fws, 4, &fmore), 1);
    CHECK(fmore == 1 && fws[0].mid == 99);

    /* 13. PGC 剧集、360P 播放地址、大会员受限文案与追番列表 */
    BsPgcSeason *pgc = (BsPgcSeason *)calloc(1, sizeof *pgc);
    CHECK(pgc != NULL);
    const char *pgc_js =
        "{\"code\":0,\"result\":{\"season_id\":28281,\"title\":\"测试番剧\",\"evaluate\":\"剧情简介\","
        "\"rating\":{\"score\":9.5},\"new_ep\":{\"index_show\":\"全12话\"},\"user_status\":{\"follow\":1},"
        "\"episodes\":[{\"id\":45678,\"aid\":111,\"cid\":222,\"bvid\":\"BV1PGC1\",\"title\":\"1\",\"long_title\":\"第一话\",\"duration\":1440000,\"status\":2}]}}";
    CHECK_EQ_INT(bs_parse_pgc_season_json(pgc_js, pgc), 0);
    CHECK(pgc->season_id == 28281 && pgc->is_followed == 1 && pgc->ep_cnt == 1);
    CHECK(pgc->eps[0].ep_id == 45678 && pgc->eps[0].dur_s == 1440);
    free(pgc);

    int64_t pgc_last_ms = 0;
    char pgc_err[128] = { 0 };
    const char *pgc_play_ok =
        "{\"code\":0,\"result\":{\"watch_progress\":{\"current_watch_progress\":42},"
        "\"video_info\":{\"timelength\":120000,\"dash\":{\"video\":[{\"id\":16,\"baseUrl\":\"https://pv.m4s\"}],\"audio\":[{\"id\":30216,\"baseUrl\":\"https://pa.m4s\"}]}}}}";
    CHECK_EQ_INT(bs_pgc_playurl_to_config(pgc_play_ok, 16, &cfg, &pgc_last_ms, pgc_err, sizeof pgc_err), 0);
    CHECK(pgc_last_ms == 42000 && strcmp(cfg.video_url, "https://pv.m4s") == 0);

    const char *pgc_vip = "{\"code\":0,\"result\":{\"not_playable_reason\":{\"message\":\"本集需大会员专享\"}}}";
    CHECK_EQ_INT(bs_pgc_playurl_to_config(pgc_vip, 16, &cfg, &pgc_last_ms, pgc_err, sizeof pgc_err), -2);
    CHECK_EQ_INT(strcmp(pgc_err, "本集需大会员专享"), 0);

    BsPgcFollowItem pfol[4];
    int pfmore = 0;
    const char *pfol_js = "{\"code\":0,\"data\":{\"total\":1,\"list\":[{\"season_id\":28281,\"title\":\"测试番剧\",\"season_type\":1,\"progress\":\"看到第2话\",\"new_ep\":{\"index_show\":\"更新至12话\"}}]}}";
    CHECK_EQ_INT(bs_parse_pgc_follow_list_json(pfol_js, 1, 20, pfol, 4, &pfmore), 1);
    CHECK(pfol[0].season_id == 28281 && strcmp(pfol[0].index_show, "更新至12话") == 0);

    /* 14. 防跨视频缓存串流：PlayConfig 严格绑定 (bvid, cid) 并在切视频时可清空 */
    PlayConfig cfg_a, cfg_out;
    memset(&cfg_a, 0, sizeof cfg_a);
    memset(&cfg_out, 0, sizeof cfg_out);
    snprintf(cfg_a.video_url, sizeof cfg_a.video_url, "https://v.bili/video_a.m4s");
    snprintf(cfg_a.audio_url, sizeof cfg_a.audio_url, "https://a.bili/audio_a.m4s");
    bs_play_set_last_config("BV1VIDEOAAA", 10001, &cfg_a);
    CHECK_EQ_INT(bs_play_last_config_for("BV1VIDEOAAA", 10001, &cfg_out), 0);
    CHECK_EQ_INT(strcmp(cfg_out.video_url, "https://v.bili/video_a.m4s"), 0);
    /* 不同视频 BV 或同视频不同分 P cid 必须严格拒绝，绝不返回视频 A 的流 */
    CHECK(bs_play_last_config_for("BV1VIDEOBBB", 20002, &cfg_out) != 0);
    CHECK(bs_play_last_config_for("BV1VIDEOAAA", 10002, &cfg_out) != 0);
    bs_play_clear_last_config();
    CHECK(bs_play_last_config_for("BV1VIDEOAAA", 10001, &cfg_out) != 0);
    CHECK(bs_play_last_config(&cfg_out) != 0);

    /* 15. v1.0.8: durl 复用流兜底、无音轨明确报错、最低 AVC 选流、番剧 redirect_url 与可读错误文案 */
    {
        const char *durl_js =
            "{\"code\":0,\"data\":{\"timelength\":45000,\"durl\":[{\"length\":45000,\"size\":987654,"
            "\"url\":\"https://cn-sh.bilivideo.com/v.mp4?k=1\\u0026e=2\",\"backup_url\":[\"https://bak.bilivideo.com/v.mp4\"]}]}}";
        CHECK_EQ_INT(bs_playurl_to_config(durl_js, 16, &cfg, err, sizeof err), BS_PLAY_OK);
        CHECK_EQ_INT(cfg.muxed, 1);
        CHECK_EQ_INT(cfg.has_video, 1);
        CHECK(cfg.dur_ms == 45000 && cfg.audio_size == 987654);
        CHECK_EQ_INT(strcmp(cfg.audio_url, "https://cn-sh.bilivideo.com/v.mp4?k=1&e=2"), 0);
        CHECK_EQ_INT(strcmp(cfg.video_url, "https://cn-sh.bilivideo.com/v.mp4?k=1&e=2"), 0);

        /* 无音轨（"audio":null）应返回 BS_PLAY_ERR_NO_AUDIO(-9) 而非越界误读 */
        const char *silent_js =
            "{\"code\":0,\"data\":{\"timelength\":30000,\"dash\":{"
            "\"video\":[{\"id\":16,\"codecs\":\"avc1.64001E\",\"baseUrl\":\"https://v.m4s\"}],"
            "\"audio\":null,\"dolby\":{\"audio\":[{\"baseUrl\":\"https://dolby.m4s\"}]}}}}";
        CHECK_EQ_INT(bs_playurl_to_config(silent_js, 16, &cfg, err, sizeof err), BS_PLAY_ERR_NO_AUDIO);

        /* 缺 360P(id=16) 时选最低可用 AVC(id=32)，避免误选数组首位 1080P(id=80) */
        const char *no360_js =
            "{\"code\":0,\"data\":{\"timelength\":60000,\"dash\":{"
            "\"video\":[{\"id\":80,\"codecs\":\"avc1.640028\",\"baseUrl\":\"https://v1080.m4s\"},"
            "{\"id\":64,\"codecs\":\"avc1.64001F\",\"baseUrl\":\"https://v720.m4s\"},"
            "{\"id\":32,\"codecs\":\"avc1.64001E\",\"baseUrl\":\"https://v480.m4s\"}],"
            "\"audio\":[{\"id\":30216,\"codecs\":\"mp4a.40.2\",\"baseUrl\":\"https://a.m4s\"}]}}}";
        CHECK_EQ_INT(bs_playurl_to_config(no360_js, 16, &cfg, err, sizeof err), BS_PLAY_OK);
        CHECK_EQ_INT(strcmp(cfg.video_url, "https://v480.m4s"), 0);

        /* 详情页 redirect_url 指向番剧 ep 应解析出 redirect_ep_id */
        BsVideoDetail *rdet = (BsVideoDetail *)calloc(1, sizeof *rdet);
        CHECK(rdet != NULL);
        const char *redir_js =
            "{\"code\":0,\"data\":{\"aid\":555,\"bvid\":\"BV1PGCREDIR\",\"cid\":666,"
            "\"title\":\"番剧跳转\",\"redirect_url\":\"https://www.bilibili.com/bangumi/play/ep778899\"}}";
        CHECK_EQ_INT(bs_parse_video_detail_json(redir_js, rdet), 0);
        CHECK(rdet->redirect_ep_id == 778899);
        free(rdet);

        char etxt[96] = { 0 };
        bs_play_error_text(BS_PLAY_ERR_HTTP_WAF, etxt, sizeof etxt);
        CHECK(strstr(etxt, "412") != NULL);
        bs_play_error_text(BS_PLAY_ERR_NET, etxt, sizeof etxt);
        CHECK(strstr(etxt, "Wi-Fi") != NULL);
        bs_play_error_text(BS_PLAY_ERR_NO_AUDIO, etxt, sizeof etxt);
        CHECK(strlen(etxt) > 0);
    }
}
