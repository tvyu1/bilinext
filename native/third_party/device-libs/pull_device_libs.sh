#!/usr/bin/env bash
# T0.6：从真机采集设备已有动态库，供链接期使用（C-17：动态复用，禁止静态打包）。
#
# 严格只读：本脚本只执行 `adb shell ls/find`（探测）与 `adb pull`（下载），
# **不对设备做任何写操作**——不 install/uninstall/start、不 push、不改设备文件。
#
# 产物：native/third_party/device-libs/<triplet>/lib{curl,sqlite3,freetype,crypto,ssl,z}.so.*
#       这些 *.so 已被工程根 .gitignore 的 `*.so` 规则忽略 → 不入库，由本脚本按需重建。
set -euo pipefail

TP="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TRIPLET="${TRIPLET:-arm-rockchip830-linux-uclibcgnueabihf}"
OUT="${OUT:-$TP/device-libs/$TRIPLET}"
SERIAL="${SERIAL:-7FC2800009702019}"          # Y09 词典笔（RV1106），见 docs
ADB=(adb -s "$SERIAL")
LIBS="${LIBS:-libcurl.so.4 libsqlite3.so.0 libfreetype.so.6 libcrypto.so.1.1 libssl.so.1.1 libz.so.1}"

step() { echo; echo "== $*"; }

step "0/4 设备与工具检查"
command -v adb >/dev/null || { echo "FAIL 缺少 adb（WSL 内可直接用）"; exit 2; }
"${ADB[@]}" get-state >/dev/null || { echo "FAIL 设备未连接：$SERIAL（adb devices 查看）"; exit 3; }
echo "设备就绪：$SERIAL"
mkdir -p "$OUT"

step "1/4 只读探测设备库位置（adb shell find，不写设备）"
"${ADB[@]}" shell 'for n in libcurl.so.4 libsqlite3.so.0 libfreetype.so.6 libcrypto.so.1.1 libssl.so.1.1 libz.so.1 libstdc++.so.6; do p=$(find /usr/lib /lib /usr/lib64 -name "$n" 2>/dev/null | head -1); echo "$n -> ${p:-MISSING}"; done'

step "2/4 adb pull 采集（只下载，不写设备）"
for n in $LIBS; do
    p="$("${ADB[@]}" shell "find /usr/lib /lib /usr/lib64 -name '$n' 2>/dev/null | head -1" | tr -d '\r')"
    [ -n "$p" ] || { echo "FAIL 设备上没有 $n"; exit 4; }
    "${ADB[@]}" pull "$p" "$OUT/$n" >/dev/null
    printf '   %-22s %8s bytes  <- %s\n' "$n" "$(stat -c%s "$OUT/$n")" "$p"
done

step "3/4 记录 sha256（用于说明采集内容的一致性，不入库）"
( cd "$OUT" && sha256sum $LIBS > SHA256SUMS && cat SHA256SUMS )

step "4/4 生成开发用链接名 lib<name>.so（GNU ld 链接器脚本，内容 INPUT(lib<name>.so.N)）"
# 设备上只有运行时文件 libcurl.so.4 这种带 SONAME 版本号的名字，没有 dev 包的 libcurl.so。
# CMake 在 IMPORTED_NO_SONAME TRUE 下用 -l<name> 链接（见 PLAN T0.6 步骤 4 的写法），
# 因此这里补一个纯文本链接器脚本：不是 .so 副本、不是符号链接（drvfs 上符号链接不可靠），
# ld 会按 -L 搜索并读该文件的 SONAME 写 DT_NEEDED，产物里仍是 libcurl.so.4。
[ -f "$OUT/libcurl.so.4" ] || { echo "FAIL 缺少 libcurl.so.4"; exit 5; }
for n in $LIBS; do
    base="${n%%.so*}"                       # libcurl
    printf 'INPUT(%s)\n' "$n" > "$OUT/${base}.so"
    printf '   %-22s -> INPUT(%s)\n' "${base}.so" "$n"
done
echo
echo "DEVICE LIBS OK  -> $OUT"
echo "提示：这些文件被 .gitignore 的 *.so 规则忽略，不入库；换机或刷机后重跑本脚本即可。"
