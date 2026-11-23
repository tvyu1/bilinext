param([switch]$Clean, [switch]$SkipUi, [switch]$SkipSo)
# T0.8 一键构建总控：干净环境一条命令产出 out\bilipen_universal.amr（C-45 / C-26 / C-27）。
# 退出码：0 成功、2 预检失败、3 原生失败、4 前端失败、5 打包失败、6 自检失败。
# 任一步失败立即停止，且不留下半成品包（打包前先删除旧包）。
$ErrorActionPreference = "Continue"
$proj = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

# 工程根的 WSL 路径（不依赖当前工作目录）
$wslProj = (& wsl -e wslpath -a $proj 2>$null)
if ($LASTEXITCODE -ne 0 -or -not $wslProj) {
    $wslProj = "/mnt/e/a7kaifa/bilinext/bilipen-y09"
    Write-Host "WARN wslpath 不可用，回退固定路径 $wslProj"
}
$wslProj = ($wslProj | Out-String).Trim()

function Step($name, [scriptblock]$fn, $code) {
    Write-Host ""
    Write-Host "==> $name"
    & $fn
    if ($LASTEXITCODE -ne 0) { Write-Host "步骤失败: $name (exit $LASTEXITCODE)"; exit $code }
}

if ($Clean) {
    Write-Host "==> 清理"
    foreach ($p in @("out", "native/build", "native/build-host", "ui/dist")) {
        Remove-Item -Recurse -Force -LiteralPath (Join-Path $proj $p) -ErrorAction SilentlyContinue
    }
}

Step "预检 Windows"  { & pwsh -NoProfile -File (Join-Path $PSScriptRoot "preflight.ps1") } 2
Step "预检 WSL"      { & wsl -e bash -lc "cd $wslProj && bash tools/preflight.sh" } 2
if (-not $SkipSo) { Step "原生 .so"       { & wsl -e bash -lc "cd $wslProj && bash tools/build_so.sh" } 3 }
if (-not $SkipUi) { Step "前端 app.js.bin" { & pwsh -NoProfile -File (Join-Path $PSScriptRoot "build_ui.ps1") } 4 }

$amr = Join-Path $proj "out\bilipen_universal.amr"
Remove-Item -Force -LiteralPath $amr -ErrorAction SilentlyContinue    # 失败时不得留下旧包冒充新包

Step "打包"       { & python (Join-Path $PSScriptRoot "pack_amr.py") } 5
Step "自检 probe" { & python (Join-Path $PSScriptRoot "check_pkg.py") --mode probe } 6

if (-not (Test-Path $amr)) { Write-Host "FAIL 自检通过但安装包不存在: $amr"; exit 6 }
Write-Host ""
Write-Host ("BUILD OK  " + $amr + "  " + (Get-Item $amr).Length + " bytes")
exit 0
