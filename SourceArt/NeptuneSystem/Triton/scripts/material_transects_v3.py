"""Physical witness transects through the actual material boundaries, independent of frozen camera occlusion."""
import argparse,csv,json,sys
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFont,PngImagePlugin
from material_zones_v3 import fetch_image,direction,geodist,unit,latlon,color_spaces,REF

def segment(a,b):
    distance=geodist(a,b);tangent=unit(b-a*np.dot(b,a))
    arc=np.linspace(0,distance,max(2,int(np.ceil(distance/.20))+1))
    s=arc/REF
    return arc,np.cos(s[:,None])*a+np.sin(s[:,None])*tangent

def path(dirs):
    s=[];ds=[];tot=0
    for a,b in zip(dirs,dirs[1:]):
        arc,pts=segment(a,b);drop=1 if s else 0
        s.extend((tot+arc[drop:]).tolist());ds.extend(pts[drop:]);tot+=arc[-1]
    return np.array(s),np.asarray(ds)
def draw(base,rev,dest):
    sys.path.insert(0,str(base/'scripts'));from audit import Mesh,sample_glb_surface,azimuth,at
    m,n=[Mesh(r/'SM_Triton.glb') for r in (base,rev)];p2,_=fetch_image(m);p3,_=fetch_image(n)
    d=json.loads((base/'scripts/design.json').read_text());f=json.loads((base/'Engineering.json').read_text())
    ent=d['entrance']['lat_lon_deg'];q=direction(ent);routes={}
    way=next(w['waypoints'] for w in d['routes'] if w['id']=='entrance_to_main')
    U=direction(way);s,dirs=path(U);pad=direction(d['pads'][0]['lat_lon_deg'])
    main_edge=s[np.argmin(abs(geodist(dirs,pad)-35.))]
    routes['entry_main']=('井口中心 → 入口过渡坡 → 主坪中心',s,dirs,[(0,'井底'),(18,'内坡脚'),(37.5,'外肩'),(float(main_edge),'主坪前缘'),(s[-1],'坪心')])
    ds=at(q,azimuth(ent,299.),np.arange(0,50.01,.20));s=np.arange(0,50.01,.20)
    routes['west_shoulder']=('井口中心 → 西肩（方位 299°）',s,ds,[(0,'井底'),(18,'内坡脚'),(37.5,'外肩'),(50,'西肩外缘')])
    for cluster,title in [('east_labyrinth','东迷宫'),('west_labyrinth','西迷宫')]:
        section=next(x for x in f['maze_sections'] if x['id'].startswith(cluster))
        floor=direction([section['floor']['lat_deg'],section['floor']['lon_deg']])
        ridge=direction([section['left_ridge']['lat_deg'],section['left_ridge']['lon_deg']])
        saddles=direction([x['lat_lon_deg'] for x in d['maze']['saddle_points'] if x['cluster']==cluster])
        en=saddles[np.argmin(geodist(saddles,floor))]
        s,ds=path([ridge,floor,en]);first=float(geodist(ridge,floor))
        routes[cluster]=(title+'实测脊顶 → 窝底 → 邻近鞍口',s,ds,[(0,'脊顶'),(first,'窝底'),(s[-1],'鞍口')])
    W,H=1350,1010;im=Image.new('RGB',(W,H),'#f4f3eb');g=ImageDraw.Draw(im)
    def ft(n):
        return ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc',n)
    ink='#243039';sage='#5f7d77'
    g.text((36,14),'海卫一  /  地貌界面实测色带',font=ft(38),fill=ink)
    g.text((37,74),'每段沿真实曲面按 ≤0.20 m 间距取色，同位置比较 V2 和 V3 的无光照底色。刻度为沿线累计距离。',font=ft(18),fill='#546569')
    rows=[]
    for i,(key,(lab,s,dirs,marks)) in enumerate(routes.items()):
        top=121+215*i;left=104;right=1294;ww=right-left
        g.text((36,top),lab,font=ft(24),fill=ink)
        colors=[];rads=[]
        for ver,p,mesh in [('V2',p2,m),('V3',p3,n)]:
            rr,v=sample_glb_surface(mesh,dirs,p);colors.append(v);rads.append(rr)
        lls=latlon(dirs)
        for n0,code in enumerate(('V2','V3')):
            y=top+46+n0*37
            uni=np.linspace(0,s[-1],ww)
            cc=np.asarray([np.interp(uni,s,col) for col in colors[n0].T]).T.round().astype('u1')
            strip=Image.fromarray(np.broadcast_to(cc[None,:,:],(28,ww,3)).copy())
            im.paste(strip,(left,y));g.text((43,y-2),code,font=ft(17),fill=ink)
            lumin,labv=color_spaces(colors[n0])
            for j in range(len(s)):
                rows.append([m.sha,n.sha,key,code,round(s[j],4),round(float(lls[j,0]),7),round(float(lls[j,1]),7),round(float(rads[n0][j]),5),*(round(float(rgb),3) for rgb in colors[n0][j]),round(float(lumin[j]),7),round(float(labv[j,0]),4)])
        for pos,txt in marks:
            x=left+ww*pos/s[-1];g.line((x,top+113,x,top+123),fill=sage,width=2)
            label=txt+' '+f'{pos:.1f}m'
            g.text((max(12,min(W-g.textlength(label,font=ft(16))-14,x-g.textlength(label,font=ft(16))/2)),top+125),label,font=ft(16),fill=ink)
        g.line((36,top+180,W-36,top+180),fill='#c5cec6')
    g.text((37,980),n.sha,fill='#5c696b',font=ImageFont.truetype('DejaVuSans.ttf',12))
    md=PngImagePlugin.PngInfo();md.add_text('v2_glb_sha256',m.sha);md.add_text('v3_glb_sha256',n.sha);im.save(dest/'Material_Transects_V2_V3.png',pnginfo=md)
    with (dest/'Material_Transects_V2_V3.csv').open('w',newline='') as ff:
        w=csv.writer(ff);w.writerow('v2_glb_sha256 v3_glb_sha256 transect version distance_m lat_deg lon_deg radius_m R G B linear_Y Lstar'.split());w.writerows(rows)
if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('v2',type=Path);ap.add_argument('v3',type=Path);ap.add_argument('qa',type=Path);a=ap.parse_args();draw(a.v2,a.v3,a.qa)
