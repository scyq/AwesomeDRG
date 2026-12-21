# Playground

用于验证 DRG Season 7 Mod 开发、Cook、打包（`repak`）与本地注入（`mintfixed`）全流程的最小实验 Mod。

- **UE 编辑器内逻辑路径**：`/Game/Playground/`（对应 `Content/Playground/`）
- **原生物理存储路径**：`mods/Playground/Content/`（通过 NTFS Junction 挂载进 `Community-Modkit`）
- **AI 可直接维护的源数据目录**：`mods/Playground/data/`
- **DRG 原生蓝图入口**：
  - `InitSpacerig`（Actor 蓝图，进入太空站自动 Spawn）
  - `InitCave`（Actor 蓝图，进入洞穴空降舱自动 Spawn）
