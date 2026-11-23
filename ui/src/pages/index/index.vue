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

import { resolveDisplay } from '../../utils/display.js'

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
      screenH: 0, // 逻辑高（px）
      displaySource: '' // 分辨率来源：native / host-env / viewport / fallback（自适应判读用）
    }
  },

  computed: {
    rootStyle() {
      return { width: this.screenW + 'px', height: this.screenH + 'px' }
    }
  },

  mounted() {
    const info = this._probeDisplay()
    this.screenW = info.w
    this.screenH = info.h
    this.displaySource = info.source || 'unknown'
    // 先锁定 (W, H)，再在下一帧把 ready 置真 —— 顺序反了位图就不是 1:1（C-13）
    this.$nextTick(() => {
      this.ready = true
      // canvas 此时才存在，再下一帧画校准帧（1:1 与自适应判读的可见证据）
      this.$nextTick(() => {
        this._drawCalibration()
      })
    })
  },

  beforeDestroy() {
    // 占位：T1.3 在此注销 $page.$npage 的 'backpressed' 监听并停掉 tick 循环。
  },

  methods: {
    /* 分辨率探测：动态优先、常量兜底（C-06 / C-15），具体分级在 utils/display.js。
       返回 { w, h, bpp, dir, source }，绝不抛异常。 */
    _probeDisplay() {
      return resolveDisplay(bili)
    },

    /* 校准帧：四边完整红框 + 中心十字 + 实测分辨率文字。
       用途（1）真机抓屏能一眼判读 canvas 是否与屏幕 1:1（四边齐全、无拉伸裁切）；
            （2）把分辨率来源（native/host-env/viewport/fallback）打在画面上，
                换机型时无需改代码即可看出自适应是否生效。
       注意：本方法只负责"看得见的证据"，真正的 1:1 判据在 T1.2 像素通道里核对。 */
    _drawCalibration() {
      try {
        const cv = this.$refs.cv
        if (!cv) return
        /* 宿主取上下文的正规写法（posc-docs/docs/app/ui/canvas.md）：
         * 优先全局 createCanvasContext(el)，getContext('2d') 只是后备。
         * 实测坑：只调 getContext('2d') 会拿到空上下文，画面全黑、什么都不画。 */
        /* eslint-disable no-undef */
        let ctx = null
        if (typeof createCanvasContext === 'function') {
          ctx = createCanvasContext(cv)
        }
        if (!ctx && typeof cv.getContext === 'function') {
          ctx = cv.getContext('2d')
        }
        /* eslint-enable no-undef */
        if (!ctx) return

        const W = this.screenW
        const H = this.screenH

        ctx.fillStyle = '#0D0E12'
        ctx.fillRect(0, 0, W, H)

        // 1px 贴边红框：若 canvas 被拉伸/裁切，四边必定不齐，一眼可判 1:1
        ctx.strokeStyle = '#FF3B30'
        ctx.lineWidth = 1
        ctx.strokeRect(0.5, 0.5, W - 1, H - 1)

        // 四角标记（TL 红 / TR 绿 / BL 蓝 / BR 白）：判读裁切、镜像与旋转
        const S = 10
        ctx.fillStyle = '#FF3B30'
        ctx.fillRect(0, 0, S, S)
        ctx.fillStyle = '#00FF00'
        ctx.fillRect(W - S, 0, S, S)
        ctx.fillStyle = '#0000FF'
        ctx.fillRect(0, H - S, S, S)
        ctx.fillStyle = '#FFFFFF'
        ctx.fillRect(W - S, H - S, S, S)

        // 中心十字
        const cx = Math.floor(W / 2)
        const cy = Math.floor(H / 2)
        ctx.strokeStyle = '#FFCC00'
        ctx.beginPath()
        ctx.moveTo(cx, cy - 12)
        ctx.lineTo(cx, cy + 12)
        ctx.moveTo(cx - 12, cy)
        ctx.lineTo(cx + 12, cy)
        ctx.stroke()

        // 文字：分辨率 + 来源 + 应用标识
        const fs = Math.max(10, Math.min(20, Math.round(H * 0.09)))
        ctx.font = fs + 'px sans-serif'
        ctx.textBaseline = 'top'
        ctx.fillStyle = '#00A1D6'
        ctx.fillText(W + 'x' + H + ' src=' + this.displaySource, S + 6, S + 2)
        ctx.fillStyle = '#FB7299'
        ctx.fillText('BILIPEN T0 CALIBRATION', S + 6, S + fs + 4)
        ctx.fillStyle = '#FFFFFF'
        ctx.fillText('appid ' + this._appidText(), S + 6, H - fs - S - 2)
      } catch (e) {
        /* 宿主不支持 2D 上下文时保持静默，不影响启动 */
      }
    },

    /* 取当前 appid 用于画面标识（$appid 是 POSC 全局变量）。 */
    _appidText() {
      try {
        /* eslint-disable no-undef */
        if (typeof $appid !== 'undefined' && $appid) return String($appid)
        /* eslint-enable no-undef */
      } catch (e) {
        /* 忽略 */
      }
      return '8000000000000020'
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
