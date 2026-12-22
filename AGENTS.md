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
├── drg.ps1                   # 日常开发/打包/注入/日志快捷指令总入口
├── mods/                     # ★ 个人 Mod 正本（进 Git / Git LFS）
│   └── <ModName>/
│       ├── Content/          # UE 资产（通过 NTFS Junction 挂载至 Community-Modkit/Content/<ModName>）
│       ├── data/             # 给 AI 与策划直接维护的 CSV / JSON 源表
│       └── README.md         # Mod 说明、分类与入口
├── scripts/                  # 环境检查、Junction 挂载、Cook & 打包、一键测试脚本
├── docs/                     # 环境手册（environment.md）、工作流手册（workflow.md）与实战经验手册（drg-modding-playbook.md）
├── openspec/                 # OpenSpec 规格驱动开发目录
│   ├── config.yaml           # OpenSpec 项目上下文与制品规则
│   ├── specs/                # 当前已落地的正式系统/Mod 规格（正本）
│   └── changes/              # 进行中的变更提案（proposal / specs / design / tasks）
│       └── archive/          # 已归档的历史变更
├── .agent/ .claude/ .codex/ .gemini/  # 各 AI 工具的 OpenSpec 与 drg-test workflows/skills
├── .gitattributes            # 换行符规范与 Git LFS 追踪规则
├── .gitignore                # UE4 缓存、.toolchain/、.workspace/、Output/ 等忽略规则
└── README.md                 # 仓库说明与快速上手
```

> 本地运行壳与工具全部位于 `.gitignore` 忽略目录，绝不提交进 Git：`.toolchain/`（FModel / UAssetGUI / repak / mintfixed）、`.workspace/Community-Modkit/`（FSD 虚幻工程壳）、`Output/`（Cook 散文件与 `.pak` 产物）；定制引擎位于仓库同级 `D:\scyq\Game\UE_4.27_DRG\`。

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

2. **核心协作哲学：数据驱动 + 极速迭代**
   - **用户聚焦**：玩法设计、配表（`mods/<ModName>/data/*.csv|*.json`）、在 UE 4.27 编辑器内预览美术/UI 效果、进真实 DRG 游戏验证手感。
   - **AI 聚焦**：OpenSpec 规格与架构设计、检索 `Headers.hpp` / `AssetSnapshot.txt` 确认 DRG 原生类与路径、生成与校验源数据表、编写 UE4 Editor Python 自动化同步脚本（`EditorScriptingUtilities` + `PythonScriptPlugin` 已启用）、维护 Cook / 打包 / 注入脚本与排错日志分析。
   - **数据分层规范**：
     - 批量数值、词条、波次、文本 → 优先以 `mods/<ModName>/data/` 下的 `CSV/JSON` 为唯一源数据，再导入/同步至 UE `DataTable`（避免把大量配置硬编码进蓝图节点）；
     - 涉及模型/贴图/音效/粒子/蓝图类引用的装配结构 → 使用 UE `DataAsset`；
     - 玩家运行时可调参数 → 优先接入 `ModHub` / `SaveGame`。
   - **测试与预览边界**：
     - `Community-Modkit` 中的 DRG C++ 类由 `Suzie` 从 `.jmap` 生成，**只有类/函数签名存根而无官方 C++ 实现**；
     - **UE 编辑器内仅用于**：UI/UMG 排版、模型/材质/动画/粒子视觉预览、蓝图编译检查与纯 UE 逻辑校验；
     - **真实玩法验证必须**：保存资产（`Ctrl + Shift + S`）→ 运行 `.\drg.ps1 test <ModName>`（Cook → 打包 `.pak` → `mintfixed` 注入 → 启动真 DRG 游戏，可加 `-WithSandbox` 配合 Sandbox Utilities 速测）。

3. **目录隔离与原生入口规范**
   - 每个 Mod 源码保存在 `mods/<ModName>/Content/`，通过 `.\drg.ps1 link <ModName>` 建立 NTFS Junction 挂载到 `.workspace/Community-Modkit/Content/<ModName>`（切勿在 UE 编辑器中直接删除或重命名顶级 Junction 目录本身）。
   - DRG 原生蓝图入口直接位于 `Content/<ModName>/InitSpacerig` 与 `Content/<ModName>/InitCave`（不在中间多套 `Mods/` 目录）。
   - 严禁修改 `Community-Modkit` 原版 22 个只读挂载目录，严禁将其移出 `DirectoriesToNeverCook`，严禁开启 `Use Pak File` 或 `Share Material Shader Code`。

4. **DRG Mod 关键设计检查项**
   - **Mod 分类声明**：每个 Mod 提案必须明确目标分类（`Verified` 纯客户端表现 / `Approved` 玩法修改 / `Sandbox` 沙盒模式），避免误用不合规 API 导致分类升级。
   - **联机网络架构（Host / Client）**：涉及玩法或状态的 Mod 必须明确说明在 **单人**、**房主（Host）**、**客机（Client）** 三种场景下的执行位置与属性复制策略。
   - **游戏版本与资产路径**：记录引用的 DRG 原始类路径、蓝图基类与游戏版本，方便后续游戏更新后排查失效点。

5. **Git 与 Git LFS 纪律**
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
  - 环境检测与日常快捷指令：`.\drg.ps1 help`（集成 `check`、`new`/`link`、`editor`、`build`、`test`、`sandbox`、`logs`、`clean-game`），详细说明见 `docs/environment.md`、`docs/workflow.md` 与 `docs/drg-modding-playbook.md`（DRG Season 7 避坑与通用架构沉淀，开发新 Mod 前建议必读）
- **语言规范**：交流、文档、OpenSpec 提案/设计/任务以及必要代码注释默认使用**简体中文**；UE 类名、文件路径、代码标识符与专有名词保留英文原文。
- **提交信息风格**：推荐使用 Conventional Commits，例如：
  - `feat(mod-name): ...`
  - `fix(mod-name): ...`
  - `docs: ...`
  - `chore: ...`
  - `spec: ...`
