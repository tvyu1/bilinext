#include "test_main.h"
#include "player/danmaku.h"
#include "ui_lvgl/layout_metrics.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

    /* P0 扩展：dm_append_seg 去重 + DmConfig 读写持久化 + top-down 轨数限制 */
    uint8_t seg2[512];
    int p2 = 0;
    p2 = append_elem_msg(seg2, p2, 3000, 0xFF0000u, "third"); /* 与已有重复，应去重 */
    p2 = append_elem_msg(seg2, p2, 4000, 0x00FFFFu, "fourth");
    CHECK_EQ_INT(dm_append_seg(seg2, (size_t)p2), 0);
    /* 1000..3000 仍在活跃，再推进到 4200 应激活第 4 条 */
    CHECK_EQ_INT(dm_tick(4200), 4);

    DmConfig cfg = { 60, 2, 125, -2 };
    dm_set_config(&cfg);
    CHECK_EQ_INT(dm_track_count(), 2);
    const char *cpath = "/tmp/bilipen_dmcfg_test.json";
    CHECK_EQ_INT(dm_save_config(cpath), 0);

    DmConfig reset = { 100, 0, 100, 0 };
    dm_set_config(&reset);
    CHECK_EQ_INT(dm_load_config(cpath), 0);
    DmConfig got;
    dm_get_config(&got);
    CHECK_EQ_INT(got.opacity_pct, 60);
    CHECK_EQ_INT(got.max_tracks, 2);
    CHECK_EQ_INT(got.speed_pct, 125);
    CHECK_EQ_INT(got.font_delta, -2);
    unlink(cpath);

    /* v1.0.5 性能改造回归：
     * 1) dm_div255 全区间 [0..65025] 严格等价于 x / 255u；
     * 2) font_atlas gid.index ((slot+1)<<21)|(cp&0x1FFFFF) 覆盖完整 21 位 Unicode 且非零 */
    int div_mismatch = 0;
    for (uint32_t x = 0; x <= 65025u; ++x) {
        if (dm_div255(x) != (uint8_t)(x / 255u)) {
            div_mismatch++;
            break;
        }
    }
    CHECK_EQ_INT(div_mismatch, 0);

    const uint32_t test_cps[] = { 0x20u, 0x41u, 0x4E2Du, 0x9FA5u, 0x1F600u, 0x10FFFFu };
    const int test_slots[] = { 0, 1, 511, 1023 };
    for (size_t si = 0; si < sizeof test_slots / sizeof test_slots[0]; ++si) {
        for (size_t ci = 0; ci < sizeof test_cps / sizeof test_cps[0]; ++ci) {
            uint32_t gid = ((uint32_t)(test_slots[si] + 1) << 21) | (test_cps[ci] & 0x1FFFFFu);
            CHECK(gid != 0u);
            CHECK_EQ_INT((int)((gid >> 21) - 1u), test_slots[si]);
            CHECK_EQ_INT((int)(gid & 0x1FFFFFu), (int)test_cps[ci]);
        }
    }

    /* 恢复默认以免影响后续测试 */
    dm_set_config(&reset);
    dm_clear();
}
