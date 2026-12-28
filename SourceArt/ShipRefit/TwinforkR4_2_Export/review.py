"""Lay out full-resolution Cycles frames without changing the pixels of the rendered views."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import shutil,sys,json
src=Path(__file__).resolve().parent
dst=src.parents[2]/'Saved/MenuRedesign/Round2A_ModulesAndLOD'
names=["01_stock_lod0_vs_subd","02_all_modules_lineup","03_equipped_hero_34","04_closeup_docks_deployed","05_closeup_bow_and_belly_weapons","06_closeup_terminal_and_comms","07_detached_with_modules"]
panes=[["subd","stock"],["mp","wm","terminal","comms","keel","laser","bow","shutters","legacyDock","legacyTerminal","legacyLaser","legacyBow"],["hero"],["material","weapon"],["fwd","belly","turret"],["front"],["split","tail","bay"]]
D=json.loads((src/'export_manifest.json').read_text(encoding='utf8'))
dark='#101821';white='#ebf1f8';ice='#83dafa';orange='#ff7731'
def poster(i):
    def face(n,size):return ImageFont.truetype('C:/Windows/Fonts/'+n+'.ttf',size)
    out=dst/(names[i-1]+'.png')
    raw=[src/'plates'/(n+'.png') for n in panes[i-1]]
    if len(raw)==1:
        shutil.copyfile(raw[0],out)
        return
    frames=[Image.open(p).convert('RGB') for p in raw]
    w,h=frames[0].size
    gap=8;foot=80
    cols={1:2,2:4,4:2,5:3,7:1}[i]
    labels={1:[('R4.1    /    SUBDIVISION','1,323,143  TRIS'),('R4.2    /    LOD 0',f"{D['counts']['stock_with_console'][0]:,}  TRIS")],
        2:[('Material processor','MP-01'),('Weapon station','WM-02'),('Central terminal','CORE'),('Magnetic cradles','2 + 2'),('Axial cannon','MAIN'),('Dorsal turret','5 MOUNTS'),('Recessed emitter','L1 / R1'),('Split shutters','STOWED'),('Weapon station','R2'),('Central terminal','R2'),('Dorsal turret','R2'),('Nose housing','R2')],
        4:[('Material processor','MP-01   /   DEPLOYED'),('Weapon station',f"WM-02   /   H2 GAP   {D['BVH'][0]['fuel_longitudinal_cm']:.2f} CM")],
        5:[('Swept nose fairing','L1  /  R1'),('Ventral power keel','47 CM   /   GROUND CLEARANCE'),('Twin emitter','PITCH   /   YAW')],
        7:[('Cabin release','+ 1,000 CM'),('Escape drive','CABIN'),('Capture pocket','BRIDGE')]}[i]
    cw=w*cols+gap*(cols-1);ch=(h+foot)*(len(frames)//cols)
    if i==7:cw=w+w//2+gap;ch=h+foot*2
    canvas=Image.new('RGB',(cw,ch),dark);draw=ImageDraw.Draw(canvas)
    for j,img in enumerate(frames):
        x=(j%cols)*(w+gap);y=(j//cols)*(h+foot)
        if i==7:x,y=(0,40) if not j else (w+gap,(j-1)*(h//2+foot))
        canvas.paste(img,(x,y))
        a,b=labels[j];line=y+img.height+foot//2
        if i==2 and j>=8:draw.rectangle((x,y+img.height,x+img.width,y+img.height+foot),fill='#3e3029')
        draw.rectangle((x+22,line-14,x+29,line+14),fill=orange if j%2 else ice)
        draw.text((x+46,line),('R4.2   /   ' if i==2 and j<8 else '')+a,fill=white,font=face('segoeuib',29),anchor='lm')
        draw.text((x+img.width-26,line+2),b,fill=ice,font=face('consolab',25),anchor='rm')
    canvas.save(out)
    print(out.name,canvas.size)
def report():
    from html import escape
    lines=['''<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Twinfork R4.2 · 分件与材质</title>
<style>
body{background:#0d151e;color:#e2eaf3;max-width:1380px;margin:auto;padding:3vw;font:16px/1.65 "Microsoft YaHei",sans-serif}
a{color:#81dcff;text-decoration:none}a:hover{text-decoration:underline}
b,small{color:#ffa265}h1,h2{margin:1.5em 0 .5em}h1{letter-spacing:1px;margin:0}
table{border-collapse:collapse;min-width:90%;font:14px/1.7 Consolas,monospace}
td,th{padding:7px 14px;text-align:left;vertical-align:top;border-bottom:1px solid #30404f}
tr:nth-child(odd){background:#142331}th{background:#2b4153}nav{display:flex;gap:24px;flex-wrap:wrap}
section{overflow:auto}i{display:inline-block;width:16px;height:16px;vertical-align:middle;margin-right:10px;border:1px solid #888}
</style><small>ROUND 2A　/　BLENDER　/　CM</small><h1>Twinfork R4.2　交付清单</h1>
<nav><a href="#parts">分件与 FBX</a><a href="#mat">UE 材质参数</a><a href="#test">机构与净空</a><a href="export_manifest.json">原始清单</a><a href="Twinfork_R4_2.blend">Blender 工程</a></nav>''']
    def table(cols,rows):
        lines.append('<section><table><tr>'+''.join('<th>'+x+'</th>' for x in cols)+'</tr>')
        for row in rows:lines.append('<tr>'+''.join('<td>'+str(x)+'</td>' for x in row)+'</tr>')
        lines.append('</table></section>')
    counts=D['counts']
    lines.append('<h2>整船三角面数</h2>')
    table(['统计范围','LOD0','LOD1','LOD2'],[[title,*[f'{v:,}' for v in counts[key]]] for key,title in [('bare','素船'),('stock_with_console','对比图素船，含中央终端'),('equipment','全套挂载件'),('equipped','全装备，含开舱双叉'),('unique_files','每款文件计一次，含互斥变体')]])
    lines.append('<p>整船按实际装配数量统计。对比图左侧为原工程地球菜单图层，包含文字、曲线和细分后的机构，共 1,323,143 个三角面。右侧为同机位的游戏网格。</p>')
    lines.append('<h2 id="parts">分件与 FBX</h2><p>点击面数打开对应文件。导入 LOD0，再为同一静态网格指定 LOD1 和 LOD2。FBX 采用 −Y 前向、+Z 朝上，单位为厘米。沿用项目导入约定，按表设置网格组件缩放。挂点本身的缩放另计。完整变换矩阵及逐件材质槽见 JSON。</p><p>未装 Dock 使用 ForkArmor，两个 Dock 同时挂载使用 ForkArmorBays。前后腿、两侧插座、三种炮塔鞍座和四个通讯器按名称选择相应变体。表中原资产仅作映射参考。</p>')
    rows=[]
    for n,v in D['assets'].items():
        row=[n]+['<a href="'+q['file']+'">'+str(q['triangles'])+'</a>' for q in v['LODs']]
        loc='<br>'.join(' / '.join(f'{x:g}' for x in q['origin_UE_cm']) for q in v['installed'])
        rows.append(row+[loc,' '.join(map(str,v['component_scale'])),v['original'] or '新增组合支架'])
    table(['分件','LOD0','LOD1','LOD2','装配原点 XYZ','缩放','原资产'],rows)
    lines.append('<h2>独立闭合凸碰撞体</h2><p>四个船体代理单独使用。六个 UCX 对应两站主体、屏幕和托盘，导入时与对应显示网格组合。共 '+str(counts['collision'])+' 个三角面。</p>')
    table(['文件','三角面','对应资产'],[['<a href="'+v['file']+'">'+n+'.fbx</a>',v['triangles'],v['original']] for n,v in D['collision'].items()])
    lines.append('<h2 id="mat">UE 材质参数</h2><p>RGB 使用线性值。自发光颜色乘以强度，清漆列为权重与粗糙度。无外部位图。碳纤维使用局部位置绕 Y 旋转 0.785 弧度的双色棋盘，每厘米 2.1 格，双色参数见 JSON。玻璃使用双面半透明，折射率 1.55，透明材质的不透明度取 0.193 加 Fresnel 后限制在 0 到 1。文字和开放式饰条用双面材质。</p>')
    def rgb(v):return ' '.join(f'{a:g}' for a in v)
    rows=[]
    for n,m in D['materials'].items():
        c=m['BaseColor_linear']
        swatch=''.join(f'{int(v**(1/2.2)*255):02x}' for v in c)
        rows.append(['<i style="background:#'+swatch+'"></i>'+n,rgb(c),m['Metallic'],m['Roughness'],rgb([m['ClearCoat'],m['ClearCoatRoughness']]),rgb(m['Emission_linear'])+' × '+str(m['EmissionStrength']),m['Alpha']])
    table(['材质槽','Base Color','金属度','粗糙度','清漆','自发光','Alpha'],rows)
    lines.append('<h2 id="test">机构与净空</h2>')
    table(['精度','船上口沿 X 余量 cm','按 21 cm 外半径保守值','脚掌 Z','主炮离地','对接 / 推出 / 半分离 / 分离交叉数','材料站 / 武器站冲突对数'],[[i,b['fuel_longitudinal_cm'],b['fuel_conservative_cm'],b['ground_cm'],b['belly_clearance_cm'],' / '.join(str(b['cabin_vs_equipped_frame_'+k]) for k in ['locked','eject','half','separated']),str(len(b['Material_201']))+' / '+str(len(b['Weapon_201']))] for i,b in enumerate(D['BVH'])])
    lines.append('''<p>船体加油口中心为 (228, −646, 16)。SM_Port_Fueling 为太空港设施。沿船体 X 方向计算 R4.1 口沿与武器站鞍座的包络间距。两站各采样 201 个姿态，检查门、滑架、支撑杆、折叠叶片之间以及运动件与开口船体之间的三角面交叉。</p>
<p>托盘有效深度调整为 29.5 cm，避免展开过程中扫过屏幕。髋、膝和踝的 Z 坐标分别为 −62、−132、−172 cm。终端背面与 X302 共面，检查时向外偏置 0.002 cm 排除接触。通讯器按左右各两台装配。</p>
<p>对接检查按座舱位移 0、120、500、1,000 cm 取样。侧臂收回 158 cm，锁销升起 32 cm。武器覆盖两翼和舰艏 ±6°、座舱顶炮 −8° 至 80° 俯仰、每 15° 偏航取样及后坐端点。取样结果见 JSON。固定装配搭接和伸缩套筒内部不作实体布尔相交判定。本阶段未导入 UE。</p></html>''')
    (src/'review.html').write_text(''.join(lines),encoding='utf8')
for i in sys.argv[1:] or range(1,8):
    if i=='tables':report()
    else:poster(int(i))
