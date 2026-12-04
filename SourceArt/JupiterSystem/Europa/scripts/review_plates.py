"""Paired reference/target Cycles images with explicit view, source hashes & unchanged crop."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,PngImagePlugin
import hashlib,json,sys
import numpy as np
root=Path(__file__).resolve().parent
base,out=map(lambda p:Path(p).resolve(),sys.argv[1:3])
dest=out/'renders'; dest.mkdir(exist_ok=True)
rig1=json.loads((base/'Europa_camera_rig.json').read_text());rig2=json.loads((out/'Europa_camera_rig.json').read_text())
sha1,sha2=rig1['sha256'],rig2['sha256']
versions={'V1':base,'V2':out}
c1={c['id']:c for c in rig1['cameras']};cs={c['id']:c for c in rig2['cameras']}
assert all(cs[k]==c for k,c in c1.items()) and rig1['render']==rig2['render']
meta1=json.loads((base/'review_data/render_provenance.json').read_text())['views']
def raw(v,id):
    file=versions[v]/'renders'/(id+'.png')
    if v=='V1':
        assert hashlib.sha256(file.read_bytes()).hexdigest()==meta1[id]['annotated_sha256']
    im=Image.open(file)
    assert im.info['SHA256']==(sha1 if v=='V1' else sha2)
    return im.convert('RGB').crop((0,0,im.width,im.height-60))
def font(size,b=False):return ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSansCJK-'+('Bold' if b else 'Regular')+'.ttc',size,index=2)
def latin(size,b=False):return ImageFont.truetype('/usr/share/fonts/truetype/open-sans/OpenSans-'+('Bold' if b else 'Regular')+'.ttf',size)
bg=(16,26,34); fg=(231,239,241);light=(159,184,195);line=(53,74,84);warm=(222,163,130)
def title(im,title,sub):
    d=ImageDraw.Draw(im); d.text((28,14),'JUMP TO SPACE     /     EUROPA',font=latin(16,1),fill=warm)
    d.text((26,42),title,font=font(31,1),fill=fg)
    d.text((im.width-27,64),sub,font=font(16),fill=light,anchor='rm')
def store(im,n,tag):
    m=PngImagePlugin.PngInfo();m.add_itxt('SHA256',sha2);m.add_itxt('SourceAsset','SM_Europa.glb');m.add_itxt('Camera',tag)
    if 'V1' in n:m.add_itxt('BaselineSHA256',sha1)
    im.save(dest/(n+'.png'),pnginfo=m)
def footer(im,pair):
    d=ImageDraw.Draw(im);d.line((27,im.height-36,im.width-27,im.height-36),fill=line)
    a=('V1   '+sha1[:16]+'     /     ' if pair else '')+'V2   '+sha2[:16]
    d.text((28,im.height-20),a,font=latin(14),fill=light,anchor='lm');d.text((im.width-28,im.height-20),'BLENDER CYCLES   /   SHA-256',font=latin(13),fill=light,anchor='rm')
def comparison(name,heading,ids,tw,th,pairs=1):
    space=20;border=26;cols=2*pairs;rows=(len(ids)+pairs-1)//pairs
    im=Image.new('RGB',(2*border+cols*tw+(cols-1)*space,105+rows*(th+47)+45),bg)
    title(im,heading,'同机位 · 同光照 · 同一完整画幅')
    d=ImageDraw.Draw(im)
    for i,k in enumerate(ids):
        y=105+(i//pairs)*(th+47);left=border+(i%pairs)*2*(tw+space)
        for j,(v,col) in enumerate([('V1',light),('V2',warm)]):
            x=left+j*(tw+space);image=raw(v,k)
            image=image.resize((tw,th),Image.Resampling.LANCZOS) if image.size!=(tw,th) else image
            im.paste(image,(x,y)); d.text((x+1,y+th+2),v,font=latin(20,True),fill=col);d.text((x+45,y+th+1),cs[k]['title'],font=font(18),fill=fg)
    footer(im,True);store(im,name,','.join(ids))
comparison('Europa_Orbit_V1_V2','轨道六方位 · V1 与 V2',['front','back','east','west','north','south'],400,400,2)
comparison('Europa_Walk_V1_V2','原四个步行机位 · V1 与 V2',['walk_lineae','walk_trough','walk_chaos','walk_pad'],688,430)
comparison('Europa_Lineae_1p70m_V1_V2','主裂带脊侧 · 原始分辨率对照',['walk_lineae'],1280,800)
comparison('Europa_Chaos_1p70m_V1_V2','混沌区步行 · 原始分辨率对照',['walk_chaos'],1280,800)
comparison('Europa_Chaos_V1_V2','两处混沌区 · 冰板与冻缝',['chaos_1_top','chaos_1_oblique','chaos_2_top','chaos_2_oblique'],688,430)
comparison('Europa_Lineae_V1_V2','交汇、双脊与承载坪',['junction','ridge_oblique','main_pad','backup_pad'],688,430)
extra=[c for c in rig2['cameras'] if c['id'] not in c1]
w=1444;tw=684;th=427;rowh=480
im=Image.new('RGB',(w,105+rowh*((len(extra)+1)//2)+45),bg);title(im,'原机位以外的连续地段','最终 V2 GLB · 径向眼高 1.70 m')
d=ImageDraw.Draw(im)
for i,c in enumerate(extra):
    x=26+(i%2)*(tw+24);y=104+(i//2)*rowh;im.paste(raw('V2',c['id']).resize((tw,th),Image.Resampling.LANCZOS),(x,y))
    d.text((x,y+th+5),c['title'].split(' · 1.70')[0],font=font(17,True),fill=fg)
    d.text((x+tw,y+th+18),f"距最近原步行机位 {c['details']['nearest_V1_walk_station_m']:.1f} m",font=font(15),fill=light,anchor='rm')
footer(im,False);store(im,'Europa_New_Walk_Stations',','.join(c['id'] for c in extra))
# Three real mesh sections, same horizontal and vertical plot scales throughout.
r=json.loads((out/'Europa_validation_report.json').read_text())
sec={s['id']:s for s in r['sections']}
entries=[('L1_regular_1','ridge_oblique','常规段'),('L2_junction_3','junction','交汇斜切'),('L1_vent_4','vent_1','喷口扩宽')]
canvas=Image.new('RGB',(1540,1165),bg);d=ImageDraw.Draw(canvas)
title(canvas,'双脊实测剖面 · 三种断面','高程相对 R = 260 m · 三张剖面的坐标尺度相同')
for row,(sid,cid,nm) in enumerate(entries):
    s=sec[sid];y=106+row*329; pic=raw('V2',cid).resize((464,290),Image.Resampling.LANCZOS);canvas.paste(pic,(28,y))
    d.text((514,y+1),nm,font=font(22,True),fill=fg);d.text((656,y+8),sid,font=latin(18),fill=light)
    u,v=529,y+71;gw,gh=944,144
    def xy(a,b):return (u+(a+39)/78*gw,v+(2.8-b)/5.2*gh)
    for j in [-2,0,2]:
        pp=xy(-39,j);d.line([pp,xy(39,j)],fill=(86,105,116) if j==0 else line);d.text((pp[0]-5,pp[1]),str(j),font=latin(14),fill=light,anchor='rm')
    for j in range(-30,31,10):
        pp=xy(j,-2.4);d.line([pp,xy(j,2.8)],fill=line);d.text((pp[0],pp[1]+1),str(j),font=latin(13),fill=light,anchor='ma')
    pts=[xy(q['offset_m'],q['relief_m']) for q in s['samples']]
    d.line(pts,fill=(175,220,229),width=3)
    for q in [s['left_crest'],s['right_crest'],s['floor']]:
        a,b=xy(q['offset_m'],q['relief_m']);d.ellipse((a-4,b-4,a+4,b+4),fill=warm)
    d.text((516,y+251),f"脊顶  {s['left_crest']['relief_m']:+.2f} / {s['right_crest']['relief_m']:+.2f} m      槽底  {s['floor_relief_vs_R_m']:+.2f} m",font=font(18),fill=fg)
    d.text((516,y+283),f"核心宽  {s['crest_to_crest_arc_m']:.3f} m      外坡折点间距  {s['measured_break_to_break_width_m']:.3f} m",font=font(18),fill=fg)
    d.line((27,y+313,1513,y+313),fill=line)
d.text((28,1100),'横轴为基准球面弧长，纵轴为高程，单位均为米。脊顶、槽底以圆点标示。所有测点与面号见随包 CSV。',font=font(18),fill=light)
footer(canvas,False);store(canvas,'Europa_Three_Measured_Sections',','.join(s[0] for s in entries))
