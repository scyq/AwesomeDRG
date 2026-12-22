## 1. Mod 脚手架与数据驱动源表（AI 自动交付）

- [x] 1.1 [Code] 通过 `.\drg.ps1 new CrossGameArsenal` 创建 `mods/CrossGameArsenal/{Content,data,raw,scripts}` 并挂载 NTFS Junction 至 `.workspace/Community-Modkit/Content/CrossGameArsenal`
- [x] 1.2 [Code] 创建四职业跨界武器注册表 `mods/CrossGameArsenal/data/arsenal_weapons.csv` 与侦查兵传送门枪参数源表 `mods/CrossGameArsenal/data/portal_gun_config.csv`
- [x] 1.3 [Code] 编写低多边形网格生成脚本 `mods/CrossGameArsenal/scripts/generate_portal_meshes.py` 并生成 `SM_PortalGun_LowPoly.obj`（4 材质槽）、`SM_PortalRing_LowPoly.obj` 与 `SM_PortalSurface_Disc.obj`（含 `.mtl`）

## 2. UE4 Editor Python 资产自动导入与同步管线（AI 自动交付）

- [x] 2.1 [Code] 编写通用 UE4 Editor Python 启动脚本 `scripts/run-ue-python.ps1` 并集成至 `drg.ps1`（`.\drg.ps1 py <script>`）
- [x] 2.2 [Code] 编写 `mods/CrossGameArsenal/scripts/sync_ue_assets.py`，自动导入 3 个 Low-Poly `.obj` 为 UE4 `StaticMesh`、生成 6 个配套材质（含蓝/橙发光与动态核心色）、生成 `RT_PortalBlue`/`RT_PortalOrange` 以及创建 4 个蓝图壳（`InitCave`、`BP_ArsenalManager`、`BP_PortalGunComponent`、`BP_PortalActor`）
- [x] 2.3 [Code] 运行 `sync_ue_assets.py` 生成并校验 `.uasset` 资产已正确落盘至 `mods/CrossGameArsenal/Content/`（且通过 Git LFS 规则匹配）
- [x] 2.4 [Code] 编写极简可逐项照做的 `[UE4 Editor]` 蓝图连线与预览手册 `mods/CrossGameArsenal/BLUEPRINT_GUIDE.md`

## 3. UE4 编辑器内配表导入、视觉预览与最小蓝图连线（用户 + 编辑器）

- [ ] 3.1 [UE4 Editor] 在 `Content/CrossGameArsenal/Data/` 创建行结构体 `ST_PortalGunConfig` 并导入 `mods/CrossGameArsenal/data/portal_gun_config.csv` 为 `DT_PortalGunConfig`
- [ ] 3.2 [UE4 Editor] 在编辑器视口预览 `SM_PortalGun_LowPoly`、`SM_PortalRing_LowPoly` 与蓝/橙发光材质效果，按喜好微调颜色/发光强度
- [ ] 3.3 [UE4 Editor] 按 `BLUEPRINT_GUIDE.md` 补全 `InitCave`、`BP_ArsenalManager`、`BP_PortalGunComponent` 与 `BP_PortalActor` 的核心蓝图节点，确认全部 `Compile` 通过并按 `Ctrl+Shift+S` 保存

## 4. 打包、进游戏实测与迭代验证

- [ ] 4.1 [Verify] 运行 `.\drg.ps1 test CrossGameArsenal -WithSandbox` 完成 Cook、`.pak` 打包（确认无误打包原版目录）与 `mintfixed` 注入并启动 DRG
- [ ] 4.2 [Verify] 使用侦查兵进入单人 Sandbox 洞穴：按 `3` 验证低模传送门枪显示且原版钩爪不触发；测试左键蓝门、右键橙门、`R` 键清除、跳崖穿门动量弹射与防卡墙冷却
- [ ] 4.3 [Verify] 微调 `portal_gun_config.csv`（持枪偏移/缩放、弹射倍率、冷却）后 Reimport 并复测，确认数据驱动迭代闭环通畅
