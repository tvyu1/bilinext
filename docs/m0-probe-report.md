# M0 探针实测报告（Y09 / `7FC2800009702019`）

## 0. M0 门禁结论（`gang.txt` §8.1 五条）

| # | 判据 | 结论 | 证据 / 说明 |
| --- | --- | --- | --- |
| ① | `probeDisplay()` + 动态 canvas 在双机型均为 1:1 | **单机通过**（Y09） | `source=0`（cfg.json 一级命中）；校准帧四边红框逐像素全 True（§3）；Pro 不可得，按 D-31 降级为"单机 + 运行期动态适配" |
| ② | 裸触摸可用性结论 + evdev 兜底量程 | **A 路不可用 / B 路可用** | `feedTouch B(...)` 事件流；`maxX=640 maxY=172` 恒等映射；落点误差 **0 像素**；线程 HIDE 退出/SHOW 恢复（§5） |
| ③ | `global` 系统输入法可用 | **可用** | `ime available: {"ok":true}`；确认/取消/亮灭屏三条路径均不闪退（§6.1） |
| ④ | 音频通路定案 + 端到端延迟 | **定案 B 路**（宿主 `YAudioModule::writePcm`，`is_open=1`）；系统音量经 **vctl 共享内存只读 + 软件增益**联动（用户确认"音量正常调节"） | 端到端延迟**未测**：用户决定留到 M1 用真实播放统计（§7、§8.3） |
| ⑤ | 连续进出 5 次不崩 + 帧率基线 | **通过** | soak 5 轮：线程 36~38（基线 37，差 ≤1）、VmRSS 极差 720 KB；帧耗时 `n=400 p50=0 p95=0 p99=1 max=3`（整数毫秒，§8） |

代码级门禁（同轮复跑）：

```
pwsh -NoProfile -File tools/build_all.ps1 -Clean   -> BUILD OK  out/bilipen_universal.amr 28441 bytes, exit 0
bash tools/test_host.sh                            -> HOST TESTS: 149 checks, 0 failed
python -m pytest tools/tests -q                    -> 4 passed
nm -D --defined-only out/libjsapi_bili_1001.so     -> 1（仅 custom_init_jsapis）
nm -D -u ... | comm 白名单                          -> undef_bad 空（57 个未定义符号全部登记）
```

**遗留（不影响 M0 判据，进入 M1 前需知）**：
1. 系统音量联动依赖 vctl 共享内存的**布局假设**（`key=0x7663746c`，偏移 +4 的 uint32）——来自参考实现 `volume.go`，属宿主私有 ABI，换固件需复测；
2. 音频端到端延迟、耳机路由（用户决定本期不做）留到 M1；
3. 输入法弹出会把宿主窗口压到约 280×164（D-49），M2 搜索页需在此期间暂停像素通道；
4. Y09 Pro 不可得（D-31）。

---

> 本文件是 PLAN.md §4 M0 的实测归档（T1.7 汇总）。所有结论都必须能在本仓库的 `evidence/<UTC>/` 或列出的命令里复核；
> 只有本应用自身日志不算证据时，同时给出外部可观察结果（截屏、`memoryApp`、`dmesg`）。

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

## 6. T1.5 系统输入法

**能力探测通过**：`[JS] ime available: {"ok":true}` —— `global.Global` 构造、`startTextEdit`、`textEditFinished`
均可用（`ui/src/utils/keyboard.js` 的 `available()`）。

接口形状**以官方文档为准**（`posc-docs/docs/app/keyboard.md`，与计划原稿不同，见 README D-48）：
- `startTextEdit(config)` **返回 uuid**（不是我们在 config 里传 uuid）；
- `textEditFinished` 回调签名是 **`(uuid, jsonData)` 两个参数**；
- 占位提示字段名是 `placeholder`（计划写的 `hint` 仅作为兼容别名保留）；
- 铁律：回调内不 `closeTextEdit`（会闪退）、只在 `editConfirmed === true` 时采纳、`beforeDestroy` 必须 `destroy()`。

### 6.1 三条路径实测结果

| 路径 | 操作 | 结果 |
| --- | --- | --- |
| 1 确认 | 输入 `bili` 后点确认 | `[JS] ime result ok=true text="bili"` |
| 2 取消 | 不输入直接取消/返回 | `[JS] ime result ok=false text=null`，无闪退 |
| 3 亮灭屏 | 键盘弹出期间按电源键息屏再唤醒 | `dmesg` 无 segfault；生命周期只有 HIDE/SHOW；我们的 destroy 未被触发 |

路径 2 暴露并修复了一个真实缺陷（D-55）：取消键盘时返回键会同时到达页面，`handleBack() -> 0` 会让
`$page.finish()` 把应用关掉；现已用 `kb.isPending()` 守卫吞掉该按键。

### 6.2 关键发现：输入法弹出会破坏 1:1

| 状态 | 十字位置（注入式自检打在 `(320,86)`） | 四边红框 |
| --- | --- | --- |
| 未弹输入法 | `CROSS (320,86)`，`EDGE CHECK PASS` | 完整 |
| 输入法弹出后 | `CROSS (140,82)`，top/left 各 1 个非红像素 | 被压缩 |

由 320→140、86→82 反推：宿主把应用窗口从 `640×172` 压到了约 **`280×164`**（非等比），
我们的 canvas 被整体拉伸，1:1 不再成立。

**影响与处置**：
1. M0 结论：**1:1 判据只在没有系统浮层（输入法）时成立**；T1.2/T1.3 的证据图均为此条件。
2. M2（T3.5 搜索页）/M3 需要处理：输入法弹出期间**暂停像素通道**（`bili.lifecycle(0)`），
   关闭后按新的 `$falcon.env` 尺寸重新 `init`，避免把被压缩的画面当成正常渲染。
3. 该行为登记为 U 项（宿主窗口随系统浮层变化），实现细节留给 T3.5。

## 7. T1.6 音频通路

**定案：A 路（原生直出），后端 = tinyalsa**（`ao_probe() -> 1`）。

| 证据 | 内容 |
| --- | --- |
| alsa-lib 失败 | `snd_pcm_open("default")` 打不开（设备音频栈不经 alsa-lib 插件层） |
| tinyalsa 成功 | `[T1.6] tinyalsa 打开成功 layout=0 flags=0x0 44100Hz/2ch`（`pcm_get_rate/get_channels` 读回自证布局） |
| 写入成功 | `[T1.6] pcm_writei 首次返回 4410（frames=4410）` |
| 自检音 | `[T1.6] audioTone(800) -> 0 backend=1` / `[JS] audio tone rc=0` |
| 句柄释放 | 播完后 `/proc/<miniapp pid>/fd` 中 pcm 计数 **0**；`lifecycle(HIDE/DESTROY)` 自动 `ao_close()` |

依据（逆向资料库，未做设备全盘扫描）：`miniapp_yd_reverse/02_专题报告/REPORT_audio_output_paths_compare.md`
—— 视频侧 `YAudioModule::writePcm` 进程内直写、下拉菜单走 SoundPlayer 守护进程，两者最终都汇合到
`libydhal_audio → libtinyalsa → /dev/snd/pcmC0D0p`（S16_LE、阻塞 `pcm_writei`）。

### 7.1 听测结果与音量归因

| 项 | 结果 |
| --- | --- |
| 自检音可闻 | **是**（Y09 扬声器，1 kHz 方波 800 ms） |
| 系统音量条生效 | **否**（直出路径绕过了系统音量） |
| 用户听感 | 音量为最大/最小档时响度无变化 |

**根因**：`/etc/asound.conf` 的 softvol 链路指向 card 1，本机只有 card 0：
`default/speaker/spk_softvol/plughw:1,0/hw:1,0` 的 `snd_pcm_open` 全部 `rc=-2`，仅 `hw:0,0`/`plughw:0,0` 可开。
系统音频由 HAL 直连 card0 并在软件层做音量，故直写 PCM 无法继承。

**已做的缓解**：`audio_out.c` 加软件增益，跟随混音器控件 `DAC LINEOUT Volume`（0..30）：
`[T1.6][vol] 绑定控件 DAC LINEOUT Volume range 0..30` / `音量 v=26 -> gain=221/256`。

**已做的取证（比计划更细）**：

| 实验 | 结果 |
| --- | --- |
| 逐设备名 `snd_pcm_open` | `default/speaker/spk_softvol/plughw:1,0/hw:1,0` 全部 `rc=-2`；仅 `hw:0,0`/`plughw:0,0` 可开 → **card 1 不存在**，`/etc/asound.conf` 的 softvol 链路对本机无效 |
| 枚举混音器 volume 控件 | 共 12 个，播放侧只有 `DAC LINEOUT Volume`(0..30) 与 `DAC HPMIX Volume`(0..2)；**无 `Master Playback Volume`/`SoftVolume`** |
| 播放期间按音量键 + 每 2 秒采样 `DAC LINEOUT Volume` | 值恒为 **26**，不随系统音量变化 → **系统音量不在混音器上** |
| 查找可读音量的 JSAPI | POSC 文档只有 `mpp` 的 `setvol`（设置），无 getter；宿主 `JSVolumenessProxy` 存在但未作为 JS 模块暴露（`require('volume')` 返回空） |

**突破口（参考实现 `volume.go` 给出）**：系统音量在 **vctl 共享内存**（`key=0x7663746c`，段长 24B，**偏移 +4 的 uint32，0..100**），
不在 ALSA 混音器上。已实现**只读附加**（`shmget(key,24,0)` + `shmat(SHM_RDONLY)`）并作为软件增益施加：

```
[T1.6][vol] 已只读附加 vctl 共享内存（shmid=5）
[T1.6][vol] 系统音量 = 70%（vctl shm）
……（用户按键期间实时变化）13% → 69% → 61% → 27% → 19% → 39% → 32%
```

**结论（U-05 定案：B 路）**：音频后端切换为宿主 `YAudioModule::writePcm`
（`[T1.6][host] open 完成 44100Hz/2ch is_open=1`），音量以 vctl 值为准做软件增益；
tinyalsa 直出保留为回落。系统音量联动因此**成立**（不写任何系统状态）。

**可选后续路径**（待定，见 §9 待补项）：
1. 宿主 `YAudioModule::writePcm`（C++ 成员函数，需构造实例，ABI 风险高）；
2. 厂商播放器 JSAPI（`mpp` 的 `audio` 模块，按文件播放，天然继承音量/路由，但需要把音频落盘）；
3. 保持 A 路 + 应用内音量（软件增益已就绪，`bili.setVolumeGain(percent)` 可对接将来的 UI 音量条）。

**当前缓解**：软件增益跟随 `DAC LINEOUT Volume`，并支持 JS 下推（`bili.setVolumeGain`）；
自检音默认关闭（设备上存在 `/userdisk/bilipen/tone_on` 才播），避免每次启动吵闹。

## 8. T1.7 稳定性、帧率与延迟基线

### 8.1 固定基线表（后续机型只追加行）

| 机型 | 逻辑分辨率 | probe.source | 裸触摸 | evdev 量程 | 音频后端 | 端到端延迟 p50/p95 | 帧耗时 p50/p95/p99 | 进出 5 次 VmRSS 增量 | 线程数回归 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Y09 `7FC2800009702019` | 640×172 | 0（cfg.json） | **不可用** | 640×172（恒等映射） | tinyalsa 直出（`ao_probe`=1） | 未测得（见 §8.3） | 0 / 0 / 1 ms（max 3，n=400） | +720 KB（极差，<8 MB 判据） | 退出轮 36~38 对基线 37，差 ≤1 |

### 8.2 帧耗时（`bili.benchFrames(400)`，原生逐帧 `FRAME_MS`）

```
n=400 p50=0 p95=0 p99=1 max=3 min=0
```

- 工具：`tools/frame_stat.c`（宿主编译；**要求 ≥300 样本排序取分位**，不用"遇大值即更新"的伪 p95）。
- 口径说明：该值是"画一帧校准图案 + 提交"的**节拍**（整数毫秒分辨率），
  不含解码/缩放/弹幕——M1 的 22 ms 预算要用 T2.x 的端到端统计（届时改微秒分辨率，
  现在的整数毫秒只能证明渲染提交远低于预算）。
- 采集：`adb shell 'grep FRAME_MS /userdisk/bilipen/debug.log' | awk '{print $3}' > frames.txt`。

### 8.3 尚未测得的项

| 项 | 原因 | 后续 |
| --- | --- | --- |
| 音频端到端延迟（p50/p95） | 需声学回环或人工听测对齐，本机无采集通道 | T1.6 遗留；dev 侧已按 100 ms 缓冲（`set_params` latency 参数）运行，M1 用真实播放统计 |
| 双机型对比 | 无 Y09 Pro（D-31） | Pro 到手后同脚本复测 |

## 9. 待补项（M1 前/后）

| 项 | 说明 | 阻塞 |
| --- | --- | --- |
| 音频端到端延迟 | 需真实播放统计（或声学回环），M0 只验证了通路与音量联动 | M1（T2.2/T2.4） |
| 耳机路由 | 用户决定本期不做 | 无（记录备查） |
| Y09 Pro | 无真机；靠运行期动态探测覆盖（D-31） | 硬件 |
| vctl 布局假设 | `key=0x7663746c` / 偏移 +4 属宿主私有 ABI，换固件需复测 | 换机/换固件时 |

## 10. 复核命令

```bash
# 一键构建 + 装机 + 抓屏（证据落 evidence/<UTC 毫秒>/）
pwsh -NoProfile -File tools/build_all.ps1 -Clean
bash tools/deploy.sh all

# 四边逐像素核对（640×172）
python tools/check_edges.py evidence/<ts>/shot.png

# 触摸诊断（原生日志）
adb shell 'cat /userdisk/bilipen/debug.log' | grep -E 'T1.4|touch'
```
