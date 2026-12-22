# CrossGameArsenal（四职业跨界武器库）

将经典跨界武器以 **DRG 低多边形（Low-Poly）美学 + 全配表数据驱动 + 零原版覆盖** 架构引入 Deep Rock Galactic Season 7。

## 当前路线图

| 阶段 | 职业 | 武器 | 槽位 | 状态 |
| :--- | :--- | :--- | :--- | :--- |
| **Phase 1** | 侦查兵 (Scout) | **Portal Gun（传送门枪）** | 3 号槽位（替代钩爪 `AGrapplingHookGun`） | 进行中（`openspec/changes/scout-portal-gun`） |
| Phase 2 | 工程兵 (Engineer) | Gravity Gun（重力枪） | 待定 | 已在 `arsenal_weapons.csv` 预留 |
| Phase 3 | 枪手 (Gunner) | BFG 9000 | 待定 | 已在 `arsenal_weapons.csv` 预留 |
| Phase 4 | 钻机手 (Driller) | Plasma Cutter / Lightsaber | 待定 | 已在 `arsenal_weapons.csv` 预留 |

## 目录说明

- `data/`：策划与 AI 维护的唯一源表（`arsenal_weapons.csv`、`portal_gun_config.csv`）
- `raw/`：低多边形 `.obj` / `.mtl` 原始网格（由 `scripts/generate_portal_meshes.py` 可复现生成，也可随时替换为自定义 `.fbx`）
- `scripts/`：网格生成脚本与 UE4 Editor Python 资产自动导入同步脚本
- `Content/`：通过 NTFS Junction 映射到 `.workspace/Community-Modkit/Content/CrossGameArsenal/` 的 UE4 资产（走 Git LFS）
- `BLUEPRINT_GUIDE.md`：最小 `[UE4 Editor]` 蓝图节点连线清单

## 快捷工作流

```powershell
# 1. 重新生成 Low-Poly 模型（可选）
python mods\CrossGameArsenal\scripts\generate_portal_meshes.py

# 2. 自动导入模型、创建材质与蓝图壳到 UE 工程
.\drg.ps1 py mods\CrossGameArsenal\scripts\sync_ue_assets.py

# 3. 打开 UE 编辑器预览美术 / 连蓝图 / Ctrl+Shift+S 保存
.\drg.ps1 editor

# 4. 一键 Cook -> 打包 -> 注入并附带 Sandbox Utilities 进游戏试枪！
.\drg.ps1 test CrossGameArsenal -WithSandbox
```
