# 三方依赖版本锁定（T0.6）

追溯：**C-17**（动态复用设备库，禁止静态打包）、**C-18**（FFmpeg 裁剪与体积预算）、**C-44**（FFmpeg 禁 network/protocol）、**C-45**（依赖版本锁定）、**C-02**（不引入 uClibc 1.0.43-only 符号）。

工具链：`/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf`（`arm-rockchip830-linux-uclibcgnueabihf-` 前缀，gcc 8.3.0，uClibc-ng 1.0.31 sysroot）。
复现入口：`bash native/third_party/build_third_party.sh`（下载 → sha256 校验 → 解包 → 交叉编译 → 头文件冒烟测试 → 汇总）。

## 1. 依赖总表（六列）

| 库 | tag | commit(40) | 源码 tar sha256 | 编译配置摘要 | 链接方式 |
| --- | --- | --- | --- | --- | --- |
| lvgl | v9.2.2 | 7f07a129e8d77f4984fff8e623fd5be18ff42e74 | 8a5e30223fd5b08cdeccb060f45b37a29868d6b1fdfc5bdbdf0dd89aaefb5a0e | `LV_CONF_SKIP=ON`（T4.6 落地 `lv_conf.h` 后自动切 `LV_CONF_PATH`）；关 examples/demos/thorvg；`-Os -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC`；`BUILD_SHARED_LIBS=OFF` | 静态 `liblvgl.a` |
| ffmpeg | n7.1 | b08d7969c550a804a59511c7b83f2dd8cc0499b8 | 40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6 | 见 `ffmpeg/build_ffmpeg.sh`：`--disable-everything --disable-autodetect --disable-network --disable-protocols --disable-hwaccels --disable-encoders --disable-muxers --disable-filters --disable-doc --disable-programs --disable-avdevice --disable-postproc --enable-pic --enable-small --enable-decoder=h264,aac,mp3 --enable-parser=h264,aac,mpegaudio --enable-demuxer=mov,flv,hls,mpegts,mp3 --enable-swscale`；`--target-os=linux --arch=arm --cpu=cortex-a7 --enable-cross-compile` | 静态 `libavcodec.a` `libavformat.a` `libavutil.a` `libswscale.a` |
| libyuv | 0.0.1985（注 ①） | 0ec9f68d82634f6f3414aaaf780e03f9edf002b3 | 71732fc1e48a20537fb6b5d2549d39f7af24a688fda52037e15e8317931301c4 | 仅 I420/NV12 ↔ ARGB 系列（`UNIT_TEST=OFF`、`LIBYUV_DISABLE_JPEG=ON`、NEON 开启） | 静态 `libyuv.a` |
| libsonic | release-0.2.0 | 60eeb064f62a106069d2ce148fabd724f9df9780 | 8d271bc6a87ad6da8bf3d86b1688840de66aa26575e23a593d00c7e94ee209d2 | 全量 `sonic.c`（`main.c`/`wave.c` 是命令行工具，不入库） | 静态 `libsonic.a` |
| nanopb | nanopb-0.4.9.3 | 93550bb52a6216a7396d0a168a42b3a88223d811 | 2d771b0090c09b88ae09d61e1ebd9a947d8415142ffe97379348c08dce7724b6 | 仅 decoder（`pb_common.c` + `pb_decode.c`；`pb_encode.c` 不入库） | 静态 `libnanopb.a` |
| curl | 设备提供 | — | — | 动态 `libcurl.so.4`（设备实测 7.79.1） | 动态 |
| sqlite3 | 设备提供 | — | — | 动态 `libsqlite3.so.0`（设备实测 3.39.2） | 动态 |
| freetype | 设备提供 | — | — | 动态 `libfreetype.so.6`（设备实测与 2.10 系列一致，见注 ②） | 动态 |
| openssl | 设备提供 | — | — | 动态 `libcrypto.so.1.1` + `libssl.so.1.1`（设备实测 1.1.1l） | 动态 |
| zlib | 设备提供 | — | — | 动态 `libz.so.1`（设备实测 1.2.11） | 动态 |

注 ①：libyuv 上游**不发布 git tag**（tag 数为 0，已用 `info/refs` 广告核实）。表内 `0.0.1985` 取自该 commit 的 `include/libyuv/version.h` 中 `LIBYUV_VERSION 1985`，是上游自带的版本号而非浮动别名；真正的锁定锚点是 40 位 commit + sha256。
注 ②：freetype 版本由设备库导出符号界定：`FT_Get_Color_Glyph_Layer`（2.10 起）存在，`FT_Get_Color_Glyph_Paint`、`FT_Get_Transform`（2.11 起）缺失 → 设备运行库属 2.10 系列，故编译期头文件取 2.10.4。

设备动态库本身：由 `native/third_party/device-libs/pull_device_libs.sh` 用 `adb pull` 从真机 `7FC2800009702019` 采集到 `device-libs/<triplet>/`，**`.gitignore` 已忽略 `*.so`，不入库**（详见 `device-libs/README.md`）。

## 2. 设备库的编译期头文件来源（只取头文件，不编译这些库）

| 库 | tag | commit(40) | 源码 tar sha256 | 用途 | 取用范围 |
| --- | --- | --- | --- | --- | --- |
| curl | curl-7_79_1 | c7aef0a945f9b6fb6d3f91716a21dfe2f4ea635f | 370b11201349816287fb0ccc995e420277fbfcaf76206e309b3f60f0eda090c2 | `#include <curl/curl.h>` | `include/curl/*.h` |
| sqlite3 | version-3.39.2 | 202b2a7b54ea2dd13a8a5adfd75523abe4dcf17f | 87775784f8b22d0d0f1d7811870d39feaa7896319c7c20b849a4181c5a50609b | `#include <sqlite3.h>` | `sqlite3.h` + `sqlite3ext.h`（amalgamation） |
| freetype | VER-2-10-4 | 6a2b3e4007e794bfc6c91030d0ed987f925164a8 | 4d47fca95debf8eebde5d27e93181f05b4758701ab5ce3e7b3c54b937e8f0962 | `#include <ft2build.h>` + `FT_FREETYPE_H` | `include/`（`ft2build.h` + `freetype/`） |
| openssl | OpenSSL_1_1_1l | fb047ebc87b18bdc4cf9ddee9ee1f5ed93e56aff | 0b7a3e5e59c34827fe0c3a74b7ec8baef302b98fa80088d7f9153aa16fa76bd1 | `#include <openssl/ssl.h>`、`<openssl/evp.h>` | `include/openssl/*.h`（`opensslconf.h` 由 `Configure linux-armv4` 生成，不编译） |
| zlib | v1.2.11 | cacf7f1d4e3d44d871b605da3b647f07d718623f | c3e5e9fdd5004dcb542feda5ee4f0ff0744628baf8ed2dd5d66f8ca1197cb1a1 | `#include <zlib.h>` | `zlib.h` + `zconf.h` |

版本选择依据：**按设备实测版本反查上游**，避免头文件与真机运行库 ABI 漂移。设备版本字符串取证：
`strings libcurl.so.4 | grep '^libcurl/'` → `libcurl/7.79.1`；`libsqlite3.so.0` → `3.39.2`；`libcrypto.so.1.1`/`libssl.so.1.1` → `OpenSSL 1.1.1l  24 Aug 2021`；`libz.so.1` → `1.2.11`。
头文件落地位置：`native/third_party/headers/{curl,sqlite3,freetype,openssl,zlib}`（**入库**，只有头文件，无二进制）。`build_third_party.sh headers` 末尾对五套头文件逐个做交叉编译冒烟测试，任一失败即退出码 90。

## 3. commit 与 sha256 是怎么得到的（可复核）

- **commit**：不经 `git` 命令，直接读 GitHub 智能 HTTP 的 ref 广告
  `curl -sS 'https://github.com/<org>/<repo>/info/refs?service=git-upload-pack'`
  取 `refs/tags/<tag>^{}`（附注标签取解引用后的 commit，`^{}` 行）；libyuv 无 tag，取其 `refs/heads/main` 的历史 commit。
  FFmpeg 官方在 ffmpeg.org 发布 stable tar（sha256 由发布页给出口径，亦可 `sha256sum` 复核），commit 由 `info/refs` 的 `refs/tags/n7.1^{}` 取得。
- **sha256**：全部由本机对**实际下载的 tar** 计算并写死在本文件与 `build_third_party.sh`（脚本内联同一份常量，下载后逐字节校验，不匹配立刻失败）。
- 上游 tarball 若被重打包（codeload 归档不承诺字节永久不变），脚本会打印「期望/实际 sha256」并退出码 90；届时确认后同步更新本表与脚本常量即可，不改变 commit。

## 4. 依赖缺失时的降级策略（T0 门禁不受影响）

`native/CMakeLists.txt` 对**每个**依赖都用 `if(EXISTS <产物路径>)` 判空，依赖缺失时：
不创建该 `IMPORTED` 目标、不参与链接，只打印一行 `--   依赖缺失 [静态|设备动态] <名字> <- <路径> → 跳过`，然后继续配置与构建。

因此：

| 机器状态 | `bash tools/build_so.sh` | 导出符号 | `readelf -d` NEEDED |
| --- | --- | --- | --- |
| 干净机器（无 `*-build/`、无 `device-libs/`） | **成功**（空壳，T0 门禁通过） | 恰 1 个 `custom_init_jsapis` | 仅 `libc.so.0` |
| 只 pull 了设备库（本次实测过） | 成功 | 恰 1 个 | `libcurl.so.4` `libsqlite3.so.0` `libfreetype.so.6` `libcrypto.so.1.1` `libssl.so.1.1` `libz.so.1` `libc.so.0` |
| 全量跑过 `build_third_party.sh` + `pull_device_libs.sh` | 成功 | 恰 1 个 | 同上（静态库无引用符号，`--gc-sections` 不拉入任何目标文件） |

降级是**显式提示**而不是静默：缺依赖时 CMake 汇总打印 `三方依赖缺失而跳过： ...` 并注明补齐命令，避免到 T1 才发现漏拉库。
空壳阶段没有任何代码引用三方符号，因此 `--as-needed` 会把设备库的 `DT_NEEDED` 丢掉；`native/CMakeLists.txt` 对设备动态库单独用 `-Wl,--push-state,--no-as-needed ... -Wl,--pop-state` 强制保留 NEEDED，让「依赖确实接进来了」在 `readelf` 上可验证，同时系统库 `pthread m dl` 仍走默认策略（不引入多余 NEEDED）。

## 5. 体积记录（C-18，本阶段只记录不判定）

| 项 | 值 |
| --- | --- |
| `du -b out/libjsapi_bili_1001.so`（T0 空壳，strip 后） | **5276 bytes** |
| C-18 预算 | 2~4 MB（M4 发布门禁，T0 空壳不适用） |
| 静态库合计（未引用，不进包） | 见 `build_third_party.sh` 末尾汇总 |

T0 空壳不含任何业务代码，5276 B 只说明「依赖基座接入后不额外膨胀」；真正的体积基线在 T1 起有实际引用后再测。

## 6. 自检命令

> 注意：本节刻意不写那两种浮动写法的字面形态——否则本文件会被自己的检查命中（已踩过）。
> 该检查放在 `build_third_party.sh` 的汇总阶段自动执行：它读本文件，报告是否出现
> 「上游最新指针」类别名、或「数字 + 通配次版本」类写法，并校验主表 commit 列全部为 40 位十六进制。

```bash
bash native/third_party/build_third_party.sh libs     # 末尾会跑 VERSIONS.md 自检并打印结果
# 依赖接入的证据
readelf -d out/libjsapi_bili_1001.so | grep NEEDED
nm -D --defined-only out/libjsapi_bili_1001.so | wc -l     # 必须为 1
```
