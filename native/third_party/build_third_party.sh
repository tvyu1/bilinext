#!/usr/bin/env bash
# T0.6 三方依赖引入与裁剪：一键在 WSL 内按固定 commit 拉源码、校验 sha256、交叉编译静态库。
# 追溯：C-02（不引入 uClibc 1.0.43-only 符号）、C-07（FFmpeg 软解）、C-17（设备库动态复用）、
#       C-18（裁剪与体积预算）、C-44（FFmpeg 禁 network/protocol）、C-45（依赖版本锁定）。
#
# 用法（任意 cwd 均可）：
#   bash native/third_party/build_third_party.sh              # 全量：静态库 + 设备库头文件 + FFmpeg
#   bash native/third_party/build_third_party.sh libs         # 只编 4 个快库（LVGL/libyuv/libsonic/nanopb）
#   bash native/third_party/build_third_party.sh headers      # 只补设备库编译期头文件
#   bash native/third_party/build_third_party.sh ffmpeg       # 只编 FFMpeg（耗时最长，5~25 分钟）
#   SKIP_FFMPEG=1 bash ...                                    # 全量但跳过 FFmpeg
#   FORCE_DL=1 bash ...                                       # 忽略本地缓存重新下载
#
# 幂等：tarball 已存在且 sha256 命中 → 跳过下载；源码树已解包（.extract-ok）→ 跳过解包；
#       静态库已存在 → 跳过编译（FORCE_BUILD=1 可强制重编）。
# 目录约定（全部在本脚本所在目录下，均已 .gitignore）：
#   dl/<pkg>.tar.*      源码 tarball 缓存          src/<pkg>/       解包后的源码树
#   tp-build/           cmake 构建树 + 工具链文件   *-build/         各库产物（.a）
set -euo pipefail

TP="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"        # native/third_party
PROJ="$(cd "$TP/../.." && pwd)"                            # 工程根（bilipen-y09）
DL="$TP/dl"
SRC="$TP/src"
WKB="$TP/tp-build"
JOBS="${JOBS:-$(nproc)}"

TC="${TC:-/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf}"
TRIPLET="${TRIPLET:-arm-rockchip830-linux-uclibcgnueabihf}"
PREFIX="${PREFIX:-${TRIPLET}-}"
SYSROOT="${SYSROOT:-$TC/$TRIPLET/sysroot}"
CC="$TC/bin/${PREFIX}gcc"
CXX="$TC/bin/${PREFIX}g++"
AR="$TC/bin/${PREFIX}ar"
CROSS_CFLAGS="-Os -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC -ffunction-sections -fdata-sections"

MODE="${1:-all}"
step()  { echo; echo "=============================================================="; echo "== $*"; echo "=============================================================="; }
info()  { echo "   -> $*"; }
die()   { echo "FAIL $*" >&2; exit 90; }

# ---------------------------------------------------------------- 0. 环境
step "0/9 环境检查"
[ -x "$CC" ] || die "工具链缺失：$CC（C-03，见 PLAN 附录工具链路径）"
[ -f "$SYSROOT/usr/include/stdio.h" ] || die "sysroot 缺失：$SYSROOT（C-02）"
command -v cmake >/dev/null || die "cmake 缺失（需要 >= 3.16，实测 3.28.3）"
command -v make  >/dev/null || die "make 缺失"
command -v sha256sum >/dev/null || die "sha256sum 缺失"
command -v unzip >/dev/null || command -v python3 >/dev/null || die "unzip 或 python3 缺失（解 sqlite amalgamation zip 需要）"
info "工程根 : $PROJ"
info "三方目录: $TP"
info "工具链 : $CC"
info "sysroot: $SYSROOT"
"$CC" --version | head -1
cmake --version | head -1
info "并行度 : $JOBS"
mkdir -p "$DL" "$SRC" "$WKB"

# ---------------------------------------------------------------- 下载/解包
# fetch <文件名> <url> <sha256>
fetch() {
    local f="$1" url="$2" sha="$3" dst="$DL/$1"
    if [ -f "$dst" ] && [ "${FORCE_DL:-0}" != "1" ]; then
        if echo "$sha  $dst" | sha256sum -c - >/dev/null 2>&1; then
            info "命中缓存 $f（sha256 校验通过）"; return 0
        fi
        echo "   !! $f 已存在但 sha256 不匹配，重新下载"; rm -f "$dst"
    fi
    info "下载 $f  <- $url"
    curl -sSL --fail --retry 3 --retry-delay 2 -m 900 -o "$dst.part" "$url" \
        || die "下载失败：$url（检查 WSL 代理 https_proxy）"
    mv "$dst.part" "$dst"
    if ! echo "$sha  $dst" | sha256sum -c - >/dev/null 2>&1; then
        echo "   期望 sha256: $sha" >&2
        echo "   实际 sha256: $(sha256sum "$dst" | cut -d' ' -f1)" >&2
        die "sha256 校验失败：$f（上游 tarball 被重打包？确认后更新本脚本与 VERSIONS.md）"
    fi
    info "sha256 OK  $f  $sha"
}

# extract <目标目录名> <tarball 文件名> [zip]
extract() {
    local d="$1" f="$2" kind="${3:-tar}" out="$SRC/$1"
    if [ -f "$out/.extract-ok" ]; then info "源码树已就绪 $1（跳过解包）"; return 0; fi
    info "解包 $f -> src/$1"
    rm -rf "$out"; mkdir -p "$out"
    case "$kind" in
        zip) unzip -q "$DL/$f" -d "$out.tmp" && cp -a "$out.tmp"/*/. "$out"/ && rm -rf "$out.tmp" ;;
        *)   tar -xf "$DL/$f" -C "$out" --strip-components=1 ;;
    esac
    touch "$out/.extract-ok"
}

toolchain_file() {
    local tf="$WKB/toolchain-arm-uclibc.cmake"
    cat > "$tf" <<EOF
# 由 build_third_party.sh 生成，勿手改。
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER   "$CC")
set(CMAKE_CXX_COMPILER "$CXX")
set(CMAKE_SYSROOT      "$SYSROOT")
set(CMAKE_FIND_ROOT_PATH "$SYSROOT")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_C_FLAGS_INIT   "$CROSS_CFLAGS")
set(CMAKE_CXX_FLAGS_INIT "$CROSS_CFLAGS -fno-exceptions -fno-rtti")
EOF
    echo "$tf"
}

have_lib() { [ -f "$1" ] && [ "${FORCE_BUILD:-0}" != "1" ]; }

# ---------------------------------------------------------------- 1. 下载源码
step "1/9 下载/校验三方源码 tarball（固定 commit，sha256 见 VERSIONS.md）"
# 自建库（5 个）
fetch ffmpeg-7.1.tar.xz \
      https://ffmpeg.org/releases/ffmpeg-7.1.tar.xz \
      40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6
fetch lvgl-9.2.2.tar.gz \
      https://codeload.github.com/lvgl/lvgl/tar.gz/7f07a129e8d77f4984fff8e623fd5be18ff42e74 \
      8a5e30223fd5b08cdeccb060f45b37a29868d6b1fdfc5bdbdf0dd89aaefb5a0e
fetch libyuv.tar.gz \
      https://codeload.github.com/lemenkov/libyuv/tar.gz/0ec9f68d82634f6f3414aaaf780e03f9edf002b3 \
      71732fc1e48a20537fb6b5d2549d39f7af24a688fda52037e15e8317931301c4
fetch sonic-0.2.0.tar.gz \
      https://codeload.github.com/waywardgeek/sonic/tar.gz/60eeb064f62a106069d2ce148fabd724f9df9780 \
      8d271bc6a87ad6da8bf3d86b1688840de66aa26575e23a593d00c7e94ee209d2
fetch nanopb-0.4.9.3.tar.gz \
      https://codeload.github.com/nanopb/nanopb/tar.gz/93550bb52a6216a7396d0a168a42b3a88223d811 \
      2d771b0090c09b88ae09d61e1ebd9a947d8415142ffe97379348c08dce7724b6
# 设备库的编译期头文件来源（版本按设备实测：curl 7.79.1 / sqlite 3.39.2 / freetype 2.10.x /
# OpenSSL 1.1.1l / zlib 1.2.11，见 headers/SOURCES.md）
fetch curl-7.79.1.tar.gz \
      https://curl.se/download/curl-7.79.1.tar.gz \
      370b11201349816287fb0ccc995e420277fbfcaf76206e309b3f60f0eda090c2
fetch sqlite-amalgamation-3390200.zip \
      https://www.sqlite.org/2022/sqlite-amalgamation-3390200.zip \
      87775784f8b22d0d0f1d7811870d39feaa7896319c7c20b849a4181c5a50609b
fetch freetype-2.10.4.tar.gz \
      https://codeload.github.com/freetype/freetype/tar.gz/VER-2-10-4 \
      4d47fca95debf8eebde5d27e93181f05b4758701ab5ce3e7b3c54b937e8f0962
fetch openssl-1.1.1l.tar.gz \
      https://github.com/openssl/openssl/releases/download/OpenSSL_1_1_1l/openssl-1.1.1l.tar.gz \
      0b7a3e5e59c34827fe0c3a74b7ec8baef302b98fa80088d7f9153aa16fa76bd1
fetch zlib-1.2.11.tar.gz \
      https://www.zlib.net/fossils/zlib-1.2.11.tar.gz \
      c3e5e9fdd5004dcb542feda5ee4f0ff0744628baf8ed2dd5d66f8ca1197cb1a1

step "2/9 解包源码树"
extract ffmpeg-7.1            ffmpeg-7.1.tar.xz
extract lvgl-9.2.2            lvgl-9.2.2.tar.gz
extract libyuv-0ec9f68        libyuv.tar.gz
extract sonic-0.2.0           sonic-0.2.0.tar.gz
extract nanopb-0.4.9.3        nanopb-0.4.9.3.tar.gz
extract curl-7.79.1           curl-7.79.1.tar.gz
extract sqlite-amalgamation-3390200 sqlite-amalgamation-3390200.zip zip
extract freetype-2.10.4       freetype-2.10.4.tar.gz
extract openssl-1.1.1l        openssl-1.1.1l.tar.gz
extract zlib-1.2.11           zlib-1.2.11.tar.gz

# ---------------------------------------------------------------- 3. LVGL 9
build_lvgl() {
    step "3/9 LVGL 9.2.2 -> liblvgl.a"
    local out="$TP/lvgl-build/liblvgl.a"
    if have_lib "$out"; then info "已存在 $(stat -c%s "$out") bytes，跳过（FORCE_BUILD=1 强制重编）"; return 0; fi
    local tf; tf="$(toolchain_file)"
    local cfg_extra=()
    # T4.6 会落地 native/third_party/lvgl/lv_conf.h；存在则自动改用该配置重建。
    if [ -f "$TP/lvgl/lv_conf.h" ]; then
        info "检测到 lv_conf.h（T4.6），使用 LV_CONF_PATH 构建"
        cfg_extra+=("-DLV_CONF_PATH=$TP/lvgl/lv_conf.h" "-DLV_CONF_INCLUDE_SIMPLE=OFF")
    else
        info "未提供 lv_conf.h（T4.6 才落地），按 LV_CONF_SKIP=ON 用上游默认配置构建"
        cfg_extra+=("-DLV_CONF_SKIP=ON")
    fi
    cmake -S "$SRC/lvgl-9.2.2" -B "$WKB/lvgl" \
        -DCMAKE_TOOLCHAIN_FILE="$tf" -DCMAKE_BUILD_TYPE=MinSizeRel \
        -DBUILD_SHARED_LIBS=OFF \
        -DLV_CONF_BUILD_DISABLE_EXAMPLES=ON \
        -DLV_CONF_BUILD_DISABLE_DEMOS=ON \
        -DLV_CONF_BUILD_DISABLE_THORVG_INTERNAL=ON \
        "${cfg_extra[@]}" > "$WKB/lvgl-configure.log" 2>&1 \
        || { tail -30 "$WKB/lvgl-configure.log"; die "LVGL configure 失败"; }
    cmake --build "$WKB/lvgl" -j"$JOBS" > "$WKB/lvgl-build.log" 2>&1 \
        || { tail -40 "$WKB/lvgl-build.log"; die "LVGL 编译失败"; }
    # LVGL 自己在 CMake 里设了 ARCHIVE_OUTPUT_DIRECTORY=lib，产物在 <build>/lib/liblvgl.a，
    # 不同 tag 可能变；按名字查找避免硬编码。
    local art; art="$(find "$WKB/lvgl" -name 'liblvgl.a' -type f | head -1)"
    [ -n "$art" ] || { tail -20 "$WKB/lvgl-build.log"; die "LVGL 未找到 liblvgl.a"; }
    mkdir -p "$TP/lvgl-build"
    cp "$art" "$out"
    info "产出 $out  $(stat -c%s "$out") bytes"
}

# ---------------------------------------------------------------- 4. libyuv
build_libyuv() {
    step "4/9 libyuv（0ec9f68d，LIBYUV_VERSION 1985）-> libyuv.a"
    local out="$TP/libyuv-build/libyuv.a"
    if have_lib "$out"; then info "已存在 $(stat -c%s "$out") bytes，跳过"; return 0; fi
    local tf; tf="$(toolchain_file)"
    cmake -S "$SRC/libyuv-0ec9f68" -B "$WKB/libyuv" \
        -DCMAKE_TOOLCHAIN_FILE="$tf" -DCMAKE_BUILD_TYPE=MinSizeRel \
        -DUNIT_TEST=OFF -DLIBYUV_DISABLE_JPEG=ON -DLIBYUV_DISABLE_ASM=OFF \
        > "$WKB/libyuv-configure.log" 2>&1 \
        || { tail -30 "$WKB/libyuv-configure.log"; die "libyuv configure 失败"; }
    cmake --build "$WKB/libyuv" --target yuv -j"$JOBS" > "$WKB/libyuv-build.log" 2>&1 \
        || { tail -40 "$WKB/libyuv-build.log"; die "libyuv 编译失败"; }
    local art; art="$(find "$WKB/libyuv" -name 'libyuv.a' -type f | head -1)"
    [ -n "$art" ] || { tail -20 "$WKB/libyuv-build.log"; die "libyuv 未找到 libyuv.a"; }
    mkdir -p "$TP/libyuv-build"
    cp "$art" "$out"
    info "产出 $out  $(stat -c%s "$out") bytes"
}

# ---------------------------------------------------------------- 5. libsonic
build_libsonic() {
    step "5/9 libsonic（release-0.2.0）-> libsonic.a"
    local out="$TP/libsonic-build/libsonic.a"
    if have_lib "$out"; then info "已存在 $(stat -c%s "$out") bytes，跳过"; return 0; fi
    local b="$WKB/libsonic"; mkdir -p "$b" "$TP/libsonic-build"
    "$CC" --sysroot="$SYSROOT" $CROSS_CFLAGS -I"$SRC/sonic-0.2.0" \
        -c "$SRC/sonic-0.2.0/sonic.c" -o "$b/sonic.o"
    "$AR" rcs "$out" "$b/sonic.o"
    info "产出 $out  $(stat -c%s "$out") bytes（仅 sonic.c；main.c/wave.c 是命令行工具，不入库）"
}

# ---------------------------------------------------------------- 6. nanopb
build_nanopb() {
    step "6/9 nanopb（0.4.9.3，仅 decoder）-> libnanopb.a"
    local out="$TP/nanopb-build/libnanopb.a"
    if have_lib "$out"; then info "已存在 $(stat -c%s "$out") bytes，跳过"; return 0; fi
    local b="$WKB/nanopb"; mkdir -p "$b" "$TP/nanopb-build"
    "$CC" --sysroot="$SYSROOT" $CROSS_CFLAGS -I"$SRC/nanopb-0.4.9.3" \
        -c "$SRC/nanopb-0.4.9.3/pb_common.c" -o "$b/pb_common.o"
    "$CC" --sysroot="$SYSROOT" $CROSS_CFLAGS -I"$SRC/nanopb-0.4.9.3" \
        -c "$SRC/nanopb-0.4.9.3/pb_decode.c" -o "$b/pb_decode.o"
    "$AR" rcs "$out" "$b/pb_common.o" "$b/pb_decode.o"
    info "产出 $out  $(stat -c%s "$out") bytes（pb_encode.c 按 PLAN「仅 decoder」不入库）"
}

# ---------------------------------------------------------------- 7. 设备库头文件
build_headers() {
    step "7/9 设备库编译期头文件（curl/sqlite3/freetype/openssl/zlib）"
    local H="$TP/headers"
    mkdir -p "$H/curl" "$H/sqlite3" "$H/freetype" "$H/openssl" "$H/zlib"

    # curl 7.79.1：只要 include/curl/*.h
    cp -a "$SRC/curl-7.79.1/include/." "$H/curl/"
    info "curl    : $(ls "$H/curl/curl" | wc -l) 个头文件（curlver.h: $(grep -o 'LIBCURL_VERSION "[^"]*"' "$H/curl/curl/curlver.h" | head -1)）"

    # sqlite3 3.39.2：amalgamation 的 sqlite3.h / sqlite3ext.h
    cp -a "$SRC/sqlite-amalgamation-3390200/sqlite3.h" \
          "$SRC/sqlite-amalgamation-3390200/sqlite3ext.h" "$H/sqlite3/"
    info "sqlite3 : sqlite3.h $(grep -oE 'SQLITE_VERSION +"[^"]*"' "$H/sqlite3/sqlite3.h" | head -1)"

    # freetype 2.10.4：ft2build.h + freetype/**
    cp -a "$SRC/freetype-2.10.4/include/." "$H/freetype/"
    info "freetype: $(find "$H/freetype" -name '*.h' | wc -l) 个头文件（ft2build.h + freetype/config）"

    # zlib 1.2.11
    cp -a "$SRC/zlib-1.2.11/zlib.h" "$SRC/zlib-1.2.11/zconf.h" "$H/zlib/"
    info "zlib    : zlib.h $(grep -o 'ZLIB_VERSION "[^"]*"' "$H/zlib/zlib.h" | head -1) + zconf.h"

    # OpenSSL 1.1.1l：`opensslconf.h` 在 tarball 里只有 `.in`，由 make 目标生成（GENERATED_MANDATORY）；
    # 只生成这几个头（不编译任何 .c、不安装）。实测：仅跑 Configure 不会产出 opensslconf.h。
    if [ ! -f "$SRC/openssl-1.1.1l/include/openssl/opensslconf.h" ]; then
        info "OpenSSL : Configure linux-armv4 + 仅生成 GENERATED_MANDATORY 头（不编译库）"
        ( cd "$SRC/openssl-1.1.1l" && ./Configure linux-armv4 no-shared no-tests no-async \
            > "$WKB/openssl-configure.log" 2>&1 \
          && make include/openssl/opensslconf.h include/crypto/bn_conf.h include/crypto/dso_conf.h \
            >> "$WKB/openssl-configure.log" 2>&1 ) \
            || { tail -20 "$WKB/openssl-configure.log"; die "OpenSSL 生成 opensslconf.h 失败"; }
    fi
    rm -rf "$H/openssl/openssl" "$H/openssl/crypto"
    cp -a "$SRC/openssl-1.1.1l/include/openssl" "$H/openssl/"
    # 少数公开头会引用 include/crypto 下的生成头，一并带上（纯头文件，几 KB）。
    [ -d "$SRC/openssl-1.1.1l/include/crypto" ] && cp -a "$SRC/openssl-1.1.1l/include/crypto" "$H/openssl/"
    info "openssl : $(ls "$H/openssl/openssl"/*.h | wc -l) 个头文件（含 make 生成的 opensslconf.h）"

    # ---- 头文件冒烟测试：用交叉编译器逐个 include，确保"能编译"而不只是"文件在" ----
    step "7.5/9 头文件交叉编译冒烟测试"
    local t="$WKB/hdr-smoke"; mkdir -p "$t"
    cat > "$t/curl.c"   <<'EOF'
#include <curl/curl.h>
int main(void){ CURL *c = curl_easy_init(); if(c) curl_easy_cleanup(c); return 0; }
EOF
    cat > "$t/sqlite3.c" <<'EOF'
#include <sqlite3.h>
int main(void){ sqlite3 *db = 0; sqlite3_open(":memory:", &db); sqlite3_close(db); return 0; }
EOF
    cat > "$t/freetype.c" <<'EOF'
#include <ft2build.h>
#include FT_FREETYPE_H
int main(void){ FT_Library lib; return FT_Init_FreeType(&lib); }
EOF
    cat > "$t/zlib.c"   <<'EOF'
#include <zlib.h>
int main(void){ return (int)zlibVersion()[0]; }
EOF
    cat > "$t/openssl.c" <<'EOF'
#include <openssl/ssl.h>
#include <openssl/evp.h>
int main(void){ SSL_library_init(); return (int)(EVP_sha256() != 0); }
EOF
    local rc=0
    smoke() { # <名字> <include 目录...>
        local n="$1"; shift
        local incs=(); for i in "$@"; do incs+=("-I$i"); done
        if "$CC" --sysroot="$SYSROOT" "${incs[@]}" -fsyntax-only "$t/$n.c" 2>"$t/$n.err"; then
            echo "   OK   $n 头文件可交叉编译"
        else
            echo "   FAIL $n 头文件编译失败："; sed -n '1,8p' "$t/$n.err"; rc=1
        fi
    }
    smoke curl     "$H/curl"
    smoke sqlite3  "$H/sqlite3"
    smoke freetype "$H/freetype"
    smoke zlib     "$H/zlib"
    smoke openssl  "$H/openssl"
    [ "$rc" -eq 0 ] || die "设备库头文件冒烟测试失败（见上）"
    info "五套头文件全部通过交叉编译冒烟测试"
}

# ---------------------------------------------------------------- 8. FFmpeg
build_ffmpeg() {
    step "8/9 FFmpeg 7.1（裁剪）—— 委托 ffmpeg/build_ffmpeg.sh"
    bash "$TP/ffmpeg/build_ffmpeg.sh"
}

# ---------------------------------------------------------------- 9. 汇总
summary() {
    step "9/9 产物汇总（.a 与设备库）"
    local f
    for f in "$TP/lvgl-build/liblvgl.a" "$TP/libyuv-build/libyuv.a" \
             "$TP/libsonic-build/libsonic.a" "$TP/nanopb-build/libnanopb.a" \
             "$TP/ffmpeg-build/lib/libavcodec.a" "$TP/ffmpeg-build/lib/libavformat.a" \
             "$TP/ffmpeg-build/lib/libavutil.a" "$TP/ffmpeg-build/lib/libswscale.a"; do
        if [ -f "$f" ]; then printf '   %-52s %10s bytes\n' "${f#$TP/}" "$(stat -c%s "$f")"
        else                      printf '   %-52s %s\n' "${f#$TP/}" "(缺失)"; fi
    done
    local d="$TP/device-libs/$TRIPLET"
    if [ -d "$d" ]; then
        echo "   设备动态库（供链接期，由 tools/../device-libs 脚本从真机拉取，不入库）:"
        ls -la "$d" | sed 's/^/     /'
    else
        echo "   设备动态库目录尚未采集：$d（见 device-libs/README.md）"
    fi
    echo
    # ---- VERSIONS.md 自检（禁用占位/浮动写法；commit 必须 40 位十六进制）----
    step "9.5/9 VERSIONS.md 自检（C-45 / 审计缺陷 15）"
    local V="$TP/VERSIONS.md"
    local bad
    bad="$(grep -nE 'latest|[0-9]+\.x' "$V" || true)"
    if [ -n "$bad" ]; then
        echo "   FAIL VERSIONS.md 出现占位/浮动写法："; echo "$bad"; return 1
    fi
    echo "   OK   无占位/浮动写法"
    local n_ok=0 n_bad=0 c
    while IFS= read -r c; do
        [ -z "$c" ] && continue
        if printf '%s' "$c" | grep -qE '^[0-9a-f]{40}$'; then
            n_ok=$((n_ok + 1))
        else
            n_bad=$((n_bad + 1)); echo "   FAIL commit 非 40 位十六进制：$c"
        fi
    done < <(awk -F'|' '/^\|/{gsub(/^ +| +$/,"",$4); if ($4 ~ /^[0-9a-fA-F]{2,}$/) print $4}' "$V")
    echo "   OK   commit 列：合法 $n_ok 行 / 非法 $n_bad 行"
    [ "$n_ok" -ge 5 ] || { echo "   FAIL commit 行数过少（应至少 5 个自建库）"; return 1; }
    [ "$n_bad" -eq 0 ] || return 1
    echo
    echo "BUILD THIRD_PARTY OK"
}

case "$MODE" in
    libs)    build_lvgl; build_libyuv; build_libsonic; build_nanopb; summary ;;
    headers) build_headers; summary ;;
    ffmpeg)  build_ffmpeg; summary ;;
    all)     build_lvgl; build_libyuv; build_libsonic; build_nanopb; build_headers
             if [ "${SKIP_FFMPEG:-0}" = "1" ]; then step "8/9 FFmpeg 已按 SKIP_FFMPEG=1 跳过"; else build_ffmpeg; fi
             summary ;;
    *)       die "未知模式 '$MODE'（可用：all | libs | headers | ffmpeg）" ;;
esac
