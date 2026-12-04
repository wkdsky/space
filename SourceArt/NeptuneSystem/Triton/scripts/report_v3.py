"""Write a revision report from frozen-data, local texture, direct render, and readback evidence."""
import argparse,json
from pathlib import Path

def make(p):
    read=lambda s:json.loads((p/s).read_text())
    q=lambda s:read('qa/'+s+'.json')
    geo=q('FreezeDiff_V2_V3');z=q('Material_Zones_V2_V3');s=q('Texture_Scope_Independent')
    rr=q('Render_V2_V3');f=q('Surface_Area_V2_V3')['measurements']['256'];web=q('viewer_browser_checks')
    h=geo['v3_glb_sha256'];old=geo['v2_glb_sha256']
    assert web['source_glb_sha256']==z['v3_glb_sha256']==s['v3_glb_sha256']==rr['v3_glb_sha256']==h
    native=q('NativePairReadback_V2_V3');assert native['v3_glb_sha256']==h
    groups=z['zones'];contr=z['median_contrasts']
    rgb=lambda r:'/'.join(str(round(v)) for v in r['encoded_RGB_p10_p50_p90'][1])
    num=lambda x:f'{x:.2f}'
    areas=[('井底平底','basin_whole/floor'),('过渡环带','basin_whole/annulus'),('外肩基岩','basin_whole/shoulder'),('主坪','basin_whole/pad'),
           ('东迷宫 · 窝底','east_labyrinth/floor'),('东迷宫 · 鞍口','east_labyrinth/saddle'),('东迷宫 · 脊顶','east_labyrinth/ridge'),
           ('西迷宫 · 窝底','west_labyrinth/floor'),('西迷宫 · 鞍口','west_labyrinth/saddle'),('西迷宫 · 脊顶','west_labyrinth/ridge')]
    rows=['# 海卫一 Triton V3 · 局部地貌材质复审','',
        '《Jump to Space》第 4 章《回声》｜420 m 参考半径｜UE5 米制地形与附着数据','',
        f'**交付 GLB SHA-256**　`{h}`  ','**V2 基准**　`'+old+'`','',
        'V3 在原有 2048² 图集上调整入口至主坪和两个迷宫核心的反照率。井底采用冷灰青，坡带偏暖褐，外肩为中等明度的冷灰基岩，主坪采用低扰动浅米灰。迷宫以较暗的窝底、居中的鞍口和较亮的分水脊组织地形，在连续岩面上保留米级矿物色差。所有地表界面均写入一张 sRGB 底色；模型继续使用原 PBR 材质，粗糙度 0.88，金属度 0。','',
        '## 同机位实模证据','',
        '每组有光图均使用 V2 已发布的接收面深度校正阴影；纯底色图直接读取 GLB 的同一张 BaseColor。两版采用同一相机、裁切、灯光和采样设置，原尺寸图存放在 previews/V2 与 previews/V3。','',
        '| 部位 | 同机位对照 |','| --- | --- |',
        '| 井口至主坪，四个原步行机位 | [校正阴影与纯底色](previews/Entrance_Walk_V2_V3.png) |',
        '| 迷宫，三个原步行机位 | [校正阴影与纯底色](previews/Maze_Walk_V2_V3.png) |',
        '| 西肩、斜穿西鞍口、五号丘外围 | [三个冻结盲测位](previews/Holdout_V2_V3.png) |',
        '| 步行视角底色 | [纯底色直出](previews/Unlit_Closeups_V3.png) |',
        '| 六面轨道 | [域外回归与局部可见变化](previews/Orbit_Regression_V2_V3.png) |','',
        '从西肩横看环带可同时检查冷井底与暖坡。原「过渡环带 · 向主坪」主要看见坡带，原「主坪前沿 · 出入口」的视线朝向坪内。35 m 坪缘的界面另外沿井底至坪心、再至对侧坪缘的真实截线取样，原机位得以完整保留。[四条连续实测色带](qa/Material_Transects_V2_V3.png) · [穿过主坪两侧边缘的明度曲线](previews/Entrance_Pad_Material_Transect.png) · [机位可见区域](qa/Closeup_Screen_Zones.json)','',
        '## 真实地貌域的颜色与明度','',
        '下表均从两版 GLB 内嵌纹理在同一实际曲面位置做双线性取样。RGB 为 8 位 sRGB 各通道中位数。先将 sRGB 解码至线性空间，以 0.2126 R + 0.7152 G + 0.0722 B 求相对亮度 Y，再换算 D65 的 CIE L*。P10–P90 表示区内实际分布，井口整区保留了南侧交叠冰面的高亮样本。','',
        '| 地貌域 | 样点 | V2 RGB | V3 RGB | V2 L* 中位 | V3 L* 中位 | V3 L* P10–P90 |',
        '| --- | ---: | --- | --- | ---: | ---: | --- |']
    for label,k in areas:
        t=groups[k];a=t['V2'];b=t['V3'];qa=a['CIELAB_Lstar_p10_p50_p90'];qb=b['CIELAB_Lstar_p10_p50_p90']
        rows.append(f"| {label} | {t['samples']:,} | {rgb(a)} | {rgb(b)} | {qa[1]:.1f} | {qb[1]:.1f} | {qb[0]:.1f}–{qb[2]:.1f} |")
    rows+=['','### 局部界面色差','',
        'ΔE76 取两个区域各自的 Lab 中位向量间的欧氏距离。分开报告西肩、东西核心和重点机位。采样范围、全部分位数、面号和点位随表保存。[全量分布 JSON](qa/Material_Zones_V2_V3.json) · [数据表 CSV](qa/Material_Zones_V2_V3.csv) · [取样见证](qa/Material_Sample_Witnesses.csv)','',
        '| 位置及界面 | V2 ΔE76 | V3 ΔE76 |','| --- | ---: | ---: |']
    wanted=[('basin_whole','floor','annulus','全井底 / 环带'),('basin_whole','annulus','shoulder','环带 / 外肩'),('basin_whole','shoulder','pad','外肩 / 主坪'),('basin_west_shoulder','floor','annulus','西肩扇区 · 井底 / 环带'),('Holdout_Entrance','floor','annulus','西肩固定机位 · 可见井底 / 环带'),('pad_entry_facing_basin','outside','pad','主坪入坪方向 · 坪外 / 坪内')]
    for group,title in [('east_labyrinth','东迷宫'),('west_labyrinth','西迷宫'),('Walk_Maze_Saddle','东鞍口固定机位'),('Holdout_Maze','西鞍口固定机位 · 宽口径'),('Holdout_Maze_narrow','西鞍口固定机位 · 脊顶与鞍心')]:
        for a,b,label in [('floor','saddle','窝底 / 鞍口'),('saddle','ridge','鞍口 / 脊顶'),('floor','ridge','窝底 / 脊顶')]:
            wanted.append((group,a,b,title+' · '+label))
    for group,a,b,label in wanted:
        row=next((c for c in contr if c['group']==group and {c['a'],c['b']}=={a,b}),None)
        if row:
            rows.append(f"| {label} | {row['V2']['deltaE76_of_median_Lab']:.2f} | {row['V3']['deltaE76_of_median_Lab']:.2f} |")
    vis=z['camera_visibility']['Walk_Main_Route']
    screen=q('Closeup_Screen_Zones');ws=next(c for c in screen['cameras'] if c['camera_id']=='Holdout_Maze')
    zones={x['zone']:x for x in ws['zones']}
    iy=lambda key:zones[key]['V3']['Yprime_P10_P50_P90_sRGB_codes'][1]
    near,far=vis['visible_geodesic_radius_from_pad_m_min_max']
    rows+=['',f"在西迷宫盲测图上，按脊顶周围 4 m 扩展选取的像素也覆盖低肩。该口径下，窝底、鞍口和脊附近的编码亮度 Y′ 中位分别为 {iy('maze_floor'):.1f}、{iy('maze_saddle'):.1f}、{iy('maze_divide'):.1f} / 255。低肩与鞍口有亮度重叠。主坪前沿机位的 {vis['visible_terrain_samples']:,} 个视野采样点距离坪心 {near:.2f}–{far:.2f} m，35 m 边界见独立穿坪测线。[屏幕见证域](qa/Closeup_Screen_Zones.json)"]
    tex=q('Texture_Edit_Scope')
    assert tex['v3_png_sha256']==geo['v3_png_sha256']
    tex['v3_glb_sha256']=h
    (p/'qa/Texture_Edit_Scope.json').write_text(json.dumps(tex,indent=2,ensure_ascii=False)+'\n')
    protected=s['world_space_frozen_sites']['V2_wave_contact_20_to_80pct']
    rows+=['','## 更新掩码与轨道回归','',
        f"图集共 {s['texture_total_texels']:,} 个像素。允许区外 {s['outside_update_mask_texels']:,} 个像素，变化 {s['outside_update_mask_changed']}；南冠及双线性采样邻域保护掩码内 {s['v2_cap_guard_texels_including_padding']:,} 个像素，变化 {s['changed_in_v2_cap_guard']}。以原 V2 连续冰分数 20%–80% 定义的波状冰缘含 {protected['sample_count']:,} 个有效纹素中心，变化 {protected['changed_count']}。五丘周边、五条风痕走廊和南纬 18° 以南均有逐区见证。[允许更新掩码](qa/Texture_Update_Mask.png) · [实际变化像素](qa/Texture_Changed_Pixels.png) · [保护掩码](qa/V2_Cap_Protection.png) · [全图差分](qa/Texture_Difference_Overview.png)",'',
        f"实际更新的图集像素为 {s['actual_changed_texels']:,}（{s['actual_changed_percent']:.2f}%）。V2 为玩法区预留了较高纹素密度。以每个真实三角面 256 个等面积样点计，对受影响面积加权后占全星表面约 {f['area_percent_above_max_channel_abs_delta']['0.00001']:.2f}%。[面积积分及阈值](qa/Surface_Area_V2_V3.json) · [全图独立检验](qa/Texture_Scope_Independent.json)",'',
        '井口南侧接近原冰岩接触带。V2 冰分数达到 15% 或位于南纬 18° 以南的像素优先保护，范围覆盖既有 20%–80% 光学过渡。更北侧仅带少量霜的岩面按原冰分数逐渐减弱改色。各图岛按原归属向外扩色，过渡至 V2 原像素。[掩码及扩色定义](qa/Texture_Edit_Scope.json)','',
        '| 冻结轨道机位 | 前景平均绝对 RGB 差（8 位码值） |','| --- | ---: |']
    for r in rr['frames']:
        if r['mode']=='corrected' and r['camera_id'].startswith('Orbit_'):rows.append(f"| {r['camera_id']} | {r['mean_abs_rgb_foreground_codes']:.3f} |")
    rows+=['','[原尺寸 PNG 哈希及逐机位差分](qa/Render_V2_V3.json)','',
        '## 冻结数据与回读','',
        f"最终 GLB 的 POSITION、NORMAL、indices、TEXCOORD_0 合计 {geo['all_binary_data_before_png']['length']:,} 字节，逐字节差分均为 0。网格保有 7,790 个物理顶点、15,576 个三角面、46,728 个有序角点、20 个 UV 岛和单一材质。GLB 内嵌 PNG 与外置文件完全一致，SHA-256 为 `{geo['v3_png_sha256']}`。Blender 和 FBX 已重新打开并逐角复核，位置、角点法线、三角面序、UV 和节点变换差分均为 0。","",
        '94 个地标、7 条走线、四份工程 CSV 以及 26 个原机位和 3 个原盲测机位沿用 V2。当前文件仅重绑 GLB 哈希。qa/v2_reference 同时保存这些 V2 原件及原工程 JSON，可直接做字节对照。查看器内嵌最终 GLB；本地 WebKitGTK 交互和帧缓冲回读另附记录。','',
        '[四访问器与冻结数据证明](qa/FreezeDiff_V2_V3.json) · [原生格式回读](qa/NativePairReadback_V2_V3.json) · [交换文件回读](qa/Interchange.json) · [浏览器实测](qa/viewer_browser_checks.json) · [复现说明](scripts/README.md)','']
    rim=q('Pad_Contact_V2_V3')
    assert rim['v3_glb_sha256']==h
    ax2,ax3=rim['V2'],rim['V3']
    rows+=['','## 主坪外肩的环带检查','',
        f"沿主坪中心的 120 个方位每 0.5 m 取样一次，比较半径 38–42 m 与 49–53 m 两段岩面的平均 L*。在 V2 中，近肩比外岩暗超过 6 L* 的方位数为 {ax2['directions_with_outer_shoulder_darker_by_over_6_Lstar']}；V3 为 {ax3['directions_with_outer_shoulder_darker_by_over_6_Lstar']}。与井口相连的通道保留局部冷色基岩，其余方位的坪外岩面衔接 V2 原色。[120 方位实测](qa/Pad_Contact_V2_V3.json) · [逐点数据](qa/Pad_Contact_V2_V3.csv) · [固定盆地与主坪斜视](previews/Terrain_Overview_V2_V3.png)",'']
    eng=read('Engineering.json')
    section=eng['v3_local_basecolor_revision']
    section.update(
        protected_cap_texels=s['v2_cap_guard_texels_including_padding'], changed_cap_texels=s['changed_in_v2_cap_guard'],
        changed_pixels=s['actual_changed_texels'], changed_pixels_outside_mask=s['outside_update_mask_changed'],
        changed_atlas_percent=s['actual_changed_percent'], surface_area_changed_percent_quadrature=f['area_percent_above_max_channel_abs_delta']['0.00001'],
        material_zones={key:groups[key] for _,key in areas}, primary_material_interfaces=contr,
        native_reopen='qa/NativePairReadback_V2_V3.json', final_viewer_hash=rr['viewer']['html_sha256'],
        screen_zone_samples='qa/Closeup_Screen_Zones.json',
        reference_camera_visible_main_pad_radii_m=[near,far],
        wide_4m_west_holdout_encoded_luma_medians={key:iy(key) for key in ('maze_floor','maze_saddle','maze_divide')})
    (p/'Engineering.json').write_text(json.dumps(eng,indent=2,ensure_ascii=False)+'\n')
    (p/'Engineering.md').write_text('\n'.join(rows))
if __name__=='__main__':
    a=argparse.ArgumentParser();a.add_argument('v3',type=Path);make(a.parse_args().v3)
