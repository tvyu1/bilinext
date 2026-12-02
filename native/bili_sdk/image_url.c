#include "bili_sdk/image_url.h"
#include "bili_sdk/api_endpoints.h"
#include "ui_lvgl/theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

int img_url_cover(char *out, size_t n, const char *base_url, int cardW, int coverH)
{
    if (!out || n == 0 || !base_url || !base_url[0] || cardW <= 0 || coverH <= 0) {
        return -2;
    }
    const char *q = strrchr(base_url, '@');
    int blen = q ? (int)(q - base_url) : (int)strlen(base_url);
    if (blen <= 0) return -2;
    const char *prefix = (base_url[0] == '/' && base_url[1] == '/') ? BS_HTTPS_PREFIX : "";
    int k = snprintf(out, n, "%s%.*s@%dw_%dh_1c.jpg", prefix, blen, base_url, cardW, coverH);
    return (k > 0 && (size_t)k < n) ? 0 : -1;
}

int img_url_thumb(char *out, size_t n, const char *base_url, int w, int h)
{
    return img_url_cover(out, n, base_url, w, h);
}

int img_dominant_color(const uint8_t *bgra, int w, int h, int stride, uint32_t *out_rgb888)
{
    if (!bgra || !out_rgb888 || w <= 0 || h <= 0 || stride < w * 4) return -1;

    int step = w / 64;
    if (step < 1) step = 1;

    double sum_w = 0.0;
    double sum_r = 0.0;
    double sum_g = 0.0;
    double sum_b = 0.0;

    for (int y = 0; y < h; y += step) {
        const uint8_t *row = bgra + (size_t)y * (size_t)stride;
        for (int x = 0; x < w; x += step) {
            const uint8_t *p = row + (size_t)x * 4u;
            double b = (double)p[0];
            double g = (double)p[1];
            double r = (double)p[2];
            double mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
            double mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
            double s = (mx > 1e-6) ? ((mx - mn) / mx) : 0.0;
            double wt = s * s;
            if (wt > 0.0) {
                sum_w += wt;
                sum_r += r * wt;
                sum_g += g * wt;
                sum_b += b * wt;
            }
        }
    }

    if (sum_w < 1e-6) {
        *out_rgb888 = th_rgb(TH_CARD);
        return 0;
    }

    double mr = sum_r / sum_w;
    double mg = sum_g / sum_w;
    double mb = sum_b / sum_w;
    double mx = mr > mg ? (mr > mb ? mr : mb) : (mg > mb ? mg : mb);
    double V = mx / 255.0;
    double tg = (V < 0.20) ? 0.20 : (V > 0.60 ? 0.60 : V);
    double k2 = tg / (V > 1e-6 ? V : 1.0);

    uint32_t R = (uint32_t)(mr * k2 + 0.5);
    uint32_t G = (uint32_t)(mg * k2 + 0.5);
    uint32_t B = (uint32_t)(mb * k2 + 0.5);
    if (R > 255u) R = 255u;
    if (G > 255u) G = 255u;
    if (B > 255u) B = 255u;
    *out_rgb888 = (R << 16) | (G << 8) | B;
    return 0;
}
