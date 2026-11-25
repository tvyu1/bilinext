#include "player/avio_file.h"

#include <libavformat/avio.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>

#define AVIO_FILE_BUF_SIZE (32 * 1024)

typedef struct {
    FILE *fp;
    int64_t size;
    int64_t pos;
    int quit;
} FileAvio;

static int file_read_packet(void *opaque, uint8_t *dst, int n)
{
    FileAvio *h = (FileAvio *)opaque;
    if (!h || !h->fp || !dst) return AVERROR(EINVAL);
    if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;
    if (n <= 0) return 0;
    if (h->size > 0 && h->pos >= h->size) return AVERROR_EOF;

    size_t rd = fread(dst, 1, (size_t)n, h->fp);
    if (rd == 0) {
        if (ferror(h->fp)) return AVERROR(EIO);
        return AVERROR_EOF;
    }
    h->pos += (int64_t)rd;
    return (int)rd;
}

static int64_t file_seek_packet(void *opaque, int64_t off, int whence)
{
    FileAvio *h = (FileAvio *)opaque;
    if (!h || !h->fp) return AVERROR(EINVAL);
    if (__atomic_load_n(&h->quit, __ATOMIC_ACQUIRE)) return AVERROR_EXIT;

    int w = whence & ~AVSEEK_FORCE;
    if (w == AVSEEK_SIZE) {
        return h->size > 0 ? h->size : AVERROR(ENOSYS);
    }

    int64_t next = 0;
    switch (w) {
    case SEEK_SET: next = off; break;
    case SEEK_CUR: next = h->pos + off; break;
    case SEEK_END:
        if (h->size <= 0) return AVERROR(ENOSYS);
        next = h->size + off;
        break;
    default: return AVERROR(EINVAL);
    }
    if (next < 0) return AVERROR(EINVAL);
    if (fseek(h->fp, (long)next, SEEK_SET) != 0) return AVERROR(EIO);
    h->pos = next;
    return h->pos;
}

int pl_avio_file_open(const char *path, int64_t size, void **ctx_out, void **op_out)
{
    if (!path || !path[0] || !ctx_out || !op_out) return -1;
    *ctx_out = NULL;
    *op_out = NULL;

    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    int64_t fsz = size;
    if (fsz <= 0) {
        struct stat st;
        if (stat(path, &st) == 0 && st.st_size > 0) {
            fsz = (int64_t)st.st_size;
        }
    }

    FileAvio *h = (FileAvio *)av_mallocz(sizeof *h);
    if (!h) {
        fclose(fp);
        return -1;
    }
    h->fp = fp;
    h->size = fsz;

    uint8_t *ib = (uint8_t *)av_malloc(AVIO_FILE_BUF_SIZE);
    if (!ib) {
        fclose(fp);
        av_free(h);
        return -1;
    }

    AVIOContext *ctx = avio_alloc_context(ib, AVIO_FILE_BUF_SIZE, 0, h,
                                          file_read_packet, NULL, file_seek_packet);
    if (!ctx) {
        av_free(ib);
        fclose(fp);
        av_free(h);
        return -1;
    }
    ctx->seekable = AVIO_SEEKABLE_NORMAL;
    *ctx_out = ctx;
    *op_out = h;
    return 0;
}

void pl_avio_file_close(void *avio_ctx, void *opaque)
{
    AVIOContext *ctx = (AVIOContext *)avio_ctx;
    FileAvio *h = (FileAvio *)opaque;
    if (ctx) {
        av_freep(&ctx->buffer);
        avio_context_free(&ctx);
    }
    if (h) {
        if (h->fp) fclose(h->fp);
        av_free(h);
    }
}

void avio_file_abort(void *opaque)
{
    FileAvio *h = (FileAvio *)opaque;
    if (h) {
        __atomic_store_n(&h->quit, 1, __ATOMIC_RELEASE);
    }
}
