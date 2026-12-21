<#
.SYNOPSIS
    检查 AwesomeDRG 本地开发工具链与环境就绪状态。
#>

$ErrorActionPreference = 'Continue'
$repoRoot = Split-Path -Parent $PSScriptRoot
$drgDir = if ($env:DRG_GAME_DIR) { $env:DRG_GAME_DIR } else { 'C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic' }

function Write-Check($name, $ok, $detail) {
    if ($ok) {
        Write-Host ("[OK]   {0,-28} {1}" -f $name, $detail) -ForegroundColor Green
    } else {
        Write-Host ("[MISS] {0,-28} {1}" -f $name, $detail) -ForegroundColor Yellow
    }
}

Write-Host '=== AwesomeDRG 环境检查 ===' -ForegroundColor Cyan

# 1. DRG Game
$mainPak = Join-Path $drgDir 'FSD\Content\Paks\FSD-WindowsNoEditor.pak'
Write-Check 'DRG 核心 Pak' (Test-Path $mainPak) $mainPak

# 2. Local portable toolchain
$tools = @(
    @{ Name = 'FModel';    Path = Join-Path $repoRoot '.toolchain\FModel\FModel.exe' }
    @{ Name = 'UAssetGUI'; Path = Join-Path $repoRoot '.toolchain\UAssetGUI\UAssetGUI.exe' }
    @{ Name = 'repak';     Path = Join-Path $repoRoot '.toolchain\repak\repak.exe' }
    @{ Name = 'mintfixed'; Path = Join-Path $repoRoot '.toolchain\mintfixed\mintfixed_2.1.1-windows-x86_64.exe' }
)
foreach ($t in $tools) {
    Write-Check $t.Name (Test-Path $t.Path) $t.Path
}

# 3. Community-Modkit
$modkitDir = Join-Path $repoRoot '.workspace\Community-Modkit'
$uproject = Join-Path $modkitDir 'FSD.uproject'
$usmap = Get-ChildItem (Join-Path $modkitDir 'Automation') -Filter '*.usmap' -ErrorAction SilentlyContinue | Select-Object -First 1
$headers = Join-Path $modkitDir 'Automation\Headers.hpp'
Write-Check 'Community-Modkit' (Test-Path $uproject) $uproject
Write-Check 'DRG Season 7 .usmap' ($null -ne $usmap) $(if ($usmap) { $usmap.FullName } else { '未找到' })
Write-Check 'DRG C++ Headers.hpp' (Test-Path $headers) $headers

# 4. Visual Studio, MSVC v142, Windows SDK & .NET 4.6.2
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsInstalls = @()
if (Test-Path $vswhere) {
    $vsInstalls = & $vswhere -all -products * -property installationPath
}
$hasVs = ($vsInstalls -and $vsInstalls.Count -gt 0)
Write-Check 'Visual Studio' $hasVs $(if ($hasVs) { $vsInstalls -join '; ' } else { '未安装' })

$hasV142 = $false
$v142Detail = '未检测到 MSVC v142 (14.2x) 工具集'
if ($hasVs) {
    foreach ($inst in $vsInstalls) {
        $msvcDir = Join-Path $inst 'VC\Tools\MSVC'
        if (Test-Path $msvcDir) {
            $v142 = Get-ChildItem $msvcDir -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like '14.2*' } | Select-Object -First 1
            if ($v142) {
                $hasV142 = $true
                $v142Detail = $v142.FullName
                break
            }
        }
    }
}
Write-Check 'MSVC v142 (UE4.27)' $hasV142 $v142Detail

$winSdks = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\Include' -Directory -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name
Write-Check 'Windows 10/11 SDK' ($winSdks -and $winSdks.Count -gt 0) $(if ($winSdks) { $winSdks -join ', ' } else { '未找到' })

$net462 = Test-Path 'C:\Program Files (x86)\Reference Assemblies\Microsoft\Framework\.NETFramework\v4.6.2'
Write-Check '.NET 4.6.2 Targeting' $net462 $(if ($net462) { 'v4.6.2 已安装' } else { '未找到' })

# 5. Unreal Engine 4.27 (Custom drg-s7 or Epic Launcher)
$uePaths = @()
$epicDat = 'C:\ProgramData\Epic\UnrealEngineLauncher\LauncherInstalled.dat'
if (Test-Path $epicDat) {
    $epicJson = Get-Content $epicDat -Raw | ConvertFrom-Json
    foreach ($app in $epicJson.InstallationList) {
        if ($app.AppName -match 'UE_4\.27') {
            $uePaths += $app.InstallLocation
        }
    }
}
$ueReg = Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
if ($ueReg) {
    $ueReg.PSObject.Properties | Where-Object { $_.Name -notlike 'PS*' } | ForEach-Object {
        if ($_.Value -and (Test-Path $_.Value)) {
            $uePaths += $_.Value
        }
    }
}
foreach ($cand in @((Join-Path (Split-Path -Parent $repoRoot) 'UE_4.27_DRG'), 'D:\UE_4.27_DRG', 'C:\UE_4.27_DRG')) {
    if (Test-Path (Join-Path $cand 'Engine\Binaries\Win64\UE4Editor.exe')) {
        $uePaths += $cand
    }
}
$uePaths = $uePaths | ForEach-Object { ($_ -replace '/', '\').TrimEnd('\') } | Select-Object -Unique
$hasUe = ($uePaths -and $uePaths.Count -gt 0)
Write-Check 'Unreal Engine 4.27' $hasUe $(if ($hasUe) { $uePaths -join '; ' } else { '未安装（请按 docs/environment.md 下载 drg-s7 定制版 UE 4.27）' })
