"""Run with Python, then Blender in background. Local metres, +X into the mine."""
from pathlib import Path
import json,math,struct,sys
import numpy as np
root=Path(__file__).resolve().parents[2]
out=root/'Saved/Noctis'
out.mkdir(exist_ok=True)
sys.path.insert(0,str(Path(__file__).parent))
maze='--maze' in sys.argv
terrain_only='--terrain' in sys.argv or maze
terrain_parts={'Trim','Walk','Drift','Concourse','DistrictD'}
if maze:
    import noctis_maze as maze_pass
    terrain_parts=set(maze_pass.parts)
facilities='--reclaim-facilities' in sys.argv
hub_parts=set('Reclaim Detail Signal RHBay RHDoser RHDoserLight RHPort RHPortLight RHSeal RHSwarm RHSwarmLight RHRatioLight RHNursery RHNurseryLight RHGlass RHComposter RHComposterLight RHReturn RHReturnLight RHFanLight RHPush RHTrack RHSingle RHWide RHTwin RHGiant'.split())
if facilities:
    terrain_only=True
    terrain_parts=hub_parts
elif '--reclaim' in sys.argv:
    terrain_only=True
    terrain_parts=hub_parts|{'Walk','DeckGlass','Viewport','Fertilizer'}
if '--rail' in sys.argv:
    sys.path.insert(0,str(Path(__file__).parent))
    from noctis_rail import pieces
    terrain_only=True
    terrain_parts={'Trim',*pieces}
if 'bpy' in sys.modules:
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for file in out.glob('SM_NM_*.npz'):
        if terrain_only and file.stem[6:] not in terrain_parts:continue
        if '--corridor' in sys.argv and file.stem not in ['SM_NM_Trim','SM_NM_Drift','SM_NM_Walk']:continue
        d=np.load(file)
        mesh=bpy.data.meshes.new(file.stem)
        mesh.from_pydata((d['v']*[1,-1,1]).tolist(),[],d['f'][:,::-1].tolist())
        mesh.update()
        if maze and file.stem[6:] not in maze_pass.apron:
            tint=maze_pass.uv_materials(bpy,mesh,d,file.stem[6:])
        elif file.stem.startswith(('SM_NM_Rail','SM_NM_RH')) or file.stem[6:] in {'Trim','Detail','Reclaim','Signal','DeckGlass','Walk','Fertilizer'}:
            # Planar projection per triangle preserves a valid tangent basis on vertical faces.
            tri=(d['v']*[1,-1,1])[d['f'][:,::-1]]
            normal=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
            dim=np.argmax(abs(normal),axis=1)
            uv=np.stack([np.take_along_axis(tri,((dim+i)%3)[:,None,None],axis=2)[:,:,0] for i in (1,2)],axis=2)
            if file.stem=='SM_NM_Walk':
                # Very short stair and bevel edges lose precision in half-float
                # world UVs. The collision deck uses only vertex colour.
                uv[:]=[[0,0],[1,0],[0,1]]
            layer=mesh.uv_layers.new(name='UVMap')
            layer.data.foreach_set('uv',np.ascontiguousarray(uv,dtype=np.float32).ravel())
        col=mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT')
        col.data.foreach_set('color',np.ascontiguousarray(tint if maze and file.stem[6:] not in maze_pass.apron else d['c'],dtype=np.float32).reshape(-1))
        obj=bpy.data.objects.new(file.stem,mesh)
        bpy.context.scene.collection.objects.link(obj)
        obj.select_set(True)
        bpy.context.view_layer.objects.active=obj
        boxes=[]
        if file.stem=='SM_NM_RHBay':
            # One simple collision box per watertight slab, never hull the opening.
            for i,points in enumerate(d['v'].reshape(-1,8,3)):
                lo,hi=points.min(0),points.max(0)
                bpy.ops.mesh.primitive_cube_add(size=1,location=(lo+hi)*[.5,-.5,.5])
                hit=bpy.context.object
                hit.dimensions=hi-lo
                hit.name='UBX_'+file.stem+'_%02d'%i
                boxes.append(hit)
            for selected in [obj,*boxes]:selected.select_set(True)
            bpy.context.view_layer.objects.active=obj
        bpy.ops.export_scene.fbx(filepath=str(file.with_suffix('.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR',use_tspace=maze and file.stem[6:] not in maze_pass.apron)
        for item in [obj,*boxes]:bpy.data.objects.remove(item,do_unlink=True)
    sys.exit(0)

src=next((root/'Docs/Mars/Noctis').glob('*/mesh/Mine.glb')).parent
data=lambda key:json.loads((src.parent/'data'/(key+'.json')).read_text(encoding='utf8'))
tunnel=json.loads((root/'Docs/Mars/bmtoNoctis/data/tunnel_geometry.json').read_text(encoding='utf8'))
zones={z['id']:z for z in tunnel['zones']}
terrain=data('terrain')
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
def fit_cavern(v):
    # The lowest terrain is ~276 m from the center. Compress the outer
    # layers in depth order so geology and walls never share a single cap.
    delta=v-center
    r=np.linalg.norm(delta,axis=1)
    assert r.max()<410.
    radius=np.interp(r,[0.,268.,279.,410.],[0.,268.,271.,274.5])
    return center+delta*(radius/np.maximum(r,1e-8))[:,None]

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
        if terrain_only and k not in terrain_parts:continue
        i=0;faces=[]
        for v,f,c in items:
            faces.append(f+i);i+=len(v)
        v=np.vstack([v for v,f,c in items])
        print(k,i,len(np.vstack(faces)),np.round(np.linalg.norm(v-center,axis=1).max(),2))
        np.savez(out/('SM_NM_'+k+'.npz'),v=v,f=np.vstack(faces),c=np.vstack([c for v,f,c in items]))
stone='332320';steel='283340';black='0a0d13';gold='ef6514';blue='0b79b8';mint='09d869'
def deck_point(key):
    # The rear of the flat room overlaps the curved approach in X only.
    if key.startswith('RH') or key in ('Reclaim','Detail','Signal','DeckGlass','Viewport','Touch','Fertilizer'):
        return lambda x,y,z: np.array([x,y,z])
    return pt
def box(key,p,size,c=steel,yaw=0,tilt=0):
    point=deck_point(key)
    ax,ay,az=np.eye(3)
    a=math.radians(yaw)
    x=ax*math.cos(a)+ay*math.sin(a);y=ay*math.cos(a)-ax*math.sin(a)
    x,z=x*math.cos(tilt)+az*math.sin(tilt),az*math.cos(tilt)-x*math.sin(tilt)
    v=[point(*(np.array(p)+np.array([s,t,u])*size/2@np.array([x,y,z]))) for u in [-1,1] for s,t in [(-1,-1),(1,-1),(1,1),(-1,1)]]
    faces=[(0,3,2,1),(4,5,6,7)]+[(i,(i+1)%4,4+(i+1)%4,4+i) for i in range(4)]
    add(key,v,[(a,b,c0) for a,b,c0,d in faces]+[(a,c0,d) for a,b,c0,d in faces],c)
def wall(x1,x2,y1,y2,z1,z2,c=steel,key='Drift'):
    box(key,[(x1+x2)/2,(y1+y2)/2,(z1+z2)/2],[max(.16,x2-x1),max(.16,y2-y1),max(.10,z2-z1)],c)
# A continuous, closed subfloor behind the original textured liners. Each
# section is transformed in its own deck frame, including both ends of a bend.
def sweep(key,rows,depth,color):
    rows=np.asarray(rows)
    v=np.array([pt(*(p-[0,0,d])) for row in rows for d in (0,depth) for p in row])
    faces=[]
    def quad(a,b,c,d):
        faces.extend(((a,b,c),(a,c,d)))
    for j in range(0,len(v)-4,4):
        for a,b in [(0,1),(1,3),(3,2),(2,0)]:
            quad(j+a,j+4+a,j+4+b,j+b)
    quad(0,1,3,2)
    j=len(v)-4
    quad(j,j+2,j+3,j+1)
    add(key,v,faces,color)

def foundation(x,X,y,Y,z=-.045):
    xs=[x,*[a for a in (-322,-319,-318.5,-318,-317.5,-317) if x<a<X],X]
    sweep('Drift',[[[a,y,z],[a,Y,z]] for a in xs],.38,steel)

foundation(-322.24,-294,-3.36,3.36)
foundation(-317,-299,-19.6,-3.2,-.12)
foundation(-300,-282,-17.8,-8.8,-.22)
foundation(-294,-215.85,-5.22,5.85)
for pad in ('start_pad','end_pad'):
    desc=zones['SEG_B'][pad]
    x,y,_=desc['center_m']
    w,h=desc['size_m']
    foundation(x-w/2-.09,x+w/2+.09,y-h/2-.32,y+h/2+.16)
# Seal the lateral gaps where the narrower gallery meets the rail hall.
for y,Y in [(-5.3,-3.2),(3.2,5.7)]:
    wall(-294.19,-294,y,Y,-.35,3.75)
for y in (-3.33,3.33):
    for a,b in ([(-322,-319),(-319,-318),(-318,-317),(-317,-307.35),(-298.7,-294)]
                if y<0 else [(-322,-319),(-319,-318),(-318,-317),(-317,-294)]):
        wall(a,b,y-.1,y+.1,-.3,3.75,stone)
wall(-294,-219,-5.22,-5.02,-.35,3.7)
wall(-297,-294,5.55,5.74,-.35,3.7)
wall(-216,-215.8,.1,5.72,-.35,3.7)
wall(-216,-215,5.55,5.74,-.35,3.7)
# Contain the refuge and the soil neck behind the existing shell.
wall(-317,-316.82,-19.7,-3.2,-.45,4,stone)
wall(-317,-298.95,-19.7,-19.5,-.45,4,stone)
for y,Y in [(-19.6,-17.65),(-8.95,-3.2)]:
    wall(-299.17,-298.99,y,Y,-.45,4,stone)
for y in (-17.8,-8.92):
    wall(-299.2,-282,y,y+.16,-.5,3.9,stone)
wall(-287,-225,5.7,5.9,-.35,3.7)
for x in (-297,-225):
    wall(x,x+10,14.2,14.4,-.35,3.7)
    for edge in (x,x+10):
        wall(edge-.09,edge+.09,5.7,14.2,-.35,3.7)
from noctis_rail import build_rail, rail_path
build_rail(add)
# Catmull-Rom tube with a widened service bay and an open end on D1.
bypass=zones['ORGANIC_BYPASS']
controls=np.array(bypass['spline_control_points_m'])
def curve(u):
    i=min(int(u),4);t=u-i
    a,b,c,d=controls[np.clip([i-1,i,i+1,i+2],0,5)]
    return .5*(2*b+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t**3)
path=[curve(t) for t in np.linspace(0,5,91)]
# Same centreline and service bay as refit_noctis_tunnels. Carry the
# structural floor past both rock walls and return it up behind the lining.
distance=np.r_[0,np.linalg.norm(np.diff(path,axis=0),axis=1).cumsum()]
profile=bypass['width_profile_m']
half=profile['base']/2
peak=profile['ai_passing_bay_peak_at_u034']/2
widths=half+(peak-half)*np.exp(-((distance-distance[36])/11)**2)
rows=[];sides={-1:[],1:[]}
for i,p in enumerate(path):
    dx,dy,_=path[min(len(path)-1,i+1)]-path[max(0,i-1)]
    n=np.array([-dy,dx,0])/math.hypot(dx,dy)
    w=widths[i]+.38
    rows.append([p+s*n*w-[0,0,.045] for s in (-1,1)])
    for s in sides:
        sides[s].append([p+s*n*(w+b)+[0,0,3.95] for b in (-.22,.12)])
sweep('Drift',rows,.46,stone)
for strip in sides.values():
    sweep('Drift',strip,4.28,stone)
# The oblique first section straddles the straight haulage line. Fill both
# corners without pinching off the player's turn into the bypass.
foundation(-219,-212.5,-7.0,.25,-.09)
wall(-219,-218.82,-7.1,-5,-.3,3.8,stone)
wall(-216,-212.4,.1,.32,-.3,3.8,stone)
wall(-213.1,-212.85,-.82,.2,-.32,3.8,stone)
d1=zones['D1_PLATFORM_AND_STAIRS']
if not maze:box('Drift',(-116.5,-34.6,-4.4),(1.2,3,1.2),stone,-14)
wall(-119.1,-116.6,-40.1,-31.9,-5.5,-5.015,stone)
wall(-113,-107,-29.4,-26.95,-5.44,-5.014)
# Twelve treads over a continuous motor and character ramp.
def ramp(a,b,w,count):
    a=np.array(a);b=np.array(b)
    d=b-a;angle=math.degrees(math.atan2(d[1],d[0]))
    L=np.linalg.norm(d[:2])
    side=np.array([-d[1],d[0],0])/L*w/2
    # Keep the standing area on each broad tread level. Bevel the risers
    # within the character's slope limit, including the two half risers.
    rows=[a]
    for i in range(count):
        p=a+d*(i+.5)/count
        flat=d.copy()
        flat[2]=0
        flat*=max(0.,1-abs(d[2])/L*1.35)/(2*count)
        rows.extend((p-flat,p+flat))
    sweep('Walk',[[p-side,p+side] for p in [*rows,b]],.35,steel)
    for i in range(count):
        p=a+d*(i+.5)/count
        box('Trim',p-[0,0,.285],(L/count+.015,w,.57),steel if i%4 else '77533a',angle)
        if maze:continue
        for s in [-1,1]:
            box('Trim',p+np.array([-d[1],d[0],0])/L*w*.48*s,(L/count,.1,.11),gold,angle)
stair=d1['staircase']
ramp(stair['start_m'],stair['end_m'],stair['width_m'],stair['steps'])
# Meet the inclined stair along its actual oblique top edge.
tip=np.array(stair['end_m'])
dx,dy,_=tip-stair['start_m']
lateral=np.array([-dy,dx,0])*stair['width_m']/(2*math.hypot(dx,dy))
sweep('Drift',[[tip-lateral,tip+lateral],[[-112.3,-12.35,0],[-117.7,-12.35,0]]],.55,'39241b')
wall(-148,-111.085,-12.35,14,-.55,0,'39241b')
wall(-148,-117.7,-14.5,-12.35,-.55,0,'39241b')
wall(-111.92 if maze else -112.3,-111.085,-14.5,-12.35,-.55,0,'39241b')
wall(-132,-120,14,22,-.34,-.07)
sys.path.insert(0,str(Path(__file__).parent))
from noctis_reclaim import build_hub
pads=build_hub(add,box,sweep,data,external_rails=not (maze or facilities))
if facilities:
    assert hub_parts<=parts.keys(),hub_parts-parts.keys()
    save()
    sys.exit(0)
if not maze:(out/'reclaim.json').write_text(json.dumps(pads))

# Keep 25 mm running clearance on all sides of the 5.13 x 5.15 m cabin.
shaft_x,shaft_y=2.59,2.60
front,back=9-shaft_x,9+shaft_x
def deck_ring(name,color):
    item=next(t for t in terrain['surfaces'] if t['id']==name)
    poly=np.array([ue(p) for p in item['polygon']])
    origin=np.array(ue(item['center']))
    if name=='LIFT':
        # Insert a new vertex wherever a ray to a corner of the car hits
        # the rim. Opposing rings then share exactly the same corner rays.
        extra=[]
        for x in (front,back):
            for y in (-shaft_y,shaft_y):
                ray=np.array([x,y])-origin[:2]
                for a,b in zip(poly,np.roll(poly,-1,axis=0)):
                    m=np.column_stack([ray,(a-b)[:2]])
                    if abs(np.linalg.det(m))<1e-9:continue
                    r,t=np.linalg.solve(m,(a-origin)[:2])
                    if r>0 and 0<t<1:extra.append(a+t*(b-a))
        poly=np.vstack([poly,extra])
    delta=poly-origin
    order=np.argsort(np.arctan2(delta[:,1],delta[:,0]))
    poly=poly[order]
    for a,b in zip(poly,np.roll(poly,-1,axis=0)):
        if name=='H':
            add('Drift',[origin,a,b],[[0,1,2]],color)
        else:
            def inner(p):
                d=p-origin
                return origin+d/max(abs(d[0])/shaft_x,abs(d[1])/shaft_y)
            sweep('Drift',[[a,inner(a)],[b,inner(b)]],.42,color)
        for h,H,c in [(.0,.34,color),(.34,.51,'83cdb2'),(.51,1.55,steel)] if name=='H' else []:
            add('Drift',[p-[0,0,z] for z in (h,H) for p in (a,b)],[[0,2,3],[0,3,1]],c)
        if name=='H':
            add('Drift',np.array([origin,b,a])-[0,0,1.55],[[0,1,2]],steel)
deck_ring('H','202832')
deck_ring('LIFT',steel)
# Both landings and lintels stop at the same edge as the shaft liner.
for z in [-5,-37]:
    for y in [-2.05,2.05]:box('Drift',(front-.12,y,z+2.05),(.24,1.35,4.1),steel)
    box('Drift',(front-.16,0,z+3.65),(.32,3,1),steel)
wall(front-.24,front,-shaft_y,shaft_y,-33,-5.27)
wall(back,11.85,-2.72,2.72,-37.3,-.9)
for s in (-1,1):
    y=s*(shaft_y+.08)
    wall(6.25,11.85,y-.08,y+.08,-37.3,-.9)
wall(6.25,11.85,-2.72,2.72,-1.05,-.8)
wall(-4,front,-4.1,4.1,-37.3,-37)
wall(-4,front,-4.1,4.1,-32.1,-31.84)
for s in [-1,1]:
    box('Drift',(1.2,4*s,-34.5),(10.5,.23,5),steel)
    box('Drift',(-3.95,3*s,-34.5),(.26,2,5),steel)
    box('Drift',(6.32,3.4*s,-34.5),(.24,1.53,5),steel)
    box('Trim',(1,3.8*s,-33.4),(9,.14,.19),blue)
box('Drift',(-3.95,0,-32.5),(.28,4,1),black)
# H and LIFT have matching solid decks. Use the supplied walk surface elsewhere.
v=[];f=[];groups=[]
for line in open(src/'WalkSurface.obj'):
    if line.startswith('v '):v.append(ue(list(map(float,line.split()[1:]))))
    if line.startswith('g '):group=line.split()[1]
    if line.startswith('f '):
        groups.append(group)
        f.append([int(i)-1 for i in line.split()[1:]][::-1])
v=np.array(v);f=np.array(f)
groups=np.array(groups)
if maze:
    add('Walk',v,f[np.char.startswith(groups,'Hall_')],steel)
    network=maze_pass.Network(terrain,data('factories'),stair,add,box,sweep)
    network.generate()
else:add('Walk',v,f[~np.isin(groups,['Deck_LIFT','Deck_H'])],steel)
# The CROSS-to-lift connector was part of the removed static cabin group.
bridge=next(e for e in terrain['sockets'] if e['role']=='lift')
for tri in ([] if maze else v[f[groups==bridge['id']]]):
    add('Drift',np.vstack([tri,tri-[0,0,.32]]),
        [[0,1,2],[5,4,3],[0,3,4],[0,4,1],[1,4,5],[1,5,2],[2,5,3],[2,3,0]],steel)
if '--reclaim' in sys.argv:
    save()
    sys.exit(0)
for file in ['Mine.glb','CavernClosure.glb']:
    for name,v,f,c in read(file):
        if name.startswith(('Initial.','Hostile.')) or len(v)==4:continue
        k=name.split('.')[0]
        if k in ('Wall','Roof','Geology'):
            # Keep the existing tunnel cut in its original reference frame.
            r=np.linalg.norm(v-center,axis=1)
            original=v
            v=center+(v-center)*np.minimum(1,279/r)[:,None]
            q=v[f].mean(1)
            f=f[~((q[:,0]<-117)&(abs(q[:,1])<48)&(q[:,2]<8))]
            k='Cavern'
        elif k=='HubAndLift':
            # Decks and lift connector are reconstructed from the terrain registry.
            continue
        elif k in ('Route','Plant'):k='District'+name[-1]
        elif k=='Reader' and name.endswith('Glass'):continue
        else:k='Concourse'
        # Remove supports penetrating the retained cathedral or the shaft.
        q=v[f].mean(1)
        cut=(q[:,2]<(-12.8 if k=='Concourse' else -7))&(q[:,2]>-41)&(abs(q[:,1])<25)&(q[:,0]<12)&(q[:,0]>-59)
        # Cut out the original D1 back wall and rail where the new throat and stair meet.
        if maze and name.startswith(('Route.','Plant.','Walkways','Patrol')):
            cut|=network.legacy(name,v,f,c)
        if k=='DistrictD':
            a,b=v[f].min(1),v[f].max(1)
            mask=(b[:,2]>-4.84)&(a[:,2]<.8)
            cut|=mask&(((a[:,0]<-114)&(b[:,0]>-133)&(a[:,1]<-31.4)&(b[:,1]>-40))|
                       ((q[:,0]<-107.65)&(q[:,0]>-116)&(q[:,1]<-26.8)&(q[:,1]>-30)&(q[:,2]>-4.85)))
            if not maze and name=='Route.D':
                # R029 and the reclamation stair fork on D1. Start the inner
                # handrails at the first post clear of both flights.
                link=next(e for e in terrain['sockets'] if e['id']=='R029')
                start,finish=(np.array(ue(link[key])) for key in ('hi','lo'))
                slope=(finish-start)/link['run']
                tangent=slope.copy()
                tangent[2]=0
                along=(v-start)@tangent
                across=(v-start)@np.cross([0,0,1],tangent)
                above=v[:,2]-start[2]-along*slope[2]
                rail=(across>2)&(across<2.29)&(above>-.5)&(above<1.6)
                short=rail&(along>-1.3)&(along<4.)
                cut|=short[f].all(1)&((above[f].max(1)>.20)|(above[f].max(1)<-.38))
                long=rail&(above>.4)&(abs(along)<.04)
                v[long]+=6.68*slope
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
        if k=='Cavern':
            v=fit_cavern(original)
            if maze and name=='Roof':
                network.roof(v,f,c)
                continue
        add(k,v,f,c)
if maze:network.inspect(parts,out)
save()
if terrain_only:sys.exit(0)
rail=rail_path()
cfg=dict(origin=offset.tolist(),axes=end.tolist(),rail=rail,bypass=[x.tolist() for x in path],poses={})
for x in list(range(-322,-155))+[-118.5,-116.5]:
    cfg['poses'][str(x)]=pose(x,0,0)
(out/'layout.json').write_text(json.dumps(cfg))

