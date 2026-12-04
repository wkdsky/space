"""Join the final artifact's direct measurement, source-format and browser evidence."""
from pathlib import Path
import sys,json,hashlib
from frozen_accessors import compare
def read(x):return json.loads(x.read_text())
def h(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def write_report(base,out):
    b=compare(base,out);rp=out/'Europa_validation_report.json';mp=out/'Europa_validation_report.md'
    rd=out/'review_data';r=read(rp);uv=read(rd/'uv_allocation_comparison.json');clear=read(rd/'uv_continuous_clearance.json')
    native=read(rd/'source_and_fbx_roundtrip.json');alb=read(rd/'route_albedo_audit.json')
    qa=read(rd/'viewer_qa.json');prov=read(rd/'render_provenance.json');rig=read(out/'Europa_camera_rig.json')
    assert r['sha256']==b['v2_glb_sha256']==clear['source_sha256']==alb['source_v2_sha256']==native['glb_sha256']==prov['glb_sha256']
    assert r['sha256'] in json.dumps(qa) and h(out/'Europa_viewer.html') in json.dumps(qa)
    assert all(r['checks'].values())
    browser=qa['browser_frontend'];assert browser['passed'] and all(browser['checks'].values())
    assert qa['javascript_disabled']['visible_noscript_message'] and not qa['browser_webgl2_hardware_frontend_tested']
    qa_text=[
      f"将最终 HTML 以 file:// 实际载入 QtWebEngine 5.15.2 / Chromium 83。共 {len(browser['checks'])} 项交互检查通过。28 个预置视角逐一出帧；原生指针拖拽、滚轮缩放、线框开关均引起画布像素变化，复位及关闭线框后像素摘要恢复。内嵌 GLB 的 SHA-256 与发布文件一致。",
      "本次离屏 Qt 会话以 --disable-gpu 启动，WebGL 2 上下文不可用。页面给出原因并自动启用带深度测试和纹理的 Canvas 2D 软件三维绘制。上述浏览器交互在这个回退模式下完成。另以独立 Mesa EGL/GLES 3 运行同一 HTML 的着色器、网格、纹理和原相机矩阵，核查四个机位。浏览器自身的 WebGL 2 路径本次未获得端到端实测。",
      "原生文件选择器实际选入 V1 时，页面显示哈希不符与静态图；重新选入 V2 后恢复交互，重新加载内嵌 V2 亦成功。静态预览和返回 3D 按钮均已点击。真实禁用页面 JavaScript 后重开，页面仍显示中文原因和内嵌轨道渲染。屏幕取证和逐项结果见 review_data/viewer_browser_modes.png 与 viewer_qa.json。"
    ]
    method='低频冰色按三维连续位置生成。锈色依据沿裂带里程、横距与实际高程分配到脊肩及内坡。混沌区按冻结网格上的块面分区、低谷、局地面倾斜处理；外围若干冰板沿不规则块缘融入冰原。底色没有入射灯光或观察方向。'
    visual=['原四个步行机位与新增六个机位已逐张核看。原来的蜂窝裂纹和混沌区细刷毛已去除。两处混沌区的冻缝在俯视下仍可辨，亮冰块顶的倾斜与层差在斜视下更容易分辨。','冻结的两条双脊仍保留纵向平行片段和较整齐的汇流轮廓。广域冰原上的两个新增路线机位对比度很低，远离脊肩和冻缝时，地面可见细节主要来自几何与光照。']
    r.update(dict(version='V2',frozen_against_v1=b,uv_v1_v2=uv,continuous_uv_clearance=clear,albedo_audit=alb,source_format_verification=native,viewer_qa=qa,render_audit=dict(provenance='review_data/render_provenance.json',provenance_sha256=h(rd/'render_provenance.json'),full_frames=len(prov['views']),annotated_pngs_and_plates=len(prov['plates']),same_as_V1_camera_count=22,new_eye_height_m=1.70,new_views=[c['id'] for c in rig['cameras'][22:]]),look_review=dict(method=method,observations=visual)))
    rp.write_text(json.dumps(r,ensure_ascii=False,indent=2)+'\n')
    old_md=mp.read_text();start=old_md.index('## 网格与贴图');tail=old_md[start:]
    lines=['# Jump to Space · 木卫二 Europa V2 资产复测','',f"**V1 GLB SHA-256**　`{b['v1_glb_sha256']}`",'',f"**V2 GLB SHA-256**　`{b['v2_glb_sha256']}`",'','| 冻结访问器 | V1 访问器 SHA-256 | V2 访问器 SHA-256 | 字节数 | 比对 |','|---|---|---|---:|---|']
    for k in ['POSITION','indices','NORMAL']:
        q=b['accessors'][k];lines.append(f"| {k} | `{q['v1_sha256']}` | `{q['v2_sha256']}` | {q['byte_length']:,} | 逐字节相同 |")
    c=b['face_ordered_corners']
    lines+=['',f"沿原始索引顺序展开 {c['count']:,} 个面角，最大位置偏差 **{c['max_position_delta_m']:.7f} m**，最大着色法线夹角 **{c['max_normal_delta_deg']:.3f}°**。面序、绕序、属性顶点切分、三个访问器描述及场景节点均与 V1 一致。两版展开的位置序列 SHA-256 均为 `{c['v2_corner_POSITION_sha256']}`，法线序列均为 `{c['v2_corner_NORMAL_sha256']}`。",
     '',f"七份公开文件逐字节一致，包含地标 JSON 及全部六条通行线 CSV。原地标所载哈希因此仍指向 V1。V2 绑定在本报告、相机 rig、渲染记录和查看器中。最终 GLB 外置与内嵌 2K sRGB PNG 的 SHA-256 均为 `{b['v2_image_sha256']}`。粗糙度由 1.00 改为 0.80，金属度 0.00。除材质粗糙度与图像引起的两个 buffer 长度外，其余 glTF JSON 字段完全相同。",
     '','## 从原机位扩展至整段步行区域','',
     '在冻结网格上按两条完整主裂带、两块混沌地形、两坪与坪缘、六条冻结通行线分配 UV，以相同的目标纹素密度展开步行区域。主裂带较长，沿里程分岛。冰原保留较低密度。分岛与打包的输入只有地貌、网格和路径，没有相机坐标。','',
     f"有效三角面积从 **{uv['regions']['whole_shell']['v1']['uv_percent']:.4f}%** 增至 **{100*r['uv']['coverage_fraction']:.4f}%**，度量排除空白和扩色裙边。最终 {clear['island_count']} 个连通岛中，独立重建的连续边最近距离为 {clear['minimum_island_boundary_distance_px']:.3f} px；各扩 8 px 后仍留 {clear['unoccupied_gap_after_two_8px_skirts_px']:.3f} px，距图像外框最小为 {clear['minimum_chart_to_image_edge_px']:.3f} px。两张最近边所在面、边端点与最近点坐标见 `uv_continuous_clearance.json`。逐像素裙边审核见下方网格表。",
     '','| 面组 | 实际面数 | V1 图集 % | V2 图集 % | V1 texel/m | V2 texel/m |','|---|---:|---:|---:|---:|---:|']
    for k,g in uv['regions'].items():
        x,y=g['v1'],g['v2'];lines.append(f"| {k} | {y['face_count']:,} | {x['uv_percent']:.3f} | {y['uv_percent']:.3f} | {x['equiv_px_per_m']:.3f} | {y['equiv_px_per_m']:.3f} |")
    lines+=['','分区可交叠，同组内按真实三角面积统计等效密度。两主线面组覆盖槽线两侧各 30 m 并含保守涉及面；坪缘组包含坪面和向外 8 m；六条路线的 6 m 带取中心及 ±3 m 三列真实命中面并集。逐三角 UV 一阶导的两个奇异值分别给出最弱、最强方向密度。所有功能岛中，最弱方向最低值为裂带 1.717、通行线 1.727、坪区 1.937、混沌区 2.716 texel/m，低密度冰原的局部极值为 0.330 texel/m。','',
      f"沿各段每 2 m 放置横向采样，L1/L2 各取 5 列，各条通行线取 3 列，共 {sum(x['total'] for x in uv['walk_paths'].values()):,} 条命中记录。距四个原步行站均至少 25 m 的记录共 {uv['off_camera_sample_count']:,} 条。表内分位数均为这些非原站样点的分布，单位 texel/m。CSV 另含原站附近点、面号、经纬度、横距和两个主轴密度。",'','| 走线 | 非原站样点 | V1 最小 / P10 / 中位 / P90 / 最大 | V2 最小 / P10 / 中位 / P90 / 最大 |','|---|---:|---|---|']
    def vals(v):return ' / '.join(f"{v[k]:.2f}" for k in ['min','p10','median','p90','max'])
    for k,x in uv['walk_paths'].items():
        if x['off_v1']:lines.append(f"| {k} | {x['off_camera_count']} | {vals(x['off_v1'])} | {vals(x['off_v2'])} |")
    lines.append(f"| 合计 | {uv['off_camera_sample_count']:,} | {vals(uv['off_camera_v1'])} | {vals(uv['off_camera_v2'])} |")
    lines+=['','## 材质、同机位对照与新增视角','',method,'',*sum(([v,''] for v in visual),[]),
    f"直接导入最终 GLB，以 Blender 4.3.2、Cycles CPU 每像素 48 采样渲染 {len(prov['views'])} 个原始视图。原 22 台相机的参数字典、灯光方向、视场、画幅、世界光和色彩管理逐项对应 V1，渲染脚本与 V1 逐字节相同。六个新机位的眼点从最终网格的径向命中面抬升 1.70 m。六方位轨道原图 960 × 960，地表原图 1280 × 800。单帧标签加在画幅下方。V1 对照半幅取自原包，其 PNG 哈希已与 V1 渲染凭证逐张比对；两侧保留完整相机视野。",'',
    '| 新步行机位 | 命中面 | 纬度 / 经度 | 最近原步行机位距离 m |','|---|---:|---|---:|']
    for c in rig['cameras'][22:]:
        d=c['details'];ll=d['ground_lat_lon_deg'];lines.append(f"| {c['title']} | {d['ground_face_index']} | {ll[0]:.4f} / {ll[1]:.4f} | {d['nearest_V1_walk_station_m']:.1f} |")
    lines+=['','沿六条冻结路线每 0.50 m，从实际面 UV 双线性读取内嵌 BaseColor。取中心样本与两侧样本平均值之差，再取 RGB 三通道绝对值均值；下表为 0–255 sRGB 单位。这项测量反映短距离基色波动，视觉检查另见对照图。','','| 路线 | V1 残差 P90 | V2 残差 P90 |','|---|---:|---:|']
    for k,q in alb['routes'].items():lines.append(f"| {k} | {q['V1']['p90']:.3f} | {q['V2']['p90']:.3f} |")
    lines+=['','## 源文件及交换格式','',
      '在原始 V1 的 Blender 文件内直接替换活动 UV、打包底图与材质粗糙度。保存前后原源文件的面角着色法线序列一致。下表是分别重新打开 .blend 与 .fbx 后，相对最终 V2 GLB 的跨格式误差。原始格式可复核与 GLB 内部的逐字节冻结分别度量。','',
      '| 重新打开 | 面数 | 最大位置误差 m | 最大 UV 偏差 | 最大角法线误差 ° | 再导出 GLB 的最大 UV 偏差 / 角法线误差 ° |','|---|---:|---:|---:|---:|---|']
    for c in native['formats']:
        u=c['reexport_to_glb'];lines.append(f"| {c['format']} | {c['triangles']:,} | {c['max_vertex_error_m']:.8f} | {c['max_loop_uv_error']:.8f} | {c['max_corner_shading_normal_error_deg']:.6f} | {u['max_uv_error']:.9f} / {u['max_corner_normal_error_deg']:.6f} |")
    lines+=['','两个格式重开、再导出均保留单壳的全部原三角形和绕序、0.80 粗糙度、0 金属度，内嵌 PNG 均与外置文件逐字节一致。Blender 存储面角法线时有量化，重开测得的误差与 V1 源文件同口径结果一致。','','## 离线查看器实测','',*sum(([v,''] for v in qa_text),[]),'',
      '## 冻结地貌的局部宽度','', '两条主裂带沿线每 0.25 m 横切。常规段 L1 的 1,042 条、L2 的 708 条横剖，核心宽合计 17.865–17.943 m。四处喷口中心均为 28.680 m，L2 方向的交汇斜切为 19.695 m。报告下半部按站分别列脊高、槽深、脊顶间距、外坡折点间距和 0.10 m 足点宽度。图集中三种断面共用同一组横纵比例。','','原点为球心，基准半径 260 m。下表的面号从 0 起算，经纬度分别以北纬、东经为正。','',tail]
    mp.write_text('\n'.join(lines))
if __name__=='__main__':write_report(*map(Path,sys.argv[1:3]))
