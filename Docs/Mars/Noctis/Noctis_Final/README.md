# Jump to Space · 诺克提斯迷宫与井底总装厅

火星终局 3.0　/　完整矿区、战斗模拟与可复现数据

**直接双击 Noctis_Zero_3D.html。** 桌面浏览器需启用 WebGL。使用本地文件即可打开，不依赖外网。初始为独立试战。右上角「进入矿区」可切回完整上层。重载会清空网页内的临时进度。交给下一位开发者或 AI 时保留整包，先读 **AI_HANDOFF.md**。

## 三条检查路径

1. **试两种跳跃**　选择「Ⅱ 带水电击」或「Ⅲ 跳跃双波」。这两个片段默认手动跳。电流将起时按空格，过早起跳会在电流结束前落地。双波看橙环接近自己时跳两次。还可看排水重砸、单波、30＋5 满场和双炉终结。片段含预置状态。
2. **打一整轮**　选 1–4 人，调整 P1 初始背包与 B、C、D 设施。点「开始战斗」。默认自动行动，WASD 或点击地面接管。数字键 1–4 换操控者，空格起跳，Shift 冲刺，Q 对母机使用个人物品，右键选落点，F 切换攻击优先级，P 暂停。拖动旋转、滚轮缩放。模拟同伴会自动行动。独立试战不会改动上层。
3. **从矿区下井**　进入矿区后可关闭面板从零开始。也能用「载入四厂已占、双端已刷的试档」重置至战前。此时可在 A 角落换角色点实物或编号分别拾取。点「井底」切到 B 转阀、C 断两链、D 查看故障灯。选「乘梯下井」，再点「开始战斗」。战后可签收芯片并查看地表转运。正常流程只需密钥和两处授权，不强制占厂。

## 矿区操作

E 进出指挥台，单击、拖框或 Shift 连选头像，左键指派，右键取消。自由飞行用 WASD、Q 上升、F 下降、Shift 加速。点「电梯权限」走两侧机房路线。厂区近景能定位交互装置。「接缝」检查 102 段桥梯，「货运链」可跟踪货物。「推演」的预设会重置矿区。详细规则见 docs/Level_Design.md。

## 井底文件索引

| 文件或目录 | 用途 |
|---|---|
| AI_HANDOFF.md | 复现顺序与不可变的验收要求 |
| docs/Noctis_Boss_Design.md | 四厂因果、技能数值、换形、判定、失败与结算 |
| data/encounter.json、data/skill_graph.json | 实测模拟参数、动作转移、事件及模型替换接口 |
| data/chamber_ue_cm.csv | 26 个井底和工厂位置，含 10 个独立散落物 |
| mesh/Hall.glb、HallRoof.glb、PressProxy.glb | 同原点的大厅、顶窗及可移除的动作演示架 |
| mesh/HallWalk.obj、ChamberActors.glb | 连续地面参考、影螳立方体、角色与炉斗 |
| src/zero.js、foundry.js、link.js、ops.js、hud.html | 模拟、动作、矿区联动、交互与界面 |
| tests/encounter.js、tools/chamber.py、reports/encounter.json | 战斗回归、联动脚本、64 组结果和 4 份逐招记录 |

## 矿区与共用文件索引

| 文件或目录 | 用途 |
|---|---|
| Noctis_Zero_3D.html | 当前版本可运行成品。重载页面会清空临时进度 |
| docs/Level_Design.md | 空间关系、产线、守军、机队、调度、反攻、权限和验收口径 |
| docs/Reproduction.md | 交给另一位开发者或 AI 的复现顺序、字段说明、建模方法和命令 |
| docs/UE_Handoff.md | 坐标变换、UE 服务端权威设计、数据接口、软锁防护与待实机验证项 |
| mesh/Mine.glb | 矿区剖面初始帧，含厂内设备、静态货物和守军，可独立导入 |
| mesh/CavernClosure.glb | 同原点的洞顶与被剖开的前壁，室内视角可叠加 |
| mesh/Fleet.glb | 轻、中、重三型的敌我两套模型。独立展示坐标，不要整体叠在矿区原点 |
| mesh/WalkSurface.obj | 低面数行走参考面。按组标出平台、廊桥、坡道与厂内巡逻通道 |
| data/ | 结构化地形、路径、站位、机型、管线、平衡、规则与厘米坐标表 |
| src/ | 可编辑的浏览器程序，包含程序化建模、行为模拟和交互 |
| vendor/ | Three.js r160 和 MIT 许可。check 子目录只用于模型回读检查 |
| tools/、tests/、reports/ | 生成脚本、测试案例、逐接口检查表、动态测试输出和模型回读结果 |
| build.py、verify.py、SHA256SUMS.txt | 离线重建、校验工具及发布文件指纹 |

## 快速复现

在解压后的 Noctis_Final 目录执行。以下步骤只需要 Python 3.10 或更新版本。

```sh
python verify.py
python build.py
python tools/audit.py
python tools/walk.py
```

重新生成 GLB、JSON 和运行浏览器回归建议用 Python 3.12，并安装 Playwright、Chromium 与 NumPy，详见 docs/Reproduction.md。接手者可先读 AI_HANDOFF.md，再按角色取用源码和数据。

**交付边界**　浏览器使用本地演算和模拟队友。GLB 是按逻辑分件的静态几何，程序动作由源码生成。水面和预警在运行时叠加。现有项目的影螳应替换展示用代理。未包含 UE 工程、联网服务或持久存档。请先按 docs/Reproduction.md 导入并核对坐标，再进行实际碰撞、AI、性能和联机测试。
