# 文档导航（`docs/`）

本目录收录 **笔上哔哩（BiliPen / `bilipen-y09`）** 的工程交接指南、播放管线架构说明、宿主底层契约与真机硬件实测报告。当前全部文档已按 **`v1.0.6`** 基线整理并消除历史死链。

## 推荐阅读顺序

| 文档 | 定位 | 适用读者 |
| --- | --- | --- |
| [../README.md](../README.md) | 项目总览、核心特性、构建三界与快速上手命令 | 所有读者 / 首次接触仓库 |
| [HANDOVER.md](HANDOVER.md) | **项目交接与维护手册（`v1.0.6`）**：模块结构、版本演进、架构红线、已知限制与待办 | 接手开发 / Code Review |
| [PLAYBACK_PIPELINE.md](PLAYBACK_PIPELINE.md) | **端到端播放与渲染管线详解（`v1.0.6`）**：取流、AVIO、音画同步、蓝牙/Type-C 音频与防外放熔断、LVGL+Canvas 无撕裂合成 | 播放器 / 音视频 / 性能优化开发 |
| [HANDOFF_M0_TO_M1.md](HANDOFF_M0_TO_M1.md) | **宿主容器契约与固件逆向定案**：QuickJS C 模块加载机制、A6 Pro / A7p 跨机型 C++ ABI 红线、踩坑实录 | 底层桥接 / 新机型适配开发 |
| [m0-probe-report.md](m0-probe-report.md) | **真机硬件探测与基线报告**：Y09 实测证据（1:1 校准、evdev 触摸、输入法、vctl 音量、soak 压测）与多机型演进对照 | 硬件排障 / 真机验收 |

## 其他构建锁定文档

- [`../tools/toolchain.lock.md`](../tools/toolchain.lock.md) — 交叉编译工具链、Node 16 与宿主环境锁定口径
- [`../native/third_party/VERSIONS.md`](../native/third_party/VERSIONS.md) — 静态三方库与设备动态库版本及 SHA256 清单
