#!/usr/bin/env bash
# 设备互斥锁（C-23：install/uninstall/start 必须串行，同一时刻只允许一个任务动设备）。
# 用法：source tools/device_lock.sh && device_lock "deploy.sh install" 300 || exit 3
#       trap device_unlock EXIT
LOCK="${LOCK:-/tmp/.bilipen_device.lock}"

device_lock() {
    local who="$1" wait_s="${2:-300}" i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt "$wait_s" ]; then
            echo "FAIL 设备被占用: $(cat "$LOCK/owner" 2>/dev/null || echo 未知)"
            return 1
        fi
        sleep 1
    done
    echo "$who" > "$LOCK/owner"
    echo "LOCK ok: $who"
}

device_unlock() {
    rm -rf "$LOCK"
}

# 残留锁自愈：锁目录存在但无 owner 且超过 10 分钟，视为上次异常退出遗留。
device_lock_selfheal() {
    if [ -d "$LOCK" ] && [ ! -f "$LOCK/owner" ]; then
        local age
        age=$(( $(date +%s) - $(date -r "$LOCK" +%s 2>/dev/null || date +%s) ))
        if [ "$age" -gt 600 ]; then
            echo "WARN 清理无主残留锁（${age}s）"
            rm -rf "$LOCK"
        fi
    fi
}
