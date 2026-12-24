# 火星星域 · B2 基因种质与无菌垂直光培舱 — 第 2 批 Tripo 多视图资产包

**本批次内容**：边缘矮培养台（宽/窄 2 款）+ 中央固定障碍设备（4 款模块化未来科幻设备）+ 高硼硅透明隔离屏（1 款），共 **7 个独立资产文件夹**，100% 覆盖全室 35 处固定设施点位（4 座矮培养台 + 25 组中央固定设备 + 6 片透明隔离屏）。

**视觉与交互区分原则**：
- 与第 1 批 V2 保持完全一致的近未来航天倒角硬表面风格（哑光钛白 + 深石板灰 + 冷航天蓝灰，屏幕/状态槽纯黑零自发光）。
- **零滚轮、零警示橙把手**：所有固定设备均采用重型螺栓地脚底座，与第 1 批“定向轮 + 鲜橙把手”可推拉架形成一眼即懂的交互区分。

## 资产清单与 UE5 复用映射

| 文件夹编号与名称 | 单模块尺寸 `X×Y×Z` (m) | 覆盖的场景实例（详见位置标注图） |
| :--- | :--- | :--- |
| `07_PLANTER_WIDE_宽款1.2m矮培养台` | `2.40 × 4.00 × 1.20` | `PLANTER_WIDE_WEST / EAST`（无中缝、无玻璃、可翻越，Y=9.0~35.8m） |
| `08_PLANTER_NARROW_窄款1.2m矮培养台` | `1.20 × 4.00 × 1.20` | `PLANTER_NARROW_WEST / EAST`（Y=35.8m 平齐衔接至机房南墙 Y=56.0m） |
| `09_FIXED_AUTOCLAVE_无菌高压灭菌柜` | `1.60 × 2.20 × 2.40` | `Q01, Q03, Q05, Q07, Q08, Q04(2×), P2_EAST_ARM(2×)` |
| `10_FIXED_AEROPONIC_PUMP_气雾营养液泵站` | `1.60 × 2.20 × 2.40` | `Q02, CENTRAL_STEP_SOUTH/MIDDLE, Q06, P1_WEST_ARM(3×), P2_SOUTH_ARM(4×)` |
| `11_FIXED_HEPA_CABINET_风淋与HEPA净化机组` | `1.80 × 1.60 × 2.40` | `G_west_shoulder, north_left_cabinet, right_cap, main_cap(5×), upper_cab(2×)` |
| `12_FIXED_BUSBAR_WALL_配电母线限位挡墙` | `2.00 × 0.35 × 2.40` | `M_west_stop_panel, H_west/east_shoulder, N_west_stop_foot, K_base, north_cab, short_cab` |
| `13_GLASS_SCREEN_高硼硅透明隔离屏` | `2.00 × 0.15 × 2.40` | `O_isolation_glass, F_east_service_screen, right/west/north/east_glass`（6 片） |
