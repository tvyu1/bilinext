# 设备库的编译期头文件来源（T0.6）

本目录**只有头文件**（入库），不含任何二进制，也不编译这里对应的上游库——真机上已有运行库，
按 C-17 动态复用（见 `../device-libs/README.md`）。这里只解决「工具链 sysroot 不含这些头」的问题：
实测 `$TC/arm-rockchip830-linux-uclibcgnueabihf/sysroot/usr/include` 里没有 `zlib.h`、`openssl/`、
`curl/`、`sqlite3.h`、`freetype/`，直接 include 会失败。

## 目录

| 目录 | 内容 | 供 `#include` |
| --- | --- | --- |
| `curl/` | `include/curl/*.h`（含 `curlver.h`、`easy.h`、`multi.h` 等） | `<curl/curl.h>` |
| `sqlite3/` | `sqlite3.h`、`sqlite3ext.h`（amalgamation） | `<sqlite3.h>` |
| `freetype/` | `ft2build.h` + `freetype/**`（含 `freetype/config/ftconfig.h`、`ftmodule.h`，tarball 已自带，无需 configure） | `<ft2build.h>` + `FT_FREETYPE_H` |
| `openssl/` | `openssl/*.h`，其中 `opensslconf.h` 由 `./Configure linux-armv4` 生成（tarball 只有 `.in`） | `<openssl/ssl.h>`、`<openssl/evp.h>` |
| `zlib/` | `zlib.h`、`zconf.h` | `<zlib.h>` |

`native/CMakeLists.txt` 通过各 `*_IMPORTED` 目标的 `INTERFACE_INCLUDE_DIRECTORIES` 挂这些目录
（`curl`→`curl/`、`sqlite`→`sqlite3/`、`freetype`→`freetype/`、`crypto`/`ssl`→`openssl/`、`zlib`→`zlib/`）。

## 版本选择依据：按设备实测反查

| 库 | 设备实测版本 | 头文件来源 tag | commit(40) | tar sha256 |
| --- | --- | --- | --- | --- |
| curl | `libcurl/7.79.1` | `curl-7_79_1` | c7aef0a945f9b6fb6d3f91716a21dfe2f4ea635f | 370b11201349816287fb0ccc995e420277fbfcaf76206e309b3f60f0eda090c2 |
| sqlite3 | `3.39.2` | `version-3.39.2` | 202b2a7b54ea2dd13a8a5adfd75523abe4dcf17f | 87775784f8b22d0d0f1d7811870d39feaa7896319c7c20b849a4181c5a50609b |
| freetype | 2.10 系列（符号界定） | `VER-2-10-4` | 6a2b3e4007e794bfc6c91030d0ed987f925164a8 | 4d47fca95debf8eebde5d27e93181f05b4758701ab5ce3e7b3c54b937e8f0962 |
| openssl | `OpenSSL 1.1.1l  24 Aug 2021` | `OpenSSL_1_1_1l` | fb047ebc87b18bdc4cf9ddee9ee1f5ed93e56aff | 0b7a3e5e59c34827fe0c3a74b7ec8baef302b98fa80088d7f9153aa16fa76bd1 |
| zlib | `1.2.11` | `v1.2.11` | cacf7f1d4e3d44d871b605da3b647f07d718623f | c3e5e9fdd5004dcb542feda5ee4f0ff0744628baf8ed2dd5d66f8ca1197cb1a1 |

设备版本取证方式（只读）：

```bash
adb -s 7FC2800009702019 pull /usr/lib/libcurl.so.4 /tmp/
strings -a /tmp/libcurl.so.4 | grep -m1 '^libcurl/'      # libcurl/7.79.1
strings -a /tmp/libsqlite3.so.0 | grep -m1 -E '^3\.39'   # 3.39.2
strings -a /tmp/libcrypto.so.1.1 | grep -m1 '^OpenSSL 1' # OpenSSL 1.1.1l  24 Aug 2021
strings -a /tmp/libz.so.1 | grep -m1 -E '^1\.2\.11'      # 1.2.11
# freetype 不打印版本串，用 API 存在性界定：
nm -D --defined-only /tmp/libfreetype.so.6 | grep -c FT_Get_Color_Glyph_Layer   # 1 → 2.10 起
nm -D --defined-only /tmp/libfreetype.so.6 | grep -c FT_Get_Color_Glyph_Paint   # 0 → 未见 2.11 起 API
```

## 重建 / 校验

```bash
bash native/third_party/build_third_party.sh headers     # 只用头文件，几十秒（下载走缓存时更快）
```

该子命令会：下载并逐字节校验上表 tarball 的 sha256 → 解包到 `../src/` → 只拷贝头文件到本目录 →
对五套头文件逐个跑**交叉编译冒烟测试**（`gcc --sysroot=<sysroot> -I<headers> -fsyntax-only`），
任一失败立即以退出码 90 中止，避免「文件在但编不过」的假通过。
