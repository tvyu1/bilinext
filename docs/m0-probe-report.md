# 硬件探测实测报告与多机型基线（Y09 / A6 Pro / A7p）

> **文档说明**：本文归档了 M0 阶段在 **有道词典笔 Y09（`7FC2800009702019`）** 上采集的底层硬件实测证据（全部原始截图、日志与压测记录保存在仓库 `evidence/<UTC>/` 目录中，可直接复核），并补充了截至 **`v1.0.6`** 在 **A6 Pro** 与 **A7 / A7p** 上的跨机型硬件与音频路由演进结论。

---

## 1. M0 底层能力门禁结论（Y09 实测归档）

| # | 验证项 | 结论 | 核心实测证据 |
| --- | --- | --- | --- |
| ① | `probeDisplay()` + 动态 1:1 `<canvas>` | **通过** | `source=0`（命中 `cfg.json`）；校准帧四边红框逐像素全 `True`（§3） |
| ② | 裸触摸可用性 + evdev 兜底量程 | **A 路不可用 / B 路可用** | `evdev` 连续上报，Y09 `maxX=640, maxY=172` 恒等映射，落点误差 **0 像素**；退后台自动停线程、回前台恢复（§5） |
| ③ | `global` 系统输入法 | **可用** | 确认 / 取消 / 亮灭屏三条路径均无崩溃（§6） |
| ④ | 音频输出通路与系统音量联动 | **通过（后续演进为三路由）** | 验证了 `libtinyalsa` 与宿主 `YAudioModule::writePcm`，发现系统音量真实来源为只读 `vctl` SysV 共享内存（§7） |
| ⑤ | 连续进出 5 轮稳定性与帧提交基线 | **通过** | soak 5 轮：线程 36~38（基线 37，差 ≤1）、VmRSS 极差 `720 KB`；原生帧提交 `n=400, p50=0, p95=0, p99=1 ms`（§8） |

---

## 2. 多机型硬件与运行时特征对照（截至 `v1.0.6`）

| 机型 | 逻辑分辨率 | 内存 / CPU | 触摸节点与解析 | 音频栈与输出路由（`v1.0.6`） | 特殊固件差异 |
| --- | --- | --- | --- | --- | --- |
| **Y09** (`7FC2800009702019`) | `640×172` (`dir=270`, 16bpp) | 单核 ARMv7 (RV1106) | `/dev/input/by-path/axs_ts` / `hyn_ts` → `event2` | 含 `libasound.so.2`；扬声器/蓝牙走 `YAudioModule`，Type-C 数字耳机直连 `tinyalsa` USB 卡 | M0 完整实机基线设备 |
| **A6 Pro** | `560×170` (`dir=270`) | 128 MiB RAM，单核 RV1106 | `axs_ts` + `EVIOCGBIT(EV_ABS)` 自动探测兜底 | **无 `libasound.so.2` / 无蓝牙**；扬声器与 Type-C USB 耳机均严格走 `libtinyalsa.so.2`，严禁加载宿主 C++ HAL | `libyddal_business.so`（681 KB）精简分支 ABI 不兼容；`/etc/ssl/certs` 为空；离线队列收敛至 1 MB |
| **A7 / A7p** | `1020×240` (`dir=270`) | ARMv7 Linux | 动态探测 + `EV_ABS` 兜底 | 含蓝牙 A2DP；扬声器/蓝牙走 `YAudioModule`（蓝牙 2048 帧/320 ms pacing + 0 ms 断连防外放熔断），Type-C 数字耳机直连 `tinyalsa` USB 卡 | `vctl` 多槽位音量需按路由严格隔离扬声器 `words[1]` |

### Y09 原始系统基线采集

| 项 | 值 | 采集方式 |
| --- | --- | --- |
| 机型 | `Rockchip RV1106 for Y09 V10 Board` | `adb shell 'cat /proc/device-tree/model'` |
| 系统 | Linux 5.10.160 / armv7l / 单核 | `adb shell 'uname -a; nproc'` |
| framebuffer | `/sys/class/graphics/fb0/virtual_size = 172,640`，`bpp = 16`，`stride = 344` | `adb shell 'cat /sys/class/graphics/fb0/*'` |
| 逻辑屏 | `640×172`，`direction = 270` | `/etc/miniapp/resources/cfg.json` 的 `screen` 段 |
| 分区 | `/dev/root` 974M；`/userdata` 235M；`/tmp` 45M；`/userdisk` 26G | `adb shell 'df -h'` |

---

## 3. 分辨率探测与 1:1 校准帧（T1.1 / T1.2）

- **探测结果**：`probeDisplay -> {"w":640,"h":172,"bpp":16,"dir":270,"source":0}`（命中 `cfg.json` 一级，无需回退兜底）。
- **逐像素校验**：`640×172` 校准帧四边红框 `top / bottom / left / right` 全为 `True`，中心十字准确落于 `(320, 86)`。
- **宿主加载机制**：`libfalcon.so` 通过 `dlsym("custom_init_jsapis")` 进入原生库，通过 `registerCModuleLoader` 注册 QuickJS C 模块，JS 侧必须使用 ESM `import`。
- **归档证据**：
  - `evidence/20261124T165341694Z/{shot.png,native-debug.log}`
  - `evidence/20261124T165918121Z/{shot.png,edge-check.txt}`

![Y09 640x172 校准帧实测](../evidence/20261124T171319436Z/shot.png)

---

## 4. 像素通道与帧池去重（T1.3）

- **双缓冲去重**：静置 6 秒期间 `PULL_COPY count=1` 不增长，证明原生 `seq` 去重生效，静止画面不触发多余 `memcpy` 与 `putImageData`。
- **后台门控**：`lifecycle(0)=0 -> pull=-3 -> lifecycle(1)=0 -> pull=2`，确认 `LS_APP_HIDE` 状态下禁止拉帧。
- **并发压测**：宿主多线程并发 10 万次读写零半帧撕裂。
- **归档证据**：`evidence/20261124T171319436Z/{shot.png,native-debug.log,t13-evidence.txt}`

---

## 5. 触摸链路实测（T1.4）

- **结论**：JS 裸触摸事件（A 路径）在 Y09 真机上未触发；原生只读 evdev（B 路径）稳定可用。
- **实测数据**：
  - `touchStats` 返回 `{"status":3,"running":1,"maxX":640,"maxY":172}`，触摸驱动直接输出横屏逻辑坐标，恒等映射落点误差 **0 像素**。
  - 生命周期联动：`HIDE` 退出监听线程（`running=0`），`SHOW` 自动恢复（`running=1`）；全库严禁 `EVIOCGRAB`。
- **后续演进（`v1.0.2 ~ v1.0.6`）**：节点探测升级为 `cfg.json` → `hyn_ts` → `axs_ts` → `event2` → `EVIOCGBIT(EV_ABS)` 自动扫描 `/dev/input/event0..15`；顶部手势避让升级为区分下滑与短点的智能 `topGuard`。
- **归档证据**：`evidence/20261124T172947327Z/{shot.png,native-debug.log,t14-evidence.txt}`

---

## 6. 系统输入法实测（T1.5）

- **能力探测**：`global.Global`、`startTextEdit`、`textEditFinished` 均可用；`startTextEdit(config)` 返回 `uuid`，回调签名为 `(uuid, jsonData)`。
- **三条路径验证**：
  1. 确认输入 `bili`：`ok=true, text="bili"`；
  2. 取消/返回：`ok=false, text=null`（需通过 `kb.isPending()` 守卫吞掉同步到达页面的返回键，防止误退应用）；
  3. 键盘弹出期间亮灭屏：`dmesg` 无崩溃，生命周期仅触发 `HIDE/SHOW`。
- **关键约束**：系统输入法弹出期间，宿主会将应用窗口由 `640×172` 非等比压缩至约 `280×164`，因此输入法激活时暂停像素通道，关闭后恢复正常渲染。

---

## 7. 音频通路与系统音量归因（T1.6 → `v1.0.6` 演进）

M0 阶段围绕“如何出声且跟随系统音量条”完成了完整取证，后续在 `v1.0.5 ~ v1.0.6` 扩展为完整多机型三路由：

1. **alsa-lib 排查**：`snd_pcm_open` 对 `default / speaker / spk_softvol / plughw:1,0 / hw:1,0` 全部返回 `rc=-2`（设备仅存在 `card 0`），仅 `libtinyalsa.so.2` 直开 `/dev/snd/pcmC0D0p` 可直接出声（`44100 Hz / 2ch / S16_LE`）。
2. **混音器排查**：枚举 12 个混音器控件，按键调音量期间 `DAC LINEOUT Volume` 恒为 `26` 不变，证明系统音量不在内核混音器上。
3. **`vctl` 共享内存突破**：系统音量实际存放在 **SysV 共享内存 `key = 0x7663746c ('vctl')`**（24 字节，`SHM_RDONLY` 只读附加），实测按键期间实时跟踪 `70% → 13% → 69% → 61% → 27% …`。
4. **最终产品路由策略（`v1.0.6`）**：
   - **Y09 / A7 / A7p（含 `libasound.so.2`）**：扬声器与蓝牙 A2DP 走宿主 `YAudioModule::writePcm`，配合 `vctl` 路由严格隔离与 0 ms 蓝牙断连防外放熔断；
   - **A6 Pro（无 `libasound.so.2`）**：严格走 `libtinyalsa.so.2`，不加载宿主 C++ HAL；
   - **全机型 Type-C 数字耳机**：自动扫描 `/proc/asound/cards` 的 USB 声卡（`card >= 1`），通过 `tinyalsa` 直连并做 `44100 / 48000 Hz` 协商。

---

## 8. 稳定性与帧提交基线（T1.7）

- **连续 5 轮进出压测（`tools/soak.sh`）**：
  - 进程线程数维持 `36 ~ 38`（基线 `37`，差值 `<= 1`），无线程泄漏；
  - `VmRSS` 极差 `+720 KB`（远低于 `8 MB` 阈值）。
  - 归档证据：`evidence/soak-20261125T170128Z/{baseline.txt,samples.txt,shot.png}`
- **原生帧提交耗时（`bili.benchFrames(400)`）**：
  ```text
  n=400  p50=0 ms  p95=0 ms  p99=1 ms  max=3 ms  min=0 ms
  ```

---

## 9. 常用复核命令

```bash
# 一键全量构建与装机抓屏（证据落 evidence/<UTC 毫秒>/）
pwsh -NoProfile -File tools/build_all.ps1 -Clean
bash tools/deploy.sh all

# 校准帧四边逐像素核对（640x172）
python tools/check_edges.py evidence/<ts>/shot.png --expect 640x172

# 查看应用原生运行日志
adb shell 'tail -n 100 /userdisk/bilipen/debug.log'
```
