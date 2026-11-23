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

# 启动页参数：实测（D-23 修复）本机 `miniapp_cli start {appId} --{page}` **不能带页名**——
# 带 `--index` / `--pages/index/index` 一律黑屏（898 B 纯黑），且会把实例卡住、必须重装才恢复；
# 不带页名的新装应用等待约 4 s 即正常渲染（校准帧可读，抓屏约 8 KB）。
# 因此默认**不传页名**；确有需要时用 DEPLOY_PAGE=xxx 显式覆盖。
PAGE="${DEPLOY_PAGE:-}"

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
    # 默认不带页名（带页名会黑屏，见文件头说明）；DEPLOY_PAGE 可显式覆盖
    if [ -n "$PAGE" ]; then
        adb shell "miniapp_cli start $APPID --$PAGE"
    else
        adb shell "miniapp_cli start $APPID"
    fi
    sleep 4
}

# 抓屏并对"黑屏"做一次自动重试：本机首次 start 后偶发空白帧，
# 判据用 PNG 体积（640×172 纯黑约 0.9 KB，有内容 ≥ 3 KB）。
shot() {
    local p="$EV/shot.png"
    _capture "$p"
    if [ "$(wc -c < "$p")" -lt 3000 ]; then
        echo "WARN 抓屏接近纯黑，重试一次（先 start 再等 2 s）"
        adb shell "miniapp_cli start $APPID" >/dev/null 2>&1 || true
        sleep 2
        _capture "$p"
        if [ "$(wc -c < "$p")" -lt 3000 ]; then
            echo "WARN 仍为纯黑：请从设备桌面手动打开本应用后执行 $0 shot"
            return 4
        fi
    fi
    echo "SHOT OK $(wc -c < "$p") bytes -> $p"
}

_capture() {
    adb shell 'miniapp_cli capture /tmp/s.png' >/dev/null
    adb pull /tmp/s.png "$1" >/dev/null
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
