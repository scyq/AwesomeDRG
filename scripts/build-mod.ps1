<#
.SYNOPSIS
    Cook 指定 DRG Mod 目录并打包为可用于 mintfixed / mod.io 的 .pak 文件。
.EXAMPLE
    .\scripts\build-mod.ps1 -ModName Playground
    .\scripts\build-mod.ps1 -ModName Playground -Full
    .\scripts\build-mod.ps1 -ModName Playground -SkipCook
#>

param(
    [Parameter(Mandatory = $true)]
    [string]$ModName,
    [switch]$Full,
    [switch]$SkipCook
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$engineRoot = if ($env:DRG_UE_DIR) { $env:DRG_UE_DIR } else { Join-Path (Split-Path -Parent $repoRoot) 'UE_4.27_DRG' }
$ueCmd = Join-Path $engineRoot 'Engine\Binaries\Win64\UE4Editor-Cmd.exe'
$unrealPak = Join-Path $engineRoot 'Engine\Binaries\Win64\UnrealPak.exe'
$repak = Join-Path $repoRoot '.toolchain\repak\repak.exe'

$modkitRoot = Join-Path $repoRoot '.workspace\Community-Modkit'
$uproject = Join-Path $modkitRoot 'FSD.uproject'
$modContentSrc = Join-Path $repoRoot "mods\$ModName\Content"
$cookedFsdRoot = Join-Path $modkitRoot 'Saved\Cooked\WindowsNoEditor\FSD'
$cookedModDir = Join-Path $cookedFsdRoot "Content\$ModName"
$cookedAssetReg = Join-Path $cookedFsdRoot 'AssetRegistry.bin'

$outRoot = Join-Path $repoRoot "Output\$ModName"
$stageRoot = Join-Path $outRoot '_stage'
$stageFsd = Join-Path $stageRoot 'FSD'
$pakPath = Join-Path $outRoot "$ModName.pak"

if (-not (Test-Path $ueCmd)) { throw "未找到 UE4Editor-Cmd.exe: $ueCmd" }
if (-not (Test-Path $uproject)) { throw "未找到 FSD.uproject: $uproject" }

# 1. 确保 Junction 挂载就绪
$global:LASTEXITCODE = 0
& (Join-Path $PSScriptRoot 'link-mod.ps1') -ModName $ModName
if (-not $? -or ($null -ne $LASTEXITCODE -and $LASTEXITCODE -ne 0)) { exit 1 }

$assets = Get-ChildItem $modContentSrc -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in @('.uasset', '.umap') }
if (-not $assets -or $assets.Count -eq 0) {
    Write-Host "[WARN] $modContentSrc 中暂未检测到 .uasset / .umap 文件。" -ForegroundColor Yellow
    Write-Host '       请先在 UE 编辑器中新建资产（如 InitSpacerig）并按 Ctrl+Shift+S 保存后再构建。' -ForegroundColor Yellow
    exit 1
}

# 2. Cook（跳过原版 NeverCook 目录，只 Cook 自定义 Mod）
if (-not $SkipCook) {
    Write-Host "=== [1/3] 正在 Cook Mod: $ModName ===" -ForegroundColor Cyan
    $cookArgs = @(
        $uproject
        '-run=cook'
        '-targetplatform=WindowsNoEditor'
        '-unattended'
        '-nop4'
        '-nosplash'
        '-stdout'
        '-FullStdOutLogOutput'
    )
    if (-not $Full) {
        $cookArgs += '-Iterate'
    }

    & $ueCmd @cookArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Cook 失败（ExitCode=$LASTEXITCODE），请检查上方日志或 .workspace\Community-Modkit\Saved\Logs\FSD.log"
    }
} else {
    Write-Host '=== [1/3] 已跳过 Cook（使用上次 Cooked 产物）===' -ForegroundColor Yellow
}

if (-not (Test-Path $cookedModDir)) {
    throw "未找到 Cooked 目录: $cookedModDir（请确认 $ModName 未被加入 DirectoriesToNeverCook 且已在 UE 编辑器保存资产）"
}

# 3. 整理打包目录（仅包含目标 Mod 与 AssetRegistry.bin，不混入其他目录）
Write-Host "=== [2/3] 整理打包目录: $stageFsd ===" -ForegroundColor Cyan
if (Test-Path $stageRoot) { Remove-Item -Recurse -Force $stageRoot }
New-Item -ItemType Directory -Force -Path (Join-Path $stageFsd "Content\$ModName") | Out-Null

Copy-Item -Path (Join-Path $cookedModDir '*') -Destination (Join-Path $stageFsd "Content\$ModName") -Recurse -Force
if (Test-Path $cookedAssetReg) {
    Copy-Item -Path $cookedAssetReg -Destination (Join-Path $stageFsd 'AssetRegistry.bin') -Force
} else {
    Write-Host '[WARN] 未找到 AssetRegistry.bin，原生 InitSpacerig/InitCave 可能无法自动触发。' -ForegroundColor Yellow
}

# 4. 打包 .pak（优先使用同源 UnrealPak.exe，确保与 UE 4.27 100% 兼容）
Write-Host "=== [3/3] 打包 .pak: $pakPath ===" -ForegroundColor Cyan
if (Test-Path $pakPath) { Remove-Item -Force $pakPath }

if (Test-Path $unrealPak) {
    $responseFile = Join-Path $outRoot '_pak_input.txt'
    $stageLine = "`"$stageFsd\*.*`" `"../../../FSD/*.*`""
    Set-Content -Path $responseFile -Value $stageLine -Encoding ASCII
    & $unrealPak $pakPath "-Create=$responseFile" -compress
    if ($LASTEXITCODE -ne 0) {
        throw "UnrealPak 打包失败（ExitCode=$LASTEXITCODE）"
    }
    Remove-Item -Force $responseFile -ErrorAction SilentlyContinue
} elseif (Test-Path $repak) {
    & $repak pack --version V11 --compression Zlib --mount-point '../../../' $stageRoot $pakPath
    if ($LASTEXITCODE -ne 0) {
        throw "repak 打包失败（ExitCode=$LASTEXITCODE）"
    }
} else {
    throw '未找到 UnrealPak.exe 或 repak.exe。'
}

$pakInfo = Get-Item $pakPath
Write-Host ("[DONE] 打包成功: {0} ({1:N2} KB)" -f $pakInfo.FullName, ($pakInfo.Length / 1KB)) -ForegroundColor Green

if (Test-Path $repak) {
    Write-Host '--- .pak 内容清单 ---' -ForegroundColor DarkCyan
    & $repak list $pakPath
}
exit 0
