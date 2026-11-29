#ifndef BILI_SDK_API_ENDPOINTS_H
#define BILI_SDK_API_ENDPOINTS_H

/* 全部接口 URL 与 Referer 唯一出处（C-39） */
#define BS_REFERER_DEFAULT    "https://www.bilibili.com/"
#define BS_REFERER_SEARCH     "https://search.bilibili.com/"
#define BS_REFERER_SPACE_FMT  "https://space.bilibili.com/%lld/dynamic"
#define BS_USER_AGENT         "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"

#define BS_HTTPS_PREFIX       "https:"
#define BS_EP_NAV             "https://api.bilibili.com/x/web-interface/nav"
#define BS_EP_NAV_STAT        "https://api.bilibili.com/x/web-interface/nav/stat"
#define BS_EP_SPI             "https://api.bilibili.com/x/frontend/finger/spi"
#define BS_EP_BUVID_ACTIVATE  "https://api.bilibili.com/x/internal/gaia-gateway/ExClimbWuzhi"
#define BS_EP_VIDEOSHOT_FMT   "https://api.bilibili.com/x/player/videoshot?bvid=%s&cid=%lld&index=1"
#define BS_EP_QRCODE_GEN      "https://passport.bilibili.com/x/passport-login/web/qrcode/generate"
#define BS_EP_QRCODE_POLL_FMT "https://passport.bilibili.com/x/passport-login/web/qrcode/poll?qrcode_key=%s"
#define BS_EP_LOGOUT          "https://passport.bilibili.com/login/exit/v2"

/* 推荐 / 热门 / 榜单 / 动态 */
#define BS_EP_RECOMMEND_FMT   "https://api.bilibili.com/x/web-interface/wbi/index/top/feed/rcmd?%s"
#define BS_EP_HOT_FMT         "https://api.bilibili.com/x/web-interface/popular?ps=20&pn=%d"
#define BS_EP_RANKING_V2_FMT  "https://api.bilibili.com/x/web-interface/ranking/v2?%s"
#define BS_EP_WEEKLY_LIST_FMT "https://api.bilibili.com/x/web-interface/popular/series/list?%s"
#define BS_EP_WEEKLY_ONE_FMT  "https://api.bilibili.com/x/web-interface/popular/series/one?%s"
#define BS_EP_PRECIOUS_FMT    "https://api.bilibili.com/x/web-interface/popular/precious?%s"
#define BS_EP_DYN_FMT         "https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/all?type=%s&page=%d"
#define BS_EP_DYN_OFFSET_FMT  "https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/all?type=video&offset=%s"
#define BS_EP_DYN_HOST_FMT    "https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/all?host_mid=%lld&offset=%s"
#define BS_EP_DYN_PORTAL      "https://api.bilibili.com/x/polymer/web-dynamic/v1/portal?up_list_more=1&web_location=333.1365"
#define BS_EP_DYN_UPLIST      "https://api.bilibili.com/x/polymer/web-dynamic/v1/uplist?platform=web&web_location=333.1365"
#define BS_EP_BANGUMI_FMT     "https://api.bilibili.com/pgc/view/web/season?season_id=%lld"

/* 搜索与联想 */
#define BS_EP_SEARCH_FMT          "https://api.bilibili.com/x/web-interface/wbi/search/all/v2?%s"
#define BS_EP_SEARCH_TYPE_FMT     "https://api.bilibili.com/x/web-interface/wbi/search/type?%s"
#define BS_EP_SEARCH_TRENDING_FMT "https://api.bilibili.com/x/v2/search/trending/ranking?limit=%d"
#define BS_EP_SEARCH_DEFAULT_FMT  "https://api.bilibili.com/x/web-interface/wbi/search/default?%s"
#define BS_EP_SEARCH_SUGGEST_FMT  "https://api.bilibili.com/x/web-interface/suggest?%s"
#define BS_EP_SEARCH_SUGGEST_FB_FMT "https://s.search.bilibili.com/main/suggest?term=%s&main_ver=v1"

/* 播放与辅助 */
#define BS_EP_VIEW_FMT        "https://api.bilibili.com/x/web-interface/view?bvid=%s"
#define BS_EP_VIEW_AID_FMT    "https://api.bilibili.com/x/web-interface/view?aid=%lld"
#define BS_EP_VIEW_WBI_FMT    "https://api.bilibili.com/x/web-interface/wbi/view?%s"
#define BS_EP_PAGELIST_FMT    "https://api.bilibili.com/x/player/pagelist?bvid=%s"
#define BS_EP_PLAYURL_FMT     "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&qn=%d&fnval=16&fourk=0"
#define BS_EP_PLAYURL_WBI_FMT "https://api.bilibili.com/x/player/wbi/playurl?%s"
#define BS_EP_PLAYINFO_WBI_FMT "https://api.bilibili.com/x/player/wbi/v2?%s"
#define BS_EP_RELATED_FMT     "https://api.bilibili.com/x/web-interface/archive/related?bvid=%s"
#define BS_EP_AI_CONCLUSION_FMT "https://api.bilibili.com/x/web-interface/view/conclusion/get?%s"
#define BS_EP_ONLINE_TOTAL_FMT "https://api.bilibili.com/x/player/online/total?bvid=%s&cid=%lld"
#define BS_EP_VIDEO_TAGS_FMT  "https://api.bilibili.com/x/web-interface/view/detail/tag?bvid=%s&cid=%lld"

/* 互动与个人中心 */
#define BS_EP_RELATION_FMT    "https://api.bilibili.com/x/web-interface/archive/relation?aid=%lld&bvid=%s"
#define BS_EP_LIKE_WEB        "https://api.bilibili.com/x/web-interface/archive/like"
#define BS_EP_COIN_WEB        "https://api.bilibili.com/x/web-interface/coin/add"
#define BS_EP_TRIPLE          "https://api.bilibili.com/x/web-interface/archive/like/triple"
#define BS_EP_FAV_ADD         "https://api.bilibili.com/x/v3/fav/resource/deal"
#define BS_EP_FAV_BATCH_DEAL  "https://api.bilibili.com/x/v3/fav/resource/batch-deal"
#define BS_EP_FAV_FOLDERS_ALL_FMT   "https://api.bilibili.com/x/v3/fav/folder/created/list-all?up_mid=%lld&type=2&rid=%lld"
#define BS_EP_FAV_RESOURCE_LIST_FMT "https://api.bilibili.com/x/v3/fav/resource/list?media_id=%lld&pn=%d&ps=%d&order=mtime&type=0&tid=0&platform=web"

#define BS_EP_HISTORY_CURSOR_FMT "https://api.bilibili.com/x/web-interface/history/cursor?type=archive&ps=%d&max=%lld&view_at=%lld"
#define BS_EP_TOVIEW_WBI_FMT     "https://api.bilibili.com/x/v2/history/toview/web?%s"
#define BS_EP_TOVIEW_ADD         "https://api.bilibili.com/x/v2/history/toview/add"
#define BS_EP_TOVIEW_DEL         "https://api.bilibili.com/x/v2/history/toview/del"
#define BS_EP_TOVIEW_DELS        "https://api.bilibili.com/x/v2/history/toview/v2/dels"

/* UP 主空间与关注关系 */
#define BS_EP_SPACE_INFO_FMT        "https://api.bilibili.com/x/space/wbi/acc/info?%s"
#define BS_EP_SPACE_STAT_FMT        "https://api.bilibili.com/x/relation/stat?vmid=%lld"
#define BS_EP_SPACE_ARCS_FMT        "https://api.bilibili.com/x/space/wbi/arc/search?%s"
#define BS_EP_SPACE_SEASONS_FMT     "https://api.bilibili.com/x/polymer/web-space/seasons_series_list?mid=%lld&page_num=%d&page_size=10"
#define BS_EP_SPACE_SEASON_ARCS_FMT "https://api.bilibili.com/x/polymer/web-space/seasons_archives_list?mid=%lld&season_id=%lld&sort_reverse=false&page_size=30&page_num=%d&web_location=333.1387"
#define BS_EP_SPACE_SERIES_ARCS_FMT "https://api.bilibili.com/x/series/archives?mid=%lld&series_id=%lld&only_normal=true&sort=desc&pn=%d&ps=30&web_location=333.1387"
#define BS_EP_RELATION_GET_FMT      "https://api.bilibili.com/x/relation?fid=%lld"
#define BS_EP_RELATION_MODIFY       "https://api.bilibili.com/x/relation/modify"
#define BS_EP_FOLLOWINGS_FMT        "https://api.bilibili.com/x/relation/followings?vmid=%lld&pn=%d&ps=%d&order_type=attention"

/* 轻量 PGC（番剧 / 影视） */
#define BS_EP_PGC_SEASON_SID_FMT    "https://api.bilibili.com/pgc/view/web/season?season_id=%lld"
#define BS_EP_PGC_SEASON_EP_FMT     "https://api.bilibili.com/pgc/view/web/season?ep_id=%lld"
#define BS_EP_PGC_PLAYURL_WBI_FMT   "https://api.bilibili.com/pgc/player/web/v2/playurl?%s"
#define BS_EP_PGC_PLAYVIEW_FMT      "https://api.bilibili.com/ogv/player/playview?%s"
#define BS_EP_PGC_USER_STATUS_FMT   "https://api.bilibili.com/pgc/view/web/season/user/status?season_id=%lld"
#define BS_EP_PGC_FOLLOW_ADD        "https://api.bilibili.com/pgc/web/follow/add"
#define BS_EP_PGC_FOLLOW_DEL        "https://api.bilibili.com/pgc/web/follow/del"
#define BS_EP_PGC_FOLLOW_LIST_FMT   "https://api.bilibili.com/x/space/bangumi/follow/list?vmid=%lld&type=%d&pn=%d&ps=%d"

/* 评论 / 弹幕 / 心跳 */
#define BS_EP_REPLY_FMT       "https://api.bilibili.com/x/v2/reply?type=1&oid=%lld&root=%lld&sort=2"
#define BS_EP_REPLY_PAGE_FMT  "https://api.bilibili.com/x/v2/reply?type=1&oid=%lld&pn=%d&ps=%d&sort=%d"
#define BS_EP_REPLY_MAIN_FMT  "https://api.bilibili.com/x/v2/reply/main?type=1&oid=%lld&mode=%d&next=%d&ps=%d"
#define BS_EP_REPLY_SUB_FMT   "https://api.bilibili.com/x/v2/reply/reply?type=1&oid=%lld&root=%lld&pn=%d&ps=%d&sort=1"
#define BS_EP_DM_SEG_FMT      "https://api.bilibili.com/x/v2/dm/web/seg.so?type=1&oid=%lld&segment_index=%d"
#define BS_EP_HEARTBEAT       "https://api.bilibili.com/x/click-interface/web/heartbeat"

#endif /* BILI_SDK_API_ENDPOINTS_H */
