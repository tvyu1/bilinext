#ifndef BRIDGE_LIFECYCLE_H
#define BRIDGE_LIFECYCLE_H

/*
 * 生命周期五态状态机（C-43）：音频开关、防息屏锁、tick 运行**只由状态机放行**，
 * 禁止在各处零散开关。T3.9 完整接管（动作队列 / 系统同步），此处先给最小可测实现。
 *
 * 迁移规则（ls_transition 必须拒绝并返回 -1 的非法项）：
 *   - APP_DESTROY 之后任何迁移都非法（必须先 bili.init 重建）
 *   - APP_SHOW -> SCREEN_OFF_AUDIO 仅在播客模式下允许（ls_set_podcast_mode）
 *   - APP_SHOW <-> APP_HIDE、APP_SHOW <-> PAUSED、PAUSED <-> SCREEN_OFF_AUDIO 允许
 */
typedef enum {
    LS_APP_SHOW = 0,      /* 前台可见：渲染 + 触摸 + 音频允许 */
    LS_APP_HIDE,          /* 退后台：停渲染、停触摸、关音频（铁律） */
    LS_APP_DESTROY,       /* 销毁：全量回收 */
    LS_SCREEN_OFF_AUDIO,  /* 受控息屏续播：仅播客模式允许音频存活 */
    LS_PAUSED             /* 播放暂停：停音频，保留解码资源 */
} LifecycleState;

LifecycleState ls_current(void);
int  ls_transition(LifecycleState next);   /* 0 成功；-1 非法迁移 */
int  ls_audio_allowed(void);               /* 1 允许写入 PCM */
int  ls_render_allowed(void);              /* 1 允许渲染与 pull */
void ls_set_podcast_mode(int on);          /* T4.4 听播客模式开关；默认关 */
int  ls_is_podcast_mode(void);             /* T4.4 查询当前是否处于播客模式 */
void ls_reset(void);                       /* 仅供单测：回到 DESTROY 初态 */
int  ls_boot(void);                        /* **唯一合法重建入口**：DESTROY -> SHOW，只允许 bili.init 调用 */
int  ls_set_keep_screen_on(int on);        /* 仅前台 SHOW 允许开启常亮；关随时允许 */
int  ls_release_keep_screen_on(void);      /* HIDE/PAUSED/DESTROY 时由状态机内部同步调用（T3.9） */
void ls_set_hooks(int (*keep_screen_cb)(int on),
                  void (*on_audio_stop)(void),
                  void (*on_touch_stop)(void));

#endif /* BRIDGE_LIFECYCLE_H */
