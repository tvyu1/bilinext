#include "player/dm_seg.pb.h"

#include "pb_decode.h"

#include <stdlib.h>
#include <string.h>

static bool decode_elem(pb_istream_t *stream, DmElem *el)
{
    memset(el, 0, sizeof *el);
    el->color = 0xFFFFFFu;
    el->fontsize = 25;
    el->mode = 1;

    pb_wire_type_t wt;
    uint32_t tag = 0;
    bool eof = false;

    while (pb_decode_tag(stream, &wt, &tag, &eof)) {
        if (tag == 1 && wt == PB_WT_VARINT) {
            uint64_t v = 0;
            if (!pb_decode_varint(stream, &v)) return false;
            el->id = (int64_t)v;
        } else if (tag == 2 && wt == PB_WT_VARINT) {
            uint64_t v = 0;
            if (!pb_decode_varint(stream, &v)) return false;
            el->progress_ms = (int32_t)v;
        } else if (tag == 3 && wt == PB_WT_VARINT) {
            uint64_t v = 0;
            if (!pb_decode_varint(stream, &v)) return false;
            el->mode = (int32_t)v;
        } else if (tag == 4 && wt == PB_WT_VARINT) {
            uint64_t v = 0;
            if (!pb_decode_varint(stream, &v)) return false;
            el->fontsize = (int32_t)v;
        } else if (tag == 5 && wt == PB_WT_VARINT) {
            uint64_t v = 0;
            if (!pb_decode_varint(stream, &v)) return false;
            el->color = (uint32_t)v;
        } else if (tag == 7 && wt == PB_WT_STRING) {
            pb_istream_t sub;
            if (!pb_make_string_substream(stream, &sub)) return false;
            size_t n = sub.bytes_left;
            size_t copy = n < (DM_TEXT_MAX - 1) ? n : (DM_TEXT_MAX - 1);
            if (copy > 0 && !pb_read(&sub, (pb_byte_t *)el->content, copy)) return false;
            el->content[copy] = '\0';
            /* 跳过截断后的剩余字节 */
            while (sub.bytes_left > 0) {
                pb_byte_t tmp[32];
                size_t chunk = sub.bytes_left < sizeof tmp ? sub.bytes_left : sizeof tmp;
                if (!pb_read(&sub, tmp, chunk)) return false;
            }
            if (!pb_close_string_substream(stream, &sub)) return false;
        } else {
            if (!pb_skip_field(stream, wt)) return false;
        }
    }
    return eof;
}

int dm_seg_decode(const uint8_t *buf, size_t len, DmElem **out_elems, int *out_count)
{
    if (!out_elems || !out_count) return -1;
    *out_elems = NULL;
    *out_count = 0;
    if (!buf || len == 0) return 0;

    int cap = 64;
    int count = 0;
    DmElem *arr = (DmElem *)malloc((size_t)cap * sizeof *arr);
    if (!arr) return -1;

    pb_istream_t stream = pb_istream_from_buffer((const pb_byte_t *)buf, len);
    pb_wire_type_t wt;
    uint32_t tag = 0;
    bool eof = false;

    while (pb_decode_tag(&stream, &wt, &tag, &eof)) {
        if (tag == 1 && wt == PB_WT_STRING) {
            pb_istream_t sub;
            if (!pb_make_string_substream(&stream, &sub)) {
                free(arr);
                return -1;
            }
            DmElem el;
            bool ok = decode_elem(&sub, &el);
            if (!pb_close_string_substream(&stream, &sub) || !ok) {
                free(arr);
                return -1;
            }
            if (el.content[0]) {
                if (count >= cap) {
                    int ncap = cap * 2;
                    DmElem *narr = (DmElem *)realloc(arr, (size_t)ncap * sizeof *narr);
                    if (!narr) {
                        free(arr);
                        return -1;
                    }
                    arr = narr;
                    cap = ncap;
                }
                arr[count++] = el;
            }
        } else {
            if (!pb_skip_field(&stream, wt)) {
                free(arr);
                return -1;
            }
        }
    }

    if (!eof) {
        free(arr);
        return -1;
    }

    *out_elems = arr;
    *out_count = count;
    return 0;
}
