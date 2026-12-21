# AwesomeDRG

Deep Rock Galactic（DRG / Unreal Engine 4.27）Mod 开发仓库，采用 **Git + Git LFS** 管理资源，并内置 **OpenSpec + AGENTS.md** 规格驱动的 AI 协作开发架构。

Rock and Stone!

## AI 开发架构

本仓库面向高频 AI 辅助开发设计，核心入口如下：

- **[AGENTS.md](./AGENTS.md)**：所有 AI 代理的统一规范入口（唯一事实来源），同时提供 [CLAUDE.md](./CLAUDE.md) 与 [GEMINI.md](./GEMINI.md) 入口指针。
- **[openspec/](./openspec/)**：基于 [OpenSpec](https://github.com/Fission-AI/OpenSpec) 的规格驱动开发（SDD）体系：
  - `openspec/config.yaml`：项目上下文与 `proposal / specs / design / tasks` 制品规则。
  - `openspec/specs/`：正式生效的 Mod / 系统规格正本。
  - `openspec/changes/`：进行中的变更提案与历史归档（`archive/`）。
- **多工具 OpenSpec 集成**：已为 **Antigravity**（`.agent/`）、**Claude Code**（`.claude/`）、**Codex**（`.codex/`）和 **Gemini CLI**（`.gemini/`）生成对应的 skills 与 slash commands。

### 常用 OpenSpec 工作流

- `/opsx:explore`：调研想法、梳理 DRG 机制与技术可行性
- `/opsx:propose "<change-name>"`：创建变更提案并生成 `proposal.md`、`specs/`、`design.md`、`tasks.md`
- `/opsx:apply`：按任务清单逐步实施
- `/opsx:archive`：验收完成后归档并合并更新 `openspec/specs/`

如需添加其他 AI 工具（如 Cursor、GitHub Copilot 等），可运行：

```bash
openspec init --tools "antigravity,claude,codex,gemini,cursor"
```

## Git & Git LFS 说明

本仓库已启用 **Git LFS**，[`.gitattributes`](./.gitattributes) 中预配置了常见 UE4 与 Mod 二进制资源类型（`.uasset`、`.umap`、纹理、3D 模型、音频、视频、字体、压缩包等）。

- 克隆仓库前请确保已安装并启用 Git LFS：
  ```bash
  git lfs install
  git clone https://github.com/scyq/AwesomeDRG.git
  ```
- 新增需要由 LFS 托管的后缀：
  ```bash
  git lfs track "*.ext"
  ```
- 打包产物（`.pak`、`.ucas`、`.utoc`、`Saved/`、`Intermediate/`、`DerivedDataCache/`、`Binaries/`、`Exports/` 等）默认已在 [`.gitignore`](./.gitignore) 中忽略，避免占用仓库与 GitHub LFS 配额。
