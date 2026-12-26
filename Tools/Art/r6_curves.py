'''Blender background generator for the Noctis B1/B2 refit. All distances are metres.'''
import sys, math, json
from math import pi, sin, cos, tau
from pathlib import Path
import numpy as np

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[2]
saved = root/'Saved/Noctis'
out = root/'Saved/R6/curves'
base = root/'SourceArt/MarsSystem/Noctis/R3'
sys.path.insert(0, str(root/'Tools/Art'))
import noctis_maze as nm

def fillet(path, radius):
    '''Tangent, constant-radius swept elbows. The animation consumes these same stations.'''
    path = np.asarray(path, float)
    result = [path[0]]
    for a,b,c in zip(path, path[1:], path[2:]):
        u,v = b-a, c-b
        l,h = np.linalg.norm(u),np.linalg.norm(v)
        u,v = u/l,v/h
        angle = math.acos(np.dot(u,v).clip(-1,1))
        if angle < .001:
            continue
        reach = min(radius*math.tan(angle/2),.49*l,.49*h)
        r = reach/math.tan(angle/2)
        n = v - np.dot(u,v)*u
        n /= np.linalg.norm(n)
        origin = b-u*reach+n*r
        for t in np.linspace(0,angle,math.ceil(24*angle/pi)+1):
            result.append(origin+r*(sin(t)*u-cos(t)*n))
    return np.asarray(result+[path[-1]])

layout = {
    'F4': [(40,165,-20.8),(40,165,-33),(42,104,-33),(41,36,-15),(1,32,-15),(1,17,-15),(-5,17,-15),(-5,17,-20)],
    'F5': [(5,-190,-18.2),(5,-190,-30),(42,-108,-30),(41,-36,-15),(1,-32,-15),(1,-17,-15),(-5,-17,-15),(-5,-17,-20)]
}
routes = {k:fillet(v,5).round(5).tolist() for k,v in layout.items()}

import bpy, struct
from mathutils import Vector as V, Matrix
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
manifest = {}
out.mkdir(parents=True,exist_ok=True)
if (out/'routes.json').exists():
    assert json.loads((out/'routes.json').read_text()) == routes
else:
    (out/'routes.json').write_text(json.dumps(routes))

# Use the R3 mesh recipes and the same PBR colour convention for all hard surfaces.
recipe = (base/'build_landmarks.py').read_text(encoding='utf-8')
exec(recipe[recipe.index('S,T,G,R='):recipe.index('def finish(')])
sides=(-1,1)
nm.labels = [*nm.labels,'Dolerite']
begin=start
def start(name):
    global custom_uv
    begin(name)
    custom_uv = {}

def side_uv(j,n,u,v):
    '''Continuous cylindrical coordinates with a single service seam.'''
    for i in range(n):
        a,b,c,d = (u[i],v[0]),(u[i+1],v[0]),(u[i+1],v[1]),(u[i],v[1])
        custom_uv[j+2*i] = [a,b,c]
        custom_uv[j+2*i+1] = [a,c,d]

def turn(p,profile,m=S,n=12,r=I,ring=False):
    size=max(t[1] for t in profile)
    n=max(n,24 if size<.38 else 32 if size<1.8 else 36)
    first=len(faces)
    solid([[V(p)+r@V((rad*cos((i+.5)*tau/n),rad*sin((i+.5)*tau/n),z)) for i in range(n)] for z,rad in profile],m,not ring,ring)
    if m not in nm.labels:return
    scale={T:4,R:8}.get(m,2)
    u=np.linspace(0,max(1,round(tau*size/scale)),n+1)
    for k,((a,ra),(b,rb)) in enumerate(zip(profile,profile[1:]+profile[:int(ring)])):
        if abs(b-a)>1.e-5:
            side_uv(first+2*n*k,n,u,[a/scale,b/scale])

def export(mesh,tint,pos,angle):
    mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT').data.foreach_set('color',np.asarray(tint,np.float32).ravel())
    # Angle-weighted shared normals along the sweep. Sharp edges isolate caps and chamfers.
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=math.radians(23))
    mesh.update()
    obj=bpy.data.objects.new(mesh.name,mesh)
    scene.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    mesh.calc_tangents()
    assert all(math.isfinite(n.vector.x) for n in mesh.corner_normals)
    manifest[mesh.name]=dict(triangles=len(mesh.polygons),slots=[m.name for m in mesh.materials],position=pos,yaw=angle)
    bpy.ops.export_scene.fbx(filepath=str(out/(mesh.name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',
                             mesh_smooth_type='EDGE',colors_type='LINEAR',use_tspace=True,bake_anim=False)
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.meshes.remove(mesh)

# Reuse the exact R3 tiling and emissive tracks outside cylindrical unwraps.
source=recipe[recipe.index('def finish('):recipe.index('def export(')]
source=source.replace("'Equalizer','F4','Transfer'","'Equalizer','Transfer'").replace('SM_N3_', 'SM_N6_').replace(" tr=np.array(ids)", ''' for i,uvs in custom_uv.items():
  uv[i]=np.array(uvs)[::-1]
 tr=np.array(ids)''')
exec(source)

def crown():
    start('CathedralDome')
    n=96
    radius=24
    angles=[tau*(j-1.5)/n for j in range(n)]
    theta=np.linspace(0,math.acos(2.85/radius),33)
    profile=[(24,-.1),(24,4.12)]+[(radius*cos(t),16+8*sin(t)) for t in theta]
    # All liner vertices are shared, including around the two existing clear doorways.
    for r,z in profile:
        verts.extend((r*cos(a),r*sin(a),z) for a in angles)
        tints.extend([[1,1,1,1]]*n)
    height=0
    for row,((r,z),(r2,z2)) in enumerate(zip(profile,profile[1:])):
        end=height+math.hypot(r2-r,z2-z)/5.3
        for i in range(n):
            if row==0 and i%(n//2)<3:continue
            a,b=row*n+i,row*n+(i+1)%n
            u,w=i*24/n,(i+1)*24/n
            custom_uv[len(faces)]=[(u,height),(u,end),(w,end)]
            custom_uv[len(faces)+1]=[(u,height),(w,end),(w,height)]
            faces.extend([(a,a+n,b+n),(a,b+n,b)])
            ids.extend(['Dolerite']*2)
            marks.extend([0,0])
        height=end
    # Crown compression drum and two circular recessed races.
    cyl((0,0,23.75),3.18,.5,S,72)
    for r,z,m,t,h in [(3.21,23.46,T,.39,.29),(2.58,23.43,G,.24,.26),(2.19,23.44,light(A),.09,.09),
                      (1.95,23.41,S,.5,.31),(23.94,13.24,S,.58,.65),(23.74,13.61,T,.24,.11),
                      (23.97,5.82,S,.37,.44),(23.98,6.09,T,.26,.10)]:
        rim((0,0,z),r,t,h,m,96)
    cyl((0,0,23.4),1.54,.18,G,48)
    for sign in sides:
        length=3.15 if sign==1 else 2.25
        x=25.35 if sign==1 else -24.93
        for s in sides:plate((x,2.4*s,2.05),(length,.19,4.13),S,0)
        plate((x,0,4.14),(length,4.94,.24),G,0)
    plate((26.89,0,2.02),(.22,4.92,4.15),S,0)
    # Six radial I-girders follow the surveyed piers. Each is a continuous sweep.
    for mat,radial in fan(6):
        d=rz(pi/6)@radial
        side=Z.cross(d)
        orientation=rz(pi/6)@mat
        stations=[(d*23.99+Z*1.15,-d),(d*23.99+Z*12,-d)]
        for t in theta:
            stations.append((d*(24*cos(t))+Z*(16+8*sin(t)),(-8*cos(t)*d-24*sin(t)*Z).normalized()))
        for width,low,high,m in [(1.04,-.06,.15,S),(.37,.11,.69,S),(.99,.66,.86,T),(.71,.85,.94,S),(.078,.938,.968,light('e0903a'))]:
            cut=min(.045,(high-low)*.24)
            w=width/2
            ring=[(-w+cut,low),(w-cut,low),(w,low+cut),(w,high-cut),(w-cut,high),(-w+cut,high),(-w,high-cut),(-w,low+cut)]
            solid([[p+side*x+normal*y for x,y in ring] for p,normal in stations],m)
        for h in (1.3,5.82,9.34,13.1):
            plate(d*23.46+Z*h,(1.28,1.6,.52),S,.12,orientation,.065)
            plate(d*22.79+Z*h,(.11,1.05,.24),T,.045,orientation)
        for z,r,h,m in [(21.97,1.79,.36,S),(22.2,1.88,.18,T),(22.44,1.69,.35,S)]:
            cyl(d*13.25+Z*z,r,h,m,36)
    finish()

def sweep_shell(line,r,m,window=False):
    # A rotation-minimising frame keeps the two cargo inspection slits in phase.
    pts=[V(p) for p in line]
    directions=[(q-p).normalized() for p,q in zip(pts,pts[1:])]
    normals=[directions[0]]+[(a+b).normalized() for a,b in zip(directions,directions[1:])]+[directions[-1]]
    u=normals[0].orthogonal().normalized()
    rows=[]
    for i,(p,axis) in enumerate(zip(pts,normals)):
        if i:u=normals[i-1].rotation_difference(axis)@u
        v=axis.cross(u)
        rows.append([p+r*(cos(tau*j/32)*u+sin(tau*j/32)*v) for j in range(32)])
    first=len(faces)
    solid(rows,m,False)
    dist=0
    us=np.linspace(0,round(tau*r/2),33)
    for i,(a,b) in enumerate(zip(pts,pts[1:])):
        d=(b-a).length
        side_uv(first+i*64,32,us,(dist,dist+d/2))
        if window and d>5:
            # Replace a portion of the wall with narrow window reveals on both sides.
            for j in [*range(3,12),*range(19,28)]:
                for k in range(2):
                    idx=first+i*64+2*j+k
                    ids[idx]='window'
        dist+=d/2
    if window:
        for i in reversed(range(first,len(faces))):
            if ids[i]=='window':
                for target in [faces,ids,marks]:del target[i]
                del custom_uv[i]
        new={};index=first
        for j in sorted(custom_uv):
            if j>=first:new[index]=custom_uv[j];index+=1
            else:new[j]=custom_uv[j]
        custom_uv.clear();custom_uv.update(new)

def lines():
    for k,line in routes.items():
        start(k)
        sweep_shell(line,1.28,S,True)
        col='ff801e' if k=='F4' else '29ecc3'
        for i,(a,b) in enumerate(zip(line,line[1:])):
            a,b=V(a),V(b)
            d=(b-a).normalized()
            length=(b-a).length
            if length<1:continue
            o=rot(d)
            count=max(1,math.ceil(length/6.8))
            for t in np.linspace(.36,length-.36,count+1) if length>1.6 else [length/2]:
                p=a+d*t
                rim(p,1.54,.36,.21,T,32,o)
                for sign in sides:rim(p+d*.133*sign,1.42,.21,.075,S,32,o)
                rim(p,1.552,.044,.062,light(col),32,o)
        finish()

def thermal_pipe(hue,j,path):
    curve=fillet(path,1.9)
    sweep_shell(curve,.84,S)
    for a,b in zip(curve,curve[1:]):
        a,b=V(a),V(b)
        d=(b-a).normalized()
        length=(b-a).length
        if length<.8:continue
        o=rot(d)
        count=math.ceil(length/4.7)
        for k in range(count):
            step=length/count
            mid=a+d*(k+.5)*step
            cyl(mid,.91,step*.78,T,32,o)
            cyl(mid-d*step*.24,.93,.22,hue,32,o)
            for sign in sides:cyl(mid+d*step*.444*sign,1.055,.154,S,32,o)

def machines():
    # Retain all existing panel, brace, flange and handrail placements.
    s=recipe[recipe.index('# Factory portals'):recipe.index("start('F4')")]
    s=s[:s.index('  for i,(p,q) in enumerate(zip(path')]+'  thermal_pipe(m,j,path)\n'+s[s.index('  for t in ((.16,.79)'):]
    s+=recipe[recipe.index("start('Distributor')"):recipe.index("start('Transfer')")]
    exec(s,globals())

def recut_district(v,f,c,key):
    '''Recognise complete revolved solids by their two connected GLB strips and cap fans.'''
    keep=np.ones(len(f),bool)
    pieces=[]
    for idx in np.flatnonzero((f[:,0]==f[:,2]+1)&(f[:,1]>=f[:,2]+7)&(f[:,1]<=f[:,2]+21)):
        n=f[idx,1]-f[idx,2]-1
        k=f[idx,2]
        if not keep[idx] or idx+4*n>len(f) or f[idx+n*2,0]!=k+2*(n+1):continue
        if not np.array_equal(f[idx:idx+2*n:2,2],np.arange(k,k+n)):continue
        if not np.allclose(v[[k,k+n+1]],v[[k+n,k+2*n+1]],atol=.001):continue
        p,q=v[k:k+n].mean(0),v[k+n+1:k+2*n+1].mean(0)
        u=v[k]-p
        radius=np.linalg.norm(u)
        r2=np.linalg.norm(v[k+n+1]-q)
        if min(radius,r2)<.03:continue
        w=v[k+1]-p-u*cos(tau/n)
        w/=sin(tau/n)
        if abs(np.linalg.norm(w)-radius)>.001:continue
        seg=24 if radius<.4 else 32 if radius<2 else 36
        a=np.arange(seg)*tau/seg
        circle=np.outer(np.cos(a),u)+np.outer(np.sin(a),w)
        verts=np.vstack([p+circle,q+circle*(r2/radius),p,q])
        poly=[]
        for i in range(seg):
            j=(i+1)%seg
            poly.extend([(j,i+seg,i),(j,j+seg,i+seg),(seg*2,j,i),(seg*2+1,i+seg,j+seg)])
        pieces.append((verts,np.array(poly),np.tile(c[k],(len(verts),1))))
        keep[idx:idx+4*n]=False
    print('revolved',key,len(pieces))
    return pieces,keep

def recut_concourse(v,f,c):
    # Source mesh membership removes the entire legacy network, including supports, clamps and lights.
    s=(root/'Tools/Art/build_noctis_mine.py').read_text(encoding='utf8')
    src=next((root/'Docs/Mars/Noctis').glob('*/mesh/Mine.glb')).parent
    scope=dict(np=np,struct=struct,json=json,src=src)
    exec(s[s.index('def read(file)'):s.index('parts={}')],scope)
    tri=v[f]
    keep=np.ones(len(f),bool)
    def keys(t):
        return {tuple(i) for i in t.mean(1).round(4)}
    for name,vec,poly,col in scope['read']('Mine.glb'):
        if len(vec)==4 or name not in ('Storage','Tubes.Cargo'):continue
        tags=keys(vec[poly])
        remove=np.array([tuple(i) in tags for i in tri.mean(1).round(4)])
        print('remove',name,len(poly),remove.sum())
        assert remove.sum()==len(poly)
        keep &= ~remove
    # Pull any remaining service struts back from the new wall and dome envelopes.
    lo,hi=tri.min(1),tri.max(1)
    for low,high in [((-50,-23,-29),(7,23,-18)),((-55,-24.1,-56),(-3,24.1,-30)),
                     ((-4.25,-4.4,-56),(6.6,4.4,-49))]:
        keep &= ~((lo<high).all(1)&(hi>low).all(1))
    return keep

def shaft(v,f,c):
    additions=[]
    def block(x,X,y,Y,z,Z):
        corners=np.array([(a,b,d) for d in (z,Z) for a,b in [(x,y),(X,y),(X,Y),(x,Y)]])
        quads=[(0,3,2,1),(4,5,6,7)]+[(i,(i+1)%4,4+(i+1)%4,4+i) for i in range(4)]
        faces=np.array([t for a,b,k,d in quads for t in ((a,b,k),(a,k,d))])
        additions.append((corners,faces,np.tile([.16,.20,.25,1],(8,1))))
    lower=(v[:,2]<-30)&(v[:,2]>-38)&(v[:,0]>-4.2)&(v[:,0]<12)&(abs(v[:,1])<4.2)
    assert np.all(np.isin(np.round(v[lower,2],2),[-37.3,-37,-33.85,-33,-32.9,-32.85,-32.1,-32,-31.84]))
    v[lower,2]-=18
    # Split the original single -33..-5.27 lintel wall at the mezzanine.
    mask=((abs(v[:,0]-6.17)<.002)|(abs(v[:,0]-6.41)<.002)) & (abs(abs(v[:,1])-2.60)<.002)&(abs(v[:,2]+51)<.002)
    assert mask.sum()==4
    v[mask,2]=-24.7
    block(6.17,6.41,-2.60,2.60,-51,-28)
    block(6.17,6.41,-2.60,-1.55,-28,-24.7)
    block(6.17,6.41,1.55,2.60,-28,-24.7)
    return additions

def retained():
    for key in ['Drift','Trim','RetainConcourse',*['RetainDistrict'+j for j in 'ABCD']]:
        data=np.load(saved/('R3/'+key+'.npz' if key.startswith('Retain') else 'SM_NM_'+key+'.npz'))
        v,f,c=[data[i] for i in 'vfc']
        keep=np.ones(len(f),bool)
        pieces=[]
        if key=='Drift':pieces=shaft(v,f,c)
        elif key=='Trim':v[(v[:,2]<-33)&(v[:,2]>-34)&(abs(v[:,0])<6)&(abs(v[:,1])<4),2]-=18
        elif key=='RetainConcourse':keep=recut_concourse(v,f,c)
        else:pieces,keep=recut_district(v,f,c,key)
        ids,idx=np.unique(f[keep],return_inverse=True)
        pieces.insert(0,(v[ids],idx.reshape(-1,3),c[ids]))
        offset=0
        polys=[]
        for vec,poly,col in pieces:
            polys.append(poly+offset)
            offset+=len(vec)
        d=dict(v=np.vstack([p[0] for p in pieces]),f=np.vstack(polys),c=np.vstack([p[2] for p in pieces]))
        mesh=bpy.data.meshes.new('SM_N6_'+key)
        mesh.from_pydata((d['v']*[1,-1,1]).tolist(),[],d['f'][:,::-1].tolist())
        mesh.update()
        tint=nm.uv_materials(bpy,mesh,d,key.removeprefix('Retain'))
        export(mesh,tint,(0,0,0),0)

crown()
lines()
machines()
retained()
(out/'manifest.json').write_text(json.dumps(manifest,indent=2))
