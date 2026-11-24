# M0 探针实测报告（Y09 / `7FC2800009702019`）

> 本文件是 PLAN.md §4 M0 的实测归档（T1.7 汇总）。所有结论都必须能在本仓库的 `evidence/<UTC>/` 或列出的命令里复核；
> 只有本应用自身日志不算证据时，同时给出外部可观察结果（截屏、`memoryApp`、`dmesg`）。
> **机型范围**：本期仅有 Y09 一台（RV1106 V10 Board）；Y09 Pro 不可得，双机型判据按 D-31 降级为
> 「单机 + 运行期动态适配机制生效」——分辨率 / viewport / 字号全部取运行期值，代码零机型判断。

## 1. 设备基线

| 项 | 值 | 采集方式 |
| --- | --- | --- |
| 机型 | `Rockchip RV1106 for Y09 V10 Board` | `adb shell 'cat /proc/device-tree/model'` |
| 系统 | Linux 5.10.160 / armv7l / 单核 | `adb shell 'uname -a; nproc'` |
| framebuffer | `/sys/class/graphics/fb0/virtual_size = 172,640`，`bpp = 16`，`stride = 344` | `adb shell 'cat /sys/class/graphics/fb0/*'` |
| 逻辑屏 | `640×172`，`direction = 270` | `/etc/miniapp/resources/cfg.json` 的 `screen` 段 |
| 触摸 | `/dev/input/by-path/axs_ts -> /dev/input/event2`，`maxX=640 maxY=172` | `adb shell 'ls -l /dev/input/by-path'`；`bili.touchStats()` |
| 分区 | `/dev/root` 974M 100% 满；`/userdata` 235M；`/tmp` 45M；`/userdisk` 26G | `adb shell 'df -h'` |

## 2. T1.1 分辨率探测（`bili.probeDisplay`）

- 真机日志：`probeDisplay -> {"w":640,"h":172,"bpp":16,"dir":270,"source":0}` → **命中 cfg.json 一级（source=0），未触发兜底**。
- 校准帧自报 `640x172 src=native bili=ok`；`miniapp_cli capture` 尺寸 640×172，与探测值一致。
- 宿主 JSAPI 契约（实测反推，见 README D-32/D-33）：`custom_init_jsapis` 由宿主 `dlsym` 调用；
  注册走 `registerCModuleLoader(name, JSModuleDef*(*)(JSContext*, const char*))`；
  JS 侧必须用 **ESM `import`** 才会触发 `module_load`（`require` 不会）。
- 证据：`evidence/20261124T165341694Z/{shot.png,native-debug.log}`。

## 3. T1.2 1:1 校准帧

- 逐像素四边核对（640×172）：`top / bottom / left / right = True`（四条判据全绿）。
- 对角线为直线、中心十字位于 `(320,86)`；截图尺寸 == `probeDisplay()` 结果。
- 证据：`evidence/20261124T165918121Z/{shot.png,edge-check.txt}`。
- 复现：`bash tools/deploy.sh all` 后对 `evidence/<ts>/shot.png` 跑四边检查（见 §7 命令）。

## 4. T1.3 像素通道

- 原生帧池 → `bili.pull` → `putImageData` 上屏；画面即原生 `calib_frame` 图案。
- 静置 6 秒 `PULL_COPY count=1` 不增长 → **原生 seq 去重成立（C-31）**。
- 门控自检：`lifecycle(0)=0 pull=-3 lifecycle(1)=0 pull=2` → HIDE 下拒绝取帧（C-43）。
- 宿主侧：并发 10 万次无半帧（`129 checks, 0 failed`）。
- 证据：`evidence/20261124T171319436Z/{shot.png,native-debug.log,t13-evidence.txt}`。

## 5. T1.4 触摸 A/B 路径（U-02 判定）

**结论：A 路径（JS 裸触摸事件）不可用；B 路径（evdev 只读）可用。**

| 证据 | 内容 |
| --- | --- |
| A 路径 | 页面对 `<canvas>` 绑定了 `@touchstart/@touchmove/@touchend`（无 `.stop.prevent`），但真机多次点击期间原生日志**从未出现** `feedTouch A(...)`；全部为 `feedTouch B(...)`。 |
| B 路径 | `feedTouch B(86,28) phase=1..2`、`B(323,92)` 等事件连续到达；`touchStats {"status":3,"running":1,"maxX":640,"maxY":172}`。 |
| 映射 | `maxX=640 > maxY=172` → 触摸驱动**已经输出逻辑坐标**，映射为恒等（等比 1:1），无需 270° 旋转。 |
| 线程生命周期 | `before running=1` → `lifecycle(0)` → `during running=0` → `lifecycle(1)` → `after running=1`：**退后台即退出、回前台恢复**（C-43 / 判据 3）。 |
| 红线 | 代码级检索 `ioctl(...EVIOCGRAB)` **零命中**；仅注释中提及该词（C-09）。 |

影响与后续：
1. **U-02 判定为"裸事件不可用"** → 触摸统一走 B 路径（evdev）。页面上的 A 路径代码保留但不再作为主链路。
2. **C-37 顶部手势避让**：原设计在 A 路径的 JS 侧实现；A 不可用后该逻辑不会被执行，
   需在 T3.6 手势层**改到原生侧**实现（或确认系统下拉面板由系统自身处理、我们不做拦截）。
   本条登记为 T3.6 的前置约束。
3. 多点触摸：B 路径当前只处理 `slot 0`（M0 范围），T3.6 视需要扩展。

## 6. 待补项

| 项 | 说明 | 阻塞 |
| --- | --- | --- |
| T1.5 系统输入法 | `global` 模块可用性 + 键盘弹出实测 | — |
| T1.6 音频通路 | ALSA 直出 vs 宿主 `writePcm`，端到端延迟 | 需可听环境 |
| T1.7 稳定性/帧率基线 | 连续进出 5 次、静置 CPU、帧耗时 p95 | — |
| Y09 Pro 分辨率 | 无真机；靠运行期动态探测覆盖 | 硬件 |

## 7. 复核命令

```bash
# 一键构建 + 装机 + 抓屏（证据落 evidence/<UTC 毫秒>/）
pwsh -NoProfile -File tools/build_all.ps1 -Clean
bash tools/deploy.sh all

# 四边逐像素核对（640×172）
python tools/check_edges.py evidence/<ts>/shot.png

# 触摸诊断（原生日志）
adb shell 'cat /userdisk/bilipen/debug.log' | grep -E 'T1.4|touch'
```
