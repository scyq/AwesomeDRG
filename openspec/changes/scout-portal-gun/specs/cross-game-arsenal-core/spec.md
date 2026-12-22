## ADDED Requirements

### Requirement: 统一跨界武器 Mod 目录隔离与自动挂载
系统 SHALL 将跨界武器库所有源码与资产存放在 `mods/CrossGameArsenal/` 下，并通过 NTFS Junction 挂载到 `.workspace/Community-Modkit/Content/CrossGameArsenal/`，同时绝不覆盖任何 DRG 原版 `.uasset` 文件。

#### Scenario: 挂载目录并对 UE 编辑器透明可见
- **GIVEN** 仓库已存在 `mods/CrossGameArsenal/Content/` 与 `mods/CrossGameArsenal/data/`
- **WHEN** 开发者运行 `.\drg.ps1 link CrossGameArsenal`
- **THEN** 系统 MUST 在 `.workspace/Community-Modkit/Content/CrossGameArsenal` 建立指向 `mods/CrossGameArsenal/Content` 的 NTFS Junction，且在 UE 编辑器中保存资产时文件自动落盘至 `mods/CrossGameArsenal/Content/`

### Requirement: 洞穴启动与玩家职业装备槽位运行时接管
`CrossGameArsenal` 的 `InitCave` 入口蓝图 SHALL 在任务加载完成后生成管理器 `BP_ArsenalManager`，通过监听 `AFSDGameState::OnPlayerCharacterRegistered`（并兼容遍历已注册的 `APlayerCharacter`）识别玩家职业，并在不修改玩家 `SaveGame` 的前提下对 `arsenal_weapons.csv` 中启用的对应装备槽执行运行时接管。

#### Scenario: 单人或房主进入洞穴自动接管对应职业槽位
- **GIVEN** 玩家选择侦查兵（Scout）进入任意洞穴任务，且 `arsenal_weapons.csv` 中 `Scout_PortalGun` 处于启用状态
- **WHEN** 侦查兵 `APlayerCharacter` 注册完成且其 `UInventoryComponent` 持有 `AGrapplingHookGun`（`EItemCategory::TraversalTool`）
- **THEN** 系统 MUST 自动为该钩爪枪挂载/绑定传送门枪控制逻辑并替换其第一人称/第三人称外观，原版存档文件保持完全不变

#### Scenario: 联机客机中途加入洞穴同步生效
- **GIVEN** 房主（Host）与客机（Client）均已安装 `CrossGameArsenal` 且房主已开启洞穴任务
- **WHEN** 客机作为侦查兵中途加入任务并完成角色生成
- **THEN** `BP_ArsenalManager` MUST 触发并同样为该客机侦查兵接管 3 号槽位，不影响未启用跨界武器的其他职业

### Requirement: 外部源表与 UE4 编辑器 Python 资产同步管线
系统 SHALL 以 `mods/CrossGameArsenal/data/*.csv` 为唯一数值源数据，并提供可重复执行的自动化脚本将 Low-Poly 模型、材质与配置表同步为 `.uasset`，减少开发者在 UE 编辑器中的重复手工操作。

#### Scenario: 一键同步低模与材质资产到 UE 工程
- **GIVEN** `mods/CrossGameArsenal/raw/` 下已生成 Low-Poly `.obj` 模型且 `data/` 下已更新 CSV 配置
- **WHEN** 开发者运行 `.\scripts\run-ue-python.ps1 -Script mods\CrossGameArsenal\scripts\sync_ue_assets.py`
- **THEN** UE4 编辑器 Python 脚本 MUST 自动导入/更新对应 `StaticMesh`、材质与基础蓝图资产壳并保存至 `mods/CrossGameArsenal/Content/`，无报错退出
