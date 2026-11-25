#ifndef BILI_SDK_IMAGE_URL_H
#define BILI_SDK_IMAGE_URL_H

#include <stddef.h>
#include <stdint.h>

/* 封面参数化与动态主色提取（T4.5 / C-06 / C-36） */
int img_url_cover(char *out, size_t n, const char *base_url, int cardW, int coverH);
int img_url_thumb(char *out, size_t n, const char *base_url, int w, int h);
int img_dominant_color(const uint8_t *bgra, int w, int h, int stride, uint32_t *out_rgb888);

#endif /* BILI_SDK_IMAGE_URL_H */
