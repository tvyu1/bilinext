#include "ui_lvgl/app_controller.h"

#ifdef HOST_TEST

void app_ctrl_start(void) {}
void app_ctrl_stop(void) {}
void app_ctrl_tick(void) {}
void app_ctrl_load_tab(int tab) { (void)tab; }
void app_ctrl_refresh_tab(void) {}
void app_ctrl_load_more_home(void) {}
void app_ctrl_set_hot_sub(int sub) { (void)sub; }
void app_ctrl_set_dyn_up(int64_t mid) { (void)mid; }
void app_ctrl_home_viewport_changed(int vis_first, int vis_last) { (void)vis_first; (void)vis_last; }
void app_ctrl_open_video(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)dur_s;
}
void app_ctrl_open_video_at(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s, int64_t start_ms)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)dur_s; (void)start_ms;
}
void app_ctrl_open_video_by_aid(int64_t aid) { (void)aid; }
void app_ctrl_open_pgc(int64_t season_id, int64_t ep_id, const char *title)
{
    (void)season_id; (void)ep_id; (void)title;
}
void app_ctrl_open_offline_video(const char *bvid, int64_t cid, const char *title, const char *up, int64_t dur_ms)
{
    (void)bvid; (void)cid; (void)title; (void)up; (void)dur_ms;
}
void app_ctrl_set_play_queue(const AppQueueItem *items, int n, int cur_idx, int kind)
{
    (void)items; (void)n; (void)cur_idx; (void)kind;
}
void app_ctrl_search(const char *keyword) { (void)keyword; }
void app_ctrl_search_init(void) {}
void app_ctrl_search_enter_fresh(void) {}
void app_ctrl_search_back_discovery(void) {}
void app_ctrl_search_set_kind(int kind) { (void)kind; }
void app_ctrl_search_cycle_sort(void) {}
void app_ctrl_search_load_more(void) {}
void app_ctrl_search_reset_hot(void) {}
void app_ctrl_search_tag(const char *tag) { (void)tag; }
void app_ctrl_search_history_remove(int idx) { (void)idx; }
void app_ctrl_search_history_clear(void) {}
void app_ctrl_search_viewport_changed(int vis_first, int vis_last) { (void)vis_first; (void)vis_last; }
void app_ctrl_cycle_speed(void) {}
void app_ctrl_set_temp_speed(float sp) { (void)sp; }
float app_ctrl_speed(void) { return 1.0f; }
void app_ctrl_toggle_danmaku(void) {}
int app_ctrl_danmaku_on(void) { return 1; }
void app_ctrl_enter_podcast(void) {}
void app_ctrl_triple(void) {}
void app_ctrl_toggle_like(void) {}
void app_ctrl_coin(void) {}
void app_ctrl_toview_add(void) {}
void app_ctrl_load_fav_folders(void) {}
void app_ctrl_fav_toggle(int64_t media_id, int add) { (void)media_id; (void)add; }
void app_ctrl_select_part(int idx) { (void)idx; }
void app_ctrl_open_related(int idx) { (void)idx; }
void app_ctrl_comments_set_sort(int sort_hot) { (void)sort_hot; }
void app_ctrl_comments_load_more(void) {}
void app_ctrl_comments_open_sub(int64_t rpid) { (void)rpid; }
void app_ctrl_comments_back_root(void) {}
void app_ctrl_cycle_dm_opacity(void) {}
void app_ctrl_cycle_dm_tracks(void) {}
void app_ctrl_cycle_dm_speed(void) {}
void app_ctrl_cycle_dm_font(void) {}
void app_ctrl_cycle_loop_mode(void) {}
void app_ctrl_cycle_subtitle(void) {}
void app_ctrl_seek_ms(int64_t pos_ms) { (void)pos_ms; }
void app_ctrl_toggle_follow_up(void) {}
void app_ctrl_toggle_pgc_follow(void) {}
void app_ctrl_open_current_up(void) {}
void app_ctrl_open_space(int64_t mid, const char *name) { (void)mid; (void)name; }
void app_ctrl_space_load_more_arcs(void) {}
void app_ctrl_space_load_seasons(void) {}
void app_ctrl_space_open_season(int64_t id, int is_series, const char *name)
{
    (void)id; (void)is_series; (void)name;
}
void app_ctrl_space_play_season_archive(int idx) { (void)idx; }
void app_ctrl_space_toggle_follow(void) {}
void app_ctrl_cache_current(void) {}
void app_ctrl_cache_enqueue_all_parts(void) {}
void app_ctrl_cache_resume_item(const char *bvid, int64_t cid, const char *title, const char *up)
{
    (void)bvid; (void)cid; (void)title; (void)up;
}
int app_ctrl_clear_all_cache(void) { return -1; }
int64_t app_ctrl_cycle_cache_quota(void) { return 500LL * 1024LL * 1024LL; }
void app_ctrl_on_stop_video(void) {}
void app_ctrl_on_app_hide(int prev_ls_state) { (void)prev_ls_state; }
void app_ctrl_on_app_show(void) {}
int app_ctrl_resume_if_stopped(void) { return 0; }
int app_ctrl_is_cached(void) { return 0; }
int app_ctrl_is_tripled(void) { return 0; }
void app_ctrl_get_prefs(AppPrefs *out) { if (out) app_prefs_defaults(out); }
void app_ctrl_cycle_default_cinema_mode(void) {}
void app_ctrl_cycle_default_speed(void) {}
void app_ctrl_toggle_default_danmaku(void) {}
int app_ctrl_clear_progress(void) { return 0; }
int app_ctrl_dislike_video(const char *bvid) { (void)bvid; return 0; }
int app_ctrl_dislike_up(const char *up) { (void)up; return 0; }
int app_ctrl_dislike_count(int *out_bvids, int *out_ups)
{
    if (out_bvids) *out_bvids = 0;
    if (out_ups) *out_ups = 0;
    return 0;
}
void app_ctrl_dislike_clear(void) {}
void app_ctrl_open_cookie_ime(void) {}

#else

#include "ui_lvgl/pages.h"
#include "ui_lvgl/page_player.h"
#include "ui_lvgl/page_search.h"
#include "ui_lvgl/page_login.h"
#include "ui_lvgl/page_podcast.h"
#include "ui_lvgl/page_space.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/sprite_preview.h"
#include "ui_lvgl/theme.h"
#include "bili_sdk/api_endpoints.h"
#include "bili_sdk/api_feed.h"
#include "bili_sdk/api_interact.h"
#include "bili_sdk/api_player.h"
#include "bili_sdk/api_search.h"
#include "bili_sdk/search_history.h"
#include "bili_sdk/dislike_store.h"
#include "bili_sdk/api_space.h"
#include "bili_sdk/api_pgc.h"
#include "bili_sdk/auth_qr.h"
#include "bili_sdk/cache_play.h"
#include "bili_sdk/cache_store.h"
#include "bili_sdk/http.h"
#include "bili_sdk/image_url.h"
#include "bili_sdk/wbi.h"
#include "player/audio_out.h"
#include "player/danmaku.h"
#include "player/subtitle.h"
#include "player/demux.h"
#include "player/video_decode.h"
#include "player/viewport.h"
#include "bridge/action_queue.h"
#include "bridge/lifecycle.h"
#include "common/app_prefs.h"
#include "common/json_lite.h"
#include "common/log_util.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define APP_MAX_ITEMS   48
#define APP_MAX_REL     12
#define APP_MAX_CMT     36
#define APP_MAX_QUEUE   256
#define APP_MAX_PROG    32
#define APP_MAX_CACHE_Q 32
#define APP_DM_CFG_PATH      "/userdisk/bilipen/dm_cfg.json"
#define APP_PREFS_PATH       "/userdisk/bilipen/app_cfg.json"
#define APP_DISLIKE_PATH     "/userdisk/bilipen/disliked.json"
#define APP_PROG_PATH        "/userdisk/bilipen/progress.json"
#define APP_SEARCH_HIST_PATH "/userdisk/bilipen/search_history.json"

typedef struct {
    long long cid;
    char bvid[32];
    char title[192];
    char cover[256];
    char up[64];
    int dur_s;
    int tab;
} AppVideoItem;

typedef struct {
    uint8_t *bgra;
    int w;
    int h;
    uint32_t accent;
    uint32_t gen;
    int ready;
    int delivered;
} CoverSlot;

static pthread_mutex_t g_app_mu = PTHREAD_MUTEX_INITIALIZER;
static AppVideoItem g_feed_items[APP_MAX_ITEMS];
static HomeItem g_home_view[APP_MAX_ITEMS];
static int g_feed_cnt = 0;
static int g_feed_tab = 0;
static int g_feed_dirty = 0;
static int g_feed_err_dirty = 0;
static char g_feed_err[96] = { 0 };
static uint32_t g_feed_gen = 0;
static int g_feed_append_dirty = 0;
static int g_feed_append_start = 0;
static int g_feed_has_more = 1;
static int g_hot_sub = HOT_SUB_POPULAR;
static int64_t g_dyn_host_mid = 0;
static char g_dyn_offset[96] = { 0 };
static BsDynUpItem g_dyn_ups[24];
static int g_dyn_up_cnt = 0;
static int g_dyn_up_dirty = 0;

static CoverSlot g_cov_slots[APP_MAX_ITEMS];
static pthread_t g_cov_th;
static int g_cov_th_active = 0;
static uint32_t g_cov_gen = 0;        /* worker 取消令牌（中断下载） */
static uint32_t g_cov_feed_gen = 1;   /* 列表会话代际（仅全量刷新/清槽递增，append 不作废已有封面） */
static int g_cov_quit = 0;
static int g_cov_pending = 0;

/* 搜索页状态 */
static BsSearchTerm g_search_hot[12];
static int g_search_hot_cnt = 0;
static BsSearchTerm g_search_def;
static int g_search_init_dirty = 0;
static BsSearchTerm g_search_sug[12];
static int g_search_sug_cnt = 0;
static int g_search_sug_dirty = 0;

static SearchHistory g_search_hist;
static int g_search_hist_loaded = 0;
static int g_search_hist_dirty = 0;

static BsSearchResultItem g_search_res[20];
static BsSearchResultItem g_search_all_res[PG_SEARCH_MAX_RES];
static int g_search_all_cnt = 0;
static int g_search_res_cnt = 0;
static int g_search_res_append = 0;
static int g_search_res_more = 0;
static int g_search_batch_start = 0;
static int g_search_has_session = 0;
static int g_search_restore_dirty = 0;
static char g_search_err[64] = { 0 };
static int g_search_dirty = 0;
static int g_search_kind = BS_SEARCH_TYPE_VIDEO;
static int g_search_sort = 0;
static int g_search_page = 1;
static pthread_t g_search_init_th;
static int g_search_init_th_active = 0;

static CoverSlot g_search_cov_slots[PG_SEARCH_MAX_RES];
static pthread_t g_search_cov_th;
static int g_search_cov_th_active = 0;
static uint32_t g_search_cov_gen = 0;       /* worker 取消令牌 */
static uint32_t g_search_cov_feed_gen = 1;  /* 搜索结果代际（仅新搜索/清槽递增，翻页追加不作废前页） */
static int g_search_cov_quit = 0;
static int g_search_cov_pending = 0;

static int g_player_dirty = 0;
static char g_pl_title[192] = { 0 };
static char g_pl_up[64] = { 0 };
static int64_t g_pl_up_mid = 0;
static char g_pl_status[96] = { 0 };
static int64_t g_pl_dur_ms = 0;
static int g_resume_pending = 0;
static int64_t g_resume_pos_ms = 0;
static int g_resume_was_paused = 0;
static float g_resume_speed = 1.0f;

static PlayerComment g_comments[APP_MAX_CMT];
static int g_comments_cnt = 0;
static int g_comments_dirty = 0;
static int g_comments_loaded = 0;
static int g_cmt_sort_hot = 1;
static int g_cmt_page = 1;
static int g_cmt_has_more = 1;
static int g_cmt_sub_mode = 0;
static int64_t g_cmt_sub_root = 0;
static int g_cmt_sub_total = 0;

static PlayerListEntry g_parts[BS_PGC_MAX_EPS];
static int g_part_cnt = 0;
static int g_part_idx = 0;
static int g_parts_dirty = 0;

static PlayerListEntry g_related[APP_MAX_REL];
static int g_related_cnt = 0;
static int g_related_dirty = 0;

static BsFavFolder g_fav_folders[24];
static int g_fav_cnt = 0;
static int g_fav_dirty = 0;

static int g_rel_like = 0;
static int g_rel_coin = 0;
static int g_rel_fav = 0;
static int g_rel_toview = 0;
static int g_rel_follow = 0;
static int g_interact_dirty = 0;
static int g_follow_dirty = 0;
static int g_dm_settings_dirty = 0;
static int g_loop_mode = 0; /* 0=顺序连播 1=单曲循环 2=播完停止 */

/* 播放辅助：AI 总结、简介、标签、在看人数、多轨字幕 */
static char g_aux_desc[512] = { 0 };
static BsAiSummary g_aux_ai;
static char g_aux_tags[12][48];
static int g_aux_tag_cnt = 0;
static int g_aux_dirty = 0;

static BsSubtitleTrack g_sub_tracks[BS_MAX_SUBTITLES];
static int g_sub_track_cnt = 0;
static int g_sub_track_idx = -1;
static int g_sub_pref_on = 0;
static int g_sub_dirty = 0;
static pthread_t g_sub_th;
static int g_sub_th_active = 0;

/* PGC 模式状态 */
static int g_open_is_pgc = 0;
static int64_t g_open_season_id = 0;
static int64_t g_open_ep_id = 0;
static BsPgcSeason g_pgc_season;
static int g_pgc_dirty = 0;
static int g_pgc_followed = 0;
static char g_pgc_badge[48] = { 0 };

/* UP 主空间状态 */
static int64_t g_sp_mid = 0;
static BsSpaceInfo g_sp_info;
static int g_sp_info_dirty = 0;
static uint8_t *g_sp_av_px = NULL;
static int g_sp_av_w = 0;
static int g_sp_av_h = 0;
static int g_sp_av_dirty = 0;
static BsSpaceArchive g_sp_arcs[24];
static int g_sp_arc_cnt = 0;
static int g_sp_arc_page = 1;
static int g_sp_arc_more = 0;
static int g_sp_arc_append = 0;
static char g_sp_arc_err[64] = { 0 };
static int g_sp_arc_dirty = 0;
static BsSpaceSeason g_sp_seasons[20];
static int g_sp_season_cnt = 0;
static char g_sp_season_err[64] = { 0 };
static int g_sp_season_dirty = 0;
static BsSpaceArchive g_sp_sarcs[40];
static int g_sp_sarc_cnt = 0;
static char g_sp_sarc_title[128] = { 0 };
static char g_sp_sarc_err[64] = { 0 };
static int g_sp_sarc_dirty = 0;
static uint32_t g_sp_gen = 0;
static pthread_t g_sp_th;
static int g_sp_th_active = 0;
static pthread_t g_sp_sub_th;
static int g_sp_sub_th_active = 0;

static AppQueueItem g_queue[APP_MAX_QUEUE];
static int g_queue_cnt = 0;
static int g_queue_idx = 0;
static int g_queue_kind = 0;

typedef struct {
    char bvid[32];
    int64_t cid;
    int64_t pos_ms;
} ProgEntry;
static ProgEntry g_prog_cache[APP_MAX_PROG];
static int g_prog_cnt = 0;

static const float k_speeds[5] = { 1.0f, 1.25f, 1.5f, 2.0f, 0.75f };
static int g_speed_idx = 0;
static int g_buvid_checked = 0;
static AppPrefs g_prefs;
static DislikeStore g_dislikes;

static pthread_t g_feed_th;
static int g_feed_th_active = 0;
static int g_feed_running = 0;
static int g_feed_req_tab = 0;
static int g_feed_req_page = 1;
static int g_feed_page[3] = { 1, 1, 1 };

static pthread_t g_search_th;
static int g_search_th_active = 0;
static char g_search_kw[128] = { 0 };

static pthread_t g_play_th;
static int g_play_th_active = 0;
static char g_open_bvid[32] = { 0 };
static int64_t g_open_cid = 0;
static int64_t g_open_aid = 0;
static int64_t g_open_start_ms = 0;
static int g_open_offline = 0;
static int g_is_offline_play = 0;
static int g_triple_state = 0;
static int g_cache_state = 0; /* 0=未缓存 1=缓存中 2=已缓存 */
static int cache_is_active_or_queued(const char *bvid, int64_t cid);
static int g_pl_err_shown = 0;
static int g_eof_handled = 0;
static uint32_t g_play_gen = 0;

static uint64_t g_dm_loaded_mask = 0;
static int g_dm_last_seg = 1;
static int g_dm_loading = 0;
static pthread_t g_dm_th;
static int g_dm_th_active = 0;

static char *g_vs_json = NULL;
static uint8_t *g_vs_jpg = NULL;
static size_t g_vs_jpg_len = 0;
static int g_vs_dirty = 0;

static pthread_t g_tri_th;
static int g_tri_th_active = 0;
static pthread_t g_cmt_th;
static int g_cmt_th_active = 0;
static pthread_t g_fav_th;
static int g_fav_th_active = 0;
static pthread_t g_hb_th;
static int g_hb_th_active = 0;
static int g_hb_running = 0;

static uint32_t g_last_prog_ms = 0;
static uint32_t g_last_hb_ms = 0;

static void app_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static int hex_v(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int write_utf8(char *out, int cap, unsigned cp)
{
    if (cp < 0x80u && cap >= 1) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800u && cap >= 2) {
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp <= 0xFFFFu && cap >= 3) {
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    return 0;
}

static void strip_em_tags(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (*r == '<') {
            const char *gt = strchr(r, '>');
            if (gt) {
                r = (char *)(gt + 1);
                continue;
            }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

static int extract_str_span(const char *s, const char *end, const char *key, char *out, int cap)
{
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(s, pat);
    if (!p || p >= end) return -1;
    p += strlen(pat);
    while (p < end && (*p == ' ' || *p == '\t' || *p == ':')) p++;
    if (p >= end || *p != '"') return -1;
    p++;
    int i = 0;
    while (p < end && *p != '"' && i < cap - 4) {
        if (p[0] == '\\' && p + 1 < end) {
            if (p[1] == 'n' || p[1] == 'r') {
                out[i++] = ' ';
                p += 2;
                continue;
            }
            if (p[1] == 'u' && p + 5 < end) {
                int d0 = hex_v(p[2]), d1 = hex_v(p[3]), d2 = hex_v(p[4]), d3 = hex_v(p[5]);
                if (d0 >= 0 && d1 >= 0 && d2 >= 0 && d3 >= 0) {
                    unsigned cp = (unsigned)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
                    int n = write_utf8(out + i, cap - 1 - i, cp);
                    if (n > 0) i += n;
                    p += 6;
                    continue;
                }
            }
            p++;
        }
        out[i++] = *p++;
    }
    out[i] = '\0';
    strip_em_tags(out);
    return (i > 0) ? 0 : -1;
}

static int extract_int_span(const char *s, const char *end, const char *key, int64_t *out)
{
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(s, pat);
    if (!p || p >= end) return -1;
    p += strlen(pat);
    while (p < end && (*p == ' ' || *p == '\t' || *p == ':')) p++;
    if (p >= end) return -1;
    if (*p == '"') {
        int m = 0, sec = 0;
        if (sscanf(p + 1, "%d:%d", &m, &sec) == 2) {
            *out = (int64_t)m * 60 + sec;
            return 0;
        }
        return -1;
    }
    char *ep = NULL;
    long long v = strtoll(p, &ep, 10);
    if (ep == p) return -1;
    *out = (int64_t)v;
    return 0;
}

static const char *find_enclosing_obj(const char *root, const char *pos, const char **out_end)
{
    const char *l = pos;
    int depth = 0;
    while (l > root) {
        l--;
        if (*l == '}') depth++;
        else if (*l == '{') {
            if (depth == 0) break;
            depth--;
        }
    }
    if (*l != '{') return NULL;
    depth = 0;
    int in_str = 0;
    for (const char *p = l; *p; ++p) {
        if (in_str) {
            if (*p == '\\' && p[1]) { ++p; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '{') depth++;
        else if (*p == '}') {
            if (--depth == 0) {
                *out_end = p;
                return l;
            }
        }
    }
    return NULL;
}

static int parse_video_list(const char *json, int tab, AppVideoItem *out, int max_n)
{
    if (!json || !out || max_n <= 0) return 0;
    int cnt = 0;
    const char *cur = json;
    while (cnt < max_n) {
        const char *bv = strstr(cur, "\"bvid\"");
        if (!bv) break;
        const char *obj_end = NULL;
        const char *obj = find_enclosing_obj(json, bv, &obj_end);
        if (!obj || !obj_end || obj_end <= bv) {
            cur = bv + 6;
            continue;
        }
        AppVideoItem it;
        memset(&it, 0, sizeof it);
        it.tab = tab;
        if (extract_str_span(bv, obj_end, "bvid", it.bvid, sizeof it.bvid) == 0 &&
            strncmp(it.bvid, "BV", 2) == 0 &&
            extract_str_span(obj, obj_end, "title", it.title, sizeof it.title) == 0) {
            int dup = 0;
            for (int j = 0; j < cnt; ++j) {
                if (strcmp(out[j].bvid, it.bvid) == 0) { dup = 1; break; }
            }
            if (!dup) {
                int64_t v = 0;
                if (extract_int_span(obj, obj_end, "cid", &v) == 0) it.cid = v;
                if (extract_int_span(obj, obj_end, "duration", &v) == 0 && v > 0) {
                    it.dur_s = (int)v;
                } else {
                    char dt[24] = { 0 };
                    if (extract_str_span(obj, obj_end, "duration_text", dt, sizeof dt) == 0 && dt[0]) {
                        int tot = 0, cur_d = 0;
                        for (const char *dp = dt; *dp; ++dp) {
                            if (*dp >= '0' && *dp <= '9') cur_d = cur_d * 10 + (*dp - '0');
                            else if (*dp == ':') { tot = (tot + cur_d) * 60; cur_d = 0; }
                        }
                        it.dur_s = tot + cur_d;
                    }
                }
                if (extract_str_span(obj, obj_end, "name", it.up, sizeof it.up) != 0) {
                    if (extract_str_span(obj, obj_end, "author", it.up, sizeof it.up) != 0) {
                        snprintf(it.up, sizeof it.up, "UP主");
                    }
                }
                if (extract_str_span(obj, obj_end, "pic", it.cover, sizeof it.cover) != 0) {
                    extract_str_span(obj, obj_end, "cover", it.cover, sizeof it.cover);
                }
                out[cnt++] = it;
            }
        }
        cur = (obj_end > bv) ? (obj_end + 1) : (bv + 6);
    }
    return cnt;
}

static int parse_comments_json(const char *json, PlayerComment *out, int max_n)
{
    if (!json || !out || max_n <= 0) return 0;
    const char *arr = strstr(json, "\"replies\"");
    if (!arr) return 0;
    const char *cur = arr;
    int cnt = 0;
    while (cnt < max_n) {
        const char *rp = strstr(cur, "\"rpid\"");
        if (!rp) break;
        const char *obj_end = NULL;
        const char *obj = find_enclosing_obj(arr, rp, &obj_end);
        if (!obj || !obj_end || obj_end <= rp) {
            cur = rp + 6;
            continue;
        }
        const char *csec = strstr(obj, "\"content\"");
        const char *msec = strstr(obj, "\"member\"");
        if (csec && csec < obj_end && msec && msec < obj_end) {
            PlayerComment c;
            memset(&c, 0, sizeof c);
            int64_t rpid = 0, lk = 0, rc = 0;
            extract_int_span(obj, obj_end, "rpid", &rpid);
            extract_int_span(obj, obj_end, "rcount", &rc);
            if (rc <= 0) extract_int_span(obj, obj_end, "count", &rc);
            c.rpid = rpid;
            c.rcount = rc > 0 ? (int)rc : 0;
            if (extract_str_span(csec, obj_end, "message", c.text, sizeof c.text) == 0 && c.text[0]) {
                if (extract_str_span(msec, obj_end, "uname", c.user, sizeof c.user) != 0) {
                    snprintf(c.user, sizeof c.user, "观众");
                }
                if (extract_int_span(obj, obj_end, "like", &lk) == 0 && lk > 0) {
                    c.like = (int)lk;
                }
                out[cnt++] = c;
            }
        }
        cur = (obj_end > rp) ? (obj_end + 1) : (rp + 6);
    }
    return cnt;
}

static void load_local_progress(void)
{
    FILE *f = fopen(APP_PROG_PATH, "rb");
    if (!f) return;
    char *buf = (char *)calloc(4096, 1);
    if (!buf) { fclose(f); return; }
    size_t n = fread(buf, 1, 4095, f);
    fclose(f);
    buf[n] = '\0';

    pthread_mutex_lock(&g_app_mu);
    g_prog_cnt = 0;
    const char *cur = buf;
    while (g_prog_cnt < APP_MAX_PROG) {
        const char *obj = strchr(cur, '{');
        if (!obj) break;
        const char *end = strchr(obj, '}');
        if (!end) break;
        ProgEntry pe;
        memset(&pe, 0, sizeof pe);
        if (extract_str_span(obj, end, "b", pe.bvid, sizeof pe.bvid) == 0 &&
            extract_int_span(obj, end, "c", &pe.cid) == 0 &&
            extract_int_span(obj, end, "p", &pe.pos_ms) == 0 && pe.pos_ms > 0) {
            g_prog_cache[g_prog_cnt++] = pe;
        }
        cur = end + 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    free(buf);
}

static int update_local_progress_mem_locked(const char *bvid, int64_t cid, int64_t pos_ms, int64_t dur_ms,
                                            ProgEntry *snap_out)
{
    int64_t keep_ms = pos_ms;
    if (keep_ms < 3000 || (dur_ms > 5000 && keep_ms >= dur_ms - 5000)) {
        keep_ms = 0;
    }

    int found = -1;
    for (int i = 0; i < g_prog_cnt; ++i) {
        if (strcmp(g_prog_cache[i].bvid, bvid) == 0 && g_prog_cache[i].cid == cid) {
            found = i;
            break;
        }
    }
    if (keep_ms <= 0) {
        if (found >= 0) {
            for (int i = found; i + 1 < g_prog_cnt; ++i) g_prog_cache[i] = g_prog_cache[i + 1];
            g_prog_cnt--;
        }
    } else {
        if (found >= 0) {
            for (int i = found; i > 0; --i) g_prog_cache[i] = g_prog_cache[i - 1];
        } else {
            int top = g_prog_cnt < APP_MAX_PROG ? g_prog_cnt : (APP_MAX_PROG - 1);
            for (int i = top; i > 0; --i) g_prog_cache[i] = g_prog_cache[i - 1];
            if (g_prog_cnt < APP_MAX_PROG) g_prog_cnt++;
        }
        snprintf(g_prog_cache[0].bvid, sizeof g_prog_cache[0].bvid, "%s", bvid);
        g_prog_cache[0].cid = cid;
        g_prog_cache[0].pos_ms = keep_ms;
    }
    int cnt = g_prog_cnt;
    if (snap_out && cnt > 0) {
        memcpy(snap_out, g_prog_cache, (size_t)cnt * sizeof(ProgEntry));
    }
    return cnt;
}

static void flush_prog_snapshot_to_disk(const ProgEntry *snap, int cnt)
{
    mkdir("/userdisk/bilipen", 0755);
    FILE *f = fopen(APP_PROG_PATH, "wb");
    if (f) {
        fputc('[', f);
        for (int i = 0; i < cnt; ++i) {
            fprintf(f, "%s{\"b\":\"%s\",\"c\":%lld,\"p\":%lld}",
                    i ? "," : "", snap[i].bvid,
                    (long long)snap[i].cid, (long long)snap[i].pos_ms);
        }
        fputs("]\n", f);
        fclose(f);
    }
}

typedef struct {
    ProgEntry items[APP_MAX_PROG];
    int cnt;
} ProgFlushJob;

static void *prog_flush_worker_fn(void *arg)
{
    ProgFlushJob *j = (ProgFlushJob *)arg;
    if (j) {
        flush_prog_snapshot_to_disk(j->items, j->cnt);
        free(j);
    }
    return NULL;
}

static void save_local_progress_now(const char *bvid, int64_t cid, int64_t pos_ms, int64_t dur_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return;
    ProgEntry snap[APP_MAX_PROG];
    pthread_mutex_lock(&g_app_mu);
    int cnt = update_local_progress_mem_locked(bvid, cid, pos_ms, dur_ms, snap);
    pthread_mutex_unlock(&g_app_mu);
    flush_prog_snapshot_to_disk(snap, cnt);
}

/* 播放期 15s 周期保存使用异步分离线程落盘，避免主线程持锁同步写 Flash 触发单核音频卡顿 */
static void save_local_progress_async(const char *bvid, int64_t cid, int64_t pos_ms, int64_t dur_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return;
    ProgFlushJob *j = (ProgFlushJob *)calloc(1, sizeof *j);
    if (!j) return;
    pthread_mutex_lock(&g_app_mu);
    j->cnt = update_local_progress_mem_locked(bvid, cid, pos_ms, dur_ms, j->items);
    pthread_mutex_unlock(&g_app_mu);

    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, prog_flush_worker_fn, j) != 0) {
        free(j);
    }
    pthread_attr_destroy(&attr);
}

static int64_t lookup_local_progress(const char *bvid, int64_t cid, int64_t dur_ms)
{
    if (!bvid || !bvid[0] || cid <= 0) return 0;
    int64_t ret = 0;
    pthread_mutex_lock(&g_app_mu);
    for (int i = 0; i < g_prog_cnt; ++i) {
        if (strcmp(g_prog_cache[i].bvid, bvid) == 0 && g_prog_cache[i].cid == cid) {
            ret = g_prog_cache[i].pos_ms;
            break;
        }
    }
    pthread_mutex_unlock(&g_app_mu);
    if (ret <= 3000 || (dur_ms > 5000 && ret >= dur_ms - 5000)) return 0;
    return ret;
}

static void clear_cover_slots_locked(void)
{
    for (int i = 0; i < APP_MAX_ITEMS; ++i) {
        free(g_cov_slots[i].bgra);
        memset(&g_cov_slots[i], 0, sizeof g_cov_slots[i]);
    }
    __atomic_add_fetch(&g_cov_feed_gen, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&g_cov_pending, 0, __ATOMIC_RELEASE);
}

/* 解码期预混 4px 圆角至 TH_CARD 卡片底色，保持不透明 XRGB8888 避免 LVGL 运行期逐像素 Alpha 混合 */
static void pre_round_cover_bgra(uint8_t *bgra, int w, int h, uint32_t card_rgb)
{
    if (!bgra || w < 8 || h < 8) return;
    /* 4x4 角落覆盖率（0=全卡片底色，255=原图；与 r=4 抗锯齿圆角匹配） */
    static const uint8_t k_cov[4][4] = {
        {   0,   0, 175, 255 },
        {   0, 225, 255, 255 },
        { 175, 255, 255, 255 },
        { 255, 255, 255, 255 },
    };
    uint8_t cr = (uint8_t)((card_rgb >> 16) & 0xFF);
    uint8_t cg = (uint8_t)((card_rgb >> 8) & 0xFF);
    uint8_t cb = (uint8_t)(card_rgb & 0xFF);

    for (int dy = 0; dy < 4; ++dy) {
        for (int dx = 0; dx < 4; ++dx) {
            uint8_t a = k_cov[dy][dx];
            if (a == 255) continue;
            int coords[4][2] = {
                { dx, dy },
                { w - 1 - dx, dy },
                { dx, h - 1 - dy },
                { w - 1 - dx, h - 1 - dy },
            };
            for (int c = 0; c < 4; ++c) {
                uint8_t *p = bgra + ((size_t)coords[c][1] * (size_t)w + (size_t)coords[c][0]) * 4u;
                if (a == 0) {
                    p[0] = cb;
                    p[1] = cg;
                    p[2] = cr;
                    p[3] = 0xFF;
                } else {
                    uint32_t ia = 255u - a;
                    p[0] = dm_div255((uint32_t)p[0] * a + (uint32_t)cb * ia);
                    p[1] = dm_div255((uint32_t)p[1] * a + (uint32_t)cg * ia);
                    p[2] = dm_div255((uint32_t)p[2] * a + (uint32_t)cr * ia);
                    p[3] = 0xFF;
                }
            }
        }
    }
}

static uint8_t *resize_bgra_nn(const uint8_t *src, int sw, int sh, int dw, int dh)
{
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return NULL;
    uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4u);
    if (!dst) return NULL;
    for (int y = 0; y < dh; ++y) {
        int sy = (y * sh) / dh;
        const uint8_t *srow = src + (size_t)sy * (size_t)sw * 4u;
        uint8_t *drow = dst + (size_t)y * (size_t)dw * 4u;
        for (int x = 0; x < dw; ++x) {
            int sx = (x * sw) / dw;
            memcpy(drow + (size_t)x * 4u, srow + (size_t)sx * 4u, 4u);
        }
    }
    return dst;
}

static void *cover_worker_fn(void *arg)
{
    uint32_t my_gen = (uint32_t)(uintptr_t)arg;
    uint32_t my_feed_gen = __atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE);
    char (*urls)[256] = (char (*)[256])calloc(APP_MAX_ITEMS, 256u);
    uint8_t already_ready[APP_MAX_ITEMS];
    if (!urls) return NULL;
    memset(already_ready, 0, sizeof already_ready);
    int cnt = 0, feed_tab = 0;

    pthread_mutex_lock(&g_app_mu);
    cnt = g_feed_cnt;
    feed_tab = g_feed_tab;
    for (int i = 0; i < cnt && i < APP_MAX_ITEMS; ++i) {
        if (g_cov_slots[i].ready && g_cov_slots[i].bgra && g_cov_slots[i].gen == my_feed_gen) {
            already_ready[i] = 1;
        } else {
            snprintf(urls[i], sizeof urls[i], "%s", g_feed_items[i].cover);
        }
    }
    pthread_mutex_unlock(&g_app_mu);

    const LayoutMetrics *m = lm_get();
    int sub_h = (feed_tab == 1 || feed_tab == 2) ? (m->barH + 2) : 0;
    int eff_card_h = (sub_h > 0) ? (m->H - sub_h - m->pad * 2) : m->cardH;
    int eff_cover_h = (sub_h > 0 && m->cardH > 0) ? ((m->coverH * eff_card_h) / m->cardH) : m->coverH;
    int cpad = m->pad / 2;
    int cw = m->cardW - cpad * 2;
    int ch = eff_cover_h - m->pad;
    if (ch < m->barH * 2) ch = eff_cover_h * 4 / 5;
    if (cw <= 0 || ch <= 0) {
        free(urls);
        return NULL;
    }

    uint32_t card_rgb = th_rgb(TH_CARD);

    for (int i = 0; i < cnt && i < APP_MAX_ITEMS; ++i) {
        if (__atomic_load_n(&g_cov_quit, __ATOMIC_ACQUIRE) ||
            __atomic_load_n(&g_cov_gen, __ATOMIC_ACQUIRE) != my_gen ||
            __atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE) != my_feed_gen) {
            break;
        }
        if (already_ready[i] || !urls[i][0]) continue;

        char base[280];
        if (urls[i][0] == '/' && urls[i][1] == '/') {
            snprintf(base, sizeof base, "https:%s", urls[i]);
        } else {
            snprintf(base, sizeof base, "%s", urls[i]);
        }

        char req_url[384];
        if (img_url_cover(req_url, sizeof req_url, base, cw, ch) != 0) continue;

        uint8_t *jpg = NULL;
        size_t jpg_len = 0;
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (bs_http_get_bytes_cancel(req_url, NULL, &jpg, &jpg_len, &g_cov_gen, my_gen) == 0 && jpg) {
                break;
            }
            free(jpg);
            jpg = NULL;
            jpg_len = 0;
            if (attempt == 0 &&
                !__atomic_load_n(&g_cov_quit, __ATOMIC_ACQUIRE) &&
                __atomic_load_n(&g_cov_gen, __ATOMIC_ACQUIRE) == my_gen) {
                struct timespec ts = { 0, 150 * 1000000L };
                nanosleep(&ts, NULL);
            } else {
                break;
            }
        }
        if (!jpg) continue;

        uint8_t *dec = NULL;
        int dw = 0, dh = 0;
        int drc = sp_decode_jpeg_bgra(jpg, jpg_len, &dec, &dw, &dh);
        free(jpg);
        if (drc != 0 || !dec || dw <= 0 || dh <= 0) {
            free(dec);
            continue;
        }

        uint8_t *final_px = dec;
        if (dw != cw || dh != ch) {
            uint8_t *scaled = resize_bgra_nn(dec, dw, dh, cw, ch);
            free(dec);
            if (!scaled) continue;
            final_px = scaled;
            dw = cw;
            dh = ch;
        }

        uint32_t accent = 0;
        img_dominant_color(final_px, dw, dh, dw * 4, &accent);
        pre_round_cover_bgra(final_px, dw, dh, card_rgb);

        pthread_mutex_lock(&g_app_mu);
        if (__atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE) == my_feed_gen &&
            __atomic_load_n(&g_cov_gen, __ATOMIC_ACQUIRE) == my_gen &&
            !__atomic_load_n(&g_cov_quit, __ATOMIC_ACQUIRE)) {
            int was_pending = (g_cov_slots[i].ready && !g_cov_slots[i].delivered);
            free(g_cov_slots[i].bgra);
            g_cov_slots[i].bgra = final_px;
            g_cov_slots[i].w = dw;
            g_cov_slots[i].h = dh;
            g_cov_slots[i].accent = accent;
            g_cov_slots[i].gen = my_feed_gen;
            g_cov_slots[i].ready = 1;
            g_cov_slots[i].delivered = 0;
            if (!was_pending) {
                __atomic_add_fetch(&g_cov_pending, 1, __ATOMIC_RELEASE);
            }
            final_px = NULL;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(final_px);
    }
    free(urls);
    return NULL;
}

static void cancel_cover_worker_async(void)
{
    __atomic_store_n(&g_cov_quit, 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_cov_gen, 1u, __ATOMIC_ACQ_REL);
}

static void stop_cover_worker_ex(int clear_slots)
{
    __atomic_store_n(&g_cov_quit, 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_cov_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_cov_th_active) {
        pthread_join(g_cov_th, NULL);
        g_cov_th_active = 0;
    }
    if (clear_slots) {
        pthread_mutex_lock(&g_app_mu);
        clear_cover_slots_locked();
        pthread_mutex_unlock(&g_app_mu);
    }
}

static void stop_cover_worker(void)
{
    stop_cover_worker_ex(1);
}

static void start_cover_worker_ex(int clear_slots)
{
    stop_cover_worker_ex(clear_slots);
    __atomic_store_n(&g_cov_quit, 0, __ATOMIC_RELEASE);
    uint32_t gen = __atomic_add_fetch(&g_cov_gen, 1u, __ATOMIC_ACQ_REL);
    if (pthread_create(&g_cov_th, NULL, cover_worker_fn, (void *)(uintptr_t)gen) == 0) {
        g_cov_th_active = 1;
    }
}

static void start_cover_worker_from(int start_idx)
{
    start_cover_worker_ex(start_idx == 0 ? 1 : 0);
}

static void start_cover_worker_missing(void)
{
    uint32_t fgen = __atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE);
    int need = 0;
    pthread_mutex_lock(&g_app_mu);
    for (int i = 0; i < g_feed_cnt && i < APP_MAX_ITEMS; ++i) {
        if (g_feed_items[i].cover[0] &&
            !(g_cov_slots[i].ready && g_cov_slots[i].bgra && g_cov_slots[i].gen == fgen)) {
            need = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_app_mu);
    if (need) start_cover_worker_ex(0);
}

void app_ctrl_home_viewport_changed(int vis_first, int vis_last)
{
    int lo = vis_first - 2;
    int hi = vis_last + 2;
    if (lo < 0) lo = 0;
    if (hi >= APP_MAX_ITEMS) hi = APP_MAX_ITEMS - 1;
    uint32_t fgen = __atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE);
    int rearmed = 0;
    pthread_mutex_lock(&g_app_mu);
    int lim = g_feed_cnt < APP_MAX_ITEMS ? g_feed_cnt : APP_MAX_ITEMS;
    if (hi >= lim) hi = lim - 1;
    for (int i = lo; i <= hi; ++i) {
        if (!page_home_has_cover(i) &&
            g_cov_slots[i].ready && g_cov_slots[i].bgra && g_cov_slots[i].gen == fgen &&
            g_cov_slots[i].delivered) {
            g_cov_slots[i].delivered = 0;
            rearmed++;
        }
    }
    if (rearmed > 0) {
        __atomic_add_fetch(&g_cov_pending, rearmed, __ATOMIC_ACQ_REL);
    }
    pthread_mutex_unlock(&g_app_mu);
}

static void sync_home_view_range(int start, int end)
{
    if (start < 0) start = 0;
    if (end > APP_MAX_ITEMS) end = APP_MAX_ITEMS;
    for (int i = start; i < end; ++i) {
        g_home_view[i].id = g_feed_items[i].cid;
        g_home_view[i].bvid = g_feed_items[i].bvid;
        g_home_view[i].title = g_feed_items[i].title;
        g_home_view[i].cover = g_feed_items[i].cover;
        g_home_view[i].up = g_feed_items[i].up;
        g_home_view[i].dur_s = g_feed_items[i].dur_s;
        g_home_view[i].tab = g_feed_tab;
    }
}

static int app_feed_cb(int tab, int page, HomeItem **out, int *n)
{
    (void)tab;
    (void)page;
    pthread_mutex_lock(&g_app_mu);
    if (g_feed_cnt <= 0) {
        pthread_mutex_unlock(&g_app_mu);
        return -1;
    }
    sync_home_view_range(0, g_feed_cnt);
    *out = g_home_view;
    *n = g_feed_cnt;
    pthread_mutex_unlock(&g_app_mu);
    return 0;
}

typedef struct {
    int      tab;
    int      page;
    int      append;
    int      hot_sub;
    int64_t  host_mid;
    uint32_t gen;
    char     offset[96];
} FeedJob;

static void *feed_worker_fn(void *arg)
{
    FeedJob *fj = (FeedJob *)arg;
    int tab = fj->tab;
    int page = fj->page < 1 ? 1 : fj->page;
    int append = fj->append;
    int hot_sub = fj->hot_sub;
    int64_t host_mid = fj->host_mid;
    uint32_t gen = fj->gen;
    char offset[96];
    snprintf(offset, sizeof offset, "%s", fj->offset);
    free(fj);

    char *js = NULL;
    int rc = -1;
    char next_off[96] = { 0 };
    int has_more = 1;
    int max_attempts = append ? 1 : 4;

    for (int attempt = 0; attempt < max_attempts; ++attempt) {
        if (gen != __atomic_load_n(&g_feed_gen, __ATOMIC_ACQUIRE)) break;

        if (!g_buvid_checked && bs_auth_ensure_buvid() == 0) {
            g_buvid_checked = 1;
        }
        if (tab == 0) {
            bs_wbi_refresh_keys(0);
            rc = bs_feed_recommend(page, &js);
        } else if (tab == 1) {
            if (hot_sub == HOT_SUB_RANK) {
                rc = bs_ranking_v2(&js);
                has_more = 0;
            } else if (hot_sub == HOT_SUB_WEEKLY) {
                rc = bs_weekly_latest(&js, NULL, NULL, 0);
                has_more = 0;
            } else if (hot_sub == HOT_SUB_PRECIOUS) {
                rc = bs_precious_list(1, &js);
                has_more = 0;
            } else {
                rc = bs_hot_list(page, &js);
            }
        } else if (tab == 2) {
            if (!append && g_dyn_up_cnt == 0) {
                BsDynUpItem ups[24];
                int un = bs_dynamic_uplist(ups, 24);
                if (un > 0) {
                    pthread_mutex_lock(&g_app_mu);
                    memcpy(g_dyn_ups, ups, (size_t)un * sizeof(BsDynUpItem));
                    g_dyn_up_cnt = un;
                    g_dyn_up_dirty = 1;
                    pthread_mutex_unlock(&g_app_mu);
                }
            }
            int dyn_more = 0;
            rc = bs_dynamic_feed_ext(host_mid, append ? offset : "", &js, next_off, sizeof next_off, &dyn_more);
            has_more = dyn_more;
        }

        if (rc == 0 && js) break;
        if (js) {
            bs_http_free(js);
            js = NULL;
        }
        app_log("[APP] FEED_RETRY tab=%d pg=%d attempt=%d rc=%d", tab, page, attempt + 1, rc);
        if (attempt + 1 < max_attempts) {
            for (int wi = 0; wi < 15; ++wi) {
                if (gen != __atomic_load_n(&g_feed_gen, __ATOMIC_ACQUIRE)) break;
                struct timespec ts = { 0, 100 * 1000000L };
                nanosleep(&ts, NULL);
            }
        }
    }

    if (gen != __atomic_load_n(&g_feed_gen, __ATOMIC_ACQUIRE)) {
        if (js) bs_http_free(js);
        __atomic_store_n(&g_feed_running, 0, __ATOMIC_RELEASE);
        return NULL;
    }

    if (rc == 0 && js) {
        g_buvid_checked = 1;
        AppVideoItem *parsed = (AppVideoItem *)calloc(APP_MAX_ITEMS, sizeof(AppVideoItem));
        int cnt = parsed ? parse_video_list(js, tab, parsed, 24) : 0;
        app_log("[APP] FEED tab=%d sub=%d pg=%d app=%d rc=%d parsed=%d more=%d",
                tab, hot_sub, page, append, rc, cnt, has_more);
        pthread_mutex_lock(&g_app_mu);
        if (parsed && g_feed_req_tab == tab && g_feed_req_page == page) {
            /* 推荐与热门流过滤用户标记“不感兴趣/屏蔽UP”的视频 */
            if (tab == 0 || tab == 1) {
                int w = 0;
                for (int i = 0; i < cnt; ++i) {
                    if (!ds_is_blocked(&g_dislikes, parsed[i].bvid, parsed[i].up)) {
                        if (w != i) parsed[w] = parsed[i];
                        w++;
                    }
                }
                cnt = w;
            }
            g_feed_err_dirty = 0;
            if (!append) {
                int take = cnt < APP_MAX_ITEMS ? cnt : APP_MAX_ITEMS;
                if (take > 0) memcpy(g_feed_items, parsed, (size_t)take * sizeof(AppVideoItem));
                g_feed_cnt = take;
                g_feed_tab = tab;
                snprintf(g_dyn_offset, sizeof g_dyn_offset, "%s", next_off);
                g_feed_has_more = (has_more && take > 0 && g_feed_cnt < APP_MAX_ITEMS) ? 1 : 0;
                g_feed_dirty = 1;
            } else {
                int old_cnt = g_feed_cnt;
                int added = 0;
                for (int i = 0; i < cnt && g_feed_cnt < APP_MAX_ITEMS; ++i) {
                    int dup = 0;
                    for (int j = 0; j < g_feed_cnt; ++j) {
                        if (strcmp(g_feed_items[j].bvid, parsed[i].bvid) == 0) { dup = 1; break; }
                    }
                    if (!dup) {
                        g_feed_items[g_feed_cnt++] = parsed[i];
                        added++;
                    }
                }
                snprintf(g_dyn_offset, sizeof g_dyn_offset, "%s", next_off);
                g_feed_has_more = (has_more && added > 0 && g_feed_cnt < APP_MAX_ITEMS) ? 1 : 0;
                if (!g_feed_append_dirty) g_feed_append_start = old_cnt;
                g_feed_append_dirty = 1;
            }
        }
        pthread_mutex_unlock(&g_app_mu);
        free(parsed);
        bs_http_free(js);
    } else {
        app_log("[APP] FEED_ERR tab=%d pg=%d rc=%d", tab, page, rc);
        if (js) bs_http_free(js);
        pthread_mutex_lock(&g_app_mu);
        if (g_feed_req_tab == tab) {
            if (append) {
                g_feed_append_start = g_feed_cnt;
                g_feed_append_dirty = 1;
            } else {
                snprintf(g_feed_err, sizeof g_feed_err, "网络加载失败(%d)，请检查网络", rc);
                g_feed_err_dirty = 1;
            }
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    __atomic_store_n(&g_feed_running, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void start_feed_fetch_ex(int tab, int page, int append)
{
    if (tab < 0 || tab > 2) return;
    if (tab == 2 && !bs_auth_is_login()) {
        app_log("[APP] 动态需要登录，跳转扫码页");
        ui_show(PAGE_LOGIN);
        return;
    }
    if (!append) stop_cover_worker();
    uint32_t gen = __atomic_add_fetch(&g_feed_gen, 1u, __ATOMIC_ACQ_REL);
    /* 务必回收已结束的旧线程句柄，防止 uClibc 泄漏线程栈 */
    if (g_feed_th_active) {
        pthread_join(g_feed_th, NULL);
        g_feed_th_active = 0;
    }

    FeedJob *fj = (FeedJob *)calloc(1, sizeof *fj);
    if (!fj) return;

    pthread_mutex_lock(&g_app_mu);
    g_feed_req_tab = tab;
    g_feed_req_page = page;
    g_feed_tab = tab;
    if (!append) {
        g_feed_cnt = 0;
        g_feed_dirty = 0;
        g_feed_err_dirty = 0;
        g_feed_err[0] = '\0';
        g_feed_append_dirty = 0;
        g_dyn_offset[0] = '\0';
        g_feed_has_more = (tab == 1 && g_hot_sub != HOT_SUB_POPULAR) ? 0 : 1;
    }
    fj->tab = tab;
    fj->page = page;
    fj->append = append;
    fj->hot_sub = g_hot_sub;
    fj->host_mid = g_dyn_host_mid;
    fj->gen = gen;
    snprintf(fj->offset, sizeof fj->offset, "%s", g_dyn_offset);
    pthread_mutex_unlock(&g_app_mu);

    if (ui_current() == PAGE_HOME) {
        if (append) page_home_set_load_more_state(1, g_feed_has_more);
        else page_home_show_loading(tab);
    }
    __atomic_store_n(&g_feed_running, 1, __ATOMIC_RELEASE);
    if (pthread_create(&g_feed_th, NULL, feed_worker_fn, fj) == 0) {
        g_feed_th_active = 1;
    } else {
        __atomic_store_n(&g_feed_running, 0, __ATOMIC_RELEASE);
        free(fj);
    }
}

void app_ctrl_load_tab(int tab)
{
    if (tab < 0 || tab > 2) return;
    g_feed_page[tab] = 1;
    start_feed_fetch_ex(tab, 1, 0);
}

void app_ctrl_refresh_tab(void)
{
    int tab = g_feed_tab;
    if (tab < 0 || tab > 2) tab = 0;
    g_feed_page[tab]++;
    if (g_feed_page[tab] > 20) g_feed_page[tab] = 1;
    start_feed_fetch_ex(tab, g_feed_page[tab], 0);
}

void app_ctrl_load_more_home(void)
{
    int tab = g_feed_tab;
    if (tab < 0 || tab > 2) return;
    if (tab == 1 && g_hot_sub != HOT_SUB_POPULAR) return;
    if (!g_feed_has_more || g_feed_cnt >= APP_MAX_ITEMS) return;
    if (__atomic_load_n(&g_feed_running, __ATOMIC_ACQUIRE)) return;
    g_feed_page[tab]++;
    start_feed_fetch_ex(tab, g_feed_page[tab], 1);
}

void app_ctrl_set_hot_sub(int sub)
{
    if (sub < 0 || sub > HOT_SUB_PRECIOUS) return;
    g_hot_sub = sub;
    if (ui_current() == PAGE_HOME) page_home_set_hot_sub(sub);
    g_feed_page[1] = 1;
    start_feed_fetch_ex(1, 1, 0);
}

void app_ctrl_set_dyn_up(int64_t mid)
{
    g_dyn_host_mid = mid;
    g_feed_page[2] = 1;
    start_feed_fetch_ex(2, 1, 0);
}

static void clear_search_cov_slots_locked(void)
{
    for (int i = 0; i < PG_SEARCH_MAX_RES; ++i) {
        free(g_search_cov_slots[i].bgra);
        memset(&g_search_cov_slots[i], 0, sizeof g_search_cov_slots[i]);
    }
    __atomic_add_fetch(&g_search_cov_feed_gen, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&g_search_cov_pending, 0, __ATOMIC_RELEASE);
}

static void cancel_search_cover_worker_async(void)
{
    __atomic_store_n(&g_search_cov_quit, 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_search_cov_gen, 1u, __ATOMIC_ACQ_REL);
}

static void stop_search_cover_worker_ex(int clear_slots)
{
    __atomic_store_n(&g_search_cov_quit, 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_search_cov_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_search_cov_th_active) {
        pthread_join(g_search_cov_th, NULL);
        g_search_cov_th_active = 0;
    }
    if (clear_slots) {
        pthread_mutex_lock(&g_app_mu);
        clear_search_cov_slots_locked();
        pthread_mutex_unlock(&g_app_mu);
    }
}

static void *search_cov_worker_fn(void *arg)
{
    uint32_t my_gen = (uint32_t)(uintptr_t)arg;
    uint32_t my_feed_gen = __atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE);
    char (*urls)[256] = (char (*)[256])calloc(PG_SEARCH_MAX_RES, 256u);
    uint8_t already_ready[PG_SEARCH_MAX_RES];
    if (!urls) return NULL;
    memset(already_ready, 0, sizeof already_ready);
    int kinds[PG_SEARCH_MAX_RES];
    int cnt = 0;

    pthread_mutex_lock(&g_app_mu);
    cnt = g_search_all_cnt;
    if (cnt > PG_SEARCH_MAX_RES) cnt = PG_SEARCH_MAX_RES;
    for (int i = 0; i < cnt; ++i) {
        if (g_search_cov_slots[i].ready && g_search_cov_slots[i].bgra &&
            g_search_cov_slots[i].gen == my_feed_gen) {
            already_ready[i] = 1;
        } else {
            snprintf(urls[i], sizeof urls[i], "%s", g_search_all_res[i].cover);
        }
        kinds[i] = g_search_all_res[i].kind;
    }
    pthread_mutex_unlock(&g_app_mu);

    for (int i = 0; i < cnt; ++i) {
        if (__atomic_load_n(&g_search_cov_quit, __ATOMIC_ACQUIRE) ||
            __atomic_load_n(&g_search_cov_gen, __ATOMIC_ACQUIRE) != my_gen ||
            __atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE) != my_feed_gen) {
            break;
        }
        if (already_ready[i] || !urls[i][0]) continue;

        int rh = 0, tw = 0, th = 0;
        if (pg_search_row_metrics(kinds[i], &rh, &tw, &th) != 0 || tw <= 0 || th <= 0) {
            continue;
        }

        char req_url[384];
        if (img_url_cover(req_url, sizeof req_url, urls[i], tw, th) != 0) continue;

        uint8_t *jpg = NULL;
        size_t jpg_len = 0;
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (bs_http_get_bytes_cancel(req_url, NULL, &jpg, &jpg_len, &g_search_cov_gen, my_gen) == 0 && jpg) {
                break;
            }
            free(jpg);
            jpg = NULL;
            jpg_len = 0;
            if (attempt == 0 &&
                !__atomic_load_n(&g_search_cov_quit, __ATOMIC_ACQUIRE) &&
                __atomic_load_n(&g_search_cov_gen, __ATOMIC_ACQUIRE) == my_gen) {
                struct timespec ts = { 0, 150 * 1000000L };
                nanosleep(&ts, NULL);
            } else {
                break;
            }
        }
        if (!jpg) continue;

        uint8_t *dec = NULL;
        int dw = 0, dh = 0;
        int drc = sp_decode_jpeg_bgra(jpg, jpg_len, &dec, &dw, &dh);
        free(jpg);
        if (drc != 0 || !dec || dw <= 0 || dh <= 0) {
            free(dec);
            continue;
        }

        uint8_t *final_px = dec;
        if (dw != tw || dh != th) {
            uint8_t *scaled = resize_bgra_nn(dec, dw, dh, tw, th);
            free(dec);
            if (!scaled) continue;
            final_px = scaled;
            dw = tw;
            dh = th;
        }

        pthread_mutex_lock(&g_app_mu);
        if (__atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE) == my_feed_gen &&
            __atomic_load_n(&g_search_cov_gen, __ATOMIC_ACQUIRE) == my_gen &&
            !__atomic_load_n(&g_search_cov_quit, __ATOMIC_ACQUIRE)) {
            int was_pending = (g_search_cov_slots[i].ready && !g_search_cov_slots[i].delivered);
            free(g_search_cov_slots[i].bgra);
            g_search_cov_slots[i].bgra = final_px;
            g_search_cov_slots[i].w = dw;
            g_search_cov_slots[i].h = dh;
            g_search_cov_slots[i].accent = 0;
            g_search_cov_slots[i].gen = my_feed_gen;
            g_search_cov_slots[i].ready = 1;
            g_search_cov_slots[i].delivered = 0;
            if (!was_pending) {
                __atomic_add_fetch(&g_search_cov_pending, 1, __ATOMIC_RELEASE);
            }
            final_px = NULL;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(final_px);
    }
    free(urls);
    return NULL;
}

static void start_search_cover_worker_ex(int clear_slots)
{
    stop_search_cover_worker_ex(clear_slots);
    __atomic_store_n(&g_search_cov_quit, 0, __ATOMIC_RELEASE);
    uint32_t gen = __atomic_add_fetch(&g_search_cov_gen, 1u, __ATOMIC_ACQ_REL);
    if (pthread_create(&g_search_cov_th, NULL, search_cov_worker_fn, (void *)(uintptr_t)gen) == 0) {
        g_search_cov_th_active = 1;
    }
}

static void start_search_cover_worker_from(int start_idx)
{
    start_search_cover_worker_ex(start_idx == 0 ? 1 : 0);
}

static void start_search_cover_worker_missing(void)
{
    uint32_t fgen = __atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE);
    int need = 0;
    pthread_mutex_lock(&g_app_mu);
    int lim = g_search_all_cnt < PG_SEARCH_MAX_RES ? g_search_all_cnt : PG_SEARCH_MAX_RES;
    for (int i = 0; i < lim; ++i) {
        if (g_search_all_res[i].cover[0] &&
            !(g_search_cov_slots[i].ready && g_search_cov_slots[i].bgra &&
              g_search_cov_slots[i].gen == fgen)) {
            need = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_app_mu);
    if (need) start_search_cover_worker_ex(0);
}

void app_ctrl_search_viewport_changed(int vis_first, int vis_last)
{
    int lo = vis_first - 4;
    int hi = vis_last + 4;
    if (lo < 0) lo = 0;
    if (hi >= PG_SEARCH_MAX_RES) hi = PG_SEARCH_MAX_RES - 1;
    uint32_t fgen = __atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE);
    int rearmed = 0;
    pthread_mutex_lock(&g_app_mu);
    int lim = g_search_all_cnt < PG_SEARCH_MAX_RES ? g_search_all_cnt : PG_SEARCH_MAX_RES;
    if (hi >= lim) hi = lim - 1;
    for (int i = lo; i <= hi; ++i) {
        if (!pg_search_has_cover(i) &&
            g_search_cov_slots[i].ready && g_search_cov_slots[i].bgra &&
            g_search_cov_slots[i].gen == fgen && g_search_cov_slots[i].delivered) {
            g_search_cov_slots[i].delivered = 0;
            rearmed++;
        }
    }
    if (rearmed > 0) {
        __atomic_add_fetch(&g_search_cov_pending, rearmed, __ATOMIC_ACQ_REL);
    }
    pthread_mutex_unlock(&g_app_mu);
}

static void ensure_search_hist_loaded(void)
{
    pthread_mutex_lock(&g_app_mu);
    if (!g_search_hist_loaded) {
        sh_load(&g_search_hist, APP_SEARCH_HIST_PATH);
        g_search_hist_loaded = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
}

static void record_search_history(const char *kw)
{
    if (!kw || !kw[0]) return;
    ensure_search_hist_loaded();
    pthread_mutex_lock(&g_app_mu);
    if (sh_add(&g_search_hist, kw) == 1) {
        mkdir("/userdisk/bilipen", 0755);
        sh_save(&g_search_hist, APP_SEARCH_HIST_PATH);
        g_search_hist_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
}

static void *search_init_worker_fn(void *arg)
{
    (void)arg;
    BsSearchTerm def;
    BsSearchTerm hot[12];
    int def_ok = (bs_search_default(&def) == 0);
    int hcnt = bs_search_trending(hot, 12);
    pthread_mutex_lock(&g_app_mu);
    if (def_ok) g_search_def = def;
    if (hcnt > 0) {
        memcpy(g_search_hot, hot, (size_t)hcnt * sizeof(BsSearchTerm));
        g_search_hot_cnt = hcnt;
    }
    g_search_init_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
    return NULL;
}

void app_ctrl_search_init(void)
{
    ensure_search_hist_loaded();
    pthread_mutex_lock(&g_app_mu);
    g_search_hist_dirty = 1;
    int has_hot = (g_search_hot_cnt > 0 || g_search_def.keyword[0]);
    if (has_hot) g_search_init_dirty = 1;
    if (g_search_has_session && g_search_kw[0]) {
        g_search_restore_dirty = 1;
        if (g_search_sug_cnt > 0) g_search_sug_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);

    if (!has_hot && !g_search_init_th_active) {
        if (pthread_create(&g_search_init_th, NULL, search_init_worker_fn, NULL) == 0) {
            g_search_init_th_active = 1;
        }
    }
}

void app_ctrl_search_enter_fresh(void)
{
    cancel_search_cover_worker_async();
    pthread_mutex_lock(&g_app_mu);
    g_search_has_session = 0;
    g_search_restore_dirty = 0;
    g_search_dirty = 0;
    g_search_sug_dirty = 0;
    g_search_all_cnt = 0;
    g_search_res_cnt = 0;
    g_search_sug_cnt = 0;
    g_search_kw[0] = '\0';
    g_search_err[0] = '\0';
    g_search_kind = BS_SEARCH_TYPE_VIDEO;
    g_search_sort = 0;
    g_search_page = 1;
    pthread_mutex_unlock(&g_app_mu);
    pg_search_reset_scroll();
}

void app_ctrl_search_back_discovery(void)
{
    cancel_search_cover_worker_async();
    pthread_mutex_lock(&g_app_mu);
    g_search_has_session = 0;
    g_search_restore_dirty = 0;
    g_search_dirty = 0;
    g_search_sug_dirty = 0;
    g_search_all_cnt = 0;
    g_search_res_cnt = 0;
    g_search_sug_cnt = 0;
    g_search_kw[0] = '\0';
    g_search_err[0] = '\0';
    g_search_hist_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
    pg_search_show_discovery(1);
}

void app_ctrl_search_history_remove(int idx)
{
    ensure_search_hist_loaded();
    pthread_mutex_lock(&g_app_mu);
    if (sh_remove_at(&g_search_hist, idx) == 0) {
        mkdir("/userdisk/bilipen", 0755);
        sh_save(&g_search_hist, APP_SEARCH_HIST_PATH);
        g_search_hist_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
}

void app_ctrl_search_history_clear(void)
{
    ensure_search_hist_loaded();
    pthread_mutex_lock(&g_app_mu);
    sh_clear(&g_search_hist);
    mkdir("/userdisk/bilipen", 0755);
    sh_save(&g_search_hist, APP_SEARCH_HIST_PATH);
    g_search_hist_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
}

static const char *k_sort_keys[4] = { "", "click", "pubdate", "dm" };

typedef struct {
    char kw[128];
    int  kind;
    int  sort;
    int  page;
    int  append;
    int  fetch_suggest;
} SearchJob;

static void *search_worker_fn(void *arg)
{
    SearchJob *sj = (SearchJob *)arg;
    BsSearchResultItem res[20];
    int more = 0;
    char err[64] = { 0 };
    const char *ord = (sj->kind == BS_SEARCH_TYPE_VIDEO) ? k_sort_keys[sj->sort % 4] : NULL;
    int cnt = bs_search_type(sj->kind, sj->kw, ord, sj->page, res, 20, &more, err, sizeof err);
    if (cnt < 0) cnt = 0;
    app_log("[APP] SEARCH_TYPE kind=%d sort=%d pg=%d kw=%s cnt=%d more=%d err=%s",
            sj->kind, sj->sort, sj->page, sj->kw, cnt, more, err);

    if (sj->fetch_suggest && sj->kw[0]) {
        BsSearchTerm sug[10];
        int sn = bs_search_suggest(sj->kw, sug, 10);
        pthread_mutex_lock(&g_app_mu);
        if (sn > 0) {
            memcpy(g_search_sug, sug, (size_t)sn * sizeof(BsSearchTerm));
            g_search_sug_cnt = sn;
        } else {
            g_search_sug_cnt = 0;
        }
        g_search_sug_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
    }

    pthread_mutex_lock(&g_app_mu);
    int batch_cnt = cnt;
    int batch_start = 0;
    if (!sj->append) {
        if (batch_cnt > PG_SEARCH_MAX_RES) batch_cnt = PG_SEARCH_MAX_RES;
        if (batch_cnt > 0) {
            memcpy(g_search_all_res, res, (size_t)batch_cnt * sizeof(BsSearchResultItem));
        }
        g_search_all_cnt = batch_cnt;
        batch_start = 0;
    } else {
        batch_start = g_search_all_cnt;
        int room = PG_SEARCH_MAX_RES - g_search_all_cnt;
        if (room < 0) room = 0;
        if (batch_cnt > room) batch_cnt = room;
        if (batch_cnt > 0) {
            memcpy(g_search_all_res + batch_start, res, (size_t)batch_cnt * sizeof(BsSearchResultItem));
            g_search_all_cnt += batch_cnt;
        }
    }
    if (batch_cnt > 20) batch_cnt = 20;
    if (batch_cnt > 0) memcpy(g_search_res, res, (size_t)batch_cnt * sizeof(BsSearchResultItem));
    g_search_res_cnt = batch_cnt;
    g_search_batch_start = batch_start;
    g_search_res_append = sj->append;
    g_search_res_more = (more && g_search_all_cnt < PG_SEARCH_MAX_RES) ? 1 : 0;
    snprintf(g_search_err, sizeof g_search_err, "%s", err);
    g_search_has_session = 1;
    g_search_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);

    free(sj);
    return NULL;
}

static void launch_search_job(const char *kw, int kind, int sort, int page, int append, int fetch_suggest)
{
    if (!kw || !kw[0]) return;
    if (!append) {
        cancel_search_cover_worker_async();
        pg_search_reset_scroll();
    }
    if (g_search_th_active) {
        pthread_join(g_search_th, NULL);
        g_search_th_active = 0;
    }
    SearchJob *sj = (SearchJob *)calloc(1, sizeof *sj);
    if (!sj) return;
    snprintf(sj->kw, sizeof sj->kw, "%s", kw);
    sj->kind = kind;
    sj->sort = sort;
    sj->page = page;
    sj->append = append;
    sj->fetch_suggest = fetch_suggest;

    if (!append) {
        pthread_mutex_lock(&g_app_mu);
        g_search_restore_dirty = 0;
        g_search_all_cnt = 0;
        if (fetch_suggest) g_search_sug_cnt = 0;
        pthread_mutex_unlock(&g_app_mu);
        pg_search_set_query_state(kw, "正在搜索哔哩哔哩...");
    }
    if (pthread_create(&g_search_th, NULL, search_worker_fn, sj) == 0) {
        g_search_th_active = 1;
    } else {
        free(sj);
    }
}

void app_ctrl_search(const char *keyword)
{
    if (!keyword || !keyword[0]) return;

    char norm[SH_MAX_LEN];
    if (sh_copy_utf8_trimmed(norm, sizeof norm, keyword) == 0u) return;

    /* 普通关键词与 BV/av/ss/ep 直达均记入历史，方便二次快速进入 */
    record_search_history(norm);

    BsDirectTarget dt;
    if (bs_parse_direct_id(norm, &dt) == 1) {
        if (dt.kind == BS_DIRECT_BVID) {
            app_ctrl_open_video(dt.bvid, 0, dt.bvid, NULL, 0);
            return;
        }
        if (dt.kind == BS_DIRECT_AID) {
            app_ctrl_open_video_by_aid(dt.id);
            return;
        }
        if (dt.kind == BS_DIRECT_SS) {
            app_ctrl_open_pgc(dt.id, 0, NULL);
            return;
        }
        if (dt.kind == BS_DIRECT_EP) {
            app_ctrl_open_pgc(0, dt.id, NULL);
            return;
        }
    }

    pthread_mutex_lock(&g_app_mu);
    snprintf(g_search_kw, sizeof g_search_kw, "%s", norm);
    g_search_page = 1;
    int kind = g_search_kind;
    int sort = g_search_sort;
    pthread_mutex_unlock(&g_app_mu);

    if (ui_current() != PAGE_SEARCH) {
        ui_show(PAGE_SEARCH);
    }
    launch_search_job(norm, kind, sort, 1, 0, 1);
}

void app_ctrl_search_set_kind(int kind)
{
    if (kind < 0 || kind > BS_SEARCH_TYPE_FT) return;
    g_search_kind = kind;
    g_search_page = 1;
    if (g_search_kw[0]) {
        launch_search_job(g_search_kw, g_search_kind, g_search_sort, 1, 0, 0);
    } else {
        pg_search_set_typed_results(g_search_kind, NULL, 0, 0, 0, g_search_sort, NULL);
    }
}

void app_ctrl_search_cycle_sort(void)
{
    g_search_sort = (g_search_sort + 1) % 4;
    g_search_page = 1;
    if (g_search_kw[0]) {
        launch_search_job(g_search_kw, g_search_kind, g_search_sort, 1, 0, 0);
    } else {
        pg_search_set_typed_results(g_search_kind, NULL, 0, 0, 0, g_search_sort, NULL);
    }
}

void app_ctrl_search_load_more(void)
{
    if (!g_search_kw[0]) return;
    pthread_mutex_lock(&g_app_mu);
    int cur_all = g_search_all_cnt;
    pthread_mutex_unlock(&g_app_mu);
    if (cur_all >= PG_SEARCH_MAX_RES) return;
    g_search_page++;
    launch_search_job(g_search_kw, g_search_kind, g_search_sort, g_search_page, 1, 0);
}

void app_ctrl_search_reset_hot(void)
{
    app_ctrl_search_back_discovery();
}

void app_ctrl_search_tag(const char *tag)
{
    if (!tag || !tag[0]) return;
    app_ctrl_on_stop_video();
    pl_stop();
    g_search_kind = BS_SEARCH_TYPE_VIDEO;
    g_search_sort = 0;
    app_ctrl_search(tag);
}

static void extract_first_vs_image(const char *json, char *out, size_t cap)
{
    out[0] = '\0';
    const char *arr = strstr(json, "\"image\"");
    if (!arr) return;
    const char *p = strchr(arr, '[');
    const char *end = p ? strchr(p, ']') : NULL;
    if (!p || !end) return;
    const char *q1 = strchr(p + 1, '"');
    const char *q2 = (q1 && q1 < end) ? strchr(q1 + 1, '"') : NULL;
    if (!q1 || !q2 || q2 >= end) return;
    char raw[280];
    size_t n = (size_t)(q2 - (q1 + 1));
    if (n == 0 || n >= sizeof raw) return;
    size_t w = 0;
    for (size_t i = 0; i < n && w + 1 < sizeof raw; ++i) {
        if (q1[1 + i] == '\\' && i + 1 < n && q1[2 + i] == '/') continue;
        raw[w++] = q1[1 + i];
    }
    raw[w] = '\0';
    if (raw[0] == '/' && raw[1] == '/') {
        snprintf(out, cap, "%s%s", BS_HTTPS_PREFIX, raw);
    } else {
        snprintf(out, cap, "%s", raw);
    }
}

typedef struct {
    uint32_t gen;
    int64_t cid;
    int seg;
    int replace;
} DmJob;

static void *dm_seg_worker_fn(void *arg)
{
    DmJob *j = (DmJob *)arg;
    uint32_t gen = j->gen;
    int64_t cid = j->cid;
    int seg = j->seg;
    int replace = j->replace;
    free(j);

    char dm_url[256];
    snprintf(dm_url, sizeof dm_url, BS_EP_DM_SEG_FMT, (long long)cid, seg);
    uint8_t *dm_buf = NULL;
    size_t dm_len = 0;
    int hrc = bs_http_get_bytes(dm_url, NULL, &dm_buf, &dm_len);
    if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) && hrc == 0 && dm_buf && dm_len > 0) {
        int drc = replace ? dm_load_seg(dm_buf, dm_len) : dm_append_seg(dm_buf, dm_len);
        if (drc == 0) {
            pthread_mutex_lock(&g_app_mu);
            if (g_play_gen == gen && seg >= 1 && seg <= 60) {
                if (replace) g_dm_loaded_mask = 0;
                g_dm_loaded_mask |= (1ULL << (seg - 1));
                g_dm_last_seg = seg;
            }
            pthread_mutex_unlock(&g_app_mu);
        }
        app_log("[APP] DM_SEG cid=%lld seg=%d rep=%d bytes=%zu drc=%d",
                (long long)cid, seg, replace, dm_len, drc);
    }
    free(dm_buf);
    __atomic_store_n(&g_dm_loading, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void launch_dm_seg(int seg, int replace)
{
    if (seg < 1 || seg > 60) return;
    if (__atomic_load_n(&g_dm_loading, __ATOMIC_ACQUIRE)) return;

    pthread_mutex_lock(&g_app_mu);
    uint32_t gen = g_play_gen;
    int64_t cid = g_open_cid;
    int offline = g_open_offline;
    pthread_mutex_unlock(&g_app_mu);
    if (offline || cid <= 0) return;

    if (g_dm_th_active) {
        pthread_join(g_dm_th, NULL);
        g_dm_th_active = 0;
    }
    DmJob *j = (DmJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->gen = gen;
    j->cid = cid;
    j->seg = seg;
    j->replace = replace;
    __atomic_store_n(&g_dm_loading, seg, __ATOMIC_RELEASE);
    if (pthread_create(&g_dm_th, NULL, dm_seg_worker_fn, j) == 0) {
        g_dm_th_active = 1;
    } else {
        __atomic_store_n(&g_dm_loading, 0, __ATOMIC_RELEASE);
        free(j);
    }
}

static void load_sub_track_blocking(int idx, uint32_t gen)
{
    char surl[320] = { 0 }, sdoc[48] = { 0 };
    pthread_mutex_lock(&g_app_mu);
    if (idx < 0 || idx >= g_sub_track_cnt) {
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    snprintf(surl, sizeof surl, "%s", g_sub_tracks[idx].subtitle_url);
    snprintf(sdoc, sizeof sdoc, "%s", g_sub_tracks[idx].lan_doc);
    pthread_mutex_unlock(&g_app_mu);

    char *sjs = NULL;
    if (surl[0] && bs_fetch_subtitle_json_cancel(surl, &sjs, &g_play_gen, gen) == 0 && sjs) {
        if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            int n = sub_load_json(sjs);
            if (n > 0) sub_set_enabled(1);
            app_log("[APP] SUB_LOAD idx=%d doc=%s cues=%d", idx, sdoc, n);
        }
        bs_http_free(sjs);
    }
    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        g_sub_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
}

static void *play_worker_fn(void *arg)
{
    uint32_t gen = (uint32_t)(uintptr_t)arg;
    char bvid[32];
    int64_t cid = 0, aid = 0, season_id = 0, ep_id = 0;
    int64_t explicit_start_ms = 0, cur_dur_ms = 0;
    int offline = 0, is_pgc = 0;
    pthread_mutex_lock(&g_app_mu);
    snprintf(bvid, sizeof bvid, "%s", g_open_bvid);
    cid = g_open_cid;
    aid = g_open_aid;
    season_id = g_open_season_id;
    ep_id = g_open_ep_id;
    explicit_start_ms = g_open_start_ms;
    cur_dur_ms = g_pl_dur_ms;
    offline = g_open_offline;
    is_pgc = g_open_is_pgc;
    pthread_mutex_unlock(&g_app_mu);

    if (offline) {
        int64_t start_ms = explicit_start_ms > 0 ? explicit_start_ms : lookup_local_progress(bvid, cid, cur_dur_ms);
        PlayConfig ocfg;
        memset(&ocfg, 0, sizeof ocfg);
        if (cur_dur_ms <= 0 && cs_build_play_config(bvid, cid, start_ms, &ocfg) == 0 && ocfg.dur_ms > 0) {
            cur_dur_ms = ocfg.dur_ms;
        }
        dm_clear();
        sub_clear();
        int rc = cp_play_offline(bvid, cid, start_ms);
        if (rc == 0 && g_speed_idx > 0 && g_speed_idx < 5) pl_set_speed(k_speeds[g_speed_idx]);
        app_log("[APP] OFFLINE_PLAY bvid=%s cid=%lld start=%lld dur=%lld rc=%d",
                bvid, (long long)cid, (long long)start_ms, (long long)cur_dur_ms, rc);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (cur_dur_ms > 0 && g_pl_dur_ms <= 0) g_pl_dur_ms = cur_dur_ms;
            if (rc == 0 && start_ms > 0) {
                char ts[16];
                pg_player_format_ms(start_ms, ts, sizeof ts);
                snprintf(g_pl_status, sizeof g_pl_status, "离线续播 %s", ts);
            } else {
                snprintf(g_pl_status, sizeof g_pl_status,
                         rc == 0 ? "离线播放 360P"
                                 : (rc == -3 ? "离线播放器启动失败(-3)" : "离线缓存校验失败(%d)"),
                         rc);
            }
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        return NULL;
    }

    if (is_pgc) {
run_pgc_play:
        ;
        BsPgcSeason *season = (BsPgcSeason *)calloc(1, sizeof *season);
        if (!season || bs_pgc_season_detail(season_id, ep_id, season) != 0 || season->ep_cnt <= 0) {
            free(season);
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                snprintf(g_pl_status, sizeof g_pl_status, "获取番剧/影视详情失败");
                g_player_dirty = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
            return NULL;
        }
        if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            free(season);
            return NULL;
        }

        int picked = 0;
        if (ep_id > 0) {
            for (int i = 0; i < season->ep_cnt; ++i) {
                if (season->eps[i].ep_id == ep_id) { picked = i; break; }
            }
        }
        const BsPgcEpisode *ep = &season->eps[picked];
        ep_id = ep->ep_id;
        cid = ep->cid;
        aid = ep->aid;
        if (ep->bvid[0]) snprintf(bvid, sizeof bvid, "%s", ep->bvid);
        if (ep->dur_s > 0) cur_dur_ms = (int64_t)ep->dur_s * 1000LL;

        int64_t log_sid = season->season_id;
        int followed = season->is_followed;
        if (bs_auth_is_login() && season->season_id > 0) {
            int uf = 0;
            if (bs_pgc_user_status(season->season_id, &uf) == 0) followed = uf;
        }

        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            g_pgc_season = *season;
            g_open_season_id = season->season_id;
            g_open_ep_id = ep_id;
            g_open_cid = cid;
            g_open_aid = aid;
            if (bvid[0]) snprintf(g_open_bvid, sizeof g_open_bvid, "%s", bvid);
            if (ep->long_title[0]) snprintf(g_pl_title, sizeof g_pl_title, "%s %s - %s", ep->title, ep->long_title, season->title);
            else snprintf(g_pl_title, sizeof g_pl_title, "%s - %s", ep->title, season->title);
            snprintf(g_pgc_badge, sizeof g_pgc_badge, "%s %s", season->score_str, season->index_show);
            snprintf(g_pl_up, sizeof g_pl_up, "%s", g_pgc_badge[1] ? g_pgc_badge : "番剧/影视");
            snprintf(g_aux_desc, sizeof g_aux_desc, "%s", season->evaluate);
            g_pgc_followed = followed;
            g_part_cnt = season->ep_cnt < BS_PGC_MAX_EPS ? season->ep_cnt : BS_PGC_MAX_EPS;
            g_part_idx = picked;
            for (int i = 0; i < g_part_cnt; ++i) {
                memset(&g_parts[i], 0, sizeof g_parts[i]);
                snprintf(g_parts[i].bvid, sizeof g_parts[i].bvid, "%s", season->eps[i].bvid);
                g_parts[i].cid = season->eps[i].cid;
                g_parts[i].ep_id = season->eps[i].ep_id;
                if (season->eps[i].long_title[0]) {
                    snprintf(g_parts[i].title, sizeof g_parts[i].title, "%s %s",
                             season->eps[i].title, season->eps[i].long_title);
                } else {
                    snprintf(g_parts[i].title, sizeof g_parts[i].title, "%s", season->eps[i].title);
                }
                if (season->eps[i].badge[0]) {
                    snprintf(g_parts[i].sub, sizeof g_parts[i].sub, "[%s]", season->eps[i].badge);
                } else {
                    snprintf(g_parts[i].sub, sizeof g_parts[i].sub, "第%d话", i + 1);
                }
                g_parts[i].dur_s = season->eps[i].dur_s;
            }
            g_pl_dur_ms = cur_dur_ms;
            g_parts_dirty = 1;
            g_aux_dirty = 1;
            g_pgc_dirty = 1;
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(season);

        dm_clear();
        sub_clear();
        char perr[128] = { 0 };
        int rc = bs_pgc_play_begin(ep_id, cid, aid, 16, explicit_start_ms, perr, sizeof perr);
        if (rc == 0 && g_speed_idx > 0 && g_speed_idx < 5) pl_set_speed(k_speeds[g_speed_idx]);
        app_log("[APP] PGC_PLAY sid=%lld ep=%lld cid=%lld rc=%d err=%s",
                (long long)log_sid, (long long)ep_id, (long long)cid, rc, perr);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (rc == 0) {
                snprintf(g_pl_status, sizeof g_pl_status, "播放中 360P");
            } else {
                snprintf(g_pl_status, sizeof g_pl_status, "%s",
                         perr[0] ? perr : "该剧集暂不可播（可能需大会员）");
            }
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        if (rc != 0 || gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

        if (cid > 0) {
            char dm_url[256];
            snprintf(dm_url, sizeof dm_url, BS_EP_DM_SEG_FMT, (long long)cid, 1);
            uint8_t *dm_buf = NULL; size_t dm_len = 0;
            if (bs_http_get_bytes_cancel(dm_url, NULL, &dm_buf, &dm_len, &g_play_gen, gen) == 0 &&
                dm_buf && dm_len > 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
                if (dm_load_seg(dm_buf, dm_len) == 0) {
                    pthread_mutex_lock(&g_app_mu);
                    if (gen == g_play_gen) { g_dm_loaded_mask = 1ULL; g_dm_last_seg = 1; }
                    pthread_mutex_unlock(&g_app_mu);
                }
            }
            free(dm_buf);
        }
        for (int wi = 0; wi < 30; ++wi) {
            if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;
            if (!pl_is_running() || vdec_decoded_count() > 0) break;
            struct timespec ts = { 0, 50 * 1000000L };
            nanosleep(&ts, NULL);
        }
        if (aid > 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) && pl_is_running()) {
            char *rjs = NULL;
            PlayerComment cmts[12];
            int ccnt = 0;
            if (bs_comment_page_cancel(aid, 1, 12, g_cmt_sort_hot, &rjs, &g_play_gen, gen) == 0 && rjs) {
                ccnt = parse_comments_json(rjs, cmts, 12);
            }
            if (rjs) bs_http_free(rjs);
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                if (ccnt > 0) memcpy(g_comments, cmts, (size_t)ccnt * sizeof(PlayerComment));
                g_comments_cnt = ccnt;
                g_cmt_page = 1;
                g_cmt_has_more = (ccnt >= 12) ? 1 : 0;
                g_comments_dirty = 1;
                g_comments_loaded = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
        }
        return NULL;
    }

    /* 优先级 1：拉取详情+分P（支持 av 号与 BV 号） */
    int64_t up_mid = 0;
    BsVideoDetail *detail = (BsVideoDetail *)calloc(1, sizeof *detail);
    int drc = detail ? ((!bvid[0] && aid > 0) ? bs_video_detail_by_aid(aid, detail)
                                             : bs_video_detail(bvid, detail))
                     : -1;
    if (drc == 0 && detail) {
        if (detail->redirect_ep_id > 0) {
            ep_id = detail->redirect_ep_id;
            season_id = 0;
            is_pgc = 1;
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                g_open_is_pgc = 1;
                g_open_ep_id = ep_id;
                g_open_season_id = 0;
            }
            pthread_mutex_unlock(&g_app_mu);
            free(detail);
            app_log("[APP] UGC_REDIRECT_PGC bvid=%s -> ep=%lld", bvid, (long long)ep_id);
            goto run_pgc_play;
        }
        aid = detail->aid;
        up_mid = detail->up_mid;
        if (!bvid[0] && detail->bvid[0]) snprintf(bvid, sizeof bvid, "%s", detail->bvid);
        if (cid <= 0) cid = detail->cid;
        if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            free(detail);
            return NULL;
        }

        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            snprintf(g_open_bvid, sizeof g_open_bvid, "%s", bvid);
            if (detail->title[0]) snprintf(g_pl_title, sizeof g_pl_title, "%s", detail->title);
            if (detail->up[0]) snprintf(g_pl_up, sizeof g_pl_up, "%s", detail->up);
            g_pl_up_mid = detail->up_mid;
            snprintf(g_aux_desc, sizeof g_aux_desc, "%s", detail->desc);
            g_part_cnt = 0;
            g_part_idx = 0;
            int pc = detail->page_cnt < BS_MAX_PARTS ? detail->page_cnt : BS_MAX_PARTS;
            for (int i = 0; i < pc; ++i) {
                snprintf(g_parts[i].bvid, sizeof g_parts[i].bvid, "%s", bvid);
                g_parts[i].cid = detail->pages[i].cid;
                g_parts[i].ep_id = 0;
                snprintf(g_parts[i].title, sizeof g_parts[i].title, "%s", detail->pages[i].part);
                snprintf(g_parts[i].sub, sizeof g_parts[i].sub, "P%d", detail->pages[i].page > 0 ? detail->pages[i].page : (i + 1));
                g_parts[i].dur_s = detail->pages[i].duration_s;
                if (g_parts[i].cid == cid) {
                    g_part_idx = i;
                    if (g_parts[i].dur_s > 0) cur_dur_ms = (int64_t)g_parts[i].dur_s * 1000LL;
                }
            }
            g_part_cnt = pc;
            if (cur_dur_ms <= 0 && detail->duration_s > 0) cur_dur_ms = (int64_t)detail->duration_s * 1000LL;
            g_pl_dur_ms = cur_dur_ms;
            g_parts_dirty = 1;
            g_aux_dirty = 1;
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    free(detail);

    if (cid <= 0) {
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            snprintf(g_pl_status, sizeof g_pl_status, "获取视频信息失败");
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        return NULL;
    }

    int cst = 0;
    int64_t cbytes = 0;
    int cached = (cs_task_get(bvid, cid, &cst, &cbytes) == 0 && cst == CS_ST_DONE)
                 ? 2 : (cache_is_active_or_queued(bvid, cid) ? 1 : 0);

    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        g_open_cid = cid;
        g_open_aid = aid;
        if (g_cache_state == 0 && cached) g_cache_state = cached;
    }
    pthread_mutex_unlock(&g_app_mu);

    /* 优先级 2：读取断点续播位置 + 多轨字幕元数据 */
    int64_t start_ms = explicit_start_ms;
    BsPlayInfo pinfo;
    memset(&pinfo, 0, sizeof pinfo);
    if (bs_play_info(bvid, cid, cur_dur_ms, &pinfo) == 0) {
        if (start_ms <= 0 && pinfo.last_play_time_ms > 3000 &&
            (pinfo.last_play_cid <= 0 || pinfo.last_play_cid == cid)) {
            start_ms = pinfo.last_play_time_ms;
        }
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            g_sub_track_cnt = pinfo.subtitle_cnt;
            if (pinfo.subtitle_cnt > 0) {
                memcpy(g_sub_tracks, pinfo.subtitles, (size_t)pinfo.subtitle_cnt * sizeof(BsSubtitleTrack));
            }
            g_sub_track_idx = (g_sub_pref_on && g_sub_track_cnt > 0) ? 0 : -1;
            g_sub_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    if (start_ms <= 0) {
        start_ms = lookup_local_progress(bvid, cid, cur_dur_ms);
    }
    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

    /* 优先级 3：起播视频流并拉取当前分段弹幕 */
    dm_clear();
    sub_clear();
    int rc = bs_play_begin(bvid, cid, 16, start_ms);
    if (rc == 0 && g_speed_idx > 0 && g_speed_idx < 5) pl_set_speed(k_speeds[g_speed_idx]);
    app_log("[APP] PLAY bvid=%s aid=%lld cid=%lld start=%lld rc=%d",
            bvid, (long long)aid, (long long)cid, (long long)start_ms, rc);
    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        if (rc == 0 && start_ms > 0) {
            char ts[16];
            pg_player_format_ms(start_ms, ts, sizeof ts);
            snprintf(g_pl_status, sizeof g_pl_status, "续播 %s 360P", ts);
        } else if (rc == 0) {
            snprintf(g_pl_status, sizeof g_pl_status, "播放中 360P");
        } else {
            bs_play_error_text(rc, g_pl_status, (int)sizeof g_pl_status);
        }
        g_player_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);

    if (rc != 0 || gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

    /* 仅拉取起播所在弹幕分段 */
    int init_seg = (int)(start_ms / 360000LL) + 1;
    if (init_seg < 1) init_seg = 1;
    if (init_seg <= 60) {
        char dm_url[256];
        snprintf(dm_url, sizeof dm_url, BS_EP_DM_SEG_FMT, (long long)cid, init_seg);
        uint8_t *dm_buf = NULL;
        size_t dm_len = 0;
        int hrc = bs_http_get_bytes_cancel(dm_url, NULL, &dm_buf, &dm_len, &g_play_gen, gen);
        int drc = -1;
        if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) && hrc == 0 && dm_buf && dm_len > 0) {
            drc = dm_load_seg(dm_buf, dm_len);
            if (drc == 0) {
                pthread_mutex_lock(&g_app_mu);
                if (gen == g_play_gen) {
                    g_dm_loaded_mask = (1ULL << (init_seg - 1));
                    g_dm_last_seg = init_seg;
                }
                pthread_mutex_unlock(&g_app_mu);
            }
        }
        free(dm_buf);
        app_log("[APP] DM cid=%lld seg=%d hrc=%d bytes=%zu drc=%d",
                (long long)cid, init_seg, hrc, dm_len, drc);
    }

    /* 严格等待首帧视频解码出画（至多 1500ms），再拉取字幕、在看人数、互动状态、标签/AI总结、相关推荐、评论与雪碧图 */
    for (int wi = 0; wi < 30; ++wi) {
        if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;
        if (!pl_is_running() || vdec_decoded_count() > 0) break;
        struct timespec ts = { 0, 50 * 1000000L };
        nanosleep(&ts, NULL);
    }
    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) || !pl_is_running()) return NULL;

    /* 0. 若用户开启了字幕偏好且存在字幕轨，拉取首轨 */
    if (g_sub_pref_on && g_sub_track_cnt > 0) {
        load_sub_track_blocking(0, gen);
    }

    /* 1. 互动与关注状态回显（赞/币/藏/关注） */
    if (aid > 0 && bs_auth_is_login()) {
        BsVideoRelation rel;
        if (bs_video_relation_cancel(aid, bvid, &rel, &g_play_gen, gen) == 0 &&
            gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                g_rel_like = rel.like;
                g_rel_coin = rel.coin;
                g_rel_fav = rel.favorite;
                g_rel_follow = rel.attention;
                g_triple_state = (rel.like && rel.coin > 0 && rel.favorite) ? 1 : 0;
                g_interact_dirty = 1;
                g_follow_dirty = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
        }
    }

    /* 1b. 在看人数、视频标签与 AI 总结 */
    if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        char online[32] = { 0 };
        if (bs_online_total_cancel(bvid, cid, online, sizeof online, &g_play_gen, gen) == 0 && online[0] &&
            gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                snprintf(g_pl_status, sizeof g_pl_status, "%s人在看 · 360P", online);
                g_player_dirty = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
        }

        char tags[12][48];
        int tcnt = (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE))
                       ? bs_video_tags_cancel(bvid, cid, tags, 12, &g_play_gen, gen)
                       : 0;
        BsAiSummary ai;
        memset(&ai, 0, sizeof ai);
        if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            bs_ai_conclusion_cancel(bvid, cid, up_mid, &ai, &g_play_gen, gen);
        }
        if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            pthread_mutex_lock(&g_app_mu);
            if (gen == g_play_gen) {
                g_aux_tag_cnt = tcnt > 0 ? tcnt : 0;
                for (int i = 0; i < g_aux_tag_cnt; ++i) snprintf(g_aux_tags[i], sizeof g_aux_tags[i], "%s", tags[i]);
                g_aux_ai = ai;
                g_aux_dirty = 1;
            }
            pthread_mutex_unlock(&g_app_mu);
        }
    }

    /* 2. 相关推荐列表 */
    if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        char *rel_js = NULL;
        if (bs_related_videos_cancel(bvid, &rel_js, &g_play_gen, gen) == 0 && rel_js) {
            AppVideoItem parsed[APP_MAX_REL];
            int rcnt = parse_video_list(rel_js, 0, parsed, APP_MAX_REL);
            bs_http_free(rel_js);
            if (gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
                pthread_mutex_lock(&g_app_mu);
                if (gen == g_play_gen) {
                    g_related_cnt = 0;
                    for (int i = 0; i < rcnt && i < APP_MAX_REL; ++i) {
                        if (strcmp(parsed[i].bvid, bvid) == 0) continue;
                        int idx = g_related_cnt++;
                        snprintf(g_related[idx].bvid, sizeof g_related[idx].bvid, "%s", parsed[i].bvid);
                        g_related[idx].cid = parsed[i].cid;
                        snprintf(g_related[idx].title, sizeof g_related[idx].title, "%s", parsed[i].title);
                        snprintf(g_related[idx].sub, sizeof g_related[idx].sub, "%s", parsed[i].up);
                        g_related[idx].dur_s = parsed[i].dur_s;
                    }
                    g_related_dirty = 1;
                }
                pthread_mutex_unlock(&g_app_mu);
            }
        } else if (rel_js) {
            bs_http_free(rel_js);
        }
    }

    /* 3. 评论第 1 页 */
    if (aid > 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        char *rjs = NULL;
        int rrc = bs_comment_page_cancel(aid, 1, 12, g_cmt_sort_hot, &rjs, &g_play_gen, gen);
        PlayerComment cmts[12];
        int ccnt = 0;
        if (rrc == 0 && rjs) {
            ccnt = parse_comments_json(rjs, cmts, 12);
        }
        if (rjs) bs_http_free(rjs);
        app_log("[APP] REPLY aid=%lld rc=%d cnt=%d", (long long)aid, rrc, ccnt);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (ccnt > 0) memcpy(g_comments, cmts, (size_t)ccnt * sizeof(PlayerComment));
            g_comments_cnt = ccnt;
            g_cmt_page = 1;
            g_cmt_has_more = (ccnt >= 12) ? 1 : 0;
            g_cmt_sub_mode = 0;
            g_cmt_sub_root = 0;
            g_comments_dirty = 1;
            g_comments_loaded = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }

    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) || !pl_is_running()) return NULL;

    /* 4. 雪碧图预览 */
    char vs_url[256];
    snprintf(vs_url, sizeof vs_url, BS_EP_VIDEOSHOT_FMT, bvid, (long long)cid);
    char *vs_js = NULL;
    if (bs_http_get_json_cancel(vs_url, NULL, &vs_js, &g_play_gen, gen) == 0 && vs_js) {
        char img_url[320] = { 0 };
        extract_first_vs_image(vs_js, img_url, sizeof img_url);
        uint8_t *sjpg = NULL;
        size_t slen = 0;
        if (img_url[0] && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
            bs_http_get_bytes_cancel(img_url, NULL, &sjpg, &slen, &g_play_gen, gen);
        }
        app_log("[APP] VIDEOSHOT cid=%lld jpg=%zu", (long long)cid, slen);
        size_t vs_len = strlen(vs_js);
        char *vs_copy = (char *)malloc(vs_len + 1u);
        if (vs_copy) memcpy(vs_copy, vs_js, vs_len + 1u);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            free(g_vs_json);
            free(g_vs_jpg);
            g_vs_json = vs_copy;
            g_vs_jpg = sjpg;
            g_vs_jpg_len = slen;
            g_vs_dirty = 1;
            vs_copy = NULL;
            sjpg = NULL;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(vs_copy);
        free(sjpg);
        bs_http_free(vs_js);
    } else if (vs_js) {
        bs_http_free(vs_js);
    }
    return NULL;
}

static void open_video_common(const char *bvid, int64_t cid, int64_t aid, int is_pgc,
                              int64_t season_id, int64_t ep_id, const char *title,
                              const char *up, int64_t dur_ms, int64_t start_ms,
                              int offline, int preserve_queue)
{
    if (!is_pgc && (!bvid || !bvid[0]) && aid <= 0) return;
    if (is_pgc && season_id <= 0 && ep_id <= 0) return;
    if (pl_is_running()) {
        save_local_progress_now(g_open_bvid, g_open_cid, pl_master_pts_ms(), g_pl_dur_ms);
    }
    pl_stop();
    uint32_t gen = __atomic_add_fetch(&g_play_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_play_th_active) {
        pthread_join(g_play_th, NULL);
        g_play_th_active = 0;
    }
    if (g_dm_th_active) {
        pthread_join(g_dm_th, NULL);
        g_dm_th_active = 0;
    }

    /* 切换视频时立刻清空上一视频的播放流缓存，杜绝跨视频缓存/播客串流；若处于播客态先复位状态标志 */
    bs_play_clear_last_config();
    if (pg_podcast_is_active()) {
        ls_set_podcast_mode(0);
    }

    g_speed_idx = (g_prefs.speed_idx >= 0 && g_prefs.speed_idx < 5) ? g_prefs.speed_idx : 0;
    int cst = 0;
    int64_t cbytes = 0;
    int cached = 0;
    if (!is_pgc && bvid && bvid[0] && cid > 0) {
        if (cs_task_get(bvid, cid, &cst, &cbytes) == 0 && cst == CS_ST_DONE) {
            cached = 2;
        } else if (cache_is_active_or_queued(bvid, cid)) {
            cached = 1;
        }
    }

    pthread_mutex_lock(&g_app_mu);
    if (!preserve_queue) {
        g_queue_kind = 0;
        g_queue_cnt = 0;
        g_queue_idx = 0;
    }
    snprintf(g_open_bvid, sizeof g_open_bvid, "%s", bvid ? bvid : "");
    g_open_cid = cid;
    g_open_aid = aid;
    g_open_is_pgc = is_pgc ? 1 : 0;
    g_open_season_id = season_id;
    g_open_ep_id = ep_id;
    g_open_start_ms = start_ms > 0 ? start_ms : 0;
    g_open_offline = offline ? 1 : 0;
    g_is_offline_play = offline ? 1 : 0;
    g_resume_pending = 0;
    g_resume_pos_ms = 0;
    g_resume_was_paused = 0;
    g_resume_speed = 1.0f;
    g_triple_state = 0;
    g_rel_like = 0;
    g_rel_coin = 0;
    g_rel_fav = 0;
    g_rel_toview = (preserve_queue && g_queue_kind == 1) ? 1 : 0;
    g_rel_follow = 0;
    g_pgc_followed = 0;
    g_pgc_badge[0] = '\0';
    int init_toview = g_rel_toview;
    g_interact_dirty = 1;
    g_follow_dirty = 1;
    g_pgc_dirty = 1;
    g_cache_state = offline ? 2 : cached;
    snprintf(g_pl_title, sizeof g_pl_title, "%s", title ? title : (bvid && bvid[0] ? bvid : "加载中..."));
    snprintf(g_pl_up, sizeof g_pl_up, "%s", up ? up : (is_pgc ? "番剧/影视" : "UP主"));
    g_pl_up_mid = 0;
    snprintf(g_pl_status, sizeof g_pl_status, offline ? "正在加载离线缓存..." : "正在解析播放地址...");
    g_pl_dur_ms = dur_ms > 0 ? dur_ms : 0;
    g_player_dirty = 1;
    g_aux_desc[0] = '\0';
    memset(&g_aux_ai, 0, sizeof g_aux_ai);
    g_aux_tag_cnt = 0;
    g_aux_dirty = 1;
    g_sub_track_cnt = 0;
    g_sub_track_idx = -1;
    g_sub_dirty = 1;
    g_comments_cnt = 0;
    g_comments_dirty = 0;
    g_comments_loaded = 0;
    g_cmt_page = 1;
    g_cmt_has_more = 1;
    g_cmt_sub_mode = 0;
    g_cmt_sub_root = 0;
    g_part_cnt = 0;
    g_part_idx = 0;
    g_parts_dirty = 1;
    g_related_cnt = 0;
    g_related_dirty = 1;
    g_fav_cnt = 0;
    g_fav_dirty = 0;
    g_dm_loaded_mask = 0;
    g_dm_last_seg = 1;
    free(g_vs_json); g_vs_json = NULL;
    free(g_vs_jpg); g_vs_jpg = NULL;
    g_vs_jpg_len = 0;
    g_vs_dirty = 0;
    pthread_mutex_unlock(&g_app_mu);

    g_last_hb_ms = 0;
    g_pl_err_shown = 0;
    g_eof_handled = 0;
    sub_clear();
    page_cinema_reset_crop();
    page_cinema_set_meta(title ? title : "播放中");
    pg_podcast_set_meta(title ? title : "播放中", up ? up : "UP主");
    ui_show(PAGE_PLAYER);
    pg_player_set_video_ready(0);
    pg_player_set_speed(k_speeds[g_speed_idx]);
    pg_player_set_danmaku(vdec_danmaku_enabled());
    pg_player_set_interact_state(0, 0, 0, init_toview);
    pg_player_set_pgc_mode(is_pgc, 0, is_pgc ? "番剧/影视" : NULL);
    pg_player_set_cache_state(offline ? 2 : cached);
    pg_player_set_parts(NULL, 0, 0);
    pg_player_set_related(NULL, 0);
    pg_player_set_aux_info("", NULL, NULL, 0);
    pg_player_set_subtitle_label("无字幕", 0);
    pg_player_set_meta(g_pl_title, g_pl_up,
                       offline ? "正在加载离线缓存..." : "正在加载播放流...");
    pg_player_set_progress(0, dur_ms > 0 ? dur_ms : 0);

    DmConfig dm;
    dm_get_config(&dm);
    pg_player_set_dm_settings(dm.opacity_pct, dm.max_tracks, dm.speed_pct, dm.font_delta, g_loop_mode);

    if (pthread_create(&g_play_th, NULL, play_worker_fn, (void *)(uintptr_t)gen) == 0) {
        g_play_th_active = 1;
    }
}

void app_ctrl_open_video(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s)
{
    open_video_common(bvid, cid, 0, 0, 0, 0, title, up, dur_s > 0 ? (int64_t)dur_s * 1000LL : 0, 0, 0, 0);
}

void app_ctrl_open_video_at(const char *bvid, int64_t cid, const char *title, const char *up, int dur_s, int64_t start_ms)
{
    open_video_common(bvid, cid, 0, 0, 0, 0, title, up, dur_s > 0 ? (int64_t)dur_s * 1000LL : 0, start_ms, 0, 0);
}

void app_ctrl_open_video_by_aid(int64_t aid)
{
    if (aid <= 0) return;
    char title[32];
    snprintf(title, sizeof title, "av%lld", (long long)aid);
    open_video_common("", 0, aid, 0, 0, 0, title, "UP主", 0, 0, 0, 0);
}

void app_ctrl_open_pgc(int64_t season_id, int64_t ep_id, const char *title)
{
    if (season_id <= 0 && ep_id <= 0) return;
    open_video_common("", 0, 0, 1, season_id, ep_id, title ? title : "番剧/影视", "番剧/影视", 0, 0, 0, 0);
}

void app_ctrl_open_offline_video(const char *bvid, int64_t cid, const char *title, const char *up, int64_t dur_ms)
{
    open_video_common(bvid, cid, 0, 0, 0, 0, title, up, dur_ms, 0, 1, 0);
}

void app_ctrl_set_play_queue(const AppQueueItem *items, int n, int cur_idx, int kind)
{
    if (!items || n <= 0 || cur_idx < 0 || cur_idx >= n) return;
    int cap = n < APP_MAX_QUEUE ? n : APP_MAX_QUEUE;
    pthread_mutex_lock(&g_app_mu);
    memcpy(g_queue, items, (size_t)cap * sizeof(AppQueueItem));
    g_queue_cnt = cap;
    g_queue_idx = cur_idx;
    g_queue_kind = kind;
    pthread_mutex_unlock(&g_app_mu);

    const AppQueueItem *it = &items[cur_idx];
    open_video_common(it->bvid, it->cid, it->aid, it->is_pgc, it->season_id, it->ep_id,
                      it->title, it->up, it->dur_s > 0 ? (int64_t)it->dur_s * 1000LL : 0,
                      it->start_ms, it->offline, 1);
}

void app_ctrl_cycle_speed(void)
{
    g_speed_idx = (g_speed_idx + 1) % 5;
    float sp = k_speeds[g_speed_idx];
    pl_set_speed(sp);
    pg_player_set_speed(sp);
    page_cinema_set_speed(sp);
    app_log("[APP] SPEED %.2fx", sp);
}

void app_ctrl_set_temp_speed(float sp)
{
    if (sp < 0.25f) return;
    pl_set_speed(sp);
    pg_player_set_speed(sp);
    page_cinema_set_speed(sp);
}

float app_ctrl_speed(void)
{
    return k_speeds[g_speed_idx];
}

void app_ctrl_toggle_danmaku(void)
{
    int on = vdec_danmaku_enabled() ? 0 : 1;
    vdec_set_danmaku_enabled(on);
    pg_player_set_danmaku(on);
    page_cinema_set_danmaku(on);
    app_log("[APP] DANMAKU on=%d", on);
}

int app_ctrl_danmaku_on(void)
{
    return vdec_danmaku_enabled();
}

void app_ctrl_enter_podcast(void)
{
    char bv[32], title[192], up[64];
    int64_t cid = 0, ep_id = 0, resume_pos = 0;
    int offline = 0, is_pgc = 0;
    pthread_mutex_lock(&g_app_mu);
    snprintf(bv, sizeof bv, "%s", g_open_bvid);
    cid = g_open_cid;
    ep_id = g_open_ep_id;
    offline = g_open_offline || g_is_offline_play;
    is_pgc = g_open_is_pgc;
    resume_pos = g_resume_pos_ms;
    snprintf(title, sizeof title, "%s", g_pl_title);
    snprintf(up, sizeof up, "%s", g_pl_up);
    pthread_mutex_unlock(&g_app_mu);

    int64_t cur_pos = pl_is_running() ? pl_master_pts_ms() : resume_pos;
    if (cur_pos < 0) cur_pos = 0;

    PlayConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    int found = 0;
    if (bv[0] && cid > 0 && bs_play_last_config_for(bv, cid, &cfg) == 0) {
        found = 1;
    } else if (is_pgc) {
        char pkey[32];
        int64_t id_key = (cid > 0) ? cid : ep_id;
        snprintf(pkey, sizeof pkey, "ep_%lld", (long long)(ep_id > 0 ? ep_id : id_key));
        if (id_key > 0 && bs_play_last_config_for(pkey, id_key, &cfg) == 0) {
            found = 1;
        }
    }
    /* 离线缓存兜底：即使刚停播或尚未写入 last_config，直接从本地缓存清单重建 PlayConfig */
    if (!found && offline && bv[0] && cid > 0) {
        if (cs_verify_fast(bv, cid) == 0 && cs_build_play_config(bv, cid, cur_pos, &cfg) == 0) {
            bs_play_set_last_config(bv, cid, &cfg);
            found = 1;
        }
    }
    if (!found) {
        app_log("[APP] PODCAST_ENTER_FAIL offline=%d pgc=%d bvid=%s cid=%lld ep=%lld",
                offline, is_pgc, bv, (long long)cid, (long long)ep_id);
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请等待视频流就绪后再切播客");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        if (ui_current() == PAGE_CINEMA) {
            page_cinema_touch();
            page_cinema_set_meta("请等待视频流就绪后再切播客");
        }
        return;
    }
    cfg.start_ms = cur_pos;
    pg_podcast_set_meta(title, up);
    pg_podcast_enter_cfg(&cfg);
}

typedef struct {
    int kind; /* 0=like 1=coin 2=toview 3=triple */
    int64_t aid;
    char bvid[32];
    int val;
    uint32_t gen;
} InteractJob;

static void *interact_worker_fn(void *arg)
{
    InteractJob *j = (InteractJob *)arg;
    int kind = j->kind, val = j->val;
    int64_t aid = j->aid;
    uint32_t gen = j->gen;
    char bv[32];
    snprintf(bv, sizeof bv, "%s", j->bvid);
    free(j);

    int rc = -1;
    if (kind == 0) rc = bs_like_video(aid, val);
    else if (kind == 1) rc = bs_coin_video(aid, 1, 0);
    else if (kind == 2) rc = val ? bs_toview_add(aid, bv) : bs_toview_del(aid);
    else if (kind == 3) rc = bs_triple(aid);
    else if (kind == 4) rc = bs_relation_modify(aid, val);
    else if (kind == 5) rc = bs_pgc_follow_modify(aid, val);

    app_log("[APP] INTERACT kind=%d id=%lld val=%d rc=%d", kind, (long long)aid, val, rc);
    pthread_mutex_lock(&g_app_mu);
    if (kind == 4) {
        if (rc == 0) {
            if (g_pl_up_mid == aid) {
                g_rel_follow = val ? 1 : 0;
                g_follow_dirty = 1;
            }
            if (g_sp_mid == aid) {
                g_sp_info.is_followed = val ? 1 : 0;
                g_sp_info_dirty = 1;
            }
            snprintf(g_pl_status, sizeof g_pl_status, val ? "已关注 UP 主" : "已取消关注");
        } else if (rc == -101) {
            snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        } else {
            snprintf(g_pl_status, sizeof g_pl_status, "关注操作失败(%d)", rc);
        }
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return NULL;
    }
    if (kind == 5) {
        if (rc == 0) {
            if (g_open_season_id == aid) {
                g_pgc_followed = val ? 1 : 0;
                g_pgc_dirty = 1;
            }
            snprintf(g_pl_status, sizeof g_pl_status, val ? "已追番/追剧" : "已取消追番");
        } else if (rc == -101) {
            snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        } else {
            snprintf(g_pl_status, sizeof g_pl_status, "追番操作失败(%d)", rc);
        }
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return NULL;
    }
    if (gen == g_play_gen) {
        if (rc == 0) {
            if (kind == 0) {
                g_rel_like = val ? 1 : 0;
                snprintf(g_pl_status, sizeof g_pl_status, val ? "点赞成功!" : "已取消点赞");
            } else if (kind == 1) {
                g_rel_coin = (g_rel_coin < 2) ? (g_rel_coin + 1) : 2;
                snprintf(g_pl_status, sizeof g_pl_status, "投币成功!");
            } else if (kind == 2) {
                g_rel_toview = val ? 1 : 0;
                snprintf(g_pl_status, sizeof g_pl_status, val ? "已加入稍后再看" : "已取消稍后再看");
            } else if (kind == 3) {
                g_rel_like = 1;
                if (g_rel_coin == 0) g_rel_coin = 2;
                g_rel_fav = 1;
                g_triple_state = 1;
                snprintf(g_pl_status, sizeof g_pl_status, "一键三连成功!");
            }
            if (kind != 3) {
                g_triple_state = (g_rel_like && g_rel_coin > 0 && g_rel_fav) ? 1 : 0;
            }
            g_interact_dirty = 1;
        } else if (rc == -101) {
            snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        } else {
            snprintf(g_pl_status, sizeof g_pl_status, "操作失败(%d)", rc);
        }
        g_player_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    return NULL;
}

static void launch_interact(int kind, int val)
{
    if (!bs_auth_is_login()) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    pthread_mutex_lock(&g_app_mu);
    int64_t aid = g_open_aid;
    uint32_t gen = g_play_gen;
    char bv[32];
    snprintf(bv, sizeof bv, "%s", g_open_bvid);
    pthread_mutex_unlock(&g_app_mu);
    if (aid <= 0 && !bv[0]) return;

    if (g_tri_th_active) {
        pthread_join(g_tri_th, NULL);
        g_tri_th_active = 0;
    }
    InteractJob *j = (InteractJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->kind = kind;
    j->aid = aid;
    j->val = val;
    j->gen = gen;
    snprintf(j->bvid, sizeof j->bvid, "%s", bv);
    if (pthread_create(&g_tri_th, NULL, interact_worker_fn, j) == 0) {
        g_tri_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_toggle_like(void)
{
    int next = g_rel_like ? 0 : 1;
    launch_interact(0, next);
}

void app_ctrl_coin(void)
{
    launch_interact(1, 1);
}

void app_ctrl_toview_add(void)
{
    int next = g_rel_toview ? 0 : 1;
    launch_interact(2, next);
}

void app_ctrl_triple(void)
{
    launch_interact(3, 1);
}

typedef struct {
    int mode; /* 0=load folders, 1=toggle folder */
    int64_t uid;
    int64_t aid;
    int64_t media_id;
    int add;
    uint32_t gen;
} FavJob;

static void *fav_worker_fn(void *arg)
{
    FavJob *j = (FavJob *)arg;
    int mode = j->mode;
    int64_t uid = j->uid, aid = j->aid, mid = j->media_id;
    int add = j->add;
    uint32_t gen = j->gen;
    free(j);

    if (mode == 1) {
        int rc = bs_fav_deal(aid, add ? mid : 0, add ? 0 : mid);
        app_log("[APP] FAV_DEAL aid=%lld mid=%lld add=%d rc=%d",
                (long long)aid, (long long)mid, add, rc);
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            snprintf(g_pl_status, sizeof g_pl_status,
                     rc == 0 ? (add ? "已移入收藏夹" : "已从收藏夹移出") : "收藏操作失败(%d)", rc);
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }

    BsFavFolder flds[24];
    int n = bs_fav_folders_all(uid, aid, flds, 24);
    if (n >= 0 && gen == __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) {
        int any_fav = 0;
        for (int i = 0; i < n; ++i) {
            if (flds[i].fav_state) { any_fav = 1; break; }
        }
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            if (n > 0) memcpy(g_fav_folders, flds, (size_t)n * sizeof(BsFavFolder));
            g_fav_cnt = n;
            g_fav_dirty = 1;
            g_rel_fav = any_fav;
            g_triple_state = (g_rel_like && g_rel_coin > 0 && g_rel_fav) ? 1 : 0;
            g_interact_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    return NULL;
}

static void launch_fav_job(int mode, int64_t media_id, int add)
{
    if (!bs_auth_is_login()) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    const char *uid_s = bs_auth_uid();
    int64_t uid = uid_s ? strtoll(uid_s, NULL, 10) : 0;
    pthread_mutex_lock(&g_app_mu);
    int64_t aid = g_open_aid;
    uint32_t gen = g_play_gen;
    pthread_mutex_unlock(&g_app_mu);
    if (uid <= 0 || aid <= 0) return;

    if (g_fav_th_active) {
        pthread_join(g_fav_th, NULL);
        g_fav_th_active = 0;
    }
    FavJob *j = (FavJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->mode = mode;
    j->uid = uid;
    j->aid = aid;
    j->media_id = media_id;
    j->add = add;
    j->gen = gen;
    if (pthread_create(&g_fav_th, NULL, fav_worker_fn, j) == 0) {
        g_fav_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_load_fav_folders(void)
{
    pg_player_open_fav_picker();
    launch_fav_job(0, 0, 0);
}

void app_ctrl_fav_toggle(int64_t media_id, int add)
{
    launch_fav_job(1, media_id, add);
}

static void launch_follow_job(int kind, int64_t target_id, int val)
{
    if (!bs_auth_is_login()) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请先扫码登录");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    if (target_id <= 0) return;

    pthread_mutex_lock(&g_app_mu);
    uint32_t gen = g_play_gen;
    pthread_mutex_unlock(&g_app_mu);

    if (g_tri_th_active) {
        pthread_join(g_tri_th, NULL);
        g_tri_th_active = 0;
    }
    InteractJob *j = (InteractJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->kind = kind;
    j->aid = target_id;
    j->val = val;
    j->gen = gen;
    if (pthread_create(&g_tri_th, NULL, interact_worker_fn, j) == 0) {
        g_tri_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_select_part(int idx)
{
    PlayerListEntry p;
    char title[192], up[64];
    int pq_kind = 0, is_pgc = 0;
    int64_t season_id = 0;
    pthread_mutex_lock(&g_app_mu);
    if (idx < 0 || idx >= g_part_cnt) {
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    p = g_parts[idx];
    snprintf(title, sizeof title, "%s - %s", p.sub[0] ? p.sub : p.title, g_pl_title);
    snprintf(up, sizeof up, "%s", g_pl_up);
    pq_kind = g_queue_kind;
    is_pgc = g_open_is_pgc;
    season_id = g_open_season_id;
    pthread_mutex_unlock(&g_app_mu);
    open_video_common(p.bvid, p.cid, 0, is_pgc, is_pgc ? season_id : 0, is_pgc ? p.ep_id : 0,
                      p.title[0] ? p.title : title, up,
                      p.dur_s > 0 ? (int64_t)p.dur_s * 1000LL : 0, 0, 0, pq_kind != 0);
}

typedef struct {
    int idx;
    uint32_t gen;
} SubSwitchJob;

static void *sub_switch_worker_fn(void *arg)
{
    SubSwitchJob *j = (SubSwitchJob *)arg;
    int idx = j->idx;
    uint32_t gen = j->gen;
    free(j);
    load_sub_track_blocking(idx, gen);
    return NULL;
}

void app_ctrl_cycle_subtitle(void)
{
    pthread_mutex_lock(&g_app_mu);
    if (g_sub_track_cnt <= 0) {
        g_sub_track_idx = -1;
        g_sub_pref_on = 0;
        g_sub_dirty = 1;
        snprintf(g_pl_status, sizeof g_pl_status, "当前视频暂无 CC/AI 字幕");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        sub_set_enabled(0);
        return;
    }
    int next = -1;
    if (g_sub_track_idx < 0) next = 0;
    else if (g_sub_track_idx + 1 < g_sub_track_cnt) next = g_sub_track_idx + 1;
    else next = -1;

    g_sub_track_idx = next;
    if (next < 0) {
        g_sub_pref_on = 0;
        g_sub_dirty = 1;
        snprintf(g_pl_status, sizeof g_pl_status, "字幕已关闭");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        sub_set_enabled(0);
        return;
    }
    g_sub_pref_on = 1;
    g_sub_dirty = 1;
    uint32_t gen = g_play_gen;
    snprintf(g_pl_status, sizeof g_pl_status, "加载字幕: %s", g_sub_tracks[next].lan_doc);
    g_player_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);

    if (g_sub_th_active) {
        pthread_join(g_sub_th, NULL);
        g_sub_th_active = 0;
    }
    SubSwitchJob *sj = (SubSwitchJob *)calloc(1, sizeof *sj);
    if (!sj) return;
    sj->idx = next;
    sj->gen = gen;
    if (pthread_create(&g_sub_th, NULL, sub_switch_worker_fn, sj) == 0) {
        g_sub_th_active = 1;
    } else {
        free(sj);
    }
}

void app_ctrl_seek_ms(int64_t pos_ms)
{
    if (pos_ms < 0) pos_ms = 0;
    pthread_mutex_lock(&g_app_mu);
    int64_t dur = g_pl_dur_ms;
    if (dur > 0 && pos_ms > dur) pos_ms = dur;
    g_dm_loaded_mask = 0;
    char ts[16];
    pg_player_format_ms(pos_ms, ts, sizeof ts);
    snprintf(g_pl_status, sizeof g_pl_status, "已跳转至 %s", ts);
    g_player_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);

    dm_clear();
    if (pl_is_running()) pl_seek(pos_ms);
}

void app_ctrl_toggle_follow_up(void)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t mid = g_pl_up_mid;
    int next = g_rel_follow ? 0 : 1;
    pthread_mutex_unlock(&g_app_mu);
    if (mid > 0) launch_follow_job(4, mid, next);
}

void app_ctrl_toggle_pgc_follow(void)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t sid = g_open_season_id;
    int next = g_pgc_followed ? 0 : 1;
    pthread_mutex_unlock(&g_app_mu);
    if (sid > 0) launch_follow_job(5, sid, next);
}

void app_ctrl_open_current_up(void)
{
    pthread_mutex_lock(&g_app_mu);
    int is_pgc = g_open_is_pgc;
    int64_t mid = g_pl_up_mid;
    char name[64];
    snprintf(name, sizeof name, "%s", g_pl_up);
    pthread_mutex_unlock(&g_app_mu);
    if (!is_pgc && mid > 0) {
        app_ctrl_open_space(mid, name);
    }
}

/* ---------------- UP 主空间（顺序防风控 + 懒加载合集） ---------------- */
static int g_sp_seasons_loaded = 0;

typedef struct {
    int64_t mid;
    int64_t season_id;
    int     is_series;
    int     page;
    int     kind; /* 0=more arcs, 1=seasons list, 2=season archives */
    char    name[128];
    uint32_t gen;
} SpaceSubJob;

static void *sp_open_worker_fn(void *arg)
{
    SpaceSubJob *j = (SpaceSubJob *)arg;
    int64_t mid = j->mid;
    uint32_t gen = j->gen;
    free(j);

    /* 顺序请求防 -352/-799：info -> stat -> relation -> face -> archives */
    BsSpaceInfo info;
    memset(&info, 0, sizeof info);
    info.mid = mid;
    int rc_info = bs_space_info(mid, &info);
    if (gen != __atomic_load_n(&g_sp_gen, __ATOMIC_ACQUIRE)) return NULL;
    if (rc_info == 0) {
        bs_space_stat(mid, &info);
        if (bs_auth_is_login()) {
            bs_relation_get(mid, &info.is_followed);
        }
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_sp_gen) {
            g_sp_info = info;
            g_sp_info_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);

        if (info.face[0] && gen == __atomic_load_n(&g_sp_gen, __ATOMIC_ACQUIRE)) {
            char av_url[384];
            if (img_url_cover(av_url, sizeof av_url, info.face, 40, 40) == 0) {
                uint8_t *jpg = NULL;
                size_t jlen = 0;
                if (bs_http_get_bytes(av_url, NULL, &jpg, &jlen) == 0 && jpg) {
                    uint8_t *dec = NULL;
                    int dw = 0, dh = 0;
                    if (sp_decode_jpeg_bgra(jpg, jlen, &dec, &dw, &dh) == 0 && dec) {
                        uint8_t *px = (dw == 40 && dh == 40) ? dec : resize_bgra_nn(dec, dw, dh, 40, 40);
                        if (px != dec) free(dec);
                        if (px) {
                            pthread_mutex_lock(&g_app_mu);
                            if (gen == g_sp_gen) {
                                free(g_sp_av_px);
                                g_sp_av_px = px;
                                g_sp_av_w = 40;
                                g_sp_av_h = 40;
                                g_sp_av_dirty = 1;
                                px = NULL;
                            }
                            pthread_mutex_unlock(&g_app_mu);
                            free(px);
                        }
                    } else {
                        free(dec);
                    }
                    free(jpg);
                }
            }
        }
    }

    if (gen != __atomic_load_n(&g_sp_gen, __ATOMIC_ACQUIRE)) return NULL;
    BsSpaceArchive arcs[12];
    int more = 0;
    int cnt = bs_space_archives(mid, 1, 12, arcs, 12, &more);
    app_log("[APP] SPACE_ARCS mid=%lld cnt=%d more=%d", (long long)mid, cnt, more);
    pthread_mutex_lock(&g_app_mu);
    if (gen == g_sp_gen) {
        if (cnt >= 0) {
            int cp = cnt < 24 ? cnt : 24;
            if (cp > 0) memcpy(g_sp_arcs, arcs, (size_t)cp * sizeof(BsSpaceArchive));
            g_sp_arc_cnt = cp;
            g_sp_arc_page = 1;
            g_sp_arc_more = more ? 1 : 0;
            g_sp_arc_append = 0;
            g_sp_arc_err[0] = '\0';
        } else {
            g_sp_arc_cnt = 0;
            g_sp_arc_more = 0;
            snprintf(g_sp_arc_err, sizeof g_sp_arc_err, "加载投稿失败(%d)", cnt);
        }
        g_sp_arc_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    return NULL;
}

static void *sp_sub_worker_fn(void *arg)
{
    SpaceSubJob *j = (SpaceSubJob *)arg;
    SpaceSubJob req = *j;
    free(j);

    if (req.kind == 0) {
        BsSpaceArchive *arcs = (BsSpaceArchive *)calloc(12, sizeof *arcs);
        int more = 0;
        int cnt = arcs ? bs_space_archives(req.mid, req.page, 12, arcs, 12, &more) : -1;
        pthread_mutex_lock(&g_app_mu);
        if (req.gen == g_sp_gen) {
            if (cnt >= 0) {
                int cp = cnt < 24 ? cnt : 24;
                if (cp > 0) memcpy(g_sp_arcs, arcs, (size_t)cp * sizeof(BsSpaceArchive));
                g_sp_arc_cnt = cp;
                g_sp_arc_page = req.page;
                g_sp_arc_more = more ? 1 : 0;
                g_sp_arc_append = 1;
                g_sp_arc_err[0] = '\0';
            } else {
                g_sp_arc_more = 0;
                snprintf(g_sp_arc_err, sizeof g_sp_arc_err, "翻页失败(%d)", cnt);
            }
            g_sp_arc_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(arcs);
    } else if (req.kind == 1) {
        BsSpaceSeason *seasons = (BsSpaceSeason *)calloc(20, sizeof *seasons);
        int cnt = seasons ? bs_space_seasons_list(req.mid, 1, seasons, 20) : -1;
        app_log("[APP] SPACE_SEASONS mid=%lld cnt=%d", (long long)req.mid, cnt);
        pthread_mutex_lock(&g_app_mu);
        if (req.gen == g_sp_gen) {
            if (cnt >= 0) {
                int cp = cnt < 20 ? cnt : 20;
                if (cp > 0) memcpy(g_sp_seasons, seasons, (size_t)cp * sizeof(BsSpaceSeason));
                g_sp_season_cnt = cp;
                g_sp_seasons_loaded = 1;
                g_sp_season_err[0] = '\0';
            } else {
                g_sp_season_cnt = 0;
                snprintf(g_sp_season_err, sizeof g_sp_season_err, "合集加载失败(%d)", cnt);
            }
            g_sp_season_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(seasons);
    } else if (req.kind == 2) {
        BsSpaceArchive *sarcs = (BsSpaceArchive *)calloc(40, sizeof *sarcs);
        int more = 0;
        int cnt = sarcs ? bs_space_season_archives(req.mid, req.season_id, req.is_series, 1, sarcs, 40, &more) : -1;
        app_log("[APP] SPACE_SEASON_ARCS sid=%lld cnt=%d", (long long)req.season_id, cnt);
        pthread_mutex_lock(&g_app_mu);
        if (req.gen == g_sp_gen) {
            if (cnt >= 0) {
                int cp = cnt < 40 ? cnt : 40;
                if (cp > 0) memcpy(g_sp_sarcs, sarcs, (size_t)cp * sizeof(BsSpaceArchive));
                g_sp_sarc_cnt = cp;
                snprintf(g_sp_sarc_title, sizeof g_sp_sarc_title, "%s", req.name);
                g_sp_sarc_err[0] = '\0';
            } else {
                g_sp_sarc_cnt = 0;
                snprintf(g_sp_sarc_err, sizeof g_sp_sarc_err, "合集内容加载失败(%d)", cnt);
            }
            g_sp_sarc_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        free(sarcs);
    }
    return NULL;
}

static void launch_sp_sub_job(int kind, int64_t mid, int64_t season_id, int is_series, int page, const char *name)
{
    if (g_sp_sub_th_active) {
        pthread_join(g_sp_sub_th, NULL);
        g_sp_sub_th_active = 0;
    }
    SpaceSubJob *j = (SpaceSubJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->kind = kind;
    j->mid = mid;
    j->season_id = season_id;
    j->is_series = is_series;
    j->page = page;
    j->gen = __atomic_load_n(&g_sp_gen, __ATOMIC_ACQUIRE);
    if (name) snprintf(j->name, sizeof j->name, "%s", name);
    if (pthread_create(&g_sp_sub_th, NULL, sp_sub_worker_fn, j) == 0) {
        g_sp_sub_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_open_space(int64_t mid, const char *name)
{
    if (mid <= 0) return;
    if (pl_is_running()) {
        app_ctrl_on_stop_video();
        pl_stop();
    }
    __atomic_add_fetch(&g_play_gen, 1u, __ATOMIC_ACQ_REL);
    uint32_t gen = __atomic_add_fetch(&g_sp_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_sp_th_active) {
        pthread_join(g_sp_th, NULL);
        g_sp_th_active = 0;
    }
    if (g_sp_sub_th_active) {
        pthread_join(g_sp_sub_th, NULL);
        g_sp_sub_th_active = 0;
    }
    pthread_mutex_lock(&g_app_mu);
    g_sp_mid = mid;
    memset(&g_sp_info, 0, sizeof g_sp_info);
    g_sp_info.mid = mid;
    if (name && name[0]) snprintf(g_sp_info.name, sizeof g_sp_info.name, "%s", name);
    g_sp_info_dirty = 0;
    free(g_sp_av_px); g_sp_av_px = NULL;
    g_sp_av_w = 0; g_sp_av_h = 0; g_sp_av_dirty = 0;
    g_sp_arc_cnt = 0; g_sp_arc_page = 1; g_sp_arc_more = 0; g_sp_arc_append = 0; g_sp_arc_dirty = 0;
    g_sp_season_cnt = 0; g_sp_seasons_loaded = 0; g_sp_season_dirty = 0;
    g_sp_sarc_cnt = 0; g_sp_sarc_dirty = 0;
    pthread_mutex_unlock(&g_app_mu);

    ui_show(PAGE_SPACE);
    pg_space_set_loading(mid, name ? name : "UP 主");

    SpaceSubJob *j = (SpaceSubJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->mid = mid;
    j->gen = gen;
    if (pthread_create(&g_sp_th, NULL, sp_open_worker_fn, j) == 0) {
        g_sp_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_space_load_more_arcs(void)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t mid = g_sp_mid;
    int next_p = g_sp_arc_page + 1;
    int more = g_sp_arc_more;
    pthread_mutex_unlock(&g_app_mu);
    if (mid <= 0 || !more) return;
    launch_sp_sub_job(0, mid, 0, 0, next_p, NULL);
}

void app_ctrl_space_load_seasons(void)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t mid = g_sp_mid;
    int loaded = g_sp_seasons_loaded;
    if (loaded) g_sp_season_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
    if (mid <= 0 || loaded) return;
    launch_sp_sub_job(1, mid, 0, 0, 1, NULL);
}

void app_ctrl_space_open_season(int64_t id, int is_series, const char *name)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t mid = g_sp_mid;
    pthread_mutex_unlock(&g_app_mu);
    if (mid <= 0 || id <= 0) return;
    launch_sp_sub_job(2, mid, id, is_series, 1, name ? name : "合集");
}

void app_ctrl_space_play_season_archive(int idx)
{
    AppQueueItem *q = (AppQueueItem *)calloc(APP_MAX_QUEUE, sizeof *q);
    if (!q) return;
    int n = 0;
    char up_name[64];
    pthread_mutex_lock(&g_app_mu);
    if (idx < 0 || idx >= g_sp_sarc_cnt) {
        pthread_mutex_unlock(&g_app_mu);
        free(q);
        return;
    }
    snprintf(up_name, sizeof up_name, "%s", g_sp_info.name[0] ? g_sp_info.name : "UP 主");
    n = g_sp_sarc_cnt < APP_MAX_QUEUE ? g_sp_sarc_cnt : APP_MAX_QUEUE;
    for (int i = 0; i < n; ++i) {
        snprintf(q[i].bvid, sizeof q[i].bvid, "%s", g_sp_sarcs[i].bvid);
        q[i].aid = g_sp_sarcs[i].aid;
        q[i].cid = g_sp_sarcs[i].cid;
        q[i].dur_s = g_sp_sarcs[i].dur_s;
        snprintf(q[i].title, sizeof q[i].title, "%s", g_sp_sarcs[i].title);
        snprintf(q[i].up, sizeof q[i].up, "%s", up_name);
    }
    pthread_mutex_unlock(&g_app_mu);

    app_ctrl_set_play_queue(q, n, idx, 4);
    if (idx < n) {
        open_video_common(q[idx].bvid, q[idx].cid, q[idx].aid, 0, 0, 0,
                          q[idx].title, q[idx].up,
                          q[idx].dur_s > 0 ? (int64_t)q[idx].dur_s * 1000LL : 0, 0, 0, 1);
    }
    free(q);
}

void app_ctrl_space_toggle_follow(void)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t mid = g_sp_mid;
    int next = g_sp_info.is_followed ? 0 : 1;
    pthread_mutex_unlock(&g_app_mu);
    if (mid > 0) launch_follow_job(4, mid, next);
}

void app_ctrl_open_related(int idx)
{
    PlayerListEntry it;
    pthread_mutex_lock(&g_app_mu);
    if (idx < 0 || idx >= g_related_cnt) {
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    it = g_related[idx];
    pthread_mutex_unlock(&g_app_mu);
    app_ctrl_open_video(it.bvid, it.cid, it.title, it.sub, it.dur_s);
}

typedef struct {
    int mode; /* 0=root replace, 1=root append, 2=sub */
    int64_t aid;
    int64_t root_rpid;
    int page;
    int sort_hot;
    uint32_t gen;
} CmtJob;

static void *cmt_worker_fn(void *arg)
{
    CmtJob *j = (CmtJob *)arg;
    int mode = j->mode, page = j->page, sort_hot = j->sort_hot;
    int64_t aid = j->aid, root = j->root_rpid;
    uint32_t gen = j->gen;
    free(j);

    char *js = NULL;
    int rc = (mode == 2) ? bs_comment_sub(aid, root, page, 12, &js)
                         : bs_comment_page(aid, page, 12, sort_hot, &js);
    PlayerComment parsed[16];
    int n = 0;
    if (rc == 0 && js) {
        n = parse_comments_json(js, parsed, 16);
    }
    if (js) bs_http_free(js);

    pthread_mutex_lock(&g_app_mu);
    if (gen == g_play_gen) {
        if (mode == 1) {
            for (int i = 0; i < n && g_comments_cnt < APP_MAX_CMT; ++i) {
                g_comments[g_comments_cnt++] = parsed[i];
            }
            g_cmt_page = page;
            g_cmt_has_more = (n >= 12 && g_comments_cnt < APP_MAX_CMT) ? 1 : 0;
        } else {
            int copy_n = n < APP_MAX_CMT ? n : APP_MAX_CMT;
            if (copy_n > 0) memcpy(g_comments, parsed, (size_t)copy_n * sizeof(PlayerComment));
            g_comments_cnt = copy_n;
            g_cmt_page = page;
            g_cmt_has_more = (n >= 12) ? 1 : 0;
            g_cmt_sub_mode = (mode == 2) ? 1 : 0;
            g_cmt_sub_root = (mode == 2) ? root : 0;
            g_cmt_sub_total = n;
        }
        g_comments_dirty = 1;
        g_comments_loaded = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    return NULL;
}

static void launch_cmt_job(int mode, int page, int sort_hot, int64_t root_rpid)
{
    pthread_mutex_lock(&g_app_mu);
    int64_t aid = g_open_aid;
    uint32_t gen = g_play_gen;
    pthread_mutex_unlock(&g_app_mu);
    if (aid <= 0) return;

    if (g_cmt_th_active) {
        pthread_join(g_cmt_th, NULL);
        g_cmt_th_active = 0;
    }
    CmtJob *j = (CmtJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->mode = mode;
    j->aid = aid;
    j->root_rpid = root_rpid;
    j->page = page;
    j->sort_hot = sort_hot;
    j->gen = gen;
    if (pthread_create(&g_cmt_th, NULL, cmt_worker_fn, j) == 0) {
        g_cmt_th_active = 1;
    } else {
        free(j);
    }
}

void app_ctrl_comments_set_sort(int sort_hot)
{
    pthread_mutex_lock(&g_app_mu);
    g_cmt_sort_hot = sort_hot ? 1 : 0;
    g_cmt_sub_mode = 0;
    pthread_mutex_unlock(&g_app_mu);
    launch_cmt_job(0, 1, g_cmt_sort_hot, 0);
}

void app_ctrl_comments_load_more(void)
{
    pthread_mutex_lock(&g_app_mu);
    int next_p = g_cmt_page + 1;
    int sub = g_cmt_sub_mode;
    int64_t root = g_cmt_sub_root;
    int sort = g_cmt_sort_hot;
    pthread_mutex_unlock(&g_app_mu);
    launch_cmt_job(sub ? 2 : 1, next_p, sort, root);
}

void app_ctrl_comments_open_sub(int64_t rpid)
{
    if (rpid <= 0) return;
    launch_cmt_job(2, 1, 1, rpid);
}

void app_ctrl_comments_back_root(void)
{
    launch_cmt_job(0, 1, g_cmt_sort_hot, 0);
}

static void apply_and_save_dm(const DmConfig *c)
{
    dm_set_config(c);
    dm_save_config(APP_DM_CFG_PATH);
    DmConfig cur;
    dm_get_config(&cur);
    pthread_mutex_lock(&g_app_mu);
    g_dm_settings_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
    if (ui_current() == PAGE_PLAYER) {
        pg_player_set_dm_settings(cur.opacity_pct, cur.max_tracks, cur.speed_pct, cur.font_delta, g_loop_mode);
    }
}

void app_ctrl_cycle_dm_opacity(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.opacity_pct <= 45) c.opacity_pct = 60;
    else if (c.opacity_pct <= 70) c.opacity_pct = 85;
    else if (c.opacity_pct <= 90) c.opacity_pct = 100;
    else c.opacity_pct = 40;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_dm_tracks(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.max_tracks <= 2) c.max_tracks = 4;
    else if (c.max_tracks <= 4) c.max_tracks = 6;
    else if (c.max_tracks <= 6) c.max_tracks = 8;
    else c.max_tracks = 2;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_dm_speed(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.speed_pct < 90) c.speed_pct = 100;
    else if (c.speed_pct < 115) c.speed_pct = 125;
    else c.speed_pct = 75;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_dm_font(void)
{
    DmConfig c;
    dm_get_config(&c);
    if (c.font_delta < 0) c.font_delta = 0;
    else if (c.font_delta == 0) c.font_delta = 2;
    else c.font_delta = -2;
    apply_and_save_dm(&c);
}

void app_ctrl_cycle_loop_mode(void)
{
    g_loop_mode = (g_loop_mode + 1) % 3;
    g_prefs.loop_mode = g_loop_mode;
    app_prefs_save(&g_prefs, APP_PREFS_PATH);
    DmConfig c;
    dm_get_config(&c);
    if (ui_current() == PAGE_PLAYER) {
        pg_player_set_dm_settings(c.opacity_pct, c.max_tracks, c.speed_pct, c.font_delta, g_loop_mode);
    }
}

void app_ctrl_get_prefs(AppPrefs *out)
{
    if (!out) return;
    pthread_mutex_lock(&g_app_mu);
    *out = g_prefs;
    pthread_mutex_unlock(&g_app_mu);
}

void app_ctrl_cycle_default_cinema_mode(void)
{
    pthread_mutex_lock(&g_app_mu);
    g_prefs.cinema_mode = (g_prefs.cinema_mode + 1) % 3;
    int m = g_prefs.cinema_mode;
    AppPrefs snap = g_prefs;
    pthread_mutex_unlock(&g_app_mu);
    app_prefs_save(&snap, APP_PREFS_PATH);
    page_cinema_set_default_mode(m);
    app_log("[APP] PREF cinema_mode=%d", m);
}

void app_ctrl_cycle_default_speed(void)
{
    pthread_mutex_lock(&g_app_mu);
    g_prefs.speed_idx = (g_prefs.speed_idx + 1) % 5;
    g_speed_idx = g_prefs.speed_idx;
    AppPrefs snap = g_prefs;
    pthread_mutex_unlock(&g_app_mu);
    app_prefs_save(&snap, APP_PREFS_PATH);
    app_log("[APP] PREF speed_idx=%d (%.2fx)", snap.speed_idx, k_speeds[snap.speed_idx]);
}

void app_ctrl_toggle_default_danmaku(void)
{
    pthread_mutex_lock(&g_app_mu);
    g_prefs.dm_default_on = g_prefs.dm_default_on ? 0 : 1;
    int on = g_prefs.dm_default_on;
    AppPrefs snap = g_prefs;
    pthread_mutex_unlock(&g_app_mu);
    app_prefs_save(&snap, APP_PREFS_PATH);
    vdec_set_danmaku_enabled(on);
    app_log("[APP] PREF dm_default_on=%d", on);
}

int app_ctrl_clear_progress(void)
{
    pthread_mutex_lock(&g_app_mu);
    g_prog_cnt = 0;
    pthread_mutex_unlock(&g_app_mu);
    flush_prog_snapshot_to_disk(NULL, 0);
    app_log("[APP] CLEAR_PROGRESS ok");
    return 0;
}

static void prune_blocked_home_items(void)
{
    stop_cover_worker();
    int removed = 0;
    pthread_mutex_lock(&g_app_mu);
    int w = 0;
    for (int i = 0; i < g_feed_cnt; ++i) {
        if (ds_is_blocked(&g_dislikes, g_feed_items[i].bvid, g_feed_items[i].up)) {
            free(g_cov_slots[i].bgra);
            memset(&g_cov_slots[i], 0, sizeof g_cov_slots[i]);
            removed++;
            continue;
        }
        if (w != i) {
            g_feed_items[w] = g_feed_items[i];
            g_cov_slots[w] = g_cov_slots[i];
            memset(&g_cov_slots[i], 0, sizeof g_cov_slots[i]);
        }
        if (g_cov_slots[w].ready && g_cov_slots[w].bgra) {
            g_cov_slots[w].delivered = 0;
        }
        w++;
    }
    g_feed_cnt = w;
    if (removed > 0) {
        int pend = 0;
        for (int i = 0; i < g_feed_cnt; ++i) {
            if (g_cov_slots[i].ready && g_cov_slots[i].bgra && !g_cov_slots[i].delivered) pend++;
        }
        __atomic_store_n(&g_cov_pending, pend, __ATOMIC_RELEASE);
        g_feed_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
    if (removed > 0 && g_feed_cnt <= 2) {
        app_ctrl_refresh_tab();
    }
}

int app_ctrl_dislike_video(const char *bvid)
{
    if (!bvid || !bvid[0]) return -1;
    int added = 0;
    DislikeStore snap;
    pthread_mutex_lock(&g_app_mu);
    added = ds_add_bvid(&g_dislikes, bvid);
    snap = g_dislikes;
    pthread_mutex_unlock(&g_app_mu);
    if (added > 0) {
        ds_save(&snap, APP_DISLIKE_PATH);
        app_log("[APP] DISLIKE_VIDEO bvid=%s", bvid);
        prune_blocked_home_items();
    }
    return added > 0 ? 0 : -1;
}

int app_ctrl_dislike_up(const char *up)
{
    if (!up || !up[0]) return -1;
    int added = 0;
    DislikeStore snap;
    pthread_mutex_lock(&g_app_mu);
    added = ds_add_up(&g_dislikes, up);
    snap = g_dislikes;
    pthread_mutex_unlock(&g_app_mu);
    if (added > 0) {
        ds_save(&snap, APP_DISLIKE_PATH);
        app_log("[APP] DISLIKE_UP up=%s", up);
        prune_blocked_home_items();
    }
    return added > 0 ? 0 : -1;
}

int app_ctrl_dislike_count(int *out_bvids, int *out_ups)
{
    int tot = 0;
    pthread_mutex_lock(&g_app_mu);
    tot = ds_count(&g_dislikes, out_bvids, out_ups);
    pthread_mutex_unlock(&g_app_mu);
    return tot;
}

void app_ctrl_dislike_clear(void)
{
    DislikeStore snap;
    pthread_mutex_lock(&g_app_mu);
    ds_clear(&g_dislikes);
    snap = g_dislikes;
    pthread_mutex_unlock(&g_app_mu);
    ds_save(&snap, APP_DISLIKE_PATH);
    app_log("[APP] DISLIKE_CLEAR ok");
}

void app_ctrl_open_cookie_ime(void)
{
    aq_push(AQ_OPEN_KEYBOARD,
            "{\"uuid\":\"kb_cookie\",\"text\":\"\",\"hint\":\"粘贴 SESSDATA=...; bili_jct=...\","
            "\"inputType\":\"EnPreferred\",\"enterButtonText\":\"登录\",\"multiLines\":true,\"maxlength\":2048}");
}

#define APP_MAX_CACHE_Q 32

typedef struct {
    char bvid[32];
    int64_t cid;
    int64_t dur_ms;
    char title[192];
    char up[64];
    PlayConfig cfg;
} CacheJob;

static pthread_mutex_t g_cache_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cache_cond = PTHREAD_COND_INITIALIZER;
static CacheJob g_cache_q[APP_MAX_CACHE_Q];
static int g_cache_q_cnt = 0;
static int g_cache_worker_running = 0;
static pthread_t g_cache_worker_th;
static int g_cache_quit = 0;
static char g_cache_cur_bv[32] = { 0 };
static int64_t g_cache_cur_cid = 0;
static int64_t g_cache_cur_done = 0;
static int64_t g_cache_cur_total = 0;

int app_ctrl_cache_live_progress(const char *bvid, int64_t cid, int64_t *done_bytes, int64_t *total_bytes)
{
    if (!bvid || !bvid[0] || cid <= 0) return 0;
    int match = 0;
    pthread_mutex_lock(&g_cache_mu);
    if (strcmp(g_cache_cur_bv, bvid) == 0 && g_cache_cur_cid == cid) {
        if (done_bytes) *done_bytes = g_cache_cur_done;
        if (total_bytes) *total_bytes = g_cache_cur_total;
        match = 1;
    }
    pthread_mutex_unlock(&g_cache_mu);
    return match;
}

static int cache_is_active_or_queued(const char *bvid, int64_t cid)
{
    if (!bvid || !bvid[0] || cid <= 0) return 0;
    int found = 0;
    pthread_mutex_lock(&g_cache_mu);
    if (strcmp(g_cache_cur_bv, bvid) == 0 && g_cache_cur_cid == cid) {
        found = 1;
    } else {
        for (int i = 0; i < g_cache_q_cnt; ++i) {
            if (strcmp(g_cache_q[i].bvid, bvid) == 0 && g_cache_q[i].cid == cid) {
                found = 1;
                break;
            }
        }
    }
    pthread_mutex_unlock(&g_cache_mu);
    return found;
}

static int cache_queue_is_busy(void)
{
    int busy = 0;
    pthread_mutex_lock(&g_cache_mu);
    busy = (g_cache_cur_bv[0] != '\0' || g_cache_q_cnt > 0) ? 1 : 0;
    pthread_mutex_unlock(&g_cache_mu);
    return busy;
}

static void cache_prog_cb(const char *bvid, int64_t cid,
                          int64_t done_bytes, int64_t total_bytes, void *ud)
{
    (void)ud;
    pthread_mutex_lock(&g_cache_mu);
    if (bvid && strcmp(g_cache_cur_bv, bvid) == 0 && g_cache_cur_cid == cid) {
        if (done_bytes > g_cache_cur_done) g_cache_cur_done = done_bytes;
        if (total_bytes > 0) g_cache_cur_total = total_bytes;
    }
    pthread_mutex_unlock(&g_cache_mu);

    int pct = (total_bytes > 0) ? (int)((done_bytes * 100LL) / total_bytes) : 0;
    if (pct > 99) pct = 99;
    pthread_mutex_lock(&g_app_mu);
    if (!g_open_is_pgc && strcmp(g_open_bvid, bvid) == 0 && g_open_cid == cid && g_cache_state == 1) {
        if (total_bytes > 0) {
            snprintf(g_pl_status, sizeof g_pl_status, "离线缓存 %d%%...", pct);
        } else {
            snprintf(g_pl_status, sizeof g_pl_status, "离线缓存 %.1fMB...",
                     (double)done_bytes / (1024.0 * 1024.0));
        }
        g_player_dirty = 1;
    }
    pthread_mutex_unlock(&g_app_mu);
}

static void *cache_worker_fn(void *arg)
{
    (void)arg;
    for (;;) {
        CacheJob job;
        pthread_mutex_lock(&g_cache_mu);
        while (!g_cache_quit && g_cache_q_cnt == 0) {
            pthread_cond_wait(&g_cache_cond, &g_cache_mu);
        }
        if (g_cache_quit) {
            g_cache_cur_bv[0] = '\0';
            g_cache_cur_cid = 0;
            pthread_mutex_unlock(&g_cache_mu);
            break;
        }
        job = g_cache_q[0];
        if (g_cache_q_cnt > 1) {
            memmove(&g_cache_q[0], &g_cache_q[1], (size_t)(g_cache_q_cnt - 1) * sizeof(CacheJob));
        }
        --g_cache_q_cnt;
        snprintf(g_cache_cur_bv, sizeof g_cache_cur_bv, "%s", job.bvid);
        g_cache_cur_cid = job.cid;
        g_cache_cur_done = 0;
        g_cache_cur_total = job.cfg.audio_size + (job.cfg.has_video ? job.cfg.video_size : 0);
        pthread_mutex_unlock(&g_cache_mu);

        pthread_mutex_lock(&g_app_mu);
        if (!g_open_is_pgc && strcmp(g_open_bvid, job.bvid) == 0 && g_open_cid == job.cid) {
            g_cache_state = 1;
            snprintf(g_pl_status, sizeof g_pl_status, "正在缓存360P离线视频...");
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);

        int rc = -1;
        if (!job.cfg.video_url[0] && !job.cfg.audio_url[0]) {
            if (bs_playurl_fetch(job.bvid, job.cid, 16, &job.cfg) != 0) {
                rc = -2;
            } else if (job.cfg.dur_ms <= 0 && job.dur_ms > 0) {
                job.cfg.dur_ms = job.dur_ms;
            }
        }
        if (rc != -2) {
            rc = cp_cache_stream_ex(job.bvid, job.cid, job.title, job.up,
                                    &job.cfg, 0, cache_prog_cb, NULL);
            if (rc == -403 && !g_cache_quit) {
                PlayConfig fresh;
                memset(&fresh, 0, sizeof fresh);
                if (bs_playurl_fetch(job.bvid, job.cid, 16, &fresh) == 0) {
                    rc = cp_cache_stream_ex(job.bvid, job.cid, job.title, job.up,
                                            &fresh, 0, cache_prog_cb, NULL);
                }
            }
        }
        app_log("[APP] CACHE_DONE bvid=%s cid=%lld rc=%d", job.bvid, (long long)job.cid, rc);

        pthread_mutex_lock(&g_cache_mu);
        g_cache_cur_bv[0] = '\0';
        g_cache_cur_cid = 0;
        g_cache_cur_done = 0;
        g_cache_cur_total = 0;
        pthread_mutex_unlock(&g_cache_mu);

        pthread_mutex_lock(&g_app_mu);
        if (!g_open_is_pgc && strcmp(g_open_bvid, job.bvid) == 0 && g_open_cid == job.cid) {
            if (rc == 0) {
                g_cache_state = 2;
                snprintf(g_pl_status, sizeof g_pl_status, "已缓存，可断网离线播放");
            } else {
                g_cache_state = 0;
                snprintf(g_pl_status, sizeof g_pl_status,
                         rc == -403 ? "缓存链接过期，请点击续传" : "缓存失败，可断点续传");
            }
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
    }
    return NULL;
}

static void stop_cache_queue_worker(int clear_queue)
{
    pthread_mutex_lock(&g_cache_mu);
    g_cache_quit = 1;
    if (clear_queue) g_cache_q_cnt = 0;
    pthread_cond_broadcast(&g_cache_cond);
    pthread_mutex_unlock(&g_cache_mu);

    cp_abort_downloads(1);
    if (g_cache_worker_running) {
        pthread_join(g_cache_worker_th, NULL);
        g_cache_worker_running = 0;
    }
    pthread_mutex_lock(&g_cache_mu);
    g_cache_quit = 0;
    pthread_mutex_unlock(&g_cache_mu);
    cp_abort_downloads(0);
}

/* 返回值：2=新入队 0=已在队列中 1=已完成 -1=队列满 */
static int enqueue_cache_job(const CacheJob *job)
{
    if (!job || !job->bvid[0] || job->cid <= 0) return -1;
    int cst = -1;
    int64_t cbytes = 0;
    if (cs_task_get(job->bvid, job->cid, &cst, &cbytes) == 0 && cst == CS_ST_DONE) {
        return 1;
    }

    pthread_mutex_lock(&g_cache_mu);
    if (strcmp(g_cache_cur_bv, job->bvid) == 0 && g_cache_cur_cid == job->cid) {
        pthread_mutex_unlock(&g_cache_mu);
        return 0;
    }
    for (int i = 0; i < g_cache_q_cnt; ++i) {
        if (strcmp(g_cache_q[i].bvid, job->bvid) == 0 && g_cache_q[i].cid == job->cid) {
            pthread_mutex_unlock(&g_cache_mu);
            return 0;
        }
    }
    if (g_cache_q_cnt >= APP_MAX_CACHE_Q) {
        pthread_mutex_unlock(&g_cache_mu);
        return -1;
    }
    g_cache_q[g_cache_q_cnt++] = *job;
    {
        int64_t keep_total = job->cfg.audio_size + (job->cfg.has_video ? job->cfg.video_size : 0);
        if (keep_total <= 0) {
            char *mjs = NULL;
            if (cs_manifest_read(job->bvid, job->cid, &mjs) == 0 && mjs) {
                int64_t tb = 0;
                if (json_lite_get_i64(mjs, "total_bytes", &tb) == 0 && tb > 0) keep_total = tb;
                free(mjs);
            }
        }
        cs_save_task_meta(job->bvid, job->cid, job->title, job->up,
                          CS_ST_QUEUED, cbytes > 0 ? cbytes : 0, keep_total, job->dur_ms);
    }
    if (!g_cache_worker_running) {
        g_cache_quit = 0;
        cp_abort_downloads(0);
        if (pthread_create(&g_cache_worker_th, NULL, cache_worker_fn, NULL) == 0) {
            g_cache_worker_running = 1;
        }
    }
    pthread_cond_signal(&g_cache_cond);
    pthread_mutex_unlock(&g_cache_mu);
    return 2;
}

void app_ctrl_cache_current(void)
{
    pthread_mutex_lock(&g_app_mu);
    if (g_open_is_pgc) {
        snprintf(g_pl_status, sizeof g_pl_status, "番剧/影视暂不支持离线缓存");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    int cur_st = g_cache_state;
    if (cur_st == 1) {
        snprintf(g_pl_status, sizeof g_pl_status, "正在缓存360P离线视频...");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    if (cur_st == 2) {
        snprintf(g_pl_status, sizeof g_pl_status, "本视频已缓存，可在我的-离线缓存查看");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    CacheJob job;
    memset(&job, 0, sizeof job);
    snprintf(job.bvid, sizeof job.bvid, "%s", g_open_bvid);
    job.cid = g_open_cid;
    job.dur_ms = g_pl_dur_ms;
    snprintf(job.title, sizeof job.title, "%s", g_pl_title);
    snprintf(job.up, sizeof job.up, "%s", g_pl_up);
    pthread_mutex_unlock(&g_app_mu);

    if (!job.bvid[0] || job.cid <= 0) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, "请等待视频信息就绪后再缓存");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }

    /* 仅当缓存队列空闲且全局 PlayConfig 与当前 (bvid, cid) 严格匹配时复用现成流地址；
     * 其余情况（排队多任务或刚切进视频 B 尚未拉完播放流）一律置空 job.cfg，
     * 由 cache_worker_fn 轮到该任务时按精确 (bvid, cid) 实时拉取，彻底杜绝跨视频串流和链接过期。 */
    if (!cache_queue_is_busy()) {
        if (bs_play_last_config_for(job.bvid, job.cid, &job.cfg) != 0) {
            memset(&job.cfg, 0, sizeof job.cfg);
        }
    }

    int er = enqueue_cache_job(&job);
    pthread_mutex_lock(&g_app_mu);
    if (er == 2 || er == 0) {
        g_cache_state = 1;
        snprintf(g_pl_status, sizeof g_pl_status, er == 2 ? "已加入离线缓存队列" : "已在离线缓存队列中");
    } else if (er == 1) {
        g_cache_state = 2;
        snprintf(g_pl_status, sizeof g_pl_status, "本视频已缓存");
    } else {
        snprintf(g_pl_status, sizeof g_pl_status, "缓存队列已满(%d)", APP_MAX_CACHE_Q);
    }
    g_player_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
}

void app_ctrl_cache_enqueue_all_parts(void)
{
    PlayerListEntry *parts = (PlayerListEntry *)calloc(BS_PGC_MAX_EPS, sizeof *parts);
    if (!parts) return;
    int pcnt = 0, is_pgc = 0;
    char root_title[192], up[64];
    pthread_mutex_lock(&g_app_mu);
    is_pgc = g_open_is_pgc;
    pcnt = g_part_cnt;
    if (pcnt > 0) memcpy(parts, g_parts, (size_t)pcnt * sizeof(PlayerListEntry));
    snprintf(root_title, sizeof root_title, "%s", g_pl_title);
    snprintf(up, sizeof up, "%s", g_pl_up);
    pthread_mutex_unlock(&g_app_mu);

    if (is_pgc || pcnt <= 0) {
        pthread_mutex_lock(&g_app_mu);
        snprintf(g_pl_status, sizeof g_pl_status, is_pgc ? "番剧暂不支持缓存" : "暂无可缓存分P");
        g_player_dirty = 1;
        pthread_mutex_unlock(&g_app_mu);
        free(parts);
        return;
    }

    int added = 0;
    for (int i = 0; i < pcnt; ++i) {
        if (!parts[i].bvid[0] || parts[i].cid <= 0) continue;
        CacheJob job;
        memset(&job, 0, sizeof job);
        snprintf(job.bvid, sizeof job.bvid, "%s", parts[i].bvid);
        job.cid = parts[i].cid;
        job.dur_ms = parts[i].dur_s > 0 ? (int64_t)parts[i].dur_s * 1000LL : 0;
        snprintf(job.title, sizeof job.title, "%s - %s",
                 parts[i].sub[0] ? parts[i].sub : parts[i].title, root_title);
        snprintf(job.up, sizeof job.up, "%s", up);
        if (enqueue_cache_job(&job) == 2) ++added;
    }
    free(parts);
    pthread_mutex_lock(&g_app_mu);
    snprintf(g_pl_status, sizeof g_pl_status, "已排队缓存 %d 个分P", added);
    g_player_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);
}

void app_ctrl_cache_resume_item(const char *bvid, int64_t cid, const char *title, const char *up)
{
    if (!bvid || !bvid[0] || cid <= 0) return;
    CacheJob job;
    memset(&job, 0, sizeof job);
    snprintf(job.bvid, sizeof job.bvid, "%s", bvid);
    job.cid = cid;
    snprintf(job.title, sizeof job.title, "%s", (title && title[0]) ? title : bvid);
    snprintf(job.up, sizeof job.up, "%s", up ? up : "UP");
    enqueue_cache_job(&job);
}

int app_ctrl_clear_all_cache(void)
{
    stop_cache_queue_worker(1);
    if (g_is_offline_play && pl_is_running()) {
        pl_stop();
    }
    int rc = cs_clear_all();
    pthread_mutex_lock(&g_app_mu);
    g_cache_state = 0;
    pthread_mutex_unlock(&g_app_mu);
    app_log("[APP] CACHE_CLEAR_ALL rc=%d", rc);
    return rc;
}

int64_t app_ctrl_next_cache_quota_mb(void)
{
    int64_t cur = cs_get_quota_bytes();
    int64_t mb = cur / (1024LL * 1024LL);
    if (mb < 350) return 500;
    if (mb < 800) return 1024;
    if (mb < 1500) return 2048;
    return 200;
}

int64_t app_ctrl_cycle_cache_quota(void)
{
    int64_t next_mb = app_ctrl_next_cache_quota_mb();
    int64_t next = next_mb * 1024LL * 1024LL;
    cs_set_quota_bytes(next);
    app_log("[APP] CACHE_QUOTA mb=%lld", (long long)next_mb);
    return next;
}

typedef struct {
    char bvid[32];
    int64_t cid;
    int64_t pos_ms;
} HbJob;

static void *hb_worker_fn(void *arg)
{
    HbJob *hb = (HbJob *)arg;
    int rc = bs_heartbeat(hb->bvid, hb->cid, hb->pos_ms);
    app_log("[APP] HEARTBEAT bvid=%s pos=%lld rc=%d", hb->bvid, (long long)hb->pos_ms, rc);
    free(hb);
    __atomic_store_n(&g_hb_running, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void launch_heartbeat(int64_t pos_ms)
{
    if (!bs_auth_is_login() || g_is_offline_play) return;
    if (__atomic_load_n(&g_hb_running, __ATOMIC_ACQUIRE)) return;

    pthread_mutex_lock(&g_app_mu);
    char bv[32];
    int64_t cid = g_open_cid;
    snprintf(bv, sizeof bv, "%s", g_open_bvid);
    pthread_mutex_unlock(&g_app_mu);
    if (!bv[0] || cid <= 0) return;

    if (g_hb_th_active) {
        pthread_join(g_hb_th, NULL);
        g_hb_th_active = 0;
    }
    HbJob *hb = (HbJob *)calloc(1, sizeof(HbJob));
    if (!hb) return;
    snprintf(hb->bvid, sizeof hb->bvid, "%s", bv);
    hb->cid = cid;
    hb->pos_ms = pos_ms > 0 ? pos_ms : 0;
    __atomic_store_n(&g_hb_running, 1, __ATOMIC_RELEASE);
    if (pthread_create(&g_hb_th, NULL, hb_worker_fn, hb) == 0) {
        g_hb_th_active = 1;
    } else {
        __atomic_store_n(&g_hb_running, 0, __ATOMIC_RELEASE);
        free(hb);
    }
}

static void *resume_worker_fn(void *arg)
{
    uint32_t gen = (uint32_t)(uintptr_t)arg;
    char bvid[32];
    char perr[64] = { 0 };
    int64_t cid = 0, aid = 0, ep_id = 0, pos_ms = 0;
    int offline = 0, is_pgc = 0;
    float speed = 1.0f;

    pthread_mutex_lock(&g_app_mu);
    snprintf(bvid, sizeof bvid, "%s", g_open_bvid);
    cid = g_open_cid;
    aid = g_open_aid;
    ep_id = g_open_ep_id;
    pos_ms = g_resume_pos_ms;
    offline = g_open_offline;
    is_pgc = g_open_is_pgc;
    speed = g_resume_speed;
    snprintf(g_pl_status, sizeof g_pl_status, "正在恢复播放...");
    g_player_dirty = 1;
    pthread_mutex_unlock(&g_app_mu);

    if ((!is_pgc && !bvid[0]) || (is_pgc && ep_id <= 0 && cid <= 0)) return NULL;
    if (pos_ms < 0) pos_ms = 0;

    int rc = -1;
    int podcast_mode = pg_podcast_is_active();
    if (offline) {
        if (podcast_mode) {
            PlayConfig pcfg;
            if (cs_verify_fast(bvid, cid) == 0 && cs_build_play_config(bvid, cid, pos_ms, &pcfg) == 0) {
                bs_play_set_last_config(bvid, cid, &pcfg);
                pcfg.has_video = 0;
                rc = pl_start(&pcfg);
            }
        } else {
            rc = cp_play_offline(bvid, cid, pos_ms);
        }
    } else {
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) ||
                ls_current() != LS_APP_SHOW) {
                return NULL;
            }
            perr[0] = '\0';
            if (podcast_mode) {
                PlayConfig pcfg;
                int64_t wp_ms = 0;
                int frc = is_pgc ? bs_pgc_playurl_fetch(ep_id, cid, aid, 16, &pcfg, &wp_ms, perr, (int)sizeof perr)
                                 : bs_playurl_fetch(bvid, cid, 16, &pcfg);
                if (frc == 0) {
                    pcfg.start_ms = pos_ms > 0 ? pos_ms : wp_ms;
                    if (is_pgc) {
                        char pkey[32];
                        int64_t id_key = (cid > 0) ? cid : ep_id;
                        snprintf(pkey, sizeof pkey, "ep_%lld", (long long)(ep_id > 0 ? ep_id : id_key));
                        bs_play_set_last_config(pkey, id_key, &pcfg);
                    } else {
                        bs_play_set_last_config(bvid, cid, &pcfg);
                    }
                    pcfg.has_video = 0;
                    rc = pl_start(&pcfg);
                } else {
                    rc = frc;
                }
            } else {
                rc = is_pgc ? bs_pgc_play_begin(ep_id, cid, aid, 16, pos_ms, perr, (int)sizeof perr)
                            : bs_play_begin(bvid, cid, 16, pos_ms);
            }
            if (rc == 0) break;
            app_log("[APP] RESUME_RETRY attempt=%d rc=%d bvid=%s pos=%lld",
                    attempt + 1, rc, bvid, (long long)pos_ms);
            for (int w = 0; w < 10; ++w) {
                if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE) ||
                    ls_current() != LS_APP_SHOW) {
                    return NULL;
                }
                struct timespec ts = { 0, 100 * 1000000L };
                nanosleep(&ts, NULL);
            }
        }
    }

    if (gen != __atomic_load_n(&g_play_gen, __ATOMIC_ACQUIRE)) return NULL;

    if (rc == 0) {
        if (speed >= 0.5f && speed <= 2.0f && speed != 1.0f) {
            pl_set_speed(speed);
        }
        g_pl_err_shown = 0;
        g_eof_handled = 0;
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            g_resume_pending = 0;
            snprintf(g_pl_status, sizeof g_pl_status, offline ? "离线续播中" : "已恢复播放 360P");
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        app_log("[APP] RESUME_OK offline=%d pos=%lld speed=%.2f", offline, (long long)pos_ms, speed);
    } else {
        pthread_mutex_lock(&g_app_mu);
        if (gen == g_play_gen) {
            g_resume_pending = 1;
            snprintf(g_pl_status, sizeof g_pl_status, "唤醒恢复失败(%d)，点继续重试", rc);
            g_player_dirty = 1;
        }
        pthread_mutex_unlock(&g_app_mu);
        app_log("[APP] RESUME_FAIL rc=%d", rc);
    }
    return NULL;
}

static void launch_resume_worker(void)
{
    uint32_t gen = __atomic_add_fetch(&g_play_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_play_th_active) {
        pthread_join(g_play_th, NULL);
        g_play_th_active = 0;
    }

    int pg = ui_current();
    if (pg == PAGE_CINEMA) {
        page_cinema_set_mode(page_cinema_mode());
    } else {
        int x = 0, y = 0, w = 0, h = 0;
        vp_set_crop(0, 500);
        lm_video_rect(0, &x, &y, &w, &h);
        pl_set_viewport(w, h, 0);
    }

    if (pthread_create(&g_play_th, NULL, resume_worker_fn, (void *)(uintptr_t)gen) == 0) {
        g_play_th_active = 1;
    }
}

void app_ctrl_on_app_hide(int prev_ls_state)
{
    bs_http_pool_drain();
    int pg = ui_current();
    if (pg == PAGE_HOME) {
        cancel_cover_worker_async();
    } else if (pg == PAGE_SEARCH) {
        cancel_search_cover_worker_async();
    }
    if (pg != PAGE_PLAYER && pg != PAGE_CINEMA && pg != PAGE_PODCAST) {
        pthread_mutex_lock(&g_app_mu);
        g_resume_pending = 0;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }

    int running = pl_is_running();
    int64_t pos = running ? pl_master_pts_ms() : -1;

    pthread_mutex_lock(&g_app_mu);
    int has_media = (g_open_bvid[0] != '\0') || (g_open_ep_id > 0) || (g_open_cid > 0);
    if (running || (g_resume_pending && has_media)) {
        if (pos < 0) pos = g_resume_pos_ms > 0 ? g_resume_pos_ms : g_open_start_ms;
        if (pos < 0) pos = 0;
        g_resume_pending = 1;
        g_resume_pos_ms = pos;
        g_resume_was_paused = (prev_ls_state == (int)LS_PAUSED) ? 1 : 0;
        g_resume_speed = app_ctrl_speed();
        char bv[32];
        int64_t cid = g_open_cid;
        int64_t dur = g_pl_dur_ms;
        snprintf(bv, sizeof bv, "%s", g_open_bvid);
        pthread_mutex_unlock(&g_app_mu);
        save_local_progress_now(bv, cid, pos, dur);
        app_log("[APP] HIDE_SAVE page=%d pos=%lld paused=%d", pg, (long long)pos, g_resume_was_paused);
        return;
    }
    g_resume_pending = 0;
    pthread_mutex_unlock(&g_app_mu);
}

void app_ctrl_on_app_show(void)
{
    int pg = ui_current();
    if (pg == PAGE_HOME) {
        start_cover_worker_missing();
    } else if (pg == PAGE_SEARCH) {
        start_search_cover_worker_missing();
    }

    pthread_mutex_lock(&g_app_mu);
    int pend = g_resume_pending;
    int was_paused = g_resume_was_paused;
    pthread_mutex_unlock(&g_app_mu);

    if (!pend) return;
    if (pg != PAGE_PLAYER && pg != PAGE_CINEMA && pg != PAGE_PODCAST) {
        pthread_mutex_lock(&g_app_mu);
        g_resume_pending = 0;
        pthread_mutex_unlock(&g_app_mu);
        return;
    }
    if (was_paused) {
        ls_transition(LS_PAUSED);
        if (pg == PAGE_CINEMA) page_cinema_touch();
        app_log("[APP] SHOW_KEEP_PAUSED page=%d", pg);
        return;
    }
    if (!pl_is_running()) {
        launch_resume_worker();
    }
}

int app_ctrl_resume_if_stopped(void)
{
    if (pl_is_running()) return 0;
    pthread_mutex_lock(&g_app_mu);
    int can = g_resume_pending || (g_open_bvid[0] != '\0') || (g_open_ep_id > 0);
    if (can && g_resume_pos_ms <= 0 && g_open_start_ms > 0) {
        g_resume_pos_ms = g_open_start_ms;
    }
    if (can) g_resume_was_paused = 0;
    pthread_mutex_unlock(&g_app_mu);
    if (!can) return -1;
    launch_resume_worker();
    return 1;
}

void app_ctrl_on_stop_video(void)
{
    ls_set_keep_screen_on(0);
    pthread_mutex_lock(&g_app_mu);
    g_resume_pending = 0;
    g_resume_was_paused = 0;
    pthread_mutex_unlock(&g_app_mu);
    if (pl_is_running()) {
        int64_t pos = pl_master_pts_ms();
        save_local_progress_now(g_open_bvid, g_open_cid, pos, g_pl_dur_ms);
        launch_heartbeat(pos);
    }
}

int app_ctrl_is_cached(void)
{
    return g_cache_state;
}

int app_ctrl_is_tripled(void)
{
    return g_triple_state;
}

void app_ctrl_start(void)
{
    static const HomeFeedSource k_live_src = { app_feed_cb, NULL };
    app_prefs_load(&g_prefs, APP_PREFS_PATH);
    g_loop_mode = g_prefs.loop_mode;
    g_speed_idx = g_prefs.speed_idx;
    vdec_set_danmaku_enabled(g_prefs.dm_default_on);
    page_cinema_set_default_mode(g_prefs.cinema_mode);
    ds_load(&g_dislikes, APP_DISLIKE_PATH);
    dm_load_config(APP_DM_CFG_PATH);
    load_local_progress();
    ensure_search_hist_loaded();
    page_home_bind(&k_live_src);
    ui_show(PAGE_HOME);
    ui_tick();
    app_ctrl_load_tab(0);
}

void app_ctrl_stop(void)
{
    pthread_mutex_lock(&g_app_mu);
    g_resume_pending = 0;
    g_resume_was_paused = 0;
    pthread_mutex_unlock(&g_app_mu);
    stop_cover_worker();
    stop_search_cover_worker_ex(1);
    stop_cache_queue_worker(1);
    pl_stop();
    __atomic_add_fetch(&g_play_gen, 1u, __ATOMIC_ACQ_REL);
    __atomic_add_fetch(&g_feed_gen, 1u, __ATOMIC_ACQ_REL);
    __atomic_add_fetch(&g_sp_gen, 1u, __ATOMIC_ACQ_REL);
    if (g_play_th_active) {
        pthread_join(g_play_th, NULL);
        g_play_th_active = 0;
    }
    if (g_dm_th_active) {
        pthread_join(g_dm_th, NULL);
        g_dm_th_active = 0;
    }
    if (g_cmt_th_active) {
        pthread_join(g_cmt_th, NULL);
        g_cmt_th_active = 0;
    }
    if (g_fav_th_active) {
        pthread_join(g_fav_th, NULL);
        g_fav_th_active = 0;
    }
    if (g_feed_th_active) {
        pthread_join(g_feed_th, NULL);
        g_feed_th_active = 0;
    }
    if (g_search_th_active) {
        pthread_join(g_search_th, NULL);
        g_search_th_active = 0;
    }
    if (g_search_init_th_active) {
        pthread_join(g_search_init_th, NULL);
        g_search_init_th_active = 0;
    }
    if (g_tri_th_active) {
        pthread_join(g_tri_th, NULL);
        g_tri_th_active = 0;
    }
    if (g_sub_th_active) {
        pthread_join(g_sub_th, NULL);
        g_sub_th_active = 0;
    }
    if (g_sp_th_active) {
        pthread_join(g_sp_th, NULL);
        g_sp_th_active = 0;
    }
    if (g_sp_sub_th_active) {
        pthread_join(g_sp_sub_th, NULL);
        g_sp_sub_th_active = 0;
    }
    if (g_hb_th_active) {
        pthread_join(g_hb_th, NULL);
        g_hb_th_active = 0;
    }
    pthread_mutex_lock(&g_app_mu);
    free(g_vs_json); g_vs_json = NULL;
    free(g_vs_jpg); g_vs_jpg = NULL;
    g_vs_jpg_len = 0;
    g_vs_dirty = 0;
    free(g_sp_av_px); g_sp_av_px = NULL;
    g_sp_av_w = 0;
    g_sp_av_h = 0;
    g_sp_av_dirty = 0;
    pthread_mutex_unlock(&g_app_mu);
    bs_http_pool_drain();
    page_home_bind(NULL);
}

static void build_sub_label_locked(char *out, size_t cap)
{
    if (g_sub_track_cnt <= 0) {
        snprintf(out, cap, "字幕:无");
    } else if (g_sub_track_idx >= 0 && g_sub_track_idx < g_sub_track_cnt && sub_is_enabled()) {
        snprintf(out, cap, "字幕:%s", g_sub_tracks[g_sub_track_idx].lan_doc);
    } else {
        snprintf(out, cap, "字幕:关");
    }
}

void app_ctrl_tick(void)
{
    int cur_page = ui_current();
    static int s_prev_page = -1;
    int entering_player = (cur_page == PAGE_PLAYER && s_prev_page != PAGE_PLAYER);
    int entering_cinema = (cur_page == PAGE_CINEMA && s_prev_page != PAGE_CINEMA);
    if (s_prev_page == PAGE_SEARCH && cur_page != PAGE_SEARCH) {
        cancel_search_cover_worker_async();
    }

    int f_dirty = 0, f_err_dirty = 0, f_app_dirty = 0, f_app_start = 0, feed_cnt = 0, f_has_more = 0;
    int f_tab = 0, f_hsub = 0, dyn_up_dirty = 0, dyn_cnt = 0;
    char f_err[96] = { 0 };
    static int64_t dyn_host_mid = 0, dyn_mids[24];
    static char dyn_names[24][64];
    static HomeItem f_app_items[APP_MAX_ITEMS];

    int s_init_dirty = 0, s_sug_dirty = 0, s_dirty = 0, s_hist_dirty = 0, s_restore_dirty = 0;
    static BsSearchTerm s_def, s_hot[12], s_sug[12];
    static SearchHistory s_hist;
    int s_hot_cnt = 0, s_sug_cnt = 0;
    static BsSearchResultItem s_res[20];
    static BsSearchResultItem s_all_res[PG_SEARCH_MAX_RES];
    int s_cnt = 0, s_all_cnt = 0, s_kind = 0, s_append = 0, s_more = 0, s_sort = 0;
    char s_kw[128] = { 0 };
    char s_err[64] = { 0 };

    int p_dirty = 0, c_dirty = 0, v_dirty = 0, c_loaded = 0;
    int parts_dirty = 0, rel_dirty = 0, fav_dirty = 0, inter_dirty = 0, dm_st_dirty = 0;
    int aux_dirty = 0, fol_dirty = 0, pgc_dirty = 0, sub_dirty = 0;
    int c_cnt = 0, p_cnt = 0, p_idx = 0, r_cnt = 0, f_cnt = 0;
    int lk_st = 0, coin_st = 0, fav_st = 0, tv_st = 0, cache_st = 0;
    int is_pgc = 0, up_fol = 0, pgc_fol = 0, sub_avail = 0;
    int cmt_sort = 1, cmt_more = 0, cmt_sub = 0, cmt_sub_tot = 0;
    char t[192] = { 0 }, u[64] = { 0 }, st[96] = { 0 }, pgc_bdg[48] = { 0 }, sub_lbl[48] = { 0 };
    int64_t dur_ms = 0;
    static PlayerComment c_copy[APP_MAX_CMT];
    static PlayerListEntry p_copy[BS_PGC_MAX_EPS];
    static PlayerListEntry r_copy[APP_MAX_ITEMS];
    static BsFavFolder f_copy[24];
    static char aux_desc[512];
    static BsAiSummary aux_ai;
    static char aux_tags[12][48];
    int aux_tag_cnt = 0;
    char *vs_js = NULL;
    uint8_t *vs_jpg = NULL;
    size_t vs_jpg_len = 0;

    int sp_info_d = 0, sp_av_d = 0, sp_arc_d = 0, sp_sea_d = 0, sp_sarc_d = 0;
    static BsSpaceInfo sp_info;
    uint8_t *sp_av_px = NULL;
    int sp_av_w = 0, sp_av_h = 0;
    static BsSpaceArchive sp_arcs[24];
    int sp_arc_cnt = 0, sp_arc_app = 0, sp_arc_more = 0;
    char sp_arc_err[64] = { 0 };
    static BsSpaceSeason sp_seasons[20];
    int sp_sea_cnt = 0;
    char sp_sea_err[64] = { 0 };
    static BsSpaceArchive sp_sarcs[40];
    int sp_sarc_cnt = 0;
    char sp_sarc_title[128] = { 0 }, sp_sarc_err[64] = { 0 };

    pthread_mutex_lock(&g_app_mu);
    if (cur_page == PAGE_HOME) {
        if (g_feed_dirty) {
            f_dirty = 1;
            g_feed_dirty = 0;
        }
        if (g_feed_err_dirty) {
            f_err_dirty = 1;
            snprintf(f_err, sizeof f_err, "%s", g_feed_err);
            g_feed_err_dirty = 0;
        }
        if (g_feed_append_dirty) {
            f_app_dirty = 1;
            f_app_start = g_feed_append_start;
            feed_cnt = g_feed_cnt;
            if (f_app_start >= 0 && feed_cnt > f_app_start && feed_cnt <= APP_MAX_ITEMS) {
                sync_home_view_range(f_app_start, feed_cnt);
                memcpy(f_app_items, &g_home_view[f_app_start],
                       (size_t)(feed_cnt - f_app_start) * sizeof(HomeItem));
            }
            g_feed_append_dirty = 0;
        }
        f_has_more = g_feed_has_more;
        f_tab = g_feed_tab;
        f_hsub = g_hot_sub;
        if (g_dyn_up_dirty) {
            dyn_up_dirty = 1;
            dyn_host_mid = g_dyn_host_mid;
            dyn_cnt = g_dyn_up_cnt < 24 ? g_dyn_up_cnt : 24;
            for (int i = 0; i < dyn_cnt; ++i) {
                snprintf(dyn_names[i], sizeof dyn_names[i], "%s", g_dyn_ups[i].uname);
                dyn_mids[i] = g_dyn_ups[i].mid;
            }
            g_dyn_up_dirty = 0;
        }
    }

    if (cur_page == PAGE_SEARCH) {
        if (g_search_hist_dirty) {
            s_hist_dirty = 1;
            s_hist = g_search_hist;
            g_search_hist_dirty = 0;
        }
        if (g_search_init_dirty) {
            s_init_dirty = 1;
            s_def = g_search_def;
            s_hot_cnt = g_search_hot_cnt < 12 ? g_search_hot_cnt : 12;
            if (s_hot_cnt > 0) memcpy(s_hot, g_search_hot, (size_t)s_hot_cnt * sizeof(BsSearchTerm));
            g_search_init_dirty = 0;
        }
        if (g_search_sug_dirty) {
            s_sug_dirty = 1;
            s_sug_cnt = g_search_sug_cnt < 12 ? g_search_sug_cnt : 12;
            if (s_sug_cnt > 0) memcpy(s_sug, g_search_sug, (size_t)s_sug_cnt * sizeof(BsSearchTerm));
            g_search_sug_dirty = 0;
        }
        if (g_search_restore_dirty) {
            s_restore_dirty = 1;
            snprintf(s_kw, sizeof s_kw, "%s", g_search_kw);
            s_all_cnt = g_search_all_cnt < PG_SEARCH_MAX_RES ? g_search_all_cnt : PG_SEARCH_MAX_RES;
            if (s_all_cnt > 0) memcpy(s_all_res, g_search_all_res, (size_t)s_all_cnt * sizeof(BsSearchResultItem));
            s_kind = g_search_kind;
            s_more = g_search_res_more;
            s_sort = g_search_sort;
            snprintf(s_err, sizeof s_err, "%s", g_search_err);
            g_search_restore_dirty = 0;
        }
        if (g_search_dirty) {
            s_dirty = 1;
            s_cnt = g_search_res_cnt < 20 ? g_search_res_cnt : 20;
            if (s_cnt > 0) memcpy(s_res, g_search_res, (size_t)s_cnt * sizeof(BsSearchResultItem));
            s_kind = g_search_kind;
            s_append = g_search_res_append;
            s_more = g_search_res_more;
            s_sort = g_search_sort;
            snprintf(s_err, sizeof s_err, "%s", g_search_err);
            g_search_dirty = 0;
        }
    }

    if (cur_page == PAGE_PLAYER || cur_page == PAGE_CINEMA || cur_page == PAGE_PODCAST) {
        dur_ms = g_pl_dur_ms;
        p_cnt = g_part_cnt;
        p_idx = g_part_idx;
        r_cnt = g_related_cnt;
        if (cur_page == PAGE_CINEMA && entering_cinema) {
            snprintf(t, sizeof t, "%s", g_pl_title);
        }
    }

    if (cur_page == PAGE_PLAYER) {
        if (g_player_dirty || entering_player) {
            if (g_player_dirty) { p_dirty = 1; g_player_dirty = 0; }
            snprintf(t, sizeof t, "%s", g_pl_title);
            snprintf(u, sizeof u, "%s", g_pl_up);
            snprintf(st, sizeof st, "%s", g_pl_status);
            cache_st = g_cache_state;
        }
        if (g_interact_dirty || entering_player) {
            if (g_interact_dirty) { inter_dirty = 1; g_interact_dirty = 0; }
            lk_st = g_rel_like;
            coin_st = g_rel_coin;
            fav_st = g_rel_fav;
            tv_st = g_rel_toview;
        }
        if (g_dm_settings_dirty) { dm_st_dirty = 1; g_dm_settings_dirty = 0; }
        if (g_follow_dirty || entering_player) {
            if (g_follow_dirty) { fol_dirty = 1; g_follow_dirty = 0; }
            is_pgc = g_open_is_pgc;
            up_fol = g_rel_follow;
        }
        if (g_pgc_dirty || entering_player) {
            if (g_pgc_dirty) { pgc_dirty = 1; g_pgc_dirty = 0; }
            is_pgc = g_open_is_pgc;
            pgc_fol = g_pgc_followed;
            snprintf(pgc_bdg, sizeof pgc_bdg, "%s", g_pgc_badge);
        }
        if (g_sub_dirty || entering_player) {
            if (g_sub_dirty) { sub_dirty = 1; g_sub_dirty = 0; }
            sub_avail = (g_sub_track_cnt > 0) ? 1 : 0;
            build_sub_label_locked(sub_lbl, sizeof sub_lbl);
        }
        if (g_aux_dirty || entering_player) {
            aux_dirty = 1;
            g_aux_dirty = 0;
            snprintf(aux_desc, sizeof aux_desc, "%s", g_aux_desc);
            aux_ai = g_aux_ai;
            aux_tag_cnt = g_aux_tag_cnt < 12 ? g_aux_tag_cnt : 12;
            if (aux_tag_cnt > 0) memcpy(aux_tags, g_aux_tags, (size_t)aux_tag_cnt * 48u);
        }
        if (g_comments_dirty || entering_player) {
            if (g_comments_dirty) { c_dirty = 1; g_comments_dirty = 0; }
            c_loaded = g_comments_loaded;
            c_cnt = g_comments_cnt;
            cmt_sort = g_cmt_sort_hot;
            cmt_more = g_cmt_has_more;
            cmt_sub = g_cmt_sub_mode;
            cmt_sub_tot = g_cmt_sub_total;
            if (c_cnt > 0) memcpy(c_copy, g_comments, (size_t)c_cnt * sizeof(PlayerComment));
        }
        if (g_parts_dirty || entering_player) {
            if (g_parts_dirty) { parts_dirty = 1; g_parts_dirty = 0; }
            if (p_cnt > 0) memcpy(p_copy, g_parts, (size_t)p_cnt * sizeof(PlayerListEntry));
        }
        if (g_related_dirty || entering_player) {
            if (g_related_dirty) { rel_dirty = 1; g_related_dirty = 0; }
            if (r_cnt > 0) memcpy(r_copy, g_related, (size_t)r_cnt * sizeof(PlayerListEntry));
        }
        if (g_fav_dirty) {
            fav_dirty = 1;
            g_fav_dirty = 0;
            f_cnt = g_fav_cnt;
            if (f_cnt > 0) memcpy(f_copy, g_fav_folders, (size_t)f_cnt * sizeof(BsFavFolder));
        }
    }
    if (g_vs_dirty) {
        v_dirty = 1;
        vs_js = g_vs_json;
        vs_jpg = g_vs_jpg;
        vs_jpg_len = g_vs_jpg_len;
        g_vs_json = NULL;
        g_vs_jpg = NULL;
        g_vs_jpg_len = 0;
        g_vs_dirty = 0;
    }

    if (cur_page == PAGE_SPACE) {
        if (g_sp_info_dirty) {
            sp_info_d = 1;
            sp_info = g_sp_info;
            g_sp_info_dirty = 0;
        }
        if (g_sp_av_dirty && g_sp_av_px) {
            sp_av_d = 1;
            sp_av_px = g_sp_av_px;
            sp_av_w = g_sp_av_w;
            sp_av_h = g_sp_av_h;
            g_sp_av_px = NULL;
            g_sp_av_w = 0;
            g_sp_av_h = 0;
            g_sp_av_dirty = 0;
        }
        if (g_sp_arc_dirty) {
            sp_arc_d = 1;
            sp_arc_cnt = g_sp_arc_cnt < 24 ? g_sp_arc_cnt : 24;
            if (sp_arc_cnt > 0) memcpy(sp_arcs, g_sp_arcs, (size_t)sp_arc_cnt * sizeof(BsSpaceArchive));
            sp_arc_app = g_sp_arc_append;
            sp_arc_more = g_sp_arc_more;
            snprintf(sp_arc_err, sizeof sp_arc_err, "%s", g_sp_arc_err);
            g_sp_arc_dirty = 0;
        }
        if (g_sp_season_dirty) {
            sp_sea_d = 1;
            sp_sea_cnt = g_sp_season_cnt < 20 ? g_sp_season_cnt : 20;
            if (sp_sea_cnt > 0) memcpy(sp_seasons, g_sp_seasons, (size_t)sp_sea_cnt * sizeof(BsSpaceSeason));
            snprintf(sp_sea_err, sizeof sp_sea_err, "%s", g_sp_season_err);
            g_sp_season_dirty = 0;
        }
        if (g_sp_sarc_dirty) {
            sp_sarc_d = 1;
            sp_sarc_cnt = g_sp_sarc_cnt < 40 ? g_sp_sarc_cnt : 40;
            if (sp_sarc_cnt > 0) memcpy(sp_sarcs, g_sp_sarcs, (size_t)sp_sarc_cnt * sizeof(BsSpaceArchive));
            snprintf(sp_sarc_title, sizeof sp_sarc_title, "%s", g_sp_sarc_title);
            snprintf(sp_sarc_err, sizeof sp_sarc_err, "%s", g_sp_sarc_err);
            g_sp_sarc_dirty = 0;
        }
    }
    pthread_mutex_unlock(&g_app_mu);

    if (v_dirty) {
        if (vs_js) {
            sp_load_index(vs_js);
            if (vs_jpg && vs_jpg_len > 0) {
                sp_set_sheet_jpeg(0, vs_jpg, vs_jpg_len);
            }
        }
        free(vs_js);
        free(vs_jpg);
    }

    if (entering_player && t[0]) {
        pg_player_set_meta(t, u, st);
        pg_player_set_speed(app_ctrl_speed());
        pg_player_set_danmaku(app_ctrl_danmaku_on());
        pg_player_set_interact_state(lk_st, coin_st, fav_st, tv_st);
        pg_player_set_cache_state(cache_st);
        pg_player_set_pgc_mode(is_pgc, pgc_fol, pgc_bdg);
        pg_player_set_follow_state(is_pgc ? pgc_fol : up_fol, is_pgc);
        pg_player_set_subtitle_label(sub_lbl, sub_avail);
        pg_player_set_video_ready(vdec_decoded_count() > 0);
        pg_player_set_progress(pl_is_running() ? pl_master_pts_ms() : 0, dur_ms > 0 ? dur_ms : 180000LL);
        pg_player_set_parts(p_copy, p_cnt, p_idx);
        pg_player_set_related(r_copy, r_cnt);
        pg_player_set_aux_info(aux_desc, &aux_ai, aux_tags, aux_tag_cnt);
        DmConfig dmc;
        dm_get_config(&dmc);
        pg_player_set_dm_settings(dmc.opacity_pct, dmc.max_tracks, dmc.speed_pct, dmc.font_delta, g_loop_mode);
        if (c_loaded) pg_player_set_comments_ex(c_copy, c_cnt, cmt_sort, cmt_more, cmt_sub, cmt_sub_tot);
    }
    if (entering_cinema && t[0]) {
        page_cinema_set_meta(t);
        page_cinema_set_speed(app_ctrl_speed());
        page_cinema_set_danmaku(app_ctrl_danmaku_on());
        page_cinema_set_progress(pl_is_running() ? pl_master_pts_ms() : 0, dur_ms > 0 ? dur_ms : 180000LL);
    }
    int entering_home = (cur_page == PAGE_HOME && s_prev_page != PAGE_HOME);
    if (entering_home && !f_dirty) {
        uint32_t fgen = __atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE);
        int rearmed = 0;
        pthread_mutex_lock(&g_app_mu);
        for (int i = 0; i < g_feed_cnt && i < APP_MAX_ITEMS; ++i) {
            if (g_cov_slots[i].ready && g_cov_slots[i].bgra && g_cov_slots[i].gen == fgen) {
                g_cov_slots[i].delivered = 0;
                rearmed++;
            }
        }
        __atomic_store_n(&g_cov_pending, rearmed, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&g_app_mu);
        start_cover_worker_missing();
    }
    s_prev_page = cur_page;

    if (f_dirty && cur_page == PAGE_HOME) {
        page_home_set_tab(f_tab);
        if (f_tab == 1) page_home_set_hot_sub(f_hsub);
        page_home_set_load_more_state(0, f_has_more);
        start_cover_worker_from(0);
    } else if (f_err_dirty && cur_page == PAGE_HOME) {
        page_home_show_error(f_tab, f_err);
    }
    if (f_app_dirty && cur_page == PAGE_HOME) {
        /* 若刚从播放器返回首页，populate_tape() 已按最新 g_feed_cnt 全量渲染，绝不重复追加卡片 */
        if (!entering_home && feed_cnt > f_app_start) {
            page_home_append_items(f_app_items, feed_cnt - f_app_start, f_has_more);
        } else {
            page_home_set_load_more_state(0, f_has_more);
        }
        start_cover_worker_missing();
    }
    if (dyn_up_dirty && cur_page == PAGE_HOME) {
        const char *name_ptrs[24];
        for (int i = 0; i < dyn_cnt; ++i) name_ptrs[i] = dyn_names[i];
        page_home_set_dyn_ups(name_ptrs, dyn_mids, dyn_cnt, dyn_host_mid);
    }

    if (cur_page == PAGE_HOME && __atomic_load_n(&g_cov_pending, __ATOMIC_ACQUIRE) > 0) {
        uint32_t cur_fgen = __atomic_load_n(&g_cov_feed_gen, __ATOMIC_ACQUIRE);
        int vis_first = 0, vis_last = 0;
        page_home_visible_range(&vis_first, &vis_last);
        int delivered_now = 0;
        int remain_ready = 0;

        /* 两趟投递：第一趟优先投递可视窗口 [vis_first-2, vis_last+2]，第二趟补屏外槽位 */
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < APP_MAX_ITEMS; ++i) {
                int in_vis = (i >= vis_first - 2 && i <= vis_last + 2);
                if ((pass == 0 && !in_vis) || (pass == 1 && in_vis)) continue;
                uint8_t *px_copy = NULL;
                int w = 0, h = 0;
                uint32_t acc = 0;
                pthread_mutex_lock(&g_app_mu);
                if (g_cov_slots[i].ready && !g_cov_slots[i].delivered &&
                    g_cov_slots[i].gen == cur_fgen && g_cov_slots[i].bgra) {
                    if (delivered_now < 2) {
                        size_t sz = (size_t)g_cov_slots[i].w * (size_t)g_cov_slots[i].h * 4u;
                        px_copy = (uint8_t *)malloc(sz);
                        if (px_copy) {
                            memcpy(px_copy, g_cov_slots[i].bgra, sz);
                            w = g_cov_slots[i].w;
                            h = g_cov_slots[i].h;
                            acc = g_cov_slots[i].accent;
                        } else {
                            remain_ready = 1;
                        }
                    } else {
                        remain_ready = 1;
                    }
                }
                pthread_mutex_unlock(&g_app_mu);
                if (px_copy) {
                    int arc = page_home_apply_cover(i, px_copy, w, h, acc);
                    free(px_copy);
                    if (arc == 0) {
                        pthread_mutex_lock(&g_app_mu);
                        if (g_cov_slots[i].gen == cur_fgen && !g_cov_slots[i].delivered) {
                            g_cov_slots[i].delivered = 1;
                            if (__atomic_load_n(&g_cov_pending, __ATOMIC_ACQUIRE) > 0) {
                                __atomic_sub_fetch(&g_cov_pending, 1, __ATOMIC_ACQ_REL);
                            }
                        }
                        pthread_mutex_unlock(&g_app_mu);
                        delivered_now++;
                    } else {
                        remain_ready = 1;
                    }
                }
                if (delivered_now >= 2 && remain_ready) break;
            }
            if (delivered_now >= 2 && remain_ready) break;
        }
        if (delivered_now == 0 && !remain_ready) {
            pthread_mutex_lock(&g_app_mu);
            int actual = 0;
            for (int i = 0; i < APP_MAX_ITEMS; ++i) {
                if (g_cov_slots[i].ready && !g_cov_slots[i].delivered &&
                    g_cov_slots[i].gen == cur_fgen && g_cov_slots[i].bgra) {
                    actual++;
                }
            }
            __atomic_store_n(&g_cov_pending, actual, __ATOMIC_RELEASE);
            pthread_mutex_unlock(&g_app_mu);
        }
    }

    if (cur_page == PAGE_SEARCH) {
        pg_search_tick();
        if (s_hist_dirty) {
            const char *hptrs[SH_MAX_ITEMS];
            int hcnt = s_hist.count < SH_MAX_ITEMS ? s_hist.count : SH_MAX_ITEMS;
            for (int i = 0; i < hcnt; ++i) hptrs[i] = s_hist.items[i];
            pg_search_set_history(hptrs, hcnt);
        }
        if (s_init_dirty) {
            pg_search_set_default_kw(s_def.show_name, s_def.keyword);
            if (s_hot_cnt > 0) {
                const char *lbls[12], *kws[12];
                for (int i = 0; i < s_hot_cnt; ++i) {
                    lbls[i] = s_hot[i].show_name[0] ? s_hot[i].show_name : s_hot[i].keyword;
                    kws[i] = s_hot[i].keyword;
                }
                pg_search_set_hot_terms(lbls, kws, s_hot_cnt);
            }
        }
        if (s_sug_dirty) {
            const char *lbls[12], *kws[12];
            for (int i = 0; i < s_sug_cnt; ++i) {
                lbls[i] = s_sug[i].show_name[0] ? s_sug[i].show_name : s_sug[i].keyword;
                kws[i] = s_sug[i].keyword;
            }
            pg_search_set_suggest(lbls, kws, s_sug_cnt);
        }
        if (s_restore_dirty) {
            pg_search_set_query_state(s_kw, NULL);
            pg_search_set_typed_results(s_kind, s_all_res, s_all_cnt, 0, s_more, s_sort, s_err);
            pg_search_restore_scroll();
            if (s_all_cnt > 0) {
                uint32_t sfgen = __atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE);
                int rearmed = 0;
                pthread_mutex_lock(&g_app_mu);
                int lim = s_all_cnt < PG_SEARCH_MAX_RES ? s_all_cnt : PG_SEARCH_MAX_RES;
                for (int i = 0; i < lim; ++i) {
                    if (g_search_cov_slots[i].ready && g_search_cov_slots[i].bgra &&
                        g_search_cov_slots[i].gen == sfgen) {
                        g_search_cov_slots[i].delivered = 0;
                        rearmed++;
                    }
                }
                __atomic_store_n(&g_search_cov_pending, rearmed, __ATOMIC_RELEASE);
                pthread_mutex_unlock(&g_app_mu);
                start_search_cover_worker_missing();
            }
        }
        if (s_dirty) {
            pg_search_set_typed_results(s_kind, s_res, s_cnt, s_append, s_more, s_sort, s_err);
            if (s_cnt > 0) {
                if (s_append) start_search_cover_worker_missing();
                else start_search_cover_worker_from(0);
            }
        }

        if (__atomic_load_n(&g_search_cov_pending, __ATOMIC_ACQUIRE) > 0) {
            uint32_t cur_sfgen = __atomic_load_n(&g_search_cov_feed_gen, __ATOMIC_ACQUIRE);
            int vis_first = 0, vis_last = 0;
            pg_search_visible_range(&vis_first, &vis_last);
            int delivered_now = 0;
            int remain_ready = 0;
            for (int pass = 0; pass < 2; ++pass) {
                for (int i = 0; i < PG_SEARCH_MAX_RES; ++i) {
                    int in_vis = (i >= vis_first - 4 && i <= vis_last + 4);
                    if ((pass == 0 && !in_vis) || (pass == 1 && in_vis)) continue;
                    uint8_t *px_copy = NULL;
                    int w = 0, h = 0;
                    pthread_mutex_lock(&g_app_mu);
                    if (g_search_cov_slots[i].ready && !g_search_cov_slots[i].delivered &&
                        g_search_cov_slots[i].gen == cur_sfgen && g_search_cov_slots[i].bgra) {
                        if (delivered_now < 2) {
                            size_t sz = (size_t)g_search_cov_slots[i].w * (size_t)g_search_cov_slots[i].h * 4u;
                            px_copy = (uint8_t *)malloc(sz);
                            if (px_copy) {
                                memcpy(px_copy, g_search_cov_slots[i].bgra, sz);
                                w = g_search_cov_slots[i].w;
                                h = g_search_cov_slots[i].h;
                            } else {
                                remain_ready = 1;
                            }
                        } else {
                            remain_ready = 1;
                        }
                    }
                    pthread_mutex_unlock(&g_app_mu);
                    if (px_copy) {
                        int arc = pg_search_apply_cover(i, px_copy, w, h);
                        free(px_copy);
                        if (arc == 0) {
                            pthread_mutex_lock(&g_app_mu);
                            if (g_search_cov_slots[i].gen == cur_sfgen && !g_search_cov_slots[i].delivered) {
                                g_search_cov_slots[i].delivered = 1;
                                if (__atomic_load_n(&g_search_cov_pending, __ATOMIC_ACQUIRE) > 0) {
                                    __atomic_sub_fetch(&g_search_cov_pending, 1, __ATOMIC_ACQ_REL);
                                }
                            }
                            pthread_mutex_unlock(&g_app_mu);
                            delivered_now++;
                        } else {
                            remain_ready = 1;
                        }
                    }
                    if (delivered_now >= 2 && remain_ready) break;
                }
                if (delivered_now >= 2 && remain_ready) break;
            }
            if (delivered_now == 0 && !remain_ready) {
                pthread_mutex_lock(&g_app_mu);
                int actual = 0;
                for (int i = 0; i < PG_SEARCH_MAX_RES; ++i) {
                    if (g_search_cov_slots[i].ready && !g_search_cov_slots[i].delivered &&
                        g_search_cov_slots[i].gen == cur_sfgen && g_search_cov_slots[i].bgra) {
                        actual++;
                    }
                }
                __atomic_store_n(&g_search_cov_pending, actual, __ATOMIC_RELEASE);
                pthread_mutex_unlock(&g_app_mu);
            }
        }
    }

    if (cur_page == PAGE_SPACE) {
        if (sp_info_d) pg_space_set_info(&sp_info);
        if (sp_av_d && sp_av_px) {
            pg_space_set_avatar(sp_av_px, sp_av_w, sp_av_h);
            free(sp_av_px);
            sp_av_px = NULL;
        }
        if (sp_arc_d) pg_space_set_archives(sp_arcs, sp_arc_cnt, sp_arc_app, sp_arc_more, sp_arc_err);
        if (sp_sea_d) pg_space_set_seasons(sp_seasons, sp_sea_cnt, sp_sea_err);
        if (sp_sarc_d) pg_space_set_season_archives(sp_sarc_title, sp_sarcs, sp_sarc_cnt, sp_sarc_err);
    }

    if (p_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_meta(t, u, st);
        pg_player_set_cache_state(cache_st);
    }
    if (inter_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_interact_state(lk_st, coin_st, fav_st, tv_st);
    }
    if (pgc_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_pgc_mode(is_pgc, pgc_fol, pgc_bdg);
    }
    if (fol_dirty && cur_page == PAGE_PLAYER && !is_pgc) {
        pg_player_set_follow_state(up_fol, 0);
    }
    if (sub_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_subtitle_label(sub_lbl, sub_avail);
    }
    if (aux_dirty && cur_page == PAGE_PLAYER && !entering_player) {
        pg_player_set_aux_info(aux_desc, &aux_ai, aux_tags, aux_tag_cnt);
    }
    if (parts_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_parts(p_copy, p_cnt, p_idx);
    }
    if (rel_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_related(r_copy, r_cnt);
    }
    if (fav_dirty && cur_page == PAGE_PLAYER) {
        const char *titles[24];
        int64_t ids[24];
        int cnts[24], sts[24];
        for (int i = 0; i < f_cnt; ++i) {
            titles[i] = f_copy[i].title;
            ids[i] = f_copy[i].id;
            cnts[i] = f_copy[i].media_count;
            sts[i] = f_copy[i].fav_state;
        }
        pg_player_set_fav_folders(titles, ids, cnts, sts, f_cnt);
    }
    if (dm_st_dirty && cur_page == PAGE_PLAYER) {
        DmConfig dmc;
        dm_get_config(&dmc);
        pg_player_set_dm_settings(dmc.opacity_pct, dmc.max_tracks, dmc.speed_pct, dmc.font_delta, g_loop_mode);
    }
    if (c_dirty && cur_page == PAGE_PLAYER) {
        pg_player_set_comments_ex(c_copy, c_cnt, cmt_sort, cmt_more, cmt_sub, cmt_sub_tot);
    }
    if (cur_page == PAGE_LOGIN) {
        page_login_tick();
    }
    int keep_on = ((cur_page == PAGE_PLAYER || cur_page == PAGE_CINEMA) &&
                   pl_is_running() && !pl_is_eof() && ls_current() == LS_APP_SHOW) ? 1 : 0;
    ls_set_keep_screen_on(keep_on);

    /* 蓝牙/Type-C 有线耳机断连防外放（Becoming-Noisy）：
     * 音频线程已即时静音并请求暂停，此处同步 UI 暂停态与明确提示文案。 */
    {
        int noisy_src = ao_consume_becoming_noisy();
        if (noisy_src != 0) {
            const char *tip = (noisy_src == AO_ROUTE_BT)
                                  ? "蓝牙已断开，已自动暂停"
                                  : "耳机已断开，已自动暂停";
            ls_transition(LS_PAUSED);
            pthread_mutex_lock(&g_app_mu);
            snprintf(g_pl_status, sizeof g_pl_status, "%s", tip);
            snprintf(t, sizeof t, "%s", g_pl_title);
            snprintf(u, sizeof u, "%s", g_pl_up);
            dur_ms = g_pl_dur_ms;
            pthread_mutex_unlock(&g_app_mu);
            int64_t pos_now = pl_is_running() ? pl_master_pts_ms() : 0;
            int64_t dur_now = dur_ms > 0 ? dur_ms : 180000LL;
            if (cur_page == PAGE_PLAYER) {
                pg_player_set_meta(t, u, tip);
                pg_player_set_progress(pos_now, dur_now);
            } else if (cur_page == PAGE_CINEMA) {
                page_cinema_touch();
                page_cinema_set_meta(tip);
                page_cinema_set_progress(pos_now, dur_now);
            }
            app_log("[APP] BECOMING_NOISY src=%d page=%d -> paused", noisy_src, cur_page);
        }
    }

    if ((cur_page == PAGE_PLAYER || cur_page == PAGE_CINEMA || cur_page == PAGE_PODCAST) &&
        pl_is_running()) {
        if (pl_has_error() && !g_pl_err_shown) {
            g_pl_err_shown = 1;
            pthread_mutex_lock(&g_app_mu);
            snprintf(g_pl_status, sizeof g_pl_status, "视频流连接失败，请重试");
            snprintf(t, sizeof t, "%s", g_pl_title);
            snprintf(u, sizeof u, "%s", g_pl_up);
            pthread_mutex_unlock(&g_app_mu);
            if (cur_page == PAGE_PLAYER) {
                pg_player_set_meta(t, u, "视频流连接失败，请重试");
                pg_player_set_video_ready(0);
            }
        }
        if (cur_page == PAGE_PLAYER && !g_pl_err_shown && vdec_decoded_count() > 0) {
            pg_player_set_video_ready(1);
        }
        uint32_t now = lv_tick_get();
        int64_t pos = pl_master_pts_ms();
        if (now - g_last_prog_ms >= 500u) {
            g_last_prog_ms = now;
            int64_t dur = dur_ms > 0 ? dur_ms : 180000LL;
            if (cur_page == PAGE_PLAYER) {
                pg_player_set_progress(pos, dur);
            } else if (cur_page == PAGE_CINEMA) {
                page_cinema_set_progress(pos, dur);
            }

            /* 6分钟分段弹幕按进度加载与提前15秒预取 */
            if (!g_open_offline && g_open_cid > 0 && vdec_danmaku_enabled() && pos >= 0) {
                int seg_now = (int)(pos / 360000LL) + 1;
                int seg_pre = (int)((pos + 15000LL) / 360000LL) + 1;
                if (seg_now >= 1 && seg_now <= 60 && !(g_dm_loaded_mask & (1ULL << (seg_now - 1)))) {
                    int rep = (abs(seg_now - g_dm_last_seg) > 1) ? 1 : 0;
                    launch_dm_seg(seg_now, rep);
                } else if (seg_pre >= 1 && seg_pre <= 60 && seg_pre != seg_now &&
                           !(g_dm_loaded_mask & (1ULL << (seg_pre - 1)))) {
                    launch_dm_seg(seg_pre, 0);
                }
            }
        }
        if (now - g_last_hb_ms >= 15000u) {
            g_last_hb_ms = now;
            save_local_progress_async(g_open_bvid, g_open_cid, pos, dur_ms);
            launch_heartbeat(pos);
        }

        /* 播完检测：单曲循环 / 下一P -> 队列下一条 -> 相关推荐 */
        if (pl_is_eof() && !g_eof_handled) {
            g_eof_handled = 1;
            save_local_progress_now(g_open_bvid, g_open_cid, 0, dur_ms);
            if (g_loop_mode == 1) {
                g_eof_handled = 0;
                dm_clear();
                g_dm_loaded_mask = 0;
                pl_seek(0);
            } else if (g_loop_mode == 0) {
                if (!g_open_offline && p_idx + 1 < p_cnt) {
                    app_ctrl_select_part(p_idx + 1);
                } else if (g_queue_kind != 0 && g_queue_idx + 1 < g_queue_cnt) {
                    int nidx = ++g_queue_idx;
                    AppQueueItem nxt = g_queue[nidx];
                    open_video_common(nxt.bvid, nxt.cid, nxt.aid, nxt.is_pgc,
                                      nxt.season_id, nxt.ep_id, nxt.title, nxt.up,
                                      nxt.dur_s > 0 ? (int64_t)nxt.dur_s * 1000LL : 0,
                                      nxt.start_ms, nxt.offline, 1);
                } else if (!g_open_offline && r_cnt > 0) {
                    app_ctrl_open_related(0);
                } else {
                    /* 无下一条可连播时优雅停止并释放管线与常亮锁，点继续可重播 */
                    pl_stop();
                    ls_set_keep_screen_on(0);
                    pthread_mutex_lock(&g_app_mu);
                    g_resume_pending = 1;
                    g_resume_pos_ms = 0;
                    g_resume_was_paused = 0;
                    snprintf(g_pl_status, sizeof g_pl_status, "播放完毕，点继续重播");
                    snprintf(t, sizeof t, "%s", g_pl_title);
                    snprintf(u, sizeof u, "%s", g_pl_up);
                    pthread_mutex_unlock(&g_app_mu);
                    if (cur_page == PAGE_PLAYER) {
                        pg_player_set_meta(t, u, "播放完毕，点继续重播");
                    }
                }
            } else {
                pl_stop();
                ls_set_keep_screen_on(0);
                pthread_mutex_lock(&g_app_mu);
                g_resume_pending = 1;
                g_resume_pos_ms = 0;
                g_resume_was_paused = 0;
                snprintf(g_pl_status, sizeof g_pl_status, "播放完毕，点继续重播");
                snprintf(t, sizeof t, "%s", g_pl_title);
                snprintf(u, sizeof u, "%s", g_pl_up);
                pthread_mutex_unlock(&g_app_mu);
                if (cur_page == PAGE_PLAYER) {
                    pg_player_set_meta(t, u, "播放完毕，点继续重播");
                }
            }
        }
    }
}

#endif /* HOST_TEST */
