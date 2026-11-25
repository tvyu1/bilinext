#ifndef PLAYER_AVIO_FILE_H
#define PLAYER_AVIO_FILE_H

#include <stdint.h>

/* 本地文件 AVIO 通道（T4.2 / C-44） */
int  pl_avio_file_open(const char *path, int64_t size, void **ctx_out, void **op_out);
void pl_avio_file_close(void *avio_ctx, void *opaque);
void avio_file_abort(void *opaque);

#endif /* PLAYER_AVIO_FILE_H */
