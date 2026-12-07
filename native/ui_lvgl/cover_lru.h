#ifndef UI_LVGL_COVER_LRU_H
#define UI_LVGL_COVER_LRU_H

#include <stdint.h>

/*
 * 视口感知封面 LRU 策略（纯函数，HOST_TEST 可直接单测）：
 * 1) 严禁驱逐可视窗口 [vis_first - margin, vis_last + margin] 内的任意已加载封面；
 * 2) 在窗口外按“距视口中心最远优先、同距按最早时间戳”挑选淘汰对象；
 * 3) 当预算已满且待投递的屏外卡片比当前所有已加载卡片都更远时，跳过投递（像素保留在控制器槽位，
 *    滚动接近时由视口回调即时重贴），彻底根除“24条首屏/返页加载时后方卡片把可见 0~2 号驱逐成纯色”。
 */

static inline int cover_lru_abs_i(int v)
{
    return v < 0 ? -v : v;
}

static inline int cover_lru_in_protected(int idx, int vis_first, int vis_last, int margin)
{
    if (vis_first < 0 || vis_last < vis_first) return 0;
    if (margin < 0) margin = 0;
    return (idx >= vis_first - margin && idx <= vis_last + margin) ? 1 : 0;
}

static inline int cover_lru_pick_victim(const uint8_t *loaded, const uint32_t *stamps,
                                        int count, int target_idx,
                                        int vis_first, int vis_last, int margin)
{
    if (!loaded || count <= 0) return -1;
    int center2 = (vis_first >= 0 && vis_last >= vis_first) ? (vis_first + vis_last) : 0;
    int best = -1;
    int best_dist2 = -1;
    uint32_t best_stamp = 0xFFFFFFFFu;

    for (int k = 0; k < count; ++k) {
        if (!loaded[k] || k == target_idx) continue;
        if (cover_lru_in_protected(k, vis_first, vis_last, margin)) continue;
        int dist2 = cover_lru_abs_i(k * 2 - center2);
        uint32_t st = stamps ? stamps[k] : 0u;
        if (best < 0 || dist2 > best_dist2 || (dist2 == best_dist2 && st < best_stamp)) {
            best = k;
            best_dist2 = dist2;
            best_stamp = st;
        }
    }
    return best;
}

static inline int cover_lru_should_skip_offscreen(const uint8_t *loaded, int count, int budget,
                                                  int target_idx, int vis_first, int vis_last,
                                                  int margin)
{
    if (!loaded || count <= 0 || budget <= 0 || target_idx < 0 || target_idx >= count) return 0;
    if (loaded[target_idx]) return 0;
    if (cover_lru_in_protected(target_idx, vis_first, vis_last, margin)) return 0;

    int live = 0;
    int center2 = (vis_first >= 0 && vis_last >= vis_first) ? (vis_first + vis_last) : 0;
    int max_evict_dist2 = -1;
    for (int k = 0; k < count; ++k) {
        if (!loaded[k]) continue;
        live++;
        if (cover_lru_in_protected(k, vis_first, vis_last, margin)) continue;
        int d2 = cover_lru_abs_i(k * 2 - center2);
        if (d2 > max_evict_dist2) max_evict_dist2 = d2;
    }
    if (live < budget) return 0;
    if (max_evict_dist2 < 0) return 1; /* 全部已加载槽均在保护窗内，屏外卡片不得挤掉它们 */
    int target_dist2 = cover_lru_abs_i(target_idx * 2 - center2);
    return (target_dist2 >= max_evict_dist2) ? 1 : 0;
}

#endif /* UI_LVGL_COVER_LRU_H */
