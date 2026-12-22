## Context

本项目为 **AwesomeDRG**（Deep Rock Galactic Season 7，Unreal Engine 4.27，`Community-Modkit`）。
用户明确提出两大目标：
1. 打造**四职业跨界武器库（CrossGameArsenal）**：侦查兵（传送门枪）、工程兵（重力枪）、枪手（BFG 9000）、钻机手（等离子切割枪/光剑），首期以**侦查兵·传送门枪**（替代 3 号槽位钩爪枪）作为第 1 个完整垂直切片。
2. 坚持**数据驱动 + 低操作负担**：用户聚焦配表（`CSV/JSON`）、在 UE 编辑器预览美术/材质与进游戏验手感；AI 负责 OpenSpec、查 `Headers.hpp`、自动生成 Low-Poly 网格、编写 UE4 Editor Python 资产导入脚本、打包脚本与极简 `[UE4 Editor]` 蓝图连线清单。

基于 `.workspace/Community-Modkit/Automation/Headers.hpp` 与 `AssetSnapshot.txt` 的真实 Season 7 检索结果：
- 侦查兵 3 号槽位对应 `EItemCategory::TraversalTool`（枚举值 `2`），实例基类为 `AGrapplingHookGun : public AAnimatedItem : public AItem`。
- `AItem` 暴露了 `bool CanBeUsed`、`FMulticastInlineDelegate OnEqipped`、`FMulticastInlineDelegate OnUnEquipped`。
- `AAnimatedItem` 暴露了 `USkeletalMeshComponent* FPMesh`、`USkeletalMeshComponent* TPMesh` 与 `FTransform GetMuzzle() const`。
- `AFSDGameState` 暴露了 `FMulticastInlineDelegate OnPlayerCharacterRegistered`，可在单人、房主与客机中途加入时捕获每个 `APlayerCharacter`。
- 官方 DRG `.pak` Mod 不可携带自定义 C++ DLL，运行时逻辑必须编译为 UE 4.27 蓝图 `.uasset`，且原生加载入口位于 `Content/CrossGameArsenal/InitCave`（及可选 `InitSpacerig`）。

## Goals / Non-Goals

**Goals:**
- 建立 `mods/CrossGameArsenal/` 独立目录与 Junction 挂载，不触碰任何原版 `.uasset` 与玩家存档。
- 通过「运行时接管 `AGrapplingHookGun`」实现 3 号槽位无缝切换为传送门枪（复用原生按 `3` 切枪、手臂动画、HUD 槽位与联机装备复制）。
- 用 Python 生成一套契合 DRG 低多边形（Low-Poly）硬表面美学的 `SM_PortalGun_LowPoly.obj`、`SM_PortalRing_LowPoly.obj`、`SM_PortalSurface_Disc.obj`，并通过 UE4 Editor Python 脚本一键导入为 `.uasset` + 自动构建材质与蓝图壳资产。
- 全部数值与持枪偏移参数抽离至 `mods/CrossGameArsenal/data/portal_gun_config.csv` 与 `arsenal_weapons.csv`。
- 给出清晰、最小化的 `[UE4 Editor]` 蓝图连线指南（`BLUEPRINT_GUIDE.md`），连线量控制在 4 个精简蓝图内。

**Non-Goals:**
- 不覆写 `WeaponsNTools/GrapplingGun/` 任何原版资产，避免与其他 Mod 冲突和跨赛季失效。
- v0.1 不在首版强塞 `SceneCapture2D` 双目递归渲染管线（但 Python 脚本预先创建好 `RT_PortalBlue` / `RT_PortalOrange` 与材质插槽，待 v0.1 传送手感通过后即可无缝开启 v0.2 实时透视）。
- 不实现其他三职业武器逻辑（仅在 `arsenal_weapons.csv` 预留 `Engineer_GravityGun`、`Gunner_BFG9000`、`Driller_PlasmaCutter` 配置行）。

## Decisions

### Decision 1: 采用「运行时接管 `AGrapplingHookGun`」而非覆写原版钩爪蓝图或新增 `UItemID`
- **选择**：在 `InitCave` 生成的 `BP_ArsenalManager` 中检测侦查兵的 `AGrapplingHookGun` 实例，禁用原版发射（`CanBeUsed = false` + `MaxDistance = 0`），隐藏原版 `FPMesh`/`TPMesh`，挂载 `SM_PortalGun_LowPoly`，并由 `BP_PortalGunComponent` 接管左右键与 `R` 键逻辑。
- **备选方案与取舍**：
  - *备选 A（直接复制并覆盖原版 `WPN_GrapplingGun`）*：容易与官方更新或其他皮肤 Mod 冲突，且受 `Community-Modkit` 只读挂载限制，维护成本高。
  - *备选 B（新建 `UItemID` 写进 `UPlayerCharacterData`）*：涉及 `USavablePrimaryDataAsset` 存档序列化，极易引发存档异常或客机不兼容。
  - *所选方案优势*：零原版文件覆写、零存档风险、天然复用按 `3` 切枪/手臂动画/图标，且同套模式可直接复用到工程兵/枪手/钻机手。

### Decision 2: 职责清晰拆分为「AI 自动交付资产」与「最小 UE 编辑器蓝图连线」
- **AI 直接交付（100% 自动化）**：
  1. `mods/CrossGameArsenal/data/arsenal_weapons.csv` & `portal_gun_config.csv`（唯一源表）。
  2. `mods/CrossGameArsenal/scripts/generate_portal_meshes.py` → 生成 DRG 硬表面低多边形 3D 模型（`.obj` + `.mtl`）：
     - `SM_PortalGun_LowPoly.obj`（4 个材质槽：白色外壳 `Shell`、深灰枪身 `Body`、蓝橙发光能量管 `Core`、金属三爪发射器 `Claws`）。
     - `SM_PortalRing_LowPoly.obj`（16 边低模椭圆传送门光环外框，契合 DRG 多面体风格）。
     - `SM_PortalSurface_Disc.obj`（椭圆门面片，用于旋转涡流材质及 v0.2 `RenderTarget` 透视贴图）。
  3. `scripts/run-ue-python.ps1` + `mods/CrossGameArsenal/scripts/sync_ue_assets.py` → 调用 `UE4Editor-Cmd.exe` 内置 Python 自动执行：
     - 导入上述 3 个 `.obj` 为 UE4 `StaticMesh` `.uasset`；
     - 自动创建 6 个 UE4 材质 `.uasset`（含可动态变色的 `M_PortalGun_Core`、发光旋转 `M_Portal_Blue` / `M_Portal_Orange`、暗金属 `M_PortalGun_Body`、硬表面白壳 `M_PortalGun_Shell`、`M_PortalGun_Claws`）并自动绑定到网格材质槽；
     - 自动创建 2 个 `TextureRenderTarget2D`（`RT_PortalBlue` / `RT_PortalOrange` 供 v0.2 实时透视复用）；
     - 自动创建 4 个蓝图 `.uasset` 骨架壳（`InitCave`、`BP_ArsenalManager`、`BP_PortalGunComponent`、`BP_PortalActor`）。
  4. `mods/CrossGameArsenal/BLUEPRINT_GUIDE.md`：按节点逐条列出的极简 UE4 蓝图连线清单。
- **Unreal Editor 最小手动操作（`[UE4 Editor]`）**：
  1. 创建行结构体 `ST_PortalGunConfig`（UE 4.27 Python 无法直接往 `UserDefinedStruct` 加成员字段，只需 1 分钟点选字段名）并导入 `portal_gun_config.csv` 生成 `DT_PortalGunConfig`（之后每次改 CSV 只需一键点 Reimport）。
  2. 打开已自动建好的 4 个蓝图壳，按 `BLUEPRINT_GUIDE.md` 粘贴/连好约 40 个核心节点并点 `Compile` + `Ctrl+Shift+S`。
  3. 在编辑器视口预览 Low-Poly 传送门枪与门环的材质/发光效果，满意后跑 `.\drg.ps1 test CrossGameArsenal -WithSandbox` 进游戏实测！

### Decision 3: 传送门动量守恒与防卡墙数学模型
- 设入口门世界法线为 $N_{in}$（指向门外），出口门世界法线为 $N_{out}$（指向门外），玩家入射速度为 $V_{in}$：
  - 将 $V_{in}$ 沿入口门法线方向的入射分量取反并映射到出口门坐标系（简化可靠版：`InSpeed = Clamp(VectorLength(V_in) * MomentumMultiplier, MinExitSpeed, MaxExitSpeed)`；将 `V_in` 转入入口门局部空间、水平绕 Z 旋转 180° 后再转回出口门世界空间，或针对陡坡/墙面保底施加 `N_out * Max(InSpeedAlongNormal, MinExitSpeed)`，确保跳崖进地面门从墙面门出时获得丝滑向外弹射！）。
- **防卡墙与防无限回传**：
  - 出口坐标 = `ExitPortal.Location + N_out * PortalExitOffset`（默认 `110 cm`，略大于矮人胶囊半径 + 半高余量；若出口接近地面且朝上额外叠加胶囊半高偏移，并用 `Sweep = false` 的 `SetActorLocation` + `Teleport = true` 避免被门框阻挡）。
  - 每个 `APlayerCharacter` 在 `BP_PortalActor` / `BP_PortalGunComponent` 中记录 `LastTeleportTime`（Map `<Actor, Float>`），`GameTime - LastTeleportTime < TeleportCooldown`（默认 `0.35s`）时忽略 Overlap，彻底杜绝两门间死循环。

### Decision 4: 联机网络架构（Host / Client）
- `BP_ArsenalManager`：`Replicates = true`、`Always Relevant = true`，由房主在 `InitCave` Spawn。
- `BP_PortalActor`：`Replicates = true`、`Replicate Movement = true`、`Always Relevant = true`，统一由房主（`HasAuthority`）Spawn 与移动，同步给所有客机。
- 发射链路：本地玩家（`IsLocallyControlled`）监听左/右键 → 调用 `RunOnServer` RPC `Server_FirePortal(IsOrange, CamLocation, CamForward)` → 房主做 `LineTraceByChannel(Visibility)` → 命中静态世界几何体（排除 `Pawn`）后在房主端生成/更新蓝门或橙门，同时通过 `Multicast` 更新枪身 `M_PortalGun_Core` 动态材质颜色（蓝/橙）与音效。
- 传送链路：房主监听 `BP_PortalActor` 触发框 `OnComponentBeginOverlap` → 校验配对门存在与冷却 → 房主对进入的 `APlayerCharacter` 调用 `SetActorLocation`（`bTeleport = true`）并执行 `LaunchCharacter(ExitVelocity, true, true)`（UE4 `ACharacter::LaunchCharacter` 自带网络同步至对应客机！）。

## Referenced DRG Assets & Git LFS Impact

- **引用的 DRG 原生类（`Headers.hpp`）**：
  - `/Script/FSD.FSDGameState`（`OnPlayerCharacterRegistered`）
  - `/Script/FSD.PlayerCharacter`（`InventoryComponent`）
  - `/Script/FSD.InventoryComponent`（`GetItem(EItemCategory::TraversalTool)`）
  - `/Script/FSD.GrapplingHookGun`（`FPMesh`、`TPMesh`、`CanBeUsed`、`MaxDistance`、`OnEqipped`、`OnUnEquipped`）
- **无需第三方 Mod 依赖**（测试期可选搭配已缓存的 `Sandbox Utilities`）。
- **Git LFS 影响**：新增约 3 个小型 Low-Poly `.obj`（每个 < 50 KB）与约 12 个 `.uasset`（总计 < 2 MB），均已在 `.gitattributes` 中配置走 Git LFS，体积极轻量。

## Risks / Trade-offs

- **[Risk] `AGrapplingHookGun` 右键在某些控制方案下可能绑定到镐子重击或取消动作** → **Mitigation**: 在 `BP_PortalGunComponent` 中将发射按键也做成可配置/独立 Action 或在持有传送门枪时消费 `RightMouseButton` 输入（`Consume Input = true`），进游戏实测时如与原版镐子冲突可立刻切到 `E` / `Q` 或 `RightMouseButton` 优先级。
- **[Risk] DRG 洞穴采用可破坏体素地形（`ADeepCSGWorld`），玩家挖掉传送门背后岩壁后传送门可能悬空** → **Mitigation**: v0.1 保证悬空门仍可正常传送不崩溃，并支持按 `R` 键一键清除；v0.2 可加低频射线自检背后地形消失时自动关闭门。
- **[Risk] UE 4.27 编辑器中打开蓝图时若后台同时跑 `UE4Editor-Cmd.exe` 写同一 `.uasset` 可能遇到文件锁** → **Mitigation**: `scripts/run-ue-python.ps1` 运行前检测 `UE4Editor.exe` 进程并提示保存/关闭编辑器，或提供直接从编辑器内部 `File -> Execute Python Script` 运行同一脚本的方式。

## v0.2 增量架构更新（基于真机实测）

- **全自动蓝图编译（`AwesomeBPGen`）**：引入 Editor-Only C++ 插件 `tools/AwesomeBPGen`（`"Type": "Editor"`，不进 `.pak`），全自动构建并编译 `ST_PortalGunConfig`（增量保留旧字段 GUID）、`DT_PortalGunConfig` 与全部 4 个运行时蓝图，实现零手连蓝图。
- **武器朝向与切枪显隐修复**：实测 DRG `SK_Pistol_GrapplingGun_01` 枪口沿 `+Y`（`Muzzle` Socket `Yaw = +90°`），配表默认调整为 `FP_Rotation=(0,90,0)`、`FP_Offset=(0,-2,7)`、`FP_Scale=0.85` 并同步至 TP 网格；隐藏原版钩爪改用 `SetRenderInMainPass(false) + SetCastShadow(false)`，配合 `BP_PortalGunController::ReceiveTick` 的 O(1) `InventoryComponent->GetEquippedItem() == OwnerGun` 状态守护与可见性自愈，彻底消除切枪消失。
- **零穿岩实时门内透视 + 零体积 SFX/VFX**：拆解 `FSD-WindowsNoEditor.pak` 确认 DRG 未启用 `r.AllowGlobalClipPlane`，因此将 `PortalCamera`（`USceneCaptureComponent2D`）安全前置在 `ExitLoc + ExitForward * 18 cm`（隐藏自身 Actor），同步三维视向与 `FOVAngle`，输出到 **16:9 `960×540`** `RT_PortalBlue`/`RT_PortalOrange`，由 `M_Portal_Surface` 的 `ScreenPosition(ViewportUV)` + 椭圆光晕无缝渲染；直接引用 DRG 原版 `FacilityDroneLaserFire_Power_Cue`、`FacilityRobotsSpawnInZap_Cue`、`Caretaker_Phasebomb_TeleportStart_Cue`、`P_ShieldDisruption` 与 `P_BeerEffect_WormHoleTeleport`（0 KB 打包成本）。
- **大尺寸门与穿门缓冲保护**：`PortalScale = 1.75`（缩放 Y/Z 保持 X 厚度贴墙），`TriggerBox` 加厚至 `75×92×132`，`TeleportCooldown = 0.60s`，并在服务端授予 `FallImmunityDuration = 4.0s` 的 `HealthComponent->SetCanTakeDamage(false)` 穿门摔落保护（兼容跨门连跳续杯与 Sandbox Utilities 无敌，不覆盖外部无敌状态）。
