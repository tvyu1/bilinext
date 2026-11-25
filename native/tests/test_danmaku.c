#include "test_main.h"
#include "player/danmaku.h"
#include "ui_lvgl/layout_metrics.h"

#include <string.h>

static int append_varint(uint8_t *out, int pos, uint64_t v)
{
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        out[pos++] = b;
    } while (v);
    return pos;
}

static int encode_elem(uint8_t *out, int32_t progress_ms, uint32_t color, const char *text)
{
    int p = 0;
    /* field 2: progress (varint) -> tag = (2<<3)|0 = 0x10 */
    out[p++] = 0x10;
    p = append_varint(out, p, (uint64_t)(uint32_t)progress_ms);
    /* field 5: color -> tag = (5<<3)|0 = 0x28 */
    out[p++] = 0x28;
    p = append_varint(out, p, (uint64_t)color);
    /* field 7: content -> tag = (7<<3)|2 = 0x3A */
    int slen = (int)strlen(text);
    out[p++] = 0x3A;
    p = append_varint(out, p, (uint64_t)slen);
    memcpy(out + p, text, (size_t)slen);
    p += slen;
    return p;
}

static int append_elem_msg(uint8_t *seg, int pos, int32_t progress_ms, uint32_t color, const char *text)
{
    uint8_t sub[256];
    int slen = encode_elem(sub, progress_ms, color, text);
    /* field 1 of DmSegMobileReply: elems -> tag = (1<<3)|2 = 0x0A */
    seg[pos++] = 0x0A;
    pos = append_varint(seg, pos, (uint64_t)slen);
    memcpy(seg + pos, sub, (size_t)slen);
    return pos + slen;
}

void test_danmaku(void)
{
    lm_update(640, 172);
    CHECK_EQ_INT(dm_track_count(), lm_get()->trackCount);

    /* 故意乱序写入 3 条不同时间的弹幕 */
    uint8_t seg[512];
    int pos = 0;
    pos = append_elem_msg(seg, pos, 3000, 0xFF0000u, "third");
    pos = append_elem_msg(seg, pos, 1000, 0xFFFFFFu, "first");
    pos = append_elem_msg(seg, pos, 2000, 0x00FF00u, "second");

    CHECK_EQ_INT(dm_load_seg(seg, (size_t)pos), 0);
    CHECK_EQ_INT(dm_tick(500), 0);
    CHECK_EQ_INT(dm_tick(1500), 1); /* 先到先出：仅 1000ms */
    CHECK_EQ_INT(dm_tick(3500), 3);
    CHECK(dm_active_count() <= dm_track_count());

    static uint8_t frame[306 * 172 * 4];
    memset(frame, 0, sizeof frame);
    CHECK_EQ_INT(dm_render(frame, 306, 172, 306 * 4), 3);

    int nonzero = 0;
    for (size_t i = 0; i < sizeof frame; i++) {
        if (frame[i] != 0) { nonzero = 1; break; }
    }
    CHECK(nonzero == 1);
    dm_clear();
}
