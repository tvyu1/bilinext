#ifndef UI_LVGL_LAYOUT_METRICS_H
#define UI_LVGL_LAYOUT_METRICS_H

/* 全局布局度量唯一来源（T2.5 定稿前四条，T3.1 补全后十条，C-06 / C-36） */
typedef struct {
    int   W, H;
    float s;
    int   videoW, videoH;                  /* T2.5 定稿 */
    int   dmFont, trackCount;              /* T2.5 定稿 */
    int   navW, pad, barH, topH;           /* T3.1 补齐 */
    int   cardW, cardH, coverH;            /* T3.1 补齐 */
    int   fontTitle, fontBody, fontMeta;   /* T3.1 补齐 */
} LayoutMetrics;

const LayoutMetrics *lm_get(void);
void lm_update(int W, int H);
int  lm_video_rect(int mode, int *x, int *y, int *w, int *h); /* 0 工作台 1 影院 fit 2 影院 crop */

#endif /* UI_LVGL_LAYOUT_METRICS_H */
