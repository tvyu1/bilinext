# 笔上哔哩（bilipen-y09）项目交接文档

> **文档基线**：2026-12-08 | **应用版本**：`v1.0.6`（`appid`: `8000000000000020`，`appName`: `笔上哔哩`）
> **支持机型**：有道词典笔 Y09（`640×172`）、A6 Pro（`560×170`）、A7 / A7p（`1020×240`）等 ARMv7 Linux 机型

---

## 1. 项目概览与当前状态

**笔上哔哩**是运行在有道词典笔嵌入式 Linux（Falcon / POSC QuickJS MiniApp 容器）上的轻量级 Bilibili 原生客户端。由于宿主引擎不直接暴露裸 Framebuffer / DRM 写权限，应用采用 **“前端薄壳 `<canvas>` 展示与宿主桥接 + 原生 LVGL 9 自绘 UI / FFmpeg 软解 / libcurl 业务与流媒体 SDK”** 架构：原生侧在双缓冲 `FramePool` 中完成 UI 合成、视频帧解码与弹幕/字幕绘制，JS 侧按自适应帧率定时通过 `bili.pull(ArrayBuffer)` 拉帧并调用 `ctx.putImageData` 上屏。

### 1.1 最新构建与测试基线（`v1.0.6`）

| 指标 | 最新实测值 | 说明 |
| --- | --- | --- |
| 原生动态库 `out/libjsapi_bili_1001.so` | `2,226,576` bytes（~2.12 MB） | 全局 `-Os` + 6 个热点文件 `-O2`；0 警告；预算上限 4 MB；唯一导出符号 `custom_init_jsapis` |
| 前端产物 `out/app.js.bin` | `22,341` bytes | QuickJS `20200705` 字节码；外部模块严格为 `bili,global` |
| 安装包 `out/bilipen_universal.amr` | `1,146,613` bytes | 同时通过 `check_pkg.py --mode probe` 与 `--mode release` 自检 |
| 未定义符号白名单审计 | `200` 个外部符号 100% 命中 `tools/sym_whitelist.txt` | 构建时强制校验；`NEEDED` 严格为 7 个设备系统库 |
| 宿主单元测试（`tools/test_host.sh`） | `36,813 checks, 0 failed` | 28 个 C 测试套 + `test_lv_conf.c` |
| 打包工具测试（`pytest tools/tests`） | `4 passed` | 覆盖 `pack_amr.py` 与 `check_pkg.py`（probe/release/cert 校验） |

### 1.2 核心关联文档

| 文档 | 内容 |
| --- | --- |
| [../README.md](../README.md) | 工程总览、特性介绍、构建三界与快速上手 |
| [README.md](README.md) | `docs/` 目录完整文档导航 |
| [PLAYBACK_PIPELINE.md](PLAYBACK_PIPELINE.md) | 端到端播放与渲染管线（AVIO、线程模型、蓝牙/Type-C 路由与防外放熔断、音频主时钟、无撕裂合成） |
| [HANDOFF_M0_TO_M1.md](HANDOFF_M0_TO_M1.md) | 宿主底层契约、QuickJS C 模块注册机制与跨机型固件逆向定案 |
| [m0-probe-report.md](m0-probe-report.md) | Y09 硬件探测实测证据与多机型演进对照 |
| [../tools/toolchain.lock.md](../tools/toolchain.lock.md) | 交叉编译链与宿主工具环境锁定口径 |
| [../native/third_party/VERSIONS.md](../native/third_party/VERSIONS.md) | 三方静态库与设备动态库版本/SHA256 锁定清单 |

---

## 2. 源码目录与依赖架构

### 2.1 源码目录结构

```text
.
├── app_icon.png                 # 128x128 RGB 应用图标（518 bytes，打包必需）
├── manifest.template.json       # 应用元信息模板（version="1.0.6"，CMake 自动同步至原生）
├── docs/                        # 工程设计、实测与交接文档
├── out/                         # 构建产物（.gitignore，不入库）
├── ui/                          # Falcon 前端薄壳（Vue2 + QuickJS）
│   └── src/
│       ├── app.js               # class extends $falcon.App 生命周期 + setViewPort
│       ├── app.json             # pages 为对象 {"index": "pages/index/index.vue"}
│       ├── pages/index/index.vue# 1:1 <canvas> 创建、自适应帧循环 pull/putImageData、智能 topGuard 与动作分发
│       └── utils/{display.js,keyboard.js}
├── tools/                       # 构建、白名单审计、打包校验与真机脚本
│   ├── build_all.ps1            # Windows pwsh 7 一键总控入口
│   ├── build_so.sh              # WSL 交叉编译 .so + strip + 导出/白名单检查
│   ├── build_ui.ps1             # Windows Node 16 构建 app.js.bin
│   ├── pack_amr.py / check_pkg.py # 生成 .amr ZIP（POSIX 路径 + cert）与 probe/release 校验
│   ├── test_host.sh             # 宿主单测编译运行脚本（含 lv_conf 检查）
│   ├── deploy.sh / soak.sh / pull_logs.sh # 真机锁、安装启停、抓屏与日志采集
│   └── sym_whitelist.txt        # uClibc-ng 1.0.31 允许的外部未定义符号白名单
└── native/                      # 原生核心源码（C11/C++，native/ 为 include 根）
    ├── bridge/ (7 .c)           # QuickJS C 模块、分辨率探测、FramePool、生命周期、evdev 触摸（含 EV_ABS 自动扫描）
    ├── player/ (13 .c)          # AVIO(HTTP/File)、解复用、H264 软解、音频路由与防外放熔断、视口、弹幕/字幕
    ├── ui_lvgl/ (16 .c)         # 自适应度量、16bpp 抖动、字体图集、LVGL 页面框架、关于页与业务控制器
    ├── bili_sdk/ (13 .c)        # HTTP 连接池、WBI 签名、二维码登录、搜索历史、业务 API、SQLite 离线缓存与下载
    ├── common/ (2 .c)           # json_lite.c/.h、log_util.c/.h、clamp.h
    ├── tests/ (29 .c)           # 纯宿主 gcc 单测（HOST_TEST=1，不链 FFmpeg/QuickJS）
    └── third_party/             # 静态库构建与 device-libs 链接脚本（*.so 不入库）
```

> **本地开发提醒**：若本地工作区存在未跟踪的真机抓屏目录（`evidence/`）或参考资料，提交时请显式列出改动文件，避免使用 `git add -A` / `git add .` 误提交大体积截图或临时日志。

### 2.2 三方依赖清单

| 类型 | 库 | 版本 | 链接方式 / 说明 |
| --- | --- | --- | --- |
| 自建静态库 | `lvgl` | `v9.2.2` | `liblvgl.a`（配置见 `native/third_party/lvgl/lv_conf.h`） |
| 自建静态库 | `ffmpeg` | `n7.1` | 极简裁剪：`h264,aac,mp3` 解码、`mov,flv,hls,mpegts,mp3` 解复用、`swscale/swresample`；禁网络/协议 |
| 自建静态库 | `libyuv` | `0.0.1985` | YUV ↔ ARGB（开启 ARM NEON） |
| 自建静态库 | `libsonic` | `0.2.0` | 倍速不变调音频变速 |
| 自建静态库 | `nanopb` | `0.4.9.3` | 仅 decoder（解析 B 站分段 protobuf 弹幕 `dm_seg.pb.c`） |
| 设备动态库 | `curl` / `sqlite3` / `freetype` / `openssl` / `zlib` | 7.79.1 / 3.39.2 / 2.10 / 1.1.1l / 1.2.11 | `--no-as-needed` 动态复用设备系统库（`device-libs/` 下只放 `INPUT(lib*.so.x)` 链接脚本，不静态打包） |

---

## 3. 构建、测试与部署流程（构建三界）

本项目严格区分三个执行环境（**构建三界**），混用版本（如用 Node 20+ 或 PowerShell 5.1）会导致静默失败或脚本编码异常：

| 环境 | 职责 | 路径 / 工具链要求 |
| --- | --- | --- |
| **WSL2 (Linux)** | 交叉编译 `libjsapi_bili_1001.so` 与运行宿主单测 | 交叉工具链 `/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf`（`gcc 8.3.0`，`uClibc-ng 1.0.31`）；QuickJS 头 `/root/qjsb`（`2020-07-05`） |
| **Windows + Node 16** | 前端编译 `app.js.bin` | 必须为 Node **16.x**（如 `C:\tools\node16`，v16.20.2，支持 `NODE16_HOME`）；`aiot-cli build -q` |
| **Windows + pwsh 7 + Python 3** | 全链路串联、`.amr` 打包与自检 | **必须用 `pwsh` 7**（禁止 PowerShell 5.1）；Python 仅标准库 |

### 3.1 常用开发与验证命令

```powershell
# 1. 运行全量宿主单元测试（修改 native/ 后必跑）
wsl -e bash -lc "cd /path/to/repo && ./tools/test_host.sh"

# 2. 按模块过滤跑宿主单测（支持 image_url / sprite / podcast / cache / subtitle / nav_icons / search_history / search_layout / lv_conf）
wsl -e bash -lc "cd /path/to/repo && ./tools/test_host.sh cache"

# 3. 运行打包工具自测
python -m pytest tools/tests -q

# 4. 仅编译原生 .so（含导出符号与 200 项白名单审计）
wsl -e bash -lc "cd /path/to/repo && bash tools/build_so.sh"

# 5. 一键全量构建与打包（.so + app.js.bin + bilipen_universal.amr + probe 自检）
pwsh -NoProfile -File tools/build_all.ps1

# 6. 发布模式自检（校验 .so 体积下限/上限与 expect_atoms.txt）
python tools/check_pkg.py --mode release
```

### 3.2 真机部署与调试命令

设备数据目录位于 `/userdisk/bilipen/`（保存有 `auth.json`、`wbi_keys.json`、`dm_cfg.json`、`progress.json`、`search_history.json`、`debug.log` 及离线缓存目录 `cache/`）。

```bash
# 查看在线设备
adb devices

# 使用封装脚本部署（带设备锁 /tmp/.bilipen_device.lock，install -> start -> shot -> 采日志）
bash tools/deploy.sh all

# 手动串行部署（各动作间隔 2~4 秒）
adb push out/bilipen_universal.amr /tmp/b.amr
adb shell "miniapp_cli install /tmp/b.amr"
adb shell "miniapp_cli start 8000000000000020"   # 注意：严禁追加 --page 参数，否则黑屏卡死实例
adb shell "miniapp_cli capture /tmp/s.png" && adb pull /tmp/s.png ./shot.png
adb shell "tail -n 80 /userdisk/bilipen/debug.log"
```

#### 调试与交互能力说明

- **日志排查**：应用内关键日志经 `common/log_util.c` 统一输出至 `/userdisk/bilipen/debug.log`（带轮转/限流防爆盘），宿主控制台不落盘；可通过 `tools/pull_logs.sh` 一键归档。
- **触摸事件与触摸注入**：原生触摸线程在 `native/bridge/touch_evdev.c` 只读监听底层输入节点（`cfg.json` → `hyn_ts` → `axs_ts` → `event2` → `EVIOCGBIT(EV_ABS)` 自动扫描 `/dev/input/event0..15`），并支持通过 `bili.feedTouch(x, y, phase)` 触发 UI 落点验证。
- **按键注入**：可通过 `adb shell "miniapp_cli injectKey 4"` 模拟 BACK 返回键（`tools/soak.sh` 即用此触发进出页面压测）。

---

## 4. 版本演进与重要修复记录（`v1.0.1` → `v1.0.6`）

围绕 **Y09 (`640×172`) / A6 Pro (`560×170`) / A7 & A7p (`1020×240`)** 实测反馈，已完成多轮架构重构与疑难修复：

1. **`v1.0.1 ~ v1.0.3`：基础多机型适配与离线长缓存**
   - `layout_metrics.c` 全动态分辨率度量 + `nav_icons.c` SDF 矢量导航栏；选集上限提升至 **256P**；全屏支持「适应 / 裁切 / 拉伸」三模式与纵向平移。
   - A6 Pro `axs_ts` 触摸节点适配与空 CA 存储 HTTPS 握手兜底（`CURLOPT_SSL_VERIFYPEER=0L`）；熄屏 `LS_APP_HIDE` → `LS_APP_SHOW` 自动续播。
   - 离线缓存单轨上限由 64 MB 提升至 **1024 MB**（解除 ~30 分钟截断），缓存页「配额」「清空」按钮加入防滚动误触与 **4 秒两步确认**。
2. **搜索体验重构与历史持久化**
   - `page_search.c` 重构为“发现/热搜/历史 + 结果列表（含封面缩略图、分类筛选与排序切换）”双模式布局；新增 `bili_sdk/search_history.c` 持久化搜索历史。
3. **`v1.0.4`：稳定性、画面比例与登录会话加固**
   - 修复 A7 播放约 3 分钟卡死、非 16:9 视频（含非方像素 SAR/DAR）拉伸变形、A6 Pro 崩溃、动态/收藏/历史列表刷新及 WBI/会话失效自动恢复；引入统一日志模块 `common/log_util.c`。
4. **多视频缓存防串流与音量控制仲裁**
   - 修复同时缓存多条视频时视频流串流错配；在 `audio_out.h/.c` 引入 `ao_resolve_gain_percent()` 与 `vctl` 多槽位追踪，修复手势调音与系统下拉音量条冲突失效问题。
5. **`v1.0.5`：全面性能优化与「关于」页面**
   - **局部 `-O2`**：保持全局 `-Os` 控制体积，仅对 6 个像素/字形/弹幕热点 `.c` 文件开启 `-O2`。
   - **渲染与上屏优化**：移除首页封面昂贵的 `clip_corner`，改为解码期基于 `TH_CARD` 预混 4px 圆角（不透明快速拷贝）；无 HUD 且无 OSD/Toast 的影院模式跳过 `ui_copy_snapshot` 直写帧缓冲；`I420ToARGB` 与 `vdec_blit_last_frame()` 同步保护防撕裂并确保弹幕/字幕画在 `back` 缓冲防黑边残影；JS 帧循环引入自适应节拍（`index.vue`）。
   - **字体与网络池化**：`font_atlas.c` 改用 `((slot + 1) << 21) | (cp & 0x1FFFFF)` 21 位完整 Unicode 编码及墓碑重建阈值（`FA_HASH_SIZE / 4`）的开放寻址哈希表；`http.c` 实现 libcurl 连接池（`CURLOPT_MAXCONNECTS` 收敛、半开连接 GET 透明重试 1 次、退后台清理空闲句柄）；封面待交付计数切页/重置同步清零防漂移。
   - **「关于」页面**：在「我的」界面新增「关于」入口（`page_login.c`），展示由 `CMakeLists.txt` 自动同步的 `APP_VERSION_STR`、软件信息及双收款二维码。
6. **`v1.0.6`：A6 Pro 死机/缓存全屏与 A7p 蓝牙断续/断开防外放彻底修复**
   - **缓存视频无法全屏（A6 Pro `560×170`）**：
     - `index.vue` 将顶部 `topGuard` 改为**智能滑动/点击区分**（仅向下滑 `dy >= 10 && dy > |dx|` 交还系统下拉栏，短点不吞顶部「全屏」「返回」按钮）；
     - `page_cinema.c` / `ui_shell.c` 修正进出影院的 `vdec_rerender_last()` 时序（切页且快照失效后再重绘），双点全屏放宽至 `450ms`；
     - `cache_store.c` / `cache_play.c` 新增毫秒级 `cs_verify_fast()`（manifest + `stat()` 字节数校验，完整 MD5 留在下载落盘验收），消除单核离线起播全文件 MD5 阻塞；`touch_evdev.c` 新增 `EVIOCGBIT(EV_ABS)` 自动探测兜底。
   - **A6 Pro 死机回退修复 + 全机型 Type-C 数字耳机支持**：
     - 经 A6 Pro 固件逆向确认其无 `libasound.so.2` 且精简版 `libyddal_business.so`（681 KB）与 A7 存在 C++ ABI 不兼容（缺 `is_open()`、`YAudioModulePrivate` 212B vs 216B）。`audio_out.c` 恢复 `has_bt_alsa_stack()` 门控，A6 Pro 严格直走 `libtinyalsa.so.2`，彻底杜绝误载宿主 C++ 音频/音量模块导致的死机；
     - 同步新增 `usb_audio_find_card()`（扫描 `/proc/asound/cards` + `usbid` + `/dev/snd/pcmC{N}D0p`），在 **A6 Pro 与 A7/A7P 全机型**插入 Type-C 数字耳机时绕过写死 `card 0` 的固件 HAL，直连 USB 声卡并自动完成 `44100/48000 Hz` 协商（`demux.c` 动态重建重采样与变速器）；
     - 离线本地播放 `PacketQueue` 上限收敛为 **1 MB**（`256 KB` 音频 + `768 KB` 视频），`BS_HTTP_POOL_MAX` 收敛至 `2`，降低 128 MiB A6 Pro 内存峰值。
   - **A7p 蓝牙断续与断开瞬间外放熔断**：
     - 蓝牙路由下合并写块至 **2048 帧（~46.4ms）**（将 `YAudioModule::writePcm` 的 `std::promise/asio` 跨线程往返减半）、pacing 余量提升至 **320ms**、重锚阈值 **350ms**，短时写错不再暴力重建音频句柄；
     - 接入反汇编验证的 4 指令无锁 getter `YDALAPI::YBluetoothModule::Instance()->isConnected()`（缓存单例实现 0ms 监测）；
     - 建立**三层 Becoming-Noisy 防外放熔断**（写前 / 写错 / 重开路径均拦截 `BT/USB -> SPK` 回落，零写入并双线程自动切 `LS_PAUSED` + UI 提示），叠加 `ao_select_vctl_volume_for_route()`（扬声器路由严格只读 `words[1]`，静音 `0` 绝不串读蓝牙/耳机槽位 `words[2..5]`），彻底杜绝蓝牙断开瞬间本机外放。

---

## 5. 架构红线与开发禁忌（违反即返工）

交接开发与 Code Review 务必守住以下工程红线：

1. **分辨率零硬编码（C-06）**：`native/ui_lvgl/page_*.c` 与 `nav_icons.c` 中**禁止出现 `640` / `172` 字面量**；全屏/卡片/字体尺寸一律从 `lm_get()`（`LayoutMetrics`）计算。
2. **uClibc 符号与体积红线（C-02 / C-16 / C-17 / C-18）**：
   - **禁止使用 `strdup` / `strndup`**，统一 `malloc` + `memcpy` 或 `snprintf`。
   - 新增任何 libc / 三方动态库符号前，必须核对设备固件支持度并同步登记进 `tools/sym_whitelist.txt`；`libjsapi_bili_1001.so` 仅允许导出唯一符号 `custom_init_jsapis`，strip 后体积必须 `<= 4 MB`（全局 `-Os`，仅允许对 `CMakeLists.txt` 中明确列出的 6 个热点文件单独 `-O2`）。
3. **跨机型固件 C++ ABI 红线**：
   - **A6 Pro（无 `libasound.so.2`）严禁加载宿主 `YAudioModule` / `YVolumeModule` / `YBluetoothModule`**（其 `libyddal_business.so` 为不兼容精简分支）。
   - **严禁将 `YVolumeModule::getOutputDeviceStatus()` 强转为 `int (*)(void*)` 调用**（ARMv7 实际使用隐藏 `sret` 指针作为 `r0` 返回结构体，直接调用会破坏栈/内存）。
4. **网络与协议红线**：
   - `native/bili_sdk/*.c` 中**禁止写 `https://` URL 字面量**或依赖外部 CA 证书校验（遵循现有端点与 curl 选项约定）。
   - **禁止调用 `avformat_open_input("http...")`**，所有网络/本地媒体读取必须通过 `PlayConfig` + 自定义 `avio_http.c` / `avio_file.c`。
   - **禁止 `EVIOCGRAB`、`signal`/`sigaction`、`exit`/`abort`、`chdir`**（避免抢占或破坏宿主容器进程状态）。
5. **生命周期与线程纪律（C-37 / C-43）**：
   - 进 `LS_APP_HIDE` / `LS_APP_DESTROY` 时必须停止播放/渲染、释放音频句柄与池内空闲 HTTP 连接、暂停后台轮询；音视频时间单位统一使用毫秒（`_ms` 后缀）。
   - 顶部下拉手势必须透传给系统（`index.vue` 智能 `topGuard` 仅拦截下滑、不吞短点）。
6. **打包与发布规范**：
   - Node 必须用 **16.x**，PowerShell 必须用 **pwsh 7**（`.ps1` 须保留 UTF-8 BOM）。
   - `miniapp_cli start 8000000000000020` **绝对不要带 `--page`**。
   - 升版时修改 [../manifest.template.json](../manifest.template.json) 的 `"version"`（并同步兜底常量 [../native/CMakeLists.txt](../native/CMakeLists.txt) / [../native/ui_lvgl/page_login.c](../native/ui_lvgl/page_login.c)），执行 `build_all.ps1` 与 `check_pkg.py --mode release`。

---

## 6. 已知限制与待办事项

| 事项 | 当前状态 | 接手建议 |
| --- | --- | --- |
| **直播功能（T4.1）** | 尚未实现（点播、番剧、搜索、互动、离线缓存等均已闭环） | 如需接入 B 站直播，可参考 `player/demux.c` 的 HLS/FLV 解复用基础在 `bili_sdk/` 扩展房间/拉流接口 |
| **A6 Pro / A7p / 蓝牙实机终验** | `v1.0.6` 已基于固件二进制证据与 36,813 项宿主单测完成验证，尚未在 A6 Pro 与 A7p+蓝牙耳机实机连跑 | 建议在 A6 Pro 实测离线全屏 + Type-C 数字耳机 + 长时稳定，在 A7p 实测蓝牙长播连续性与主动关蓝牙瞬间的自动暂停零外放 |
| **旧版已截断的长视频缓存** | 若用户设备此前已缓存过 `v1.0.3` 前被 `64 MB` 截断的 >30 分钟视频 | 需让用户在缓存页删除旧残缺条目并重新缓存一次 |
| **缓存列表上限** | `page_login.c` 中 `LOGIN_MAX_CACHE` 常量为 `24` | 若用户离线视频数长期超过 24 个且配额允许，可按需提高上限或改为分页 |
