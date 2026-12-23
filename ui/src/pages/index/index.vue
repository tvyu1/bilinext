<template>
  <!-- C-13：canvas 的 width/height 属性创建即锁定，必须先用 v-if="ready" 锁住，
       拿到精确 (screenW, screenH) 之后才实例化，保证底层位图 1:1（gang.txt §3.1） -->
  <div class="root" :style="rootStyle">
    <!-- A 路径（首选）：裸模板事件，**不加** .stop.prevent（gang.txt §3.2：该修饰符链会报
         TypeError: not a function）。若真机无事件，自动由原生 evdev B 路径兜底。 -->
    <canvas
      v-if="ready"
      ref="cv"
      :width="screenW"
      :height="screenH"
      :style="rootStyle"
      @touchstart="onTouch($event, 0)"
      @touchmove="onTouch($event, 1)"
      @touchend="onTouch($event, 2)"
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

/*
 * 原生模块名固定 'bili'（C-21：与 libs/libjsapi_bili_1001.so 及 manifest 模块名一致）。
 *
 * 实测结论（D-32，真机取证）：宿主对 **ESM `import`** 才会走 registerCModuleLoader 的
 * module_load 回调；用 CommonJS 的 require(BILI_MODULE_NAME) 时原生侧永远收不到请求
 * （/userdisk/bilipen/debug.log 里只有 custom_init_jsapis，没有 module_load）。
 * 因此按 gang.txt §6.3 的规定写法改为静态 import；T0 阶段"模块不存在也要能启动"的兜底
 * 需求已由 T0.4 的临时实现完成使命，进入 T1 后原生模块随包固定存在。
 */

/* M0 诊断：把 JS 侧关键状态写进原生日志（/userdisk/bilipen/debug.log）。
 * 宿主 console 不落盘，T1.3 起靠它定位帧通道问题；M4 前随 debugLog 一起移除。 */
function jlog(msg) {
  try {
    if (bili && typeof bili.debugLog === 'function') bili.debugLog(String(msg))
  } catch (e) {
    /* 诊断本身不得影响主链路 */
  }
}

import bili from 'bili'

import probe from '../../utils/display.js'
import * as kb from '../../utils/keyboard.js'

export default {
  data() {
    return {
      ready: false, // 只有 true 时才创建 <canvas>（C-13）
      screenW: 0, // 逻辑宽（px）
      screenH: 0, // 逻辑高（px）
      displaySource: '', // 分辨率来源：native / host-env / viewport / fallback（自适应判读用）
      /* T1.3 帧通道（不进 data 响应式也能工作，这里放 data 便于调试查看） */
      lastSeq: -1, // 最近一次成功上屏的帧号（原生去重后的返回值）
      topGuard: false, // 顶部手势避让：起始点在顶部禁区内的滑动放行给系统（C-37）
      inputEcho: '', // T1.5 输入法探针回显（M2 由搜索页接管）
      ticking: false // 帧循环开关（生命周期状态机放行时才是 true）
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
    this.displaySource = info.sourceName || 'unknown'
    /* 诊断（PLAN T1.2 验证项）：把探测结果写进 storage，之后可拉 preferences.json 核对 */
    try {
      if (typeof $falcon !== 'undefined' && $falcon.jsapi && $falcon.jsapi.storage) {
        $falcon.jsapi.storage
          .setStorage({ key: 'display_probe', value: JSON.stringify(info) })
          .catch(() => {})
      }
    } catch (e) {
      /* storage 不可用时忽略 */
    }
    // 先锁定 (W, H)，再在下一帧把 ready 置真 —— 顺序反了位图就不是 1:1（C-13）
    this.$nextTick(() => {
      this.ready = true
      // canvas 此时才存在，再下一帧接入像素通道（原生帧优先，失败回落 JS 校准帧）
      this.$nextTick(() => {
        this._startPixelChannel()
        this._bindBackAndTouch()
        this._startActionPoll()
        this._selfTestIme()
        this._selfTestAudio()
        this._selfTestPlay()
        this._selfTestFrameBench()
      })
    })
  },

  beforeDestroy() {
    /* 停帧循环并通知原生销毁（C-43：销毁态必须全量回收帧池）。
     * T1.4 起在此注销 $page.$npage 的 'backpressed' 监听。 */
    this.ticking = false
    if (this._actTimer) clearInterval(this._actTimer)
    this._setKeepScreen(false)
    try {
      if (this._onBack && this.$page && this.$page.$npage) {
        this.$page.$npage.off('backpressed', this._onBack)
      }
    } catch (e) {
      /* 宿主未提供 backpressed 时忽略 */
    }
    try {
      if (bili && typeof bili.touchStop === 'function') bili.touchStop()
    } catch (e) {
      /* 忽略 */
    }
    try {
      kb.destroy() // 注销 textEditFinished 监听并关闭可能残留的输入会话
    } catch (e) {
      /* 忽略 */
    }
    try {
      if (bili && typeof bili.lifecycle === 'function') bili.lifecycle(2)
    } catch (e) {
      /* 宿主未提供时忽略 */
    }
  },

  methods: {
    /* 返回键接管 + evdev 兜底启动（T1.4）。
     * setSupportBack(false)：关闭系统左滑退出，由 handleBack 决定是否消费；
     * 原生 evdev 线程在 A 路径活跃时会自动让位（原生按 2s 窗口判定），
     * 所以这里无条件启动它，作为"裸事件不可用"时的自动兜底。 */
    _bindBackAndTouch() {
      try {
        if (this.$page && this.$page.$npage && typeof this.$page.$npage.setSupportBack === 'function') {
          this.$page.$npage.setSupportBack(false)
        }
        this._onBack = () => {
          /* 输入法会话或系统下拉菜单展开时，返回键交由系统消化，避免误退出应用 */
          try {
            if (kb.isPending() || this._topPanelShowing || kb.isTopPanelShowing()) {
              jlog('back: 输入法或系统下拉菜单进行中，吞掉返回键')
              return
            }
          } catch (e) {
            /* 忽略 */
          }
          let handled = 0
          try {
            handled = bili && typeof bili.handleBack === 'function' ? bili.handleBack() : 0
          } catch (e) {
            handled = 0
          }
          if (!handled && this.$page && typeof this.$page.finish === 'function') this.$page.finish()
        }
        if (this.$page && this.$page.$npage && typeof this.$page.$npage.on === 'function') {
          this.$page.$npage.on('backpressed', this._onBack)
        }
      } catch (e) {
        jlog('bindBack 失败: ' + e)
      }

      try {
        this._topPanelShowing = kb.isTopPanelShowing()
        this._touchBlocked = false
        const subOk = kb.subscribeTopPanel((showing) => {
          this._topPanelShowing = !!showing
          this._syncTouchGate(false)
        })
        this._syncTouchGate(true)
        jlog('topPanel sub=' + subOk + ' init=' + this._topPanelShowing)
      } catch (e) {
        jlog('topPanel sub err: ' + e)
      }

      try {
        if (bili && typeof bili.touchStart === 'function') {
          const rc = bili.touchStart()
          jlog('evdev 兜底启动 rc=' + rc)
          /* 线程是异步打开设备的：等它读到量程后再取一次统计（T1.4 验证项 B） */
          setTimeout(() => {
            try {
              if (bili && typeof bili.touchStats === 'function') jlog('evdev stats ' + bili.touchStats())
            } catch (e) {
              /* 诊断失败不影响主链路 */
            }
            const isCalib = !!(bili && typeof bili.isCalibMode === 'function' && bili.isCalibMode() === 1)
            /*  threads/lifecycle 门禁仅在 calib_mode 下跑，正常模式直接进触摸循环 */
            if (isCalib) {
              try {
                if (bili && typeof bili.touchStats === 'function' && typeof bili.lifecycle === 'function') {
                  const before = bili.touchStats()
                  const rcHide = bili.lifecycle(0)
                  const during = bili.touchStats()
                  const rcShow = bili.lifecycle(1)
                  const after = bili.touchStats()
                  jlog('touch gate: before=' + before + ' hide=' + rcHide + ' during=' + during +
                       ' show=' + rcShow + ' after=' + after)
                }
              } catch (e) {
                jlog('touch gate err: ' + e)
              }
            }
          }, 800)
        }
      } catch (e) {
        jlog('touchStart 异常: ' + e)
      }
    },

    /* A 路径：裸触摸事件（逻辑坐标）。
     * C-37 顶部手势避让：仅放行「从顶部禁区起手并向下拖动」的系统下拉手势；
     * 落在顶部禁区内的短按（如 560×170 屏顶行"全屏/返回"按钮）在抬手时补发完整点击，避免按钮上半截失灵。 */
    onTouch(e, phase) {
      try {
        const t = (e && e.touches && e.touches[0]) || (e && e.changedTouches && e.changedTouches[0])
        if (!t) return

        const x = t.clientX != null ? t.clientX : t.x
        const y = t.clientY != null ? t.clientY : t.y
        if (x == null || y == null) return

        const rx = Math.round(x)
        const ry = Math.round(y)
        const guardH = Math.max(18, this.screenH * 0.1)

        if (phase === 0) {
          this.topGuard = false
          if (y < guardH) {
            this._topPending = { x: rx, y: ry }
            return
          }
          this._topPending = null
        } else if (phase === 1) {
          if (this.topGuard) return
          if (this._topPending) {
            const dx = rx - this._topPending.x
            const dy = ry - this._topPending.y
            if (dy >= 10 && dy > Math.abs(dx)) {
              /* 明确为顶部下拉手势：放行给系统通知栏 */
              this.topGuard = true
              this._topPending = null
              return
            }
            if (Math.abs(dx) >= 12 || Math.abs(dy) >= 12) {
              /* 非下拉方向的拖动：补发按下点后转交应用内处理 */
              const p0 = this._topPending
              this._topPending = null
              this._lastTouchMs = Date.now()
              this._idleTicks = 0
              if (bili && typeof bili.feedTouch === 'function') {
                bili.feedTouch(p0.x, p0.y, 0)
                bili.feedTouch(rx, ry, 1)
              }
              return
            }
            return
          }
        } else {
          const wasGuard = this.topGuard
          const pend = this._topPending
          this.topGuard = false
          this._topPending = null
          if (wasGuard) return
          if (pend) {
            /* 顶部区域短按：按序补发按下与抬起，保证"全屏/返回"等顶栏按钮可点 */
            this._lastTouchMs = Date.now()
            this._idleTicks = 0
            if (bili && typeof bili.feedTouch === 'function') {
              bili.feedTouch(pend.x, pend.y, 0)
              bili.feedTouch(rx, ry, 2)
            }
            return
          }
        }

        this._lastTouchMs = Date.now()
        this._idleTicks = 0
        if (bili && typeof bili.feedTouch === 'function') {
          bili.feedTouch(rx, ry, phase)
        }
      } catch (err) {
        /* 单次触摸异常不影响帧循环 */
      }
    },

    /* 分辨率探测：动态优先、常量兜底（C-06 / C-15），具体分级在 utils/display.js。
       返回 { w, h, bpp, dir, source }，绝不抛异常。 */
    _probeDisplay() {
      return probe(bili)
    },

    /* 像素通道启动（T1.3）：
     *   1) 原生可用 -> bili.init 建帧池（原生侧已画好校准图案）+ 建 ImageData + 起 _tick
     *   2) 原生不可用 -> 回落 JS 侧校准图案（T1.2 行为），保证画面永远有内容可判读
     * 依赖：canvas 的 width/height 已按 ready 锁定（C-13）。
     */
    _startPixelChannel() {
      const cv = this.$refs.cv
      if (!cv) return

      /* 宿主取上下文的正规写法（posc-docs/docs/app/ui/canvas.md）：
         优先全局 createCanvasContext(el)，getContext('2d') 只是后备。 */
      try {
        if (typeof createCanvasContext === 'function') {
          this.ctx = createCanvasContext(cv)
        }
        if (!this.ctx && typeof cv.getContext === 'function') {
          this.ctx = cv.getContext('2d')
        }
      } catch (e) {
        this.ctx = null
      }

      const canPull = !!(bili && typeof bili.init === 'function' && typeof bili.pull === 'function') && !!this.ctx

      jlog(
        'startPixelChannel: ctx=' + !!this.ctx +
          ' createImageData=' + !!(this.ctx && typeof this.ctx.createImageData === 'function') +
          ' init=' + !!(bili && typeof bili.init === 'function') +
          ' pull=' + !!(bili && typeof bili.pull === 'function') +
          ' canPull=' + canPull
      )

      if (canPull) {
        try {
          // 原生 init 只认 {w,h}；w/h 来自 probe()（T1.1/T1.2）
          const rc = bili.init(JSON.stringify({ w: this.screenW, h: this.screenH }))
          if (rc === 0) {
            /* 注意（T1.3 实测）：宿主可能实现了 createImageData 但返回空对象，
             * 因此这里标记"需要时再取"，并在 _tick 里用 createImageData/getImageData 双路径兜底。 */
            this.lastSeq = -1
            this.ticking = true
            jlog('init rc=0，帧通道启动 ' + this.screenW + 'x' + this.screenH)
            /* 关键：自检与 _tick 必须共用同一块缓冲。
             * 若各自 use 独立缓冲，自检那次 pull 会消耗掉"唯一一次帧拷贝"（seq 已更新），
             * 随后 _tick 因 seq 未变而跳过拷贝，缓冲里是空的 -> 画面全黑。 */
            const need = this.screenW * this.screenH * 4
            if (!this.ab || this.ab.byteLength !== need) this.ab = new ArrayBuffer(need)
            const isCalib = !!(bili && typeof bili.isCalibMode === 'function' && bili.isCalibMode() === 1)
            if (typeof bili.m3TestRun === 'function' && bili.m3TestRun() === 1) {
              this._m2TestActive = true
              jlog('[M3] m3TestRun -> 1')
            } else if (typeof bili.m2TestRun === 'function' && bili.m2TestRun() === 1) {
              this._m2TestActive = true
              jlog('[M2] m2TestRun -> 1')
            } else if (isCalib) {
              this._selfTestGating()
              this._selfTestTouchMark()
            } else {
              this._m2TestActive = true
            }
            this._tick()
            return
          }
          jlog('init rc=' + rc + '，回落 JS 校准帧')
        } catch (e) {
          jlog('init 异常: ' + e)
        }
      }

      /* 兜底：JS 侧校准图案（T1.2 行为；此时 seq 通道不可用） */
      jlog('走 JS 兜底校准帧')
      this._drawCalibration()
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

        /* 背景 */
        ctx.fillStyle = '#0D0E12'
        ctx.fillRect(0, 0, W, H)

        /* 两条绿色对角线（先画，最后被边框压住端点）——
           非等比拉伸时会变成折线/梯形，一眼可判 */
        ctx.strokeStyle = '#00FF00'
        ctx.lineWidth = 1
        ctx.beginPath()
        ctx.moveTo(0, 0)
        ctx.lineTo(W - 1, H - 1)
        ctx.moveTo(W - 1, 0)
        ctx.lineTo(0, H - 1)
        ctx.stroke()

        /* 中心白十字 */
        const cx = Math.floor(W / 2)
        const cy = Math.floor(H / 2)
        ctx.strokeStyle = '#FFFFFF'
        ctx.beginPath()
        ctx.moveTo(0, cy)
        ctx.lineTo(W - 1, cy)
        ctx.moveTo(cx, 0)
        ctx.lineTo(cx, H - 1)
        ctx.stroke()

        /* 文字（内缩 4px）。必须在边框之前画：字母降部（如 appid 里的 p）
           否则会压到最后一行的红边，破坏"末行整条为红"的判据 */
        const fs = Math.max(10, Math.min(20, Math.round(H * 0.09)))
        ctx.font = fs + 'px sans-serif'
        ctx.textBaseline = 'top'
        ctx.fillStyle = '#00A1D6'
        ctx.fillText(W + 'x' + H + ' src=' + this.displaySource + ' bili=' + (bili ? 'ok' : 'null'), 4, 4)
        ctx.fillStyle = '#FB7299'
        ctx.fillText('BILIPEN T0 CALIBRATION', 4, 4 + fs + 2)
        ctx.fillStyle = '#FFFFFF'
        ctx.fillText('appid ' + this._appidText(), 4, H - fs - 10)

        /* 四边贴边 1px 红框（最后画）——PLAN T1.2 的逐像素判据：
           首行/末行/首列/末列必须整条为红；任何拉伸或裁切都会破坏其中一条 */
        ctx.fillStyle = '#FF0000'
        ctx.fillRect(0, 0, W, 1)
        ctx.fillRect(0, H - 1, W, 1)
        ctx.fillRect(0, 0, 1, H)
        ctx.fillRect(W - 1, 0, 1, H)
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

    /* M0 门控自检（T1.3 完成判据 4）：验证 C-43 的"状态机放行"真的生效——
     * hide 状态下 pull 必须返回 -3，回到 show 后必须恢复正常取值。
     * 只改原生侧状态机，不动宿主 UI；结果写原生日志，每次启动都能留证。
     * M4 前随 calib_frame / debugLog 一起移除。 */
    _selfTestGating() {
      try {
        if (!bili || typeof bili.lifecycle !== 'function' || typeof bili.pull !== 'function') return
        const need = this.screenW * this.screenH * 4
        if (!this.ab || this.ab.byteLength !== need) this.ab = new ArrayBuffer(need)
        const r0 = bili.lifecycle(0) // hide
        const p0 = bili.pull(this.ab) // 期望 -3（状态不允许渲染）
        const r1 = bili.lifecycle(1) // show
        const p1 = bili.pull(this.ab) // 期望 >0（正常取帧，数据留在 this.ab 供首帧上屏）
        jlog('gate selftest: lifecycle(0)=' + r0 + ' pull=' + p0 + ' lifecycle(1)=' + r1 + ' pull=' + p1)
      } catch (e) {
        jlog('gate selftest err: ' + e)
      }
    },

    /* T1.6：系统音量模块探测（仅查 $falcon.jsapi，不引入静态外部 volume 模块以免旧固件缺模块报错）。 */
    _probeVolumeModule() {
      try {
        if (typeof $falcon !== 'undefined' && $falcon.jsapi && $falcon.jsapi.volume) {
          return $falcon.jsapi.volume
        }
      } catch (e) {
        /* 忽略 */
      }
      return null
    },

    /* 读取一次系统音量（0..100），成功返回数字，失败返回 null。 */
    _readSystemVolume(mod) {
      try {
        if (!mod) return null
        const instances = []
        if (typeof mod === 'function') {
          try {
            instances.push(new mod())
          } catch (e) {}
        }
        if (mod.Volume && typeof mod.Volume === 'function') {
          try {
            instances.push(new mod.Volume())
          } catch (e) {}
        }
        instances.push(mod)
        for (let i = 0; i < instances.length; i++) {
          const inst = instances[i]
          if (inst && typeof inst.getVolume === 'function') {
            const r = inst.getVolume()
            let v = r
            if (r && typeof r === 'object') v = r.volume != null ? r.volume : r.value
            if (typeof v === 'number' && v >= 0 && v <= 100) return v
          }
        }
      } catch (e) {
        jlog('readSystemVolume err: ' + e)
      }
      return null
    },

    /* M1 T2.1~T2.6 诊断：存在 /userdisk/bilipen/play_test.json 时触发 M1 全链路真机实测 */
    _selfTestPlay() {
      setTimeout(() => {
        try {
          if (!bili || typeof bili.playTestAuto !== 'function') return
          const started = bili.playTestAuto()
          jlog('[T2.1] playTestAuto -> ' + started)
          if (started !== 1) return
          this._playTestActive = true

          setTimeout(() => {
            try {
              if (typeof bili.playStats === 'function') jlog('[M1] stats@5s ' + bili.playStats())
              if (typeof bili.playVdecStats === 'function') jlog('[T2.3] vdec_dm0 ' + bili.playVdecStats())
              if (typeof bili.playDmToggle === 'function') bili.playDmToggle(1)
            } catch (e) {}
          }, 5000)

          setTimeout(() => {
            try {
              if (typeof bili.playVdecStats === 'function') jlog('[T2.6] vdec_dm1 ' + bili.playVdecStats())
              if (typeof bili.playDmToggle === 'function') bili.playDmToggle(0)
              if (typeof bili.playSetSpeed === 'function') jlog('[T2.2] speed(2.0) -> ' + bili.playSetSpeed(2.0))
            } catch (e) {}
          }, 9000)

          setTimeout(() => {
            try {
              if (typeof bili.playStats === 'function') jlog('[M1] stats@11s ' + bili.playStats())
              if (typeof bili.playSetSpeed === 'function') jlog('[T2.2] speed(0.5) -> ' + bili.playSetSpeed(0.5))
            } catch (e) {}
          }, 11000)

          setTimeout(() => {
            try {
              if (typeof bili.playStats === 'function') jlog('[M1] stats@13s ' + bili.playStats())
              if (typeof bili.playSetSpeed === 'function') jlog('[T2.2] speed(1.0) -> ' + bili.playSetSpeed(1.0))
              if (typeof bili.playSeek === 'function') jlog('[T2.1] playSeek(30000) -> ' + bili.playSeek(30000))
            } catch (e) {}
          }, 13000)

          setTimeout(() => {
            try {
              if (typeof bili.playVpBench === 'function') jlog('[T2.5] vpBench(200) -> ' + bili.playVpBench(200))
              if (typeof bili.playStop === 'function') jlog('[T2.1] playStop -> ' + bili.playStop())
              if (typeof bili.playTestHevc === 'function') jlog('[T2.3] testHevc -> ' + bili.playTestHevc())
              if (typeof bili.playStats === 'function') jlog('[M1] stats@stop ' + bili.playStats())
              this._playTestActive = false
            } catch (e) {
              jlog('[M1] stop err: ' + e)
            }
          }, 15500)
        } catch (e) {
          jlog('[T2.1] selfTestPlay err: ' + e)
        }
      }, 1500)
    },

    _syncTouchGate(force) {
      try {
        const blocked = !!(this._topPanelShowing || kb.isPending())
        if (!force && blocked === this._touchBlocked) return
        this._touchBlocked = blocked
        if (bili && typeof bili.notifySys === 'function') {
          bili.notifySys(JSON.stringify({ type: 'touch_gate', blocked: blocked ? 1 : 0 }))
        }
      } catch (e) {
        /* 忽略 */
      }
    },

    _startActionPoll() {
      this._actTimer = setInterval(() => {
        try {
          const tp = kb.isTopPanelShowing()
          if (tp !== this._topPanelShowing) {
            this._topPanelShowing = tp
          }
          this._syncTouchGate(false)
          if (!bili || typeof bili.pollAction !== 'function') return
          const raw = bili.pollAction()
          if (!raw) return
          jlog('[T3.9] pollAction -> ' + raw)
          const act = JSON.parse(raw)
          if (act && act.kind === 0 && act.payload) {
            const av = kb.available()
            if (av && av.ok) {
              const uuid = act.payload.uuid || 'kb_search'
              kb.open(
                {
                  text: act.payload.text || '',
                  hint: act.payload.hint || '请输入关键词',
                  inputType: act.payload.inputType || 'ZhCNPreferred',
                  enterButtonText: act.payload.enterButtonText || '搜索',
                  multiLines: !!act.payload.multiLines,
                  maxlength: typeof act.payload.maxlength === 'number' ? act.payload.maxlength : -1
                },
                (text, ok) => {
                  try {
                    if (bili && typeof bili.notifySys === 'function') {
                      bili.notifySys(JSON.stringify({ type: 'ime', uuid: uuid, text: text || '', confirmed: !!ok }))
                    }
                  } catch (e) {}
                  kb.close()
                  this._syncTouchGate(false)
                }
              )
              this._syncTouchGate(false)
            }
          } else if (act && act.kind === 1 && act.payload) {
            /* 原生 ao_set_volume_percent() 已直通 YVolumeModule::setVolume() + 软件增益；
             * 此处仅在宿主额外提供 $falcon.jsapi.volume 时补做同步。 */
            try {
              const vol = typeof $falcon !== 'undefined' && $falcon.jsapi ? $falcon.jsapi.volume : null
              if (vol && typeof vol.setVolume === 'function') {
                vol.setVolume(Math.max(0, Math.min(100, Math.round(Number(act.payload.value) || 0))))
              }
            } catch (e) {}
          } else if (act && act.kind === 2 && act.payload) {
            try {
              const pct = Math.max(5, Math.min(100, Math.round(Number(act.payload.value) || 50)))
              if (!kb.setBrightness(pct)) {
                const br = typeof $falcon !== 'undefined' && $falcon.jsapi ? $falcon.jsapi.brightness : null
                if (br && typeof br.setValue === 'function') {
                  br.setValue(Math.max(10, Math.min(255, Math.round((pct * 255) / 100))))
                }
              }
            } catch (e) {}
          } else if (act && act.kind === 3 && act.payload) {
            this._setKeepScreen(!!act.payload.on)
          }
        } catch (e) {}
      }, 200)
    },

    /* 防息屏常亮保活：
     * 1) 优先使用 $falcon.jsapi.brightness 的原生常亮锁（startAlwaysScreenOn / keepScreenOn）；
     * 2) 仅当原生常亮接口不可用或抛异常时，才降级启用 global.Global().keepScreenOn() 22s 周期脉冲
     *    （设备息屏超时为 30s），避免已有原生常亮锁时每 10s 在 JS 主线程同步写 fake-keys 造成单核音频毛刺。 */
    _setKeepScreen(on) {
      const want = !!on
      if (this._keepScreenOn === want) return
      this._keepScreenOn = want
      if (this._keepScreenTimer) {
        clearInterval(this._keepScreenTimer)
        this._keepScreenTimer = null
      }
      let mode = 'none'
      try {
        const br = typeof $falcon !== 'undefined' && $falcon && $falcon.jsapi ? $falcon.jsapi.brightness : null
        if (br) {
          try {
            if (want && typeof br.startAlwaysScreenOn === 'function') {
              br.startAlwaysScreenOn()
              mode = 'falcon.startAlways'
            } else if (!want && typeof br.stopAlwaysScreenOn === 'function') {
              br.stopAlwaysScreenOn()
              mode = 'falcon.stopAlways'
            } else if (typeof br.keepScreenOn === 'function') {
              br.keepScreenOn(want)
              mode = 'falcon.keepScreenOn'
            }
          } catch (e) {
            /* 回落 global 脉冲 */
          }
        }
        if (want && mode === 'none') {
          const pulsed = kb.keepScreenPulse()
          if (pulsed) {
            mode = 'global.pulse'
            this._keepScreenTimer = setInterval(() => {
              if (this._keepScreenOn) kb.keepScreenPulse()
            }, 22000)
          }
        }
      } catch (e) {
        /* 常亮接口不可用时不阻断主链路 */
      }
      jlog('[T3.9] js keepScreen(' + want + ') mode=' + mode)
    },

    /* T1.7：帧率基线采样（M0 专用）。
     * 调 bili.benchFrames(N) 连续渲染 N 帧，原生逐帧打 FRAME_MS，
     * 之后用 tools/frame_stat.c 算 p50/p95/p99（要求样本 >= 300）。 */
    _selfTestFrameBench() {
      setTimeout(() => {
        try {
          if (this._playTestActive || this._m2TestActive) return
          if (!bili || typeof bili.benchFrames !== 'function') return
          const n = bili.benchFrames(400)
          jlog('benchFrames = ' + n)
        } catch (e) {
          jlog('benchFrames err: ' + e)
        }
      }, 10000)
    },

    /* T1.6：音频后端探测 + 自检音（M0 专用）。
     * 启动时先探一次后端（ALSA 直出 / 宿主 writePcm 仅探测 / 无），
     * 再播 800 ms 1 kHz 方波——便于真机确认「能不能出声、音量条是否生效」
     * （音量条与耳机路由需人工听测，属 T1.6 的人工判据）。M4 前移除。 */
    _selfTestAudio() {
      setTimeout(() => {
        try {
          if (!bili || typeof bili.audioProbe !== 'function') {
            jlog('audio: 原生未提供 audioProbe')
            return
          }
          /* 默认不自动播音（避免每次启动都响）：只有设备上存在 /userdisk/bilipen/tone_on 才播 */
          const auto = typeof bili.audioToneAuto === 'function' ? bili.audioToneAuto() : 0
          if (!auto) {
            jlog('audio: 自动自检音未开启（tone_on 不存在），仅探测后端')
            if (typeof bili.audioProbe === 'function') bili.audioProbe()
            return
          }
          if (typeof bili.audioProbeDevices === 'function') bili.audioProbeDevices()
          const b = bili.audioProbe()
          jlog('audio backend = ' + b + '（1=ALSA 2=HOST仅探测 0=无）')
          if ((b === 1 || b === 2) && typeof bili.audioToneAsync === 'function') {
            /* 音量归因诊断：先 dump 一次，再异步播 8 秒，播放期间每 2 秒 dump 一次，
             * 用户在这段时间里调下拉音量条，日志里哪个控件的值变了就是"系统音量"的真实落点。 */
            try {
              if (typeof bili.audioVolumeDump === 'function') bili.audioVolumeDump('pre')
            } catch (e) {}
            const volMod = this._probeVolumeModule()
            const pushVol = () => {
              const v = this._readSystemVolume(volMod)
              if (v != null && typeof bili.setVolumeGain === 'function') {
                bili.setVolumeGain(v)
                jlog('system volume = ' + v + '% -> 下推原生增益')
              }
            }
            pushVol()
            const volTimer = setInterval(pushVol, 2000)
            setTimeout(() => clearInterval(volTimer), 16000)
            const rc = bili.audioToneAsync(12000)
            jlog('audio toneAsync rc=' + rc)
            const marks = ['t2','t4','t6','t8','t10','t12']
            marks.forEach((tag, i) => {
              setTimeout(() => {
                try {
                  if (typeof bili.audioVolumeDump === 'function') bili.audioVolumeDump(tag)
                } catch (e) {}
              }, (i + 1) * 2000)
            })
          }
        } catch (e) {
          jlog('audio selftest err: ' + e)
        }
      }, 6000)
    },

    /* T1.5：系统输入法探针（M0 专用，M2 由 T3.5 搜索页接管）。
     * 启动 3 秒后自动拉起一次输入会话，方便真机验证三条路径（确认 / 取消 / 亮灭屏）。
     * 结果同时写原生日志与 storage（storage 侧可用 pull_logs 拉 preferences.json 复核）。
     * 铁律：回调里只处理结果，close() 放在业务末尾（C-29，回调栈内销毁会闪退）。 */
    _selfTestIme() {
      setTimeout(() => {
        try {
          /* 默认不自动弹键盘（日常启动不该被打扰）：仅当设备存在 /userdisk/bilipen/ime_on 才做探针 */
          const auto = bili && typeof bili.imeAuto === 'function' ? bili.imeAuto() : 0
          if (!auto) {
            jlog('ime: 自动探针未开启（ime_on 不存在）')
            return
          }
          const av = kb.available()
          jlog('ime available: ' + JSON.stringify(av))
          if (!av.ok) return

          kb.open(
            { text: this.inputEcho || '', hint: 'M0 探针：随便打点字', inputType: 'ZhCNPreferred', enterButtonText: '确认' },
            (text, ok) => {
              /* 注意：此处在宿主回调栈内，只处理数据，不销毁会话 */
              try {
                if (bili && typeof bili.debugLog === 'function') {
                  bili.debugLog('ime result ok=' + ok + ' text=' + JSON.stringify(text))
                }
              } catch (e) {
                /* 忽略 */
              }
              try {
                if (typeof $falcon !== 'undefined' && $falcon.jsapi && $falcon.jsapi.storage) {
                  $falcon.jsapi.storage
                    .setStorage({ key: 'ime_result', value: JSON.stringify({ text: text, ok: ok }) })
                    .catch(() => {})
                }
              } catch (e) {
                /* 忽略 */
              }
              this.inputEcho = ok ? text || '' : this.inputEcho
              kb.close() // 业务方法末尾关闭会话
            }
          )
        } catch (e) {
          jlog('ime probe err: ' + e)
        }
      }, 3000)
    },

    /* M0 注入式自检（T1.4 判据 2）：主动调一次 feedTouch 打在画面正中心，
     * 之后抓屏找十字中心，与 (screenW/2, screenH/2) 比对即可得到"落点误差"，
     * 不依赖真人点击，且每次启动都可复现。M4 前移除。 */
    _selfTestTouchMark() {
      try {
        if (!bili || typeof bili.feedTouch !== 'function') return
        const x = Math.floor(this.screenW / 2)
        const y = Math.floor(this.screenH / 2)
        const rc = bili.feedTouch(x, y, 2) // phase=2 -> 绿色十字
        jlog('touch mark selftest: feedTouch(' + x + ',' + y + ',2) rc=' + rc)
      } catch (e) {
        jlog('touch mark selftest err: ' + e)
      }
    },

    /* 取一个可写的 ImageData 容器。
     * 实测：宿主的 ctx.createImageData 可能返回空，故退到 ctx.getImageData(0,0,W,H)
     * （读回一帧黑图作为容器，随后整块覆盖）。两条路都不可用则返回 null。 */
    _newImageData() {
      const W = this.screenW
      const H = this.screenH
      try {
        if (this.ctx && typeof this.ctx.createImageData === 'function') {
          const d = this.ctx.createImageData(W, H)
          if (d && d.data && typeof d.data.set === 'function') return d
        }
      } catch (e) {
        /* 走 getImageData 兜底 */
      }
      try {
        if (this.ctx && typeof this.ctx.getImageData === 'function') {
          const d = this.ctx.getImageData(0, 0, W, H)
          if (d && d.data && typeof d.data.set === 'function') return d
        }
      } catch (e) {
        /* 两条路都不行 */
      }
      return null
    },

    /* 帧上屏驱动（T1.3）。C-12：finally 中保底重挂下一次 setTimeout，全链路 try/catch，
       单帧异常不断链；活跃/视频/触控态 16ms 高刷，静止连续 15 帧后降频至 33ms 省电省 CPU。 */
    _tick() {
      if (!this.ticking) return

      this._tickCount = (this._tickCount || 0) + 1
      let active = false
      try {
        if (!bili || typeof bili.pull !== 'function') {
          if (this._tickCount <= 3) jlog('tick: pull 不存在')
          return
        }
        /* 显式准备 ArrayBuffer（W*H*4，C-14）：不依赖宿主 ImageData 的底层实现 */
        const need = this.screenW * this.screenH * 4
        if (!this.ab || this.ab.byteLength !== need) {
          this.ab = new ArrayBuffer(need)
          this.abView = new Uint8ClampedArray(this.ab)
        }
        if (!this.abView) this.abView = new Uint8ClampedArray(this.ab)

        const t0 = Date.now()
        const seq = bili.pull(this.ab)
        const t1 = Date.now()
        if (seq < 0) {
          if (this._tickCount <= 3) jlog('tick: pull 返回 ' + seq + ' (len=' + need + ')')
          return // -1 无参数 / -2 长度不足 / -3 未 init 或已 hide
        }
        if (seq === this.lastSeq) return // 帧未变：跳过 putImageData（省 CPU）
        this.lastSeq = seq
        active = true

        if (!this.ctx || typeof this.ctx.putImageData !== 'function') {
          if (this._tickCount <= 3) jlog('tick: putImageData 不可用')
          return
        }
        if (!this.imgData) this.imgData = this._newImageData()
        if (!this.imgData || !this.imgData.data) {
          if (this._tickCount <= 3) jlog('tick: 取不到 ImageData 容器')
          return
        }
        this.imgData.data.set(this.abView)
        this.ctx.putImageData(this.imgData, 0, 0)
        const t2 = Date.now()
        if (this._playTestActive && typeof bili.notifySys === 'function') {
          bili.notifySys(JSON.stringify({ type: 'perf', pull_ms: t1 - t0, paint_ms: t2 - t1 }))
        }
        if (this.lastSeq <= 3) jlog('tick: 上屏 seq=' + seq)
      } catch (e) {
        if ((this._tickCount || 0) <= 5) jlog('tick 异常: ' + e)
      } finally {
        if (this.ticking) {
          const now = Date.now()
          if (active || now - (this._lastTouchMs || 0) < 500) {
            this._idleTicks = 0
          } else {
            this._idleTicks = (this._idleTicks || 0) + 1
          }
          const delay = this._idleTicks >= 15 ? 33 : 16
          try {
            setTimeout(() => {
              this._tick()
            }, delay)
          } catch (e) {
            /* 重挂失败也不抛 */
          }
        }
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
