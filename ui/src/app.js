import bili from 'bili'

/*
 * T0.4 前端薄壳：App 生命周期壳。
 *
 * 追溯：C-45（构建契约）、C-43（生命周期五态状态机：音频/渲染/tick 只由状态机放行）；
 * 生命周期状态机本体在原生 `native/bridge/lifecycle.c`，这里只做"把宿主回调翻译成状态迁移"。
 *
 * 形态说明（实测约束，勿随意改回全局 App({...}) 调用式）：
 * aiot-vue-cli 的 rollup 插件会把 src/app.js 改写成
 *   import App from './app.js?from=originapp.js'
 *   App.meta = {...}; $falcon.__AppClazz = App
 * 然后由宿主 new $falcon.__AppClazz() 实例化。因此本文件**必须** export default
 * 一个类（且继承 $falcon.App，与 vendor 模板一致），否则 App.meta 赋值与实例化都会失败。
 */

/* 退后台/销毁时同步兜底释放防息屏锁（C-43 铁律） */
function releaseKeepScreen() {
  try {
    const br = typeof $falcon !== 'undefined' && $falcon && $falcon.jsapi ? $falcon.jsapi.brightness : null
    if (br && typeof br.stopAlwaysScreenOn === 'function') {
      br.stopAlwaysScreenOn()
    }
  } catch (e) {
    /* 忽略 */
  }
}

/* 原生生命周期迁移：0=hide 1=show 2=destroy（gang.txt §3.5） */
function notifyLifecycle(state) {
  try {
    if (bili && typeof bili.lifecycle === 'function') {
      return bili.lifecycle(state)
    }
  } catch (e) {
    /* 宿主未提供时忽略：不影响页面自身渲染 */
  }
  return null
}

class App extends $falcon.App {
  constructor() {
    super()
  }

  /* 应用启动：全局只触发一次。T1.5 在此接入 global 模块能力探测（输入法 / 亮度 / 音量）。 */
  onLaunch(options) {
    if (typeof super.onLaunch === 'function') super.onLaunch(options)
    try {
      /* 视口锁定（官方机制见 posc-docs/docs/app/css/css-screen.md）：
       * 宿主的 px 会按 (物理宽 / viewport) 等比缩放，canvas 想做到 1:1，
       * 就必须让 viewport 等于横屏逻辑宽，否则画布会被整体拉伸。
       * $falcon.env.deviceWidth/deviceHeight 是**物理**分辨率，可能是竖屏原始值
       * （Y09 实测 fb 172×640），故取 max 作为横屏逻辑宽（= 640）。
       * 换机型（如 Y09 Pro）时这里无需改代码：值由运行期 env 决定（C-06/C-15）。 */
      /* eslint-disable no-undef */
      const env = typeof $falcon !== 'undefined' && $falcon ? $falcon.env : null
      /* eslint-enable no-undef */
      if (env && typeof this.setViewPort === 'function') {
        const logicalW = Math.max(env.deviceWidth || 0, env.deviceHeight || 0)
        if (logicalW > 0) {
          this.setViewPort(logicalW)
          console.log('[bilipen] viewport ' + logicalW + ' (device ' + env.deviceWidth + 'x' + env.deviceHeight + ')')
        }
      }
    } catch (e) {
      /* 宿主未提供 env / setViewPort 时不影响启动，页面会自行兜底 */
    }
    try {
      console.log('[bilipen] app onLaunch')
    } catch (e) {
      /* 宿主无 console 时静默，不影响启动 */
    }
  }

  /* 前台：放行渲染 / 音频 / tick（迁移失败说明尚未 init，由页面 init 负责建状态机） */
  onShow(options) {
    if (typeof super.onShow === 'function') super.onShow(options)
    notifyLifecycle(1)
  }

  /* 后台：立即停渲染与音频（C-32 铁律），同步释放常亮锁 */
  onHide() {
    if (typeof super.onHide === 'function') super.onHide()
    releaseKeepScreen()
    notifyLifecycle(0)
  }

  /* 销毁：原生侧回收帧池，页面侧停 tick */
  onDestroy() {
    if (typeof super.onDestroy === 'function') super.onDestroy()
    releaseKeepScreen()
    notifyLifecycle(2)
  }
}

export default App
