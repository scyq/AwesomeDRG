---
description: 构建、注入并进游戏验证指定 DRG Mod（快速迭代闭环）
---

按以下流程帮助用户快速构建并测试指定 DRG Mod（默认目标可通过用户输入或 `mods/` 目录推断）：

1. 确认目标 `<ModName>`（若未指定且 `mods/` 下只有一个目录则自动选用，否则询问用户）。
2. 若该 Mod 在 `mods/<ModName>/data/` 下有待同步的 CSV/JSON 源表变更，先校验数据格式（如字段完整性、数值范围、无语法错误），并提示用户在 UE 编辑器中 Reimport（或运行对应的 UE Editor Python 同步脚本）后按 `Ctrl + Shift + S` 保存资产。
3. 在仓库根目录执行快捷构建/注入命令：
   - 仅打包检查：`.\drg.ps1 build <ModName>`
   - 打包 + `mintfixed` 注入 + 启动 DRG：`.\drg.ps1 test <ModName>`（如需同时挂载 Sandbox Utilities，加 `-WithSandbox`）
4. 若 Cook、打包或进游戏报错，读取以下日志协助定位：
   - Cook 日志：`.workspace\Community-Modkit\Saved\Logs\FSD.log`
   - 游戏运行日志：`C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic\FSD\Saved\Logs\FSD.log`
   - `mintfixed` 日志：`%APPDATA%\mint\data\mint.log`
