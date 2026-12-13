/*
 * 系统输入法封装（T1.5）。
 *
 * 权威依据：posc-docs/docs/app/keyboard.md（设备无 <input>，文本输入必须走 `global` 模块的输入会话）。
 * 与计划原稿的差异（D-48，以官方文档为准）：
 *   1) `startTextEdit(config)` **返回 uuid**，不需要（也不应该）自己在 config 里传 uuid；
 *   2) `textEditFinished` 回调签名是 **`(uuid, jsonData)` 两个参数**，不是单对象 `res`；
 *   3) config 的占位提示字段名是 `placeholder`（不是 `hint`），且必须是 **JSON 字符串**。
 *
 * 三条铁律（文档「典型坑」+ C-29）：
 *   - 回调第一行核对 uuid，避免串到别的输入框；
 *   - 只在 `editConfirmed === true` 时采纳文本，取消不覆盖原值；
 *   - **绝不在回调栈内调 closeTextEdit**（会闪退）：回调只把结果交给业务方，
 *     由业务方在处理完之后调 close()。
 */
import globalModule from 'global'

let cached = null // 单例 Global 实例
let handler = null // 已注册的结果监听器（只注册一次）
let pending = null // { uuid, onDone }
let topPanelHandler = null // 系统下拉菜单可见性监听器

/* 能力探测：宿主是否提供 global 模块。返回 { ok, reason }，绝不抛异常。 */
export function available() {
  try {
    if (!globalModule || typeof globalModule.Global !== 'function') {
      return { ok: false, reason: 'no Global ctor' }
    }
    const g = ensure()
    if (!g) return { ok: false, reason: 'ctor failed' }
    if (typeof g.startTextEdit !== 'function') return { ok: false, reason: 'no startTextEdit' }
    if (!g.textEditFinished || typeof g.textEditFinished.on !== 'function') {
      return { ok: false, reason: 'no textEditFinished' }
    }
    return { ok: true, reason: '' }
  } catch (e) {
    return { ok: false, reason: String(e) }
  }
}

function ensure() {
  try {
    if (!cached) cached = new globalModule.Global()
  } catch (e) {
    cached = null
  }
  return cached
}

/* 监听器只注册一次（文档要求 mounted 阶段就注册，晚于打开会收不到回调）。 */
function attach() {
  if (handler) return
  const g = ensure()
  if (!g || !g.textEditFinished) return

  handler = (uuid, json) => {
    try {
      if (!pending || uuid !== pending.uuid) return // 不是本次会话，忽略
      let text = null
      let ok = false
      try {
        const r = JSON.parse(json || '{}')
        ok = !!r && r.editConfirmed === true
        text = ok ? r.text || '' : null
      } catch (e) {
        ok = false
        text = null
      }
      const cb = pending.onDone
      pending = null // 先清 pending，再回调
      if (typeof cb === 'function') cb(text, ok) // 业务方负责稍后 close()
    } catch (e) {
      /* 回调内异常不得冒泡到宿主 */
    }
  }

  try {
    g.textEditFinished.on(handler)
  } catch (e) {
    handler = null
  }
}

/*
 * 打开输入法。
 * opts: { text, hint(兼容 placeholder), placeholder, inputType, maxlength, enterButtonText, multiLines }
 * onDone(text|null, confirmed:boolean)
 */
export function open(opts, onDone) {
  const o = opts || {}
  try {
    const g = ensure()
    if (!g) {
      if (onDone) onDone(null, false)
      return null
    }

    attach()
    close() // 打开新键盘前先关旧的，避免两层键盘叠加

    const config = {
      text: o.text || '',
      placeholder: o.placeholder || o.hint || '',
      autofocus: true,
      maxlength: typeof o.maxlength === 'number' ? o.maxlength : -1,
      inputType: o.inputType || 'ZhCNPreferred',
      enterButtonText: o.enterButtonText || '确认',
      multiLinesEditVisible: o.multiLines === true
    }

    const uuid = g.startTextEdit(JSON.stringify(config))
    if (!uuid) {
      if (onDone) onDone(null, false)
      return null
    }
    pending = { uuid: uuid, onDone: onDone }
    return uuid
  } catch (e) {
    if (onDone) onDone(null, false)
    return null
  }
}

/* 是否有正在进行的输入会话（供页面在返回键处理时判断是否应吞掉按键）。 */
export function isPending() {
  return !!pending
}

/* 关闭当前会话（业务方处理完结果后调用；不要在回调栈内调）。 */
export function close() {
  try {
    if (pending && cached && typeof cached.closeTextEdit === 'function') {
      cached.closeTextEdit(pending.uuid)
    }
  } catch (e) {
    /* 忽略：关闭失败不应影响业务 */
  }
  pending = null
}

/* 页面销毁兜底：注销监听 + 关闭可能残留的会话（文档「与页面其它输入的配合」）。 */
export function destroy() {
  try {
    if (handler && cached && cached.textEditFinished && typeof cached.textEditFinished.off === 'function') {
      cached.textEditFinished.off(handler)
    }
  } catch (e) {
    /* 忽略 */
  }
  try {
    if (
      topPanelHandler &&
      cached &&
      cached.topPanelShowingStatusChanged &&
      typeof cached.topPanelShowingStatusChanged.off === 'function'
    ) {
      cached.topPanelShowingStatusChanged.off(topPanelHandler)
    }
  } catch (e) {
    /* 忽略 */
  }
  close()
  handler = null
  topPanelHandler = null
  cached = null
}

/* 查询系统下拉菜单（SettingPanel）当前是否展开（Y09 / A7 / A7p / A6 Pro 均已核实提供）。 */
export function isTopPanelShowing() {
  try {
    if (!globalModule || typeof globalModule.Global !== 'function') return false
    const g = ensure()
    if (!g) return false
    if (typeof g.getTopPanelShowing === 'function') return !!g.getTopPanelShowing()
    if (typeof g.topPanelIsShowing === 'function') return !!g.topPanelIsShowing()
  } catch (e) {
    /* 忽略 */
  }
  return false
}

/* 订阅系统下拉菜单展开/收起事件，用于屏蔽穿透到底层 evdev 的滑条触控。 */
export function subscribeTopPanel(cb) {
  if (typeof cb !== 'function') return false
  try {
    if (!globalModule || typeof globalModule.Global !== 'function') return false
    const g = ensure()
    if (!g || !g.topPanelShowingStatusChanged || typeof g.topPanelShowingStatusChanged.on !== 'function') {
      return false
    }
    if (topPanelHandler && typeof g.topPanelShowingStatusChanged.off === 'function') {
      try {
        g.topPanelShowingStatusChanged.off(topPanelHandler)
      } catch (e) {}
    }
    topPanelHandler = (showing) => {
      try {
        cb(!!showing)
      } catch (e) {
        /* 回调异常不得冒泡到宿主 */
      }
    }
    g.topPanelShowingStatusChanged.on(topPanelHandler)
    return true
  } catch (e) {
    topPanelHandler = null
    return false
  }
}

/* 防息屏保活脉冲：通过宿主已验证存在的 global.Global().keepScreenOn() 重置自动息屏计时器。
 * 绝不引入额外外部模块名，确保 Y09 / A7 / A7P / A6P 全机型安全。 */
export function keepScreenPulse() {
  try {
    if (!globalModule || typeof globalModule.Global !== 'function') return false
    const g = ensure()
    if (g && typeof g.keepScreenOn === 'function') {
      g.keepScreenOn()
      return true
    }
  } catch (e) {
    /* 忽略 */
  }
  return false
}

/* 设置系统亮度（0..100）：复用已验证全机型存在的 global.Global().setBrightness(int)。 */
export function setBrightness(percent) {
  try {
    if (!globalModule || typeof globalModule.Global !== 'function') return false
    const g = ensure()
    if (g && typeof g.setBrightness === 'function') {
      const v = Math.max(5, Math.min(100, Math.round(Number(percent) || 50)))
      g.setBrightness(v)
      return true
    }
  } catch (e) {
    /* 忽略 */
  }
  return false
}
