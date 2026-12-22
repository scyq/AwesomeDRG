<#
.SYNOPSIS
    将 AwesomeDRG 仓库下的 mods/<ModName>/Content 通过 NTFS Junction 挂载到 Community-Modkit/Content/<ModName>。
.EXAMPLE
    .\scripts\link-mod.ps1 -ModName Playground
    .\scripts\link-mod.ps1 -All
#>

param(
    [string]$ModName,
    [switch]$All
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$modsRoot = Join-Path $repoRoot 'mods'
$modkitContent = Join-Path $repoRoot '.workspace\Community-Modkit\Content'

if (-not (Test-Path $modkitContent)) {
    throw "未找到 Community-Modkit Content 目录: $modkitContent"
}

function Link-SingleMod([string]$Name) {
    if ($Name -notmatch '^[A-Za-z][A-Za-z0-9_]*$') {
        throw "ModName '$Name' 不合法：UE4 资产目录名建议以字母开头，仅包含英文字母、数字和下划线（不含空格）。"
    }

    $modDir = Join-Path $modsRoot $Name
    $modContent = Join-Path $modDir 'Content'
    $modData = Join-Path $modDir 'data'
    $linkPath = Join-Path $modkitContent $Name

    New-Item -ItemType Directory -Force -Path $modContent, $modData | Out-Null

    if (Test-Path $linkPath) {
        $item = Get-Item $linkPath -Force
        if ($item.LinkType -eq 'Junction') {
            $currentTarget = ($item.Target | Select-Object -First 1)
            if ($currentTarget -ieq $modContent) {
                Write-Host "[OK]   已挂载: $linkPath -> $modContent" -ForegroundColor Green
                return
            }
            Write-Host "[WARN] 现有 Junction 指向不同路径 ($currentTarget)，请先手动检查: $linkPath" -ForegroundColor Yellow
            return
        }
        throw "目标路径已存在且不是 Junction，拒绝覆盖: $linkPath"
    }

    New-Item -ItemType Junction -Path $linkPath -Target $modContent | Out-Null
    Write-Host "[LINK] $linkPath -> $modContent" -ForegroundColor Cyan
}

if ($All) {
    if (-not (Test-Path $modsRoot)) {
        Write-Host '尚未创建任何 mods 目录。' -ForegroundColor Yellow
        exit 0
    }
    Get-ChildItem $modsRoot -Directory | ForEach-Object {
        Link-SingleMod $_.Name
    }
} elseif ($ModName) {
    Link-SingleMod $ModName
} else {
    Write-Host '用法: .\scripts\link-mod.ps1 -ModName <ModName>  或  .\scripts\link-mod.ps1 -All' -ForegroundColor Yellow
    exit 1
}
exit 0
