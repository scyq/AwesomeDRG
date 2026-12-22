## ADDED Requirements

### Requirement: 接管侦查兵 3 号槽位并呈现 Low-Poly 传送门枪
当侦查兵在洞穴中切换至 3 号槽位（`EItemCategory::TraversalTool`，原 `AGrapplingHookGun`）时，系统 SHALL 屏蔽原版钩爪发射行为，隐藏原版钩爪模型，并在第一人称（`FPMesh`）与第三人称（`TPMesh`）挂载 DRG 低多边形风格的传送门枪静态网格（`SM_PortalGun_LowPoly`），其持枪偏移与缩放 MUST 从 `portal_gun_config.csv` 读取。

#### Scenario: 按 3 切出传送门枪且原版钩爪不触发
- **GIVEN** 侦查兵位于洞穴中并已完成武器接管
- **WHEN** 玩家按下 `3` 切出 3 号槽位并点击左键或右键
- **THEN** 第一人称视口 MUST 显示 `SM_PortalGun_LowPoly`（而非原版钩爪枪），且原版钩爪绳索 MUST NOT 发射

#### Scenario: 切回主武器或副武器时恢复正常射击
- **GIVEN** 侦查兵当前正手持 3 号槽位传送门枪
- **WHEN** 玩家按下 `1` 或 `2` 切回主/副武器并开火
- **THEN** 传送门枪开火监听 MUST 暂停，主/副武器左键开火与右键行为完全恢复正常

### Requirement: 蓝橙双色传送门贴墙发射与清除
手持传送门枪时，玩家 SHALL 可通过左键发射蓝色传送门（Blue Portal）、右键发射橙色传送门（Orange Portal），并通过 `R` 键清除当前已放置的一对传送门；每次发射 MUST 执行相机射线检测（最大距离取自配表 `MaxFireRange`），在合法洞穴地形或静态碰撞体表面沿命中法线对齐生成（或移动）对应颜色的 `BP_PortalActor`，并同步枪身能量核心材质颜色（蓝/橙）。

#### Scenario: 单人模式左键放蓝门、右键放橙门
- **GIVEN** 侦查兵手持传送门枪瞄准 `MaxFireRange` 范围内的两面洞穴岩壁
- **WHEN** 玩家依次按下鼠标左键和右键（间隔超过 `FireCooldown`）
- **THEN** 两处命中点 MUST 分别生成贴合墙面法线的蓝色与橙色 `BP_PortalActor`，并播放对应开火/核心变色反馈；再次按左键时 MUST 移动/替换原蓝门而不残留多个蓝门

#### Scenario: 联机客机发射传送门由房主权威生成并复制
- **GIVEN** 联机洞穴中客机侦查兵手持传送门枪瞄准合法墙面
- **WHEN** 客机按下左键或右键
- **THEN** 客机 MUST 通过 Server RPC 将射线起点与方向发给房主，房主权威判定命中并生成/更新带网络复制（`Replicates = true`）的 `BP_PortalActor`，所有玩家均可看到同一对蓝橙传送门

#### Scenario: 命中无效目标或超出射程时拒绝放置
- **GIVEN** 侦查兵瞄准空旷虚空（超过 `MaxFireRange`）或动态角色/异虫
- **WHEN** 玩家点击左键或右键
- **THEN** 系统 MUST NOT 在无效位置生成传送门，且保持原有已放置的传送门不受影响

### Requirement: 矮人穿门瞬移、动量守恒转换与防卡墙保护
当蓝色与橙色传送门同时存在且配对有效时，任意矮人角色（`APlayerCharacter`）进入任一传送门的触发区域，系统 SHALL 将其瞬移至配对出口门前方安全偏移位置（`PortalExitOffset` 沿出口法线），按两门法线转换其入射速度向量并应用配表参数（`MomentumMultiplier`、`MinExitSpeed`、`MaxExitSpeed`），同时施加独立角色穿越冷却（`TeleportCooldown`）以防止两门间无限弹跳或卡进洞穴地形。

#### Scenario: 高速跳入地面蓝门并从墙面橙门弹射飞出
- **GIVEN** 洞穴地面放置蓝门、高处岩壁放置橙门，单人或房主控制矮人从高处跳入蓝门触发区
- **WHEN** 矮人进入蓝门碰撞体且不处于 `TeleportCooldown` 冷却期内
- **THEN** 矮人 MUST 被瞬移至橙门法线外侧 `PortalExitOffset` 处，获得沿橙门法线方向的转换速度（速率夹逼于 `[MinExitSpeed, MaxExitSpeed]`），并同步旋转视角朝向出口方向，且在 `TeleportCooldown` 内不会立即被橙门传回

#### Scenario: 联机队友（任意职业）穿越侦查兵开启的传送门
- **GIVEN** 侦查兵在联机洞穴中放置了一对蓝橙传送门，队友（如枪手/工程兵/钻机手）走入蓝门
- **WHEN** 队友进入蓝门触发区
- **THEN** 房主权威执行传送并同步目标位置与 Launch/速度变更至该客机，队友安全出现在橙门外侧且不发生卡墙或位置回弹

#### Scenario: 仅存在单侧传送门时不触发传送
- **GIVEN** 场景中仅放置了蓝门，尚未放置橙门（或已按 `R` 清除）
- **WHEN** 矮人走过蓝门表面
- **THEN** 系统 MUST NOT 触发任何瞬移或速度突变

### Requirement: 数值与视觉参数全配表驱动
传送门枪的全部核心手感参数与持枪视觉变换参数 SHALL 定义在 `mods/CrossGameArsenal/data/portal_gun_config.csv` 中并同步至 UE `DataTable`（`DT_PortalGunConfig`），玩家/策划调整 CSV 并 Reimport 后无需修改蓝图节点即可生效。

#### Scenario: 调整配表参数改变弹射倍率与射程
- **GIVEN** 开发者修改 `mods/CrossGameArsenal/data/portal_gun_config.csv` 中的 `MaxFireRange` 或 `MomentumMultiplier` 并在 UE 编辑器 Reimport `DT_PortalGunConfig`
- **WHEN** 重新通过 `.\drg.ps1 test CrossGameArsenal -WithSandbox` 打包进游戏测试
- **THEN** 游戏内传送门枪的射程与穿门弹射速度 MUST 按新配表数值生效
