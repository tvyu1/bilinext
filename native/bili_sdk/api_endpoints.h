#ifndef BILI_SDK_API_ENDPOINTS_H
#define BILI_SDK_API_ENDPOINTS_H

/* 全部接口 URL 与 Referer 唯一出处（C-39） */
#define BS_REFERER_DEFAULT    "https://www.bilibili.com/"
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

#define BS_EP_RECOMMEND_FMT   "https://api.bilibili.com/x/web-interface/wbi/index/top/feed/rcmd?%s"
#define BS_EP_HOT_FMT         "https://api.bilibili.com/x/web-interface/popular?ps=20&pn=%d"
#define BS_EP_DYN_FMT         "https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/all?type=%s&page=%d"
#define BS_EP_BANGUMI_FMT     "https://api.bilibili.com/pgc/view/web/season?season_id=%lld"
#define BS_EP_SEARCH_FMT      "https://api.bilibili.com/x/web-interface/wbi/search/all/v2?%s"

#define BS_EP_VIEW_FMT        "https://api.bilibili.com/x/web-interface/view?bvid=%s"
#define BS_EP_VIEW_WBI_FMT    "https://api.bilibili.com/x/web-interface/wbi/view?%s"
#define BS_EP_PAGELIST_FMT    "https://api.bilibili.com/x/player/pagelist?bvid=%s"
#define BS_EP_PLAYURL_FMT     "https://api.bilibili.com/x/player/playurl?bvid=%s&cid=%lld&qn=%d&fnval=16&fourk=0"
#define BS_EP_PLAYURL_WBI_FMT "https://api.bilibili.com/x/player/wbi/playurl?%s"
#define BS_EP_PLAYINFO_WBI_FMT "https://api.bilibili.com/x/player/wbi/v2?%s"
#define BS_EP_RELATED_FMT     "https://api.bilibili.com/x/web-interface/archive/related?bvid=%s"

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

#define BS_EP_REPLY_FMT       "https://api.bilibili.com/x/v2/reply?type=1&oid=%lld&root=%lld&sort=2"
#define BS_EP_REPLY_PAGE_FMT  "https://api.bilibili.com/x/v2/reply?type=1&oid=%lld&pn=%d&ps=%d&sort=%d"
#define BS_EP_REPLY_MAIN_FMT  "https://api.bilibili.com/x/v2/reply/main?type=1&oid=%lld&mode=%d&next=%d&ps=%d"
#define BS_EP_REPLY_SUB_FMT   "https://api.bilibili.com/x/v2/reply/reply?type=1&oid=%lld&root=%lld&pn=%d&ps=%d&sort=1"
#define BS_EP_DM_SEG_FMT      "https://api.bilibili.com/x/v2/dm/web/seg.so?type=1&oid=%lld&segment_index=%d"
#define BS_EP_HEARTBEAT       "https://api.bilibili.com/x/click-interface/web/heartbeat"

#endif /* BILI_SDK_API_ENDPOINTS_H */
