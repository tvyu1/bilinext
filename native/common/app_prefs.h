#ifndef COMMON_APP_PREFS_H
#define COMMON_APP_PREFS_H

typedef struct {
    int loop_mode;     /* 0=顺序连播 1=单曲循环 2=播完停止 */
    int cinema_mode;   /* 0=适应 1=裁切 2=拉伸 */
    int speed_idx;     /* 0=1.0x 1=1.25x 2=1.5x 3=2.0x 4=0.75x */
    int dm_default_on; /* 1=默认开弹幕 0=默认关弹幕 */
} AppPrefs;

void app_prefs_defaults(AppPrefs *p);
void app_prefs_sanitize(AppPrefs *p);
int  app_prefs_load(AppPrefs *p, const char *path);
int  app_prefs_save(const AppPrefs *p, const char *path);

#endif /* COMMON_APP_PREFS_H */
