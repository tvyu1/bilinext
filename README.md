# 笔上哔哩（BiliPen）

> 面向网易有道词典笔（嵌入式 Linux / Falcon QuickJS 容器）的原生 Bilibili 客户端  
> **当前版本**：`v1.0.6` · **AppID**：`8000000000000020` · **目标架构**：ARMv7 (`arm-rockchip830-linux-uclibcgnueabihf`)

**笔上哔哩**采用 **“QuickJS `<canvas>` 薄壳 + 原生 ARMv7 动态库（LVGL 9 自绘 UI / FFmpeg 软解 / libcurl 协议栈）”** 架构：原生侧在双缓冲 `FramePool` 中完成界面渲染、H.264/AAC 解码、音画同步与弹幕/字幕合成，前端薄壳按自适应节拍通过 `bili.pull(ArrayBuffer)` 拉帧并 `ctx.putImageData` 上屏，兼容 **Y09 (`640×172`)**、**A6 Pro (`560×170`)**、**A7 / A7p (`1020×240`)** 等宽屏词典笔。

---

## 核心特性

- **多机型动态适配**
  - 运行期探测屏幕物理/逻辑尺寸与触摸节点，全界面零硬编码分辨率，支持 `560×170` / `640×172` / `1020×240` 等屏幕比例。
  - SDF 矢量导航栏、预混 4px 圆角封面卡片、16bpp 抖动优化与 21 位 Unicode 开放寻址字形缓存。
- **完整 B 站内容与交互**
  - 首页推荐 / 热门 / 动态 / 我的（扫码登录、历史记录、收藏夹、稍后再看、关注列表、离线缓存、关于页）。
  - 双模式搜索（热搜/历史发现页 + 缩略图结果列表、分类筛选与排序）、UP 主空间与合集、视频分 P（最高 256P）、相关推荐、评论与点赞/投币/收藏/三连。
- **轻量原生播放内核**
  - DASH 360P/480P 与番剧 PGC 播放、自动 CDN 优选、音频主时钟驱动的分级音画同步、非方像素（SAR/DAR）比例校正。
  - `0.5x ~ 2.0x` 变速不变调（`libsonic`）、分段 protobuf 弹幕、多轨字幕、雪碧图拖动预览。
  - 全屏三模式（适应 / 可纵向平移裁切 / 拉伸）、无 HUD 影院直写优化、播客与熄屏自动续播。
- **离线缓存**
  - 支持断点续传与 SQLite 元数据管理，单轨上限 1 GB（支持长视频），配额管理带滚动防误触与 4 秒两步确认，离线起播支持毫秒级 manifest+大小快检。
- **音频路由与防外放保护**
  - 蓝牙 A2DP 流畅缓冲（2048 帧合并写入 + 320 ms pacing）与 0 ms 断连监测。
  - **三层 Becoming-Noisy 防外放熔断**：蓝牙或有线耳机断开瞬间零写入自动暂停，并严格隔离扬声器与外设 `vctl` 音量槽位，杜绝静音状态下外放。
  - 全机型支持 Type-C 数字耳机（USB-Audio 声卡自动发现 + `44.1/48 kHz` 协商直连）；A6 Pro 严格走 `libtinyalsa` 路径，规避宿主 C++ HAL 跨 ABI 死机风险。

---

## 目录结构

```text
.
├── app_icon.png                 # 128x128 RGB 应用图标（518 bytes，打包必需）
├── manifest.template.json       # 应用元信息模板（version 由 CMake 自动同步至原生界面）
├── ui/                          # Falcon 前端薄壳（Vue 2 + QuickJS 20200705）
│   └── src/
│       ├── app.js               # $falcon.App 生命周期与 1:1 setViewPort 锁定
│       ├── app.json             # 页面映射 {"index": "pages/index/index.vue"}
│       ├── pages/index/index.vue# Canvas 渲染循环、智能顶部下拉避让（topGuard）与动作分发
│       └── utils/               # display.js（分辨率探测）、keyboard.js（系统输入法桥接）
├── native/                      # 原生核心源码（C11/C++，native/ 为 include 根）
│   ├── bridge/                  # QuickJS C 模块注册、分辨率探测、FramePool、生命周期、evdev 触摸
│   ├── player/                  # AVIO(HTTP/File)、解复用、H264 软解、音频路由/防外放、视口、弹幕/字幕
│   ├── ui_lvgl/                 # 动态布局度量、LVGL 9 页面框架、字体图集、手势与业务控制器
│   ├── bili_sdk/                # HTTP 连接池、WBI 签名、扫码鉴权、搜索历史、业务 API、离线缓存
│   ├── common/                  # json_lite、log_util、clamp
│   ├── tests/                   # 宿主 gcc 纯函数单元测试（HOST_TEST=1）
│   └── third_party/             # 静态库构建脚本与设备动态库链接脚本（*.so 不入库）
├── tools/                       # 预检、交叉编译、前端打包、.amr 封包/自检与真机部署脚本
│   ├── build_all.ps1            # Windows pwsh 7 一键构建总控
│   ├── build_so.sh              # WSL 交叉编译 .so + strip + 导出/白名单审计
│   ├── build_ui.ps1             # Windows Node 16 构建 app.js.bin
│   ├── pack_amr.py / check_pkg.py # .amr 打包与 probe / release 两级自检
│   ├── test_host.sh             # 宿主 C 单测入口（含 lv_conf 检查）
│   ├── deploy.sh / soak.sh / pull_logs.sh # 真机安装、抓屏、压测与日志采集
│   └── sym_whitelist.txt        # uClibc-ng 1.0.31 允许的外部未定义符号白名单
└── docs/                        # M0 探测报告与底层契约文档
```

---

## 三方依赖

| 类型 | 库 | 版本 | 链接方式 / 说明 |
| --- | --- | --- | --- |
| 静态链接 | `lvgl` | `v9.2.2` | `liblvgl.a`（配置见 `native/third_party/lvgl/lv_conf.h`） |
| 静态链接 | `ffmpeg` | `n7.1` | 裁剪构建：`h264,aac,mp3` 解码、`mov,flv,hls,mpegts,mp3` 解复用、`swscale/swresample`；禁网络协议 |
| 静态链接 | `libyuv` | `0.0.1985` | ARM NEON 加速 YUV ↔ BGRA/ARGB 转换与缩放 |
| 静态链接 | `libsonic` | `0.2.0` | 音频倍速不变调 |
| 静态链接 | `nanopb` | `0.4.9.3` | 仅 decoder，解析分段 protobuf 弹幕 |
| 动态复用设备库 | `curl` / `sqlite3` / `freetype` / `openssl` / `zlib` | 设备预装版本 | `--no-as-needed` 复用系统库，不静态打入包内 |

详细版本与 SHA256 锁定见 [`native/third_party/VERSIONS.md`](native/third_party/VERSIONS.md)。

---

## 构建、测试与部署

本项目按“**构建三界**”拆分构建环境，避免工具链版本不兼容：

| 环境 | 产物 / 职责 | 要求 |
| --- | --- | --- |
| **WSL2 (Linux)** | 编译 `out/libjsapi_bili_1001.so` + 宿主 C 单测 | `arm-rockchip830-linux-uclibcgnueabihf-gcc 8.3.0` + `uClibc-ng 1.0.31` sysroot + QuickJS `2020-07-05` 头文件（详见 [`tools/toolchain.lock.md`](tools/toolchain.lock.md)） |
| **Windows + Node 16** | 编译 `out/app.js.bin` | **必须为 Node 16.x**（`aiot-vue-cli@1.0.32` 依赖 `process.binding('http_parser')`，Node ≥22 会直接失败；支持通过 `NODE16_HOME` 指定） |
| **Windows + pwsh 7 + Python 3** | 总控串联、`.amr` 打包与自检 | **必须使用 `pwsh` 7**（勿用 PowerShell 5.1）；Python 仅使用标准库 |

### 常用命令

```powershell
# 1. 运行全量宿主 C 单元测试（WSL）
wsl -e bash -lc "cd /path/to/repo && ./tools/test_host.sh"

# 2. 运行打包工具 Python 测试
python -m pytest tools/tests -q

# 3. 仅编译 ARMv7 原生 .so（含导出符号与白名单审计）
wsl -e bash -lc "cd /path/to/repo && bash tools/build_so.sh"

# 4. 一键全量构建与打包（产出 out/bilipen_universal.amr 并执行 probe 自检）
pwsh -NoProfile -File tools/build_all.ps1

# 5. 发布级严格自检（校验 .so 体积预算、签名 cert 与 expect_atoms.txt）
python tools/check_pkg.py --mode release
```

### 真机安装与日志排查（ADB）

```bash
# 一键安装、启动、抓屏并归档日志（带设备互斥锁）
bash tools/deploy.sh all

# 手动安装启动（注意：miniapp_cli start 严禁追加 --page 参数，否则实例黑屏卡死）
adb push out/bilipen_universal.amr /tmp/b.amr
adb shell "miniapp_cli install /tmp/b.amr"
adb shell "miniapp_cli start 8000000000000020"

# 查看应用运行日志（/userdisk/bilipen/ 为应用持久化数据目录）
adb shell "tail -n 80 /userdisk/bilipen/debug.log"
```

### 最新构建与测试基线（`v1.0.6`）

| 项目 | 结果 |
| --- | --- |
| 原生动态库 `out/libjsapi_bili_1001.so` | `2,226,576 bytes`（~2.12 MB，预算上限 4 MB），ARMv7 编译 **0 警告** |
| 符号与依赖审计 | 唯一导出符号 `custom_init_jsapis`；200 个未定义动态符号 100% 命中 `tools/sym_whitelist.txt`；`NEEDED` 严格为 7 个系统库 |
| 前端产物 `out/app.js.bin` | `22,341 bytes`（外部模块仅 `bili,global`） |
| 发布包 `out/bilipen_universal.amr` | `1,146,613 bytes`，通过 `CHECK OK [probe]` 与 `CHECK OK [release]` |
| 自动化测试 | 宿主 C 单测 `36,813 checks, 0 failed`（含 `test_lv_conf`）；打包工具 `pytest` `4 passed` |

---

## 版本更新摘要

- **`v1.0.6`**：修复 A6 Pro 缓存视频无法全屏（智能 `topGuard` 滑动/点击区分、进出影院首帧重绘时序、离线起播毫秒级快检）；修复 A6 Pro 死机回退（恢复 `libasound.so.2` 门控并直连 Type-C USB-Audio 声卡支持 44.1/48 kHz 协商，收敛离线队列与 HTTP 连接池内存）；优化 A7p 蓝牙播放流畅度（2048 帧合并写 + 320 ms pacing）并新增 0 ms 断连检测 + 三层 Becoming-Noisy 防外放熔断与扬声器音量槽严格隔离。
- **`v1.0.5`**：6 个像素/字形热点文件局部 `-O2`、解码期预混 4px 圆角封面、无 HUD 影院跳过 UI 快照直写、HTTP 连接池与半开连接透明重试、21 位 Unicode 哈希字体图集、自适应帧率循环；在「我的」界面新增「关于」页面。
- **`v1.0.4`**：修复 A7 播至 ~3 分钟卡死、非 16:9 视频拉伸变形、A6 Pro 崩溃及登录会话/WBI 自动恢复；新增搜索双模式界面与持久化历史。
- **`v1.0.1 ~ v1.0.3`**：多机型动态布局与 `axs_ts` 触摸适配、A6 Pro 空 CA HTTPS 兜底、熄屏续播、全屏三模式（含可平移裁切）、解除离线缓存 30 分钟截断（单轨上限提升至 1 GB）及配额两步确认。

---

## 开发约束与延伸文档

- **uClibc 符号约束**：禁止使用 `strdup` / `strndup`；新增系统库符号须核对设备固件支持并登记进 `tools/sym_whitelist.txt`；`libjsapi_bili_1001.so` 仅导出 `custom_init_jsapis`。
- **分辨率与跨机型约束**：UI 与图标代码禁止硬编码分辨率常量；无 `libasound.so.2` 的 A6 Pro 严禁加载宿主 C++ `YAudioModule` / `YVolumeModule` / `YBluetoothModule`。
- **图标规范**：`app_icon.png` 为纯脚本生成的 128×128 RGB PNG（无第三方素材版权风险），必须存在于 `.amr` 包内且不计入 `cert`。
- **技术文档**（详见 [`docs/README.md`](docs/README.md)）：
  - [`docs/HANDOVER.md`](docs/HANDOVER.md) — 项目交接与维护手册（`v1.0.6` 全貌、版本演进与架构红线）
  - [`docs/PLAYBACK_PIPELINE.md`](docs/PLAYBACK_PIPELINE.md) — 端到端播放与渲染管线详解（AVIO、音画同步、蓝牙/Type-C 路由与防外放熔断）
  - [`docs/HANDOFF_M0_TO_M1.md`](docs/HANDOFF_M0_TO_M1.md) — QuickJS C 模块契约与跨机型固件逆向定案
  - [`docs/m0-probe-report.md`](docs/m0-probe-report.md) — Y09 实机硬件探针证据与多机型基线对照
  - [`tools/toolchain.lock.md`](tools/toolchain.lock.md) — 交叉工具链与宿主环境锁定清单
  - [`native/third_party/VERSIONS.md`](native/third_party/VERSIONS.md) — 三方依赖版本与校验值清单
