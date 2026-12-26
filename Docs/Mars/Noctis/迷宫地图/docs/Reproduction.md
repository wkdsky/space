# 交给开发者与 AI 的复现入口

## 最短路径

先运行根目录的 Noctis_Mine_3D.html。使用当前包内的模型、数据和源码。场景可按原比例离线复现，范围截止中央电梯交接。保持 H 为地下中层、四条五站主路、镜像核心、可选绕行、实际货流和攻守循环。默认电力足够。将额外扩展设为独立模块。

| 需要做的事 | 从哪里开始 |
|---|---|
| 原样运行与重建 | build.py 按 world、sim、ui 的顺序内嵌到 shell.html，连同 vendor 下的 Three.js 生成单文件 |
| 查看空间和材质 | mesh/Mine.glb 和 src/world.js 的 build、plant、constructNetwork、accessNetwork |
| 复刻平台、楼梯和哨位 | terrain.json 的 surfaces 与 sockets，配合 world.js 的 register、mouth、fillet、road、buildPost |
| 复刻敌我行为 | rules.json、balance.json、enemies.json 和 sim.js 的 stepSim、simulateUnit、charge、station |
| 复刻吊轨与生产 | factories.json 和 sim.js 的 cargoStep、cycleStep、ship、deliver、monitor、animatePlant |
| 复刻头像和镜头 | ui.js 的 layoutFleet、screenTarget、pointer 事件、jointView、accessView |
| 复刻玩家授权 | access.json，ui.js 的 takeStep、keyAction、ready、handoff |
| 核对偏差 | reports、tests、tools。优先确认坐标、关卡邻接和状态变化，再比较视觉效果 |

源码是实际运行基准。collect.js 从初始场景直接提取坐标、模型数值和运转配置。data/rules.json 和说明文档按逻辑整理。**网页没有运行时读取这些 JSON**。要永久改动查看器，应修改 src 对应函数、重建 HTML、重新导出并同步修改手写规则。调整桥段数量时也要同步更新测试中锁定的段数、镜像配对与接缝面板快捷编号。

## 复现顺序

1. **对齐坐标**。先摆 H、KEY、LIFT、CROSS、P1、P2 与 A–D 门台。模型及 JSON 共用 Y 向上的米制坐标。X 向右，-Z 指向两座上层厂。使用 docs/UE_Handoff.md 的统一坐标变换。
2. **恢复地形**。直接加载 Mine.glb 可获得同一视角下的场景。若按代码重建，terrain、bedrock、footing、ledge、seam、abut 依次负责洞穴、外部地层、支承方式、岩座和坡下岩体。洞顶及剖面前壁在 CavernClosure.glb。美术风格为分层赭石、蓝灰页岩、切角金属、哑光陶瓷护板及少量发光指示。区色 A 金、B 青、C 橙、D 绿，直达井援管洋红。保持工业桁架与天然承台交替，保留中轴视野。
3. **复刻路桥**。按 surfaces 放平台与房间，按 sockets 建通道和外接板。edgeA、edgeB 是世界坐标的折线，lo、hi 是两端肩线中心，normal 是横向单位向量。连接折线和对应肩线，再在 lo 至 hi 之间均布踏步。栏杆、跑道、扶手和边灯从 shoulder 外侧开始。每个转向平台单独占地。实际显示的纵梁不得延伸过接边。走路预览可叠加 WalkSurface.obj。
4. **恢复厂区**。以 gate 为世界锚点，完整建筑从门台向 -Z 展开。按 factories.json 的 deckCenter、walkable 与 machineryOrigin 定位设备，不要给已经是世界坐标的输送线二次叠加偏移。精确机架、门梁、键盘、风机和机械臂结构由 buildQuarry、buildMixer、buildFoundry、buildAssembly、finishFactory、createControlRoom 构造。
5. **初始化状态**。按 enemies.json 布置驻军，按 balance.json 建库存、科技、分流和补给初值。加载初始货物时设置归属为敌方。首次开局没有己方机器人和已选路径。所有工厂都在生产，主通道可选，终端位置可查看。
6. **实现规则**。逐项重现 Step 顺序、机队调度、抢占和物料分流。所有入口条件以实机位置为准，头像只表示命令。巡逻、井下增援、跨线夺回三套路径分别维护。玩家旧路和矿洞始终独立于友方主路规划。
7. **复核**。用接缝视角和 reports/joints.csv 找口，运行单厂断供和两种刷卡次序。对比每条线路、每个角色状态和批次最终归属。把固定镜头的视觉偏差与逻辑偏差分开记录。

## 数据字典

- **terrain.json**　84 个显式平台轮廓和 102 段双向连接。每段有 id、role、from、to、width、start、end、run、rise、angle、a、b、lo、hi、edgeA、edgeB、color、axis、normal、outline、steps、tiles、riser、tread。start 与 end 是从 a 起算的水平投影标量。rise 和 riser 有正负，angle 取绝对坡角。平桥 steps 为 0，但 tiles 记录铺板数。_floor_ 和 _bend_ 是哨梯接入厂区地面及坡顶连续转折的虚拟节点，不额外放置平台。J 前缀为生成的普通转角。apron 侧桥 a 在平台轮廓的接点。
- **routes.json**　按 A、B、C、D 列出机器人主路。controlPoints、cumulative、waystations.s 用于还原原型按中心点里程推进的算法。walkSurface 是台面与坡段的真实折线。serviceToPatrol 方向为第三站到所属巡逻井，distributionToGate 为第三站到主厂。patrol 存两条完整闭环，reclaim 存 12 条有向夺回路径。C、D 的 branchWalk 为侧桥三个锚点，坡段应从 terrain.sockets 读取。
- **access.json**　spots、links 为抽象玩家状态机，sides 为实际行走折线与曲线。电脑房角度用弧度，电缆提供原控制点和 49 个采样点。旧路守卫通过 home 与敌方出生表关联。
- **factories.json**　sites 中按工艺顺序记录工厂、缓冲位置、输送带、转子、装卸点和岗位。aisle 是厂内折线，普通岗用横向带符号里程。正数向 +X，负数向 -X，到两侧后都朝 -Z 延伸。±501 是高架哨标识，实际路径读取 approach。rail 中 F1–F5 的 route 为完整轨道或下送管路，slots 是同时在途的批次数。emptyReturn 为空钩回程导轨，位置按时钟反向采样。
- **enemies.json**　147 个初始驻军的 id、home、body、hp、xyz 和 slot。slot 从 1 起，岗位表 index 从 0 起。岗位可有额外敌方协防，接管后一个岗位仅驻一台己方机。敌方机动队运行时产生，不在此初始表中。
- **balance.json**　型号、三级示例、成本、生产和战斗参数。levels 是同一型号三条技能同时达到同一等级的示例。技能可以不同级。物品顺序必须读取 rules.json，避免把 C、D 的内部索引对调。
- **rules.json**　事件关系、角色可走路线、更新顺序、交接契约及推荐的多人权威边界。带有 Proposal 的字段属于接入建议。
- **anchors.json 与 anchors_ue_cm.csv**　159 个关键点，同一记录包含世界米制和 UE 厘米制坐标。CSV 的 Name 为稳定键。表中无旋转列，朝向按对应路段轴或电脑房角恢复。逐站兵力单独读 enemies.json。

## 模型拆分

Mine.glb 以语义分组烘焙。Route、Plant、Walkways、HubAndLift、Freight、Storage、Patrol、Tubes、Geology、Reader 分别对应建筑与线路。Initial_Group 下有初始守军、传送带道具、吊舱、转子、门扇和缓存等静态快照。动态接入时先隐藏将被运行时替换的对应 Initial 子组，避免双份显示。材质用顶点色、非金属哑光、发光面与内嵌标识贴图，导入时保留 COLOR_0。若模型查看器不支持发光扩展，指示线可能偏暗。实际动态灯光和 HUD 以 HTML 为准。

Fleet.glb 是展示板。两排中心 z 分别为 0 和 6，三列 x 分别为 -6、0、6。烘焙顶点已包含展示偏移，拆件后以各自位置归零。程序化步态及车轮、足关节层级保存在 sim.js 的 model、copyBot 与 gait。要做骨骼动画请从构造函数提取关节位置。

WalkSurface.obj 为单层、向上的低面数坡面。每个平台按真实接边分割，八处高架岗位楼梯接入各厂前横廊。包含中央连桥、厂内巡逻带与四条主路，开放外缘有意保留。它不覆盖机器底座、储货角及非通行装饰区域。OBJ 无内嵌单位，导入时使用米制。它不能直接代替完整生产碰撞。

## 命令

成品 HTML 无需网络。重建和几何审核只用 Python 标准库。完整导出与浏览器交互测试额外使用 NumPy 与 Playwright。可在独立虚拟环境安装 requirements.txt 并运行以下命令。已有 Chromium 时也可通过环境变量 CHROMIUM 指定可执行文件绝对路径，省去浏览器安装。

```sh
python -m pip install -r requirements.txt
python -m playwright install chromium
python build.py
python tools/export.py --glb
python tools/walk.py
python tools/test.py
python tools/import_check.py
python verify.py --working-tree
```

导出命令省略 --glb 时只生成 JSON、锚点表和接缝报告。import_check.py 临时在回环地址提供三份模型和三个解析模块，关闭后释放端口。检查原包用 python verify.py。修改后用 --working-tree 跳过原始版本的文件哈希。发布时另存新清单。不同平台的中文字体和 Canvas 光栅化可能影响贴图字节，核对模型时并看三角面数与世界范围。

测试按固定采样步长运行。脚本不依赖外部项目绝对路径。若运行环境完全没有 Python 或浏览器自动化组件，直接用桌面浏览器打开已生成的 HTML，核对 reports 中的结果即可。
