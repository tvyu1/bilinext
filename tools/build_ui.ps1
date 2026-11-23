# T0.4 前端薄壳构建入口（Windows + Node 16 + aiot-vue-cli，C-25 / C-26 / C-45）。
#
# 用法：pwsh -NoProfile -File tools/build_ui.ps1
#       powershell -NoProfile -File tools/build_ui.ps1
#       （实测必须带 UTF-8 BOM：T0.8 的 build_all.ps1 用 powershell.exe 5.1 调本脚本，
#         无 BOM 时 5.1 按 GBK 误解码中文注释 -> 变量绑定错乱 -> 退出码 4 假失败。
#         用 ReadAllText(UTF8)+UTF8Encoding($true) 重存可复现此 BOM，勿用纯 ASCII 之外的编辑器去掉它。）
#
# 退出码：0 成功；2 Node 工具链不可用（缺 node/npm 或版本非 16.x）；3 依赖安装或构建失败；
#         4 产物缺失 / 小于 1024 字节 / 复制后大小不一致。
#
# 依赖与 CLI 的事实（2026-11-24 于 aiot-vue-cli@1.0.32 实测，勿凭猜测改回）：
#   1. 包 aiot-vue-cli 的可执行 bin 名叫 **aiot-cli**（package.json 的 bin 字段），不是 aiot-vue-cli；
#      `aiot-vue-cli build --mode app` 会得到 `error: unknown option '--mode'`（退出码 1）。
#   2. `aiot-cli build` 的真实选项只有 -c/-q/-p/-m/-e，没有 --mode；
#      不加 -q 只产出 .falcon_/app.js（纯 JS 文本），**只有 -q 才会调 qjsc 生成 .falcon_/app.js.bin**。
#   3. 因此 ui/package.json 的 build 脚本固定为 `aiot-cli build -q`，本脚本照它执行，
#      再把 CLI 的真实产物 .falcon_/app.js.bin 归一化到约定路径 ui/dist/app.js.bin，最后落 out/。
#   4. .cmd 形式的 npm / aiot-cli 垫片内部调用的仍是 PATH 上的 `node`，所以本脚本把 Node 16
#      目录**前置**到本进程的 PATH（仅进程内生效，不改系统环境变量），否则会用到系统 Node 24（C-25）。
$ErrorActionPreference = "Stop"

$proj    = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path   # 工程根：不依赖当前工作目录
$ui      = Join-Path $proj "ui"
$outDir  = Join-Path $proj "out"
$distBin = Join-Path $ui "dist\app.js.bin"
$cliBin  = Join-Path $ui ".falcon_\app.js.bin"                  # aiot-cli 的实际产物路径
$outBin  = Join-Path $outDir "app.js.bin"

Write-Host "---- Node 16 版本守卫（C-25：Node >= 22 因移除 process.binding('http_parser') 必崩）----"

# 解析顺序：$env:NODE16_HOME -> C:\tools\node16（toolchain.lock.md 记录的安装位置）-> PATH 上的 node
$cands = @()
if ($env:NODE16_HOME) {
    $cands += ,@{ Dir = $env:NODE16_HOME; Node = (Join-Path $env:NODE16_HOME "node.exe"); Npm = (Join-Path $env:NODE16_HOME "npm.cmd"); Origin = "NODE16_HOME" }
}
$cands += ,@{ Dir = "C:\tools\node16"; Node = "C:\tools\node16\node.exe"; Npm = "C:\tools\node16\npm.cmd"; Origin = "C:\tools\node16" }
$pathNode = Get-Command node -ErrorAction SilentlyContinue
if ($pathNode) {
    $pathNpm = Get-Command npm -ErrorAction SilentlyContinue
    $cands += ,@{ Dir = (Split-Path $pathNode.Source -Parent); Node = $pathNode.Source; Npm = $(if ($pathNpm) { $pathNpm.Source } else { $null }); Origin = "PATH" }
}

$node = $null
foreach ($c in $cands) {
    if ($c.Node -and (Test-Path $c.Node)) { $node = $c; break }
}
if (-not $node) {
    Write-Host "FAIL no node found; set NODE16_HOME or install Node 16.20.2 to C:\tools\node16 (C-25)."
    exit 2
}

$nodeVer = (& $node.Node -v).Trim()
Write-Host ("node : {0}  (source: {1}, {2})" -f $nodeVer, $node.Origin, $node.Node)

# 硬性守卫：只认 16.x，任何放宽（>=16 / 16||18 / 忽略 patch）都违反 C-25
if ($nodeVer -notmatch '^v16\.') {
    Write-Host ("FAIL Node 16.x required (C-25), actual: {0}  (source: {1})" -f $nodeVer, $node.Node)
    Write-Host "     fix: set NODE16_HOME to a Node 16 install dir, or use C:\tools\node16. Do not relax this check."
    exit 2
}

if (-not $node.Npm -or -not (Test-Path $node.Npm)) {
    Write-Host ("FAIL npm not found next to node: {0}" -f $node.Node)
    exit 2
}
$npmVer = (& $node.Npm -v).Trim()
Write-Host ("npm  : {0}  ({1})" -f $npmVer, $node.Npm)

# 让 npm / aiot-cli 的 .cmd 垫片调用到同一个 Node 16（仅当前进程）
$env:PATH = $node.Dir + ";" + $env:PATH

# 删掉上一轮的产物，避免 CLI 静默失败（例如缺 appid 时它以 0 退出且不出产物）却复制到旧 bin
if (Test-Path $distBin) { Remove-Item -Force $distBin }

Write-Host "---- 依赖安装（ui/）----"
Push-Location $ui
try {
    $lock = Join-Path $ui "package-lock.json"
    if (Test-Path $lock) {
        Write-Host "npm ci --no-audit --no-fund"
        & $node.Npm ci --no-audit --no-fund
    } else {
        Write-Host "npm install --no-audit --no-fund"
        & $node.Npm install --no-audit --no-fund
    }
    if ($LASTEXITCODE -ne 0) {
        Write-Host ("FAIL dependency install failed, exit code {0}" -f $LASTEXITCODE)
        exit 3
    }

    Write-Host "---- 构建（npm run build -> aiot-cli build -q）----"
    & $node.Npm run build
    if ($LASTEXITCODE -ne 0) {
        Write-Host ("FAIL aiot-cli build failed, exit code {0}" -f $LASTEXITCODE)
        exit 3
    }
} finally {
    Pop-Location
}

# aiot-cli 的真实产物是 ui/.falcon_/app.js.bin；归一化到约定路径 ui/dist/app.js.bin
if (Test-Path $cliBin) {
    New-Item -ItemType Directory -Force -Path (Split-Path $distBin -Parent) | Out-Null
    Copy-Item $cliBin $distBin -Force
    Write-Host ("artifact: {0} -> {1}" -f $cliBin, $distBin)
}

Write-Host "---- 产物校验 ----"
if (-not (Test-Path $distBin)) {
    Write-Host ("FAIL artifact missing: {0}" -f $distBin)
    Write-Host "     hint: aiot-cli writes app.js.bin only with -q; also check package.json has a valid appid."
    Write-Host ("     hint: CLI real output dir = {0}" -f $cliBin)
    exit 4
}
$size = (Get-Item $distBin).Length
if ($size -lt 1024) {
    Write-Host ("FAIL artifact too small: {0} = {1} bytes (need >= 1024)" -f $distBin, $size)
    exit 4
}

New-Item -ItemType Directory -Force -Path $outDir | Out-Null
Copy-Item $distBin $outBin -Force
$outSize = (Get-Item $outBin).Length
if ($outSize -ne $size) {
    Write-Host ("FAIL copy size mismatch: {0}={1} vs {2}={3}" -f $distBin, $size, $outBin, $outSize)
    exit 4
}

Write-Host ("UI OK  app.js.bin {0} bytes" -f $size)
Write-Host ("      dist : {0}" -f $distBin)
Write-Host ("      out  : {0}" -f $outBin)
exit 0
