/*
 * 动态分辨率探测（C-06 禁硬编码分辨率；C-15 单包双机型）。
 *
 * 设计原则：**先动态、后兜底**，且任何一级失败都不得抛异常。
 * 等级顺序：
 *   1) 原生 bili.probeDisplay()（T1.1 交付，读 cfg.json / fb0 / env 三级链，最权威）
 *   2) 宿主 env / getSystemInfoSync（不同宿主版本字段名不一，做防御式取值）
 *   3) window / document 视口（WebView 型宿主）
 *   4) 常量兜底（仅当以上全部不可用；Y09 实测 640×172，270° 旋转后）
 *
 * 本文件保持纯函数，无 require、无 fs（C-11：JS 侧不得访问 fs）。
 */

/* 兜底逻辑分辨率：Y09 framebuffer 172×640 @16bpp，270° 软旋转 → 640×172。
 * 这只是最后一道保险，正常运行必须由上面 1~3 级探测出真实值。 */
export const FALLBACK_DISPLAY = { w: 640, h: 172, bpp: 16, dir: 270 }

/* 校验并规范化一个候选值；不合法返回 null。
 * 注意：原生 JSON 自带 source（0=cfg.json / 1=fb0 / 3=兜底），必须透传，不能丢。 */
export function normalizeDisplay(info) {
  if (!info) return null
  const w = Math.round(Number(info.w))
  const h = Math.round(Number(info.h))
  if (!(w > 0) || !(h > 0)) return null
  const out = {
    w,
    h,
    bpp: Number(info.bpp) || FALLBACK_DISPLAY.bpp,
    dir: typeof info.dir === 'number' ? info.dir : FALLBACK_DISPLAY.dir
  }
  if (typeof info.source === 'number') out.source = info.source
  return out
}

/* 级别 1：原生探测。bili 缺失 / 返回非 JSON / 字段不全 → null。 */
export function probeFromNative(bili) {
  try {
    if (bili && typeof bili.probeDisplay === 'function') {
      return normalizeDisplay(JSON.parse(bili.probeDisplay()))
    }
  } catch (e) {
    /* 落到下一级 */
  }
  return null
}

/* 级别 2：宿主 env / 系统信息（POSC 官方接口，见 posc-docs/docs/jsapi/env/global.md）。
 * 官方字段：$falcon.env.deviceWidth / deviceHeight（设备分辨率），
 * 另兼容 screenWidth/windowWidth 等其它宿主命名。
 *
 * 方向归一：本应用是横屏（gang.txt §3.1，270° 软旋转后为 640×172）。
 * env 报的是设备物理分辨率，可能是竖屏原始值（172×640），
 * 因此这里按"宽 > 高"归一：logicalW = max(dw, dh)、logicalH = min(dw, dh)，
 * 与设备抓屏实际尺寸（640×172）一致。 */
export function probeFromHostEnv() {
  const cands = []
  try {
    /* eslint-disable no-undef */
    if (typeof $falcon !== 'undefined' && $falcon) {
      if ($falcon.env) cands.push($falcon.env)
      if (typeof $falcon.getSystemInfoSync === 'function') cands.push($falcon.getSystemInfoSync())
    }
    if (typeof wx !== 'undefined' && wx && typeof wx.getSystemInfoSync === 'function') {
      cands.push(wx.getSystemInfoSync())
    }
    /* eslint-enable no-undef */
  } catch (e) {
    /* 宿主不支持这些 API 时继续走下一级 */
  }
  for (let i = 0; i < cands.length; i++) {
    const o = cands[i]
    if (!o) continue
    const rawW = o.deviceWidth || o.screenWidth || o.windowWidth || o.width
    const rawH = o.deviceHeight || o.screenHeight || o.windowHeight || o.height
    const hit = normalizeDisplay({ w: Math.max(rawW, rawH), h: Math.min(rawW, rawH), bpp: o.bpp, dir: o.dir })
    if (hit) return hit
  }
  return null
}

/* 级别 3：WebView 视口。 */
export function probeFromViewport() {
  try {
    const w = (typeof window !== 'undefined' && (window.innerWidth || (window.screen && window.screen.width))) || 0
    const h = (typeof window !== 'undefined' && (window.innerHeight || (window.screen && window.screen.height))) || 0
    return normalizeDisplay({ w, h })
  } catch (e) {
    return null
  }
}

/* 统一入口：按等级返回 { w, h, bpp, dir, source, sourceName }，绝不抛异常。
 * source 数值遵循 PLAN T1.2 契约：0=cfg.json 1=fb0/sysfs（均由原生给出）2=$falcon.env 3=兜底。 */
export function resolveDisplay(bili) {
  let hit = probeFromNative(bili)
  if (hit) return Object.assign({ sourceName: 'native' }, hit)

  hit = probeFromHostEnv()
  if (hit) return Object.assign({ source: 2, sourceName: 'host-env' }, hit)

  hit = probeFromViewport()
  if (hit) return Object.assign({ source: 2, sourceName: 'viewport' }, hit)

  return Object.assign({ source: 3, sourceName: 'fallback' }, FALLBACK_DISPLAY)
}

/* T1.2 契约入口：默认导出 probe()。
 * 原生给了 w/h 就再与 $falcon.env 做一次交叉校验（不一致时仍以原生为准，
 * 但把差异写进 storage 便于拉 preferences.json 诊断）。 */
export default function probe(bili) {
  const info = resolveDisplay(bili)
  const env = probeFromHostEnv()
  if (env && info.sourceName === 'native' && (env.w !== info.w || env.h !== info.h)) {
    try {
      /* eslint-disable no-undef */
      if (typeof $falcon !== 'undefined' && $falcon.jsapi && $falcon.jsapi.storage) {
        $falcon.jsapi.storage
          .setStorage({ key: 'probe_conflict', value: JSON.stringify({ native: info, env }) })
          .catch(() => {})
      }
      /* eslint-enable no-undef */
    } catch (e) {
      /* storage 不可用时忽略：诊断信息弱化不影响主链路 */
    }
  }
  return info
}

