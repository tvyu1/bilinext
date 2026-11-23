#!/usr/bin/env bash
# T0.9 真机部署与抓屏。用法：deploy.sh {install|start|shot|uninstall|all} [appid]
# 追溯：C-23（动作串行 + 设备互斥）、C-40（日志落点）、C-46（证据归档）。
# 注意：所有动作只与本工程 appid 交互，不触碰设备上其它应用与 /userdisk/bili* 既有文件。
set -euo pipefail

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$PROJ/tools/device_lock.sh"

ACT="${1:-all}"
APPID="${2:-8000000000000020}"
AMR="$PROJ/out/bilipen_universal.amr"
# 证据目录精确到毫秒：同一秒内两次运行不得互相覆盖（D-22，实测并发时撞名）
TS="$(date -u +%Y%m%dT%H%M%S%3NZ)"
EV="$PROJ/evidence/$TS"
# 锁等待秒数可配置，默认 300（C-23 串行）；测试互斥性用 DEPLOY_LOCK_WAIT=3
LOCK_WAIT="${DEPLOY_LOCK_WAIT:-300}"

case "$ACT" in
    install|start|shot|uninstall|all) ;;
    *) echo "用法: $0 {install|start|shot|uninstall|all} [appid]"; exit 2 ;;
esac

mkdir -p "$EV"
device_lock_selfheal
device_lock "deploy.sh $ACT" "$LOCK_WAIT" || exit 3
trap device_unlock EXIT

adb_get() { adb shell "$1" 2>&1 || true; }

install_app() {
    [ -f "$AMR" ] || { echo "FAIL 缺少安装包 $AMR（先跑 tools/build_all.ps1）"; exit 2; }
    adb push "$AMR" /tmp/b.amr
    sleep 2                                   # C-23：install/start/uninstall 之间串行间隔
    adb shell "miniapp_cli install /tmp/b.amr"
    sleep 2
}

start_app() {
    adb shell "miniapp_cli start $APPID"
    sleep 3
}

shot() {
    adb shell 'miniapp_cli capture /tmp/s.png'
    adb pull /tmp/s.png "$EV/shot.png" >/dev/null
    adb shell 'miniapp_cli captureFB /tmp/sfb.png' >/dev/null 2>&1 || true
    adb pull /tmp/sfb.png "$EV/shot_fb.png" >/dev/null 2>&1 || true
}

uninstall_app() {
    adb shell "miniapp_cli uninstall $APPID"
    sleep 2
}

case "$ACT" in
    install)   install_app ;;
    start)     start_app ;;
    shot)      shot ;;
    uninstall) uninstall_app ;;
    all)       install_app; start_app; shot ;;
esac

# 证据采集（C-46）：进程内存、应用日志、内核尾部
adb_get 'miniapp_cli memoryApp' | grep -F "$APPID" > "$EV/memoryapp.txt" || true
adb_get 'cat /userdisk/bilipen/debug.log' > "$EV/debug.log" || true
adb_get 'dmesg | tail -50' > "$EV/dmesg.txt" || true

echo "EVIDENCE $EV"
ls -la "$EV"
