# 给接手开发者或 AI 的复现任务

请在 Jump to Space 现有 UE 5.8 工程复现诺克提斯迷宫、井底总装厅与战后物资转运。沿用现有角色、影螳、拾取、存档和 Listen Server 框架。先核对项目约定再接入。拿到本目录即可离线检查完整原型。项目方稍后提供三份 Boss 外形，在此之前用可移除的动作演示架。保留原有工程资产。

## 先跑一遍

从本目录运行 `python verify.py`，再打开 `Noctis_Zero_3D.html`。先试玩带水电击、排水重砸、单波和双波，然后通过「进入矿区」查看上层与联动试档。原型的一键清怪、按编号拾取、上帝视角切人、直接试战、重置、暂停和倍速仅为验收工具。正式联机以角色所在位置和服务端许可为准。

## 接入顺序

| 步骤 | 输入及代码依据 | 做完后如何验收 |
|---|---|---|
| 1 地形与碰撞 | docs/Reproduction.md、mesh/Mine.glb、CavernClosure.glb、WalkSurface.obj、data/terrain.json、anchors_ue_cm.csv | 中层棚口，左右镜像，中央无直达密钥的梯。102 段通道、204 个接头贴边，C/D 侧桥在外沿。货线与洞穴不替代主路 |
| 2 工厂与机队 | docs/Level_Design.md、data/routes.json、factories.json、enemies.json、balance.json、rules.json、src/world.js、sim.js、ui.js | 四条主路各五站加主厂。按车型和科技推进，分散驻守，溢出巡游。改派先返棚。头像跟目标，物理实体按路走。升级锁定且能防卫 |
| 3 物流与夺回 | factories.rail、sim.js 的 cargoStep、monitor、moveEnemies | 采矿 → 调温 → 精炼，钢材分送井下仓和机件厂，机件下送。停供后空钩、邻厂反攻、四条独立井援与两条巡逻复生均可复现 |
| 4 密钥和准备 | data/access.json、src/link.js、docs/UE_Handoff.md、data/chamber_ue_cm.csv | 左右两个授权次序都可行。0 厂可下井。A 十件为普通拾取，B 占领还需转阀，C 两个断链位，D 停线关闭唯一地面入口 |
| 5 井底 | docs/Noctis_Boss_Design.md、data/encounter.json、skill_graph.json、src/zero.js、foundry.js、ops.js | 三段依序切换，电击与环波分开判定，检修砧可夹臂，全场没有绝缘区。地面 30、空中 5 各自计数 |
| 6 停机与回流 | src/ops.js 的 result、claim，src/sim.js 的 finish | 已提交坠炉不重复，停机只执行一次，签收可补领，守军与反攻关闭。工机转运四类产品并送往地表 |

数据单位为米、秒、弧度，位置使用 Y 向上。UE 坐标厘米为 (−100z,100x,100y)。原型地图与井底是两个局部场景。所有 UE 坐标表均为世界坐标。GLB 里的 Initial、Pickup 和可动件是初始状态快照，运行时替换时要隐藏静态副本。具体分件及重导出步骤见 docs/Reproduction.md。

## 接三段外形

仅保留一个逻辑主体持有生命、阶段、动作序号、设施快照、击杀结算和追兵生成器。按 Phase01、Phase02、Phase03 挂三套视觉资源。可在项目中将根轴、核心、左右接触点和中心冲击点映射到对应模型已有的骨骼或插槽。无须让美术按原型几何重新做骨架。所有攻击位置、波前和伤害以逻辑事件为准。

网页可在控制台观察以下事件，再开始完整试战。单独片段会直接进入选定相位。换形事件的 cutAction 是被撤销的旧动作，action 是换挡动作编号。首段进入没有旧动作。clip 非零为片段演示。不同试战的编号会重新开始，联机必须额外带战斗实例号。

```js
window.addEventListener("noctis:phase", e => console.log(e.detail))
window.addEventListener("noctis:press-offline", e => console.log(e.detail))
window.addEventListener("noctis:chip", e => console.log(e.detail))
```

正式工程可将常驻状态映射到以下四类对象，命名按现有代码规范。

- 矿区存档保留工厂、队伍权限、阀门、断链、D 的恢复时间、停机和签收。普通掉落和各自库存沿用项目系统，不能增加全局爆弹计数或一次性领取逻辑。
- 战斗实例保存本局唯一号、开战人数、三项设施、最大和当前生命、阶段、当前动作与下次入场时间。只同步需要展示的状态，不复制本地演示的四个背包。
- 动作保存 ID、起止时间、目标、跟踪截止、锁定坐标、方向、圈数。前端用服务器时间画预警。伤害由服务端根据脚底高度和连续接触区间计算。每人每圈去重，旧阶段技能失效。
- 现有影螳接管飞行外观与动作。复用锁定、俯冲、返回行为，按单独的空中预算补充。不要将 Mantis.Cube 和真实影螳同时生成。

## 验收清单

1. 用 reports/joints.csv、walk.json、regression.json 对照矿区几何和原型行为。按站位核对原始 147 名守军，产线中的岗位和门岗都要有实际守卫。
2. A 厂未占时可近身拾取。两人分拿 8 和 2，各用一枚后撤离并重试，分别剩 7 和 1。重复拾同一件只能有一人成功。提前用完仍能入场。
3. 原地不跳时在内池、斜坡、外环和砧口都受电击。测试 100 生命时站立受击后为 74。双波不跳、跳一次、跳两次分别为 54、77、100。冲刺本身不能免伤。地面 30 满员后空中仍有 5，关闸后空中仍有 5。
4. 同一初始条件下重放 reports/encounter.json。runs 含 1–4 人与 16 组测试条件。timelines 记录四种边界场景的动作切入步、阶段和伤害。全部命中且已准备双炉时总伤害分解为常规 50%、爆弹 25%、坠炉 25%。不做准备时全程可常规击败。
5. 进行单机、Listen Server 双人及四人实测，覆盖迟加入、重连、同帧抢拾、站在闸口、坡上跳跃、换形中撤离、终结时断线、反攻时下井和未签收离场。报告实际运行环境和仍需项目内处理的差异。

若文档与运行资料有差异，几何以 terrain、factories 和源构造函数为准，战斗以 zero.js 为准。skill_graph.json 是接入约定。修改行为后重建 HTML、重导数据并重跑测试，勿只改已导出的 JSON。
