# DRG Mod 开发环境手册（路线 A：官方 UE 4.27 `.pak`）

本文档记录 **AwesomeDRG** 本地工具链、Season 7 `Community-Modkit` 配置及 Playground 测试流程。

> 可随时运行 `.\scripts\check-env.ps1` 检查所有组件是否就绪。

## 1. 已就绪组件（`.toolchain/` 与 `.workspace/` 均已加入 `.gitignore`）

| 组件 | 本地路径 / 状态 | 用途 |
| :--- | :--- | :--- |
| **FModel** (`nov-2026`) | `.toolchain\FModel\FModel.exe` | 浏览与解包 `FSD-WindowsNoEditor.pak` |
| **UAssetGUI** (`v1.1.0`) | `.toolchain\UAssetGUI\UAssetGUI.exe` | 查看/修改 `.uasset` 并支持导出/导入 JSON |
| **repak** (`v0.2.3`) | `.toolchain\repak\repak.exe` | 快速打包/解包 UE4 `.pak` 文件 |
| **mintfixed** (`2.1.1`) | `.toolchain\mintfixed\mintfixed_2.1.1-windows-x86_64.exe` | 本地 `.pak` 注入加载器（免反复上传 mod.io） |
| **Community-Modkit** (Season 7) | `.workspace\Community-Modkit\` | DRG 官方认可的 UE 4.27 社区 Modkit（含着色器、蓝图反编译与最新 SDK 头文件） |
| **定制版 UE 4.27 (`drg-s7`)** | `D:\scyq\Game\UE_4.27_DRG\`（已注册至 `HKCU\...\Unreal Engine\Builds` 并匹配 `FSD.uproject` GUID） | 社区预编译定制 UE 4.27 引擎，直接双击 `FSD.uproject` 即可启动 |
| **Visual Studio & MSVC** | VS 2019 Community (`MSVC 14.29.30133`) + VS 2022 Community + `.NET 4.6.2` | 编译 `FSD.uproject` 与插件（若首次编译提示 Windows SDK 版本偏旧，在 VS Installer 中补勾 Windows 10 SDK `10.0.18362+` / `10.0.19041+` 即可） |

其中 `.workspace\Community-Modkit\Automation\` 已自带最新 Season 7 逆向资产，AI 与工具均可直接复用：
- 映射表：`.workspace\Community-Modkit\Automation\FSD-27284476.usmap`
- C++ 类与函数头文件：`.workspace\Community-Modkit\Automation\Headers.hpp`
- 全量资产路径清单：`.workspace\Community-Modkit\Automation\AssetSnapshot.txt`
- 游戏路径配置：`.workspace\Community-Modkit\GameInstallDirectory.txt`（已指向 `C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic`）

---

## 2. 唯一待安装项：Unreal Engine 4.27（推荐定制版 `drg-s7`）

`DRG-Modding/Community-Modkit`（Season 7）使用社区预编译的定制版 **UE 4.27**（内置 DRG 真实游戏着色器与蓝图反编译，且比 Epic 原版体积小约 15GB，**无需自己编译引擎源码**）：

1. **确保 Epic Games 账号已关联 GitHub**（未关联打开下面链接会显示 404）：
   - 按 [Epic 官方指引](https://www.epicgames.com/help/en-US/c-Category_EpicAccount/c-ConnectedAccounts/how-do-i-link-my-unreal-engine-account-with-my-github-account-a000084938) 关联 GitHub 账号并接受邮件中的 EpicGames 组织邀请。
2. **下载预编译定制引擎**：
   - 打开 `https://github.com/Buckminsterfullerene02/UnrealEngine/releases/drg-s7` 下载 Windows 预编译压缩包。
   - 解压到**盘符无空格短路径**的 SSD 上，当前已置于工程同级目录：`D:\scyq\Game\UE_4.27_DRG\`（与项目同在 D 盘，避免路径过长）。
3. **关联并打开 Modkit 工程**：
   - 已在注册表 `HKCU\SOFTWARE\Epic Games\Unreal Engine\Builds` 中注册 `{37B78A34-49AC-A74D-71FD-EE8E70BB120F}` → `D:/scyq/Game/UE_4.27_DRG`（匹配 `FSD.uproject` 原生 GUID，不污染 Modkit 的 Git 状态）。
   - 双击打开 `D:\scyq\Game\DRG\.workspace\Community-Modkit\FSD.uproject`（首次打开会编译着色器，约耗时 2~10 分钟）。

> **备选方案**：如果暂时不想关联 Epic + GitHub，也可以在 Epic Games Launcher 中直接安装原版 **Unreal Engine 4.27.2**，后续克隆 `DRG-Modding/FSD-Template` 开发；但仍强烈推荐 **Community-Modkit + `drg-s7`**（最新 Season 7、可直接预览/复制原版资产与反编译蓝图）。

---

## 3. FModel 与 mintfixed 首次配置要点

- **FModel**：
  - Directory：`C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic\FSD\Content\Paks`
  - UE Version：`GAME_UE4_27`
  - Local Mapping File：勾选并选择 `D:\scyq\Game\DRG\.workspace\Community-Modkit\Automation\FSD-27284476.usmap`
- **mintfixed（本地 Playground 测试）**：
  - 将 `FSD Pak` 路径设为：`C:\Program Files (x86)\Steam\steamapps\common\Deep Rock Galactic\FSD\Content\Paks\FSD-WindowsNoEditor.pak`
  - Steam 启动选项建议加上 `-disablemodding` 避免与官方内置 mod.io 管理器冲突。
  - **测试前务必备份存档**（`...\FSD\Saved\SaveGames\`），并在游戏内新建独立测试/Sandbox 存档。
