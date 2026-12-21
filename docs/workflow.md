# DRG Mod 日常开发与快捷迭代手册

本仓库针对**「配表 + UE 编辑器预览美术/UI + 进游戏极速实测」**的核心工作流设计，所有常用操作均收敛到根目录的 [`drg.ps1`](../drg.ps1)。

---

## 1. 常用快捷指令一览

在仓库根目录（`D:\scyq\Game\DRG`）的 PowerShell 中执行：

| 命令 | 作用 |
| :--- | :--- |
| `.\drg.ps1 help` | 查看完整命令清单 |
| `.\drg.ps1 check` | 检查全部 13 项本地开发环境状态 |
| `.\drg.ps1 new <ModName>` | 新建 `mods/<ModName>/{Content,data}` 并通过 Junction 挂入 FSD 工程 |
| `.\drg.ps1 link -All` | 换季重拉 `Community-Modkit` 后，一键重新挂载仓库下所有 Mod |
| `.\drg.ps1 editor` | 打开 Season 7 UE 4.27 Modkit 编辑器 |
| `.\drg.ps1 build <ModName>` | 增量 Cook（加 `-Full` 全量 Cook）并用 `UnrealPak` 打包到 `Output/<ModName>/<ModName>.pak` |
| `.\drg.ps1 test <ModName>` | **最常用**：一键 Cook → 打包 `.pak` → `mintfixed` 注入 → 启动 DRG 进游戏测试 |
| `.\drg.ps1 test <ModName> -WithSandbox` | 同上，并同时注入 `Mod Hub + DRGLib + Sandbox Utilities` 沙盒测试工具（需先完成一次第 3 节的 token 配置） |
| `.\drg.ps1 sandbox` | 打开 `mintfixed` 并将 Sandbox Utilities 三件套链接复制到剪贴板 |
| `.\drg.ps1 logs` | 实时监听游戏运行日志 `FSD.log` |
| `.\drg.ps1 clean-game` | 移除 `mintfixed` 注入的 `mods_P.pak`，一键恢复纯净原版（不动存档） |
| `.\drg.ps1 mint` / `fmodel` / `uasset` | 快速打开对应图形化工具 |

> 在 Antigravity 对话中也可以使用 `/drg-test` 工作流让 AI 协助校验源表、触发构建并排查日志。

---

## 2. 推荐日常迭代闭环（配表 + 美术预览 + 真游戏验证）

1. **改数据（配表）**：直接编辑 `mods/<ModName>/data/*.csv` 或 `*.json`（或让 AI 批量生成、调整数值并跑平衡校验）。
2. **预览与保存（UE 编辑器）**：
   - 在 UE 编辑器中对对应 `DataTable` 点 **Reimport**（或运行对应 UE Python 同步脚本）；
   - 在编辑器视口里直接预览 UI 布局、模型、贴图、材质、粒子和动画效果（注意：**UE 编辑器内无法直接 Play 测 DRG 玩法逻辑**，因 `Suzie` 生成的是无 C++ 实现的存根）；
   - 确认蓝图 `Compile` 全绿后，按 **`Ctrl + Shift + S`** 保存全部修改（自动落盘到本仓库 `mods/<ModName>/Content/`）。
3. **进真游戏秒测**：
   ```powershell
   .\drg.ps1 test Playground
   ```
   - 自动增量 Cook → 打出纯净 `.pak`（仅含 `<ModName>` 与 `AssetRegistry.bin`）→ `mintfixed` 注入 → 自动拉起 Steam DRG。
   - 若出现蓝图崩溃，`mintfixed` 内置的 `BP-Crash-Reporter` 与 `.\drg.ps1 logs` 会直接给出定位信息。

---

## 3. Sandbox Utilities 首次配置（一次性，约 30 秒）

`Sandbox Utilities`（一键刷怪、无敌、无限弹药、切洞穴）依赖 `Mod Hub` 与 `DRGLib`，均托管在 `mod.io`。由于 `mod.io` 下载接口要求个人访问令牌（Personal Access Token），只需在 `mintfixed` 界面配置一次：

1. 运行 `.\drg.ps1 sandbox`（会自动打开 `mintfixed`，并把以下 3 个链接复制到剪贴板）：
   - `https://mod.io/g/drg/m/mod-hub`
   - `https://mod.io/g/drg/m/drglib`
   - `https://mod.io/g/drg/m/sandbox-utilities`
2. 浏览器访问 `https://mod.io/me/access` 登录并生成一个免费的 **OAuth / Personal Access Token**，粘贴到 `mintfixed` 设置中保存。
3. 在 `mintfixed` 中粘贴上述 3 个 Mod 链接并点击 **Apply / Integrate**（或之后直接用命令行 `.\drg.ps1 test <ModName> -WithSandbox` 一键附带它们）。
4. 进游戏选择**独立 Sandbox 测试存档**，按 **`H`** 打开 Mod Hub → **Sandbox Utilities** 即可使用。

> **离线测本地自研 Mod 不需要任何 mod.io 令牌**：直接跑 `.\drg.ps1 test <ModName>` 即可 100% 离线打包并注入。
