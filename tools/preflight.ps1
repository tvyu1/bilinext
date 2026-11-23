# T0.2 环境预检（Windows 侧）：Node 16（C-25）、Python 3、WSL 可达、adb 可选。
# 退出码：0 全绿（缺 adb / pytest 仅 WARN）；1 有 FAIL 项。
# Node 解析顺序：$env:NODE16_HOME\node.exe（本机实测 v16.20.2 装于 C:\tools\node16）→ PATH 上的 node。
$ErrorActionPreference = "Continue"
$fail = 0
function Ok($m)   { Write-Host "OK   $m" }
function Bad($m)  { Write-Host "FAIL $m"; $script:fail = 1 }
function Warn($m) { Write-Host "WARN $m" }
function Skip($m) { Write-Host "SKIP $m" }

Write-Host "---- Node（C-25：必须 16.x）----"
# 解析顺序：NODE16_HOME → C:\tools\node16（toolchain.lock.md 记录的安装位置）→ PATH 上的 node
$nodeCands = @()
if ($env:NODE16_HOME) { $nodeCands += ,@((Join-Path $env:NODE16_HOME "node.exe"), (Join-Path $env:NODE16_HOME "npm.cmd"), "NODE16_HOME") }
$nodeCands += ,@("C:\tools\node16\node.exe", "C:\tools\node16\npm.cmd", "C:\tools\node16")
$cmdn = Get-Command node -ErrorAction SilentlyContinue
if ($cmdn) { $nodeCands += ,@($cmdn.Source, (Get-Command npm -ErrorAction SilentlyContinue).Source, "PATH") }

$nodeExe = $null; $npmCmd = $null; $origin = $null
foreach ($c in $nodeCands) {
    if ($c[0] -and (Test-Path $c[0])) { $nodeExe = $c[0]; $npmCmd = $c[1]; $origin = $c[2]; break }
}
if ($nodeExe) {
    $nv = (& $nodeExe -v).Trim()
    if ($nv -match '^v16\.') {
        Ok "node $nv（$origin：$nodeExe）"
        if ($npmCmd -and (Test-Path $npmCmd)) { Ok ("npm " + (& $npmCmd -v).Trim()) } else { Bad "缺 npm（Node 16 同目录）" }
    } else {
        Bad "Node 必须 16.x（C-25），当前 $nv（$origin）；设置 NODE16_HOME 指向 Node 16 目录"
    }
} else {
    Bad "未找到 node；设置 NODE16_HOME 指向 Node 16 安装目录（C-25）"
}

Write-Host "---- Python 3（打包与自检，仅标准库）----"
$py = Get-Command python -ErrorAction SilentlyContinue
if ($py) {
    $pv = (& python -V 2>&1 | Out-String).Trim()
    if ($pv -match 'Python 3\.') { Ok "$pv" } else { Bad "需要 Python 3，当前 $pv" }
    & python -m pytest --version *> $null
    if ($LASTEXITCODE -eq 0) { Ok "pytest $((& python -m pytest --version 2>&1 | Out-String).Trim())" } else { Warn "缺 pytest（T0.5 的 tools/tests 需要：python -m pip install pytest）" }
} else {
    Bad "缺 python 3"
}

Write-Host "---- WSL（原生 .so 在 WSL 编译，C-26）----"
if (Get-Command wsl -ErrorAction SilentlyContinue) {
    & wsl -e true *> $null
    if ($LASTEXITCODE -eq 0) { Ok "wsl 可达" } else { Bad "wsl 不可达（退出码 $LASTEXITCODE）" }
} else {
    Bad "缺 wsl"
}

Write-Host "---- adb（真机任务需要，缺则 WARN）----"
$adb = Get-Command adb -ErrorAction SilentlyContinue
if ($adb) {
    Ok "adb $($adb.Source)"
    $devs = (& adb devices 2>&1 | Select-Object -Skip 1 | Where-Object { $_ -match '\tdevice$' })
    if ($devs) { Ok ("在线设备: " + (($devs | ForEach-Object { ($_ -split "`t")[0] }) -join ", ")) } else { Warn "无在线设备（M0 起需要 Y09 与 Y09 Pro 各一台）" }
} else {
    Warn "adb 未安装（真机任务会失败）"
}

Write-Host "---- 汇总 ----"
if ($fail -ne 0) { Write-Host "PREFLIGHT FAIL"; exit 1 }
Write-Host "PREFLIGHT OK"
exit 0
