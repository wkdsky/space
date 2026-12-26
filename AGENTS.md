# Jump to Space - Agent Instructions

## 1. Execution, Build & Tool Policy (Strict)

1. **每次修改后主动增量编译**：每次完成项目改动后，由 Agent 在交付前执行增量编译并报告结果，无需用户另行要求。修改了蓝图时，也要编译并保存改动的蓝图。
2. **使用现有增量路径**：编辑器开启时优先使用 Live Coding，也可使用项目现有的增量或单模块构建命令。编译出错时先修复第一个有效错误，再增量验证。禁止擅自全量 Build、Clean/Rebuild、清理 `Intermediate/` 或 `Binaries/`、运行全量测试套件或关闭正在运行的 Unreal Editor。
   - **并发优先，单进程须有依据**：每次增量编译或获准的全量编译前，检查可用 CPU 核心与负载、可用物理内存、系统提交余量、其他构建和最近同目标的实际并发。给系统、编辑器及其他任务预留资源后，按单个编译进程实测峰值估算安全并发数。能容纳至少 2 路且存在独立编译单元时，首次就必须在同一次构建内尝试多进程，按余量向上选取并发数。UBT 命令显式传 `-MaxParallelActions=N`（N ≥ 2）。禁止用同时启动多次构建来凑并发。
   - **并发前预检**：若近期同目标持续串行，先核对执行器、当前提交量、调度等待线和 UBT 自身开销。若临时高负载影响并发，启动前短时复测（例如每 5 秒一次，最多 30 秒），余量恢复即按多路启动，避免用一次瞬时低值锁定整轮单路。UE 5.8 本地 `-NoUBA` 仅关闭 detour，仍使用 UBA 调度，不能据此断定已切换执行器。沿用 Live Coding 时核实该路径支持的并行配置。不要关闭内存保护、修改全局配置或终止其他任务。
   - **核实实际并发**：在独立 C++ 编译开始时连续采样，按命令行和输出路径匹配本项目的编译进程，结合日志核对同时工作的进程数。`-MaxParallelActions` 仅表示上限。若多个独立单元持续串行，立即检查依赖、执行器及内存限制，后续必要的增量编译先调整执行器或参数。只有单个就绪单元、串行依赖阶段（如 UHT、链接）或资源不足等有明确依据时才接受单路执行。不要为提高并发中断已有构建或重复编译。
   - **多 Codex 冲突检查**：每次写文件、保存 UE 资产或发起编译（含 Live Coding）前，检查其他 Codex 及其子进程、UBT/编译器命令行、构建日志和目标文件的 Git 差异、时间戳或哈希。按实际工作区、文件和构建输出判断冲突，不能只看进程名。
   - **写入排队**：在 `Saved/CodexLocks/` 下原子创建 `files/<项目相对路径>.lock`，同一文件或资产只允许一个写入者。遇占用或文件持续变化时等待，期间可做无冲突工作。获锁后重读并合并最新改动，禁止覆盖他人修改、回滚他人工作或终止其进程。
   - **编译排队与复用**：修改构建输入或编译前，先独占 `Saved/CodexLocks/build.lock`。有其他会话正在改构建输入或编译同一项目时排队，等其结束后核对工作区、目标、配置、编译范围和日志。仅在构建成功且确认包含本次最新改动时复用并报告，否则只补必要的增量编译。
   - **锁管理**：所有锁均原子创建，记录会话、PID、进程启动时间和操作范围。多文件按路径排序加锁，遇冲突先释放本次已获锁再等待重试。获锁后复查冲突，仅在写入或构建期间持锁，结束即释放（含失败）。只有确认原持有者已退出且相关操作结束后才可清理遗留锁。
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
