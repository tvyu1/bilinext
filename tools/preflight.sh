#!/usr/bin/env bash
# T0.2 环境预检（WSL 侧）。所有检查跑完再汇总，不因单项失败提前退出。
# 退出码：0 全绿；2 工具链 / sysroot 缺失或版本不符；3 QuickJS 头缺失。
# 追溯：C-02（uClibc 1.0.31 sysroot）、C-03（gcc 8.3.0 + QuickJS 头）、C-25（Node 16，见 preflight.ps1）、C-45。
set -uo pipefail          # 故意不开 -e：要跑完全部检查再汇总

TC="${TC:-/root/a7tc/arm-rockchip830-linux-uclibcgnueabihf}"
TRIPLET="${TRIPLET:-arm-rockchip830-linux-uclibcgnueabihf}"
PREFIX="${PREFIX:-${TRIPLET}-}"
SYSROOT="${SYSROOT:-$TC/$TRIPLET/sysroot}"
QJS="${QJS:-/root/qjsb}"
GCC_VER_EXPECT="${GCC_VER_EXPECT:-8.3.0}"
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

FAIL=0
QJS_FAIL=0
ok()   { echo "OK   $*"; }
bad()  { echo "FAIL $*"; FAIL=1; }
skip() { echo "SKIP $*"; }

echo "---- 交叉工具链（C-03）----"
if [ -x "$TC/bin/${PREFIX}gcc" ]; then
    GCCV="$("$TC/bin/${PREFIX}gcc" -dumpversion 2>/dev/null || echo unknown)"
    if [ "$GCCV" = "$GCC_VER_EXPECT" ]; then
        ok "gcc $GCCV  $TC/bin/${PREFIX}gcc"
    else
        bad "gcc 版本 $GCCV ≠ 锁定值 $GCC_VER_EXPECT（C-03）"
    fi
else
    bad "工具链缺失 $TC/bin/${PREFIX}gcc（C-03）"
fi

for t in g++ nm strip ar readelf objdump; do
    if [ -x "$TC/bin/${PREFIX}${t}" ]; then ok "binutils/${PREFIX}${t}"; else bad "缺 $TC/bin/${PREFIX}${t}"; fi
done

echo "---- sysroot（C-02）----"
if [ -f "$SYSROOT/usr/include/stdio.h" ]; then
    UCLIBC_VER="$(grep -m1 -oE 'uClibc-ng [0-9]+\.[0-9]+\.[0-9]+' "$SYSROOT/usr/include/bits/uClibc_config.h" 2>/dev/null | awk '{print $2}')"
    ok "sysroot $SYSROOT（uClibc-ng ${UCLIBC_VER:-未知}）"
else
    bad "sysroot 缺失 $SYSROOT/usr/include/stdio.h（C-02）"
fi
[ -f "$SYSROOT/usr/lib/libc.a" ] && ok "sysroot 运行库 libc.a" || bad "sysroot 缺 usr/lib/libc.a"

echo "---- QuickJS 头（C-03 C-11）----"
if [ -f "$QJS/quickjs.h" ]; then
    QJS_VER="$(cat "$QJS/VERSION" 2>/dev/null | tr -d '\r\n')"
    BCV="$(grep -m1 -oE 'BC_VERSION[[:space:]]+[0-9]+' "$QJS/quickjs.h" 2>/dev/null | awk '{print $2}')"
    ok "quickjs $QJS（VERSION=${QJS_VER:-未知} BC_VERSION=${BCV:-未声明}）"
    [ -f "$QJS/quickjs-libc.h" ] && ok "quickjs-libc.h" || bad "缺 $QJS/quickjs-libc.h"
else
    bad "QuickJS 头缺失 $QJS/quickjs.h（C-03）"
    QJS_FAIL=1
fi

echo "---- 宿主构建工具 ----"
if command -v cmake >/dev/null; then
    CMV="$(cmake --version | head -1 | awk '{print $3}')"
    CM_OK="$(printf '%s\n3.16\n' "$CMV" | sort -V | head -1)"
    if [ "$CM_OK" = "3.16" ]; then ok "cmake $CMV（≥3.16）"; else bad "cmake $CMV < 3.16（CMakeLists 要求）"; fi
else
    bad "缺 cmake"
fi
command -v make >/dev/null && ok "make $(make --version | head -1 | awk '{print $3}')" || bad "缺 make"
command -v python3 >/dev/null && ok "python3 $(python3 -V 2>&1 | awk '{print $2}')" || skip "无 python3（打包在 Windows 侧跑，可接受）"
command -v adb >/dev/null && ok "adb $(command -v adb)" || skip "WSL 无 adb（T0.9 部署前需补）"

echo "---- 三方依赖（T0.6 交付）----"
[ -f "$PROJ/native/third_party/VERSIONS.md" ] && ok "third_party/VERSIONS.md" || skip "VERSIONS.md 尚未生成（T0.6 交付）"

echo "---- 汇总 ----"
if [ "$FAIL" -ne 0 ] || [ "$QJS_FAIL" -ne 0 ]; then
    echo "PREFLIGHT FAIL"
    [ "$QJS_FAIL" -ne 0 ] && exit 3
    exit 2
fi
echo "PREFLIGHT OK"
exit 0
