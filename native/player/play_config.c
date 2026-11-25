#include "player/play_config.h"
#include "common/json_lite.h"

#include <stdio.h>
#include <string.h>

/* 在 dash.video[] / dash.audio[] 中按清晰度挑选；字段名以真实响应为准，
   联调时只改本函数，不改调用方。返回 0 表示找到可用流。 */
static int pick_stream(const char *json, int prefer_qn, const char *kind,
                       char *url, char *backup, int64_t *size)
{
    (void)prefer_qn;
    char key[32];

    snprintf(key, sizeof key, "%s_url", kind);
    if (json_lite_get_str(json, key, url, PC_URL_MAX) != 0 || !url[0]) {
        return -1;
    }

    snprintf(key, sizeof key, "%s_backup", kind);
    if (json_lite_get_str(json, key, backup, PC_URL_MAX) != 0) {
        json_lite_get_str(json, "backup_url", backup, PC_URL_MAX);
    }

    int sz = 0;
    snprintf(key, sizeof key, "%s_size", kind);
    if (json_lite_get_int(json, key, &sz) == 0 && sz > 0) {
        *size = (int64_t)sz;
    } else if (json_lite_get_int(json, "size", &sz) == 0 && sz > 0) {
        *size = (int64_t)sz;
    }

    return 0;
}

int pc_from_playurl_json(const char *json, int prefer_qn, PlayConfig *out, char *err, int cap)
{
    if (!json || !out || !json[0]) {
        if (err && cap > 0) snprintf(err, (size_t)cap, "INVALID_ARG");
        return -1;
    }

    memset(out, 0, sizeof *out);
    out->prefer_qn = prefer_qn;

    int tl = 0;
    if (json_lite_get_int(json, "timelength", &tl) == 0 && tl >= 0) {
        out->dur_ms = (int64_t)tl;
    }

    int sm = 0;
    if (json_lite_get_int(json, "start_ms", &sm) == 0 && sm >= 0) {
        out->start_ms = (int64_t)sm;
    }

    if (pick_stream(json, prefer_qn, "video", out->video_url, out->video_backup, &out->video_size) == 0) {
        out->has_video = 1;
    }

    if (pick_stream(json, prefer_qn, "audio", out->audio_url, out->audio_backup, &out->audio_size) != 0) {
        if (err && cap > 0) snprintf(err, (size_t)cap, "NO_AUDIO_STREAM");
        return -1;
    }

    if (err && cap > 0) err[0] = '\0';
    return 0;
}

void pc_first_url(const PlayConfig *c, int want_video, const char **url, const char **backup, int64_t *size)
{
    if (!c) {
        if (url) *url = NULL;
        if (backup) *backup = NULL;
        if (size) *size = 0;
        return;
    }

    if (want_video && c->has_video) {
        if (url) *url = c->video_url;
        if (backup) *backup = c->video_backup;
        if (size) *size = c->video_size;
    } else {
        if (url) *url = c->audio_url;
        if (backup) *backup = c->audio_backup;
        if (size) *size = c->audio_size;
    }
}
