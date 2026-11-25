#!/usr/bin/env bash
# T1.7 稳定性 soak：真实"进入应用 -> 退出应用"5 轮，采样线程数与 VmRSS。
#
# 与 PLAN 原稿的差异（D-53，本机实测）：原稿用 `input keyevent 3` 回桌面，
# 但本机是 buildroot 环境、没有 `input` 工具；改用 `miniapp_cli injectKey 3`（HOME）也收不到
# onHide 回调（实测宿主不派发）。因此这里用 **`miniapp_cli injectKey 4`（BACK）** 触发我们自己的
# `bili.handleBack() -> 0(根页)` 路径，让页面真正 finish 退出，再 `start` 重新进入——
# 这才是"进页面 / 退页面"的真实循环，而不是 uninstall/install（那测的是安装器）。
#
# 用法：bash tools/soak.sh [appid] [轮数]
set -euo pipefail

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$PROJ/tools/device_lock.sh"

APPID="${1:-8000000000000020}"
ROUNDS="${2:-5}"
EV="$PROJ/evidence/soak-$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$EV"

sample() {
    adb shell 'P=$(ps | grep "/usr/bin/miniapp" | grep -v grep | awk "{print \$1}" | head -1); \
      if [ -n "$P" ]; then echo "pid=$P threads=$(ls /proc/$P/task 2>/dev/null | wc -l) $(grep VmRSS /proc/$P/status 2>/dev/null)"; \
      else echo "pid=none threads=0"; fi' 2>/dev/null | tr -d '\r'
}

device_lock_selfheal
device_lock "soak.sh" 300 || exit 3
trap device_unlock EXIT

echo "==> 基线"
adb shell "miniapp_cli start $APPID" >/dev/null 2>&1 || true
sleep 3
sample | tee "$EV/baseline.txt"

for i in $(seq 1 "$ROUNDS"); do
    echo "==> 第 $i 轮：进入"
    adb shell "miniapp_cli start $APPID" >/dev/null 2>&1 || true
    sleep 4
    sample | sed "s/^/round$i-enter /" | tee -a "$EV/samples.txt"

    echo "==> 第 $i 轮：退出（BACK -> handleBack -> finish）"
    adb shell 'miniapp_cli injectKey 4' >/dev/null 2>&1 || true
    sleep 3
    sample | sed "s/^/round$i-exit  /" | tee -a "$EV/samples.txt"
done

echo "==> 再进入一次并抓屏"
adb shell "miniapp_cli start $APPID" >/dev/null 2>&1 || true
sleep 4
adb shell 'miniapp_cli capture /tmp/soak.png' >/dev/null 2>&1 || true
adb pull /tmp/soak.png "$EV/shot.png" >/dev/null 2>&1 || true

echo "==> 汇总"
echo "baseline: $(cat "$EV/baseline.txt")"
cat "$EV/samples.txt"
echo "EVIDENCE $EV"
