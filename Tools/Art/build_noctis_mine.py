"""Run with Python, then Blender in background. Local metres, +X into the mine."""
from pathlib import Path
import json,math,struct,sys
import numpy as np
root=Path(__file__).resolve().parents[2]
out=root/'Saved/Noctis'
out.mkdir(exist_ok=True)
if 'bpy' in sys.modules:
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for file in out.glob('SM_NM_*.npz'):
        if '--corridor' in sys.argv and file.stem not in ['SM_NM_Trim','SM_NM_Drift','SM_NM_Walk']:continue
        d=np.load(file)
        mesh=bpy.data.meshes.new(file.stem)
        mesh.from_pydata((d['v']*[1,-1,1]).tolist(),[],d['f'][:,::-1].tolist())
        mesh.update()
        col=mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT')
        col.data.foreach_set('color',np.ascontiguousarray(d['c'],dtype=np.float32).reshape(-1))
        obj=bpy.data.objects.new(file.stem,mesh)
        bpy.context.scene.collection.objects.link(obj)
        obj.select_set(True)
        bpy.context.view_layer.objects.active=obj
        bpy.ops.export_scene.fbx(filepath=str(file.with_suffix('.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR')
        bpy.data.objects.remove(obj,do_unlink=True)
    sys.exit(0)

src=next((root/'Docs/migong').glob('*/mesh/Mine.glb')).parent
data=lambda key:json.loads((src.parent/'data'/(key+'.json')).read_text(encoding='utf8'))
tunnel=json.loads(next((root/'Docs').glob('BM*/**/tunnel_geometry.json')).read_text(encoding='utf8'))
def ue(p):
    x,y,z=p
    return [-z,x,y]

# Unroll the local deck along a vertical arc inside the spherical Mars mesh.
# Retain flat work areas for the cart, king, and all 84 mine platforms.
def basis(x):
    tilt=math.radians(29*np.clip((x+319)/2,0,1)+101*np.clip((x+216)/56,0,1))
    yaw=math.radians(-14*np.clip((x+178)/22,0,1))
    a,b=math.cos(tilt),math.sin(tilt)
    c,d=math.cos(yaw),math.sin(yaw)
    return np.array([[a*c,d,-b*c],[-a*d,c,b*d],[b,0,a]])
samples=np.linspace(-322,-156,1661)
spine=np.array([basis(x+.05)[0]*.1 for x in samples[:-1]]).cumsum(0)
spine=np.vstack(([0,0,0],spine))
end=basis(-156)
offset=spine[-1]+156*end[0]
center=(-np.array([27.07,62.56,254.99])-offset)@end.T
print('Mars center in mine',center)
def pt(x,y,z):
    if x>=-156:return np.array([x,y,z],float)
    xy=np.array([np.interp(x,samples,r) for r in spine.T])
    return (xy+np.array([min(0,x+322),y,z])@basis(x)-offset)@end.T
def pose(x,y,z):
    return [pt(x,y,z).tolist(),*(basis(x)@end.T)[[0,2]].tolist()]
def read(file):
    raw=(src/file).read_bytes()
    size=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+size])
    def acc(i):
        a=doc['accessors'][i];v=doc['bufferViews'][a['bufferView']]
        dtype={5126:'<f4',5123:'<u2',5125:'<u4',5121:'u1'}[a['componentType']]
        return np.frombuffer(raw,dtype,offset=28+size+v.get('byteOffset',0)+a.get('byteOffset',0),count=a['count']*{'SCALAR':1,'VEC3':3,'VEC4':4}[a['type']]).reshape(a['count'],-1)
    for m in doc['meshes']:
        for q in m['primitives']:
            att=q['attributes']
            p=acc(att['POSITION'])[:,[2,0,1]]*[-1,1,1]
            c=acc(att['COLOR_0'])[:,:3]
            if c.dtype.kind!='f':c=c/255
            f=acc(q['indices']).reshape(-1,3)[:,::-1]
            yield m['name'],p,f,c
parts={}
def add(key,v,f,c):
    if not len(f):return
    v=np.array(v)
    if isinstance(c,str):c=np.broadcast_to(np.array(list(bytes.fromhex(c)))/255,(len(v),3))
    parts.setdefault(key,[]).append((v,np.array(f),np.column_stack([c,np.ones(len(v))])))
def save():
    for k,items in parts.items():
        i=0;faces=[]
        for v,f,c in items:
            faces.append(f+i);i+=len(v)
        v=np.vstack([v for v,f,c in items])
        print(k,i,len(np.vstack(faces)),np.round(np.linalg.norm(v-center,axis=1).max(),2))
        np.savez(out/('SM_NM_'+k+'.npz'),v=v,f=np.vstack(faces),c=np.vstack([c for v,f,c in items]))
stone='332320';steel='283340';black='0a0d13';gold='ef6514';blue='0b79b8';mint='09d869'
def box(key,p,size,c=steel,yaw=0,tilt=0):
    ax,ay,az=np.eye(3)
    a=math.radians(yaw)
    x=ax*math.cos(a)+ay*math.sin(a);y=ay*math.cos(a)-ax*math.sin(a)
    x,z=x*math.cos(tilt)+az*math.sin(tilt),az*math.cos(tilt)-x*math.sin(tilt)
    v=[pt(*(np.array(p)+np.array([s,t,u])*size/2@np.array([x,y,z]))) for u in [-1,1] for s,t in [(-1,-1),(1,-1),(1,1),(-1,1)]]
    faces=[(0,3,2,1),(4,5,6,7)]+[(i,(i+1)%4,4+(i+1)%4,4+i) for i in range(4)]
    add(key,v,[(a,b,c0) for a,b,c0,d in faces]+[(a,c0,d) for a,b,c0,d in faces],c)
def wall(x1,x2,y1,y2,z1,z2,c=steel,key='Drift'):
    box(key,[(x1+x2)/2,(y1+y2)/2,(z1+z2)/2],[max(.16,x2-x1),max(.16,y2-y1),max(.10,z2-z1)],c)
# Smooth walking surfaces under the refitted tunnel kit.
for x,X in [(-322,-319),(-319,-318),(-318,-317),(-317,-294)]:
    wall(x,X,-3.21,3.21,-.19,-.015,steel,'Walk')
wall(-307.2,-298.9,-9,-3,-.21,-.03,steel,'Walk')
wall(-294,-216,-5,5.7,-.18,-.02,steel,'Walk')
for x in [-292,-220]:
    wall(max(-294,x-5),min(-216,x+5),5.7,14.2,-.18,-.02,steel,'Walk')
for x in range(-293,-216,2):
    box('Trim',(x,3.1,.025),(.23,4.8,.05),black)
for y in [1.06,2.14,4.06,5.14]:wall(-291,-221,y,y,0,.11,'788493','Trim')
for x,s in [(-291,-1),(-221,1)]:
    for r in [.96,2.04]:
        for a in np.linspace(-math.pi/2,math.pi/2,24):
            box('Trim',(x+s*math.cos(a)*r,3.1+math.sin(a)*r,.075),(.17,.32,.11),'788493',s*math.degrees(a))
for y in [-4.8,-1.0]:box('Trim',(-256,y,2),(.46,.35,4),blue)
box('Trim',(-256,-2.9,3.9),(.55,4,.21),blue)
# Catmull-Rom tube with a widened service bay and an open end on D1.
controls=np.array(next(z for z in tunnel['zones'] if z['id']=='ORGANIC_BYPASS')['spline_control_points_m'])


def curve(u):
    i=min(int(u),4);t=u-i
    a,b,c,d=controls[np.clip([i-1,i,i+1,i+2],0,5)]
    return .5*(2*b+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t**3)
path=[curve(t) for t in np.linspace(0,5,91)]
for i,p in enumerate(path):
    dx,dy,_=path[min(90,i+1)]-path[max(0,i-1)]
    n=np.array([-dy,dx,0])/math.hypot(dx,dy)
    if i==0:n=np.array([0,1,0])
    row=[pt(*(p+n*a+[0,0,-.04])) for a in [-2.74,2.74]]
    if i:add('Walk',prev+row,[[0,2,3],[0,3,1]],stone)
    prev=row
box('Drift',(-116.5,-34.6,-4.4),(1.2,3,1.2),stone,-14)
wall(-119,-114,-39,-33,-5.24,-5)
wall(-113,-107,-31,-27,-5.24,-5)
# Twelve treads over a continuous motor and character ramp.
def ramp(a,b,w,count):
    a=np.array(a);b=np.array(b)
    d=b-a;angle=math.degrees(math.atan2(d[1],d[0]))
    L=np.linalg.norm(d[:2])
    box('Walk',(a+b)/2-[0,0,.08],(np.linalg.norm(d)+.15,w,.16),steel,angle,math.atan2(d[2],L))
    for i in range(count):
        p=a+d*(i+.5)/count
        box('Trim',p-[0,0,.14],(L/count+.015,w,.27),steel if i%4 else '77533a',angle)
        for s in [-1,1]:
            box('Trim',p+np.array([-d[1],d[0],0])/L*w*.48*s,(L/count,.1,.11),gold,angle)
ramp((-110,-28,-5),(-115,-13.8,0),5.2,12)
wall(-148,-110,-14.5,14,-.34,0,'39241b')
wall(-132,-120,14,22,-.34,-.07)
for y in range(-10,11,4):
    box('Trim',(-132,y,.033),(28,2.9,.06),'57361e')
    for x in range(-144,-119,2):box('Trim',(x,y,.18),(.34,.95,.39),'34481e')
# Raised spectator bank flanks an uninterrupted central and outer access aisle.
for s in [-1,1]:
    ramp((-112,s*6.5,0),(-100,s*6.5,4.5),9,18)
    box('Drift',(-98.25,s*6.5,4.35),(3.6,9,.3))
    for y in [2.5,7.5]:box('Trim',(-98.8,s*y,5.2),(.4,.46,1.4),black)
wall(-113,-109,-13,13,-.25,0)
wall(-114,-88,-2.1,2.1,-.24,0)
wall(-111,-89,-11.6,11.6,-.38,-.018)
for s in [-1,1]:
    box('Trim',(-96.56,s*6.5,5.2),(.09,9,.11),blue)
    for y in (2.1,6.5,10.9):
        box('Drift',(-96.56,s*y,4.85),(.11,.13,.87),steel)
# Physical lift void, lined shaft, and waiting room; the existing boss hall meets the west wall.
for x,X,y,Y in [(.2,6.45,-6,6),(6.45,12,-6,-2.6),(6.45,12,2.6,6),(11.55,17,-6,6)]:
    wall(x,X,y,Y,-5.29,-5)
for z in [-5,-37]:
    for y in [-2.05,2.05]:box('Drift',(6.36,y,z+2.05),(.24,1.35,4.1),steel)
    box('Drift',(6.36,0,z+3.65),(.32,3,1),steel)
wall(6.24,6.48,-2.6,2.6,-33,-5.27)
wall(11.55,11.85,-2.72,2.72,-37.3,-.9)
for y in [-2.65,2.65]:wall(6.25,11.85,y,y,-37.3,-.9)
wall(6.25,11.85,-2.72,2.72,-1.05,-.8)
wall(-4,6.52,-4.1,4.1,-37.3,-37)
wall(-4,6.42,-4.1,4.1,-32.1,-31.84)
for s in [-1,1]:
    box('Drift',(1.2,4*s,-34.5),(10.5,.23,5),steel)
    box('Drift',(-3.95,3*s,-34.5),(.26,2,5),steel)
    box('Drift',(6.32,3.4*s,-34.5),(.24,1.53,5),steel)
    box('Trim',(1,3.8*s,-33.4),(9,.14,.19),blue)
box('Drift',(-3.95,0,-32.5),(.28,4,1),black)
# Smooth source walk surface, minus the eight lift triangles.
v=[];f=[]
for line in open(src/'WalkSurface.obj'):
    if line.startswith('v '):v.append(ue(list(map(float,line.split()[1:]))))
    if line.startswith('f '):f.append([int(i)-1 for i in line.split()[1:]][::-1])
v=np.array(v);f=np.array(f)
add('Walk',v,f[~np.any(np.linalg.norm(v[f]-[9,0,-5],axis=2)<.01,axis=1)],steel)
for file in ['Mine.glb','CavernClosure.glb']:
    for name,v,f,c in read(file):
        if name.startswith(('Initial.','Hostile.')) or len(v)==4:continue
        k=name.split('.')[0]
        if k in ('Wall','Roof','Geology'):
            # The authored outer rock shell exceeds the planet. Clip the backdrop, not playable platforms.
            r=np.linalg.norm(v-center,axis=1)
            v=center+(v-center)*np.minimum(1,279/r)[:,None]
            q=v[f].mean(1)
            f=f[~((q[:,0]<-117)&(abs(q[:,1])<48)&(q[:,2]<8))]
            k='Cavern'
        elif k=='HubAndLift':
            # Both old static cabins are replaced by the overlook and movable lift.
            continue
        elif k in ('Route','Plant'):k='District'+name[-1]
        elif k=='Reader' and name.endswith('Glass'):continue
        else:k='Concourse'
        # Remove supports penetrating the retained cathedral or the shaft.
        q=v[f].mean(1)
        cut=(q[:,2]<-7)&(q[:,2]>-41)&(abs(q[:,1])<25)&(q[:,0]<12)&(q[:,0]>-59)
        # Cut out the original D1 back wall and rail where the new throat and stair meet.
        if k=='DistrictD':
            a,b=v[f].min(1),v[f].max(1)
            mask=(b[:,2]>-4.84)&(a[:,2]<.8)
            cut|=mask&(((a[:,0]<-114)&(b[:,0]>-133)&(a[:,1]<-31.4)&(b[:,1]>-40))|
                       ((a[:,0]<-107)&(b[:,0]>-116)&(a[:,1]<-23)&(b[:,1]>-30)))
        # The patrol/reinforcement lids are 53 cm tall. Recess each into its deck.
        for x,y,z in [(-5,25,-5),(-5,-25,-5),(-68,-114.6,-13),(-66,116.6,-16)]:
            inside=(abs(v[:,0]-x)<3.3)&(abs(v[:,1]-y)<3.3)&(v[:,2]<z+.6)&(v[:,2]>z+.05)
            v[inside,2]=z+.04
        # Suspension cables through the A approach have no usable clearance.
        if k=='DistrictA':
            # Clear the full crossing span, including the angled hangers over upper ramps.
            cut|=(np.ptp(v[f,2],axis=1)>35)&(v[f,2].max(1)>80)
        f=f[~cut]
        if k=='Concourse':
            # Use the smooth collision deck under decorative tread strips on the control approaches.
            middle=v[f].mean(1)
            detail=np.zeros(len(f),dtype=bool)
            for side in data('access')['sides']:
                line=np.array([ue(a) for a in side['accessFromLift']])
                for a,b in zip(line,line[1:]):
                    if a[2]==b[2]:continue
                    d=b-a
                    t=np.clip(((middle-a)@d)/(d@d),0,1)
                    detail|=(np.linalg.norm(middle-a-t[:,None]*d,axis=1)<2.8)&(np.ptp(v[f,2],axis=1)<12)
            ids,idx=np.unique(f[detail].flatten(),return_inverse=True)
            add('Trim',v[ids],idx.reshape(-1,3),c[ids])
            f=f[~detail]
        add(k,v,f,c)
# Segmented freight worms share a silhouette. Calm worms close their mouth and reveal the eyes.
def orb(tag,pos,r,color):
    a,b=12,9
    verts=[np.array(pos)+r*np.array([math.cos(t)*math.cos(w),math.sin(t)*math.cos(w),math.sin(w)])
           for w in np.linspace(-math.pi/2,math.pi/2,b) for t in np.linspace(0,math.tau,a,endpoint=False)]
    faces=[]
    for j in range(b-1):
        for i in range(a):
            l=j*a+i;m=j*a+(i+1)%a
            faces.extend([(l,m,m+a),(l,m+a,l+a)])
    add(tag,verts,faces,color)
for tag in ['Agitated','Docile']:
    calm=tag=='Docile'
    for j in range(5):
        orb(tag,(.33-.205*j,0,.06-.043*j),np.array([.25,.29,.33])*(1-.086*j),
            ('c88155' if j%2 else 'f8a875') if calm else ('b40905' if j%2 else 'ef2410'))
    orb(tag,(.562,0,.015),np.array([.045,.125 if calm else .197,.024 if calm else .24]),'090305')
    if calm:
        for s in [-1,1]:
            orb(tag,(.512,.142*s,.19),np.array([.08,.077,.103]),'151521')
            orb(tag,(.586,.144*s,.213),np.array([.02,.03,.029]),'ffffff')
save()
rail=[]
for i in range(2):
    s=1-2*i
    rail.extend([[-256+s*x,3.1+1.5*s,.43] for x in np.linspace(-35,35,36)])
    rail.extend([[-256+s*(35+1.5*math.sin(t)),3.1+1.5*s*math.cos(t),.43] for t in np.linspace(0,math.pi,13)[1:-1]])
cfg=dict(origin=offset.tolist(),axes=end.tolist(),rail=rail,bypass=[x.tolist() for x in path],poses={})
for x in list(range(-322,-155))+[-118.5,-116.5]:
    cfg['poses'][str(x)]=pose(x,0,0)
(out/'layout.json').write_text(json.dumps(cfg))

