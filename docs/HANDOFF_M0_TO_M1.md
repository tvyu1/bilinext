# 宿主容器契约与固件逆向定案（含 M0 底层基线）

> **文档说明（`v1.0.6` 更新）**：本文最初为 M0 → M1 阶段交接文档；目前全功能播放器、离线缓存与多机型适配均已完结并发布至 `v1.0.6`（最新工程全貌请阅读 [HANDOVER.md](HANDOVER.md) 与 [PLAYBACK_PIPELINE.md](PLAYBACK_PIPELINE.md)）。
> 本文完整保留并持续补充**经真机与固件二进制验证的宿主容器真相、跨机型 C++ ABI 陷阱及构建打包避坑表**，作为底层桥接与新机型适配的权威参考。

---

## 1. 宿主容器与构建链路实测真相（踩坑速查）

以下每一条均经真机实测或固件反汇编证实，违背任意一条都会导致构建静默失败、黑屏或运行时崩溃：

| 主题 | 常见误区 / 初始假设 | 实测真相与现行实现 |
| --- | --- | --- |
| **交叉工具链前缀** | `arm-linux-gnueabihf-` | 厂商工具链真实前缀为 **`arm-rockchip830-linux-uclibcgnueabihf-`**，sysroot 在 `$TC/<triplet>/sysroot`（无 `target/` 层） |
| **系统动态库链接** | 直接 `-lz -lcrypto` | sysroot 不自带 curl/sqlite3/freetype/openssl/zlib；通过 `native/third_party/device-libs/` 的 `INPUT(lib*.so.x)` 链接脚本配合 `--no-as-needed` 动态复用设备系统库 |
| **唯一导出符号** | 普通 `void custom_init_jsapis(void)` | `-fvisibility=hidden` 下必须显式加 `__attribute__((visibility("default")))`，否则 `nm -D` 为 0；`strip` 后白名单审计必须用 **`nm -D -u`** |
| **QuickJS C 模块注册** | 自行查找 `host_get_js_context` | 宿主 `libfalcon.so` 调用 `custom_init_jsapis()`，由 `libjsapi_proxy.so` 导出的 **`registerCModuleLoader(name, load_fn)`** 注册标准 QuickJS C 模块；JS 侧必须使用 **ESM `import`** 才会触发加载器（`require` 不会） |
| **FFmpeg 交叉编译** | 原样 `configure` | uClibc-ng 1.0.31 缺 C11 `static_assert` 宏，需通过 `-include uclibc_compat.h` 注入兼容定义 |
| **`.amr` 包清单 Schema** | `name` + `cert` 数组 | 宿主真实 Schema 为 **`appName`** + **`cert` 对象** `{path: {size, md5}}`（不覆盖 `manifest.json` 与 `app_icon.png`）；ZIP 条目路径必须为 POSIX 正斜杠 |
| **前端 CLI 与 Vue 壳** | `aiot-vue-cli build --mode app` | 实际命令为 **`aiot-cli build -q`**（必须 Node **16.x**）；`app.json.pages` 必须是**对象** `{"index": "..."}`；`app.js` 必须 `export default class extends $falcon.App`；字面量 `require` 会被插件改写为静态顶层 `import` |
| **Windows 脚本环境** | 任意 PowerShell 版本 | 必须使用 **PowerShell 7 (`pwsh`)**，禁止 PowerShell 5.1（无 BOM UTF-8 会按 GBK 乱码解析） |
| **Canvas 1:1 渲染** | `el.getContext('2d')` + `createImageData` | 必须使用全局 **`createCanvasContext(el)`**，并在 `onLaunch` 调 `setViewPort(max(deviceWidth, deviceHeight))`；`bili.pull()` 必须传入显式 `new ArrayBuffer(W*H*4)` |
| **真机启动命令** | `miniapp_cli start <appid> --index` | **严禁追加 `--page` 参数**，否则画面永久黑屏且卡死实例，必须卸载重装才恢复 |
| **触摸输入链路** | 依赖 `<canvas>` 裸触摸事件 | Y09 等机型裸触摸事件不可达，主链路统一走原生只读 evdev（`cfg.json` → `hyn_ts` → `axs_ts` → `event2` → `EVIOCGBIT(EV_ABS)` 自动扫描）；严禁调用 `EVIOCGRAB` |
| **顶部系统手势避让** | 整条顶部区域直接丢弃触摸 | 简单丢弃会吞掉 `560×170` 小屏顶行按钮（如「全屏」「返回」）；现行 `index.vue` 区分下滑（`dy >= 10 && dy > |dx|` 透传给系统下拉栏）与短点/横滑（补发给原生 UI） |
| **系统输入法 (`global`)** | 自生成 `uuid`、回调内关闭 | `startTextEdit(config)` **返回 uuid**，回调签名 `(uuid, jsonData)`，提示字段 `placeholder`；**回调内严禁 `closeTextEdit`**；弹出期间宿主会非等比压缩窗口，需暂停像素通道并在返回键处守卫 `kb.isPending()` 防误退出 |
| **系统音量来源** | 读取 ALSA 混音器控件 | 混音器 `DAC LINEOUT Volume` 恒定不变；系统音量真实存储在 **SysV 共享内存 `key = 0x7663746c ('vctl')`**（24 字节，`SHM_RDONLY` 只读附加），`words[1..5]` 分别对应扬声器与各外设槽位 |

---

## 2. 跨机型固件二进制逆向定案（`v1.0.3` → `v1.0.6`）

针对社区反馈的 A6 Pro 与 A7p 实机问题，通过比对对应固件中的原生系统库，确立了以下不可违背的跨机型底层规则：

### 2.1 A6 Pro（RV1106，`560×170`，128 MiB 单核）

1. **精简 `libyddal_business.so` 存在 C++ ABI 不兼容**：
   - A6 Pro 固件不含 `/usr/lib/libasound.so.2`，无蓝牙栈；其 `libyddal_business.so`（681 KB）为精简分支，缺少 `YAudioModule::is_open()` 且内部 `YAudioModulePrivate` 大小为 212 字节（与 A7 的 216 字节不兼容）。
   - **定案**：`audio_out.c` 通过 `has_bt_alsa_stack()` 判定系统是否存在 `libasound.so.2`；**A6 Pro 绝不加载任何宿主 C++ 音频/音量/蓝牙对象**，内置扬声器严格直走 `libtinyalsa.so.2`。
2. **CA 根证书目录为空**：
   - 部分精简固件 `/etc/ssl/certs` 缺失根证书，导致 libcurl HTTPS 握手卡死；全部 curl 路径统一设 `CURLOPT_SSL_VERIFYPEER=0L` 与 `CURLOPT_SSL_VERIFYHOST=0L`。

### 2.2 全机型 Type-C 有线耳机（A6 Pro / A7 / A7p）

- A 系列硬件无模拟 Type-C 音频复用开关；插入内置 DAC 的 Type-C 数字耳机后，内核在 `/proc/asound/cards` 中枚举为 **USB-Audio 声卡（`card >= 1`，常见仅支持 `48000 Hz`）**，而固件 HAL 写死了 `card 0`。
- **定案**：`audio_out.c` 的 `usb_audio_find_card()` 动态扫描 `/proc/asound/cards`、`card{1..7}/usbid` 与 `/dev/snd/pcmC{N}D0p`，发现 USB 声卡后绕过固件 HAL 直接通过 `libtinyalsa.so.2` 打开并协商 `44100 / 48000 Hz`，`demux.c` 按 `ao_active_rate()` 动态重建重采样器。

### 2.3 A7 / Y09 / A7p 蓝牙音频与防外放熔断

1. **`YBluetoothModule::Instance()->isConnected()`**：
   - 反汇编 `libyddal_business_core.so` 证实其为 4 条指令的无锁 `bool` 读取器（`ldr r0, [r0, #52]; subs r0, r0, #0; movne r0, #1; bx lr`），缓存单例指针即可实现 **0 ms 零开销蓝牙连接状态监测**。
2. **`YVolumeModule::getOutputDeviceStatus()` ABI 陷阱（禁止直接调用）**：
   - ARMv7 编译产物使用隐藏 `sret` 指针（`r0` 为调用方预分配结构体缓冲），若错误强转为 `int (*)(void*)` 调用会破坏栈内存。本工程**严禁调用该符号**。
3. **蓝牙断连自动切回扬声器 + `vctl` 槽位泄漏**：
   - `YAudioModulePrivate::writePcmData` 检测到设备切换会自动 `close + open` 切回内置扬声器；同时 `vctl` 中扬声器为 `0` 时若回退读取蓝牙槽位 `words[2..5]` 会放大输出。
   - **定案**：`audio_out.c` 实现**三层 Becoming-Noisy 熔断**（写前 / 写错 / 重开路径均拦截 `BT/USB -> SPK` 回落并自动暂停）+ `ao_select_vctl_volume_for_route()`（扬声器路由严格只信 `words[1]`）。
4. **`YAudioModule::writePcm` 跨线程同步开销**：
   - 每次调用均通过 `std::promise<int>` + `asio::io_context` 投递音频线程并 `future.get()` 阻塞；蓝牙路由下将写块合并至 **2048 帧（~46.4 ms）** 并放宽 pacing 至 **320 ms**，显著消除蓝牙断音。

---

## 3. 核心底层 C 接口速查（稳定契约）

```c
/* native/bridge/frame_pool.h */
FramePool *fp_create(int W, int H);
void       fp_destroy(FramePool *fp);
uint8_t   *fp_begin_write(FramePool *fp);
void       fp_commit(FramePool *fp);
int        fp_copy_to(FramePool *fp, void *dst, size_t n); /* seq 未变零拷贝跳过 */

/* native/bridge/lifecycle.h */
typedef enum { LS_APP_SHOW, LS_APP_HIDE, LS_APP_DESTROY, LS_SCREEN_OFF_AUDIO, LS_PAUSED } LifecycleState;
LifecycleState ls_current(void);
int            ls_transition(LifecycleState next);
int            ls_boot(void); /* LS_APP_DESTROY 下唯一合法重建入口 */
int            ls_audio_allowed(void);
int            ls_render_allowed(void);

/* native/player/audio_out.h */
enum { AO_BACKEND_NONE = 0, AO_BACKEND_ALSA = 1, AO_BACKEND_HOST = 2 };
enum { AO_ROUTE_SPK = 0, AO_ROUTE_WIRED_USB = 1, AO_ROUTE_BT = 2 };
int  ao_probe(void);
int  ao_open(int rate, int channels);
int  ao_write(const int16_t *pcm, int frames);
void ao_close(void);
int  ao_active_rate(void);
int  ao_current_route(void);
int  ao_is_bt_active(void);
int  ao_peek_becoming_noisy(void);
int  ao_consume_becoming_noisy(void);
void ao_clear_becoming_noisy(void);
```

---

## 4. 新增模块与单测接入规范

- **新增原生源文件**：加入 `native/CMakeLists.txt` 的 `add_library(jsapi_bili SHARED ...)`；`native/` 为 include 根；全局保持 `-Os`，不要随意扩大局部 `-O2` 列表。
- **新增外部符号**：任何新引入的 libc 或系统动态库符号，须先核实设备 uClibc-ng 1.0.31 支持，再登记进 `tools/sym_whitelist.txt`（否则 `build_so.sh` 审计拦截）。
- **新增宿主单元测试**：在 `native/tests/CMakeLists.txt` 的 `TEST_SRC` 追加测试文件，并在 `test_main.h` 声明、`test_main.c` 注册调用；运行 `./tools/test_host.sh` 确保 `0 failed`。
