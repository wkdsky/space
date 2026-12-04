"""Label full, uncropped Cycles frames and assemble inspection plates."""
import json,hashlib,sys,os
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,PngImagePlugin
import numpy as np
root=Path(__file__).resolve().parent
out=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else root/'out'
raw=Path(os.environ.get('EUROPA_RAW_DIR',str(out.parent/'work'/'raw')));dest=out/'renders';dest.mkdir(exist_ok=True)
rig=json.loads((out/'Europa_camera_rig.json').read_text())
report=json.loads((out/'Europa_validation_report.json').read_text())
sha=rig['sha256'];assert sha==report['sha256']==hashlib.sha256((out/'SM_Europa.glb').read_bytes()).hexdigest()
fonts='/usr/share/fonts/opentype/noto/NotoSansCJK-'
def font(size,b=False):return ImageFont.truetype(fonts+('Bold' if b else 'Regular')+'.ttc',size,index=2)
def latfont(size,b=False):return ImageFont.truetype('/usr/share/fonts/truetype/open-sans/OpenSans-'+('Bold' if b else 'Regular')+'.ttf',size)
def save(image,name,tag):
    info=PngImagePlugin.PngInfo();info.add_itxt('SourceAsset','SM_Europa.glb');info.add_itxt('SHA256',sha);info.add_itxt('Camera',tag)
    image.save(dest/(name+'.png'),pnginfo=info,compress_level=6)
ink=(228,237,242);muted=(163,185,196);accent=(219,158,125);base=(15,24,32);slate=(41,59,70)
cams={c['id']:c for c in rig['cameras']}
def txt(draw,xy,s,ft,color=ink,anchor='la'):draw.text(xy,s,font=ft,fill=color,anchor=anchor)
def rawimg(k):return Image.open(raw/(k+'.png')).convert('RGB')
for k,c in cams.items():
    provenance=json.loads((raw/(k+'.json')).read_text())
    assert provenance['source_glb_sha256']==sha and provenance['camera']==c and provenance['render_file_sha256']==hashlib.sha256((raw/(k+'.png')).read_bytes()).hexdigest() and provenance['percentage']==100
    im=rawimg(k);w,h=im.size
    sheet=Image.new('RGB',(w,h+60),base);sheet.paste(im,(0,0))
    d=ImageDraw.Draw(sheet); d.line([(0,h),(w,h)],fill=slate,width=1)
    txt(d,(20,h+27),c['title'],font(22,True),anchor='lm');txt(d,(w-20,h+28),'EUROPA  /  '+k.upper().replace('_',' '),latfont(14),muted,'rm')
    save(sheet,k,k)
def location_ring(k,im):
    # Spherical boundary samples are ray hits on GLB face planes. Projection uses
    # the exact orthographic rig. Markers are composited only on the reference plates.
    from glb_io import read_glb
    pp,ff,*_=read_glb(out/'SM_Europa.glb');tr=pp[ff]
    ns=np.cross(tr[:,1]-tr[:,0],tr[:,2]-tr[:,0]);dd=np.einsum('ij,ij->i',ns,tr[:,0])
    edge=np.cross(tr,np.roll(tr,-1,axis=1))
    c=cams[k]; eye=np.array(c['eye_m']);tar=np.array(c['target_m']);ori=np.array(c['up'])
    def unit(v):return v/np.linalg.norm(v)
    lo=unit(tar-eye); rt=unit(np.cross(lo,ori)); up=unit(np.cross(rt,lo)); W,H=im.size
    region=next(z for z in report['pads']+report['vents'] if z['id']==k)
    center=np.array(region['center_hit']['unit_dir']);erad=region['radius_m']/260
    u=unit(np.cross([0,0,1.],center));v=np.cross(center,u)
    pts=[]
    for az in np.linspace(0,np.pi*2,129):
        d=center*np.cos(erad)+(u*np.cos(az)+v*np.sin(az))*np.sin(erad)
        valid=np.where((np.einsum('fki,i->fk',edge,d)>=-2e-7).all(1)&((ns@d)>0))[0]
        j=valid[0]; pt=d*dd[j]/(ns[j]@d)-tar;pts.append((W/2+(pt@rt)*W/c['ortho_width_m'],H/2-(pt@up)*W/c['ortho_width_m']))
    draw=ImageDraw.Draw(im)
    for seg in range(0,128,5):
        arc=pts[seg:min(seg+4,129)]
        if len(arc)>1:
            draw.line(arc,fill=(34,53,60),width=4);draw.line(arc,fill=(214,239,239),width=2)
    return im
def grid(name,title,sub,ids,cols,cellw,cellh,rings=False):
    rows=(len(ids)+cols-1)//cols; gap=12; gutter=28; titleh=108; footer=39
    w=2*gutter+cols*cellw+(cols-1)*gap; h=titleh+rows*(cellh+45+gap)+footer
    im=Image.new('RGB',(w,h),base);d=ImageDraw.Draw(im)
    txt(d,(gutter,17),'JUMP TO SPACE   /   EUROPA',latfont(15,True),accent)
    txt(d,(gutter,42),title,font(34,True))
    txt(d,(w-gutter,72),sub,font(16),muted,'rm')
    for j,k in enumerate(ids):
        x=gutter+(j%cols)*(cellw+gap);y=titleh+(j//cols)*(cellh+45+gap)
        tile=rawimg(k);tile=location_ring(k,tile) if rings else tile
        im.paste(tile.resize((cellw,cellh),Image.Resampling.LANCZOS),(x,y))
        txt(d,(x+2,y+cellh+20),cams[k]['title'],font(18,True),ink,'lm')
    d.line((gutter,h-40,w-gutter,h-40),fill=slate,width=1)
    txt(d,(gutter,h-20),'BLENDER CYCLES    /    SM_Europa.glb',latfont(13),muted,'lm')
    txt(d,(w-gutter,h-20),'SHA-256   '+sha[:20],latfont(13),muted,'rm')
    save(im,name,'; '.join(ids))
grid('Europa_Orbit_Overview','木卫二 · 轨道六视图','基准半径 260 m',['front','back','east','west','north','south'],3,410,410)
grid('Europa_Surface_Overview','木卫二 · 地表地貌','球面承载坪、双脊裂带与混沌冰块',['main_pad','backup_pad','junction','ridge_oblique','chaos_1_oblique','chaos_2_oblique','walk_lineae','walk_chaos'],2,636,398)
grid('Europa_Pads','主坪与备坪','虚线为实模坪界 · 主坪 42 m / 备坪 28 m',['main_pad','backup_pad'],2,700,438,True)
grid('Europa_Vents','冰喷泉槽底 · 四处附着点','虚线为安装留空范围 · 半径 3 m',['vent_1','vent_2','vent_3','vent_4'],2,640,400,True)
# A measured cross-section and the corresponding true oblique render use the same regular station.
s=next(s for s in report['sections'] if s['kind']=='regular')
pts=np.array([(a['offset_m'],a['relief_m']) for a in s['samples']])
w,h=1380,1048
im=Image.new('RGB',(w,h),base);d=ImageDraw.Draw(im)
txt(d,(42,20),'JUMP TO SPACE   /   EUROPA',latfont(15,True),accent)
txt(d,(40,44),'主裂带 · 双脊横剖面',font(35,True));txt(d,(w-40,74),s['id']+'   /   GLB 三角面交线',font(18),muted,'rm')
# Deliberately show the entire un-cropped scene in the top pane, alongside measured metrics.
pimg=rawimg('ridge_oblique');pimg.thumbnail((728,454),Image.Resampling.LANCZOS);im.paste(pimg,(40,110))
x0=807
for i,(label,val) in enumerate([('左脊顶 / 右脊顶',f"{s['left_crest']['relief_m']:+.2f} m   /   {s['right_crest']['relief_m']:+.2f} m"),('中央槽底',f"{s['floor_relief_vs_R_m']:+.2f} m"),('脊顶到脊顶',f"{s['crest_to_crest_arc_m']:.2f} m"),('外坡折点间距 / 0.10 m 阈值足迹',f"{s['measured_break_to_break_width_m']:.2f} m   /   {s['measured_outer_width_m']:.2f} m" if s['measured_outer_width_m'] is not None else '阈值足点未闭合')]):
    y=115+i*105;txt(d,(x0,y),label,font(19),muted);txt(d,(x0,y+26),val,latfont(34,True));d.line((x0,y+82,w-45,y+82),fill=slate)
gx,gy,gw,gh=103,635,1224,251
xmin,xmax=float(np.floor(pts[:,0].min()/5)*5),float(np.ceil(pts[:,0].max()/5)*5)
ymin,ymax=-2.55,2.9
def xy(x,y):return (gx+(x-xmin)/(xmax-xmin)*gw,gy+(ymax-y)/(ymax-ymin)*gh)
txt(d,(40,581),'相对基准球面高程（m）',font(20,True))
for y in [-2,-1,0,1,2]:
    at=xy(xmin,y);d.line((at,xy(xmax,y)),fill=(81,107,118) if y==0 else slate,width=2 if y==0 else 1);txt(d,(gx-12,at[1]),f'{y:+d}' if y else '0',latfont(16),muted,'rm')
for x in np.arange(np.ceil(xmin/5)*5,xmax+.1,5):
    at=xy(x,ymin);d.line((at,xy(x,ymax)),fill=slate,width=1);txt(d,(at[0],at[1]+12),f'{x:g}',latfont(15),muted,'ma')
coords=[xy(*v) for v in pts]
d.line(coords,fill=(174,218,230),width=4,joint='curve')
for k in ['left_crest','right_crest','floor']:
    rr=s[k];xx,yy=xy(rr['offset_m'],rr['relief_m']);d.ellipse((xx-5,yy-5,xx+5,yy+5),fill=accent)
for toe in s['threshold_toes']:
    if toe:
        xx,yy=xy(toe['offset_m'],toe['target_r_m']-260)
        d.rectangle((xx-4,yy-4,xx+4,yy+4),outline=accent,width=2)
txt(d,(w-52,933),'沿基准球面横向弧长（m）',font(19),muted,'rm')
factor=gh/(ymax-ymin)/(gw/(xmax-xmin))
txt(d,(42,971),f'纵向显示放大 {factor:.2f} 倍。圆点为实测脊顶和槽底，方框为高出各侧局部背景 0.10 m 的外坡足点。',font(17),ink)
txt(d,(42,1010),'SOURCE   SM_Europa.glb     /     SHA-256   '+sha,latfont(13),muted)
save(im,'Europa_Lineae_Section','ridge_oblique + '+s['id'])
