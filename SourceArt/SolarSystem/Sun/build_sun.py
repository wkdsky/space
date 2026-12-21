"""Solar source asset. Run python build_sun.py (numpy, scipy, Pillow, Blender 5.2).
Set BLENDER to override the executable. All distances are metres.
--maps only generates the unlit textures. --reuse reuses existing maps.
"""
import sys, os, math, json, shutil, subprocess, tempfile
from pathlib import Path
from math import pi, sin, cos, radians, degrees, atan2, asin
import numpy as np
ROOT = Path(__file__).resolve().parent
OUT = ROOT/'Previews'
OUT.mkdir(exist_ok=True)
BL = 'bpy' in sys.modules
BG = (3,5,9)
# longitude, latitude, radius of penumbra (degrees), then rise and lateral throw (m)
PAIRS = [
    ((-14,14,5.7),(12,22,4.3),28,11),
    ((45,-27,3.2),(58,-10,2.8),25,-8),
    ((107,11,2.6),(125,18,3.6),16,-6),
    ((162,-12,3.7),(-173,-22,3.0),26,9),
    ((-126,27,3.2),(-108,10,3.9),28,-8),
    ((-76,-23,2.7),(-58,-16,2.1),15,-4)]
TEX = ['Photosphere_BaseColor','Photosphere_EmissiveMask','Prominence_BaseColor',
       'Prominence_Mask','Corona_BaseColor','Corona_Alpha']
def texture(i):
    return ROOT/('T_Sun_'+TEX[i]+'.png')
def unit(lon,lat):
    a,b = radians(lon),radians(lat)
    return np.array([cos(a)*cos(b),sin(a)*cos(b),sin(b)])
def norm(a):
    return a/np.linalg.norm(a)
def sat(a):
    return np.clip(a,0,1)
def smooth(a,b,x):
    y=sat((x-a)/(b-a))
    return y*y*(3-2*y)
def ramp(t,keys,colors):
    return np.stack([np.interp(t,keys,channel) for channel in zip(*[bytes.fromhex(c) for c in colors])],-1).astype('f')
def png(a,path):
    from PIL import Image,PngImagePlugin
    meta=PngImagePlugin.PngInfo()
    if a.ndim==3: meta.add(b'sRGB',b'\x00')
    Image.fromarray(np.clip(a+.5,0,255).astype('uint8')).save(path,pnginfo=meta,compress_level=5)
def field(points,seed,freq,waves=7):
    # Isotropic band-limited waves in Cartesian space, continuous at the poles.
    rng=np.random.default_rng(seed)
    x,y,z=points
    v=0
    for _ in range(waves):
        a,b,c=norm(rng.normal(size=3))*rng.uniform(.68,1.35)*freq
        v=v+np.sin(x*float(a)+y*float(b)+z*float(c)+float(rng.uniform(0,6.28)))
    return v*math.sqrt(2/waves)
def bake():
    from scipy.spatial import cKDTree
    w,h=4096,2048
    a=np.linspace(-pi,pi,w,dtype='f')[None,:]
    b=np.linspace(pi/2,-pi/2,h,dtype='f')[:,None]
    x,y,z=np.cos(b)*np.cos(a),np.cos(b)*np.sin(a),np.broadcast_to(np.sin(b),(h,w))
    p=(x,y,z)
    rng=np.random.default_rng(42)
    # Warp the surface into long curls before forming granules and convection lanes.
    def warp(p,seed,freq,size):
        return tuple(v+size*field(p,seed+i,freq) for i,v in enumerate(p))
    q=warp(p,8,4,.13)
    q=warp(q,18,9,.045)
    q=warp(q,32,23,.012)
    large=field(q,55,9)
    flow=field(q,56,20)
    fine=field(q,11,46)
    tiny=field(q,22,112)
    # Seed on a sphere, so cells have the same physical scale at every latitude.
    def cells(n,coords):
        seeds=rng.normal(size=(n,3))
        tree=cKDTree(seeds/np.linalg.norm(seeds,axis=1)[:,None])
        gap=np.empty((h,w),dtype='f')
        for i in range(0,h,128):
            s=np.stack([c[i:i+128] for c in coords],-1)
            d,_=tree.query(s/np.linalg.norm(s,axis=-1,keepdims=True),k=2,workers=6)
            gap[i:i+128]=(d[...,1]-d[...,0])*math.sqrt(n)
        return gap
    g=cells(2100,tuple(.52*d+.48*k for d,k in zip(p,q)))
    m=cells(13900,warp(p,41,25,.016))
    heat=.481+.169*np.tanh(large)+.112*flow+.048*fine+.015*tiny
    heat=np.maximum(.12+.034*fine,heat)
    heat+=.13*np.exp(-((flow-.42+.22*fine)/.27)**2)*smooth(-.75,1,large)
    heat+=.13*smooth(.62,1.94,g)-.04*smooth(.28,.025,g)
    heat+=.17*smooth(.94,1.82,m)-.01
    # Stepped pigments with a modest continuous gradient inside each band.
    ks=[0,.14,.28,.42,.56,.70,.84,1]
    cols=['AD330E','DC5816','F97015','FA941C','FFAC29','FFC23E','FFE899','FFF7DC']
    def stepped(t):
        return .30*t+.70*sum(smooth(k-.033,k+.033,t) for k in np.arange(.07,1,.14))/7
    heat=stepped(sat(heat))
    rgb=ramp(heat,ks,cols)
    mask=np.interp(heat,ks,[.45,.5,.58,.67,.735,.81,.92,.995]).astype('f')
    for i,(left,right,*_) in enumerate(PAIRS):
        for j,(lon,lat,size) in enumerate((left,right)):
            # Local gnomonic basis with an angular cutoff, works across the seam.
            n=unit(lon,lat)
            east=unit(lon+90,0)
            north=np.cross(n,east)
            patch=np.where(sum(float(c)*d for c,d in zip(n,p))>cos(radians(size*3.4)))
            sub=tuple(d[patch] for d in p)
            def proj(axis):
                return sum(float(c)*d for c,d in zip(axis,sub))/radians(size)
            u,v=proj(east),proj(north)
            u+=.23*v
            v*=1.18
            theta=np.arctan2(v,u)
            r=np.hypot(u,v)
            detail=fine[patch]*.052+tiny[patch]*.029
            rim=r*(1+.09*np.sin(3*theta+i)+.072*np.cos(5*theta-j)+.04*np.sin(9*theta+3*r))+detail
            spokes=np.sin(theta*22+2*r+detail*10)+np.sin(theta*37+2*r)
            fac=1-smooth(1.08,2.7,rim+.17*flow[patch]+.08*spokes)
            t=sat(heat[patch]+fac*(.41+.12*spokes+.13*flow[patch]))
            color=ramp(t,ks,cols)
            value=np.interp(t,ks,[.45,.5,.58,.67,.735,.81,.92,.995])
            def ink(alpha,hexcol,em):
                nonlocal color,value
                color=color*(1-alpha[:,None])+np.array(list(bytes.fromhex(hexcol)))*alpha[:,None]
                value=value*(1-alpha)+em*alpha
            ink(smooth(1.55,1.13,rim+.065*spokes),'FFF2C2',.99)
            def spot(rad,weight):
                ink(smooth(1.16,1.08,rad),'FF991D',.68)
                ink(smooth(1.05,.96,rad),'C84A13',.47)
                ink(smooth(.96,.89,rad+.055*spokes*weight),'8F2E12',.32)
                ink(smooth(.69,.58,rad+.06*spokes*weight),'661B0C',.225)
                ink(smooth(.56,.49,rad),'3D140B',.16)
            spot(rim,1)
            for k in range(7 if i==0 else 4):
                ang=rng.uniform(-pi,pi)
                d=rng.uniform(1.12,1.94)
                rr=rng.uniform(.06,.26)
                spot(np.hypot(u-d*np.cos(ang),v-d*np.sin(ang))/rr+detail*1.5,0)
            rgb[patch]=color
            mask[patch]=value
    for data,path in [(rgb,texture(0)),(mask*255,texture(1))]:
        data[:,-1]=data[:,0]
        for edge in (0,-1):
            data[edge]=data[edge].mean(axis=0)
        png(data,path)
    u,v=np.meshgrid(np.linspace(0,1,2048),np.linspace(1,0,1024))
    s=np.sin(pi*u)
    az=2*pi*v
    phase=az+.44*np.sin(6*u)+.15*np.sin(16*u+az)
    thread=np.cos(phase*3+u*5)*.12+np.cos(phase*6+u*6)*.05
    hot=np.exp(-8*(1-np.cos(phase*2+u*3)))
    t=sat(s**1.35*(1.0+thread)-.79*hot*s-.11*s*np.exp(-10*(1-np.cos(phase*5+u*9))))
    png(ramp(t,[0,.16,.38,.68,.91,1],['FFF3C4','FFE371','FFAF20','FF6111','E53410','D43214']),texture(2))
    png(255*sat(1-.56*t+.13*hot),texture(3))
    u,v=np.meshgrid(np.linspace(0,1,1024),np.linspace(1,0,1024))
    f=v+.043*np.sin(6*u+5*v)
    strands=.48+.22*np.cos(23*f)+.14*np.sin(47*f-4*u)+.1*np.sin(104*f)
    png(ramp(sat(1.4*u+.19*(1-strands)),[0,.35,.83,1],['FFE082','FFA32C','F5821F','A62C1E']),texture(4))
    png(255*(1-u)**2.7*np.sin(pi*v)**2.1*strands,texture(5))
    print('Six maps baked',flush=True)
if __name__=='__main__' and '--maps' in sys.argv:
    bake()
    sys.exit(0)

NAMES=['Core','Prominences','InnerCorona','CoronaRays']
MATERIALS=['M_Sun_Photosphere','M_Sun_Prominence','M_Sun_InnerCorona','M_Sun_CoronaRays']
def mesh_data():
    return [],[],[]
def face(data,ids,uv,reverse=False):
    for tri in ((0,1,2),(0,2,3)) if len(ids)==4 else ((0,1,2),):
        if reverse: tri=tri[::-1]
        data[1].append([ids[i] for i in tri])
        data[2].extend([uv[i] for i in tri])
def sphere(r,n,m):
    data=mesh_data()
    vertices=data[0]
    vertices.append((0,0,-r))
    for j in range(1,m):
        for i in range(n):
            vertices.append(r*unit(i*360/n-180,j*180/m-90))
    vertices.append((0,0,r))
    def index(i,j):
        return 0 if j==0 else len(vertices)-1 if j==m else 1+(j-1)*n+i%n
    for j in range(m):
        for i in range(n):
            corners=[(i,j),(i+1,j),(i+1,j+1),(i,j+1)]
            if not j: corners.pop(1)
            if j==m-1: corners.pop()
            face(data,[index(a,b) for a,b in corners],
                 [((i+.5 if b in (0,m) else a)/n,b/m) for a,b in corners])
    return data
def arcs():
    data=mesh_data()
    paths=[]
    for i,(left,right,height,throw) in enumerate(PAIRS):
        a,b=unit(*left[:2]),unit(*right[:2])
        radial=norm(a+b)
        side=norm(np.cross(a,b))
        along=norm(b-a)
        for k in range(2 if i in [0,1,4] else 1):
            count=22 if i==0 else 18
            sides=8
            start=len(data[0])
            def center(t):
                # Bowed radial profile and a corkscrew displacement across the loop plane.
                angle=pi*t
                s=sin(angle)
                rise=height-(10 if i==0 else 8)*k
                r=98.2+(rise+1.8)*s*(1+.16*cos(angle))
                u=.5-.5*cos(angle)+.089*sin(2*angle)+.055*s
                d=a*(1-u)+b*u
                d+=along*(.069*s*s-.036*s*cos(angle))*(-1 if i%2 else 1)
                d+=side*(throw*.01*s+.043*s*sin(2*angle+.6)*(-1 if i==1 else 1)-k*(.081+.043*s))
                return r*norm(d)
            spine=np.array([center(j/count) for j in range(count+1)])
            lengths=np.r_[0,np.cumsum(np.linalg.norm(np.diff(spine,axis=0),axis=1))]
            paths.append((i,k,spine))
            e=side
            for j,c in enumerate(spine):
                t=j/count
                tangent=norm(center(t+.001)-center(t-.001))
                if j in (0,count): tangent=norm(c)*(1 if j==0 else -1)
                e=norm(e-tangent*e.dot(tangent))
                f=np.cross(tangent,e)
                width=(4.95 if not i else 3.65 if height>=24 else 2.45)*(.48 if k else 1)
                width*=.95+.15*cos(2*pi*t+.45)+.195*sin(5*pi*t)
                twist=.47+4.68*t+.47*sin(6*t+i)+i*.66
                p=e*cos(twist)+f*sin(twist)
                q=f*cos(twist)-e*sin(twist)
                for l in range(sides):
                    ang=2*pi*l/sides
                    data[0].append(c+width*(cos(ang)*p+.61*sin(ang)*q))
                if j:
                    for l in range(sides):
                        x=start+(j-1)*sides+l
                        y=start+(j-1)*sides+(l+1)%sides
                        u,v=lengths[j-1]/lengths[-1],lengths[j]/lengths[-1]
                        face(data,[x,y,y+sides,x+sides],[(u,l/sides),(u,(l+1)/sides),(v,(l+1)/sides),(v,l/sides)])
            for cap in [0,1]:
                base=start+cap*count*sides
                def enduv(l):
                    return (cap+(1-2*cap)*.01*(1+cos(l*pi/4)),.5+.48*sin(l*pi/4))
                for l in range(1,sides-1):
                    ids=[0,l,l+1]
                    face(data,[base+j for j in ids],[enduv(j) for j in ids],not cap)
    return data,paths
def streamers():
    data=mesh_data()
    rng=np.random.default_rng(781)
    for i in range(48):
        lon=137.508*i+rng.uniform(-7,7)
        lat=degrees(asin((i+.5)/24-1))
        width=rng.uniform(10,22)
        length=rng.uniform(148,172)-8*abs(lat)/90
        drift=rng.uniform(-9,13)
        sway=rng.uniform(-6,6)
        angle=rng.uniform(-.68,.68)
        phase=rng.uniform(0,2*pi)
        base=len(data[0])
        for j in range(9):
            u=j/8
            a=lon+u*drift+sin(u*pi)*sway
            b=lat-24*sin(radians(lat*2))*u**1.65+sin(u*pi)*sway*.62
            n=unit(a,b)
            e=unit(a+90,0)
            f=np.cross(n,e)
            twist=angle+sin(phase+u*3)*.46
            for l in range(4):
                v=l/3
                q=(2*v-1)*radians(width)*(1-.935*u**2.3)
                d=n+q*(cos(twist)*f+sin(twist)*e)+q*q*1.5*(cos(twist)*e-sin(twist)*f)
                data[0].append((101+(length-101)*u)*norm(d))
                if l and j:
                    x=base+j*4+l
                    face(data,[x-5,x-1,x,x-4],[(u-.125,v-1/3),(u,v-1/3),(u,v),(u-.125,v)])
    return data
def geometry():
    loops,paths=arcs()
    return [sphere(100,72,36),loops,sphere(104,48,24),streamers()],paths
def validate(data,index,ob):
    import bmesh
    from mathutils.bvhtree import BVHTree
    from mathutils import Matrix
    bm=bmesh.new()
    bm.from_mesh(ob.data)
    bm.normal_update()
    assert ob.matrix_world==Matrix.Identity(4) and ob.location.length==0
    assert all(len(f.verts)==3 for f in bm.faces)
    stats=dict(tris=len(bm.faces),vertices=len(bm.verts),material_slot=MATERIALS[index],
               min_radius_m=round(min(v.co.length for v in bm.verts),5),
               max_radius_m=round(max(v.co.length for v in bm.verts),5),
               non_manifold_edges=sum(not e.is_manifold for e in bm.edges),
               isolated_vertices=sum(not v.link_faces for v in bm.verts),
               degenerate_faces=sum(f.calc_area()<1e-6 for f in bm.faces),
               identity_transform=True,origin_m=[0,0,0])
    assert not stats['isolated_vertices'] and not stats['degenerate_faces']
    if index==1:
        # Verify the entire end rings sit inside even the inscribed faceted core.
        start=0
        for count in (22,22,18,18,18,18,18,18,18):
            for j in (start,start+8*count):
                assert max(np.linalg.norm(v) for v in data[0][j:j+8])<99.7
            start+=8*(count+1)
        assert start==len(data[0])
        stats['buried_end_caps']=18
    if index in (0,2):
        stats['radius_m']=[100,None,104][index]
        stats['uv_seam_dir']=[-1,0,0]
    if index<3:
        assert not stats['non_manifold_edges'] and all(e.is_contiguous for e in bm.edges)
        # Closed and consistently wound per connected solid, including the end caps.
        remaining=set(bm.faces)
        volumes=[]
        while remaining:
            queue=[remaining.pop()]
            vol=0
            while queue:
                f=queue.pop()
                vol+=f.verts[0].co.dot(f.normal)*f.calc_area()/3
                for edge in f.edges:
                    for other in edge.link_faces:
                        if other in remaining:
                            remaining.remove(other)
                            queue.append(other)
            volumes.append(vol)
        assert min(volumes)>0
        stats.update(closed_solids=len(volumes),outward_normals=True,watertight=True)
        if index!=1:
            assert all(f.normal.dot(f.calc_center_median())>0 for f in bm.faces)
        else:
            tree=BVHTree.FromBMesh(bm)
            bm.faces.ensure_lookup_table()
            crosses=[(a,b) for a,b in tree.overlap(tree) if a<b and not set(bm.faces[a].verts)&set(bm.faces[b].verts)]
            stats['intersections']=len(crosses)
            print('Crossings',crosses[:15],flush=True)
            assert not crosses
    print(NAMES[index],stats,flush=True)
    bm.free()
    return stats
def landmark(name,point,kind):
    n=norm(point)
    lon,lat=degrees(atan2(n[1],n[0])),degrees(asin(n[2]))
    return dict(id=name,type=kind,unit_dir=n.tolist(),lat_lon_deg=[lat,lon],
                surface_radius_m=float(np.linalg.norm(point)),position_m=point.tolist(),
                ue_local_cm=(point*[100,-100,100]).tolist(),ue_unit_dir=(n*[1,-1,1]).tolist(),
                uv=[.5+lon/360,.5+lat/180],flat_radius_m=0,max_measured_slope_deg=None,
                notes='Non-landable solar plasma. UV denotes subpoint on photosphere.')
def manifest(stats,paths):
    marks=[]
    for i,group in enumerate(PAIRS):
        for j,(lon,lat,size) in enumerate(group[:2]):
            m=landmark('Spot_%02d%s'%(i+1,'AB'[j]),100*unit(lon,lat),'sunspot')
            m.update(penumbra_radius_deg=size,hero=i==0)
            marks.append(m)
    loops=[]
    for i,k,line in paths:
        top=np.argmax(np.linalg.norm(line,axis=1))
        key='Arc_%02d%s'%(i+1,'AB'[k])
        assert 113<=np.linalg.norm(line[top])<=132
        loops.append(dict(id=key,group=i+1,foot_a=landmark(key+'_A',line[0],'root'),
                 apex=landmark(key+'_peak',line[top],'apex'),foot_b=landmark(key+'_B',line[-1],'root'),
                 centerline_m=line.tolist()))
    stats[1].update(root_radius_m=98.2,groups=len(PAIRS),arc_count=len(loops),uv_flow_axis='U')
    stats[3].update(ribbons=48,open_surface=True,uv_fade_axis='U')
    info=dict(planet_id='Sun',units='m',source_radius_m=100,axes=dict(north=[0,0,1],front=[1,0,0]),
              uv_projection='equirectangular',uv_seam_dir=[-1,0,0],hero_active_region_dir=[1,0,0],
              hero_pair_center_dir=norm(unit(-14,14)+unit(12,22)).tolist(),front_uv=[.5,.5],
              longitude_segments=72,latitude_divisions=36,ue_local=[100,-100,100],
              ue_local_units='cm',layers={'SM_Sun_'+n:s for n,s in zip(NAMES,stats)},
              triangle_count=sum(s['tris'] for s in stats),landmarks=marks,prominences=loops,
              textures=[texture(i).name for i in range(6)])
    (ROOT/'Sun_landmarks.json').write_text(json.dumps(info,indent=2),encoding='utf8')


def make_objects():
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc=bpy.context.scene
    sc.unit_settings.system='METRIC'
    sc.unit_settings.scale_length=1
    bpy.context.preferences.filepaths.save_version=0
    meshes,paths=geometry()
    obs=[]
    stats=[]
    for i,(verts,faces,uv) in enumerate(meshes):
        coll=bpy.data.collections.new('%02d_SM_Sun_%s'%(i+1,NAMES[i]))
        sc.collection.children.link(coll)
        name='SM_Sun_'+NAMES[i]
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(verts,[],faces)
        mesh.update()
        layer=mesh.uv_layers.new(name='UVMap')
        layer.data.foreach_set('uv',np.asarray(uv,dtype='f').ravel())
        mesh.polygons.foreach_set('use_smooth',np.full(len(faces),i!=1,dtype=bool))
        ob=bpy.data.objects.new(name,mesh)
        coll.objects.link(ob)
        obs.append(ob)
        stats.append(validate(meshes[i],i,ob))
    manifest(stats,paths)
    return sc,obs



HERO=(-29,9)
def shader(i,mode='source'):
    import bpy
    mat=bpy.data.materials.new(MATERIALS[i])
    mat.use_nodes=True
    graph=mat.node_tree
    graph.nodes.clear()
    def feed(pin,value):
        if hasattr(value,'node'): graph.links.new(value,pin)
        else: pin.default_value=value
    def node(kind,x,y,*args):
        n=graph.nodes.new('ShaderNode'+kind)
        n.location=(x,y)
        for j,value in enumerate(args):
            feed(n.inputs[j],value)
        return n
    def tex(j,x,y):
        n=node('TexImage',x,y)
        n.image=bpy.data.images.load(str(texture(j)),check_existing=True)
        if j%2: n.image.colorspace_settings.name='Non-Color'
        if j>=2: n.extension='EXTEND'
        return n.outputs[0]
    def calc(operation,a,b,x,y):
        n=node('Math',x,y)
        n.operation=operation
        feed(n.inputs[0],a)
        feed(n.inputs[1],b)
        return n.outputs[0]
    def output(pin):
        node('OutputMaterial',1100,340,pin)
    col=tex([0,2,0,4][i],-750,720) if i!=2 else (1,.32,.025,1)
    if mode=='export':
        p=node('BsdfPrincipled',420,340)
        feed(p.inputs['Base Color'],col)
        feed(p.inputs['Roughness'],.88)
        feed(p.inputs['Metallic'],0.)
        if i==2: feed(p.inputs['Alpha'],.018)
        if i==3: feed(p.inputs['Alpha'],tex(5,-750,0))
        output(p.outputs[0])
        return mat
    lw=node('LayerWeight',-760,-210)
    facing=lw.outputs['Facing']
    if i in [0,1]:
        mask=tex(2*i+1,-750,310)
        strength=calc('MULTIPLY',mask,1.26 if not i else 1.36,-370,310)
        if i==0:
            rim=calc('POWER',facing,2.3,-360,-90)
            limb=calc('MULTIPLY',rim,-.52,-140,-90)
            shade=calc('ADD',limb,1,70,-90)
            strength=calc('MULTIPLY',strength,shade,260,280)
    elif i==2:
        # The core silhouette cuts the shell at cos(theta) = 0.275.
        curve=node('ValToRGB',-260,180,facing)
        curve.color_ramp.interpolation='B_SPLINE'
        cr=curve.color_ramp
        cr.elements.remove(cr.elements[1])
        cr.elements[0].color=(0,0,0,1)
        for pos,value in [(.48,0),(.61,.015),(.69,.41),(.726,1),(.79,.31),(.88,.08),(1,0)]:
            cr.elements.new(pos).color=(value,value,value,1)
        strength=calc('MULTIPLY',curve.outputs[0],1.48,140,170)
    else:
        mask=tex(5,-750,310)
        geom=node('NewGeometry',-1080,-230)
        def vec(op,a,b,x,y):
            n=node('VectorMath',x,y)
            n.operation=op
            feed(n.inputs[0],a)
            if b is not None: feed(n.inputs[1],b)
            return n.outputs[1 if op=='DOT_PRODUCT' else 0]
        n=vec('NORMALIZE',geom.outputs['Position'],None,-810,-520)
        d=vec('DOT_PRODUCT',n,geom.outputs['Incoming'],-560,-410)
        sq=calc('MULTIPLY',d,d,-320,-310)
        atten=calc('SUBTRACT',1,sq,-100,-310)
        gate=calc('POWER',atten,4,115,-310)
        alpha=calc('MULTIPLY',mask,gate,300,100)
        strength=calc('MULTIPLY',alpha,.34,480,100)
    em=node('Emission',680,530,col,strength)
    out=em.outputs[0]
    if i>=2:
        trans=node('BsdfTransparent',650,-120)
        out=node('AddShader',890,340,out,trans.outputs[0]).outputs[0]
    output(out)
    return mat
def camera_at(camera,lon,lat,span,target=(0,0,0),roll=0):
    from mathutils import Vector,Quaternion
    d=Vector(unit(lon,lat))
    camera.location=Vector(target)+d*600
    rot=(-d).to_track_quat('-Z','Y') if abs(lat)!=90 else Quaternion((1,0,0),0 if lat>0 else pi)
    camera.rotation_euler=(rot@Quaternion((0,0,1),radians(roll))).to_euler()
    camera.data.ortho_scale=span
def setup():
    import bpy
    sc,obs=make_objects()
    sc.world=bpy.data.worlds.new('Deep Space')
    sc.world.use_nodes=True
    back=next(n for n in sc.world.node_tree.nodes if n.type=='BACKGROUND')
    back.inputs[0].default_value=tuple(c/255/12.92 for c in BG)+(1,)
    sc.view_settings.view_transform='Standard'
    sc.render.engine='CYCLES'
    sc.cycles.samples=8
    sc.cycles.use_denoising=False
    sc.cycles.use_adaptive_sampling=False
    sc.cycles.max_bounces=0
    sc.cycles.transparent_max_bounces=40
    sc.render.dither_intensity=0
    sc.render.image_settings.file_format='PNG'
    sc.render.image_settings.color_mode='RGB'
    sc.render.resolution_percentage=100
    sc.render.resolution_x,sc.render.resolution_y=1920,1080
    camera=bpy.data.objects.new('Sun_hero_34',bpy.data.cameras.new('Sun_hero_34'))
    sc.collection.objects.link(camera)
    sc.camera=camera
    camera.data.type='ORTHO'
    camera.data.clip_end=1500
    camera_at(camera,*HERO,514,roll=-25)
    for i,ob in enumerate(obs):
        ob.data.materials.append(shader(i))
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            space=area.spaces.active
            space.clip_end=3000
            space.region_3d.view_distance=370
            space.region_3d.view_rotation=camera.rotation_euler.to_quaternion()
            space.overlay.show_overlays=False
            space.shading.color_type='TEXTURE'
            space.shading.light='FLAT'
            space.shading.type='RENDERED'
    return sc,obs
def render(sc,obs,folder,first=False):
    import bpy
    try:
        pref=bpy.context.preferences.addons['cycles'].preferences
        pref.compute_device_type='OPTIX'
        pref.refresh_devices()
        for d in pref.devices: d.use=d.type=='OPTIX'
        if any(d.use for d in pref.devices): sc.cycles.device='GPU'
    except (TypeError,AttributeError):
        pass
    def shot(name,x,y,lon,lat,span,target=(0,0,0),roll=0,visible=(0,1,2,3)):
        camera_at(sc.camera,lon,lat,span,target,roll)
        for i,ob in enumerate(obs): ob.hide_render=i not in visible
        sc.render.resolution_x,sc.render.resolution_y=x,y
        sc.render.filepath=str(folder/(name+'.png'))
        print('Rendering',name,flush=True)
        bpy.ops.render.render(write_still=True)
    shot('hero',1920,1080,*HERO,514,roll=-25)
    for k,(lon,lat) in enumerate([(0,0),(180,0),(0,90),(0,-90)]):
        shot('ortho'+str(k),960,900,lon,lat,333)
    shot('spot',1080,720,-10,10,49,unit(-14,14)*100,visible=(0,))
    shot('root',1080,720,-86,10,59,unit(-14,14)*105)
    shot('arch',1080,720,0,-53,87,unit(-1,19)*113)
    shot('pole',1080,720,0,90,82,(0,0,100))
    if not first:
        for i in range(4):
            shot('single'+str(i),960,890,*HERO,368 if i==3 else 310,roll=-25,visible=(i,))



def compositor(sc):
    import bpy
    g=bpy.data.node_groups.new('Sun • optical bloom','CompositorNodeTree')
    sc.compositing_node_group=g
    g.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
    src=g.nodes.new('CompositorNodeRLayers')
    src.location=(-450,200)
    glow=g.nodes.new('CompositorNodeGlare')
    glow.location=(-60,200)
    for key,val in [('Type','Fog Glow'),('Quality','High'),('Threshold',.49),('Size',.82),
                    ('Strength',.21),('Tint',(1,.63,.29,1))]:
        glow.inputs[key].default_value=val
    out=g.nodes.new('NodeGroupOutput')
    out.location=(290,200)
    g.links.new(src.outputs[0],glow.inputs[0])
    g.links.new(glow.outputs[0],out.inputs[0])
def export_all(sc,obs):
    import bpy
    # Source keeps the full view-dependent emission networks. Exchange materials
    # are built after saving, so they never replace the editable source shaders.
    for ob in obs:
        ob.hide_render=False
    camera_at(sc.camera,*HERO,514,roll=-25)
    sc.render.resolution_x,sc.render.resolution_y=1920,1080
    sc.render.filepath='//Previews/Sun_hero_34.png'
    for im in bpy.data.images:
        if im.source=='FILE' and im.name.startswith('T_Sun_'):
            im.pack()
            im.filepath='//'+Path(im.filepath).name
    bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Sun.blend'),relative_remap=False,compress=True)
    for i,ob in enumerate(obs):
        old=ob.data.materials[0]
        old.name='Preview_'+old.name
        ob.data.materials[0]=shader(i,'export')
    def select(group):
        bpy.ops.object.select_all(action='DESELECT')
        for ob in group: ob.select_set(True)
        bpy.context.view_layer.objects.active=group[0]
    def fbx(ob):
        select([ob])
        res=bpy.ops.export_scene.fbx(filepath=str(ROOT/(ob.name+'.fbx')),use_selection=True,
                object_types={'MESH'},axis_forward='-Y',axis_up='Z',apply_unit_scale=True,
                apply_scale_options='FBX_SCALE_UNITS',mesh_smooth_type='FACE',use_triangles=True,
                bake_anim=False,path_mode='RELATIVE',use_space_transform=True)
        assert 'FINISHED' in res
    for ob in obs: fbx(ob)
    select(obs)
    bpy.ops.object.join()
    obj=obs[0]
    obj.name=obj.data.name='SM_Sun'
    assert [s.name for s in obj.data.materials]==MATERIALS
    fbx(obj)
    res=bpy.ops.export_scene.gltf(filepath=str(ROOT/'SM_Sun.glb'),export_format='GLB',
            use_selection=True,export_yup=True,export_animations=False,export_image_format='AUTO')
    assert 'FINISHED' in res
def verify_fbx():
    import bpy
    info=json.loads((ROOT/'Sun_landmarks.json').read_text())
    for name in ['SM_Sun']+list(info['layers']):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.wm.fbx_import(filepath=str(ROOT/(name+'.fbx')),use_anim=False)
        ob,=[o for o in bpy.context.scene.objects if o.type=='MESH']
        data=ob.data
        layers=info['layers'] if name=='SM_Sun' else {name:info['layers'][name]}
        slots=[s['material_slot'] for s in layers.values()]
        radius=max((ob.matrix_world@v.co).length for v in data.vertices)
        print('FBX check',name,len(data.polygons),radius,[m.name for m in data.materials],flush=True)
        assert len(data.uv_layers)==1 and [m.name for m in data.materials]==slots
        assert len(data.polygons)==sum(s['tris'] for s in layers.values())
        assert abs(radius-max(s['max_radius_m'] for s in layers.values()))<.002
        assert ob.matrix_world.translation.length<1e-5
def finish_glb():
    # Portable unlit fallback. glTF lacks Layer Weight, so the thin shell uses
    # constant translucent amber. Preserve the full Cycles material in Sun.blend.
    import struct,io
    from PIL import Image
    path=ROOT/'SM_Sun.glb'
    buf=path.read_bytes()
    length=struct.unpack_from('<I',buf,12)[0]
    doc=json.loads(buf[20:20+length])
    raw=bytearray(buf[length+28:])
    doc.setdefault('extensionsUsed',[])
    if 'KHR_materials_unlit' not in doc['extensionsUsed']:
        doc['extensionsUsed'].append('KHR_materials_unlit')
    mesh,=doc['meshes']
    assert len(mesh['primitives'])==4
    assert sum(doc['accessors'][p['indices']]['count'] for p in mesh['primitives'])==12380*3
    assert {m['name'] for m in doc['materials']}==set(MATERIALS)
    for mat in doc['materials']:
        mat.setdefault('extensions',{})['KHR_materials_unlit']={}
        i=MATERIALS.index(mat['name'])
        pbr=mat['pbrMetallicRoughness']
        if i<2: continue
        mat['alphaMode']='BLEND'
        if i==2:
            pbr['baseColorFactor']=[1,.32,.025,.018]
            mat['doubleSided']=False
        else:
            mat['doubleSided']=True
            packed=Image.open(texture(4)).convert('RGBA')
            packed.putalpha(Image.open(texture(5)).point(lambda x:x*.34))
            tmp=io.BytesIO()
            packed.save(tmp,format='PNG')
            idx=pbr['baseColorTexture']['index']
            img=doc['images'][doc['textures'][idx]['source']]
            view=doc['bufferViews'][img['bufferView']]
            offset=view.get('byteOffset',0)
            end=offset+view['byteLength']
            resized=tmp.getvalue()+b'\0'*((view['byteLength']-tmp.tell())%4)
            raw[offset:end]=resized
            for other in doc['bufferViews']:
                if other.get('byteOffset',0)>=end:
                    other['byteOffset']+=len(resized)-view['byteLength']
            view['byteLength']=tmp.tell()
            img['mimeType']='image/png'
    doc['buffers'][0]['byteLength']=len(raw)
    while len(raw)%4: raw.append(0)
    js=json.dumps(doc,separators=(',',':')).encode()
    js+=b' '*(-len(js)%4)
    path.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(js)+len(raw),len(js),b'JSON')+
                     js+struct.pack('<I4s',len(raw),b'BIN\0')+raw)
if BL and __name__=='__main__':
    import bpy
    if not bpy.app.background or '--' not in sys.argv:
        raise RuntimeError('Run python build_sun.py outside Blender for an isolated build.')
    sc,obs=setup()
    compositor(sc)
    folder=(ROOT/sys.argv[-1]).resolve()
    assert folder.is_relative_to(ROOT)
    render(sc,obs,folder)
    export_all(sc,obs)
    verify_fbx()


def plates(folder):
    from PIL import Image,ImageDraw,ImageFont,ImageFilter,ImageChops
    def raw(name):
        return Image.open(folder/(name+'.png')).convert('RGB')
    def glow(im,amount=1.):
        # Two scales of optical scatter derived from the rendered image.
        proxy=im.resize((im.width//5,im.height//5),Image.Resampling.LANCZOS)
        proxy=ImageChops.subtract(proxy,Image.new('RGB',proxy.size,BG))
        rgb=np.array(im,dtype='f')
        gate=(1-rgb.max(axis=2,keepdims=True)/255)**1.6
        for size,gain in [(.025,.39),(.097,.31)]:
            blurred=proxy.filter(ImageFilter.GaussianBlur(size*proxy.height)).resize(im.size,Image.Resampling.BICUBIC)
            rgb+=np.array(blurred,dtype='f')*[1,.56,.27]*gain*amount*gate
        return Image.fromarray(np.clip(rgb+.5,0,255).astype('uint8'))
    def save(im,key):
        im.save(OUT/('Sun_'+key+'.png'),compress_level=6)
    def font(size,bold=False):
        fn='consolab.ttf' if bold else 'consola.ttf'
        for path in [Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'/fn,'DejaVuSansMono.ttf']:
            try: return ImageFont.truetype(str(path),size)
            except OSError: pass
        return ImageFont.load_default(size=size)
    amber=(255,189,81)
    white=(255,245,220)
    grey=(162,171,187)
    def label(im,xy,txt,color=white,sz=25,anchor='lt',bold=False):
        ImageDraw.Draw(im).text(xy,txt,font=font(sz,bold),fill=color,anchor=anchor)
    def header(im,name,extra):
        label(im,(50,43),'SOL   /   '+name,white,34,bold=True)
        label(im,(im.width-50,51),extra,amber,21,'rt')
        ImageDraw.Draw(im).line((50,99,im.width-50,99),(55,52,49),2)
    hero=glow(raw('hero'),1.16)
    save(hero,'hero_34')
    sheet=Image.new('RGB',(2048,2000),BG)
    header(sheet,'ORTHOGRAPHIC','12,380 TRI    /    4 MATERIALS    /    R 100 m')
    for j,title in enumerate(['+X   FRONT','-X   SEAM','+Z   NORTH','-Z   SOUTH']):
        x,y=32+(j%2)*1024,115+(j//2)*930
        sheet.paste(glow(raw('ortho'+str(j)),.67),(x,y))
        label(sheet,(x+20,y+28),title,white,25,bold=True)
        label(sheet,(x+936,y+31),'0'+str(j+1),amber,24,'rt')
        label(sheet,(x+20,y+857),'72 x 36   /   5,040 CORE TRI',grey,18)
    save(sheet,'orthoviews')
    sheet=Image.new('RGB',(2280,1770),BG)
    header(sheet,'ACTIVE REGIONS','12 SPOTS    /    6 GROUPS    /    9 ARCS')
    for j,(shot,name,extra) in enumerate([('spot','UMBRA  +  PENUMBRA','CORE ONLY   /   14 N'),
            ('root','FOOTPOINT','ROOT   /   R 98.2 m'),('arch','DOUBLE ARCADE','FLOW   /   U 0 - 1'),
            ('pole','NORTH POLE','90 N   /   MERIDIAN WRAP')]):
        x,y=42+(j%2)*1116,140+(j//2)*810
        sheet.paste(raw(shot),(x,y))
        label(sheet,(x,y+742),'0%d   '%(j+1)+name,white,25,bold=True)
        label(sheet,(x+1080,y+746),extra,amber,19,'rt')
    save(sheet,'closeups')
    sheet=Image.new('RGB',(1920,1080),BG)
    header(sheet,'DISTANCE','NATIVE PIXELS    /    PHOTOSPHERE DIAMETER')
    # Each label indicates projected diameter of the R100 mesh, excluding halo.
    proxy=hero.crop((420,0,1500,1080))
    # Ease only the last halo pixels into the board to avoid square tile edges.
    y,x=np.ogrid[-540:540,-540:540]
    falloff=smooth(539,450,np.maximum(abs(x),abs(y)))[...,None]
    proxy=Image.fromarray((BG+(np.array(proxy)-BG)*falloff+.5).astype('uint8'))
    for i,size in enumerate([32,64,128,256]):
        cx=240+480*i
        width=round(size*1080*514/(1920*200))
        tile=proxy.resize((width,width),Image.Resampling.LANCZOS)
        sheet.paste(tile,(cx-width//2,350-width//2))
        label(sheet,(cx,569),str(size)+' px',amber,27,'mt',True)
        tile=tile.resize((360,360),Image.Resampling.NEAREST)
        sheet.paste(tile,(cx-180,647))
        label(sheet,(cx,1016),'PIXEL DETAIL',grey,18,'mt')
    save(sheet,'distance_check')
    sheet=Image.new('RGB',(2208,1800),BG)
    header(sheet,'PHOTOSPHERE','UNLIT   /   sRGB   /   4096 x 2048')
    src=Image.open(texture(0))
    sheet.paste(src.resize((2048,1024),Image.Resampling.LANCZOS),(80,145))
    label(sheet,(80,1225),'01   LONGITUDE WRAP',white,26,bold=True)
    label(sheet,(2128,1228),'U 1.0    /    U 0.0     +     1 : 1',amber,21,'rt')
    for q in range(2):
        sheet.paste(src.crop((0 if q else 3072,800,1024 if q else 4096,1248)),(80+q*1024,1292))
    for yy in [1272,1741]: ImageDraw.Draw(sheet).line((1104,yy,1104,yy+18),amber,3)
    save(sheet,'albedo_flat')
    # Project the same triangles as the source mesh for a hidden-line inspection.
    def wire(mesh,span):
        verts,triangles,_=mesh
        eye=unit(*HERO)
        right=unit(HERO[0]+90,0)
        up=np.cross(eye,right)
        a=radians(-25)
        basis=np.stack((right*cos(a)+up*sin(a),right*sin(a)-up*cos(a),eye),axis=1)
        xyz=np.array(verts)@basis
        pts=xyz[:,:2]*(1920/span)+[960,890]
        tris=np.array(triangles)
        order=np.argsort(xyz[tris,2].mean(axis=1))
        canvas=Image.new('RGB',(1920,1780),BG)
        draw=ImageDraw.Draw(canvas)
        for t in order:
            idx=tris[t]
            points=[tuple(p) for p in pts[idx]]
            depth=max(0,float(xyz[idx,2].mean()/150))
            shade=int(108+140*depth)
            draw.polygon(points,fill=(14,21,31),outline=(shade,int(shade*.84),int(shade*.55)),width=2)
        return canvas.resize((960,890),Image.Resampling.LANCZOS)
    sheet=Image.new('RGB',(2060,2120),BG)
    header(sheet,'LAYER STUDY','TRIANGULATED    /    12,380 TRI    /    1 m PER UNIT')
    meshes,_=geometry()
    for i,mesh in enumerate(meshes):
        x,y=40+(i%2)*1000,135+(i//2)*970
        im=raw('single'+str(i))
        edges=wire(mesh,368 if i==3 else 310)
        im.paste(edges.crop((480,0,960,890)),(480,0))
        ImageDraw.Draw(im).line((480,105,480,784),(95,82,73),1)
        sheet.paste(im,(x,y))
        label(sheet,(x+30,y+15),'0%d   '%(i+1)+NAMES[i].upper(),white,28,bold=True)
        label(sheet,(x+932,y+18),f'{len(mesh[1]):,} TRI',amber,25,'rt')
        label(sheet,(x+30,y+885),MATERIALS[i],grey,20)
        label(sheet,(x+930,y+885),['R 100 m','9 CLOSED LOOPS','R 104 m','48 RIBBONS'][i],amber,20,'rt')
    save(sheet,'wireframe_layers')
def check_maps():
    from PIL import Image
    for i in range(6):
        with Image.open(texture(i)) as im:
            assert im.mode==('L' if i%2 else 'RGB')
            assert im.size==[(4096,2048),(2048,1024),(1024,1024)][i//2]
            a=np.asarray(im)
            if i<2:
                assert np.array_equal(a[:,0],a[:,-1])
                assert not np.ptp(a[[0,-1]],axis=1).any()
            if i in (2,3): assert np.array_equal(a[0],a[-1])
            if i==5: assert not a[:,-1].any()
if __name__=='__main__' and not BL:
    if '--reuse' not in sys.argv: bake()
    check_maps()
    exe=os.getenv('BLENDER') or shutil.which('blender') or r'D:\Software\blender\blender.exe'
    with tempfile.TemporaryDirectory(dir=ROOT,prefix='.sun-') as d:
        subprocess.run([exe,'-b','--factory-startup','--python-exit-code','1','-P',str(Path(__file__).resolve()),'--',d],
                        check=True,cwd=ROOT)
        finish_glb()
        plates(Path(d))
    print('Sun: export, geometry, maps and six plates complete.')

