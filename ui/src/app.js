/*
 * T0.4 前端薄壳：App 生命周期壳。
 *
 * 追溯：C-45（构建契约）、gang.txt §2.2；生命周期状态机本体在 T1.3 接入。
 *
 * 形态说明（实测约束，勿随意改回全局 App({...}) 调用式）：
 * aiot-vue-cli 的 rollup 插件会把 src/app.js 改写成
 *   import App from './app.js?from=originapp.js'
 *   App.meta = {...}; $falcon.__AppClazz = App
 * 然后由宿主 new $falcon.__AppClazz() 实例化。因此本文件**必须** export default
 * 一个类（且继承 $falcon.App，与 vendor 模板一致），否则 App.meta 赋值与实例化都会失败。
 */

class App extends $falcon.App {
  constructor() {
    super()
  }

  /* 应用启动：全局只触发一次。T1.5 在此接入 global 模块能力探测（输入法 / 亮度 / 音量）。 */
  onLaunch(options) {
    if (typeof super.onLaunch === 'function') super.onLaunch(options)
    try {
      console.log('[bilipen] app onLaunch')
    } catch (e) {
      /* 宿主无 console 时静默，不影响启动 */
    }
  }

  /* 最小占位：T1.3 在此接入生命周期状态机 resume（恢复帧循环 / 重挂 tick）。 */
  onShow(options) {
    if (typeof super.onShow === 'function') super.onShow(options)
  }

  /* 最小占位：T1.3 在此接入生命周期状态机 pause（暂停帧循环，释放 CPU）。 */
  onHide() {
    if (typeof super.onHide === 'function') super.onHide()
  }

  /* 最小占位：T1.3 在此接入生命周期状态机 destroy（清理桥接句柄与定时器）。 */
  onDestroy() {
    if (typeof super.onDestroy === 'function') super.onDestroy()
  }
}

export default App
