"""Build the launch apron kit in Blender background mode. One joined mesh per prop, metres."""
import bpy, math, random, sys
from math import sin,cos,pi,tau,sqrt
from mathutils import Matrix, Vector
from pathlib import Path
out=Path(__file__).resolve().parents[2]/'SourceArt/FrontEnd/Spaceport'
out.mkdir(parents=True,exist_ok=True)
rng=random.Random(617)
rand=rng.uniform
verts=[]; faces=[]; ids=[]
W,D,M,G,C,A,O,B,H,F,K,L,S='Ivory Frame Alloy Glass Cyan Amber Paint Rubber Heat Flare Stone Lava Silver'.split()
def poly(v,f,m):
    start=len(verts)
    verts.extend(v)
    faces.extend(tuple(start+j for j in row) for row in f)
    ids.extend([m]*len(f))
strips={}
def link(rows,m,caps=True):
    n=len(rows[0])
    f=[(k+j,k+(j+1)%n,k+n+(j+1)%n,k+n+j) for k in range(0,(len(rows)-1)*n,n) for j in range(n)]
    # Unwrap a connected sweep by distance along and around it. Per-face
    # projections would repeat the same narrow strip at every longitude.
    u=[.13]
    ref=rows[len(rows)//2]
    for j in range(n):u.append(u[-1]+math.dist(ref[j],ref[(j+1)%n])*.25)
    v=.17
    for k,(a,b) in enumerate(zip(rows,rows[1:])):
        w=v+.25*sum(math.dist(i,j) for i,j in zip(a,b))/n
        for j in range(n):
            strips[len(faces)+k*n+j]=((u[j],w),(u[j+1],w),(u[j+1],v),(u[j],v))
        v=w
    if caps:f.extend([tuple(reversed(range(n))),tuple(range(n*(len(rows)-1),n*len(rows)))])
    poly(sum(rows,[]),f,m)
fxuv={}
def rounded(w,d,b,n=4):
    return [(x*(w-b)+b*cos((j+i/n)*pi/2),y*(d-b)+b*sin((j+i/n)*pi/2))
            for j,(x,y) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))) for i in range(n+1)]
def box(m,x,y,z,w,d,h,b=.0,rot=0,tilt=0):
    w*=.5;d*=.5;h*=.5
    b=min(b,w*.95,d*.95)
    shape=rounded(w,d,b,4 if b>.12 else 2) if b else [(-w,-d),(w,-d),(w,d),(-w,d)]
    T=Matrix.Rotation(rot,3,'Z')@Matrix.Rotation(tilt,3,'Y')
    link([[Vector((x,y,z))+T@Vector((u,v,t)) for u,v in shape] for t in [-h,h]],m)
def tube(m,a,b,r,r2=None,n=12):
    a,b=Vector(a),Vector(b)
    T=(b-a).to_track_quat('Z','Y').to_matrix()
    link([[p+T@Vector((R*cos(t*tau/n),R*sin(t*tau/n),0)) for t in range(n)] for p,R in [(a,r),(b,r if r2 is None else r2)]],m)
def cyl(m,z,h,r,r2=None,x=0,y=0,n=32):tube(m,(x,y,z),(x,y,z+h),r,r2,n)
def ring(m,z,r,w,h,x=0,y=0,start=0,end=tau,n=32):
    link([[(x+rr*cos(t),y+rr*sin(t),zz) for rr,zz in [(r-w/2,z),(r-w/2,z+h),(r+w/2,z+h),(r+w/2,z)]] for t in [start+(end-start)*i/n for i in range(n+1)]],m,end-start<tau)
def path(m,pts,r,n=8):
    for a,b in zip(pts,pts[1:]):tube(m,a,b,r,n=n)
def mast(x,y,z,h):
    for m,t,r in [(M,0,.047),(W,.34,.031),(D,.7,.013),(H,.98,.018)]:cyl(m,z+h*t,h*(1-t),h*r,x=x,y=y,n=8)
def decal(m,x,y,z,w,d,rot=0):
    poly([(x+a*cos(rot)-b*sin(rot),y+a*sin(rot)+b*cos(rot),z) for a,b in [(-w/2,-d/2),(w/2,-d/2),(w/2,d/2),(-w/2,d/2)]],[(0,1,2,3)],m)
def save(name,bevel=.02):
    if '--' in sys.argv and name not in sys.argv[sys.argv.index('--')+1:]:
        verts.clear();faces.clear();ids.clear();fxuv.clear();strips.clear()
        return
    me=bpy.data.meshes.new('SM_Port_'+name)
    # Unreal FBX import mirrors the lateral axis.
    # Keep the original level socket. Offset the whole rig (including the
    # inverse-transformed hose) when its hauling gear changes position.
    points=(Vector(v)+rig_offset for v in verts) if name=='Fueling' else verts
    me.from_pydata([(x,-y,z) for x,y,z in points],[],[tuple(reversed(f)) for f in faces])
    slots=['Service' if k in finish_index else k for k in ids] if name=='Fueling' else ids
    mats=list(dict.fromkeys(slots))
    for m in mats:me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
    for p,m in zip(me.polygons,slots):p.material_index=mats.index(m)
    me.update()
    ob=bpy.data.objects.new(me.name,me)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True);bpy.context.view_layer.objects.active=ob
    if bevel and name in ('Pad','Barrier'):
        mod=ob.modifiers.new('Fillets','BEVEL');mod.width=bevel;mod.segments=1;mod.limit_method='ANGLE';mod.angle_limit=.94;mod.use_clamp_overlap=False;mod.harden_normals=True
        bpy.ops.object.modifier_apply(modifier=mod.name)
        ob.modifiers.new('Normals','WEIGHTED_NORMAL')
    # Planar per-face coordinates provide a stable tangent basis even on narrow trims.
    me=ob.data
    me.update()
    curved=name in ('Aftershock','Playa','RivenCrust','BrokenCoil','Fueling','Terminal','Spire','Pavilion','Hangar','TornHall','AirTerminal','BrokenBay','FracturedDrum','SouthHall','BentSpire','Wreck','Breach','Tanker','Orb','Pad','Beacon')
    if curved:
        me.polygons.foreach_set('use_smooth',[True]*len(me.polygons))
        me.set_sharp_from_angle(angle=math.radians(38))
    uv=me.uv_layers.new(name='Surface')
    for face in me.polygons:
        q=face.normal.to_track_quat('Z','Y').inverted()
        for i in face.loop_indices:
            v=q@me.vertices[me.loops[i].vertex_index].co
            if name=='Aftershock' and ids[face.index]=='Express':
                # Preserve a non-degenerate tangent basis within each paint bin.
                code=fxuv[me.loops[i].vertex_index][0]
                a=tau*(i-face.loop_start)/len(face.loop_indices)
                uv.data[i].uv=(code+.34+.29*cos(a),.5+.45*sin(a))
            elif name=='RivenCrust':
                # Stone uses world-space relief. Give each wedge an independent
                # tangent chart so neighbouring split faces cannot cancel.
                idx=face.index
                u,t=((0,0),(1,0),(0,1))[i-face.loop_start]
                uv.data[i].uv=(u+(idx%29)/32,t+((idx//29)%31)/32)
            elif name=='Aftershock' and len(face.loop_indices)==3:
                uv.data[i].uv=((0,0),(1,0),(0,1))[i-face.loop_start]
            elif me.loops[i].vertex_index in fxuv:
                uv.data[i].uv=fxuv[me.loops[i].vertex_index]
            elif curved and name not in ('Playa','RivenCrust') and face.index in strips:
                uv.data[i].uv=strips[face.index][i-face.loop_start]
            elif name=='Ejecta':
                a,b=seeds[me.loops[i].vertex_index]
                uv.data[i].uv=(a,1-b)
            elif name=='Strike' and ids[face.index]=='Ash':
                uv.data[i].uv=((face.index%80+int(i-face.loop_start in (1,2)))/80,1-me.vertices[me.loops[i].vertex_index].co.z/38)
            else:uv.data[i].uv=(v.x*.25,v.y*.25)
    if name in ('Fueling','Tanker'):
        # UV1 indexes the paint finish and stores suspension influence.
        # Wheels and ship coupling stay fixed. Only the raised tail of the hose follows.
        rig=me.uv_layers.new(name='Suspension')
        for face in me.polygons:
            key=ids[face.index]
            for i in face.loop_indices:
                vi=me.loops[i].vertex_index
                influence=0.
                if name=='Fueling' and vi not in wheels:
                    if head_start<=vi<head_end:
                        influence=3. if vi>=optic_start else 4. if vi>=aerial_start else 2. if vi>=gimbal_start else 5.
                    elif vi<body_end:influence=1.
                    elif hose_start<=vi:
                        # Both hose ends are elevated. Gate by distance to the
                        # pump so the ship end cannot inherit the truck's roll.
                        delta=Vector(verts[vi])-inlet
                        if delta.length<3.:
                            t=max(0.,min(1.,(verts[vi][2]-.27)/.82))
                            influence=t*t*(3.-2.*t)
                rig.data[i].uv=(finish_index.get(key,0),1-influence)
        me.uv_layers.active_index=0
    me.calc_loop_triangles()
    print('PORT TRI',name,len(me.loop_triangles))
    bpy.ops.export_scene.fbx(filepath=str(out/(me.name+'.fbx')),use_selection=True,bake_anim=False,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',add_leaf_bones=False)
    verts.clear();faces.clear();ids.clear();fxuv.clear();strips.clear()
    bpy.data.objects.remove(ob,do_unlink=True)

exec(compile(Path(__file__).with_name('spaceport_architecture.py').read_text('utf8'),'spaceport_architecture.py','exec'))

# Service equipment
finish_index={m:i for i,m in enumerate((D,W,G,M,S,C,O,A,B))}
wheels=set()
def tank_mark(side):
    # Remap the two printed areas of the suit's UEC patch side by side.
    # Follow the barrel curvature and keep lettering upright on both sides.
    for x0,x1,l,t,r,b in [(-.38,.85,1083,65,1472,296),(.91,2.68,1146,300,1414,426)]:
        for j in range(8):
            for i,(u,v) in enumerate(((0,0),(1,0),(1,1),(0,1))):
                fxuv[len(verts)+i]=((l+(r-l)*u)/2048,1-(b+(t-b)*(j+v)/8)/1024)
            def pos(x,k):
                a=(k-4)*.122
                return (1.15+side*(x-1.15),side*.924*cos(a),1.92+.924*sin(a))
            poly([pos(x0,j),pos(x1,j),pos(x1,j+1),pos(x0,j+1)],[(3,2,1,0)],'UEC')
# A short, articulated two-wheel tug pulls a separate twin-axle fuel cart.
box(D,1.16,0,.80,4.02,1.8,.55,.16)
box(S,1.16,0,1.05,3.77,1.9,.14,.12)
for side in (-1,1):
    tube(D,(-1.48,side*.18,.76),(-.67,side*.68,.76),.125)
    tube(O,(-1.28,side*.30,.76),(-.98,side*.49,.76),.139)
    box(D,1.78,side*1.05,1.19,2.64,.53,.1,.04)
    box(O,1.76,side*1.317,1.19,.67,.04,.052)
cyl(M,.57,.4,.22,x=-1.36)
cyl(A,.97,.055,.14,x=-1.36)
hx=-2.54
def rotator(y,z,x,r,side):
    for i,(m,rad) in enumerate([(D,1.),(S,.76),(O,.57),(B,.39),(C,.23)]):
        a=y+side*i*.042
        tube(m,(x,a,z),(x,a+side*.051,z),rad*r,n=20)
def pod(levels):
    skin([[(hx+x,y,z) for x,y in rounded(w,d,b,6)] for z,w,d,b,m in levels],
         [m for z,w,d,b,m in levels[:-1]])
pod([(.38,.58,.53,.29,B),(.54,.90,.78,.44,D),(.91,.91,.81,.45,O),
     (1.02,.91,.81,.45,W),(1.41,.77,.72,.38,W),(1.5,.64,.57,.31,D),
     (1.56,.62,.55,.28,D)])
box(D,hx-.832,0,1.15,.134,.94,.42,.065)
for j in (-1,0,1):box(A,hx-.907,.211*j,1.15,.022,.112,.215,.008)
for side in (-1,1):
    start_wheel=len(verts)
    profile=[(.57,.54,B),(.61,.644,B),(.99,.644,B),(1.06,.59,B),(1.07,.464,S),
             (1.10,.413,D),(1.126,.295,O),(1.137,.265,M),(1.161,.176,D),(1.17,.10,C)]
    skin([[(hx+r*cos(i*tau/36),side*y,.644-side*r*sin(i*tau/36)) for i in range(36)]
          for y,r,m in profile],[m for y,r,m in profile[:-1]])
    for j in range(20):
        a=tau*j/20
        box(D,hx+.642*sin(a),.80*side,.644+.642*cos(a),.103,.32,.021,.009,tilt=a)
    wheels.update(range(start_wheel,len(verts)))
    # Paired elbow actuators and blunt tool jaws.
    shoulder=Vector((hx+.15,side*.76,1.52))
    elbow=Vector((hx+.48,side*1.17,1.08))
    wrist=Vector((hx-.24,side*1.33,.96))
    tube(M,shoulder,elbow,.14)
    tube(O,shoulder.lerp(elbow,.17),shoulder.lerp(elbow,.69),.184)
    tube(B,elbow,wrist,.132)
    tube(W,elbow.lerp(wrist,.22),elbow.lerp(wrist,.82),.192,.157)
    rotator(shoulder.y,shoulder.z,shoulder.x,.251,side)
    rotator(elbow.y,elbow.z,elbow.x,.185,side)
    for h in (-1,1):
        a=wrist+Vector((-.197,.011*side,h*.147))
        tube(D,wrist,a,.065,n=8)
        tube(M,a,a+Vector((-.151,0,-h*.045)),.059,n=8)
for z,r,h,m in [(1.55,.51,.12,M),(1.67,.47,.063,O),(1.733,.382,.18,B),(1.9,.344,.066,S)]:
    cyl(m,z,h,r,x=hx)
# Everything above the collar is one rigid sensor pod. The piston slides
# inside the stationary lower barrel, including at maximum retraction.
head_start=len(verts)
cyl(M,1.78,.84,.26,x=hx)
for z in (2.02,2.16,2.3,2.44):cyl(D,z,.042,.274,x=hx)
cyl(O,2.39,.1,.34,x=hx)
hz=3.05
pod([(2.39,.4,.61,.29,D),(2.45,.56,.83,.39,W),(2.57,.67,.99,.48,W),
     (3.36,.67,1.,.49,W),(3.55,.6,.91,.44,W),(3.65,.48,.74,.35,S),
     (3.68,.36,.59,.27,S)])
# Continuous bevel around the dark rounded visor and its double luminous pupils.
def mask(x,y,z,profile):
    skin([[(x-d,y-u,z+v) for u,v in rounded(w,h,b,7)] for d,w,h,b,m in profile],
         [m for d,w,h,b,m in profile[:-1]])
mask(hx,0,hz,[(.48,.93,.52,.36,O),(.63,.954,.53,.35,D),(.73,.904,.49,.31,B),
              (.782,.85,.434,.284,B),(.806,.72,.39,.24,B)])
for side in (-1,1):
    rotator(side*.952,hz,hx,.35,side)
    box(O,hx+.11,side*.686,3.49,.51,.136,.15,.052)
tube(D,(hx+.18,.62,3.59),(hx+.28,.74,4.09),.042)
tube(O,(hx+.26,.72,4.01),(hx+.30,.759,4.17),.092,.074)
tube(A,(hx+.3,.759,4.17),(hx+.31,.768,4.22),.075,.042)
eye_start=len(verts)
for side in (-1,1):
    mask(hx,side*.359,hz,[(.811,.164,.282,.15,G),(.834,.139,.25,.136,C),(.849,.121,.231,.118,C)])
    tube(C,(hx-.82,side*.359,hz),(hx-.854,side*.359,hz),.108,n=20)
head_end=len(verts)
# Aim partway between the coupler and the viewer.
for i in range(head_start,head_end):
    o=Vector((hx,0,hz))
    verts[i]=o+Matrix.Rotation(math.radians(-18),3,'Z')@(Vector(verts[i])-o)
profile=[(-.94,.57,M),(-.91,.69,M),(-.84,.79,M),(-.73,.87,W),(-.6,.91,W),(-.49,.91,O),(-.4,.91,W),(.48,.91,M),(.6,.91,W),(2.34,.91,M),(2.46,.91,W),(2.7,.91,W),(2.85,.88,W),(2.98,.8,W),(3.08,.68,M),(3.14,.53,M)]
skin([[(x,r*cos(i*tau/32),1.92+r*sin(i*tau/32)) for i in range(32)] for x,r,m in profile],[m for x,r,m in profile[:-1]])
for s in (-1,1):
    tank_mark(s)
    for x in (-.52,2.81):box(C,x,.934*s,1.94,.19,.055,.113)
    box(M,1.69,1.06*s,1.12,3.19,.5,.18,.06)
    start_wheel=len(verts)
    for x in [1.06,2.43]:
        profile=[(.78,.48,B),(.84,.54,B),(1.2,.54,B),(1.27,.49,B),(1.27,.35,M),(1.32,.31,D),(1.34,.15,O),(1.38,.13,D)]
        skin([[(x+r*cos(i*tau/24),s*y,.54-s*r*sin(i*tau/24)) for i in range(24)] for y,r,m in profile],[m for y,r,m in profile[:-1]])
    wheels.update(range(start_wheel,len(verts)))
    box(S,-.52,1.03*s,.77,1.04,.4,.52,.1)
    tube(B,(-.83,1.02*s,1.37),(-.05,1.02*s,1.37),.27,n=16)
# Menu-only fuelling harness. Build the socket on the fork armour in ship
# coordinates, then bring both ends into the truck frame for export.
body_end=len(verts)
def connect_fuel():
    global hose_start,rig_offset
    truck=Vector((-9.96,-9.2,0))
    vehicle=Matrix.Rotation(math.radians(156),3,'Z')
    rig_offset=vehicle.transposed()@(truck-Vector((-9.6,-11.6,0)))/.70
    hull=Matrix.Rotation(math.radians(-55),3,'Z')
    center=Vector((2.28,-6.46,2.08))
    k=len(verts)
    def collar(m,start,end,r,n=24):
        tube(m,(0,-start,0),(0,-end,0),r,n=n)
    box(D,0,0,0,1.05,.134,1.03,.055)
    for m,a,b,r,n in [(S,.04,.10,.483,8),(B,.096,.14,.429,24),(O,.14,.17,.373,24),
                      (D,.168,.25,.312,16),(B,.24,.32,.263,16),(S,.29,.48,.225,12),
                      (A,.37,.41,.237,24),(M,.48,.66,.192,12),(O,.66,.72,.186,16)]:
        collar(m,a,b,r,n)
    for i in range(8):
        a=i*tau/8
        tube(M,(.45*cos(a),-.09,.45*sin(a)),(.45*cos(a),-.13,.45*sin(a)),.027,n=6)
    for side in (-1,1):
        box(O,.244*side,-.465,0,.065,.42,.094,.028)
        box(S,.201*side,-.59,0,.15,.043,.07)
    # Raised lettering reads left to right when viewed along the inlet.
    box(D,-1.16,-.033,0,1.22,.117,.54,.041)
    box(A,-1.16,-.102,-.207,1.04,.024,.027)
    for i in range(4):
        bars=[(0,.15,.174,.041),(-.079,0,.041,.332),(.079,0,.041,.332),
              (0,-.15,.174,.041),(0,0,.174,.041)]
        for j in ((0,2,4),(1,2,3),(0,2,3,4),(2,3))[i]:
            x,z,w,h=bars[j]
            box(W,-.785-i*.25+x,-.108,.016+z,w,.022,h)
    for i in range(k,len(verts)):
        verts[i]=hull@(center+Vector(verts[i]))
    p=hull@(center+Vector((0,-.7,0)))
    q=truck+vehicle@inlet*.70
    u=hull@Vector((0,-1,0))
    v=vehicle@Vector((-1,0,0))
    def bend(a,b,c,d):
        return [a*(1-t)**3+b*(3*t*(1-t)**2)+c*(3*t*t*(1-t))+d*t**3 for t in (j/20 for j in range(21))]
    # Heavy hose rests on the deck between two strain reliefs.
    m=Vector((-6.02,-8.26,.106))
    n=Vector((-5.922,-10.07,.106))
    f=Vector((-.216,-.976,0))
    g=Vector((.456,.892,0))
    pts=bend(p,p+u*1.56,m-f*.88,m)[:-1]+bend(m,m+f*.69,n+g*.83,n)[:-1]+bend(n,n-g*.66,q+v*.678,q)
    hose_start=len(verts)
    swept(B,pts,.105,16)
    for points in (pts,pts[::-1]):
        for j in range(10):
            a,b=points[j],points[j+1]
            tube(O if j==7 else D,a,a.lerp(b,.51),.131-.002*j,n=16)
    for j in (16,24,36,44):
        tube(O,pts[j],pts[j+1],.109,n=16)
    for i in range(k,len(verts)):
        verts[i]=vehicle.transposed()@(Vector(verts[i])-truck)/.70
swept(B,[(-.5-.38*t*t,-1.1-.69*sin(t*pi/2),.086+1.294*(1-t)**2) for t in [j/12 for j in range(13)]]+
      [(-.88-3*sin(t*pi/2),-1.79+1.15*t**3,.086) for t in [j/16 for j in range(1,17)]],.085)
save('Tanker',.012)
if '--' not in sys.argv or 'Fueling' in sys.argv:
    exec(compile(Path(__file__).with_name('spaceport_hauler.py').read_text('utf8'),'spaceport_hauler.py','exec'))
# Six origins, each using the same panel set. Offset tile IDs identify
# the active site without needing a separate actor or material per blast.
if '--' not in sys.argv or 'Backdraft' in sys.argv:
    sites=[(-34,12.2,7.88),(14.2,6.9,.08),(-19.5,2.8,.08),
           (25.4,9.8,7.83),(23.15,6.2,4.48),(-30.7,7.9,4.68)]
    for site,(x,y,z) in enumerate(sites):
        a=math.atan2(-2.55-x,y+22.4)
        def card(j,base,width,height,depth):
            panel('Backdraft',x+depth*sin(a),y-depth*cos(a),z+base,width,height,site*64+j,angle=a)
        for j in range(8):
            card(j,-4.,24,25,.16*j)
        for j in range(8,60):
            card(j,0,.097,.72,.68)
        # Reflected flash across the pad or rooftop.
        if site<4:
            for i,(u,v) in enumerate(((0,0),(1,0),(1,1),(0,1))):
                fxuv[len(verts)+i]=(u+2*(site*64+60),1-v)
            decal('Backdraft',x,y,z+.038,17,17)
    save('Backdraft',0)
def base(r):
    for m,z,h,a,b in [(D,0,.08,1,1),(W,.08,.23,.96,.78),(D,.31,.058,.76,.74),(C,.37,.052,.72,.7)]:cyl(m,z*r,h*r,a*r,b*r,n=56)
base(.9)
for j in range(11):
    t=(j-5)*.262
    ring(C if not j%5 else S,1.66+.69*sin(t),.69*cos(t),.014,.018,n=44)
for j in range(52):
    t=rand(0,tau);p=rand(-1.3,1.3)
    box(C,.68*cos(t)*cos(p),.68*sin(t)*cos(p),1.66+.68*sin(p),.024,.024,.024)
cyl(C,1.6,.12,.12,.06)
save('Orb',.004)
base(.4)
box(G,0,0,1,.43,.054,1.68)
for x in [-.21,.21]:box(C,x,0,1,.025,.07,1.68)
for j in range(3):
    for s in (-1,1):box(C,s*.078,-.04,.76+j*.23,.19,.026,.04,tilt=s*.51)
for j in range(7):box(C,0,-.04,1.55+.025*j,.3 if j%3 else .15,.024,.01)
save('Beacon',.002)
lathe([(0,.84,D),(.017,.84,M),(.036,.829,M),(.056,.8,D),(.063,.78,D)],88)
cyl(M,.063,.023,.742,n=80)
cyl(B,.086,.009,.574,n=80)
ring('PadLight',.086,.646,.055,.009,n=80)
ring(S,.086,.705,.016,.008,n=80)
for j in range(4):
    t=j*pi/2
    box(D,.751*cos(t),.751*sin(t),.066,.14,.18,.052,.015,t)
    box('PadLight',.755*cos(t),.755*sin(t),.094,.04,.096,.009,rot=t)
save('Pad',0)

# Painted landing circle and inset taxi lanes. Collision belongs to the continuous floor.
for i in range(-11,12):
    for j in range(-11,12):
        decal('Deck' if rng.random()<.7 else 'DeckB',i*4,j*4,0,3.986,3.986)
for j in range(12):
    a=tau*j/12
    ring(O,.012,10.8,.14,.009,start=a+.023,end=a+.501,n=14)
    ring(S,.013,10.48,.032,.006,start=a+.023,end=a+.501,n=14)
    decal(A,11.1*cos(a),11.1*sin(a),.019,.12,.37,rot=a)
for s in (-1,1):
    for x in [12.65,18.4,27.2]:
        decal(S,x*s,0,.013,.08,72)
        for j in range(-8,9):
            decal(O,(x+.38)*s,4*j,.012,.15,1.7)
            decal(C,(x-.27)*s,4*j,.014,.063,.58)
    for j in range(-5,6):
        decal(M,0,j*8+2,.012,61,.12)
        for k in range(3):
            for t in (-1,1):
                decal(A if j%2 else C,s*14.2+t*.29,j*8+k*.53,.022,.69,.115,rot=-t*.48)
    for j in range(21):
        decal(O,(j-10)*2.44,s*22.4,.017,1.3,.26,rot=-.48)
save('Apron',0)
# Fixed crater. Spend silhouette triangles on the fracture lip and a skirt
# of broken scree rather than lining the rim with identical upright blocks.
def outcrop(a,r,width,depth,top,kind,material):
    c,s=cos(a),sin(a)
    # The tilted lip, flaked shoulder and shear all follow the blast direction.
    shear=rand(-.58,.58)*width
    cant=rand(.16,.86)*depth
    pitch=rand(.26,.63)
    cross=rand(-.37,.37)
    base=-6 if kind==0 else -.95
    n=[6,5,4][kind]
    if kind==2:
        pitch*=.67
        cross*=.82
    az=rand(0,.65)
    outline=[]
    for i in range(n):
        theta=az+tau*(i+rand(-.19,.19))/n
        outline.append((cos(theta)*rand(.67,1.18),sin(theta)*rand(.68,1.19)))
    rows=[]
    levels=[(0,1.25),(.74,.91),(1,rand(.34,.71))] if kind==0 else [(0,1.13),(1,rand(.29,.81))]
    for t,k in levels:
        if kind==2 and t:k=.61+.38*k
        row=[]
        for u,v in outline:
            x=depth*(k*u+rand(-.095,.095))
            y=width*(k*v+rand(-.1,.1))
            z=base if not t else top*t*(1.-pitch*u+cross*v+rand(-.17,.15))
            radial=r+x+t*cant
            tangent=y+t*shear
            row.append((c*radial-s*tangent,s*radial+c*tangent,z))
        rows.append(row)
    link(rows,material)

# Alternate tall thin shards with broad fractured shelves; retain a lower saddle
# in front of the bore so the point of impact reads from the menu camera.
for belt,(count,radius) in enumerate([(16,51),(22,61),(26,74)]):
    for j in range(count):
        a=(j+rand(-.26,.26)+.41*belt)*tau/count
        r=radius+rand(-4.4,4.4)
        w=r*pi/count*rand(.94,1.52)
        depth=rand(6.,11.)
        shoulder=.54+.46*abs(sin(3.*a+.81*belt))
        h=rand(7.,17.)*shoulder if belt else rand(3.,8.)
        if belt==2:
            # Split the outer crest into narrow, raised scarps.
            w*=.72
            h*=.82 if j%3 else 1.19
        if belt and j%4==1:h*=1.19
        outcrop(a,r,w,depth,h,0,'Basalt' if j%3 else K)
        outcrop(a+rand(-.13,.13),r+rand(6.,10.),w*rand(.36,.96),depth*.66,
                h*rand(.58,1.14),1,K if j%2 else 'Basalt')
for j in range(88):
    a=rand(0,tau) if j<26 else rand(-1.92,-.69)
    r=rand(69.,88.)
    size=rand(.94,4.3)
    height=rand(.7,2.18)*size
    if j%4==0:
        height*=1.36
        size*=.96
    outcrop(a,r,size,rand(.61,1.5)*size,height,2,'Basalt' if j%3 else K)
link([[(r*cos(i*tau/40),r*sin(i*tau/40),z) for i in range(40)] for r,z in [(77,-6),(70,4),(62,7),(51,6),(43,-3)]],L,False)
exec(compile(Path(__file__).with_name('spaceport_terrain.py').read_text('utf8'),'spaceport_terrain.py','exec'))
if '--' not in sys.argv or 'RivenCrust' in sys.argv:
    erode_rim()
    uplift_beds()
save('RivenCrust',0)

# Ash stays low. The column continues behind the storm deck and converges
# to a distant point. Neither emissive surface ends in the visible cloud gap.
for j in range(80):
    poly([(63*cos(t*tau/80),63*sin(t*tau/80),z) for t,z in [(j,0),(j+1,0),(j+1,38),(j,38)]],[(0,1,2,3)],'Ash')
for mat,profile in [('Beam',[(0,50),(420,50),(1800,.36)]),('Corona',[(0,85),(415,85)])]:
    link([[(r*cos(i*tau/96),r*sin(i*tau/96),z) for i in range(96)] for z,r in profile],mat,False)
# One entry surface for the cloud volume. Each view ray integrates once,
# even when the near cloud bank overlaps the upper one in projection.
poly([(0,0,148)]+[(490*cos(i*tau/48),490*sin(i*tau/48),148) for i in range(48)],
     [(0,1+(i+1)%48,1+i) for i in range(48)],'Storm')
save('Strike',0)

# Fourteen individual fracture chips share one draw. A stable per-piece
# index and a longitudinal heat mask keep the material motion rigid.
seeds=[]
for j in range(14):
    h=rand(.46,1.04) if j%4 else rand(1.12,1.52)
    rows=[]
    for z,radial in [(-.67,1.),(.81,.68)]:
        row=[]
        for k in range(4):
            a=tau*k/4+rand(-.33,.33)
            row.append((h*(radial*cos(a)*rand(.71,1.35)+.33*z),
                        h*radial*sin(a)*rand(.57,1.08),h*(z+rand(-.25,.25))))
        rows.append(row)
    link(rows,'Shards')
    seeds.extend([(j/256,v) for v in (0.,1.) for _ in range(4)])
for j in range(148):
    r=rand(.085,.16)
    x,y=1.45*cos(j*2.4),1.4*sin(j*2.4)
    poly([(x-r,y,0),(x+r,y,0),(x+.01,y,-2.8),(x-.01,y,-2.8)],[(0,1,2,3)],'Sparks')
    seeds.extend([((52+j)/256,v) for v in [0,0,1,1]])
save('Ejecta',0)
if '--' not in sys.argv or 'Playa' in sys.argv:ranges()
if '--' not in sys.argv or 'SecurityRail' in sys.argv:perimeter()
if '--' not in sys.argv or 'Aftershock' in sys.argv:
    exec(compile(Path(__file__).with_name('spaceport_campus.py').read_text('utf8'),'spaceport_campus.py','exec'))
box(D,0,0,.25,4,.42,.5,.07)
for x in [-1.85,1.85]:
    box(W,x,0,.61,.24,.45,1.22,.05)
    box(A,x,0,1.245,.16,.28,.065)
for z in [.65,1.1]:box(M,0,0,z,3.8,.13,.094)
save('Barrier',.012)
