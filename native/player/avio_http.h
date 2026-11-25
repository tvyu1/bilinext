#ifndef PLAYER_AVIO_HTTP_H
#define PLAYER_AVIO_HTTP_H

#include <stdint.h>

/* 自定义 libcurl AVIO 通道（C-38 / C-44） */
int  pl_avio_open(const char *url, const char *backup, int64_t size, void **ctx_out, void **op_out);
void pl_avio_close(void *avio_ctx, void *opaque);
void avio_http_abort(void *opaque);

/* 仅本模块允许调用解复用输入打开（C-44） */
int  avio_http_open_format(void **fmt_out, const char *url, const char *backup, int64_t size,
                           void **avio_out, void **op_out);
void avio_http_close_format(void **fmt_out, void **avio_out, void **op_out);
int  avio_open_custom_format(void **fmt_out, void *avio_ctx);
void avio_close_custom_format(void **fmt_out);

#endif /* PLAYER_AVIO_HTTP_H */
