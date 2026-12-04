"""Decode the final GLB, raycast ground cameras, render PNGs, and embed the same bytes into a WebGL2 viewer."""
from pathlib import Path
from io import BytesIO
import argparse, base64, hashlib, json, math, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont, PngImagePlugin
from offscreen import Renderer

ROOT=Path(__file__).resolve().parent
GALLERY=Path('previews')
WORLD_UP=np.array([0.,1.,0.])

def unit(v):
    v=np.array(v,dtype='f8');return v/np.linalg.norm(v)
def direction(ll):
    lat,lon=np.radians(ll)
    return np.array([np.cos(lat)*np.cos(lon),np.sin(lat),-np.cos(lat)*np.sin(lon)])
def latlon(d):
    x,y,z=unit(d);return np.degrees([np.arcsin(np.clip(y,-1,1)),np.arctan2(-z,x)])
def basis(ll):
    t,p=np.radians(ll);e=np.array([-np.sin(p),0,-np.cos(p)])
    n=np.array([-np.sin(t)*np.cos(p),np.cos(t),np.sin(t)*np.sin(p)])
    return e,n
def compass(ll,bearing):
    e,n=basis(ll);a=np.radians(bearing);return e*np.sin(a)+n*np.cos(a)
def shift(ll,bearing,metres):
    d=direction(ll);s=compass(ll,bearing);a=metres/420
    return latlon(d*np.cos(a)+s*np.sin(a))
def look_at(eye,target,up):
    back=unit(np.array(eye)-target);right=unit(np.cross(up,back));top=np.cross(back,right)
    m=np.eye(4);m[:3,:3]=np.vstack([right,top,back]);m[:3,3]=-m[:3,:3]@eye;return m
def perspective(deg,aspect,near,far):
    f=1/math.tan(math.radians(deg)*.5)
    return np.array([[f/aspect,0,0,0],[0,f,0,0],[0,0,(far+near)/(near-far),2*far*near/(near-far)],[0,0,-1,0]])
def orthographic(halfw,halfh,near,far):
    return np.array([[1/halfw,0,0,0],[0,1/halfh,0,0],[0,0,2/(near-far),(far+near)/(near-far)],[0,0,0,1]])
def load_mesh(path):
    b=path.read_bytes();jl=struct.unpack_from('<I',b,12)[0];j=json.loads(b[20:20+jl]);blob=memoryview(b)[28+jl:]
    def acc(i):
        a=j['accessors'][i];v=j['bufferViews'][a['bufferView']]
        dtype={5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']]
        cols={'SCALAR':1,'VEC2':2,'VEC3':3}[a['type']]
        start=v.get('byteOffset',0)+a.get('byteOffset',0); element_size=np.dtype(dtype).itemsize
        return np.ndarray((a['count'],cols),dtype=dtype,buffer=blob, offset=start,strides=(v.get('byteStride',cols*element_size),element_size)).copy()
    prim=j['meshes'][0]['primitives'][0];assert len(j['meshes'])==len(j['meshes'][0]['primitives'])==1
    for node in j.get('nodes',[]):
        assert np.allclose(node.get('matrix',np.eye(4).ravel()),np.eye(4).ravel()) and np.allclose(node.get('translation',[0]*3),0) and np.allclose(node.get('scale',[1]*3),1) and np.allclose(node.get('rotation',[0,0,0,1]),[0,0,0,1])
    xyz,norm,uv=[acc(prim['attributes'][k]) for k in ['POSITION','NORMAL','TEXCOORD_0']]
    idx=acc(prim['indices']).reshape(-1,3)
    mat=j['materials'][prim['material']]['pbrMetallicRoughness'];tx=j['textures'][mat['baseColorTexture']['index']]
    bv=j['bufferViews'][j['images'][tx['source']]['bufferView']];img=Image.open(BytesIO(blob[bv.get('byteOffset',0):bv.get('byteOffset',0)+bv['byteLength']]))
    return xyz,norm,uv,idx,img,float(mat['roughnessFactor']),hashlib.sha256(b).hexdigest()

class Surface:
    def __init__(self,xyz,idx):
        pts=np.float64(xyz[idx]);self.a=pts[:,0];self.e1=pts[:,1]-pts[:,0];self.e2=pts[:,2]-pts[:,0]
        self.n=np.cross(self.e1,self.e2);self.c=np.einsum('ij,ij->i',self.n,self.a)
        self.d00=np.einsum('ij,ij->i',self.e1,self.e1);self.d01=np.einsum('ij,ij->i',self.e1,self.e2);self.d11=np.einsum('ij,ij->i',self.e2,self.e2)
        self.den=self.d00*self.d11-self.d01**2
    def hit(self,ll):
        d=direction(ll);den=self.n@d
        with np.errstate(divide='ignore',invalid='ignore'):
            radius=self.c/den
            ids=np.where((radius>375)&(radius<455))[0];q=(radius[ids,None]*d)-self.a[ids]
            dot1=np.einsum('ij,ij->i',q,self.e1[ids]);dot2=np.einsum('ij,ij->i',q,self.e2[ids])
            v=(self.d11[ids]*dot1-self.d01[ids]*dot2)/self.den[ids];w=(self.d00[ids]*dot2-self.d01[ids]*dot1)/self.den[ids]
            good=ids[(v>=-2e-6)&(w>=-2e-6)&(v+w<=1+2e-6)]
        if not len(good): raise RuntimeError(f'GLB radial ray missed: {ll}')
        tri=good[np.argmax(radius[good])];return d*radius[tri],int(tri)
def array(v):return np.asarray(v,dtype=float).tolist()
def cameras(design,surface):
    out=[]
    def add(k,section,label,eye,target,up,sun,anchor,radius,w=1400,h=875,fov=47.,mode='perspective',**extra):
        o=dict(id=k,group=section,label=label,width=w,height=h,eye=array(eye),target=array(target),up=array(unit(up)),light_dir=array(unit(sun)),shadow_center=array(anchor),shadow_half_width_m=radius,projection=mode,fov_y_deg=fov,clip_m=[.12,3200.],**extra);out.append(o)
    def orbit(k,ll,label,hero=False):
        d=direction(ll);u=WORLD_UP if abs(ll[0])<88 else direction([0.,0.])*(1 if ll[0]<0 else -1)
        eye=d*1250;right=unit(np.cross(u,d));top=np.cross(d,right)
        sun=unit(d*.69-right*.55+top*.50)
        add(k,'轨道',label,eye,np.zeros(3),top,sun,np.zeros(3),466,w=1440 if hero else 900,h=920 if hero else 900,mode='orthographic',ortho_half_height=455. if hero else 454.,look_from_lat_lon=array(ll))
    for key,ll,label in [('Front',[0,0],'入口正面 · +X'),('East',[0,90],'东经 90° · −Z'),('Back',[0,180],'背面 · −X'),('West',[0,-90],'西经 90° · +Z'),('North',[90,0],'北极 · +Y'),('South',[-90,0],'南极 · −Y')]:
        orbit('Orbit_'+key,ll,label)
    mounds=design['mounds'];pads=design['pads'];ent=design['entrance'];maze=design['maze']
    # The southern overview finds a nadir weighted toward the geographic South Pole,
    # so every vent and its downstream deposits are included with little foreshortening.
    center=unit(np.sum([direction(m['lat_lon_deg']) for m in mounds],axis=0))
    southll=latlon(unit(center*.70+direction([-90,0])*.30))
    # Frame vent origins and deposit endpoints together in a single southern oblique.
    endpoints=[]
    for m in mounds:
        for fraction in (0,.5,1):
            endpoints.append(surface.hit(shift(m['lat_lon_deg'],m['wind_bearing_deg'],m['wind_length_m']*fraction))[0])
    endpoints=np.asarray(endpoints); cap_target=endpoints.mean(axis=0); cap_up=unit(cap_target)
    cap_ll=latlon(cap_up); cap_eye=cap_target+cap_up*377-compass(cap_ll,15)*173
    cap_V=look_at(cap_eye,cap_target,cap_up); cp=endpoints@cap_V[:3,:3].T+cap_V[:3,3]
    cap_fov=2*np.degrees(np.arctan(1.22*max(np.max(abs(cp[:,0]/cp[:,2]))/1.5652,np.max(abs(cp[:,1]/cp[:,2])))))
    cap_sun=unit(cap_up*.77+compass(cap_ll,284)*.68)
    add('South_Cap','地貌','南冠斜视 · 五条羽流',cap_eye,cap_target,cap_up,cap_sun,cap_target,400.,w=1440,h=920,fov=cap_fov)
    def close(k,section,label,ll,bearing,dist,height,fov=48.,sundir=None,offset_m=0,w=1400,h=875):
        hit,tri=surface.hit(ll);up=unit(hit);t=compass(ll,bearing);eye=hit-t*dist+up*height
        if sundir is None: sundir=(bearing+104)%360
        sun=unit(compass(ll,sundir)*.90+up*.39)
        add(k,section,label,eye,hit+up*offset_m,up,sun,hit,max(38,dist*1.15),w=w,h=h,fov=fov,anchor_lat_lon=array(ll),anchor_triangle=tri)
    c=maze['clusters'][0]
    close('Maze_Oblique','地貌','哈密瓜皮 · 低脊与鞍口',c['lat_lon_deg'],42,89,76,54)
    for i,m in enumerate(mounds,1):
        close(f'Mound_{i:02d}','五丘',f'氮气小丘 {i:02d}',m['lat_lon_deg'],m['wind_bearing_deg']+[65,70,57,84,74][i-1],27,12,43,offset_m=-1.0)
    close('Thermal_Basin','井口与共形台','海卫站 · 热融入口',ent['lat_lon_deg'],60,77,60,48,offset_m=-.2)
    for i,p in enumerate(pads):
        names=['主停机坪','备用坪 Ⅰ','备用坪 Ⅱ'];r=p['radius_m'];close(['Pad_Main','Pad_Backup_1','Pad_Backup_2'][i],'井口与共形台',names[i],p['lat_lon_deg'],[230,62,245][i],r*2.0,r*1.65,48)
    def walk(k,label,ll,bearing,pitch=5.,group='步行',holdout=False,extra=None,light_bearing=None):
        foot,tri=surface.hit(ll);up=unit(foot);eye=foot+up*1.7;t=compass(ll,bearing)
        look=unit(t*np.cos(np.radians(pitch))-up*np.sin(np.radians(pitch)))
        sl=compass(ll,bearing+107 if light_bearing is None else light_bearing)
        sun=unit(.91*sl+.36*up)
        add(k,group,label,eye,eye+14*look,up,sun,foot+t*16,94,w=1440,h=900,fov=53.,eye_height_m=float(np.linalg.norm(eye-foot)),foot_glb_yup_m=array(foot),foot_triangle=tri,foot_lat_lon_deg=array(ll),bearing_deg=float(bearing%360),pitch_below_tangent_deg=float(pitch),holdout=holdout,**(extra or {}))
    m=mounds[1];ll=m['lat_lon_deg'];wind=m['wind_bearing_deg']
    walk('Walk_Mound_Top','小丘顶 · 下风向',shift(ll,131,.91),wind,7,holdout=True)
    walk('Walk_Mound_Approach','小丘缓坡 · 迎坡',shift(ll,wind+163,m['outer_radius_m']*.95),wind-17,3)
    def bearing_of(ll,other):
        e,n=basis(ll);d=direction(other);return np.degrees(np.arctan2(np.dot(d,e),np.dot(d,n)))
    fs=maze['floor_centers'];ss=maze['saddle_points']
    fl=fs[0]['lat_lon_deg']
    saddle=min(ss,key=lambda a:np.linalg.norm(direction(a['lat_lon_deg'])-direction(fl)))['lat_lon_deg']
    # Inspect site and non-authoring offsets independently of texture values.
    near_saddles=[s for s in ss if np.arccos(np.clip(direction(s['lat_lon_deg'])@direction(fl),-1.,1.))*420.<25]
    forward_saddle=min(near_saddles,key=lambda s:abs((bearing_of(fl,s['lat_lon_deg'])-284.+180.)%360.-180.))
    floor_eye=shift(fl,114,1.85)
    walk('Walk_Maze_Floor','迷宫窝底 · 朝向鞍口',floor_eye,bearing_of(floor_eye,forward_saddle['lat_lon_deg'])-8.,-2.3,holdout=True,extra={'look_saddle_id':forward_saddle['id']})
    next_floor=sorted(fs,key=lambda a:np.linalg.norm(direction(a['lat_lon_deg'])-direction(saddle)))[1]['lat_lon_deg']
    walk('Walk_Maze_Saddle','迷宫鞍口 · 俯视分叉',shift(saddle,132,1.4),bearing_of(saddle,next_floor)+12,6.3,holdout=True)
    sections=maze.get('sections',[])
    if sections:
        sec=sections[min(1,len(sections)-1)];sl=fs[2]['lat_lon_deg']
        walk('Walk_Maze_Wall','窝壁近景 · 横剖视线',shift(sl,83,2.73),114.,-1.8,holdout=True)
    route=next(r for r in design['routes'] if r['id']=='entrance_to_main')['waypoints']
    def along(frac):
        dirs=np.array([direction(p) for p in route]);ds=np.arccos(np.clip(np.sum(dirs[1:]*dirs[:-1],axis=1),-1,1));aft=np.cumsum(ds)
        pos=aft[-1]*frac;i=min(len(ds)-1,int(np.searchsorted(aft,pos)));af=(pos-(0 if i==0 else aft[i-1]))/max(ds[i],1e-12)
        return latlon(unit((1-af)*dirs[i]+af*dirs[i+1]))
    for k,title,f,pitch,angle in [('Walk_Entrance','入口平底 · 向主坪',.075,4,-5),('Walk_Entrance_Main','过渡环带 · 向主坪',.27,4.3,4),('Walk_Main_Route','主坪前沿 · 出入口',.76,5.3,-6)]:
        l=along(f);dest=along(min(.98,f+.18));walk(k,title,l,bearing_of(l,dest)+angle,pitch,holdout=True,extra={'route_id':'entrance_to_main','route_fraction':f})
    rim_ll=along(.33)
    walk('Walk_Entrance_Rim','过渡外肩 · 回望井底',rim_ll,bearing_of(rim_ll,route[0])+13,10.5,holdout=True,extra={'route_id':'entrance_to_main','route_fraction':.33,'look_back':True})
    return out

def matrices(c):
    w,h=c['width'],c['height'];near,far=c['clip_m'];e,t,u=[np.array(c[k]) for k in ('eye','target','up')]
    if c['projection']=='orthographic':
        scope=c['ortho_half_height'];p=orthographic(scope*w/h,scope,near,far)
    else:p=perspective(c['fov_y_deg'],w/h,near,far)
    v=look_at(e,t,u);s=unit(c['light_dir']);q=np.array(c['shadow_center']);span=c['shadow_half_width_m']
    lv=look_at(q+s*900,q,WORLD_UP if abs(s[1])<.95 else np.array([1.,0.,0.]))
    lvp=orthographic(span,span,1,1800)@lv
    return p@v,lvp

def font(px,bold=False,cjk=False):
    paths=[Path('/usr/share/fonts/opentype/noto/NotoSansCJK-'+('Bold' if bold else 'Regular')+'.ttc')] if cjk else [Path('/usr/share/fonts/truetype/open-sans/OpenSans-'+('Bold' if bold else 'Regular')+'.ttf')]
    try:return ImageFont.truetype(str(paths[0]),px, index=2 if cjk else 0)
    except OSError:return ImageFont.truetype('DejaVuSans.ttf',px)

def inspection_overlays(xyz,asset,sha):
    results=json.loads((asset/'Engineering.json').read_text())
    assert results['glb_sha256']==sha,'Rerun audit on final GLB before rendering contact sheet'
    # QA welded IDs use exact positions sorted lexicographically in Blender Z-up.
    bl=np.unique(xyz[:,[0,2,1]]*[1,-1,1],axis=0)
    gl=bl[:,[0,2,1]]*[1,1,-1]
    overlays={}
    feature_pairs=[('Thermal_Basin',results['entrance'],['outer_mesh_ring','floor_mesh_ring'])]
    feature_pairs += [(k,p,['mesh_ring_near_boundary']) for k,p in zip(['Pad_Main','Pad_Backup_1','Pad_Backup_2'],results['pads'])]
    for key,feature,names in feature_pairs:
        ctr=np.array(feature['center']['hit_gltf_m']);east,north=basis(latlon(ctr));rings=[]
        for name in names:
            points=gl[feature[name]['vertex_ids']]
            order=np.argsort(np.arctan2(points@north,points@east));rings.append(points[order])
        overlays[key]=(ctr,rings)
    return overlays

def board(outpath,rows,cols,keys,catalog,title,subtitle,hashval,thumb=(415,266),overlays=None):
    tw,th=thumb;gap=12;m=30;top=101;labelh=41;foot=43;w=m*2+cols*tw+(cols-1)*gap;h=top+(th+labelh)*rows+(rows-1)*gap+foot
    im=Image.new('RGB',(w,h),'#182128');d=ImageDraw.Draw(im)
    d.text((m,10),'JUMP TO SPACE     /     CH. 04   ECHO',font=font(14,True),fill='#caaaae')
    d.text((m,30),title,font=font(32,True,True),fill='#f2f0ed')
    d.text((m,77),subtitle,font=font(14,False,True),fill='#b3c1c3')
    for i,key in enumerate(keys):
        c=catalog[key];x=m+(i%cols)*(tw+gap);y=top+(i//cols)*(th+labelh+gap)
        a=Image.open(outpath.parent/'views'/(key+'.png')).convert('RGB')
        a.thumbnail((tw,th), Image.Resampling.LANCZOS)
        d.rectangle((x,y,x+tw-1,y+th+labelh-1),fill='#0c1115')
        offset_x=x+(tw-a.width)//2;offset_y=y+(th-a.height)//2
        im.paste(a,(offset_x,offset_y))
        if overlays and key in overlays:
            ctr,rings=overlays[key];vp=matrices(c)[0]
            def pixel(p):
                nd=vp@np.r_[p,1.];nd=nd[:2]/nd[3]
                return (offset_x+(nd[0]*.5+.5)*a.width,offset_y+(.5-nd[1]*.5)*a.height)
            for j,ring in enumerate(rings):
                points=[pixel(v) for v in ring];points.append(points[0])
                # Small high contrast dashes remain distinct from the unmarked material.
                for k in range(0,len(points)-1,2):
                    d.line(points[k:k+2],fill='#485252',width=3)
                    d.line(points[k:k+2],fill='#ffedc9' if j==0 else '#badee5',width=1)
            cx,cy=pixel(ctr);d.ellipse((cx-3.0,cy-3.0,cx+3.0,cy+3.0),fill='#ffe9bd',outline='#49504c',width=1)

        d.text((x+10,y+th+6),c['label'],font=font(17,False,True),fill='#e6e9e6')
        tag=f'{i+1:02d}'
        d.text((x+tw-30,y+th+9),tag,font=font(13,True),fill='#c4a5a9')
    d.text((m,h-31),'SM_TRITON.GLB    /    SHA-256    '+hashval,font=font(11),fill='#b1bfc0')
    info=PngImagePlugin.PngInfo();info.add_text('glb_sha256',hashval);im.save(outpath,pnginfo=info)
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--assets',type=Path,default=ROOT.parent/'assets');parser.add_argument('--design',type=Path,default=ROOT/'design.json');parser.add_argument('--only',nargs='*');parser.add_argument('--viewer-only',action='store_true');args=parser.parse_args()
    asset=args.assets;g=asset/'SM_Triton.glb';out=asset/GALLERY;views=out/'views';views.mkdir(exist_ok=True,parents=True)
    xyz,nrm,uv,idx,im,rough,sha=load_mesh(g)
    data=json.loads(args.design.read_text());cams=cameras(data,Surface(xyz,idx));catalog={c['id']:c for c in cams}
    if not args.viewer_only:
        renderer=Renderer(xyz,nrm,uv,idx,im,rough,1800,1200)
        print('Device',renderer.device,'SHA',sha,flush=True)
        meta={'source':'SM_Triton.glb','glb_sha256':sha,'coordinates':'GLB right-handed Y-up metres; +X is longitude 0, -Z longitude +90. All vectors stored in these coordinates.','renderer':renderer.device,'method':'OpenGL ES 3 rasterization of final indexed GLB triangles, stored UV and NORMAL, single embedded PNG; 2048px PCF shadow map; non-metal diffuse with rough highlight; native color output sRGB.','sky_rgb':[12,17,21],'render_samples':'1.25x linear supersampling and Lanczos final reduction','ground_height':'Radial distance from decoded triangle intersection to camera optical origin; holdout offsets independent of texture and neither exposed to its painter nor used as UV priorities.','cameras':cams}
        ground_tests=[]
        for c in cams:
            if 'foot_triangle' in c:
                q=np.asarray(c['foot_glb_yup_m']);tri=np.float64(xyz[idx[c['foot_triangle']]])
                b01=np.linalg.lstsq((tri[1:]-tri[0]).T,q-tri[0],rcond=None)[0];bary=np.r_[1.-b01.sum(),b01]
                error=float(np.linalg.norm(bary@tri-q));delta=np.array(c['eye'])-q
                height=float(delta@unit(q));lateral=float(np.linalg.norm(delta-unit(q)*height))
                assert error<1.e-5 and min(bary)>-3.e-6 and abs(height-1.70)<1.e-7 and lateral<1.e-7
                ground_tests.append({'camera':c['id'],'triangle':c['foot_triangle'],'foot_barycentric':array(bary),'ray_hit_reconstruction_error_m':error,'radial_eye_height_m':height,'tangent_component_of_eye_offset_m':lateral,'holdout':c['holdout']})
            vp,lp=matrices(c);c['VP_row_major']=vp.tolist();c['light_VP_row_major']=lp.tolist();c['source_glb_sha256']=sha
            if args.only and c['id'] not in args.only:continue
            w,h=c['width'],c['height'];a=renderer.draw(round(w*1.25),round(h*1.25),vp,lp,c['eye'],c['light_dir'])
            dst=Image.fromarray(a).resize((w,h), Image.Resampling.LANCZOS);pi=PngImagePlugin.PngInfo();pi.add_text('source_glb_sha256',sha);pi.add_text('camera_id',c['id']);dst.save(views/(c['id']+'.png'),pnginfo=pi)
            print(c['id'],flush=True)
        assert len(ground_tests)==9
        meta['ground_camera_checks']=ground_tests
        (out/'Cameras.json').write_text(json.dumps(meta,ensure_ascii=False,indent=2))
        if not args.only:
            board(out/'Orbit_Overview.png',2,3,[c['id'] for c in cams if c['group']=='轨道'][:6],catalog,'海卫一  /  六面轨道总览','入口经度 0°  ·  方位按 GLB 坐标标注  ·  同一正交比例',sha,(350,350))
            board(out/'Five_Mounds_Three_Pads.png',3,3,[*(f'Mound_{i:02d}' for i in range(1,6)),'Thermal_Basin','Pad_Main','Pad_Backup_1','Pad_Backup_2'],catalog,'五座氮气小丘与三座停机坪','丘体与风痕侧视  ·  井口及三坪虚线为复测环线，圆点为挂载中心  ·  原始视图无标注',sha,overlays=inspection_overlays(xyz,asset,sha))
            board(out/'Maze_Eye_Level.png',2,2,['Walk_Maze_Floor','Walk_Maze_Saddle','Walk_Maze_Wall','Maze_Oblique'],catalog,'哈密瓜皮迷宫  /  地面读数','前三幅均为 1.70 m 径向眼高  ·  第四幅为同一核心区斜视',sha,(570,358))
            board(out/'Entrance_Main_Eye_Level.png',2,2,['Walk_Entrance','Walk_Entrance_Rim','Walk_Entrance_Main','Walk_Main_Route'],catalog,'热融入口至主坪  /  步行路线','井底、外肩回望、过渡带与主坪前沿  ·  四幅均为 1.70 m 径向眼高',sha,(570,358))
            board(out/'Mound_Eye_Level.png',1,2,['Walk_Mound_Top','Walk_Mound_Approach'],catalog,'氮气小丘  /  地面读数','丘顶与接近坡面  ·  1.70 m 径向眼高',sha,(570,358))
    template=(ROOT/'viewer_template.html').read_text()
    for token,s in [('__GLB_BASE64__',base64.b64encode(g.read_bytes()).decode()),('__SHA__',sha),('__CAMERAS__',json.dumps(cams,ensure_ascii=False)),('__VERT__',(ROOT/'terrain.vert').read_text()),('__FRAG__',(ROOT/'terrain.frag').read_text())]:
        template=template.replace(token,s)
    (asset/'Triton_Viewer.html').write_text(template)
if __name__=='__main__':main()
