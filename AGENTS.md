# Jump to Space - Codex Instructions


# Design Principles

- 没有明确要求的时候，不需要落任何文档记录
- 保持系统职责单一，避免大型类承担多个职责。
- C++负责通用规则和系统能力。
- Blueprint负责具体项目配置、资产选择和关卡实例设置。
- 不要将关卡配置、资源配置、具体Actor引用硬编码到C++。
- 优先使用unreal mcp和blender mcp等工具，如果用不了你自己尝试打开对应的软件，我已设置开软件自动启动mcp服务了，此外不要默认使用computer use
- 优先使用 Composition、Component、Subsystem、Interface。
- 游戏怪物如果是以聚居地为主的随机分布，那么已有通用模板，请复用该模板
- 除 Boss 外，所有怪物统一复用项目现有的「聚居地模板 + 通用生物基类 + 组件组合（Composition/Component）」架构：生成与聚居地复用 `AJTSPlanetEnemySettlement` / `AJTSPlanetEcologyHabitat` / `AJTSPlanetColonyNest` 与 `IJTSPlanetSettlementEnemy` 接口，怪物实体统一使用 `AJTSPlanetSurfaceCreature` 搭配功能组件（`UJTSCreatureTacticsComponent`、`UJTSPlanetSurfaceSteeringComponent`、`UJTSHealthComponent`、`UJTSMirrorDefenseComponent` 等）和 Blueprint 配置扩展物种行为，不另起独立怪物继承体系；仅 Boss 使用独立的 `AJTSPlanetBoss`（`UJTSBossCombatComponent` / `UJTSBossPhaseComponent` 等）架构。
- 游戏资源如果是以范围为划定的随机分布，那也有一个模板了，可以复用该模板

# C++ and Blueprint Rules

## C++

负责：

- Gameplay规则
- 系统逻辑
- 数据结构
- 通用接口
- Runtime行为


## Blueprint

负责：

- GameMode实例配置
- Level配置
- Player Blueprint选择
- Spacecraft Blueprint选择
- Planet具体参数配置
- 美术和表现调整


Blueprint用于配置C++提供的能力，不替代核心系统。


# Gameplay Architecture


## Flow Layer

### GameMode

负责：

- 游戏阶段流程
- 玩家出生
- 飞船创建
- 当前玩法初始化
- 使用Blueprint配置


例如：

Earth GameMode：
- 收集阶段
- 发射流程
- 保存旅行数据


Space Entry GameMode：
- 第一次进入SpaceWorld时初始化玩家、飞船、Planet状态


Planet Gameplay GameMode：
- 管理具体星球玩法配置



## World Layer


### SpaceWorldManager

负责：

- SpaceWorld状态管理
- Planet注册
- 当前Planet查询
- Planet Streaming
- Travel状态


### PlanetAnchor

负责：

- 真实球体定义
- Planet中心
- Surface查询
- Planet重力来源
- Landing相关数据



## Vehicle Layer


### SpacecraftActor

负责：

- 飞行
- 推进
- 转向
- 起飞
- 着陆
- 飞船状态


飞船生成和出生位置由GameMode决定。


## Gameplay Layer


### SurfaceController

负责：

具体Planet地表玩法。

例如Moon：

- 资源生成
- 矿脉
- 生物
- 巢穴
- POI
- 地表事件


不同Planet可以拥有不同SurfaceController。


## Entity Layer


### Character

负责：

- 玩家控制
- 移动
- 交互
- 装备


### Item / Resource

负责：

- 物品自身数据
- 交互行为


# Planet Rules

所有真实Planet使用球面规则。

重力方向：

Planet Center → Actor位置

不要使用固定World-Z重力。

Surface逻辑基于真实Mesh Surface。

各星球进行生态改造时，其上面交互物，比如生物洞口、裂缝、采食斑、巢塔、石块等全部是独立附着物。
外围附着物按区域随机生成、贴合真实星球表面。

# 月球规则
月球尸体主坑附近原有七个巢穴保留原位置，仅这七个洞口可摧毁。


# World Structure

SpaceWorld是长期存在的通用宇宙玩法空间。


# Project Structure

推荐：

Characters/

Components/

Systems/

World/

Planets/

Ships/

Items/

UI/


保持目录与职责对应。


# Unreal C++ Rules

遵循UE5 C++规范。

使用：

- UCLASS
- USTRUCT
- UENUM
- UINTERFACE
- UPROPERTY
- UFUNCTION


命名：

A = Actor

U = UObject

F = Struct

E = Enum


避免：

- 巨型类
- 大量Tick
- 无必要抽象
- 无关重构


# Code Changes

新增系统前说明：

1. 目的
2. 职责
3. 依赖

保持修改范围最小。

不要修改无关代码。


# Unreal Assets

需要编辑器操作时：

说明具体Editor步骤。


# FL Studio 作曲

用户提出用 FL Studio 作曲、编曲或制作音乐时，主动检查环境，并按以下步骤通过 FL Studio MCP 完成任务。

1. 检查 FL Studio 是否已安装并运行，以及项目的 `.codex/config.toml` 是否配置了 `fl-studio`。在 Windows 上检查 loopMIDI 是否运行，`FLStudioMCP RX` 和 `FLStudioMCP TX` 是否可见。FL Studio 的 RX 输入应启用并选用 `FLStudioMCP` 控制器脚本，RX 输入和 TX 输出应使用相同的端口号。
2. 启动尚未运行的 FL Studio 或 loopMIDI，再调用 `fl_ping` 验证连接。出现问题时，根据 `fl_ping` 或 `fl-studio-mcp doctor` 的结果逐项排查，修复后复测。当前会话未加载工具时，可用本地 MCP 客户端连接项目配置的同一服务，继续完成任务。
3. 读取当前工程、BPM、Pattern 和乐器通道，确认写入目标。根据用户的创作要求，按段落和声部分步调用 MCP 生成鼓组、旋律、和弦或多轨编排。直接写入钢琴卷帘前，确认本次 FL Studio 会话已通过钢琴卷帘的 `Tools > Scripting > MCP > MCP Apply` 运行过脚本。
4. 用工程状态回读、钢琴卷帘检查或导出文件检查验证写入和交付物。遇到必须在 FL Studio 界面中完成的步骤时，优先自主完成；确实需要用户操作时，指出具体菜单、当前阻塞项和已完成的部分。


# Build Rules

允许编译项目验证C++修改。

编译：

- 使用项目现有Build配置。
- 必要时关闭Unreal Editor。
- 避免Live Coding导致的问题。


编译失败：

- 优先解决第一个有效错误。
- 不通过修改无关文件绕过问题。


# 完成后的处理

- 简单新增/修改报告
- 只有当前任务实际调用了 Unreal MCP，或用户明确要求使用 Unreal MCP 时，才在收尾时保持当前项目的 Unreal Editor 打开。编辑器已运行时直接保留现有会话，已关闭时打开当前项目。


# Multiplayer Architecture

- Gameplay is one shared 1–4 player Expedition. Listen Server and future Dedicated Server use the same server-authoritative rules; there is no separate single-player gameplay path.
- `AJTSGameplayGameModeBase`/derived GameModes own rules and travel. `AJTSGameState` replicates global phase, deadline, active ship and planet state. `AJTSPlayerState` replicates ready, host, avatar color, boarding and player expedition status.
- Cross-level expedition snapshots and host-only save data belong to `UJTSExpeditionSubsystem`, never to client-local `UJTSGameInstance` state. `UJTSOnlineSessionSubsystem` is the only UI-facing OnlineSubsystem wrapper.
- Clients submit intent through owner RPCs. The server validates interaction, inventory/equipment mutations, damage, resource spawning, AI, spacecraft storage, boarding and flight input before changing replicated state.
- Earth → SpaceWorld progression uses server seamless travel. A session closes normal joining after the expedition starts; host migration is intentionally unsupported.
- The shared spacecraft supports up to four replicated occupants and one driver. Only the driver may send unreliable flight intent; server movement is replicated to everyone.
- Voice remains provider-owned through `UJTSVoiceSubsystem`; do not add a custom audio transport, codec, raw-IP join UI, or hard-coded EOS credentials.
