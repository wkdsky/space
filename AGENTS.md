# Jump to Space - Agent Instructions

## 1. Execution, Build & Tool Policy (Strict)

1. **默认不编译、不跑全量测试**：除非用户明确要求，否则修改 C++ 后只做静态与逻辑核对，直接交付给用户自行触发 Live Coding 或 Editor 验证；**严禁**擅自执行全量 Build、Clean/Rebuild 或全量测试套件。
2. **必须构建时只走增量路径**：仅在用户明确要求验证编译时，使用项目现有增量/单模块构建命令（或指定脚本）。严禁 Clean、清理 `Intermediate/` 或 `Binaries/`，也不要擅自关闭正在运行的 Unreal Editor（除非用户明确要求离线编译）。编译报错时优先修第一个有效错误，不通过改无关文件绕过。
3. **最小化验证**：只运行与本次改动直接相关的最小测试用例或检查脚本；不要反复盲目重编试错。
4. **MCP 与工具高效策略**：
   - 查源码、配置和目录结构时，直接用本地文件工具读取，**不要用 MCP 探索本地已有的代码/配置**。
   - 确实需要操作场景、蓝图或 3D 资产时，优先使用 Unreal MCP / Blender MCP，并尽量批量合并调用；**不要默认使用 Computer Use**。
   - 仅当当前任务需要操作 UE/Blender 且 MCP 未连通时，才尝试启动对应软件（已配置随软件自启 MCP）。
5. **输出与改动纪律**：
   - 没有明确要求时，不落任何文档记录；新增系统前先简要说明：目的、职责、依赖。
   - 保持最小改动范围，避免无关重构、巨型类和无必要的 `Tick`。
   - 收尾只给简短的改动报告。仅当本次任务实际调用了 Unreal MCP 或用户明确要求时，才在收尾保持当前项目的 Unreal Editor 打开（注意是前台打开，如果原来是后台任务，需要关闭后台进程后，重新从前台打开）。

## 2. Core Design & C++ / Blueprint Split

- **组合优先**：保持职责单一，优先使用 Composition、Component、Subsystem、Interface，避免无必要继承和抽象。
- **C++ 负责**：通用 Gameplay 规则、系统逻辑、数据结构、通用接口与 Runtime 行为；**禁止**将关卡配置、资源路径或具体 Actor 引用硬编码到 C++。
- **Blueprint 负责**：GameMode / Level 实例配置、Player / Spacecraft / Planet 具体参数、资产选择与美术表现调整，不替代核心系统。
- **既有模板复用**：
  - **怪物与聚居地（除 Boss 外）**：统一复用「聚居地模板 + 通用生物基类 + 组件组合」架构——聚居地复用 `AJTSPlanetEnemySettlement` / `AJTSPlanetEcologyHabitat` / `AJTSPlanetColonyNest` 与 `IJTSPlanetSettlementEnemy`；怪物实体统一用 `AJTSPlanetSurfaceCreature` 搭配组件（`UJTSCreatureTacticsComponent`、`UJTSPlanetSurfaceSteeringComponent`、`UJTSHealthComponent`、`UJTSMirrorDefenseComponent` 等）和 Blueprint 配置扩展，不另起独立怪物继承体系。仅 Boss 使用独立架构 `AJTSPlanetBoss`（`UJTSBossCombatComponent` / `UJTSBossPhaseComponent` 等）。
  - **范围随机资源**：按区域随机分布的游戏资源，直接复用项目已有模板，不重复造轮子。

## 3. Gameplay Architecture & Directory Map

- **目录职责对应**：`Characters/`、`Components/`、`Systems/`、`World/`、`Planets/`、`Ships/`、`Items/`、`UI/`。
- **Flow Layer（GameMode）**：管理游戏阶段、玩家出生、飞船创建与玩法初始化（Blueprint 配置）。含 `Earth GameMode`（收集、发射、保存旅行数据）、`Space Entry GameMode`（首次进入通用宇宙空间 `SpaceWorld` 初始化玩家/飞船/星球状态）、`Planet Gameplay GameMode`（具体星球玩法配置）。
- **World Layer**：
  - `SpaceWorldManager`：管理常驻 `SpaceWorld` 状态、Planet 注册与查询、Planet Streaming、Travel 状态。
  - `PlanetAnchor`：真实球体定义、Planet 中心、Surface 查询、重力来源与 Landing 数据。
- **Vehicle Layer（`SpacecraftActor`）**：飞行、推进、转向、起降与飞船状态；生成与出生位由 GameMode 决定。
- **Gameplay Layer（`SurfaceController`）**：负责具体星球地表玩法（矿脉、资源、生物、巢穴、POI、地表事件），不同星球可配不同 `SurfaceController`。
- **Entity Layer**：`Character`（控制、移动、交互、装备）；`Item / Resource`（自身数据与交互行为）。

## 4. Planet & Level Rules

- **球面重力与真实地表**：所有真实星球重力方向统一为 `Planet Center → Actor Position`，禁止使用固定 World-Z 重力；Surface 逻辑必须基于真实 Mesh Surface。
- **生态附着物**：星球生态改造中的交互物（生物洞口、裂缝、采食斑、巢塔、石块等）均为独立附着物，外围附着物按区域随机生成并贴合真实地表。
- **月球特例**：月球尸体主坑附近原有 7 个巢穴必须保留原位置，且**仅这 7 个洞口可摧毁**。
- **Editor 操作**：需要用户在编辑器手动配合时，列出精确的 Editor 菜单步骤。

## 5. Multiplayer Architecture (Server-Authoritative)

- Gameplay is one shared 1–4 player Expedition. Listen Server and future Dedicated Server use the same server-authoritative rules; there is no separate single-player gameplay path.
- `AJTSGameplayGameModeBase` / derived GameModes own rules and travel. `AJTSGameState` replicates global phase, deadline, active ship, and planet state. `AJTSPlayerState` replicates ready, host, avatar color, boarding, and player expedition status.
- Cross-level expedition snapshots and host-only save data belong to `UJTSExpeditionSubsystem`, never to client-local `UJTSGameInstance` state. `UJTSOnlineSessionSubsystem` is the only UI-facing OnlineSubsystem wrapper.
- Clients submit intent through owner RPCs. The server validates interaction, inventory/equipment mutations, damage, resource spawning, AI, spacecraft storage, boarding, and flight input before changing replicated state.
- Earth → SpaceWorld progression uses server seamless travel. A session closes normal joining after the expedition starts; host migration is intentionally unsupported.
- The shared spacecraft supports up to four replicated occupants and one driver. Only the driver may send unreliable flight intent; server movement is replicated to everyone.
- Voice remains provider-owned through `UJTSVoiceSubsystem`; do not add a custom audio transport, codec, raw-IP join UI, or hard-coded EOS credentials.

## 6. FL Studio 作曲（仅编曲任务触发）

仅当用户提出用 FL Studio 作曲/编曲时，通过项目已配置的 `fl-studio` MCP 执行：
1. 检查 FL Studio、loopMIDI（`FLStudioMCP RX` / `FLStudioMCP TX` 端口一致且启用 `FLStudioMCP` 脚本）及 `fl_ping` 连通性，未运行则先启动并排查。
2. 先读取工程 BPM、Pattern 与乐器通道，再按段落/声部分步写入；直接写钢琴卷帘前确保本次会话已运行 `Tools > Scripting > MCP > MCP Apply`，最后回读状态或检查导出文件完成验证。