<#
.SYNOPSIS
    AwesomeDRG 快捷指令统一入口。
.EXAMPLE
    .\drg.ps1 help
    .\drg.ps1 check
    .\drg.ps1 new MyFirstMod
    .\drg.ps1 editor
    .\drg.ps1 build Playground
    .\drg.ps1 test Playground
    .\drg.ps1 test Playground -WithSandbox
    .\drg.ps1 sandbox
    .\drg.ps1 logs
    .\drg.ps1 clean-game
#>

param(
    [Parameter(Position = 0)]
    [string]$Command = 'help',

    [Parameter(Position = 1)]
    [string]$Target,

    [switch]$All,
    [switch]$Full,
    [switch]$SkipCook,
    [switch]$SkipBuild,
    [switch]$WithSandbox,
    [switch]$NoLaunch,
    [string]$Profile
)

$ErrorActionPreference = 'Stop'

$repoRoot = $PSScriptRoot
$scriptsDir = Join-Path $repoRoot 'scripts'
$drgDir = if ($env:DRG_GAME_DIR) { $env:DRG_GAME_DIR } else { 'C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic' }
$engineRoot = if ($env:DRG_UE_DIR) { $env:DRG_UE_DIR } else { Join-Path (Split-Path -Parent $repoRoot) 'UE_4.27_DRG' }

function Show-Help {
    Write-Host ''
    Write-Host 'AwesomeDRG 快捷指令 (.\drg.ps1 <command>)' -ForegroundColor Cyan
    Write-Host '============================================================'
    Write-Host '  check                         检查全部 13 项本地开发环境'
    Write-Host '  new <ModName>                 新建 Mod 目录结构并挂载进 FSD 工程'
    Write-Host '  link <ModName> | -All         将仓库 mods/ 目录联接挂入 Community-Modkit'
    Write-Host '  editor                        打开 Season 7 UE 4.27 Modkit 编辑器'
    Write-Host '  build <ModName> [-Full]       Cook 并打包 .pak 到 Output/<ModName>/'
    Write-Host '  py <ScriptPath>               无头运行 UE4 Editor Python 资产同步脚本'
    Write-Host '  test <ModName> [-WithSandbox] 一键构建 -> mintfixed 注入 -> 启动游戏测试'
    Write-Host '  sandbox [-NoLaunch]           一键注入 Sandbox Utilities 沙盒三件套（默认拉起游戏）'
    Write-Host '  mint | fmodel | uasset        快速打开对应图形化工具'
    Write-Host '  logs                          实时监听 DRG 运行日志 (FSD.log)'
    Write-Host '  clean-game                    移除 mintfixed 注入的 mods_P.pak 恢复纯净原版'
    Write-Host ''
    Write-Host '日常高频迭代示例：' -ForegroundColor Green
    Write-Host '  1) 改完表 / 在 UE 编辑器按 Ctrl+Shift+S 保存'
    Write-Host '  2) .\drg.ps1 test Playground'
    Write-Host ''
}

switch ($Command.ToLowerInvariant()) {
    'help' {
        Show-Help
    }
    'check' {
        & (Join-Path $scriptsDir 'check-env.ps1')
    }
    { $_ -in @('new', 'link') } {
        if ($All) {
            & (Join-Path $scriptsDir 'link-mod.ps1') -All
        } elseif ($Target) {
            & (Join-Path $scriptsDir 'link-mod.ps1') -ModName $Target
            $readmePath = Join-Path $repoRoot "mods\$Target\README.md"
            if (-not (Test-Path $readmePath)) {
                @"
# $Target

- **UE 逻辑路径**：``/Game/$Target/``
- **资产物理路径**：``mods/$Target/Content/``
- **源数据表目录**：``mods/$Target/data/``
"@ | Set-Content -Path $readmePath -Encoding UTF8
            }
        } else {
            Write-Host '请提供 Mod 名称，例如: .\drg.ps1 new MyFirstMod 或 .\drg.ps1 link -All' -ForegroundColor Yellow
            exit 1
        }
    }
    'editor' {
        $uproject = Join-Path $repoRoot '.workspace\Community-Modkit\FSD.uproject'
        $ueEditor = Join-Path $engineRoot 'Engine\Binaries\Win64\UE4Editor.exe'
        if (-not (Test-Path $ueEditor)) { throw "未找到 UE4Editor.exe: $ueEditor" }
        Start-Process -FilePath $ueEditor -ArgumentList "`"$uproject`""
        Write-Host "已启动 UE 4.27 Modkit 编辑器: $uproject" -ForegroundColor Green
    }
    'py' {
        if (-not $Target) { Write-Host '请指定 Python 脚本路径，例如: .\drg.ps1 py mods\CrossGameArsenal\scripts\sync_ue_assets.py' -ForegroundColor Yellow; exit 1 }
        & (Join-Path $scriptsDir 'run-ue-python.ps1') -Script $Target
    }
    'build' {
        if (-not $Target) { Write-Host '请指定 Mod 名称，例如: .\drg.ps1 build Playground' -ForegroundColor Yellow; exit 1 }
        $p = @{ ModName = $Target }
        if ($Full) { $p['Full'] = $true }
        if ($SkipCook) { $p['SkipCook'] = $true }
        & (Join-Path $scriptsDir 'build-mod.ps1') @p
    }
    'test' {
        if (-not $Target) { Write-Host '请指定 Mod 名称，例如: .\drg.ps1 test Playground' -ForegroundColor Yellow; exit 1 }
        $p = @{ ModName = $Target }
        if ($SkipBuild) { $p['SkipBuild'] = $true }
        if ($Full) { $p['Full'] = $true }
        if ($WithSandbox) { $p['WithSandbox'] = $true }
        if ($NoLaunch) { $p['NoLaunch'] = $true }
        if ($Profile) { $p['Profile'] = $Profile }
        & (Join-Path $scriptsDir 'test-mod.ps1') @p
    }
    'sandbox' {
        $mintExe = Join-Path $repoRoot '.toolchain\mintfixed\mintfixed_2.1.1-windows-x86_64.exe'
        $fsdPak = Join-Path $drgDir 'FSD\Content\Paks\FSD-WindowsNoEditor.pak'
        $sandboxDir = Join-Path $repoRoot '.toolchain\sandbox-mods'
        $localSandboxZips = Get-ChildItem $sandboxDir -Filter '*.zip' -File -ErrorAction SilentlyContinue | Sort-Object Name
        if ($localSandboxZips -and $localSandboxZips.Count -gt 0) {
            Write-Host '=== 正在注入本地缓存的 Sandbox Utilities 沙盒套件 ===' -ForegroundColor Cyan
            $localSandboxZips | ForEach-Object { Write-Host "  + $($_.Name)" -ForegroundColor DarkCyan }
            $modArgs = ($localSandboxZips | ForEach-Object { "`"$($_.FullName)`"" }) -join ' '
            $argStr = "integrate -f `"$fsdPak`" -m $modArgs"
            $outLog = Join-Path $repoRoot '.toolchain\mintfixed\_last_stdout.txt'
            $errLog = Join-Path $repoRoot '.toolchain\mintfixed\_last_stderr.txt'
            $proc = Start-Process -FilePath $mintExe -ArgumentList $argStr -Wait -PassThru -NoNewWindow -RedirectStandardOutput $outLog -RedirectStandardError $errLog
            $errText = Get-Content $errLog -Raw -ErrorAction SilentlyContinue
            Remove-Item $outLog, $errLog -ErrorAction SilentlyContinue
            if ($proc.ExitCode -ne 0) {
                if ($errText) { Write-Host $errText -ForegroundColor Red }
                throw "mintfixed 注入失败（ExitCode=$($proc.ExitCode)）"
            }
            Write-Host '[OK] Sandbox Utilities 套件已注入游戏！进游戏后请使用 Sandbox 存档并按 H 打开 Mod Hub。' -ForegroundColor Green
            if (-not $NoLaunch) {
                Start-Process 'steam://rungameid/548430'
            }
        } else {
            $urlsFile = Join-Path $scriptsDir 'sandbox-mods.txt'
            $urls = Get-Content $urlsFile -ErrorAction SilentlyContinue
            Write-Host '未检测到本地 .toolchain\sandbox-mods\*.zip，已打开 mintfixed 并复制 mod.io 链接：' -ForegroundColor Yellow
            $urls | ForEach-Object { Write-Host "  $_" -ForegroundColor White }
            try { ($urls -join "`r`n") | Set-Clipboard } catch {}
            Start-Process -FilePath $mintExe
        }
    }
    'mint' {
        Start-Process -FilePath (Join-Path $repoRoot '.toolchain\mintfixed\mintfixed_2.1.1-windows-x86_64.exe')
    }
    'fmodel' {
        Start-Process -FilePath (Join-Path $repoRoot '.toolchain\FModel\FModel.exe')
    }
    'uasset' {
        Start-Process -FilePath (Join-Path $repoRoot '.toolchain\UAssetGUI\UAssetGUI.exe')
    }
    'logs' {
        $logFile = Join-Path $drgDir 'FSD\Saved\Logs\FSD.log'
        if (-not (Test-Path $logFile)) {
            Write-Host "尚未找到日志文件: $logFile（请先启动一次游戏）" -ForegroundColor Yellow
            exit 1
        }
        Write-Host "正在实时监听日志 (Ctrl+C 退出): $logFile" -ForegroundColor Cyan
        Get-Content -Path $logFile -Tail 50 -Wait
    }
    'clean-game' {
        $removed = @()
        $targets = @(
            (Join-Path $drgDir 'FSD\Content\Paks\mods_P.pak')
            (Join-Path $drgDir 'FSD\Binaries\Win64\x3daudio1_7.dll')
            (Join-Path $drgDir 'FSD\Binaries\Win64\mintfixed-bpcrash')
        )
        foreach ($t in $targets) {
            if (Test-Path $t) {
                Remove-Item -Recurse -Force $t
                $removed += $t
            }
        }
        if ($removed.Count -gt 0) {
            Write-Host '[OK] 已移除以下 mintfixed 注入文件（游戏已恢复纯净原版，存档未触动）：' -ForegroundColor Green
            $removed | ForEach-Object { Write-Host "  - $_" }
        } else {
            Write-Host '[OK] 游戏目录当前已为纯净原版状态。' -ForegroundColor Green
        }
    }
    default {
        Write-Host "未知命令: $Command" -ForegroundColor Red
        Show-Help
        exit 1
    }
}
