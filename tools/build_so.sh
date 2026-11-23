#!/usr/bin/env bash
# T0.3 原生构建与符号隔离（在 WSL 执行）。退出码：0 成功、2 工具链缺失、3 QuickJS 头缺失、4 导出符号≠1、5 未定义符号越界。
# 追溯：C-02 C-03（参数固化）C-16（仅导出 custom_init_jsapis）C-17（动态复用系统库）C-45。
set -euo pipefail

TC="${TC:-/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf}"
TRIPLET="${TRIPLET:-arm-rockchip830-linux-uclibcgnueabihf}"
PREFIX="${PREFIX:-${TRIPLET}-}"
SYSROOT="${SYSROOT:-$TC/$TRIPLET/sysroot}"
QJS="${QJS:-/root/qjsb}"
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$PROJ/native/build"
OUT="$PROJ/out"
SO="$OUT/libjsapi_bili_1001.so"

[ -x "$TC/bin/${PREFIX}gcc" ] || { echo "FAIL 工具链缺失 $TC/bin/${PREFIX}gcc（C-03）"; exit 2; }
[ -f "$QJS/quickjs.h" ] || { echo "FAIL QuickJS 头缺失 $QJS/quickjs.h（C-03）"; exit 3; }
[ -f "$SYSROOT/usr/include/stdio.h" ] || { echo "FAIL sysroot 缺失 $SYSROOT（C-02）"; exit 2; }
mkdir -p "$BUILD" "$OUT"

echo "==> cmake 配置（cross: $TRIPLET）"
cmake -S "$PROJ/native" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=arm \
  -DCMAKE_C_COMPILER="$TC/bin/${PREFIX}gcc" \
  -DCMAKE_CXX_COMPILER="$TC/bin/${PREFIX}g++" \
  -DCMAKE_SYSROOT="$SYSROOT" \
  -DCMAKE_FIND_ROOT_PATH="$SYSROOT" \
  -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
  -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
  -DQJS_INC="$QJS"

echo "==> 编译"
cmake --build "$BUILD" -j"$(nproc)"

echo "==> strip"
"$TC/bin/${PREFIX}strip" --strip-unneeded "$SO"

echo "---- 目标架构 ----"
"$TC/bin/${PREFIX}objdump" -f "$SO" | grep -E "file format|architecture" || true

echo "---- 导出符号（必须只有 custom_init_jsapis，C-16）----"
"$TC/bin/${PREFIX}nm" -D --defined-only "$SO" | awk '{print $NF}' | grep -v '^$' | sort -u | tee "$OUT/exported.txt"
EXPORT_N=$(wc -l < "$OUT/exported.txt")
if [ "$EXPORT_N" -ne 1 ]; then echo "FAIL 导出符号为 $EXPORT_N 个，应为 1（C-16）"; exit 4; fi
if [ "$(cat "$OUT/exported.txt")" != "custom_init_jsapis" ]; then
    echo "FAIL 唯一导出符号不是 custom_init_jsapis"; exit 4
fi

echo "---- 未定义符号白名单（C-02，读动态符号表）----"
# 注意（D-09）：strip 后静态符号表已删除，nm -u 会报 "no symbols"，必须用 -D 读动态符号表。
"$TC/bin/${PREFIX}nm" -D -u "$SO" | awk '{print $NF}' | grep -v '^$' | sort -u > "$OUT/undef.txt" || true
grep -v '^#' "$PROJ/tools/sym_whitelist.txt" | sed '/^$/d' | sort -u > "$OUT/undef_allow.txt"
comm -23 "$OUT/undef.txt" "$OUT/undef_allow.txt" > "$OUT/undef_bad.txt" || true
if [ -s "$OUT/undef_bad.txt" ]; then
    echo "FAIL 越界未定义符号（需在 tools/sym_whitelist.txt 显式登记）:"
    cat "$OUT/undef_bad.txt"
    exit 5
fi
echo "已用未定义符号: $(wc -l < "$OUT/undef.txt") 个，全部在白名单内"

echo "---- NEEDED（C-17：动态复用系统库）----"
"$TC/bin/${PREFIX}readelf" -d "$SO" | grep NEEDED || true

du -b "$SO"
echo "SO OK"
