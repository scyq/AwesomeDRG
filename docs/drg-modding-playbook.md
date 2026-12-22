# DRG Mod 工程化开发手册（AwesomeDRG Playbook）

本文档沉淀 **AwesomeDRG** 在 Deep Rock Galactic（Season 7 / Unreal Engine 4.27）实战中验证过的通用架构、DRG 引擎特性、避坑指南与可复用模式，供后续所有新 Mod（如工程兵重力枪、枪手 BFG 9000、钻机手等离子切割枪等）与 AI 代理直接查阅复用。

> 本文档定位：与 [environment.md](./environment.md)（环境安装）和 [workflow.md](./workflow.md)（日常操作指令）互补，聚焦**架构范式、DRG 底层实测规律与排错经验**。

---

## 1. 核心架构：数据驱动 + Editor-Only C++ 零手连蓝图管线

DRG 官方 `.pak` Mod 机制不允许携带运行时 C++ DLL，所有运行逻辑必须是 UE 4.27 编译后的蓝图 `.uasset`。但如果让开发者在 UE 编辑器里纯手工连几十上百个蓝图节点，极易出错且难以迭代。

我们在 `CrossGameArsenal` 中验证跑通了一套 **「AI 全自动产出原生蓝图 + 玩家只管配表与验手感」** 的四层架构：

```text
1. 源数据层（Git 文本）      mods/<ModName>/data/*.csv
        │
2. 程序化美术层（Git 文本）   mods/<ModName>/scripts/generate_*.py -> raw/*.obj (+ .mtl)
        │
3. UE 编辑器自动化层          sync_ue_assets.py + Editor-Only C++ 插件 (tools/AwesomeBPGen)
        │                    ├─ 导入 StaticMesh、生成材质与 RenderTarget
        │                    └─ 用 UE 4.27 K2Node API 构建并编译 Struct / DataTable / Blueprint (.uasset)
        ▼
4. 极速真机验证层            .\drg.ps1 test <ModName> -WithSandbox  (约 10~15 秒增量 Cook -> Pak -> mintfixed -> 启动 DRG)
```

### 为什么 `AwesomeBPGen` 合法且可安全打包？
- 在 `AwesomeBPGen.uplugin` 中声明 `"Type": "Editor"`、`"CanContainContent": false`。
- 它**只在本地 UE 编辑器 / `UE4Editor-Cmd.exe` 中运行**，用来以编程方式拼装 `UK2Node_*` 图谱并调用 `FKismetEditorUtilities::CompileBlueprint()`，产出的 `.uasset` 是 **100% 纯原生 UE 4.27 蓝图字节码**。
- Cook 与 `UnrealPak` 时绝不会把插件 DLL 打进 `.pak`，因此生成的 Mod 具备完全的原生兼容性与联机通用性。

### 增量修改 `UserDefinedStruct` 的铁律
- **新建结构体时**：UE 会自动生成默认占位字段 `MemberVar_0`，且 `FStructureEditorUtils::RemoveVariable` 禁止把结构体删成 0 个字段。**必须先 Add 全部业务字段，最后再删除 `MemberVar_0` 的 GUID**。
- **迭代新增字段时**：**切忌删除重建整个 Struct！** 重建会重新生成所有字段内部 `VarGuid`，导致旧蓝图在 `FullyLoad()` 时报断连 `LogBlueprint: Error`（让 `UE4Editor-Cmd.exe` 返回 ExitCode=1）。正确做法是**就地加载已有 `UUserDefinedStruct`，按 `FriendlyName` 匹配保留旧字段 GUID，只对缺失字段执行 `AddVariable` 并更新默认值**。

---

## 2. DRG Season 7 底层实测规律与零成本资产复用

### 2.1 原生入口与目录铁律
- DRG 原生蓝图自动生成的挂载入口严格位于：
  - 洞穴关卡：`Content/<ModName>/InitCave`
  - 空间站关卡：`Content/<ModName>/InitSpacerig`
  - **注意**：不要在中间多套一层 `Content/Mods/<ModName>/`。
- `InitCave` / `InitSpacerig` 的 `ReceiveBeginPlay` 中，务必先判断 `HasAuthority`，仅由房主 Spawn 管理器 Actor（且勾选 `Replicates = true`、`bAlwaysRelevant = true`）。
- 单个 Mod 通过 `.\drg.ps1 link <ModName>` 建立 NTFS Junction 挂载至 `.workspace/Community-Modkit/Content/<ModName>`；切勿在 UE 编辑器中删除或重命名顶级 Junction 目录。

### 2.2 读取原版资产的正确姿势（`AssetRegistry` vs `FSD-WindowsNoEditor.pak`）
- `drg-s7` 定制引擎会直接挂载游戏本体 `FSD-WindowsNoEditor.pak`，但原版资产**不在本地 `Content/` 目录中**，因此：
  - `unreal.EditorAssetLibrary.does_asset_exist("/Game/WeaponsNTools/...")` 和 `load_asset()` 在无头模式下会返回 **`False` / `None`**！
  - **正确方式**：在 UE Python 中使用 **`unreal.load_object(None, "/Game/Path/Asset.Asset")`**，在 C++ 中使用 **`LoadObject<T>(nullptr, TEXT("/Game/Path/Asset.Asset"))`**。
- 调研 DRG 原生类、属性、函数与资产路径时，永远以本地 Season 7 真实转储为准：
  - 类与函数签名：`.workspace/Community-Modkit/Automation/Headers.hpp`
  - 资产路径全集：`.workspace/Community-Modkit/Automation/AssetSnapshot.txt`

### 2.3 零体积复用 DRG 原版 SFX 与 VFX（0 KB `.pak` 增量！）
`Community-Modkit/Config/DefaultGame.ini` 已将 DRG 全部 22 个原版目录列入 `DirectoriesToNeverCook`。因此，在蓝图中直接引用原版 `SoundCue` 与 `ParticleSystem` 资产，**既能获得高质感官方视听效果，又不会向 `.pak` 多打入 1 字节原版资源**！

已实测可用、通过 `LoadObject` 验证加载成功的原版特效/音效资产示例：

| 用途 | 类型 | 已验证资产路径 |
|---|---|---|
| 科幻能量武器开火 | `SoundCue` | `/Game/Audio/SFX/Enemies/Facility/FacilityRollerDrone/FacilityDroneLaserFire_Power_Cue.FacilityDroneLaserFire_Power_Cue` |
| 空间装置展开/电弧生成 | `SoundCue` | `/Game/Audio/SFX/Enemies/Facility/FacilitySwarmer/FacilityRobotsSpawnInZap_Cue.FacilityRobotsSpawnInZap_Cue` |
| 空间传送/相位跃迁 | `SoundCue` | `/Game/Audio/SFX/Enemies/Facility/FacilityBoss/Caretaker_Phasebomb_TeleportStart_Cue.Caretaker_Phasebomb_TeleportStart_Cue` |
| 虫洞传送爆发粒子 | `ParticleSystem` | `/Game/GameElements/Bar/DrinkEffects/P_BeerEffect_WormHoleTeleport.P_BeerEffect_WormHoleTeleport` |
| 护盾/空间裂隙冲击粒子 | `ParticleSystem` | `/Game/Art/Particles/P_ShieldDisruption.P_ShieldDisruption` |
| 电弧放电粒子 | `ParticleSystem` | `/Game/Art/Particles/ActorFX/P_Jellyfish_ElectricDischarge.P_Jellyfish_ElectricDischarge` |

> 小技巧：同一 `SoundCue` 可通过 `PitchMultiplier`（例如蓝门 `0.92`、橙门 `1.16`）低成本做出极具辨识度的双音色区分！

---

## 3. 跨界武器替换通用模板（四职业通用）

实现「把其他游戏的武器无缝放进 DRG 某个职业槽位」时，**严禁直接修改或覆写原版武器 `.uasset`**（极易与其他 Mod 冲突、跨赛季失效且触碰只读挂载目录）。推荐使用经过实战验证的 **「运行时接管模板」**：

### 3.1 发现玩家与目标武器槽位
1. `BP_ArsenalManager`（房主权威）启动 `1.5s` 循环定时器，调用 `GetAllActorsOfClass(APlayerCharacter)` 并维护已挂载列表 `AttachedCharacters`（天然兼容开局出生、延迟加载与联机中途加入）。
2. 对每个未处理玩家查询 `Player->InventoryComponent->GetItem(EItemCategory::<Slot>)` 并 `CastTo` 目标职业的专属原版武器类（如侦查 3 号位 `TraversalTool -> AGrapplingHookGun`）。
3. Spawn 一个独立的 `BP_<Weapon>Controller`（**必须是 `AActor`，不能是 `UActorComponent`！**），设置 `Owner = PlayerCharacter`、`Replicates = true`、`bAlwaysRelevant = true`：
   - **为什么必须是 `AActor`？** 因为 `UK2Node_InputKey` 只能在 `AActor` 事件图中使用；且客户端调用 `RunOnServer` RPC 时，UE4 要求 Actor 的 `Owner` 链能追溯到玩家 `PlayerController`。

### 3.2 DRG 武器坐标系与模型挂载铁律（实测避坑！）
通过实测 `SK_Pistol_GrapplingGun_01` 骨骼网格得到以下精确数据：
- `Bounds`: `origin = (-0.4, +9.8, +6.8)`，`extent = (13.3, 24.9, 13.8)`（总长约 50 cm）。
- `Muzzle` Socket: `RelativeRotation = (Pitch=0, Yaw=+90, Roll=0)`。
- **核心结论**：**DRG 原版武器骨架的枪口前向是 `+Y`，而非 UE 常规的 `+X`！**
- 因此，如果自建或外部导入的枪模默认沿 `+X` 朝前，挂载到原版 `FPMesh` / `TPMesh` 时**必须旋转 `Yaw = +90°`**（并将 `FP_Offset / FP_Rotation / FP_Scale` 抽到 CSV 中，同时同步应用到 `TP` 网格），否则第一/第三人称都会出现「横置拿枪」。

### 3.3 隐藏原版武器与防止切枪消失铁律（实测避坑！）
- **反模式（千万别做）**：调用 `OwnerGun->FPMesh->SetVisibility(false)` 来藏原版武器，仅监听 `OwnerGun->OnEqipped` 来显示新武器。
  - **后果**：DRG 内部切枪动画与 `UpdateMeshes` 会反复覆写 `FPMesh` 的 `Visibility`（且可能带 `bPropagateToChildren = true` 把挂在下面的新模型也隐藏掉）；导致「第一次拿出来能看到，切枪再切回来就消失」。
- **正确解法（三保险）**：
  1. **用渲染通道隐藏原版模型**：对 `OwnerGun->FPMesh` 与 `OwnerGun->TPMesh` 调用 **`SetRenderInMainPass(false)` + `SetCastShadow(false)`**。DRG 自身从不修改 `bRenderInMainPass`，原版骨架继续正常 `Visible` 并驱动切枪/奔跑晃动动画，绝不连累子组件！
  2. **兼容 DRG 官方拼写**：注意 `AItem` 上的原生委托名拼写为 **`OnEqipped`**（少了个 `u`）与 `OnUnEquipped`。
  3. **O(1) `ReceiveTick` 状态守护与自愈**：每帧仅做一次指针比较 `OwnerChar->InventoryComponent->GetEquippedItem() == OwnerGun`；状态切换时立刻触发 `HandleEquipped()` / `HandleUnequipped()`（显式设置自定义网格的 `SetVisibility` 与 `SetHiddenInGame`，并只对 `IsLocallyControlled` 开关 `EnableInput/DisableInput`）；若持枪期间被 DRG 意外隐藏（`!IsVisible() || bHiddenInGame`），当帧立刻自愈恢复！

---

## 4. 高级玩法机制实战经验

### 4.1 在 DRG 中实现「真 3D 实时门内透视（`SceneCapture2D`）」
- **重大实测发现**：拆解 `FSD-WindowsNoEditor.pak` 中的 `FSD/Config/DefaultEngine.ini` 后确认，**DRG 正式版未启用 `r.AllowGlobalClipPlane=True`**。
- **这意味着什么？** 网上常见的 UE4 传送门教程「把虚拟镜头摆在出口门墙后方 + 开启 `bEnableClipPlane` 裁掉墙壁」在 DRG 体素洞穴中会直接失效——镜头会被实心岩壁挡住，渲染出全黑或岩壁背面！
- **DRG 专属零穿岩透视方案**：
  1. **镜头安全前置**：将出口 `PortalCamera` (`USceneCaptureComponent2D`) 固定放置在 **`ExitPortal.Loc + ExitPortal.Forward * 18.0 cm`**（永远位于洞穴岩壁外侧），并调用 **`PortalCamera->HideActorComponents(Self)`** 避免拍到出口门自身的发光面片。
  2. **严格三维旋转映射**：将本地主相机旋转 `R_Cam` 经 `MakeRelativeTransform(SelfRot)` → `ComposeTransforms(Yaw + 180°)` → `ComposeTransforms(LinkedRot)` 赋予出口 `PortalCamera`，并实时同步主相机的 `FOVAngle`。
  3. **16:9 RenderTarget + `ScreenPosition(ViewportUV)`**：将 `RT_PortalBlue` / `RT_PortalOrange` 尺寸设为 **16:9（如 `960 × 540`）** 与常见显示器比例对齐（用正方形 512×512 会严重拉伸！）；材质 `M_Portal_Surface` 使用 `ScreenPosition(ViewportUV)` 采样对侧 RT，并在椭圆外缘叠一层 `PortalColor` 柔和光晕消除接缝。
  4. **性能控制**：`bCaptureEveryFrame = false`、`bCaptureOnMovement = false`、`CaptureSource = SCS_FinalColorLDR`、`MaxViewDistanceOverride = 6000.0`，仅在 `ReceiveTick` 确认「双门已配对 + 玩家在 60m 内 + 玩家位于门正面（`Dot > -80`）」时主动调用一次 `CaptureScene()`。

### 4.2 穿门防摔死缓冲保护（权威服务端 + 兼容沙盒无敌）
- **实测发现**：DRG 的 `UFallingStateComponent` 在客户端计算摔落伤害并经由 `Server_TakeFallDamage(float)` 上报服务端，且 `FallDamageModifier` 属性未暴露给蓝图可写。
- **权威通用解法**：在服务端通过 `Player->HealthComponent->SetCanTakeDamage(false)` 授予 `FallImmunityDuration` 秒缓冲保护，并严格遵循三条安全原则：
  1. **绝不覆写外部无敌**：授予前先调用 `GetCanTakeDamage()`；若玩家原本就不可受击且不在本 Mod 保护名单中（例如开了 Sandbox Utilities 无敌），则直接跳过，绝不在计时结束后误关玩家的无敌！
  2. **跨门连跳自动续杯**：穿入当前门时，先从对侧门 `LinkedPortal->ProtectedPlayers` 中移除该玩家并接管保护，重置 `K2_SetTimer("EndFallProtection", Duration, false)`，避免旧门计时器提前取消保护。
  3. **生命周期兜底**：在 `ReceiveEndPlay` 时若仍持有保护名单，立即还原 `SetCanTakeDamage(true)`，杜绝 Actor 销毁造成永久无敌泄漏。

---

## 5. UE 4.27 自动化与工具链排错速查表

| 现象 / 报错 | 根因 | 解决方案 |
|---|---|---|
| `UE4Editor-Cmd.exe -ExecutePythonScript=... -nullrhi` 崩溃（空指针 `0x000000b8`） | `-ExecutePythonScript` 会启动 GUI Slate，和 `-nullrhi` 冲突 | 改用无头 Commandlet：`-EnablePlugins=PythonScriptPlugin -run=pythonscript "-script=<ASCII路径>"`（注意路径避免中文） |
| `UK2Node_GetDataTableRow` / `SpawnActorFromClass` C++ 调刷新函数编译报错 | `RefreshOutputPinType()` / `GetSpawnTransformPin()` 在 UE 4.27 中为 `private` | 用 `Pin(Node, TEXT("SpawnTransform"))` 按名取引脚，调 `PinDefaultValueChanged` 后显式赋值 `GetResultPin()->PinType` |
| `UK2Node_MakeArray` 连完引脚后类型报错 | `PropagatePinType()` 为 `protected` | 先把输出引脚连接到强类型目标引脚，再调用 `NotifyPinConnectionListChanged(OutputPin)` 触发类型传播 |
| 进真游戏后 `PrintString` 什么都不显示 | DRG 正式版为 `Shipping` 构建，UE4 会彻底剥离 `PrintString` | 调试日志看 `.\drg.ps1 logs`，或在游戏内通过材质变色/音效/粒子/ESC->Modding 列表验证 |
| PowerShell 5.1 脚本调用子 `.ps1` 后 `if ($LASTEXITCODE -ne 0)` 误判失败 | 纯 `.ps1` 退出时 `$LASTEXITCODE` 为 `$null`，而 `$null -ne 0` 为 `$true` | 调用前重置 `$global:LASTEXITCODE = 0`，判断改为 `if (-not $? -or ($null -ne $LASTEXITCODE -and $LASTEXITCODE -ne 0))` |
| `mintfixed integrate` 传入 `mod.io` URL 报错 `not a terminal` | `mintfixed` 在线拉取 mod.io 需交互式 OAuth2 JWT | 用 mod.io API Key 下载离线 `.zip` 到 gitignored `.toolchain/sandbox-mods/`，再让 `mintfixed` 走本地路径离线集成 |
| `Mod Hub` 左侧边栏没列出自研 Mod | 左侧栏只显示显式注册了 Mod Hub UI 面板的 Mod | 原生 `InitCave` 蓝图 Mod 属于无 UI 直接加载，按 `ESC -> Modding` 或进任务直接验效即可 |
| 运行 `sync_ue_assets.py` / `AwesomeBPGen` 时报文件写入失败 | `UE4Editor.exe` 正打开占用同一 `.uasset` | 执行自动化生成前先关闭 `UE4Editor.exe`；同样，执行 `mintfixed` 注入前先关闭 `FSD-Win64-Shipping.exe` |
| UE Python 自动建的材质进游戏变成灰白棋盘格（`WorldGridMaterial`） | `MaterialEditingLibrary.connect_material_expressions` 引脚名写错只静默返回 `False`（如 `Saturate` 输入引脚为空串 `""` 而非 `"Input"`），或 `TextureSampleParameter2D` 未绑定默认贴图导致 SM5 编译失败 | 封装 `must_connect` 强断言每条连线返回 `True`；为 `TextureSampleParameter2D` 绑定有效默认 `RenderTarget` 与匹配 `SamplerType`；Cook 后检查日志绝无 `Failed to compile Material` |

---

## 6. 下一把跨界武器快速复用清单

后续制作 **工程兵·重力枪**、**枪手·BFG 9000**、**钻机手·等离子切割枪** 时，可直接按本流程复刻：
1. `/opsx:propose "<weapon-change>"`：查 `Headers.hpp` 确认目标武器槽位类（如工程副武器/平台枪、枪手主武器、钻机手钻头）。
2. 在 `mods/CrossGameArsenal/data/` 新增对应武器 CSV 配表（含 `FP_Offset / FP_Rotation(Yaw=90) / FP_Scale` 与数值参数）。
3. 编写 Python 低模生成脚本导出 `.obj`（或导入开源低模），在 `sync_ue_assets.py` 自动建材质与绑定槽位。
4. 在 `AwesomeBPGenLibrary.cpp` 复用 `FBPBuilder` 基础设施，套用「`SetRenderInMainPass(false)` + `Tick` 切枪守护 + 服务端权威 + 原版零体积 SFX/VFX」四件套，一键编译零报错蓝图。
5. 运行 `.\drg.ps1 test CrossGameArsenal -WithSandbox`，15 秒进洞穴开爽！
