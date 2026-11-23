#!/usr/bin/env bash
# 拉取运行期日志与诊断证据（C-40：C++ 日志落 /userdisk/bilipen/debug.log；JS 诊断走 storage）。
# 用法：pull_logs.sh [appid]   → 证据落 evidence/<UTC 时间戳>/
# 只读操作：不 install / 不 start / 不 kill，不触碰设备其它文件（C-23）。
set -euo pipefail

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPID="${1:-8000000000000020}"
TS="$(date -u +%Y%m%dT%H%M%SZ)"
EV="$PROJ/evidence/$TS"
mkdir -p "$EV"

adb_get() { adb shell "$1" 2>&1 || true; }

echo "==> 采集到 $EV"
adb devices > "$EV/adb_devices.txt" 2>&1 || true
adb_get 'uname -a' > "$EV/uname.txt"
adb_get 'cat /proc/version' > "$EV/proc_version.txt"

# 进程与内存
adb_get 'miniapp_cli memoryApp' > "$EV/memoryapp.txt"
adb_get 'ps | grep -i mini' > "$EV/ps_miniapp.txt"

# 应用日志（T1.3 起由原生侧写入）
adb_get 'cat /userdisk/bilipen/debug.log' > "$EV/debug.log" || true

# JS 侧诊断：宿主把 storage 落成 preferences.json，路径随宿主版本而异，先探测再拉
adb_get 'find /userdisk /userdata -maxdepth 4 -name "preferences.json" 2>/dev/null' > "$EV/preferences_paths.txt"
while IFS= read -r p; do
    [ -n "$p" ] || continue
    adb shell "cat '$p'" > "$EV/preferences_$(echo "$p" | tr '/' '_').json" 2>/dev/null || true
done < "$EV/preferences_paths.txt"

# 内核尾部（只读；C-23 禁 gdb -p，未使用）
adb_get 'dmesg | tail -100' > "$EV/dmesg.txt"

echo "LOGS OK"
ls -la "$EV"
