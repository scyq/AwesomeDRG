## 1. Mod 脚手架与数据驱动源表（AI 自动交付）

- [x] 1.1 [Code] 通过 `.\drg.ps1 new CrossGameArsenal` 创建 `mods/CrossGameArsenal/{Content,data,raw,scripts}` 并挂载 NTFS Junction 至 `.workspace/Community-Modkit/Content/CrossGameArsenal`
- [x] 1.2 [Code] 创建四职业跨界武器注册表 `mods/CrossGameArsenal/data/arsenal_weapons.csv` 与侦查兵传送门枪参数源表 `mods/CrossGameArsenal/data/portal_gun_config.csv`
- [x] 1.3 [Code] 编写低多边形网格生成脚本 `mods/CrossGameArsenal/scripts/generate_portal_meshes.py` 并生成 `SM_PortalGun_LowPoly.obj`（4 材质槽）、`SM_PortalRing_LowPoly.obj` 与 `SM_PortalSurface_Disc.obj`（含 `.mtl`）

## 2. UE4 Editor Python 资产自动导入与同步管线（AI 自动交付）

- [x] 2.1 [Code] 编写通用 UE4 Editor Python 启动脚本 `scripts/run-ue-python.ps1` 并集成至 `drg.ps1`（`.\drg.ps1 py <script>`）
- [x] 2.2 [Code] 编写 `mods/CrossGameArsenal/scripts/sync_ue_assets.py`，自动导入 3 个 Low-Poly `.obj` 为 UE4 `StaticMesh`、生成 6 个配套材质（含蓝/橙发光与动态核心色）、生成 `RT_PortalBlue`/`RT_PortalOrange` 以及创建 4 个蓝图壳（`InitCave`、`BP_ArsenalManager`、`BP_PortalGunComponent`、`BP_PortalActor`）
- [x] 2.3 [Code] 运行 `sync_ue_assets.py` 生成并校验 `.uasset` 资产已正确落盘至 `mods/CrossGameArsenal/Content/`（且通过 Git LFS 规则匹配）
- [x] 2.4 [Code] 编写极简可逐项照做的 `[UE4 Editor]` 蓝图连线与预览手册 `mods/CrossGameArsenal/BLUEPRINT_GUIDE.md`

## 3. UE4 编辑器内配表导入、视觉预览与最小蓝图连线（已升级由 AwesomeBPGen 全自动生成）

- [x] 3.1 [Code/AwesomeBPGen] 自动生成 `Content/CrossGameArsenal/Data/ST_PortalGunConfig` 并导入 `mods/CrossGameArsenal/data/portal_gun_config.csv` 为 `DT_PortalGunConfig`
- [ ] 3.2 [UE4 Editor] 在编辑器视口或游戏内预览 `SM_PortalGun_LowPoly`、`SM_PortalRing_LowPoly` 与蓝/橙发光材质效果，按喜好微调颜色/发光强度
- [x] 3.3 [Code/AwesomeBPGen] 自动生成并零报错编译 `InitCave`、`BP_ArsenalManager`、`BP_PortalGunController` 与 `BP_PortalActor` 全部蓝图逻辑（`BS_UpToDate`）

## 4. 打包、进游戏实测与迭代验证

- [x] 4.1 [Verify] 运行 `.\drg.ps1 test CrossGameArsenal -WithSandbox` 完成 Cook、`.pak` 打包（确认无误打包原版目录）与 `mintfixed` 注入并启动 DRG
- [x] 4.2 [Verify] v0.1 进真 DRG 实测跑通（按 `3` 切枪、左/右键开蓝橙门、穿门动量弹射），并定位出 4 项 v0.2 优化项

## 5. v0.2 体验升级与通用知识沉淀

- [x] 5.1 [Code/AwesomeBPGen] 修复持枪横置（实测 `SK_Pistol_GrapplingGun_01` 前向为 `+Y`，对齐 `FP_Rotation=(0,90,0)`、`FP_Offset=(0,-2,7)`、`FP_Scale=0.85` 并同步至 TP 网格）与切枪消失（原版模型改用 `SetRenderInMainPass(false)` + `ReceiveTick` O(1) 状态守护与自愈）
- [x] 5.2 [Code/AwesomeBPGen] 放大传送门尺寸（`PortalScale = 1.75`，触发盒加厚至 `75×92×132`）并抽离 `PortalScale`、`EnableSceneCapture`、`FallImmunityDuration` 至 `portal_gun_config.csv`
- [x] 5.3 [Code/AwesomeBPGen] 实装实时门内透视渲染（16:9 `960×540` `RT_PortalBlue`/`RT_PortalOrange` + `ScreenPosition(ViewportUV)` + 边缘光晕融合 + 安全前置 `PortalCamera` 绕开 DRG 无 `r.AllowGlobalClipPlane` 限制）与零体积原版 SFX/VFX（射击/开门/传送音效 + 虫洞与护盾粒子）
- [x] 5.4 [Code/AwesomeBPGen] 实装穿门后摔落/伤害缓冲保护（`FallImmunityDuration = 4.0s` + `TeleportCooldown = 0.60s`，跨门连跳自动续杯，绝不覆写 Sandbox 无敌，EndPlay 安全回收）
- [x] 5.5 [Docs] 沉淀通用 DRG Mod 工程化经验至 `docs/drg-modding-playbook.md` 并在 `AGENTS.md` / `README.md` 建立索引
- [ ] 5.6 [Verify] v0.2 真机进洞穴实测确认：枪模正向持握且多次切枪不消失、双门实时透视画面清晰无穿岩、音效与粒子触发、门尺寸舒适且高空穿门落地无摔死
