#include "test_main.h"
#include "bridge/touch_gate.h"
#include "ui_lvgl/layout_metrics.h"
#include "player/viewport.h"
#include "player/audio_out.h"
#include "ui_lvgl/cover_lru.h"
#include "common/app_prefs.h"
#include "bili_sdk/dislike_store.h"
#include "bili_sdk/auth_qr.h"
#include <stdio.h>
#include <string.h>

void test_layout_metrics(void)
{
    int x = -1, y = -1, w = -1, h = -1;

    lm_update(640, 172);
    CHECK_EQ_INT(lm_get()->videoW, 306);
    CHECK_EQ_INT(lm_get()->videoH, 172);
    CHECK_EQ_INT(lm_get()->dmFont, 14);
    CHECK(lm_get()->trackCount >= 4 && lm_get()->trackCount <= 8);

    /* mode 0 工作台 */
    CHECK_EQ_INT(lm_video_rect(0, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0);
    CHECK_EQ_INT(y, 0);
    CHECK_EQ_INT(w, 306);
    CHECK_EQ_INT(h, 172);

    /* mode 1 影院 fit */
    CHECK_EQ_INT(lm_video_rect(1, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(w, 306);
    CHECK_EQ_INT(h, 172);
    CHECK_EQ_INT(x, (640 - 306) / 2);
    CHECK_EQ_INT(y, 0);

    /* mode 2 影院 crop */
    CHECK_EQ_INT(lm_video_rect(2, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0);
    CHECK_EQ_INT(y, 0);
    CHECK_EQ_INT(w, 640);
    CHECK_EQ_INT(h, 172);

    /* Pro 分辨率金值 */
    lm_update(640, 320);
    CHECK_EQ_INT(lm_get()->videoW, 346);
    CHECK_EQ_INT(lm_get()->videoH, 195);

    /* A7 Pro 1020x240 适配校验 */
    lm_update(1020, 240);
    CHECK_EQ_INT(lm_get()->W, 1020);
    CHECK_EQ_INT(lm_get()->H, 240);
    CHECK_EQ_INT(lm_get()->videoW, 427);
    CHECK_EQ_INT(lm_get()->videoH, 240);
    CHECK_EQ_INT(lm_get()->navW, 61);
    CHECK_EQ_INT(lm_get()->barH, 31);
    CHECK_EQ_INT(lm_get()->cardW, 249);
    CHECK_EQ_INT(lm_get()->coverH, 140);
    CHECK_EQ_INT(lm_get()->fontTitle, 18);
    CHECK_EQ_INT(lm_get()->fontBody, 17);
    CHECK_EQ_INT(lm_get()->fontMeta, 14);
    CHECK_EQ_INT(lm_get()->dmFont, 19);
    CHECK_EQ_INT(lm_get()->trackCount, 7);

    /* A6PRO 560x170 适配校验 */
    lm_update(560, 170);
    CHECK_EQ_INT(lm_get()->W, 560);
    CHECK_EQ_INT(lm_get()->H, 170);
    CHECK_EQ_INT(lm_get()->videoW, 302);
    CHECK_EQ_INT(lm_get()->videoH, 170);
    CHECK_EQ_INT(lm_get()->navW, 43);
    CHECK_EQ_INT(lm_get()->barH, 22);
    CHECK_EQ_INT(lm_get()->cardW, 176);
    CHECK_EQ_INT(lm_get()->coverH, 99);
    CHECK_EQ_INT(lm_get()->fontTitle, 13);
    CHECK_EQ_INT(lm_get()->fontBody, 12);
    CHECK_EQ_INT(lm_get()->fontMeta, 10);
    CHECK_EQ_INT(lm_get()->dmFont, 14);
    CHECK_EQ_INT(lm_get()->trackCount, 7);
    CHECK_EQ_INT(lm_video_rect(0, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0); CHECK_EQ_INT(y, 0); CHECK_EQ_INT(w, 302); CHECK_EQ_INT(h, 170);
    CHECK_EQ_INT(lm_video_rect(1, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 129); CHECK_EQ_INT(y, 0); CHECK_EQ_INT(w, 302); CHECK_EQ_INT(h, 170);
    CHECK_EQ_INT(lm_video_rect(2, &x, &y, &w, &h), 0);
    CHECK_EQ_INT(x, 0); CHECK_EQ_INT(y, 0); CHECK_EQ_INT(w, 560); CHECK_EQ_INT(h, 170);

    /* 裁切全屏几何单测（Y09 640x172 / A7P 1020x240 / A6P 560x170 + 竖屏/超宽） */
    {
        VpRect src;
        int ce = -1, co = -1;

        vp_calc_crop_rect(640, 360, 640, 172, 0, 500, &src);
        CHECK_EQ_INT(src.x, 0); CHECK_EQ_INT(src.y, 0); CHECK_EQ_INT(src.w, 640); CHECK_EQ_INT(src.h, 360);

        vp_calc_crop_rect(640, 360, 640, 172, 1, 0, &src);
        CHECK_EQ_INT(src.x, 0); CHECK_EQ_INT(src.y, 0); CHECK_EQ_INT(src.w, 640); CHECK_EQ_INT(src.h, 172);

        vp_calc_crop_rect(640, 360, 640, 172, 1, 500, &src);
        CHECK_EQ_INT(src.x, 0); CHECK_EQ_INT(src.y, 94); CHECK_EQ_INT(src.w, 640); CHECK_EQ_INT(src.h, 172);

        vp_calc_crop_rect(640, 360, 640, 172, 1, 1000, &src);
        CHECK_EQ_INT(src.x, 0); CHECK_EQ_INT(src.y, 188); CHECK_EQ_INT(src.w, 640); CHECK_EQ_INT(src.h, 172);

        /* A7 Pro 1020x240 播 640x360 */
        vp_calc_crop_rect(640, 360, 1020, 240, 1, 0, &src);
        CHECK_EQ_INT(src.w, 640); CHECK_EQ_INT(src.h, 150); CHECK_EQ_INT(src.y, 0);
        vp_calc_crop_rect(640, 360, 1020, 240, 1, 500, &src);
        CHECK_EQ_INT(src.h, 150); CHECK_EQ_INT(src.y % 2, 0);
        vp_calc_crop_rect(640, 360, 1020, 240, 1, 1000, &src);
        CHECK_EQ_INT(src.y, 210); CHECK_EQ_INT(src.h, 150);

        /* A6 Pro 560x170 播 640x360 */
        vp_calc_crop_rect(640, 360, 560, 170, 1, 0, &src);
        CHECK_EQ_INT(src.w, 640); CHECK_EQ_INT(src.h, 194); CHECK_EQ_INT(src.y, 0);
        vp_calc_crop_rect(640, 360, 560, 170, 1, 1000, &src);
        CHECK_EQ_INT(src.y, 166); CHECK_EQ_INT(src.h, 194);

        /* 竖屏 360x640 裁切与偶数对齐 */
        vp_calc_crop_rect(360, 640, 640, 172, 1, 1000, &src);
        CHECK_EQ_INT(src.w, 360);
        CHECK_EQ_INT(src.h % 2, 0);
        CHECK_EQ_INT(src.y % 2, 0);
        CHECK(src.y + src.h <= 640);

        /* 超宽 840x360 进 306x172（水平居中裁切） */
        vp_calc_crop_rect(840, 360, 306, 172, 1, 500, &src);
        CHECK_EQ_INT(src.y, 0);
        CHECK_EQ_INT(src.h, 360);
        CHECK_EQ_INT(src.x % 2, 0);
        CHECK_EQ_INT(src.w % 2, 0);
        CHECK(src.w < 840 && src.x > 0);

        vp_set_crop(1, -10);
        vp_get_crop(&ce, &co);
        CHECK_EQ_INT(ce, 1); CHECK_EQ_INT(co, 0);
        vp_set_crop(1, 1200);
        vp_get_crop(&ce, &co);
        CHECK_EQ_INT(ce, 1); CHECK_EQ_INT(co, 1000);
        vp_set_crop(0, 500);

        /* 非 16:9 等比内切单测（工作台与影院适应模式：无拉伸、偶数对齐、支持 SAR） */
        VpRect dst;
        /* 1) 16:9 源 640x360 进 Y09 工作台 306x172：基本铺满 */
        vp_calc_fit_rect(640, 360, 1, 1, 0, 0, 306, 172, &dst);
        CHECK_EQ_INT(dst.w, 306); CHECK_EQ_INT(dst.h, 172);
        CHECK_EQ_INT(dst.x, 0); CHECK_EQ_INT(dst.y, 0);

        /* 2) 4:3 源 480x360 进 Y09 306x172：满高 172，等比宽 ~230，左右黑边居中 */
        vp_calc_fit_rect(480, 360, 1, 1, 0, 0, 306, 172, &dst);
        CHECK_EQ_INT(dst.h, 172);
        CHECK_EQ_INT(dst.w % 2, 0);
        CHECK(dst.w >= 228 && dst.w <= 230);
        CHECK_EQ_INT(dst.x, (306 - dst.w) / 2);
        CHECK_EQ_INT(dst.y, 0);

        /* 3) 9:16 竖屏 360x640 进 A7P 影院适应 427x240 @(296,0)：满高 240，宽 ~134，左右黑边居中 */
        vp_calc_fit_rect(360, 640, 1, 1, 296, 0, 427, 240, &dst);
        CHECK_EQ_INT(dst.h, 240);
        CHECK_EQ_INT(dst.w % 2, 0);
        CHECK(dst.w >= 134 && dst.w <= 136);
        CHECK(dst.x > 296 && dst.x + dst.w < 296 + 427);
        CHECK_EQ_INT(dst.y, 0);

        /* 4) 21:9 超宽 840x360 进 A6P 302x170 @(129,0)：满宽 302，等比高 ~130，上下黑边居中 */
        vp_calc_fit_rect(840, 360, 1, 1, 129, 0, 302, 170, &dst);
        CHECK_EQ_INT(dst.w, 302);
        CHECK_EQ_INT(dst.h % 2, 0);
        CHECK(dst.h >= 128 && dst.h <= 130);
        CHECK_EQ_INT(dst.x, 129);
        CHECK_EQ_INT(dst.y, (170 - dst.h) / 2);

        /* 5) 1:1 方形 360x360 进 306x172：满高 172，宽 172 */
        vp_calc_fit_rect(360, 360, 1, 1, 0, 0, 306, 172, &dst);
        CHECK_EQ_INT(dst.w, 172); CHECK_EQ_INT(dst.h, 172);
        CHECK_EQ_INT(dst.x, (306 - 172) / 2); CHECK_EQ_INT(dst.y, 0);

        /* 6) 非方像素 SAR 4:3（如 480x360 SAR 4:3 -> 实际 DAR 16:9）进 306x172：满铺无黑边 */
        vp_calc_fit_rect(480, 360, 4, 3, 0, 0, 306, 172, &dst);
        CHECK_EQ_INT(dst.w, 306); CHECK_EQ_INT(dst.h, 172);
    }

    /* A7P vctl 共享内存音量解析与防误静音单测 */
    {
        uint32_t w_normal[6] = { 0u, 70u, 0u, 0u, 0u, 0u };
        uint32_t w_zero[6] = { 0u, 0u, 0u, 0u, 0u, 0u };
        uint32_t w_shifted[6] = { 0u, 0u, 65u, 0u, 0u, 0u };
        uint32_t w_bad[6] = { 0u, 250u, 0u, 0u, 0u, 0u };

        CHECK_EQ_INT(ao_select_vctl_volume(w_normal, 0), 70);
        CHECK_EQ_INT(ao_select_vctl_volume(w_zero, 0), -1);
        CHECK_EQ_INT(ao_select_vctl_volume(w_zero, 1), 0);
        CHECK_EQ_INT(ao_select_vctl_volume(w_shifted, 0), 65);
        CHECK_EQ_INT(ao_select_vctl_volume(w_bad, 0), -1);

        /* 多槽位追踪：扬声器(slot=1) -> 切有线耳机/蓝牙修改 slot=2/3 -> 立即切换活跃槽位 */
        uint32_t prev[6] = { 0 };
        int has_prev = 0, slot = -1, seen_nz = 0;
        uint32_t w_spk[6]    = { 110u, 25u, 80u, 80u, 80u, 80u };
        uint32_t w_hp_chg[6] = { 110u, 25u, 55u, 80u, 80u, 80u };
        uint32_t w_bt_chg[6] = { 110u, 25u, 55u, 40u, 80u, 80u };
        uint32_t w_bt_0[6]   = { 110u, 25u, 55u,  0u, 80u, 80u };
        CHECK_EQ_INT(ao_select_vctl_volume_tracked(w_spk, prev, &has_prev, &slot, &seen_nz), 25);
        CHECK_EQ_INT(slot, 1);
        CHECK_EQ_INT(ao_select_vctl_volume_tracked(w_hp_chg, prev, &has_prev, &slot, &seen_nz), 55);
        CHECK_EQ_INT(slot, 2);
        CHECK_EQ_INT(ao_select_vctl_volume_tracked(w_bt_chg, prev, &has_prev, &slot, &seen_nz), 40);
        CHECK_EQ_INT(slot, 3);
        CHECK_EQ_INT(ao_select_vctl_volume_tracked(w_bt_0, prev, &has_prev, &slot, &seen_nz), 0);
        CHECK_EQ_INT(slot, 3);

        /* 手势手动音量 vs 系统音量仲裁 */
        int clr = 0;
        /* 1) 手势设 60%，vctl 未变(仍为 25%) -> 仍执行 60%，不清除手动状态 */
        CHECK_EQ_INT(ao_resolve_gain_percent(25, 60, 25, &clr), 60);
        CHECK_EQ_INT(clr, 0);
        /* 2) 系统下拉条改成了 80%（与 sys_at_manual=25 不同）-> 立刻交回系统音量 80% 并清手动状态 */
        CHECK_EQ_INT(ao_resolve_gain_percent(80, 60, 25, &clr), 80);
        CHECK_EQ_INT(clr, 1);
        /* 3) 手势设 60% 且 YVolumeModule 同步改了系统为 60% -> 执行 60% */
        CHECK_EQ_INT(ao_resolve_gain_percent(60, 60, 60, &clr), 60);
        CHECK_EQ_INT(clr, 0);
        /* 4) 之后系统下拉改成 30% -> 立刻交回系统 30% */
        CHECK_EQ_INT(ao_resolve_gain_percent(30, 60, 60, &clr), 30);
        CHECK_EQ_INT(clr, 1);
        /* 5) 无手动覆盖时直接跟系统音量 */
        CHECK_EQ_INT(ao_resolve_gain_percent(45, -1, -1, &clr), 45);
        CHECK_EQ_INT(clr, 0);

        /* Becoming-Noisy 防外放熔断判定：仅 外设(BT/USB) -> 内置扬声器 触发 */
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_BT, AO_ROUTE_SPK), 1);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_WIRED_USB, AO_ROUTE_SPK), 1);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_SPK, AO_ROUTE_BT), 0);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_SPK, AO_ROUTE_WIRED_USB), 0);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_BT, AO_ROUTE_WIRED_USB), 0);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_WIRED_USB, AO_ROUTE_BT), 0);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_SPK, AO_ROUTE_SPK), 0);
        CHECK_EQ_INT(ao_should_become_noisy(AO_ROUTE_BT, AO_ROUTE_BT), 0);

        /* USB-C 数字耳机声卡号 /proc/asound/cards 解析 */
        CHECK_EQ_INT(ao_parse_usb_card_from_proc(NULL), -1);
        CHECK_EQ_INT(ao_parse_usb_card_from_proc(""), -1);
        CHECK_EQ_INT(ao_parse_usb_card_from_proc(
            " 0 [rockchiprv1106a]: rockchip_rv1106 - rockchip,rv1106-acodec\n"
            "                      rockchip,rv1106-acodec\n"), -1);
        CHECK_EQ_INT(ao_parse_usb_card_from_proc(
            " 0 [rockchiprv1106a]: rockchip_rv1106 - rockchip,rv1106-acodec\n"
            " 1 [Audio          ]: USB-Audio - TypeC Digital Headset\n"
            "                      Generic TypeC Digital Headset at usb-ff300000.usb-1, full speed\n"), 1);
        CHECK_EQ_INT(ao_parse_usb_card_from_proc(
            " 0 [acodec         ]: rv1106-acodec - rv1106-acodec\n"
            " 2 [Headset        ]: Vendor - DAC\n"
            "                      DAC at usb-xhci-hcd.0.auto-1, high speed\n"), 2);

        /* 路由感知版 vctl 音量：扬声器静音(words[1]==0) 时严禁回退读取蓝牙/耳机槽位(words[2..5]) */
        uint32_t r_prev[6] = { 0 };
        int r_has_prev = 0, r_slot = -1, r_seen_nz = 0;
        uint32_t w_spk_mute_bt_loud[6] = { 110u, 0u, 0u, 0u, 0u, 65u };
        uint32_t w_spk_loud_bt_loud[6] = { 110u, 35u, 0u, 0u, 0u, 65u };
        uint32_t w_bt_chg2[6]          = { 110u, 0u, 0u, 0u, 0u, 50u };
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_SPK, w_spk_mute_bt_loud, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 0);
        CHECK_EQ_INT(r_slot, 1);
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_SPK, w_spk_loud_bt_loud, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 35);
        CHECK_EQ_INT(r_slot, 1);
        /* v1.0.8: 切换到蓝牙路由直读 words[5](bt_volume)，即便扬声器 words[1]==0 且已有 seen_nz 历史也绝不静音 */
        r_seen_nz = 1;
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_BT, w_spk_mute_bt_loud, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 65);
        CHECK_EQ_INT(r_slot, 5);
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_BT, w_bt_chg2, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 50);
        CHECK_EQ_INT(r_slot, 5);
        /* 蓝牙断开瞬间回落到扬声器：SPK 路由仍严格返回 words[1]==0 */
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_SPK, w_bt_chg2, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 0);
        CHECK_EQ_INT(r_slot, 1);
        /* HOST(YAudioModule) 在 YVolumeModule 就绪时由 HAL/BlueALSA 原生控音，禁止软件二次衰减 */
        CHECK_EQ_INT(ao_host_needs_sw_scale(1), 0);
        CHECK_EQ_INT(ao_host_needs_sw_scale(0), 1);

        /* v1.0.7: Type-C 数字耳机路由严格直读 words[4](dhs_volume)，扬声器静音(words[1]==0) 绝不连带静音耳机 */
        uint32_t w_spk0_dhs75[6] = { 110u, 0u, 80u, 80u, 75u, 60u };
        uint32_t w_spk0_dhs40[6] = { 110u, 0u, 80u, 80u, 40u, 60u };
        r_has_prev = 0; r_slot = -1; r_seen_nz = 1; /* 模拟切路由前已有非零历史 */
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_WIRED_USB, w_spk0_dhs75, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 75);
        CHECK_EQ_INT(r_slot, 4);
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_WIRED_USB, w_spk0_dhs40, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 40);
        CHECK_EQ_INT(r_slot, 4);

        /* v1.0.7: 多 USB 声卡掩码解析（支持 card1 仅麦、card2 播放等场景） */
        unsigned int umask = ao_parse_usb_cards_mask_from_proc(
            " 0 [acodec]: rv1106-acodec - rv1106-acodec\n"
            " 1 [Mic   ]: USB-Audio - USB Mic\n"
            " 2 [DAC   ]: USB-Audio - TypeC DAC\n");
        CHECK_EQ_INT((int)umask, (1 << 1) | (1 << 2));

        /* v1.0.7: 路由目标采样率（BT 优先 BlueALSA 协商值，默认 48000；USB 优先 48000；SPK 保持 44100） */
        CHECK_EQ_INT(ao_target_rate_for_route(AO_ROUTE_BT, 44100, 48000), 48000);
        CHECK_EQ_INT(ao_target_rate_for_route(AO_ROUTE_BT, 44100, 44100), 44100);
        CHECK_EQ_INT(ao_target_rate_for_route(AO_ROUTE_BT, 44100, 0), 48000);
        CHECK_EQ_INT(ao_target_rate_for_route(AO_ROUTE_WIRED_USB, 44100, 0), 48000);
        CHECK_EQ_INT(ao_target_rate_for_route(AO_ROUTE_SPK, 44100, 0), 44100);

        /* v1.0.7: 阻塞硬件后端禁用多余墙钟限速；占位播与异常飞跑兜底生效 */
        int streak = 0;
        CHECK_EQ_INT(ao_compute_soft_pace_sleep_ms(0, 200, 50, 0, &streak), 70);
        CHECK_EQ_INT(ao_compute_soft_pace_sleep_ms(1, 500, 100, 21, &streak), 0);
        CHECK_EQ_INT(streak, 0);
        for (int k = 0; k < 15; k++) {
            CHECK_EQ_INT(ao_compute_soft_pace_sleep_ms(1, 2000, 100, 0, &streak), 0);
        }
        /* 第 16 次连续 <1ms 快写且领先 1900ms > 1200ms 时兜底限速 700ms */
        CHECK_EQ_INT(ao_compute_soft_pace_sleep_ms(1, 2000, 100, 0, &streak), 700);
    }

    /* v1.0.7: 视口感知封面 LRU 单测（永不驱逐可见卡片 0..2，且滚动回看可安全淘汰最远项） */
    {
        uint8_t loaded[48];
        uint32_t stamps[48];
        memset(loaded, 0, sizeof loaded);
        memset(stamps, 0, sizeof stamps);
        uint32_t clk = 0;

        /* 模拟 A6 Pro 首屏视口 [0, 2]，依次收到 24 张封面，预算 20 槽 */
        for (int i = 0; i < 24; ++i) {
            if (!cover_lru_should_skip_offscreen(loaded, 24, 20, i, 0, 2, 2)) {
                int live = 0;
                for (int k = 0; k < 24; ++k) if (loaded[k]) live++;
                if (live >= 20) {
                    int v = cover_lru_pick_victim(loaded, stamps, 24, i, 0, 2, 2);
                    CHECK(v < 0 || v > 4); /* 严禁驱逐保护窗 [0..4] */
                    if (v >= 0) loaded[v] = 0;
                }
                loaded[i] = 1;
                stamps[i] = ++clk;
            }
        }
        /* 可见卡片 0, 1, 2 必须 100% 仍在槽中，绝不会消失成纯色 */
        CHECK_EQ_INT(loaded[0], 1);
        CHECK_EQ_INT(loaded[1], 1);
        CHECK_EQ_INT(loaded[2], 1);
        /* 屏外远端卡片 20..23 应被跳过而非挤掉可见卡片 */
        CHECK_EQ_INT(loaded[20], 0);
        CHECK_EQ_INT(loaded[23], 0);

        /* 用户右滑到视口 [20, 22]：需要加载 20, 21, 22，驱逐应从最左端 0, 1, 2 开始 */
        for (int i = 20; i <= 22; ++i) {
            CHECK_EQ_INT(cover_lru_should_skip_offscreen(loaded, 24, 20, i, 20, 22, 2), 0);
            int v = cover_lru_pick_victim(loaded, stamps, 24, i, 20, 22, 2);
            CHECK(v >= 0 && v < 18);
            loaded[v] = 0;
            loaded[i] = 1;
            stamps[i] = ++clk;
        }
        CHECK_EQ_INT(loaded[20], 1);
        CHECK_EQ_INT(loaded[21], 1);
        CHECK_EQ_INT(loaded[22], 1);

        /* 用户左滑回到 [0, 2]：重贴 0, 1, 2 时驱逐最右端 22, 21, 20，绝不互相驱逐 */
        for (int i = 0; i <= 2; ++i) {
            if (!loaded[i]) {
                int v = cover_lru_pick_victim(loaded, stamps, 24, i, 0, 2, 2);
                CHECK(v > 4);
                loaded[v] = 0;
                loaded[i] = 1;
                stamps[i] = ++clk;
            }
        }
        CHECK_EQ_INT(loaded[0], 1);
        CHECK_EQ_INT(loaded[1], 1);
        CHECK_EQ_INT(loaded[2], 1);
    }

    /* v1.0.8: TouchGate 下拉菜单门控与原生 topGuard 单测 */
    {
        TouchGate tg;
        int ox[2], oy[2], op[2];
        touch_gate_reset(&tg);

        /* 1) 下拉菜单打开：0->1 返回 1（触发取消手势），期间水平滑动（音量/亮度条）全部丢弃 */
        CHECK_EQ_INT(touch_gate_set_blocked(&tg, 1), 1);
        CHECK_EQ_INT(touch_gate_set_blocked(&tg, 1), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 200, 120, 1, 240, ox, oy, op), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 450, 120, 1, 240, ox, oy, op), 0);
        /* 下拉菜单在手指未抬起时关闭：必须等本次抬手后才恢复转发 */
        CHECK_EQ_INT(touch_gate_set_blocked(&tg, 0), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 460, 120, 1, 240, ox, oy, op), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 460, 120, 2, 240, ox, oy, op), 0);
        /* 抬手之后的新点击正常放行（首帧按下 phase=0，抬起 phase=2） */
        CHECK_EQ_INT(touch_gate_filter(&tg, 300, 120, 1, 240, ox, oy, op), 1);
        CHECK_EQ_INT(op[0], 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 300, 120, 2, 240, ox, oy, op), 1);
        CHECK_EQ_INT(op[0], 2);

        /* 2) 原生 topGuard：顶部禁区起手向下滑动（拉系统下拉菜单）全程吞掉 */
        CHECK_EQ_INT(touch_gate_filter(&tg, 500, 8, 1, 240, ox, oy, op), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 502, 24, 1, 240, ox, oy, op), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 502, 80, 1, 240, ox, oy, op), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 502, 80, 2, 240, ox, oy, op), 0);

        /* 3) 顶部禁区短按（如 560x170 顶栏「返回/全屏」按钮）：抬手时补发按下(0)+抬起(2) */
        CHECK_EQ_INT(touch_gate_filter(&tg, 28, 10, 1, 170, ox, oy, op), 0);
        CHECK_EQ_INT(touch_gate_filter(&tg, 29, 11, 2, 170, ox, oy, op), 2);
        CHECK_EQ_INT(ox[0], 28); CHECK_EQ_INT(oy[0], 10); CHECK_EQ_INT(op[0], 0);
        CHECK_EQ_INT(ox[1], 29); CHECK_EQ_INT(oy[1], 11); CHECK_EQ_INT(op[1], 2);
    }

    /* v1.0.9: RV1106 /sys/class/sound/card<c> USB 数字耳机探测单测 */
    {
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/ffb00000.usb/usb1/1-1/1-1:1.0/sound/card1", 0), 1);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/ffb00000.usb/usb1/1-1/1-1:1.0/sound/card1", 1), 1);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/acodec-sound/sound/card0", 0), 0);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/acodec-sound/sound/card0", 1), 0);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/hdmi-sound/sound/card1", 1), 0);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/virtual/sound/card1/loopback", 1), 0);
        /* A6 Pro (!has_bt_alsa_stack -> allow_non_internal=1) 非内置泛型声卡放行；A7p (allow=0) 不误判 */
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/typec-audio/sound/card1", 0), 0);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("../../devices/platform/typec-audio/sound/card1", 1), 1);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("", 0), 0);
        CHECK_EQ_INT(ao_is_sysfs_usb_sound_link("", 1), 1);
    }

    /* v1.0.9: AppPrefs 持久化与边界清洗单测 */
    {
        const char *tmp_path = "/tmp/bilipen_test_app_cfg.json";
        AppPrefs p, p2;
        remove(tmp_path);
        app_prefs_defaults(&p);
        CHECK_EQ_INT(p.loop_mode, 0);
        CHECK_EQ_INT(p.cinema_mode, 0);
        CHECK_EQ_INT(p.speed_idx, 0);
        CHECK_EQ_INT(p.dm_default_on, 1);

        p.loop_mode = 99;
        p.cinema_mode = -2;
        p.speed_idx = 10;
        p.dm_default_on = 5;
        app_prefs_sanitize(&p);
        CHECK_EQ_INT(p.loop_mode, 0);
        CHECK_EQ_INT(p.cinema_mode, 0);
        CHECK_EQ_INT(p.speed_idx, 0);
        CHECK_EQ_INT(p.dm_default_on, 1);

        p.loop_mode = 1;
        p.cinema_mode = 2;
        p.speed_idx = 3;
        p.dm_default_on = 0;
        CHECK_EQ_INT(app_prefs_save(&p, tmp_path), 0);

        app_prefs_defaults(&p2);
        CHECK_EQ_INT(app_prefs_load(&p2, tmp_path), 0);
        CHECK_EQ_INT(p2.loop_mode, 1);
        CHECK_EQ_INT(p2.cinema_mode, 2);
        CHECK_EQ_INT(p2.speed_idx, 3);
        CHECK_EQ_INT(p2.dm_default_on, 0);
        remove(tmp_path);
    }

    /* v1.0.9: DislikeStore 视频/UP主屏蔽与 JSON 持久化单测 */
    {
        const char *tmp_path = "/tmp/bilipen_test_disliked.json";
        DislikeStore ds, ds2;
        int nb = 0, nu = 0;
        remove(tmp_path);
        ds_init(&ds);
        CHECK_EQ_INT(ds_is_blocked(&ds, "BV1xx411c7mD", "TestUP"), 0);

        CHECK_EQ_INT(ds_add_bvid(&ds, "BV1xx411c7mD"), 1);
        CHECK_EQ_INT(ds_add_bvid(&ds, "BV1xx411c7mD"), 1); /* 重复置顶并去重 */
        CHECK_EQ_INT(ds_add_up(&ds, "Bad\"UP\\Name"), 1);
        CHECK_EQ_INT(ds_is_blocked(&ds, "BV1xx411c7mD", "OtherUP"), 1);
        CHECK_EQ_INT(ds_is_blocked(&ds, "BV1yy411c7mD", "Bad\"UP\\Name"), 1);
        CHECK_EQ_INT(ds_is_blocked(&ds, "BV1yy411c7mD", "GoodUP"), 0);
        CHECK_EQ_INT(ds_count(&ds, &nb, &nu), 2);
        CHECK_EQ_INT(nb, 1);
        CHECK_EQ_INT(nu, 1);

        CHECK_EQ_INT(ds_save(&ds, tmp_path), 0);
        ds_init(&ds2);
        CHECK_EQ_INT(ds_load(&ds2, tmp_path), 2);
        CHECK_EQ_INT(ds_is_blocked(&ds2, "BV1xx411c7mD", "Any"), 1);
        CHECK_EQ_INT(ds_is_blocked(&ds2, "BV1zz", "Bad\"UP\\Name"), 1);
        CHECK_EQ_INT(ds_is_blocked(&ds2, "BV1zz", "GoodUP"), 0);

        ds_clear(&ds2);
        CHECK_EQ_INT(ds_count(&ds2, &nb, &nu), 0);
        CHECK_EQ_INT(ds_is_blocked(&ds2, "BV1xx411c7mD", "Bad\"UP\\Name"), 0);
        remove(tmp_path);
    }

    /* v1.0.9: Cookie 文本解析单测（Cookie 头、多行 KEY=VAL、引号、裸 SESSDATA、非法输入） */
    {
        char sess[128], jct[64], uid[32], b3[96], b4[96];

        CHECK_EQ_INT(bs_auth_parse_cookie_str(
            "Cookie: SESSDATA=abc%2C123456%2C789; bili_jct=csrf999; DedeUserID=424242; buvid3=B3VAL; buvid4=B4VAL",
            sess, sizeof(sess), jct, sizeof(jct), uid, sizeof(uid), b3, sizeof(b3), b4, sizeof(b4)), 0);
        CHECK(strcmp(sess, "abc%2C123456%2C789") == 0);
        CHECK(strcmp(jct, "csrf999") == 0);
        CHECK(strcmp(uid, "424242") == 0);
        CHECK(strcmp(b3, "B3VAL") == 0);
        CHECK(strcmp(b4, "B4VAL") == 0);

        CHECK_EQ_INT(bs_auth_parse_cookie_str(
            "SESSDATA=\"multi_line_sess_val_1234\"\nbili_jct='jct_val'\nDedeUserID=10086\n",
            sess, sizeof(sess), jct, sizeof(jct), uid, sizeof(uid), b3, sizeof(b3), b4, sizeof(b4)), 0);
        CHECK(strcmp(sess, "multi_line_sess_val_1234") == 0);
        CHECK(strcmp(jct, "jct_val") == 0);
        CHECK(strcmp(uid, "10086") == 0);

        CHECK_EQ_INT(bs_auth_parse_cookie_str(
            "  bare_sessdata_token_0123456789abcdef  ",
            sess, sizeof(sess), jct, sizeof(jct), uid, sizeof(uid), b3, sizeof(b3), b4, sizeof(b4)), 0);
        CHECK(strcmp(sess, "bare_sessdata_token_0123456789abcdef") == 0);
        CHECK(strcmp(jct, "") == 0);
        CHECK(strcmp(uid, "") == 0);

        CHECK_EQ_INT(bs_auth_parse_cookie_str(
            "short",
            sess, sizeof(sess), jct, sizeof(jct), uid, sizeof(uid), b3, sizeof(b3), b4, sizeof(b4)), -1);
        CHECK_EQ_INT(bs_auth_parse_cookie_str(
            "bili_jct=only_jct_no_sess",
            sess, sizeof(sess), jct, sizeof(jct), uid, sizeof(uid), b3, sizeof(b3), b4, sizeof(b4)), -1);
    }

    /* 恢复 640x172 以免影响后续测试 */
    lm_update(640, 172);
}
