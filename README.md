# 笔上哔哩（Y09 / Y09 Pro）工程根

本目录是**工程根**（`bilipen-y09/`），与仓库根（上一级目录，含 `PLAN.md` 与 `gang.txt`）分开：

| 层级 | 位置 | 内容 |
| --- | --- | --- |
| 仓库根 | `../` | 唯一事实源 `gang.txt`、实施计划 `PLAN.md`、本工程根 |
| 工程根 | 本目录 | 全部可构建产物与源码，见 PLAN.md §0.3 |

- 计划中所有相对路径均相对本目录（除非显式写出 `PLAN.md`）。
- 构建产物一律落 `out/`，不入版本库。
- 唯一上游规格：仓库根 `gang.txt`；执行口径：仓库根 `PLAN.md`。二者冲突时以 `gang.txt` 为准，并把偏差登记到 `PLAN.md` §10 风险登记册。

## 目录结构（对应 `gang.txt` §2.2 / PLAN.md §2.1）

| 目录 | 模块 | 归属里程碑 | 说明 |
| --- | --- | --- | --- |
| `ui/src/utils/` | 前端薄壳工具 | T0.4 / T1.2 | 探测、canvas、输入法、生命周期胶水 |
| `ui/src/pages/index/` | 前端薄壳首页 | T0.4 | `v-if="ready"` 后才建 1:1 `<canvas>`（C-13） |
| `native/bridge/` | 桥接层 | T0.3 / T1.x | 8 个 JSAPI 方法、帧池、触摸、生命周期状态机 |
| `native/ui_lvgl/` | LVGL 9 UI | T3.x / T4.x | 布局度量、页面、手势、抖动 |
| `native/player/` | 播放内核 | T1.6 / T2.x | 解复用、软解、音频主时钟、音画同步、弹幕 |
| `native/bili_sdk/` | B 站 SDK | T3.7 / T3.8 / T4.x | 鉴权、WBI、业务 API、直播、离线缓存 |
| `native/common/` | 公共工具 | T0.7 起 | `clamp.h`、后续 `json_lite`、日志 |
| `native/tests/` | 宿主单测 | T0.7 | 只测纯函数，不链接 LVGL / FFmpeg |
| `native/third_party/` | 三方依赖 | T0.6 | 每个依赖须有 tag + 40 位 commit + sha256 锚点 |
| `tools/` | 构建与打包 | T0.2 起 | 预检、`build_so.sh`、`pack_amr.py`、`check_pkg.py`、部署脚本 |
| `tools/tests/` | 打包逻辑测试 | T0.5 | `pytest`，必须用 `--root`/`--out` 隔离（不触碰真实工程根） |
| `out/` | 构建产物 | 全部 | `libjsapi_bili_1001.so`、`app.js.bin`、`bilipen_universal.amr`；已 gitignore |
| `docs/` | 实测与决策归档 | T1.7 / T5.x | [`m0-probe-report.md`](docs/m0-probe-report.md)（M0 已开始归档）、`acceptance-m4.md`、U 项决策记录 |

空目录用 `.gitkeep` 占位入库（`out/` 例外：已被 `.gitignore` 忽略，且不应跟踪）。目录里落了真实文件后，对应的 `.gitkeep` 应删除。

## 构建三界（C-26，不可混淆）

| 界 | 产物 | 环境 | 入口 |
| --- | --- | --- | --- |
| WSL | `out/libjsapi_bili_1001.so` | 厂商工具链 gcc 8.3.0 + uClibc 1.0.31 sysroot + QuickJS 头（C-03） | `tools/build_so.sh`（T0.3） |
| Windows + Node **16** | `out/app.js.bin` | `aiot-vue-cli`，Node ≠16 直接失败（C-25） | `tools/build_ui.ps1`（T0.4） |
| Windows + Python 3 | `out/bilipen_universal.amr` + 自检 | 仅标准库，禁第三方依赖 | `tools/pack_amr.py` / `tools/check_pkg.py`（T0.5） |

一键总控 `tools/build_all.ps1`（T0.8）串联三界，并在末尾强制跑 `check_pkg.py --mode probe`（C-27）。
真机侧：`tools/deploy.sh {install|start|shot|uninstall|all}`（T0.9，设备互斥锁 + 证据归档）与 `tools/pull_logs.sh`。

## `app_icon.png` 来源

- 128×128、8 bit、color type 2（RGB）、518 字节，由本项目自行生成（无第三方素材，无版权风险）。
- 配色取 B 站品牌色：底 `#0D0E12`（与 `manifest.json` / `app.json` 的 `backgroundColor` 一致）、圆角方块 `#FB7299`、播放三角 `#FFFFFF`。
- 生成方法（纯 Python 标准库，可原样复现；写入 `bilipen-y09/app_icon.png`）：

```python
import struct, zlib
W = H = 128
BG, PINK, WHITE = (0x0D, 0x0E, 0x12), (0xFB, 0x72, 0x99), (0xFF, 0xFF, 0xFF)
X0, Y0, X1, Y1, R = 8, 8, 120, 120, 26

def in_round_rect(x, y):
    if x < X0 or x > X1 or y < Y0 or y > Y1:
        return False
    cx = X0 + R if x < X0 + R else (X1 - R if x > X1 - R else x)
    cy = Y0 + R if y < Y0 + R else (Y1 - R if y > Y1 - R else y)
    return (x - cx) ** 2 + (y - cy) ** 2 <= R * R

def sign(ax, ay, bx, by, px, py):
    return (px - bx) * (ay - by) - (ax - bx) * (py - by)

def in_triangle(x, y):
    ax, ay, bx, by, cx, cy = 46, 36, 46, 92, 94, 64
    d1, d2, d3 = (sign(ax, ay, bx, by, x, y), sign(bx, by, cx, cy, x, y),
                  sign(cx, cy, ax, ay, x, y))
    return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))

raw = bytearray()
for y in range(H):
    raw.append(0)
    for x in range(W):
        raw += bytes(WHITE if in_triangle(x, y) else PINK if in_round_rect(x, y) else BG)

def chunk(t, d):
    c = t + d
    return struct.pack(">I", len(d)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

open("app_icon.png", "wb").write(
    b"\x89PNG\r\n\x1a\n"
    + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
    + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    + chunk(b"IEND", b""))
```

- 约束：`app_icon.png` 必须在包内存在（C-19 条目清单），且不参与 `cert`（C-20）。**禁止留空**，否则 T0.5 打包失败。
- 后续若换正式图标：保持 128×128 PNG、路径与文件名不变，并在本文件更新"来源"一行。

## 仓库约定

- `.gitignore` 覆盖 `out/`、`native/build/`、`native/build-host/`、`ui/node_modules/`、`ui/dist/`，以及 `*.o` / `*.so` / `*.amr` / `__pycache__/` / `.pytest_cache/`。
- `.gitattributes`：`.md` / `.py` / `.sh` 强制 LF，`.ps1` 强制 CRLF（shell 脚本在 WSL 执行，CRLF 会报 `\r` 错）。
- 提交粒度：一个任务一次提交，commit message 以任务 ID 开头（PLAN.md §0.1），如 `T0.1: 工程目录、图标与仓库约定`。
- 版本库：**采用仓库根的统一 `.git`**，本目录为子目录，不单独 `git init`（见 D-01）。

## 环境现状（T0.2 预检已全绿）

实测记录口径见 [`tools/toolchain.lock.md`](tools/toolchain.lock.md)，机器可核对口径为 `tools/preflight.sh`（WSL）与 `tools/preflight.ps1`（Windows）。

| 检查项 | 要求 | 实测 | 状态 |
| --- | --- | --- | --- |
| Node | **16.x**（C-25，Node ≥22 移除 `process.binding('http_parser')` 会崩） | `C:\tools\node16` → **v16.20.2** + npm 8.19.4（系统 PATH 上是 v24.22.1，脚本按 `NODE16_HOME`→`C:\tools\node16`→PATH 解析） | OK |
| WSL | 可达 + 厂商工具链 | `wslmanp`（Ubuntu 24.04，WSL2，root） | OK |
| 交叉工具链 | gcc 8.3.0 + uClibc-ng 1.0.31 sysroot | `/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf`，gcc **8.3.0**，sysroot `arm-rockchip830-linux-uclibcgnueabihf/sysroot` | OK |
| QuickJS 头 | 2020-07-05、`BC_VERSION=1`、无 BIGNUM | `/root/qjsb`（`quickjs.h` + `quickjs-libc.h`，`VERSION=2020-07-05`） | OK |
| CMake / make | ≥3.16 / 可用 | cmake **3.28.3**、make 4.3（WSL） | OK |
| Python | 3.x + pytest | 3.14.4 + pytest 9.2.0 | OK |
| adb | 随设备驱动提供 | Windows `C:\platform-tools\adb.exe` 与 WSL `/usr/bin/adb` 均可用；**在线设备 `7FC2800009702019`（Y09 / RV1106 V10 Board）** | OK |
| 三方库（zlib/OpenSSL/curl/SQLite/FreeType） | 动态复用设备库（C-17） | 工具链缺这些头与库；已用 `device-libs/pull_device_libs.sh` 从设备拉取 7 库 + 生成链接器脚本，头文件按设备实测版本取自上游（242 个 .h）；`readelf -d` 的 NEEDED 已含全部 7 个设备库 | OK |
| Y09 Pro 真机 | 双机型验收 | 仅 Y09 一台在位 | 按 D-31 改为"运行期动态适配 + 单机验收"，Pro 到手后同脚本复测 |

## 对计划的偏离与缺陷记录

> 按 PLAN.md §0.6，执行中发现的偏差不改 `gang.txt`；计划侧改动按 §11.1 登记变更记录，此处记录执行痕迹。

- **D-01 版本库归属**：T0.1 步骤 5 为 `cd bilipen-y09 && git init`（内嵌仓库）。因仓库根已有 `.git` 且需与 `PLAN.md` / `gang.txt` 同库追溯，改按 T0.1 失败退路的等价方案——**纳入根仓库，不单独 `git init`**。
- **D-02 目录计数预期值有误**：T0.1 步骤 1 的验证写"预期：输出 12"，但该命令是 `Get-ChildItem -Recurse -Directory | Measure-Object`，本机实跑为 **17**（中间层被计入）。12 实际是"计划列出的路径条数"。已把验证改为 17 并补"逐条 Test-Path 12 条路径"的强口径。
- **D-03 空目录无法入库**：Git 不跟踪空目录，故对 11 个空目录加 `.gitkeep`（`out/` 除外）。目录落真实文件后删除对应 `.gitkeep`。
- **D-04 Node 16 不在 PATH**：系统 PATH 上是 v24.22.1（不满足 C-25），Node 16.20.2 独立装在 `C:\tools\node16`。`preflight.ps1` / `build_ui.ps1` / `build_all.ps1` 统一按 `NODE16_HOME` → `C:\tools\node16` → PATH 解析，**不放宽 16.x 判定**（C-25 不松动）。
- **D-05 交叉前缀不符**：计划写 `arm-linux-gnueabihf-`，实际工具链前缀为 `arm-rockchip830-linux-uclibcgnueabihf-`（前者在工具链内不存在）。脚本改为 `TRIPLET` / `PREFIX` 变量并给默认值。
- **D-06 sysroot 路径不符**：计划写 `$TC/target`，实际布局为 `$TC/<triplet>/sysroot`（无 `target/` 层）。`preflight.sh` / `build_so.sh` 的 `SYSROOT` 默认值已按实测。
- **D-07 第三方库缺失**：工具链不提供 zlib / OpenSSL / curl / SQLite / FreeType（头与库都没有），计划 T0.3 的 `-lz -lcrypto` 在本环境**必然链接失败**。处置：T0.3 空壳只链 `pthread/m/dl`，这些库在 T0.6 按 C-17 走"设备动态库 + 补头文件"接入。
- **D-08 导出符号必须显式 default 可见性**：C-16 要求 `-fvisibility=hidden`，但 ELF version-script 无法把 hidden 符号提升为导出符号。实测按计划原文写 `void custom_init_jsapis(void)` 时 `nm -D --defined-only` 为 **0 个**，T0.3 判据必失败。已在 `native/bridge/bridge.c` 加 `__attribute__((visibility("default")))` 并注明"勿删"。
- **D-09 白名单校验须读动态符号表**：`nm -u` 读静态符号表，`strip --strip-unneeded` 后报 `no symbols` 并让脚本以非 0 退出。`tools/build_so.sh` 改用 `nm -D -u`（读动态符号表），并对空输入做了兜底。
- **D-10 宿主 manifest schema 与计划不同**：设备上一份可正常运行的第三方包（`/userdisk/8001791389478283.1_1_3-rv1106.amr`，"笔上抖音"）显示真实字段是 **`appName`**（不是 `name`）、**`cert` 是对象** `{路径: {size, md5}}`（不是数组）、`icon` 名可自定义、cert 不覆盖 `manifest.json` 与 icon。打包与自检已按此实现；该包同时证明宿主容忍"manifest 非首条 + 非 1980 时间戳"，本工程仍按 C-19 采用更严格的"manifest 首条 + 1980"。**最终以真机 install 结果为准（T0.9）**。
- **D-11 ZIP 内路径必须 POSIX**：Windows 上 `os.path.join("libs", x)` 会写进反斜杠条目名，导致自检报 `cert 不符`；已统一用 `"libs/" + name`。
- **D-12 测试骨架的增量**：`CHECK_EQ_INT` 失败时追加实际值 `(a=…, b=…)`、内部按 `long long` 比较；`native/tests/CMakeLists.txt` 增加 `CMAKE_C_STANDARD_REQUIRED ON`。判据文本不变。
- **D-13 打包来源解析**：T0.3 把 `.so` 放 `out/` 根、图标在工程根，而包内要求 `libs/` 前缀，`pack_amr.py` 做来源解析（`out/libs/*.so` → `out/*.so`；`out/app_icon.png` → 工程根 `app_icon.png`），两种布局都接受。
- **D-14 支持多 bundle**：宿主真实包含多个 `*.js.bin` 与多个 `libs/*.so`，打包改为全量收集（`app.js.bin` 排最前），自检要求"至少一个 `*.js.bin` + 至少一个 `libs/*.so`"。

- **D-15 `aiot-vue-cli` 的真实 CLI 与计划不同**：可执行名是 **`aiot-cli`**（不是 `aiot-vue-cli`），**没有 `--mode` 选项**；必须加 `-q` 才走 qjsc 产出 `app.js.bin`，产物目录是 `ui/.falcon_/`（不是 `ui/dist/`）。`npm run build` 已改为 `aiot-cli build -q`，`build_ui.ps1` 再把 `.falcon_/app.js.bin` 归一化复制到 `ui/dist/` 与 `out/`（约定路径不变）。
- **D-16 `src/app.json` 的 `pages` 必须是对象**：写成数组 `["pages/index/index"]` 时 CLI **静默丢页**——构建退出码 0 但页面代码没打进包（`App.__pages['0']` 指向未解析 external），真机必白屏。已改为 vendor 唯一用法 `{"index": "pages/index/index.vue"}`。
- **D-17 CLI 需要 `appid`**：`package.json` 缺 `appid` 时 CLI 打印 ERROR 后**退出码 0 且不出任何产物**（最危险的静默失败）。已补占位 `appid: 8000000000000020`、`quickjs: {version:"20200705", bigNum:false}`、`single-js-bundle: true`；`build_ui.ps1` 构建前先删旧产物，杜绝"复制上一轮旧包"的假成功。
- **D-18 `src/app.js` 必须是 `export default` 一个类**：`class App extends $falcon.App` + 四个生命周期钩子；调用式 `App({...})` 与 `falcon` 插件契约不符（`App.meta` 赋值与 `new __AppClazz()` 都会失败）。
- **D-19 `require('bili')` 字面量会被改写**：`falcon-vue` 插件的 `transformRequireToImport` 把字面量 `require` 改写成**顶层静态 import**（连注释里的也会改），加载期求值会让 `try/catch` 失效。已改为常量传参 `require(BILI_MODULE_NAME)`，实际产物中确认无 `from 'bili'`。
- **D-20 PowerShell 5.1 的两个坑**：①无 BOM 的 UTF-8 脚本会被按 GBK 误解码导致变量为空 → `build_ui.ps1` 存为 **UTF-8 with BOM**（勿去掉 BOM）；②`$ErrorActionPreference="Stop"` + `Write-Error` 会抛终止性错误（退出码 1），使后面的 `exit 2` 永远执行不到 → 失败路径统一 `Write-Host` + 显式 `exit`。

- **D-21 并发判据与锁设计矛盾**：`deploy.sh` 的设备锁设计是"等待最多 300 s 后串行执行"，因此两个并发 `deploy.sh shot` 会**先后都成功**；计划 T0.9 写的"只有一个成功、另一个打印 `FAIL 设备被占用`"与该设计矛盾。互斥性的正确验证是"持锁期间以短等待调用"：`DEPLOY_LOCK_WAIT=3`（新增可配置项，默认 300）→ 实测 `FAIL 设备被占用: 测试占用者`、退出码 3。
- **D-22 证据目录需毫秒精度**：秒级 UTC 命名在并发时会撞名并互相覆盖 `shot.png`；已改为 `date -u +%Y%m%dT%H%M%S%3NZ`。
- **D-23 `start` 的页名参数会把画面变黑（已修复）**：实测本机 `miniapp_cli start {appId} --{page}` **不能带页名**——带 `--index` 或 `--pages/index/index` 一律黑屏（PNG 约 0.9 KB 纯黑），且会把实例卡死，之后即使不带页名再 `start` 也仍黑，必须 `uninstall` 重装才恢复；**不带页名**的新装应用等待约 4 s 即正常渲染（校准帧可读，抓屏约 8 KB）。`tools/deploy.sh` 已改为默认不传页名（`DEPLOY_PAGE` 可显式覆盖），并在抓屏后按 PNG 体积判黑屏（<3 KB）自动重试一次、仍黑则提示"从设备桌面手动打开后再执行 `deploy.sh shot`"。
- **D-24 "Node 换 20 → 退出码 4"实测为 2**：`preflight.ps1` 也校验 Node 16，所以会在**预检阶段**先以退出码 2 拦下（`FAIL Node 16.x required (C-25)`），比"前端步骤失败 → 4"更早；`build_ui.ps1` 单独执行确实是退出码 2。计划该判据应按"任一步失败立即停止"理解。
- **D-25 FFmpeg 需要 uClibc 兼容头**：uClibc-ng 1.0.31 的 `<assert.h>` 不提供 C11 `static_assert` 宏（gcc 8.3 只有 `_Static_assert`），计划原样的 FFmpeg 裁剪 flag 会在 configure 阶段报 `Compiler lacks support for C11 static assertions` 直接失败。处置：`build_ffmpeg.sh` 在构建目录生成 6 行 `uclibc_compat.h` 并以 `-include` 注入，**裁剪 flag 一字未改**。
- **D-26 设备库需要链接器脚本**：CMake 3.28 在 `IMPORTED_NO_SONAME TRUE` 下生成 `-L<dir> -lcurl`，而设备只有 `libcurl.so.4`。`device-libs/<triplet>/` 里生成纯文本链接器脚本 `INPUT(libcurl.so.4)`（非副本、非符号链接），DT_NEEDED 仍为运行时名。
- **D-27 设备库要用 `--no-as-needed` 区间**：空壳无符号引用，默认 `--as-needed` 会把 7 个设备库的 NEEDED 全丢掉，无法验证 C-17；故设备库单独放在 `--no-as-needed` 区间链接，`pthread m dl` 不进该区间。
- **D-28 全链路只用 pwsh 7**：`build_all.ps1` 及其子脚本统一用 `pwsh` 调用，**禁止 `powershell` 5.1**（5.1 会把无 BOM 的 UTF-8 脚本按 GBK 解码，实测 `preflight.ps1` 在 5.1 下直接 `Missing closing '}'` 解析失败）。三个 `.ps1` 同时存为 UTF-8 with BOM 作为额外防御。
- **D-29 canvas 必须用 `createCanvasContext(el)`**：POSC 官方写法是全局函数 `createCanvasContext(this.$refs.canvas)`，`el.getContext('2d')` 只是后备；实测只调 `getContext('2d')` 拿到空上下文，**画面全黑、一条线都画不出来**（现象与"应用没起来"极像，容易误判为启动问题）。

- **D-30 1:1 需要 `setViewPort` + `$falcon.env`**：宿主的 px 会按 `(物理宽 / viewport)` 等比缩放，canvas 想 1:1 必须让 viewport 等于横屏逻辑宽；分辨率来源为官方字段 `$falcon.env.deviceWidth/deviceHeight`（**物理**分辨率，可能是竖屏原始值 172×640，取 `max` 作横屏逻辑宽 = 640）。`ui/src/app.js` 在 `onLaunch` 调 `setViewPort(max(dw,dh))`，`ui/src/utils/display.js` 按 native → `$falcon.env` → 视口 → 常量兜底四级探测，画面自报 `src=host-env` 即证明走的是动态探测而非写死值。
- **D-31 无 Y09 Pro 真机的验收口径**：本期只有 Y09 一台，**双机型比对改为"运行期动态探测 + 单机验证"**：分辨率、viewport、字号缩放的取值全部来自运行期（`$falcon.env` / 原生 `probeDisplay`），代码中不出现机型判断与写死像素；换 Pro 机型时无需改代码，只需在装好的机器上确认校准帧四边齐全且自报尺寸与物理屏一致。M0 门禁的"双机型"条目相应降级为"单机 + 动态适配机制生效"，待 Pro 到手后按同一脚本复测即可。
- **D-32 宿主 JSAPI 注册契约（实测反推，覆盖计划原稿的猜测）**：宿主 `libfalcon.so` 用 `dlsym("custom_init_jsapis")` 调用本包 `.so`（其字符串含 `custom_init_jsapis before/after`、`dlsym in custom_init_jsapis`；`cfg.json` 的 `debugger.dlopen_global=true` 佐证 RTLD_GLOBAL）。真正的注册函数是 `libjsapi_proxy.so` 导出的 **`registerCModuleLoader(const char *name, JSModuleDef *(*load_fn)(JSContext*, const char*))`**——标准 QuickJS C 模块模式（`JS_NewCModule` + `JS_AddModuleExportList` + `JS_SetModuleExport`）。计划原稿写的 `(ctx, module, JSCFunctionListEntry*, len)` 与 `host_get_js_context` 都**不存在**，已按实测改写；`libquickjs.so` 为 2020-07-05、导出 161 个 `JS_*`（`JS_FreeValue`/`JS_NewCFunction` 是头文件内联，实际符号为 `__JS_FreeValue`/`JS_NewCFunction2`）。
- **D-33 必须用 ESM `import` 才能触发 C 模块加载器**：T0.4 的 `require(BILI_MODULE_NAME)` 写法不会崩，但原生的 `module_load` 回调永远不被调用（`/userdisk/bilipen/debug.log` 里只有 `custom_init_jsapis`）。按 `gang.txt` §6.3 改为 `import bili from 'bili'` 后日志立刻出现 `module_load(bili)`；模块内同时导出**具名** `probeDisplay` 与 **`default` 对象**，两种导入写法都可用。
- **D-34 探测链实为四级**：`cfg.json`（`source=0`）→ `/dev/fb0` 的 `FBIOGET_VSCREENINFO`（`source=1`）→ `/sys/class/graphics/fb0/virtual_size`（`172,640`，物理值按 `dir` 旋转换算，仍记 `source=1`）→ 兜底（`source=3`）。Y09 实测命中第一级 `source=0`，未触发兜底；`probe.c` 中 `640/172` 字面量只出现在兜底分支（C-06）。
- **D-35 原生校准帧的绘制顺序是判据成败点**：`calib_frame.c` 必须"先画对角线/中心十字、最后画 1px 贴边红框"。若按 PLAN 示例顺序（先边框后图案），对角线端点会覆盖四角，令"首行/末行整条为红"的逐像素判据在四角失败。已修正并由 `native/tests/test_calib_frame.c`（65 条断言）回归。
- **D-36 JS 校准帧的两个细节**：①边框必须**贴边 1px**（`fillRect(0,0,W,1)` 等），用 `strokeRect(0.5,…)` 会因抗锯齿导致首末行不满红；②文字必须在边框**之前**画并把 `appid` 行上移——否则字母降部（`p`）会压到末行红边，实测只坏 4 个像素却让 `bottom=False`。
  处置：`audio_out.c` 仍以 tinyalsa 直出为产品路径（可出声、无残留句柄），并加**软件增益跟随**混音器控件 `DAC LINEOUT Volume`（0..30，实测读回 26 → gain 221/256）；若系统音量条改的正是该控件，增益会自动跟随。系统音量完全联动需走宿主/HAL（C++/vtable ABI），列为 U-05 的后续路径与 §10 风险。
- **D-37 帧池的两处细节**：`seq` 从 1 起（这样 `pull` 返回 0 只表示未 init，语义不歧义）；除 `fp_copy_count` 外补 `fp_skip_count`（去重命中次数）；并发单测改为"线程内累计违规、join 后再断言"，避免多线程写 `g_fail/g_total` 的数据竞争。
- **D-38 生命周期需要 `ls_boot()`**：状态机拆到 `native/bridge/lifecycle.c`，并新增 `ls_boot()` 作为**DESTROY 下唯一合法重建入口**（只允许 `bili.init` 调用）。否则"`APP_DESTROY` 之后任何迁移都非法"与"init 必须能建立状态"直接冲突。
- **D-39 M0 诊断设施**：原生加 `bili.debugLog(msg)`（宿主 console 不落盘，JS 异常只能靠它写进 `/userdisk/bilipen/debug.log`）；页面加 `_selfTestGating()`，每次启动做一次 `lifecycle(0)->pull(-3)->lifecycle(1)->pull` 自检并落日志。两者都标注 M4 前移除。
- **D-40 `createImageData` 可能返回空**：实测宿主该函数存在但产物无 `data`；退到 `getImageData(0,0,W,H)` 取容器又会得到全白画面（`data.set` 不生效）。最终改为**显式 `new ArrayBuffer(W*H*4)` + 懒取容器**双路径。
- **D-41 `bili.pull` 的入参必须是显式 ArrayBuffer**：不能依赖 `ctx.createImageData(...).data.buffer`。
- **D-42 自检与 `_tick` 必须共用同一块缓冲**：各自独立时，自检那次 `pull` 会消耗掉"唯一一次帧拷贝"，随后 `_tick` 因 `seq` 未变跳过拷贝 -> 缓冲全零 -> **画面全黑**（已实测踩到）。
- **D-43 触摸事件每次提交帧**：PLAN 原写法只在 `phase==2`（抬起）时 `fp_commit`，M0 需要实时看到落点，改为每次事件都重画校准帧 + 画十字 + 提交（多耗一次 440 KB 填充，M0 可接受）。
- **D-44 `touchStats` 诊断**：evdev 线程异步打开设备，启动瞬间读量程会得到 `(0,0)`；改为线程内填状态（1 打不开 / 2 取不到量程 / 3 运行中）+ `touchStats()` 返回 running/max/last 坐标。
- **D-45 hide 一次后触摸线程永久失效**：原实现 HIDE 时 `touch_stop()` 就再无人启动它；改为记 `g_touch_wanted`，SHOW 时自动重启（`[T1.4] lifecycle show 恢复触摸线程 rc=0`）。
- **D-46 A 路径不可用（U-02 判定）**：页面已绑裸触摸事件，但真机全程无 `feedTouch A(...)`，事件一律来自 evdev B 路径。**C-37 的顶部手势避让原在 A 路径 JS 侧，现已失效，必须在 T3.6 手势层用原生实现**。
- **D-47 注入式落点自检**：启动时调一次 `bili.feedTouch(screenW/2, screenH/2, 2)`，配合 `tools/check_edges.py --cross` 打印画面十字中心，可得**可复现的落点误差测量**（实测日志 `(307,61)` vs 画面 `(307,61)`，误差 **0 像素**）。
- **D-48 输入法接口形状以官方文档为准**：`posc-docs/docs/app/keyboard.md` 表明 `startTextEdit(config)` **返回 uuid**（不需要我们生成后塞进 config）、`textEditFinished` 回调是 **`(uuid, jsonData)` 两个参数**、占位字段叫 `placeholder`（计划写的 `hint` 仅作兼容别名）。`ui/src/utils/keyboard.js` 按文档实现，并保留计划要求的铁律：回调内不 `closeTextEdit`、只在 `editConfirmed===true` 采纳、`beforeDestroy` 调 `destroy()`。
- **D-49 输入法弹出会压掉 1:1**：实测弹输入法后宿主把应用窗口从 `640×172` 压到约 `280×164`（非等比），校准帧十字从 `(320,86)` 变到 `(140,82)`、四边各坏 1 像素。**1:1 判据只在无系统浮层时成立**；M2/M3 需在输入法期间暂停像素通道、关闭后按新 `$falcon.env` 重新 `init`（登记为 T3.5 的前置约束）。
- **D-50 音频只能走 tinyalsa，alsa-lib 的 `default` 打不开**：实测 `snd_pcm_open("default")` 失败——设备音频栈绕过 alsa-lib 的插件/配置层，直接 `pcm_open(card0,dev0,PCM_OUT)`（与 `libydhal_audio` 同路径）。`audio_out.c` 因此以 **tinyalsa 直出为首选后端**（dlopen `libtinyalsa.so.2`，无需头文件），并用 `pcm_get_rate/pcm_get_channels` **运行期自证 `pcm_config` 布局**（经典布局 layout=0 命中 44100/2ch）。
- **D-51 `pcm_writei` 成功时返回已写帧数**：本机实测返回 `4410`（= 传入 frames），不是 0；按"<0 才算失败"判定。宿主 `YAudioModule::writePcm` 是 C++ 成员函数（需构造实例、跨 ABI 风险高），仅做符号探测留证，不作产品路径。
- **D-52 系统音量条不作用于直出 PCM（已定案为已知限制）**：`/etc/asound.conf` 定义的播放链（`default → speaker → spk_softvol → plughw:1,0`，softvol 控件 `Master Playback Volume`）在本机**失效**——实测 `default/speaker/spk_softvol/plughw:1,0/hw:1,0` 全部 `snd_pcm_open rc=-2`（card 1 不存在），只有 `hw:0,0`/`plughw:0,0` 能开。系统音频由 HAL（`libydhal_audio`）直连 card0 并在**软件层**做音量（`yd_pcm_softvol_volume_set`），因此任何直写 `/dev/snd/pcmC0D0p` 的实现都拿不到系统音量。
- **D-53 系统音量的真实来源是 vctl 共享内存（据参考实现 `volume.go`）**：系统音量不在 ALSA 混音器上，而是存放在 **SysV 共享内存 `key=0x7663746c`（'vctl'，段长 24 字节）的偏移 +4 处（uint32，0..100）**。`audio_out.c` 已按此**只读附加**（`shmget(key,24,0)` + `shmat(..., SHM_RDONLY)`，绝不写系统状态，守 C-23），读到后作为**软件增益**施加到我们自己的 PCM（B 路与 A 路都生效），并暴露 `bili.systemVolume()` 供诊断。实测日志：`已只读附加 vctl 共享内存（shmid=5）`、`系统音量 = 70%`，随后按键实时变化 `13%→69%→61%→27%…`。
- **D-54 音频后端按用户定案改为 B 路（宿主 `YAudioModule::writePcm`）**：符号取自逆向语料库（softvideo 的 PLT），调用序列 `ctor → init → setRate(44100) → setChannels(2) → open → writePcm(data,bytes) → quickClose/uninit/dtor`，对象 512 字节留白（内部 pimpl 在 `this+0xB8`）。真机 `open 完成 44100Hz/2ch is_open=1`；tinyalsa 直出保留为回落路径（`ao_probe` 顺序：HOST → DIRECT → NONE）。
- **D-55 取消输入法会把应用关掉（已修）**：键盘处于弹出状态时按返回键，事件会同时到达页面，而 `bili.handleBack()` 在根页返回 `0` 导致 `$page.finish()` 直接退出应用。已在页面返回键处理里加守卫：`kb.isPending()` 为真时吞掉返回键（`[JS] back: 输入法会话进行中，吞掉返回键`）。
- **D-56 启动探针默认关闭**：自检音与输入法探针都改为**标记文件触发**（`/userdisk/bilipen/tone_on`、`/userdisk/bilipen/ime_on`），日常启动安静，需要取证时放文件即可复现。

## T0 门禁结果（2026-11-24 实测，`-Clean` 从零复跑）

| # | 判据（PLAN.md §2.3 T0 出口） | 命令 | 结果 |
| --- | --- | --- | --- |
| 1 | 干净环境一条命令产出安装包 | `pwsh -NoProfile -File tools/build_all.ps1 -Clean` | `BUILD OK  out/bilipen_universal.amr  4436 bytes`、退出码 **0**（预检 Windows/WSL → `.so` → `app.js.bin` → 打包 → probe 自检 全绿） |
| 2 | `check_pkg.py` 探针级自检通过 | 同上（末尾自动执行） | `CHECK OK [probe]` |
| 3 | `nm -D --defined-only` 仅 1 个导出 | `nm -D --defined-only out/libjsapi_bili_1001.so \| wc -l` | **1**（`custom_init_jsapis`） |
| 4 | `tools/test_host.sh` 通过 | `bash tools/test_host.sh` | `HOST TESTS: 6 checks, 0 failed`、退出码 0 |
| 5 | 打包逻辑测试 | `python -m pytest tools/tests -q` | `4 passed` |
| 6 | 两级检查生效（release 必须更严） | `python tools/check_pkg.py --mode release` | `FAIL so 体积越界 5276`、退出码 **4**（T0 空壳体积不足，符合预期） |

负向用例（均已实测）：`bridge.c` 语法错误 → 退出码 **3** 且不留新 `.amr`；`appid` 改坏 → 退出码 **6**；Node 换成 24 → 退出码 **2**（预检先拦）。
真机闭环（Y09 `7FC2800009702019`）：`install {"ret":0}` → `start {"ret":0}` → `capture {"ret":0}` → `uninstall {"ret":0}`，证据在 [`evidence/`](evidence)。

## 真机校准帧（T0 证据，Y09 `7FC2800009702019`）

![校准帧](evidence/20261124T171319436Z/shot.png)

判读要点（一张图同时证明三件事）：

| 观察点 | 含义 |
| --- | --- |
| 画面 640×172，四边红框**完整闭合** | canvas 与物理屏 1:1，无拉伸/裁切（C-13；viewport 已按 D-30 锁定） |
| 四角标记 左上红 / 右上绿 / 左下蓝 / 右下白 | 无旋转、无镜像，方向正确（对应 270° 软旋转后的横屏布局） |
| 画面自报 `640x172 src=host-env` | 分辨率来自运行期 `$falcon.env`（D-30），**不是写死值**；换 Pro 机型时该行会跟着变（C-06/C-15） |
| `appid 8000000000000020` | 画面确实由本工程的包渲染，而非设备上既有应用 |

复现：`bash tools/deploy.sh uninstall && bash tools/deploy.sh all` → 末尾 `SHOT OK <n> bytes`（黑屏时脚本会自动重试并给出提示，见 D-23）。

## 当前进度

- [x] T0.1 仓库与目录初始化（本文件、`.gitignore`、`.gitattributes`、`app_icon.png`、`manifest.template.json`、12 个目录）
- [x] T0.2 环境基线与干净构建预检（`tools/preflight.sh`、`tools/preflight.ps1`、`tools/toolchain.lock.md`）
- [x] T0.3 原生构建与符号隔离（产物 5276 B、导出符号恰 1 个）
- [x] T0.4 前端薄壳骨架与 Node 16 守卫（`aiot-vue-cli@1.0.32` 锁版 + lock 入库；`out/app.js.bin` 2845 B、`BC_VERSION=1`；负向 Node 24 → 退出码 2）
- [x] T0.5 打包与两级防呆自检（`4 passed`；真实根 `PACK OK` → `CHECK OK [probe]` → release 仅体积失败）
- [x] T0.6 三方依赖引入与裁剪（FFmpeg 7.1 `decoders=[aac h264 mp3]`、`protocols=[]`；lvgl/libyuv/libsonic/nanopb 静态库；设备 7 库动态接入；`VERSIONS.md` 15 行 40 位 commit）
- [x] T0.7 宿主测试骨架（`HOST TESTS: 6 checks, 0 failed`）
- [x] T0.8 一键构建总控（`build_all.ps1 -Clean` 一条命令产出 `out/bilipen_universal.amr` 4436 B、退出码 0；负向 3/2/6 全部命中）
- [x] T0.9 真机部署与抓屏脚本（`tools/deploy.sh` / `pull_logs.sh` / `device_lock.sh`；真机 `install`/`start`/`capture` 全 `ret=0`，**抓屏已能自动产出校准帧**（见下节），卸载后设备复原；启动参数坑见 D-23）

## M0 进度

- [x] T1.1 probeDisplay 三级探测链（
ative/common/json_lite.*、
ative/bridge/probe.*、ridge.c 注册 QuickJS C 模块；真机日志 probeDisplay -> {"w":640,"h":172,"bpp":16,"dir":270,"source":0}，画面 src=native bili=ok）
- [x] T1.2 动态 1:1 canvas 与红框校准帧（`native/bridge/calib_frame.*` + `ui/src/utils/display.js` 的 `probe()`；真机逐像素四边全 True、`65 checks, 0 failed`）
- [x] T1.3 像素通道：多缓冲帧池 + 原生 seq 去重（`frame_pool.*` / `lifecycle.*` + `bili.init/lifecycle/pull`；真机原生帧上屏、四边 True、`PULL_COPY` 静置不增长、`pull@HIDE=-3`；`129 checks, 0 failed`）
- [x] T1.4 触摸 A/B 路径与 evdev 兜底（**A 不可用 / B 可用**；落点误差 0 像素、线程 hide 退出 show 恢复、`EVIOCGRAB` 零命中；`149 checks, 0 failed`）
- [x] T1.5 系统输入法联通（`global` 模块可用；三条路径均不闪退，`ime_result` 两态取到；新增返回键守卫 D-55，探针默认关闭 D-56）
- [x] T1.6 音频通路判定（**定案 B 路**：宿主 `YAudioModule::writePcm`，`is_open=1`；系统音量经 **vctl 共享内存只读 + 软件增益**联动，用户确认正常；tinyalsa 直出为回落；耳机路由本期不做）
- [x] T1.7 稳定性与帧率基线（soak 5 轮：线程差 ≤1、VmRSS 极差 720 KB；帧耗时 `n=400 p50=0 p95=0 p99=1`；音频延迟留到 M1，见报告 §8.3）

