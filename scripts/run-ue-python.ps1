<#
.SYNOPSIS
    通过无头 UE4Editor-Cmd.exe 运行 UE4 Editor Python 自动化脚本（自动同步模型/材质/数据资产）。
.EXAMPLE
    .\scripts\run-ue-python.ps1 -Script mods\CrossGameArsenal\scripts\sync_ue_assets.py
#>

param(
    [Parameter(Mandatory = $true)]
    [string]$Script,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$engineRoot = if ($env:DRG_UE_DIR) { $env:DRG_UE_DIR } else { Join-Path (Split-Path -Parent $repoRoot) 'UE_4.27_DRG' }
$ueCmd = Join-Path $engineRoot 'Engine\Binaries\Win64\UE4Editor-Cmd.exe'
$uproject = Join-Path $repoRoot '.workspace\Community-Modkit\FSD.uproject'

$scriptFull = if ([System.IO.Path]::IsPathRooted($Script)) { $Script } else { Join-Path $repoRoot $Script }
if (-not (Test-Path $scriptFull)) { throw "未找到 Python 脚本: $scriptFull" }
if (-not (Test-Path $ueCmd)) { throw "未找到 UE4Editor-Cmd.exe: $ueCmd" }

$runningEditor = Get-Process -Name 'UE4Editor' -ErrorAction SilentlyContinue
if ($runningEditor -and -not $Force) {
    Write-Host '[WARN] 检测到 UE4Editor.exe 正在运行！' -ForegroundColor Yellow
    Write-Host '       为避免资产文件锁冲突，建议先在编辑器内保存并关闭 UE4Editor，或在 UE 编辑器菜单栏直接点击 File -> Execute Python Script 运行：' -ForegroundColor Yellow
    Write-Host "       $scriptFull" -ForegroundColor Cyan
    Write-Host '       若确认要强制后台执行，请加 -Force 参数。' -ForegroundColor Yellow
    exit 1
}

Write-Host "=== 执行 UE4 Editor Python 脚本: $scriptFull ===" -ForegroundColor Cyan
& $ueCmd $uproject -nullrhi -unattended -nop4 -nosplash -NoShaderCompile "-EnablePlugins=PythonScriptPlugin" -run=pythonscript "-script=$scriptFull" -stdout -FullStdOutLogOutput
if ($LASTEXITCODE -ne 0) {
    throw "UE4 Editor Python 执行失败 (ExitCode=$LASTEXITCODE)"
}
Write-Host '[OK] UE4 Editor Python 脚本执行完成！' -ForegroundColor Green
