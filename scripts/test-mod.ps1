<#
.SYNOPSIS
    一键构建、通过 mintfixed 注入并启动 DRG 进游戏测试指定 Mod。
.EXAMPLE
    .\scripts\test-mod.ps1 -ModName Playground
    .\scripts\test-mod.ps1 -ModName Playground -WithSandbox
    .\scripts\test-mod.ps1 -ModName Playground -SkipBuild -NoLaunch
#>

param(
    [Parameter(Mandatory = $true)]
    [string]$ModName,
    [switch]$SkipBuild,
    [switch]$Full,
    [switch]$WithSandbox,
    [string]$Profile,
    [switch]$NoLaunch
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$drgDir = if ($env:DRG_GAME_DIR) { $env:DRG_GAME_DIR } else { 'C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic' }
$fsdPak = Join-Path $drgDir 'FSD\Content\Paks\FSD-WindowsNoEditor.pak'
$mintExe = Join-Path $repoRoot '.toolchain\mintfixed\mintfixed_2.1.1-windows-x86_64.exe'
$modPak = Join-Path $repoRoot "Output\$ModName\$ModName.pak"

if (-not (Test-Path $fsdPak)) { throw "未找到 DRG 主包: $fsdPak" }
if (-not (Test-Path $mintExe)) { throw "未找到 mintfixed: $mintExe" }

if (-not $SkipBuild) {
    $buildParams = @{ ModName = $ModName }
    if ($Full) { $buildParams['Full'] = $true }
    $global:LASTEXITCODE = 0
    & (Join-Path $PSScriptRoot 'build-mod.ps1') @buildParams
    if (-not $? -or ($null -ne $LASTEXITCODE -and $LASTEXITCODE -ne 0)) { exit 1 }
}

if (-not (Test-Path $modPak)) {
    throw "未找到构建产物: $modPak"
}

Write-Host '=== 正在通过 mintfixed 注入测试包 ===' -ForegroundColor Cyan

$outLog = Join-Path $repoRoot '.toolchain\mintfixed\_last_stdout.txt'
$errLog = Join-Path $repoRoot '.toolchain\mintfixed\_last_stderr.txt'

if ($Profile) {
    $argStr = "profile -f `"$fsdPak`" `"$Profile`""
} else {
    $modArgs = @("`"$modPak`"")
    if ($WithSandbox) {
        $sandboxDir = Join-Path $repoRoot '.toolchain\sandbox-mods'
        $localSandboxZips = Get-ChildItem $sandboxDir -Filter '*.zip' -File -ErrorAction SilentlyContinue | Sort-Object Name
        if ($localSandboxZips -and $localSandboxZips.Count -gt 0) {
            foreach ($z in $localSandboxZips) {
                $modArgs += "`"$($z.FullName)`""
            }
        } else {
            $modArgs += @(
                'https://mod.io/g/drg/m/mod-hub'
                'https://mod.io/g/drg/m/drglib'
                'https://mod.io/g/drg/m/sandbox-utilities'
            )
        }
    }
    $argStr = "integrate -f `"$fsdPak`" -m " + ($modArgs -join ' ')
}

$proc = Start-Process -FilePath $mintExe -ArgumentList $argStr -Wait -PassThru -NoNewWindow -RedirectStandardOutput $outLog -RedirectStandardError $errLog
$stdoutText = Get-Content $outLog -Raw -ErrorAction SilentlyContinue
$stderrText = Get-Content $errLog -Raw -ErrorAction SilentlyContinue
Remove-Item $outLog, $errLog -ErrorAction SilentlyContinue

if ($stdoutText) { Write-Host $stdoutText }
if ($proc.ExitCode -ne 0) {
    if ($stderrText) { Write-Host $stderrText -ForegroundColor Red }
    if ($stderrText -match 'oauth|Personal Access Token|not a terminal') {
        Write-Host ''
        Write-Host '[提示] 拉取 mod.io 上的 Sandbox Utilities 需先在 mintfixed 界面配置一次 mod.io Personal Access Token。' -ForegroundColor Yellow
        Write-Host '       1) 运行 .\drg.ps1 sandbox 打开 mintfixed 并按提示粘贴 https://mod.io/me/access 令牌；' -ForegroundColor Yellow
        Write-Host "       2) 若只想先测本地 Mod（无需令牌），去掉 -WithSandbox 直接运行: .\drg.ps1 test $ModName" -ForegroundColor Yellow
    }
    exit $proc.ExitCode
}

Write-Host '[OK] mintfixed 注入成功！' -ForegroundColor Green

if (-not $NoLaunch) {
    Write-Host '=== 启动 Deep Rock Galactic (Steam) ===' -ForegroundColor Cyan
    Start-Process 'steam://rungameid/548430'
    Write-Host '提示: 进游戏后可在另一个终端运行 .\drg.ps1 logs 实时查看运行日志。' -ForegroundColor DarkCyan
}
