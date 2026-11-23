# 工具链与构建环境锁定表

> **用途**：T0.2 环境基线。所有值均为**本机实测**（2026-11-24 采集），不是上游文档抄录。
> **维护规则**：任何一项版本变化都必须同步 `tools/preflight.sh` / `tools/preflight.ps1` 的期望值，并重跑预检；C-45 要求依赖锁定到 tag/commit 并记录 hash（三方库锚点见 T0.6 的 `native/third_party/VERSIONS.md`）。
> 标注"实测差异"的行是 `PLAN.md` 假设与设备/工具链现实不一致的地方，已按实测修正脚本默认值，并在 `README.md` 记录偏离编号。

## 1. 交叉编译（WSL 侧，编 `.so`）

| 组件 | 锁定值 | 采集命令 | 备注 |
| --- | --- | --- | --- |
| 工具链根 `TC` | `/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf` | `ls $TC` | 与 PLAN 一致 |
| 交叉前缀 | `arm-rockchip830-linux-uclibcgnueabihf-` | `ls $TC/bin` | **实测差异 D-05**：PLAN 写 `arm-linux-gnueabihf-`，该前缀在本工具链中不存在 |
| gcc | `8.3.0` | `$TC/bin/${PREFIX}gcc -dumpversion` | C-03 锁定值，与 PLAN 一致 |
| gcc target | `arm-rockchip830-linux-uclibcgnueabihf` | `$TC/bin/${PREFIX}gcc -dumpmachine` |  |
| sysroot | `$TC/arm-rockchip830-linux-uclibcgnueabihf/sysroot` | `ls $SYSROOT/usr/include/stdio.h` | **实测差异 D-06**：PLAN 写 `$TC/target`，该布局是 `$CT_TARGET/sysroot`，无 `target/` 层 |
| uClibc-ng（sysroot） | `1.0.31` | `grep -m1 uClibc-ng $SYSROOT/usr/include/bits/uClibc_config.h` | C-02：只能用 1.0.31 已有符号 |
| uClibc（设备） | `1.0.43` | `adb pull /lib/libc.so.0` 后检索字符串 | C-02：设备侧更高版本，反向不兼容 |
| QuickJS | `2020-07-05`（`VERSION` 文件） | `cat /root/qjsb/VERSION` | C-03 / C-11 |
| QuickJS 字节码版本 | `BC_VERSION = 1`（未定义 `CONFIG_BIGNUM` → `BC_BASE_VERSION 1`） | `sed -n '33295,33301p' /root/qjsb/quickjs.c`；`grep CONFIG_BIGNUM /root/qjsb/Makefile`（第 51 行为空） | C-11：`bigNum=false` 的依据 |
| QuickJS 头目录 | `/root/qjsb`（含 `quickjs.h` + `quickjs-libc.h`） | `ls /root/qjsb/quickjs*.h` | 编 `.so` 时 `-I/root/qjsb` |
| cmake | `3.28.3` | `cmake --version` | CMakeLists 要求 ≥3.16 |
| make | `GNU Make 4.3` | `make --version` |  |
| python3（WSL） | `3.12.3` | `python3 -V` | 仅脚本辅助；打包在 Windows 侧 |
| adb（WSL） | `1.0.41 / 34.0.4-debian` | `adb version` | T0.9 部署脚本在 WSL 执行 |
| WSL 发行版 | `wslmanp`（Ubuntu 24.04 LTS，WSL2，root） | `wsl -l -v`；`cat /etc/os-release` |  |
| 内核 | `6.18.33.2-microsoft-standard-WSL2` | `uname -r` |  |

## 2. Windows 侧（编 `app.js.bin` + 打包）

| 组件 | 锁定值 | 采集命令 | 备注 |
| --- | --- | --- | --- |
| Node 16 安装位置 | `C:\tools\node16`（或 `$env:NODE16_HOME`） | `C:\tools\node16\node.exe -v` | **实测差异 D-04**：系统 PATH 上是 v24.22.1，不满足 C-25；Node 16 独立安装，脚本按 `NODE16_HOME → C:\tools\node16 → PATH` 顺序解析 |
| node | `16.20.2` | `node.exe -v` | C-25 硬约束 |
| npm | `8.19.4` | `npm.cmd -v` | 随 Node 16 |
| Python | `3.14.4` | `python -V` | 打包/自检仅标准库 |
| pytest | `9.2.0` | `python -m pytest --version` | `tools/tests` 用 |
| adb（Windows） | `1.0.41 / 37.0.1` | `adb version` | `C:\platform-tools\adb.exe` |
| npm registry | `https://registry.npmjs.org/` | `npm config get registry` | 可达；`aiot-vue-cli` 最新 `1.0.32` |

## 3. 真机（M0 起使用）

| 项 | 实测值 | 采集命令 | 备注 |
| --- | --- | --- | --- |
| 机型 | `Rockchip RV1106 for Y09 V10 Board` | `adb shell 'cat /proc/device-tree/model'` | 本机为 **Y09（基础款）**；Y09 Pro 尚未接入 |
| 系统 | Linux `5.10.160` / armv7l，单核 `nproc=1` | `adb shell 'uname -a; nproc'` | 与 C-01 一致 |
| 屏幕 raw fb | `/sys/class/graphics/fb0/virtual_size = 172,640`，`bits_per_pixel = 16` | `adb shell 'cat /sys/class/graphics/fb0/virtual_size'` | 旋转后逻辑应为 `640×172`（C-04 的 270° 软旋转，M0 由 T1.1 实测确认） |
| DRM | `card0`、`card0-DPI-1`、`renderD128` | `adb shell 'ls /sys/class/drm'` | 与 C-05 一致（无 overlay/cursor） |
| 分区 | `/dev/root` 974M **100% 满**；`/userdata` 235M（可用 56M）；`/tmp` tmpfs 45M（可用 32M）；`/userdisk` 26G（可用 20G） | `adb shell 'df -h / /userdata /tmp /userdisk'` | 与 C-08 一致：持久化只写 `/userdisk/bilipen/` |
| `miniapp_cli` | 支持 `install/uninstall/start/capture/captureFB/memoryApp/memoryUsageGC/dumpMemory/injectKey/setRenderConfig/startService` 等 | `adb shell 'miniapp_cli'` | T0.9 的 `install/start/capture/uninstall` 均可用；另有 `captureFB` 可抓 fbdev |
| 设备已有第三方库 | `/usr/lib/libcurl.so.4`、`libsqlite3.so.0`、`libfreetype.so.6`、`libcrypto.so.1.1`、`libssl.so.1.1`、`libz.so.1`；`/lib/libstdc++.so.6` | `adb shell 'for n in ...; do find /usr/lib /lib -name "$n"` | C-17：这 7 个库**必须动态链接**，禁静态打包 |
| 设备已有 `bili` 相关文件 | `/userdisk/bili/bili-daemon`（6.4 MB，2026-11-12）、`/userdisk/bili_*`、`/userdisk/bili_cache/*.mp4`、`/userdisk/lvgl` | `adb shell 'ls -la /userdisk'` | **T5.1 零副作用验收的对照基线**：本工程只写 `/userdisk/bilipen/`，不得触碰上述路径 |
| 已有 `.amr` 样例 | `/userdisk/8001791389478283.1_1_3-rv1106.amr`（第三方）、`9002000869905604-4.0.0.amr`（系统） | `adb shell 'ls /userdisk/*.amr'` | `appid` 形如 `800` 前缀 16 位十进制（C-20 佐证）；真实 `appid` 仍待 U-10 定案 |

## 4. 已知缺口（T0 阶段不阻塞，后续任务必须处理）

| 缺口 | 影响 | 处理任务 |
| --- | --- | --- |
| 工具链**不含** zlib / OpenSSL / curl / SQLite / FreeType 的头与库（`$SYSROOT` 只有 uClibc 与 `libstdc++`）；实测 `-lz -lcrypto` 链接失败 `cannot find -lz` | T0.3 空壳 `.so` 不能按 PLAN 原样链接 `-lz -lcrypto` | T0.3 先只链 `pthread/m/dl`；T0.6 从设备取 `.so` + 补头文件后接入（C-17 动态路径） |
| 无 Y09 Pro 真机 | M0 双机型判据无法全绿（C-15 单包双机型） | M0 前接入第二台 |
| WSL 无 `node`/`qjsc` 需求未定 | 前端字节码由 Windows Node 16 侧产出，不阻塞 | 无 |
