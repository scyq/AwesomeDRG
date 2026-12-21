# AGENTS.md

本文件是 **AwesomeDRG** 仓库中所有 AI 开发代理（Antigravity、Claude Code、Codex、Gemini CLI、Cursor 等）的唯一事实来源（Single Source of Truth）。开始任何非琐碎改动前，请先遵循本文档约束。

## 1. 项目定位

- **项目名称**：AwesomeDRG
- **目标游戏与引擎**：Deep Rock Galactic（DRG，Unreal Engine 4.27）
- **开发模式**：AI 驱动 + 规格驱动开发（Spec-Driven Development，基于 **OpenSpec**）
- **同步与存储**：Git + **Git LFS**（远程：`https://github.com/scyq/AwesomeDRG.git`，主分支：`main`）

## 2. 仓库结构约定

```text
.
├── AGENTS.md                 # AI 代理总规范（唯一事实来源）
├── CLAUDE.md / GEMINI.md     # 工具入口指针，指向 AGENTS.md
├── openspec/                 # OpenSpec 规格驱动开发目录
│   ├── config.yaml           # OpenSpec 项目上下文与制品规则
│   ├── specs/                # 当前已落地的正式系统/Mod 规格（正本）
│   └── changes/              # 进行中的变更提案（proposal / specs / design / tasks）
│       └── archive/          # 已归档的历史变更
├── .agent/ .claude/ .codex/ .gemini/  # 各 AI 工具的 OpenSpec skills 与 commands
├── .gitattributes            # 换行符规范与 Git LFS 追踪规则
├── .gitignore                # UE4 缓存、打包产物与工具临时文件忽略规则
└── README.md                 # 仓库说明与快速上手
```

> 随着项目推进，可按需新增 `mods/`（各 Mod 项目或模块）、`tools/` 或 `scripts/`（打包、解包、自动化脚本）、`docs/`（DRG 逆向笔记、类结构参考、Mod 知识库）等目录，并在本文档中同步更新。

## 3. OpenSpec 规格驱动工作流

本仓库已初始化 OpenSpec（schema: `spec-driven`）。

- **何时走 OpenSpec 流程**：
  - 新增一个 Mod、新增核心功能、修改多人同步/核心逻辑、调整目录或构建架构。
  - 推荐命令流：
    1. 需求探索与技术调研：`/opsx:explore`
    2. 创建变更提案与全套制品（`proposal.md`、`specs/`、`design.md`、`tasks.md`）：`/opsx:propose "<change-name>"`
    3. 按 `tasks.md` 逐步实施：`/opsx:apply`
    4. 验证完成并归档回写 `openspec/specs/`：`/opsx:archive`
- **何时可直接修改**：
  - 极小范围的文档修正、错别字、单行脚本或配置微调，无需强行创建 OpenSpec 提案。
- **核心原则**：
  - 写代码或设计蓝图前，先明确需求边界与验收场景；不要跳过设计盲目编写大量不可维护的代码。
  - 若 `openspec/specs/` 中已有相关规格，修改行为时必须检查并保持规格与实现一致。

## 4. DRG / UE 4.27 开发规范

1. **严格区分 AI 可直接交付项与 UE4 编辑器操作项**
   - **AI 可直接编写与修改**：`*.lua`（UE4SS）、`*.py` / `*.ps1`（工具与构建脚本）、C++ 源码、`.json` / `.ini` / `.uproject` / `.uplugin`、`openspec/` 与 `docs/` 文档。
   - **禁止用文本工具强行修改二进制 UE 资产**：`.uasset`、`.umap`、`.ubulk`、`.uexp` 为二进制资产，不可直接文本编辑或自动三方合并。
   - 凡涉及蓝图连线、DataTable 编辑、材质/资源导入、Cooking/Packaging 等必须在 Unreal Editor 中完成的步骤，必须在 `design.md` 和 `tasks.md` 中标注 `[UE4 Editor]`，并给出清晰、可按步骤点击操作的指引清单。

2. **DRG Mod 关键设计检查项**
   - **Mod 分类声明**：每个 Mod 提案必须明确目标分类（`Verified` 纯客户端表现 / `Approved` 玩法修改 / `Sandbox` 沙盒模式），避免误用不合规 API 导致分类升级。
   - **联机网络架构（Host / Client）**：涉及玩法或状态的 Mod 必须明确说明在 **单人**、**房主（Host）**、**客机（Client）** 三种场景下的执行位置与属性复制策略。
   - **游戏版本与资产路径**：记录引用的 DRG 原始类路径、蓝图基类与游戏版本，方便后续游戏更新后排查失效点。

3. **Git 与 Git LFS 纪律**
   - 提交前必须确认未误提交 `Saved/`、`Intermediate/`、`DerivedDataCache/`、`Binaries/`、`Exports/`、`FSD-WindowsNoEditor.pak` 或打包产物 `.pak`。
   - 新增大型二进制资源后缀前，先通过 `git lfs track "*.ext"` 更新 `.gitattributes` 再暂存文件。
   - 提交二进制资产前，用 `git lfs status` 确认大文件已正确走 LFS 指针而非直接写入普通 Git 对象库。
   - 不要在未经用户确认的情况下执行 `git push --force`、`git reset --hard` 或修改历史提交。

## 5. 环境与协作习惯

- **运行环境**：Windows 平台（默认终端为 Windows PowerShell 5.1）。编写终端命令或本地脚本时注意 PowerShell 5.1 语法兼容性（例如避免在 PowerShell 5.1 中使用 `&&` 链式语法）。
- **本地 DRG 游戏路径约定**（脚本应优先读取环境变量 `DRG_GAME_DIR`，未设置时默认使用以下路径）：
  - 游戏根目录：`C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic`
  - 核心资产包：`...\FSD\Content\Paks\FSD-WindowsNoEditor.pak`
  - 二进制目录（UE4SS 注入位置）：`...\FSD\Binaries\Win64\`
  - 运行日志目录：`...\FSD\Saved\Logs\`
  - 存档目录：`...\FSD\Saved\SaveGames\`（**严禁**任何自动化脚本修改或删除玩家原始存档）
- **本地工具链与 Season 7 Modkit 路径**（位于 `.gitignore` 忽略目录，勿提交至 Git）：
  - 独立工具：`.toolchain/FModel/`、`.toolchain/UAssetGUI/`、`.toolchain/repak/repak.exe`、`.toolchain/mintfixed/`
  - 定制版 UE 4.27 (`drg-s7`)：`D:\scyq\Game\UE_4.27_DRG\`（已注册对应 `FSD.uproject` GUID）
  - Season 7 社区 Modkit：`.workspace/Community-Modkit/`（内含 `Automation/Headers.hpp`、`Automation/AssetSnapshot.txt`、`Automation/FSD-27284476.usmap`，AI 调研 DRG 类/字段/资产路径时优先检索这些真实文件，避免凭空猜测）
  - 环境检测脚本：`scripts/check-env.ps1`，详细说明见 `docs/environment.md`
- **语言规范**：交流、文档、OpenSpec 提案/设计/任务以及必要代码注释默认使用**简体中文**；UE 类名、文件路径、代码标识符与专有名词保留英文原文。
- **提交信息风格**：推荐使用 Conventional Commits，例如：
  - `feat(mod-name): ...`
  - `fix(mod-name): ...`
  - `docs: ...`
  - `chore: ...`
  - `spec: ...`
