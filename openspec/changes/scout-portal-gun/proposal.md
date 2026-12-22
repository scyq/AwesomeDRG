## Why

我们计划在 DRG 中打造一套「四职业跨界武器库」（**CrossGameArsenal**），将其他经典游戏中的标志性武器融入 DRG 洞穴体验（侦查兵：传送门枪；工程兵：重力枪；枪手：BFG 9000；钻机手：等离子切割枪/光剑）。作为第 1 个垂直切片里程碑，我们首先落地共用武器接管底座，并优先交付**侦查兵·传送门枪（Portal Gun）**，在确保不覆盖原版 `.uasset`、不污染存档、全参数配表驱动的前提下跑通从配表/低模生成到进游戏实测的完整闭环。

## Target Classification & Multiplayer Scope

- **目标 DRG Mod 分类**：`Sandbox`（沙盒模式，涉及全新高机动传送与自定义机制，开发期与 Sandbox Utilities 配合在独立 Sandbox 存档测试；后续平衡后也可评估申报 `Approved`）。
- **联机生效范围**：**房主与客机均需安装（Required by All）**。
  - **单人 / 房主（Host）**：权威执行射线检测、传送门 Actor 生成/销毁、玩家穿越传送与动量施加，通过属性复制同步传送门位置与状态。
  - **客机（Client）**：本地播放第一人称枪模/开火反馈，通过 Server RPC 向房主请求发射蓝/橙传送门，接收复制的传送门 Actor 与自身传送后的速度/朝向同步。

## What Changes

- 新建独立 Mod 目录 `mods/CrossGameArsenal/`（通过 `.\drg.ps1 new CrossGameArsenal` 挂载至 `.workspace/Community-Modkit/Content/CrossGameArsenal`），作为四职业跨界武器库的统一载体。
- 建立「运行时装备槽位接管」底座：监听玩家角色注册，识别职业并动态接管目标装备槽（不覆写任何原版 DRG `.uasset`，不修改玩家 `SaveGame`）。
- 实现 **侦查兵（Scout）传送门枪（v0.1 核心可玩版 + 美术基础包）**：
  - 替代侦查兵 3 号槽位钩爪枪（`AGrapplingHookGun`，`EItemCategory::TraversalTool`）：按 `3` 切出时显示自研 DRG 低多边形（Low-Poly）风格传送门枪模型，屏蔽原版钩爪发射逻辑。
  - 左键发射蓝色传送门、右键发射橙色传送门、`R` 键清除当前一对传送门；支持在洞穴地形/静态表面按命中法线贴合生成传送门 Actor。
  - 当蓝门与橙门同时存在时，矮人进入任一门会被瞬移至另一门出口，按两门法线转换并保留动量（支持跳崖穿门弹射），并内置冷却与安全偏移防卡墙/无限来回穿越。
  - 提供 `mods/CrossGameArsenal/data/portal_gun_config.csv` 与 `arsenal_weapons.csv` 源表、可复现的 Python Low-Poly 网格生成脚本及 UE4 Editor Python 资产自动导入/同步脚本。

## Non-Goals（本次不做）

- 本次**不实现**工程兵（重力枪）、枪手（BFG 9000）、钻机手（切割枪/光剑）的具体逻辑（仅在 `arsenal_weapons.csv` 与底座结构中预留职业插槽，作为后续独立变更迭代）。
- 本次 v0.1 **不强制要求**传送门实时双目透视渲染（`SceneCapture2D` + `RenderTarget` 仅预留资产与配表开关，待核心传送手感验通后在 v0.2 精调渲染性能与裁剪面）。
- 本次**不支持**投射物/子弹或异虫穿门（聚焦矮人玩家穿越稳定性，搬运物与虫子穿门作为 v0.3 增强）。
- 本次**不修改**装备终端 UI、原版武器解锁树或 `USavablePrimaryDataAsset` 存档结构。

## Capabilities

### New Capabilities
- `cross-game-arsenal-core`: 四职业跨界武器库共用底座，负责 Mod 入口初始化（`InitCave` / `InitSpacerig`）、职业装备槽位运行时接管、统一配表（`arsenal_weapons.csv`）及资产自动化同步管线。
- `scout-portal-gun`: 侦查兵 3 号槽位传送门枪，包含 Low-Poly 枪模/门环资产、蓝橙传送门贴墙放置、矮人双门传送与动量守恒转换、防卡墙冷却保护及 CSV 配表驱动参数。

### Modified Capabilities
<!-- 无既有规格变更 -->

## Impact

- 新增 Mod 源码目录：`mods/CrossGameArsenal/{Content,data,raw,scripts}`（`.uasset` / `.obj` 走 Git LFS，CSV/Python/文档走纯文本 Git）。
- 新增通用 UE4 Editor Python 执行入口脚本：`scripts/run-ue-python.ps1`（供后续所有 Mod 复用一键同步表与美术资产）。
- 依赖的 DRG Season 7 原生类（查自 `Headers.hpp`）：`AFSDGameState`、`APlayerCharacter`、`UInventoryComponent`、`AItem`、`AAnimatedItem`、`AGrapplingHookGun`、`EItemCategory`。
- 不修改 `.workspace/Community-Modkit/` 任何原版文件，不影响已有 `mods/Playground/`。
