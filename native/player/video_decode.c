#include "player/video_decode.h"
#include "player/audio_clock.h"
#include "player/av_sync.h"
#include "player/danmaku.h"
#include "player/subtitle.h"
#include "player/perf_stat.h"
#include "player/viewport.h"
#include "ui_lvgl/layout_metrics.h"
#include "ui_lvgl/pages.h"
#include "bridge/lifecycle.h"
#include "common/log_util.h"

#include <libavutil/imgutils.h>
#include <libyuv.h>

#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t g_vd_mu = PTHREAD_MUTEX_INITIALIZER;
static FramePool *g_fp = NULL;
static AVCodecContext *g_cc = NULL;
static AVFrame *g_frame = NULL;
static AVRational g_tb = { 1, 1000 };
static int g_target_w = 0;
static int g_target_h = 0;
static int g_dm_on = 1;
static int64_t g_drop_since_ms = 0;
static int64_t g_last_reseek_ms = 0;
static int64_t g_last_reseek_vpts = INT64_MIN;
static uint32_t g_rendered_count = 0;
static int64_t g_last_render_ms = 0;
static int g_abort_wait = 0;
static uint32_t g_wait_count = 0;
static uint32_t g_decoded_count = 0;
static int g_clear_cnt = 2;
static VpRect g_last_vp = { -1, -1, -1, -1 };

/* 复用缩放中间缓冲（I420ToARGB 直接落入 g_last_bgra，免除额外 BGRA 整帧拷贝） */
static uint8_t *g_ty = NULL;
static uint8_t *g_tu = NULL;
static uint8_t *g_tv = NULL;
static int g_buf_w = 0;
static int g_buf_h = 0;

static pthread_mutex_t g_last_mu = PTHREAD_MUTEX_INITIALIZER;
static uint8_t *g_last_bgra = NULL;
static int g_last_w = 0;
static int g_last_h = 0;
static int g_last_vx = 0;
static int g_last_vy = 0;
static int g_last_dx = -1;
static int g_last_dy = -1;
static int g_last_dw = -1;
static int g_last_dh = -1;

static void vdec_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static void sleep_ms(int ms)
{
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static void free_scratch(void)
{
    free(g_ty); g_ty = NULL;
    free(g_tu); g_tu = NULL;
    free(g_tv); g_tv = NULL;
    g_buf_w = 0;
    g_buf_h = 0;
}

static int ensure_scratch(int tw, int th)
{
    if (tw <= 0 || th <= 0) return -1;
    if (g_buf_w == tw && g_buf_h == th && g_ty && g_tu && g_tv) return 0;

    free_scratch();
    int cw = (tw + 1) / 2;
    int ch = (th + 1) / 2;
    g_ty = (uint8_t *)malloc((size_t)tw * (size_t)th);
    g_tu = (uint8_t *)malloc((size_t)cw * (size_t)ch);
    g_tv = (uint8_t *)malloc((size_t)cw * (size_t)ch);
    if (!g_ty || !g_tu || !g_tv) {
        free_scratch();
        return -1;
    }
    g_buf_w = tw;
    g_buf_h = th;
    return 0;
}

int vdec_set_target(int w, int h)
{
    if (w <= 0 || h <= 0) return -1;
    pthread_mutex_lock(&g_vd_mu);
    g_target_w = w;
    g_target_h = h;
    pthread_mutex_unlock(&g_vd_mu);
    return 0;
}

int vdec_stats(char *buf, int cap)
{
    return perf_format_json(buf, cap);
}

void vdec_set_frame_pool(FramePool *fp)
{
    pthread_mutex_lock(&g_vd_mu);
    g_fp = fp;
    pthread_mutex_unlock(&g_vd_mu);
}

void vdec_set_danmaku_enabled(int on)
{
    __atomic_store_n(&g_dm_on, on ? 1 : 0, __ATOMIC_RELEASE);
}

int vdec_danmaku_enabled(void)
{
    return __atomic_load_n(&g_dm_on, __ATOMIC_ACQUIRE);
}

void vdec_abort_wait(int on)
{
    __atomic_store_n(&g_abort_wait, on ? 1 : 0, __ATOMIC_RELEASE);
}

static int wait_until_audio_catches_up(int64_t vpts_ms, int max_wait_ms)
{
    int64_t start = mono_ms();
    while (!__atomic_load_n(&g_abort_wait, __ATOMIC_ACQUIRE)) {
        if (ls_current() == LS_PAUSED) {
            start = mono_ms();
            sleep_ms(15);
            continue;
        }
        int64_t m = ac_master_ms();
        if (m < 0) break;
        int64_t diff = vpts_ms - m;
        if (diff <= AV_AHEAD_HOLD_MS) break;
        if (mono_ms() - start >= max_wait_ms) break;
        int slice = diff > 20 ? 20 : (int)diff;
        if (slice < 1) slice = 1;
        sleep_ms(slice);
    }
    return __atomic_load_n(&g_abort_wait, __ATOMIC_ACQUIRE) ? 1 : 0;
}

int vdec_open(const AVCodecParameters *par, AVRational tb)
{
    if (!par) return -1;
    if (par->codec_id != AV_CODEC_ID_H264) {
        vdec_log("[T2.3] VDEC_UNSUPPORTED codec=%d", (int)par->codec_id);
        return -1;
    }

    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!codec) {
        vdec_log("[T2.3] VDEC_NO_DECODER");
        return -1;
    }

    AVCodecContext *cc = avcodec_alloc_context3(codec);
    if (!cc) return -1;
    if (avcodec_parameters_to_context(cc, par) < 0) {
        avcodec_free_context(&cc);
        return -1;
    }
    cc->thread_count = 1; /* 单核不超订（T2.3） */
    cc->flags2 |= AV_CODEC_FLAG2_FAST;
    cc->skip_loop_filter = AVDISCARD_NONKEY;

    if (avcodec_open2(cc, codec, NULL) < 0) {
        avcodec_free_context(&cc);
        return -1;
    }

    AVFrame *fr = av_frame_alloc();
    if (!fr) {
        avcodec_free_context(&cc);
        return -1;
    }

    pthread_mutex_lock(&g_vd_mu);
    if (g_frame) av_frame_free(&g_frame);
    if (g_cc) avcodec_free_context(&g_cc);
    g_cc = cc;
    g_frame = fr;
    g_tb = tb;
    g_drop_since_ms = 0;
    g_last_reseek_ms = 0;
    g_last_reseek_vpts = INT64_MIN;
    g_rendered_count = 0;
    g_last_render_ms = 0;
    g_clear_cnt = 2;
    g_last_vp = (VpRect){ -1, -1, -1, -1 };
    __atomic_store_n(&g_abort_wait, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_wait_count, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_decoded_count, 0, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&g_vd_mu);
    return 0;
}

static void render_frame(AVFrame *fr, int64_t pts_ms)
{
    if (!ls_render_allowed() || !ui_is_video_page()) return;

    VpRect vp = vp_current();
    int tw = vp.w > 0 ? vp.w : g_target_w;
    int th = vp.h > 0 ? vp.h : g_target_h;
    int vx = vp.x;
    int vy = vp.y;

    pthread_mutex_lock(&g_vd_mu);
    FramePool *fp = g_fp;
    const LayoutMetrics *lm = lm_get();
    int fp_w = lm->W;
    int fp_h = lm->H;
    if (!fp || fp_w <= 0 || fp_h <= 0) {
        pthread_mutex_unlock(&g_vd_mu);
        return;
    }
    if (tw <= 0 || th <= 0) {
        tw = fp_w;
        th = fp_h;
        vx = 0;
        vy = 0;
    }
    if (vx < 0) vx = 0;
    if (vy < 0) vy = 0;
    if (vx + tw > fp_w) tw = fp_w - vx;
    if (vy + th > fp_h) th = fp_h - vy;
    if (tw <= 0 || th <= 0) {
        pthread_mutex_unlock(&g_vd_mu);
        return;
    }

    int64_t t_scale0 = mono_ms();
    int vp_mode = vp_current_mode();
    int crop_en = 0, crop_off = 500;
    vp_get_crop(&crop_en, &crop_off);
    int sar_num = fr->sample_aspect_ratio.num > 0 ? fr->sample_aspect_ratio.num : 1;
    int sar_den = fr->sample_aspect_ratio.den > 0 ? fr->sample_aspect_ratio.den : 1;

    /* 工作台 (mode=0) 与影院适应 (mode=1 且未裁切) 按真实 DAR 等比内切，其余按裁切或显式拉伸填满视口 */
    int use_fit = (vp_mode == 0 || (vp_mode == 1 && !crop_en)) ? 1 : 0;
    VpRect src;
    VpRect dst = { vx, vy, tw, th };
    if (use_fit) {
        src = (VpRect){ 0, 0, fr->width, fr->height };
        vp_calc_fit_rect(fr->width, fr->height, sar_num, sar_den, vx, vy, tw, th, &dst);
        if (dst.w <= 0 || dst.h <= 0 || dst.x < vx || dst.y < vy ||
            dst.x + dst.w > vx + tw || dst.y + dst.h > vy + th) {
            dst = (VpRect){ vx, vy, tw, th };
        }
    } else {
        vp_calc_crop_rect_sar(fr->width, fr->height, sar_num, sar_den,
                              tw, th, crop_en, crop_off, &src);
        if (src.w <= 0 || src.h <= 0 || src.x < 0 || src.y < 0 ||
            src.x + src.w > fr->width || src.y + src.h > fr->height) {
            src = (VpRect){ 0, 0, fr->width, fr->height };
        }
    }

    int dw = dst.w;
    int dh = dst.h;
    int dx = dst.x - vx;
    int dy = dst.y - vy;
    int sw = src.w;
    int sh = src.h;
    int ssy = fr->linesize[0];
    int ssu = fr->linesize[1];
    int ssv = fr->linesize[2];
    const uint8_t *sy = fr->data[0] + src.y * ssy + src.x;
    const uint8_t *su = fr->data[1] + (src.y / 2) * ssu + (src.x / 2);
    const uint8_t *sv = fr->data[2] + (src.y / 2) * ssv + (src.x / 2);

    int need_scale = (sw != dw || sh != dh) ? 1 : 0;
    int cw = (dw + 1) / 2;
    if (need_scale) {
        if (ensure_scratch(dw, dh) != 0) {
            pthread_mutex_unlock(&g_vd_mu);
            return;
        }
        I420Scale(sy, ssy, su, ssu, sv, ssv, sw, sh,
                  g_ty, dw, g_tu, cw, g_tv, cw, dw, dh, kFilterLinear);
    }

    int fsz = tw * th * 4;
    pthread_mutex_lock(&g_last_mu);
    int geom_changed = 0;
    if (g_last_w != tw || g_last_h != th || !g_last_bgra) {
        free(g_last_bgra);
        g_last_bgra = (uint8_t *)malloc((size_t)fsz);
        g_last_w = tw;
        g_last_h = th;
        geom_changed = 1;
    }
    if (g_last_dx != dx || g_last_dy != dy || g_last_dw != dw || g_last_dh != dh) {
        geom_changed = 1;
    }
    if (g_last_bgra) {
        /* 仅在视口或目标子框几何变化时全图填黑边清底，避免稳态逐帧重复刷写 */
        if (geom_changed && (dx != 0 || dy != 0 || dw != tw || dh != th)) {
            size_t total_px = (size_t)tw * (size_t)th;
            uint32_t *p32 = (uint32_t *)g_last_bgra;
            for (size_t i = 0; i < total_px; i++) {
                p32[i] = 0xFF000000u;
            }
        }
        /* I420ToARGB 在 g_last_mu 保护下直接写入目标子框，避免二次 memcpy 且防与 vdec_blit_last_frame 撕裂；
         * 弹幕与字幕严格只画在 back 帧池，绝不污染 g_last_bgra 黑边区域。 */
        uint8_t *dst_ptr = g_last_bgra + (size_t)dy * (size_t)tw * 4u + (size_t)dx * 4u;
        int dst_stride = tw * 4;
        if (!need_scale) {
            I420ToARGB(sy, ssy, su, ssu, sv, ssv, dst_ptr, dst_stride, dw, dh);
        } else {
            I420ToARGB(g_ty, dw, g_tu, cw, g_tv, cw, dst_ptr, dst_stride, dw, dh);
        }
        g_last_vx = vx;
        g_last_vy = vy;
        g_last_dx = dx;
        g_last_dy = dy;
        g_last_dw = dw;
        g_last_dh = dh;
    }
    pthread_mutex_unlock(&g_last_mu);
    perf_record(PERF_SCALE, mono_ms() - t_scale0);
    pthread_mutex_unlock(&g_vd_mu);

    int64_t t_commit0 = mono_ms();
    ui_composite_lock();
    uint8_t *back = fp_begin_write(fp);
    if (back) {
        int fp_stride = fp_w * 4;
        int skip_top = 0, skip_bot = 0;
        ui_video_overlay_insets(&skip_top, &skip_bot);
        int has_ov = ui_video_has_overlay();
        int y_min = skip_top > vy ? skip_top : vy;
        int y_max = (fp_h - skip_bot) < (vy + th) ? (fp_h - skip_bot) : (vy + th);
        int full_opaque_video = (!has_ov && skip_top == 0 && skip_bot == 0 &&
                                 vx == 0 && vy == 0 && tw == fp_w && th == fp_h) ? 1 : 0;
        if (!full_opaque_video) {
            if (ui_copy_snapshot(back, fp_w, fp_h) != 0) {
                if (vx != g_last_vp.x || vy != g_last_vp.y || tw != g_last_vp.w || th != g_last_vp.h) {
                    g_last_vp = (VpRect){ vx, vy, tw, th };
                    g_clear_cnt = 2;
                }
                if (g_clear_cnt > 0 && (vx > 0 || vy > 0 || tw < fp_w || th < fp_h)) {
                    size_t total_px = (size_t)fp_w * (size_t)fp_h;
                    uint32_t *p32 = (uint32_t *)back;
                    for (size_t i = 0; i < total_px; i++) {
                        p32[i] = 0xFF0D0E12u;
                    }
                    g_clear_cnt--;
                }
            }
        }
        pthread_mutex_lock(&g_last_mu);
        if (g_last_bgra && g_last_w == tw && g_last_h == th && y_max > y_min) {
            if (vx == 0 && tw == fp_w) {
                memcpy(back + (size_t)y_min * (size_t)fp_stride,
                       g_last_bgra + (size_t)(y_min - vy) * (size_t)fp_stride,
                       (size_t)(y_max - y_min) * (size_t)fp_stride);
            } else {
                for (int row = y_min - vy; row < y_max - vy; row++) {
                    int dy_row = vy + row;
                    memcpy(back + (size_t)dy_row * (size_t)fp_stride + (size_t)vx * 4u,
                           g_last_bgra + (size_t)row * (size_t)tw * 4u,
                           (size_t)tw * 4u);
                }
            }
        }
        pthread_mutex_unlock(&g_last_mu);
        if (__atomic_load_n(&g_dm_on, __ATOMIC_ACQUIRE) && y_max > y_min) {
            dm_tick(pts_ms);
            dm_render(back + y_min * fp_stride + vx * 4, tw, y_max - y_min, fp_stride);
        }
        if (y_max > y_min) {
            sub_render(back + y_min * fp_stride + vx * 4, fp_stride, tw, y_max - y_min, pts_ms);
        }
        fp_commit(fp);
        perf_mark(PERF_COMMIT);
        perf_record(PERF_COMMIT, mono_ms() - t_commit0);
    }
    ui_composite_unlock();
}

int vdec_decode_packet(const AVPacket *pkt, int *need_reseek_out)
{
    if (need_reseek_out) *need_reseek_out = 0;
    if (!pkt) return -1;

    pthread_mutex_lock(&g_vd_mu);
    AVCodecContext *cc = g_cc;
    AVFrame *fr = g_frame;
    AVRational tb = g_tb;
    if (!cc || !fr) {
        pthread_mutex_unlock(&g_vd_mu);
        return -1;
    }

    int64_t t0 = mono_ms();
    int rc = avcodec_send_packet(cc, pkt);
    if (rc < 0 && rc != AVERROR(EAGAIN)) {
        pthread_mutex_unlock(&g_vd_mu);
        return rc;
    }

    while (avcodec_receive_frame(cc, fr) == 0) {
        if (__atomic_load_n(&g_abort_wait, __ATOMIC_ACQUIRE)) {
            pthread_mutex_unlock(&g_vd_mu);
            return 0;
        }
        perf_record(PERF_DECODE, mono_ms() - t0);
        __atomic_add_fetch(&g_decoded_count, 1, __ATOMIC_RELAXED);

        int64_t pts = fr->best_effort_timestamp;
        if (pts == AV_NOPTS_VALUE) pts = fr->pts;
        int64_t vpts_ms = (pts != AV_NOPTS_VALUE)
                              ? av_rescale_q(pts, tb, (AVRational){ 1, 1000 })
                              : 0;

        int64_t master = ac_master_ms();
        int64_t d = (master >= 0) ? (vpts_ms - master) : 0;
        int64_t now = mono_ms();

        /* 首帧始终立即渲染，禁止起播阶段被丢帧或陷入 reseek 死循环导致长期黑屏 */
        if (g_rendered_count == 0) {
            cc->skip_frame = AVDISCARD_DEFAULT;
            g_rendered_count = 1;
            g_last_render_ms = now;
            g_drop_since_ms = 0;
            pthread_mutex_unlock(&g_vd_mu);
            render_frame(fr, vpts_ms);
            vdec_log("[T2.3] FIRST_VIDEO_RENDER vpts_ms=%" PRId64 " master_ms=%" PRId64,
                     vpts_ms, master);
            pthread_mutex_lock(&g_vd_mu);
            t0 = mono_ms();
            continue;
        }

        int action = (master >= 0) ? pl_av_classify(vpts_ms, master) : AV_RENDER;

        if (master >= 0 && d > AV_AHEAD_HOLD_MS) {
            g_drop_since_ms = 0;
            if (d > 12000) {
                /* 仅超大超前跳转（>12s）才考虑 reseek */
                if (g_last_reseek_ms == 0 || now - g_last_reseek_ms >= 4000) {
                    g_last_reseek_ms = now;
                    g_last_reseek_vpts = vpts_ms;
                    cc->skip_frame = AVDISCARD_DEFAULT;
                    if (need_reseek_out) *need_reseek_out = 1;
                    pthread_mutex_unlock(&g_vd_mu);
                    return 0;
                }
            } else {
                int max_w = (d > AV_AHEAD_CAP_MS) ? 12000 : 320;
                cc->skip_frame = AVDISCARD_DEFAULT;
                __atomic_add_fetch(&g_wait_count, 1, __ATOMIC_RELAXED);
                pthread_mutex_unlock(&g_vd_mu);
                int aborted = wait_until_audio_catches_up(vpts_ms, max_w);
                if (!aborted) {
                    render_frame(fr, vpts_ms);
                }
                pthread_mutex_lock(&g_vd_mu);
                if (aborted) {
                    pthread_mutex_unlock(&g_vd_mu);
                    return 0;
                }
                g_rendered_count++;
                g_last_render_ms = mono_ms();
                t0 = mono_ms();
                continue;
            }
        }

        if (master >= 0 && d < -AV_BEHIND_DROP_MS) {
            if (d < -2500) {
                if (g_drop_since_ms == 0) g_drop_since_ms = now;
                else if (now - g_drop_since_ms >= 1500 &&
                         (g_last_reseek_ms == 0 || now - g_last_reseek_ms >= 4000) &&
                         (g_last_reseek_vpts == INT64_MIN || vpts_ms > g_last_reseek_vpts + 1000)) {
                    g_last_reseek_ms = now;
                    g_last_reseek_vpts = vpts_ms;
                    g_drop_since_ms = 0;
                    cc->skip_frame = AVDISCARD_DEFAULT;
                    if (need_reseek_out) *need_reseek_out = 1;
                    pthread_mutex_unlock(&g_vd_mu);
                    return 0;
                }
            } else {
                g_drop_since_ms = 0;
            }

            cc->skip_frame = AVDISCARD_NONREF;
            /* 追帧期间至少每 500ms 刷新一次画面，杜绝冻屏或黑屏 */
            if (now - g_last_render_ms >= 500) {
                g_rendered_count++;
                g_last_render_ms = now;
                pthread_mutex_unlock(&g_vd_mu);
                render_frame(fr, vpts_ms);
                pthread_mutex_lock(&g_vd_mu);
            }
            t0 = mono_ms();
            continue;
        }

        g_drop_since_ms = 0;
        cc->skip_frame = AVDISCARD_DEFAULT;
        if (action == AV_SKIP_SCALE && (now - g_last_render_ms < 500)) {
            t0 = mono_ms();
            continue;
        }

        g_rendered_count++;
        g_last_render_ms = now;
        pthread_mutex_unlock(&g_vd_mu);
        render_frame(fr, vpts_ms);
        pthread_mutex_lock(&g_vd_mu);
        t0 = mono_ms();
    }

    pthread_mutex_unlock(&g_vd_mu);
    return 0;
}

void vdec_flush(void)
{
    pthread_mutex_lock(&g_vd_mu);
    if (g_cc) {
        g_cc->skip_frame = AVDISCARD_DEFAULT;
        avcodec_flush_buffers(g_cc);
    }
    g_drop_since_ms = 0;
    g_rendered_count = 0;
    g_last_render_ms = 0;
    g_last_reseek_vpts = INT64_MIN;
    __atomic_store_n(&g_abort_wait, 0, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&g_vd_mu);
}

void vdec_close(void)
{
    __atomic_store_n(&g_abort_wait, 1, __ATOMIC_RELEASE);
    pthread_mutex_lock(&g_vd_mu);
    if (g_frame) av_frame_free(&g_frame);
    if (g_cc) avcodec_free_context(&g_cc);
    free_scratch();
    pthread_mutex_lock(&g_last_mu);
    free(g_last_bgra);
    g_last_bgra = NULL;
    g_last_w = 0;
    g_last_h = 0;
    g_last_dx = -1;
    g_last_dy = -1;
    g_last_dw = -1;
    g_last_dh = -1;
    pthread_mutex_unlock(&g_last_mu);
    g_drop_since_ms = 0;
    g_rendered_count = 0;
    g_last_render_ms = 0;
    g_last_reseek_vpts = INT64_MIN;
    pthread_mutex_unlock(&g_vd_mu);
}

int vdec_blit_last_frame(uint8_t *dst_bgra, int fp_w, int fp_h)
{
    if (!dst_bgra || fp_w <= 0 || fp_h <= 0) return -1;
    pthread_mutex_lock(&g_last_mu);
    if (!g_last_bgra || g_last_w <= 0 || g_last_h <= 0) {
        pthread_mutex_unlock(&g_last_mu);
        return -1;
    }
    int vx = g_last_vx;
    int vy = g_last_vy;
    int tw = g_last_w;
    int th = g_last_h;
    if (vx < 0) vx = 0;
    if (vy < 0) vy = 0;
    if (vx + tw > fp_w) tw = fp_w - vx;
    if (vy + th > fp_h) th = fp_h - vy;
    if (tw > 0 && th > 0) {
        int skip_top = 0, skip_bot = 0;
        ui_video_overlay_insets(&skip_top, &skip_bot);
        int y_min = skip_top > vy ? skip_top : vy;
        int y_max = (fp_h - skip_bot) < (vy + th) ? (fp_h - skip_bot) : (vy + th);
        int dst_stride = fp_w * 4;
        int src_stride = g_last_w * 4;
        for (int row = 0; row < th; ++row) {
            int dy = vy + row;
            if (dy < y_min || dy >= y_max) continue;
            memcpy(dst_bgra + (size_t)dy * (size_t)dst_stride + (size_t)vx * 4u,
                   g_last_bgra + (size_t)row * (size_t)src_stride,
                   (size_t)tw * 4u);
        }
        if (__atomic_load_n(&g_dm_on, __ATOMIC_ACQUIRE) && y_max > y_min) {
            dm_render(dst_bgra + (size_t)y_min * (size_t)dst_stride + (size_t)vx * 4u,
                      tw, y_max - y_min, dst_stride);
        }
        if (y_max > y_min) {
            int64_t m_pts = ac_master_ms();
            if (m_pts >= 0) {
                sub_render(dst_bgra + (size_t)y_min * (size_t)dst_stride + (size_t)vx * 4u,
                           dst_stride, tw, y_max - y_min, m_pts);
            }
        }
    }
    pthread_mutex_unlock(&g_last_mu);
    return 0;
}

uint32_t vdec_wait_count(void)
{
    return __atomic_load_n(&g_wait_count, __ATOMIC_RELAXED);
}

uint32_t vdec_decoded_count(void)
{
    return __atomic_load_n(&g_decoded_count, __ATOMIC_RELAXED);
}

int vdec_rerender_last(void)
{
    pthread_mutex_lock(&g_vd_mu);
    if (!g_frame || !g_frame->data[0] || g_frame->width <= 0 || g_frame->height <= 0) {
        pthread_mutex_unlock(&g_vd_mu);
        return -1;
    }
    AVFrame *copy = av_frame_alloc();
    if (!copy || av_frame_ref(copy, g_frame) != 0) {
        if (copy) av_frame_free(&copy);
        pthread_mutex_unlock(&g_vd_mu);
        return -1;
    }
    int64_t pts = copy->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE) pts = copy->pts;
    int64_t pts_ms = (pts != AV_NOPTS_VALUE)
                         ? av_rescale_q(pts, g_tb, (AVRational){ 1, 1000 })
                         : ac_master_ms();
    if (pts_ms < 0) pts_ms = 0;
    pthread_mutex_unlock(&g_vd_mu);

    render_frame(copy, pts_ms);
    av_frame_free(&copy);
    return 0;
}
