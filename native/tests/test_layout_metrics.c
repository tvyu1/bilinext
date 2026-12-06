#include "test_main.h"
#include "ui_lvgl/layout_metrics.h"
#include "player/viewport.h"
#include "player/audio_out.h"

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
        uint32_t w_spk_mute_bt_loud[6] = { 110u, 0u, 0u, 65u, 0u, 0u };
        uint32_t w_spk_loud_bt_loud[6] = { 110u, 35u, 0u, 65u, 0u, 0u };
        uint32_t w_bt_chg2[6]          = { 110u, 0u, 0u, 50u, 0u, 0u };
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_SPK, w_spk_mute_bt_loud, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 0);
        CHECK_EQ_INT(r_slot, 1);
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_SPK, w_spk_loud_bt_loud, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 35);
        CHECK_EQ_INT(r_slot, 1);
        /* 切换到蓝牙路由后重新初始化追踪，应读蓝牙槽位 65 并在调节后跟到 50 */
        r_has_prev = 0; r_slot = -1; r_seen_nz = 0;
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_BT, w_spk_mute_bt_loud, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 65);
        CHECK_EQ_INT(r_slot, 3);
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_BT, w_bt_chg2, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 50);
        CHECK_EQ_INT(r_slot, 3);
        /* 蓝牙断开瞬间回落到扬声器：即便历史 slot=3，SPK 路由也严格返回 words[1]==0 */
        CHECK_EQ_INT(ao_select_vctl_volume_for_route(AO_ROUTE_SPK, w_bt_chg2, r_prev, &r_has_prev, &r_slot, &r_seen_nz), 0);
        CHECK_EQ_INT(r_slot, 1);
    }

    /* 恢复 640x172 以免影响后续测试 */
    lm_update(640, 172);
}
