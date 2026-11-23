<template>
  <!-- C-13：canvas 的 width/height 属性创建即锁定，必须先用 v-if="ready" 锁住，
       拿到精确 (screenW, screenH) 之后才实例化，保证底层位图 1:1（gang.txt §3.1） -->
  <div class="root" :style="rootStyle">
    <canvas
      v-if="ready"
      ref="cv"
      :width="screenW"
      :height="screenH"
      :style="rootStyle"
    ></canvas>
  </div>
</template>

<script>
/*
 * T0.4 前端薄壳首页：动态 1:1 canvas 骨架。
 *
 * 追溯：C-06（禁硬编码分辨率）、C-12（宿主仅证实 setTimeout，禁 requestAnimationFrame）、
 *       C-13（canvas 尺寸创建时锁定）、C-21（原生模块名 bili）、C-25；gang.txt §3.1。
 * 接口契约（后续任务按这些名字接线，勿改名）：
 *   data.ready / data.screenW / data.screenH、methods._tick()
 * T0 阶段 bili 原生模块可能不存在（T1.1 才注册），本页必须走兜底分支仍能启动不崩。
 */

/* 原生模块名固定 'bili'（C-21：与 libjsapi_bili_1001.so 一致）。 */
const BILI_MODULE_NAME = 'bili'

/* T0 兜底逻辑分辨率：Y09 实测 framebuffer 172×640 @16bpp，270° 软旋转后为 640×172
 * （gang.txt §3.1 第 3 级"安全兜底"）。 */
const FALLBACK_DISPLAY = { w: 640, h: 172, bpp: 16, dir: 270 }

let bili = null
try {
  /* 注意（实测坑，勿改成字面量）：aiot-vue-cli 的 falcon-vue 插件会把源码里
   * 字面量 require(<字符串字面量>) 静态改写成**顶层 ESM import**
   * （node_modules/aiot-vue-cli/src/rollup-plugins/falcon-vue.js 的 transformRequireToImport；
   * 连注释里写的字面量也会被改，实测会多出一个 "未找到模块 xxx" 的告警）。
   * 顶层 import 在模块加载期求值，try/catch 根本抓不到：bili 缺失时整个包会加载失败，
   * 与"模块不存在也能兜底启动"直接冲突。把模块名放进变量即可避开该改写，
   * 保持真正的运行时 require + 兜底语义。
   * 宿主未提供 require 时 typeof 判定为 false，同样安全落到兜底。 */
  if (typeof require === 'function') {
    bili = require(BILI_MODULE_NAME)
  }
} catch (e) {
  bili = null
}

export default {
  data() {
    return {
      ready: false, // 只有 true 时才创建 <canvas>（C-13）
      screenW: 0, // 逻辑宽（px）
      screenH: 0 // 逻辑高（px）
    }
  },

  computed: {
    rootStyle() {
      return { width: this.screenW + 'px', height: this.screenH + 'px' }
    }
  },

  mounted() {
    // bpp / dir 暂不需要（T1.2 做像素通道校验时再按需取用 this._probeDisplay()）
    const info = this._probeDisplay()
    this.screenW = info.w
    this.screenH = info.h
    // 先锁定 (W, H)，再在下一帧把 ready 置真 —— 顺序反了位图就不是 1:1（C-13）
    this.$nextTick(() => {
      this.ready = true
    })
  },

  beforeDestroy() {
    // 占位：T1.3 在此注销 $page.$npage 的 'backpressed' 监听并停掉 tick 循环。
  },

  methods: {
    /* 分辨率探测：优先 bili.probeDisplay() 返回的 JSON，异常 / 字段缺失一律兜底。
       返回 { w, h, bpp, dir }，绝不抛异常。 */
    _probeDisplay() {
      let info = null
      try {
        if (bili && typeof bili.probeDisplay === 'function') {
          info = JSON.parse(bili.probeDisplay())
        }
      } catch (e) {
        info = null // 模块缺失 / 返回非 JSON / 原生抛错：全部落到兜底
      }
      if (!info || !(info.w > 0) || !(info.h > 0)) {
        return FALLBACK_DISPLAY
      }
      return {
        w: info.w,
        h: info.h,
        bpp: info.bpp || FALLBACK_DISPLAY.bpp,
        dir: typeof info.dir === 'number' ? info.dir : FALLBACK_DISPLAY.dir
      }
    },

    /* 帧上屏驱动骨架。C-12：宿主只证实存在 setTimeout，首行先重挂下一次，
       且全链路 try/catch，保证单帧异常不断链。
       T1.3 负责把下面的帧体接上（getImageData → bili.pull(ab) → putImageData，按 seq 去重）。 */
    _tick() {
      if (!this.ready) return
      if (!bili || typeof bili.pull !== 'function') return // T0：桥接未就绪，空跑不报错
      try {
        setTimeout(() => {
          this._tick()
        }, 16)
      } catch (e) {
        /* 重挂失败也不抛 */
      }
      try {
        // 帧体占位：T1.3 在此读取 canvas ImageData 并交给原生 pull。
      } catch (e) {
        /* 单帧异常继续重挂，不断链 */
      }
    }
  }
}
</script>

<style>
.root {
  background-color: #0d0e12;
  overflow: hidden;
}
</style>
