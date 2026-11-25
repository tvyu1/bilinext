#ifndef PLAYER_DM_SEG_PB_H
#define PLAYER_DM_SEG_PB_H

#include <stddef.h>
#include <stdint.h>

#define DM_TEXT_MAX 128

typedef struct {
    int64_t  id;
    int32_t  progress_ms;
    int32_t  mode;
    int32_t  fontsize;
    uint32_t color;
    char     content[DM_TEXT_MAX];
} DmElem;

/* 使用 nanopb 0.4.9.3 解码 DmSegMobileReply；调用方负责 free(*out_elems)。0 成功。 */
int dm_seg_decode(const uint8_t *buf, size_t len, DmElem **out_elems, int *out_count);

#endif /* PLAYER_DM_SEG_PB_H */
