#!/usr/bin/env bash
# T0.6：FFmpeg 7.1 交叉编译（裁剪版）。在 WSL 内执行，路径不依赖 cwd。
# 追溯：C-02（不引入 uClibc 1.0.43-only 符号）、C-07（软解）、C-18（裁剪范围）、C-44（禁 network/protocol）。
#
# 裁剪目标（PLAN.md T0.6 步骤 3，逐字对齐）：
#   --disable-everything --disable-autodetect --disable-network --disable-protocols
#   --disable-hwaccels --disable-encoders --disable-muxers --disable-filters
#   --disable-doc --disable-programs --disable-avdevice --disable-postproc
#   --enable-pic --enable-small
#   --enable-decoder=h264,aac,mp3 --enable-parser=h264,aac,mpegaudio
#   --enable-demuxer=mov,flv,hls,mpegts,mp3 --enable-swscale
#
# 自检（本脚本强制断言，失败退出码 6/7）：
#   Enabled decoders 恰为 `aac h264 mp3`；Enabled protocols 为空。
#   证据取自 configure 生成的 ffbuild/config.mak（权威），不依赖安装后的程序（--disable-programs 不产出 ffmpeg 程序）。
#
# 用法：bash native/third_party/ffmpeg/build_ffmpeg.sh          # 配置+编译+安装+自检
#       bash native/third_party/ffmpeg/build_ffmpeg.sh --clean  # 先删 build 目录
set -euo pipefail

TP="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"     # native/third_party
PROJ="$(cd "$TP/../.." && pwd)"                            # 工程根

TC="${TC:-/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf}"
TRIPLET="${TRIPLET:-arm-rockchip830-linux-uclibcgnueabihf}"
PREFIX="${PREFIX:-${TRIPLET}-}"
SYSROOT="${SYSROOT:-$TC/$TRIPLET/sysroot}"

FF_VER="${FF_VER:-7.1}"
SRC="$TP/src/ffmpeg-$FF_VER"
BUILD="$TP/ffmpeg-build"
# 安装前缀刻意等于构建目录：PLAN T0.6 步骤 4 的 CMake 片段按 `${TP}/ffmpeg-build/lib/libavcodec.a`
# 取库，因此这里让 `make install` 直接落到 ffmpeg-build/{lib,include}，避免多一层 prefix/。
DEST="$BUILD"
JOBS="${JOBS:-$(nproc)}"

step() { echo; echo "=============================================================="; echo "== $*"; echo "=============================================================="; }

step "0/6 环境检查"
[ -x "$TC/bin/${PREFIX}gcc" ] || { echo "FAIL 工具链缺失：$TC/bin/${PREFIX}gcc（C-03）"; exit 2; }
[ -f "$SYSROOT/usr/include/stdio.h" ] || { echo "FAIL sysroot 缺失：$SYSROOT（C-02）"; exit 2; }
[ -f "$SRC/configure" ] || {
    echo "FAIL 源码树缺失：$SRC/configure"
    echo "     请先跑 bash native/third_party/build_third_party.sh（它会按固定 commit 下载并校验 sha256）"
    exit 3
}
echo "源码 : $SRC"
echo "构建 : $BUILD"
echo "安装 : $DEST"
echo "工具 : $TC/bin/${PREFIX}gcc"
"$TC/bin/${PREFIX}gcc" --version | head -1
echo "目标 : $("$TC/bin/${PREFIX}gcc" -dumpmachine)"

if [ "${1:-}" = "--clean" ]; then
    step "0.5/6 --clean：删除 $BUILD"
    rm -rf "$BUILD"
fi
mkdir -p "$BUILD"

step "0.8/6 uClibc-ng 1.0.31 兼容头（D-07 类问题，C-02）"
# 实测：本 sysroot 的 <assert.h> 未提供 C11 的 `static_assert` 宏（GCC 8.3 只有 `_Static_assert`），
# 导致 FFmpeg 7.1 configure 的 check_c11_static_assert 失败并中止：
#   "error: expected declaration specifiers or '...' before '__builtin_offsetof'" → "Compiler lacks support for C11 static assertions"
# 处置：只对 C 编译注入一个等价宏（C++ 里 static_assert 是关键字，绝不能 define）。
COMPAT="$BUILD/uclibc_compat.h"
cat > "$COMPAT" <<'EOF'
/* 由 native/third_party/ffmpeg/build_ffmpeg.sh 生成，勿手改。
 * uClibc-ng 1.0.31 的 <assert.h> 没有 C11 的 static_assert 宏；GCC 8.3 支持 _Static_assert。
 * 只在 C 模式补一个等价宏，避免改动第三方源码。 */
#ifndef __cplusplus
#  if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#    ifndef static_assert
#      define static_assert _Static_assert
#    endif
#  endif
#endif
EOF
echo "已生成兼容头：$COMPAT"
printf '#include <assert.h>\nstatic_assert(1, "x");\nint main(void){return 0;}\n' > "$BUILD/c11sa.c"
if "$TC/bin/${PREFIX}gcc" --sysroot="$SYSROOT" -std=c17 -include "$COMPAT" -c "$BUILD/c11sa.c" -o "$BUILD/c11sa.o" 2>"$BUILD/c11sa.err"; then
    echo "OK   C11 static_assert 探针通过（-include uclibc_compat.h）"
else
    echo "FAIL C11 static_assert 探针仍失败："; cat "$BUILD/c11sa.err"
    echo "     降级方案：改用 FFmpeg n6.1.1（configure 无此探针），或对 uClibc 打 assert.h 补丁"
    exit 4
fi

step "1/6 configure（裁剪参数逐字对齐 PLAN T0.6）"
cd "$BUILD"
if [ -f ffbuild/config.mak ] && grep -q '^CONFIG_H264_DECODER=yes$' ffbuild/config.mak 2>/dev/null; then
    echo "已配置（config.mak 命中 h264 解码器），跳过 configure；如需重配请加 --clean"
else
    "$SRC/configure" \
        --prefix="$DEST" \
        --target-os=linux --arch=arm --cpu=cortex-a7 \
        --enable-cross-compile \
        --cross-prefix="$TC/bin/${PREFIX}" \
        --sysroot="$SYSROOT" \
        --cc="$TC/bin/${PREFIX}gcc" \
        --cxx="$TC/bin/${PREFIX}g++" \
        --ar="$TC/bin/${PREFIX}ar" \
        --ranlib="$TC/bin/${PREFIX}ranlib" \
        --strip="$TC/bin/${PREFIX}strip" \
        --disable-everything --disable-autodetect --disable-network --disable-protocols \
        --disable-hwaccels --disable-encoders --disable-muxers --disable-filters \
        --disable-doc --disable-programs --disable-avdevice --disable-postproc \
        --enable-pic --enable-small \
        --enable-decoder=h264,aac,mp3 \
        --enable-parser=h264,aac,mpegaudio \
        --enable-demuxer=mov,flv,hls,mpegts,mp3 \
        --enable-swscale \
        --extra-cflags="-Os -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC -ffunction-sections -fdata-sections -include $COMPAT" \
        --extra-ldflags="-Wl,--gc-sections" \
        2>&1 | tee "$BUILD/configure.log"
fi

step "2/6 编译（-j$JOBS，FFmpeg 裁剪版通常 5~25 分钟）"
make -j"$JOBS"

step "3/6 安装到 $DEST"
# prefix 显式传给 make：configure 里可能残留旧前缀，用命令行变量覆盖可保证幂等重跑也装到同一处。
make install prefix="$DEST"

step "4/6 自检：解析 ffbuild/config.mak（权威配置，不依赖 ffmpeg 程序）"
CFGMAK="$BUILD/ffbuild/config.mak"
[ -f "$CFGMAK" ] || { echo "FAIL 缺少 $CFGMAK"; exit 5; }

enabled() { sed -n "s/^CONFIG_\([A-Z0-9_]*\)_$1=yes$/\1/p" "$CFGMAK" | tr 'A-Z' 'a-z' | sort | tr '\n' ' ' | sed 's/ *$//'; }

DECODERS="$(enabled DECODER)"
PROTOCOLS="$(enabled PROTOCOL)"
DEMUXERS="$(enabled DEMUXER)"
PARSERS="$(enabled PARSER)"
ENCODERS="$(enabled ENCODER)"
MUXERS="$(enabled MUXER)"
# 注意：FFmpeg 7.1 把「关闭」的开关放进 config.h（#define CONFIG_X 0），config.mak 里只留 =yes 的行。
NETWORK="$(sed -n 's/^#define CONFIG_NETWORK \([01]\)$/\1/p' "$BUILD/config.h" | head -1)"
case "$NETWORK" in 1) NETWORK=yes ;; 0) NETWORK=no ;; *) NETWORK="unknown(缺 config.h)" ;; esac

echo "Enabled decoders  : [${DECODERS}]"
echo "Enabled encoders  : [${ENCODERS}]"
echo "Enabled protocols : [${PROTOCOLS}]"
echo "Enabled demuxers  : [${DEMUXERS}]"
echo "Enabled parsers   : [${PARSERS}]"
echo "Enabled muxers    : [${MUXERS}]"
echo "CONFIG_NETWORK    : ${NETWORK}"

RC=0
if [ "$DECODERS" != "aac h264 mp3" ]; then
    echo "FAIL Enabled decoders 必须恰为 [aac h264 mp3]，实测 [${DECODERS}]（C-18）"; RC=6
else
    echo "OK   Enabled decoders 恰为 aac h264 mp3（C-18）"
fi
if [ -n "$PROTOCOLS" ]; then
    echo "FAIL Enabled protocols 必须为空，实测 [${PROTOCOLS}]（C-44）"; RC=7
else
    echo "OK   Enabled protocols 为空（C-44：网络统一走 libcurl + 自定义 AVIO）"
fi
[ -z "$ENCODERS" ] || { echo "FAIL Enabled encoders 必须为空，实测 [${ENCODERS}]"; RC=7; }
[ -z "$MUXERS" ]   || { echo "FAIL Enabled muxers 必须为空，实测 [${MUXERS}]"; RC=7; }
[ "$NETWORK" = "no" ] || { echo "FAIL CONFIG_NETWORK 必须为 no，实测 [${NETWORK}]"; RC=7; }
[ "$RC" -eq 0 ] || exit "$RC"

step "5/6 产物"
for a in libavcodec libavformat libavutil libswscale; do
    f="$DEST/lib/${a}.a"
    if [ -f "$f" ]; then printf '  %-28s %10s bytes\n' "$(basename "$f")" "$(stat -c%s "$f")"; else echo "  MISSING $f"; exit 8; fi
done
echo "  （--disable-programs：不安装 ffmpeg/ffprobe 程序，符合 C-18 裁剪范围）"
ls "$DEST/include" 2>/dev/null || true

step "6/6 完成"
echo "FFMPEG OK  decoders=[$DECODERS]  protocols=[$PROTOCOLS]  prefix=$DEST"
