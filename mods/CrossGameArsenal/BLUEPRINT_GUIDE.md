# CrossGameArsenal — 侦查兵传送门枪（Portal Gun v0.1）UE4 编辑器极简装配手册

本手册只包含 **UE4 Python 无法直接连线的最小手动操作**。模型（`SM_PortalGun_LowPoly`、`SM_PortalRing_LowPoly`、`SM_PortalSurface_Disc`）、7 个材质、2 个 RenderTarget 和 4 个蓝图骨架壳均已由脚本自动生成到 `Content/CrossGameArsenal/`。

> **小提示**：所有 DRG 原生类名与拼写（包括官方原版拼写 `OnEqipped` 少一个 `u`）均已从 Season 7 `Headers.hpp` 实查验证。

---

## 第 1 步：创建配表结构体并导入 `portal_gun_config.csv`（约 2 分钟，以后改表只需点 Reimport）

1. 在 Content Browser 进入 `Content/CrossGameArsenal/Data/`，右键 → **Blueprints → Structure**，命名为 `ST_PortalGunConfig`。
2. 打开 `ST_PortalGunConfig`，点击 **New Variable** 依次添加以下 19 个字段（字段名必须与 CSV 表头完全一致）：
   - **Float（17 个）**：`MaxFireRange`、`FireCooldown`、`PortalRadius`、`PortalHeightScale`、`PortalExitOffset`、`MomentumMultiplier`、`MinExitSpeed`、`MaxExitSpeed`、`TeleportCooldown`、`FP_OffsetX`、`FP_OffsetY`、`FP_OffsetZ`、`FP_RotPitch`、`FP_RotYaw`、`FP_RotRoll`、`FP_Scale`、`TP_Scale`
   - **Boolean（1 个）**：`EnableSceneCapture`
   - **Integer（1 个）**：`RenderTargetResolution`
3. 保存 `ST_PortalGunConfig`。
4. 将硬盘上的 `mods\CrossGameArsenal\data\portal_gun_config.csv` 直接拖进 Content Browser 的 `Content/CrossGameArsenal/Data/` 目录：
   - 弹窗中选择 **Import As: DataTable**，**Choose DataTable Row Type: `ST_PortalGunConfig`** → 点击 **Apply**，命名为 `DT_PortalGunConfig` 并保存。
   - *(以后你在外部改完 `portal_gun_config.csv`，只需在 UE 里右键 `DT_PortalGunConfig` → **Reimport** 即可秒更新！)*

---

## 第 2 步：视口预览 Low-Poly 美术效果（随时可调色/换模型）

打开 `Content/CrossGameArsenal/Meshes/` 双击预览：
- **`SM_PortalGun_LowPoly`**（4 材质槽：白壳 `M_PortalGun_Shell`、深灰枪体 `M_PortalGun_Body`、发光能量管 `M_PortalGun_Core`、三爪机械臂 `M_PortalGun_Claws`）
- **`SM_PortalRing_LowPoly`**（低多边形椭圆门框，发光蓝/橙）
- **`SM_PortalSurface_Disc`**（门内能量面片，已预留 v0.2 `RenderTarget` 透视插槽）

---

## 第 3 步：4 个极简蓝图连线（全部在 `Content/CrossGameArsenal/` 下已建好壳）

### 3.1 `InitCave`（入口，约 3 个节点）
打开 `Content/CrossGameArsenal/InitCave`：
- **Class Defaults**：勾选 `Replicates = true`、`Always Relevant = true`。
- **Event Graph**：
  - `Event BeginPlay` → `Switch Has Authority`（Authority 分支）→ `SpawnActor from Class`（Class 选 **`BP_ArsenalManager`**，Transform 默认 `0,0,0`）。

### 3.2 `BP_ArsenalManager`（职业识别 + 接管侦查兵 3 号槽位，约 12 个节点）
打开 `Content/CrossGameArsenal/Blueprints/BP_ArsenalManager`：
- **Class Defaults**：勾选 `Replicates = true`、`Always Relevant = true`。
- **自定义函数 `TryAttachPortalGun(InCharacter: PlayerCharacter)`**：
  1. `InCharacter` → `Get InventoryComponent` → `Get Item (Category = TraversalTool)` → `Cast To GrapplingHookGun`。
  2. 如果 Cast 成功（说明正是侦查兵！）：
     - 先 `Get Component by Class (BP_PortalGunComponent)` → `IsValid`：若已挂载则直接 Return（防重复）。
     - 否则调用 `Add Component by Class`（在 `GrapplingHookGun` 上挂载 **`BP_PortalGunComponent`**，或给 `InCharacter` 挂载并把 `GrapplingHookGun` 引用传给它）。
- **Event Graph**：
  - `Event BeginPlay` → `Delay (0.5s)` →
    1. `Get All Actors of Class (PlayerCharacter)` → `ForEachLoop` → 调用 `TryAttachPortalGun`（覆盖开局已存在的玩家）；
    2. `Get Game State` → `Cast To FSDGameState` → `Bind Event to OnPlayerCharacterRegistered` → 自定义事件触发时 `Delay (0.5s)` → 调用 `TryAttachPortalGun`（覆盖联机中途加入的侦查兵）。

### 3.3 `BP_PortalActor`（蓝/橙传送门实体 + 穿门动量守恒，约 20 个节点）
打开 `Content/CrossGameArsenal/Blueprints/BP_PortalActor`：
- **Class Defaults**：勾选 `Replicates = true`、`Replicate Movement = true`、`Always Relevant = true`。
- **Components 组件树**：
  - `DefaultSceneRoot`
    - `PortalRing`（StaticMeshComponent，Mesh = `SM_PortalRing_LowPoly`，Collision Preset = `NoCollision`）
    - `PortalSurface`（StaticMeshComponent，Mesh = `SM_PortalSurface_Disc`，Collision Preset = `NoCollision`）
    - `TriggerBox`（BoxCollision，Box Extent = `(45, 78, 118)`，Location = `(20, 0, 0)`，Collision Preset = `OverlapAllDynamic`）
- **变量**：
  - `bIsOrange`（Boolean，**Replicated / RepNotify**，Expose on Spawn = true）
  - `LinkedPortal`（`BP_PortalActor` Object Reference，**Replicated**）
  - `ConfigRow`（`ST_PortalGunConfig`，Expose on Spawn = true）
  - `LastTeleportMap`（Map：`Actor -> Float`，防卡墙/无限回传冷却表）
- **OnRep_bIsOrange（及 Construction Script）**：
  - 按 `bIsOrange` 切换 `PortalRing` 材质（`false` → `M_Portal_Blue`，`true` → `M_Portal_Orange`）；
  - 为 `PortalSurface` 创建 Dynamic Material Instance（`M_Portal_Surface`），设置 `PortalColor` 为蓝 `(0.04, 0.58, 1.0)` 或橙 `(1.0, 0.36, 0.02)`。
- **Event Graph —— `TriggerBox -> OnComponentBeginOverlap`**：
  1. `Switch Has Authority`（仅房主权威执行）→ `IsValid(LinkedPortal)` → `OtherActor -> Cast To PlayerCharacter`。
  2. 冷却防抖：查 `LastTeleportMap.Find(Player)`，若 `GetGameTimeInSeconds - LastTime < ConfigRow.TeleportCooldown` 则 Return。
  3. 同步更新**双方**（`Self` 和 `LinkedPortal`）的 `LastTeleportMap.Add(Player, GetGameTimeInSeconds)`。
  4. **计算出口位置**：
     - `ExitNormal = LinkedPortal.GetActorForwardVector()`（模型 +X 即门外法线）
     - `ExitLoc = LinkedPortal.GetActorLocation() + ExitNormal * ConfigRow.PortalExitOffset`
     - 若 `ExitNormal.Z > 0.5`（门朝天），额外 `+ (0, 0, 45)` 防止脚部卡地。
  5. **计算动量守恒速度**：
     - `InVel = Player.GetVelocity()`
     - `ExitSpeed = Clamp(VectorLength(InVel) * ConfigRow.MomentumMultiplier, ConfigRow.MinExitSpeed, ConfigRow.MaxExitSpeed)`
     - `ExitVel = ExitNormal * ExitSpeed`（进阶可在局部空间保留切向分量）
  6. **执行传送**：
     - `Player -> SetActorLocation(NewLocation = ExitLoc, Sweep = false, Teleport = true)`
     - `Player -> LaunchCharacter(LaunchVelocity = ExitVel, XYOverride = true, ZOverride = true)`

### 3.4 `BP_PortalGunComponent`（挂载于 `AGrapplingHookGun`，管外观与左右键发射，约 20 个节点）
打开 `Content/CrossGameArsenal/Blueprints/BP_PortalGunComponent`：
- **Class Defaults**：勾选 `Component Replicates = true`。
- **变量**：
  - `ConfigRow`（`ST_PortalGunConfig`，从 `Get Data Table Row (DT_PortalGunConfig, "Default")` 读取）
  - `OwnerGun`（`GrapplingHookGun`）、`OwnerChar`（`PlayerCharacter`）
  - `FP_PortalGunMesh`、`TP_PortalGunMesh`（StaticMeshComponent）
  - `CoreMID`（MaterialInstanceDynamic，用于切换枪身蓝/橙能量核）
  - `BluePortal`、`OrangePortal`（`BP_PortalActor`，Replicated）
  - `bActive`（Boolean）、`LastFireTime`（Float）
- **Event BeginPlay**：
  1. 读取 `DT_PortalGunConfig` 的 `Default` 行存入 `ConfigRow`。
  2. `GetOwner -> Cast To GrapplingHookGun` 存为 `OwnerGun`，并取 `OwnerGun.Character` 存为 `OwnerChar`。
  3. **禁用原版钩爪发射**：设置 `OwnerGun.CanBeUsed = false`、`OwnerGun.MaxDistance = 0.0`。
  4. **替换第一人称/第三人称枪模**：
     - `OwnerGun.FPMesh -> SetVisibility(false, false)`（不隐藏子组件！）；`OwnerGun.TPMesh -> SetVisibility(false, false)`。
     - 创建 `StaticMeshComponent`（Mesh = `SM_PortalGun_LowPoly`）分别 `AttachToComponent` 到 `FPMesh`（设 `OnlyOwnerSee = true`、`CastShadow = false`，相对 Location/Rotation/Scale 从 `ConfigRow.FP_*` 读取）和 `TPMesh`（设 `OwnerNoSee = true`，Scale = `ConfigRow.TP_Scale`）。
     - 对 `FP_PortalGunMesh` 的 Slot `M_PortalGun_Core` 创建 Dynamic Material Instance 存为 `CoreMID`。
  5. **绑定切枪事件**（注意 DRG 原版拼写！）：
     - `OwnerGun -> Bind Event to OnEqipped`：设置 `bActive = true`，对本地控制玩家启用 `EnableInput(PlayerController)`。
     - `OwnerGun -> Bind Event to OnUnEquipped`：设置 `bActive = false`，调用 `DisableInput(PlayerController)`。
- **输入监听（仅当 `bActive == true` 且 `OwnerChar.IsLocallyControlled`）**：
  - `LeftMouseButton (Pressed)` → 冷却校验 → 取 `OwnerChar.FirstPersonCamera` 的 `GetWorldLocation` 与 `GetForwardVector` → 调用 **`Server_FirePortal(false, Start, Forward)`**。
  - `RightMouseButton (Pressed)` → 同上 → 调用 **`Server_FirePortal(true, Start, Forward)`**。
  - `R (Pressed)` → 调用 **`Server_ClearPortals()`**（房主销毁 `BluePortal` 与 `OrangePortal`）。
- **RPC `Server_FirePortal(bIsOrange, CamLoc, CamForward)`（Run On Server, Reliable）**：
  1. `LineTraceByChannel(Start = CamLoc, End = CamLoc + CamForward * ConfigRow.MaxFireRange, Channel = Visibility, ActorsToIgnore = [OwnerChar, OwnerGun, BluePortal, OrangePortal])`。
  2. 命中且 `HitActor` 不是 `Pawn` 时：
     - `SpawnLoc = ImpactPoint + ImpactNormal * 2.0`
     - `SpawnRot = MakeRotFromX(ImpactNormal)`（+X 对齐命中面外法线！）
     - 若对应颜色的门尚未生成，则 `SpawnActor(BP_PortalActor, SpawnLoc, SpawnRot, bIsOrange, ConfigRow)` 并存为 `BluePortal` / `OrangePortal`；若已存在则直接 `SetActorLocationAndRotation(SpawnLoc, SpawnRot, Sweep=false, Teleport=true)`。
     - 如果蓝门和橙门均 `IsValid`，互相设置 `BluePortal.LinkedPortal = OrangePortal`、`OrangePortal.LinkedPortal = BluePortal`。
     - 调用 `Multicast_OnPortalFired(bIsOrange)` 更新 `CoreMID` 的 `CoreColor` 参数（蓝 `(0.04,0.62,1.0)` / 橙 `(1.0,0.36,0.02)`）。

---

## 第 4 步：一键打包进游戏实测！

在 UE 编辑器全部点击 **Compile** 并按 **`Ctrl + Shift + S`** 保存后，在终端执行：

```powershell
.\drg.ps1 test CrossGameArsenal -WithSandbox
```

进游戏选 **Sandbox 测试存档 → 选侦查兵 → 进任意洞穴任务（或按 `H` 用 Sandbox Utilities 开沙盒房间）→ 按 `3` 掏出传送门枪**：
- **左键**：放蓝门
- **右键**：放橙门
- **跳进蓝门**：从橙门按动量飞出！
- **`R` 键**：清除当前传送门
- 想微调持枪位置、弹射力度、射程或冷却？直接改 `mods\CrossGameArsenal\data\portal_gun_config.csv` → UE 里右键 `DT_PortalGunConfig` 点 **Reimport** → `Ctrl+Shift+S` → 再跑一次 `.\drg.ps1 test CrossGameArsenal -WithSandbox`！
