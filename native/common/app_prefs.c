#include "common/app_prefs.h"
#include "common/json_lite.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void app_prefs_defaults(AppPrefs *p)
{
    if (!p) return;
    p->loop_mode = 0;
    p->cinema_mode = 0;
    p->speed_idx = 0;
    p->dm_default_on = 1;
}

void app_prefs_sanitize(AppPrefs *p)
{
    if (!p) return;
    if (p->loop_mode < 0 || p->loop_mode > 2) p->loop_mode = 0;
    if (p->cinema_mode < 0 || p->cinema_mode > 2) p->cinema_mode = 0;
    if (p->speed_idx < 0 || p->speed_idx > 4) p->speed_idx = 0;
    p->dm_default_on = p->dm_default_on ? 1 : 0;
}

int app_prefs_load(AppPrefs *p, const char *path)
{
    if (!p) return -1;
    app_prefs_defaults(p);
    if (!path || !path[0]) return -1;

    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1u, f);
    fclose(f);
    buf[n] = '\0';

    int v = 0;
    if (json_lite_get_int(buf, "loop_mode", &v) == 0) p->loop_mode = v;
    if (json_lite_get_int(buf, "cinema_mode", &v) == 0) p->cinema_mode = v;
    if (json_lite_get_int(buf, "speed_idx", &v) == 0) p->speed_idx = v;
    if (json_lite_get_int(buf, "dm_default_on", &v) == 0) p->dm_default_on = v;
    app_prefs_sanitize(p);
    return 0;
}

int app_prefs_save(const AppPrefs *p, const char *path)
{
    if (!p || !path || !path[0]) return -1;
    AppPrefs c = *p;
    app_prefs_sanitize(&c);

    char dir[256];
    const char *sl = strrchr(path, '/');
    if (sl && sl > path && (size_t)(sl - path) < sizeof(dir)) {
        memcpy(dir, path, (size_t)(sl - path));
        dir[sl - path] = '\0';
        mkdir(dir, 0755);
    }

    char tmp[320];
    int r = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (r <= 0 || (size_t)r >= sizeof tmp) return -1;

    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    int wn = fprintf(f,
                     "{\"loop_mode\":%d,\"cinema_mode\":%d,\"speed_idx\":%d,\"dm_default_on\":%d}\n",
                     c.loop_mode, c.cinema_mode, c.speed_idx, c.dm_default_on);
    int crc = fclose(f);
    if (wn <= 0 || crc != 0) {
        unlink(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}
