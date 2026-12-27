"""Build the launch apron kit in Blender background mode. One joined mesh per prop, metres."""
import bpy, math, random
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
def link(rows,m,caps=True):
    n=len(rows[0])
    f=[(k+j,k+(j+1)%n,k+n+(j+1)%n,k+n+j) for k in range(0,(len(rows)-1)*n,n) for j in range(n)]
    if caps:f.extend([tuple(reversed(range(n))),tuple(range(n*(len(rows)-1),n*len(rows)))])
    poly(sum(rows,[]),f,m)
def box(m,x,y,z,w,d,h,b=.0,rot=0,tilt=0):
    w*=.5;d*=.5;h*=.5
    b=min(b,w*.95,d*.95)
    shape=[(-w+b,-d),(w-b,-d),(w,-d+b),(w,d-b),(w-b,d),(-w+b,d),(-w,d-b),(-w,-d+b)] if b else [(-w,-d),(w,-d),(w,d),(-w,d)]
    T=Matrix.Rotation(rot,3,'Z')@Matrix.Rotation(tilt,3,'Y')
    link([[Vector((x,y,z))+T@Vector((u,v,t)) for u,v in shape] for t in [-h,h]],m)
def tube(m,a,b,r,r2=None,n=12):
    a,b=Vector(a),Vector(b)
    T=(b-a).to_track_quat('Z','Y').to_matrix()
    link([[p+T@Vector((R*cos(t*tau/n),R*sin(t*tau/n),0)) for t in range(n)] for p,R in [(a,r),(b,r if r2 is None else r2)]],m)
def cyl(m,z,h,r,r2=None,x=0,y=0,n=32):tube(m,(x,y,z),(x,y,z+h),r,r2,n)
def ring(m,z,r,w,h,x=0,y=0,start=0,end=tau,n=64):
    link([[(x+rr*cos(t),y+rr*sin(t),zz) for rr,zz in [(r-w/2,z),(r-w/2,z+h),(r+w/2,z+h),(r+w/2,z)]] for t in [start+(end-start)*i/n for i in range(n+1)]],m,end-start<tau)
def path(m,pts,r,n=8):
    for a,b in zip(pts,pts[1:]):tube(m,a,b,r,n=n)
def mast(x,y,z,h):
    for m,t,r in [(M,0,.047),(W,.34,.031),(D,.7,.013),(H,.98,.018)]:cyl(m,z+h*t,h*(1-t),h*r,x=x,y=y,n=8)
def save(name,bevel=.02):
    me=bpy.data.meshes.new('SM_Port_'+name)
    # Unreal FBX import mirrors the lateral axis.
    me.from_pydata([(x,-y,z) for x,y,z in verts],[],[tuple(reversed(f)) for f in faces])
    mats=list(dict.fromkeys(ids))
    for m in mats:me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
    for p,m in zip(me.polygons,ids):p.material_index=mats.index(m)
    me.update()
    ob=bpy.data.objects.new(me.name,me)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True);bpy.context.view_layer.objects.active=ob
    if bevel:
        mod=ob.modifiers.new('Fillets','BEVEL');mod.width=bevel;mod.segments=2;mod.limit_method='ANGLE';mod.angle_limit=.6;mod.use_clamp_overlap=False;mod.harden_normals=True
        bpy.ops.object.modifier_apply(modifier=mod.name)
        ob.modifiers.new('Normals','WEIGHTED_NORMAL')
    # Planar per-face coordinates provide a stable tangent basis even on narrow trims.
    me=ob.data
    me.update()
    uv=me.uv_layers.new(name='Surface')
    for face in me.polygons:
        q=face.normal.to_track_quat('Z','Y').inverted()
        for i in face.loop_indices:
            v=q@me.vertices[me.loops[i].vertex_index].co
            uv.data[i].uv=(v.x*.25,v.y*.25)
    bpy.ops.export_scene.fbx(filepath=str(out/(me.name+'.fbx')),use_selection=True,bake_anim=False,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',add_leaf_bones=False)
    verts.clear();faces.clear();ids.clear()
    bpy.data.objects.remove(ob,do_unlink=True)

# Twin ceramic shells around the accelerator, with segmented conductor rails.
for s in (-1,1):
    def arc(m,lo,hi,a,b,d,y=0):
        rows=[]
        for j in range(17):
            t=lo+(hi-lo)*j/16
            rows.append([(s*(rr*cos(t)-3.4),y+v,11+rr*sin(t)) for rr,v in [(a,-d),(b,-d),(b,d),(a,d)]])
        link(rows if s>0 else list(reversed(rows)),m)
    arc(D,-.86,1.02,12.3,14,1.32)
    for j in range(7):
        t=-.86+j*.27
        arc(W,t,t+.265,12.85,14.25,1.38)
        arc(C,t+.02,t+.24,12.24,12.4,.46)
        if j in (2,4):
            for k in range(4):arc(C,t+.04+.023*k,t+.052+.023*k,12.46,12.78,.04,-1.34)
    box(W,s*7,0,1,6,6,2,.65)
    box(D,s*7,0,.28,6.6,6.6,.56,.55)
    for z in (7,12,17):
        x=s*(sqrt(12.3**2-(z-11)**2)-3.4)
        box(M,(x+s*4)/2,0,z,abs(x)-3.7,.83,.42)
        box(W,x,0,z,.74,1.3,1.4,.15)
        box(C,(x+s*4)/2,-.44,z,abs(x)-4,.06,.1)
for z in (7,12,17):
    ring(M,z-.16,4,.38,.32)
    ring(C,z-.07,4.2,.07,.14)
    ring(C,z-.17,3.77,.08,.09)
for m,z,h,r,r2 in [(D,0,1.6,8,6),(W,1.6,.38,6,5.6),(M,2,.7,5,5),(C,2.7,.16,5,5),(W,2.86,.63,5.1,4.6),(D,3.49,.32,4,4),(C,3.81,.15,3,3)]:cyl(m,z,h,r,r2,n=16)
cyl(C,3.9,72,.32,.17)
for j in range(10):
    a=j*tau/10
    path(C,[(.62*cos(a+z*.12),.62*sin(a+z*.12),z) for z in range(4,47,2)],.028)
save('Gate',.025)
def windows(r,z,h,count,x=0,y=0):
    cyl(G,z,h,r,x=x,y=y,n=count*2)
    for j in range(count):
        t=tau*j/count
        box(M,x+r*cos(t),y+r*sin(t),z+h*.5,.18,.14,h,rot=t)
        if j%4!=3:ring(C,z+.18,r+.04,.06,.09,x,y,t+.03,t+tau/count-.03,3)
def dish(x,y,z,r):
    cyl(D,z,1.8*r,.15*r,x=x,y=y)
    a=Vector((x,y,z+r*1.7));b=Vector((.51,-.56,.65))
    tube(M,a,a+b*r*.38,r*.22,r,24)
    tube(W,a+b*r*.38,a+b*r*.44,r,r,24)
    tube(D,a,a+b*r*1.23,r*.05)
    tube(H,a+b*r*1.21,a+b*r*1.29,r*.08)
box(D,0,0,3,21,12,6,1)
box(W,0,0,3.3,21.4,12.35,5,1.2)
box(G,0,0,6.33,20,11.7,1.45,1)
box(W,0,0,7.3,20.6,12,.5,1)
for i in range(-4,5): box(M,i*2,-5.88,6.4,.18,.24,1.44,tilt=.22)
for i in (-1,1):
    box(M,i*2,-6.26,2.3,3.97,.25,4.6)
    box(D,i*4.4,-6.4,2.55,.85,.85,5.1)
    box(C,i*4.05,-6.85,2.33,.087,.07,4.15)
    for j in range(6):box(D,i*7.1,-6.2,1.48+j*.44,2.4,.2,.19)
    mast(i*7,1,7.4,3.6)
box(D,0,-6.42,4.93,9.6,1,.62)
box(C,0,-6.96,4.95,4.9,.07,.12)
box(W,0,0,8.1,8,6,1.3,.5)
dish(0,0,8.6,1.7)
save('Hangar',.035)
for m,z,h,r,t in [(M,0,2,10,8.3),(W,2,.8,10,10),(W,4.4,1,10,9.7),(M,5.4,.25,9,9),(W,6.9,.5,6.7,6.4)]:cyl(m,z,h,r,t,n=48)
windows(9.8,2.8,1.6,24);windows(6.4,5.6,1.3,18)
for j in range(10):
    t=j*tau/10
    box(W,9.4*cos(t),9.4*sin(t),1,1.1,1.2,2.7,rot=t,tilt=-.46)
box(D,0,-9.8,1.6,4,1.6,3.2,.22)
box(C,0,-10.61,2.8,3.4,.1,.11)
save('Pavilion')
for m,z,h,r,t in [(M,0,5,13,8),(W,5,1,8,7),(D,6,34,5,3.2),(W,40,2,4,8),(M,42,.7,8,8),(W,44.6,.9,8.2,8),(M,45.5,1,7.6,5),(W,46.5,2,3.8,3.1)]:cyl(m,z,h,r,t)
windows(7.7,42.7,1.9,44)
for j in range(8):
    t=tau*(j+.5)/8
    for m,b,wd in [(W,0,.92),(M,-.3,1.3)]:
        link([[(r*cos(t)-v*sin(t),r*sin(t)+v*cos(t),z) for r,v in [(a-1,-wd),(a+b,-wd),(a+b,wd),(a-1,wd)]] for z,a in [(0,15),(3,12),(7,8),(12,6),(20,4.9),(39,3.7),(41,4.9)]],m)
    for k in range(24):box(C,cos(t)*(4.95-.05*k),sin(t)*(4.95-.05*k),13+k,.15,.38,.64,rot=t)
    mast(2.4*cos(t),2.4*sin(t),48,rand(3,9))
mast(0,0,48,13)
save('Spire',.03)
for i in (-1,1):
    for j in (-1,1):
        box(M,i*19,j*5,14,5,6,33,1,tilt=i*.42)
        box(W,i*23,j*5,14,2,5,33,.7,tilt=i*.42)
for m,z,w,d,h in [(D,27,65,18,3),(W,29,80,23,2),(M,31,88,25,2),(W,33,98,26,2),(G,35,94,24,2),(W,36.6,96,25,1.2),(M,38,62,18,2)]:box(m,0,0,z,w,d,h,3)
for i in range(-20,21):
    box(C,i*2,-12.04,34.9,1.6,.1,.18)
    box(D,i*2,-12.08,35,.17,.22,2)
dish(25,0,38,3);mast(-18,0,38,14);mast(-13,0,38,8)
save('Terminal',.042)

# Service equipment
box(D,0,0,.78,6.2,2,.58,.18)
box(W,-2,0,1.77,2.05,2.26,1.8,.26)
box(G,-2.37,0,2.14,1.54,2.32,.84,.32)
box(C,-3.16,0,2.2,.08,1.21,.09)
box(D,-3.03,0,.82,.5,2.38,.44,.12)
for m,x,l,r,r2 in [(M,-.94,.24,.58,.91),(W,-.7,3.4,.91,.91),(W,2.7,.36,.91,.63),(M,3.06,.15,.63,.54),(O,-.49,.09,.93,.93),(M,2.34,.12,.94,.94),(M,.48,.12,.94,.94)]:
    tube(m,(x,0,1.92),(x+l,0,1.92),r,r2,24)
for s in (-1,1):
    cyl(A,2.67,.17,.1,x=-1.64,y=.83*s)
    box(C,1,.934*s,1.94,3.24,.055,.113)
    box(M,1.69,1.06*s,1.12,3.19,.5,.18,.06)
    for x in [-1.98,1.06,2.43]:
        for m,y,d,r in [(B,.78,.49,.54),(M,1.27,.05,.35),(D,1.32,.04,.24),(O,1.36,.05,.13)]:
            tube(m,(x,y*s,.54),(x,(y+d)*s,.54),r,n=20)
        for j in range(8):
            t=j*tau/8
            tube(S,(x+.28*cos(t),1.32*s,.54+.28*sin(t)),(x+.28*cos(t),1.36*s,.54+.28*sin(t)),.026,n=6)
    box(S,-.52,1.03*s,.77,1.04,.4,.52,.1)
    for j in range(8):tube(B,(-.83+j*.1,1.02*s,1.37),(-.75+j*.1,1.02*s,1.37),.27)
path(B,[(-.5,-1.1,1.38),(-.6,-1.64,.42),(-1,-1.83,.086),(-2.3,-1.76,.086),(-3.44,-1.24,.086),(-3.8,-.64,.086)],.085)
save('Tanker',.012)
def base(r):
    for m,z,h,a,b in [(D,0,.08,1,1),(W,.08,.23,.96,.78),(D,.31,.058,.76,.74),(C,.37,.052,.72,.7)]:cyl(m,z*r,h*r,a*r,b*r,n=16)
base(.9)
for j in range(11):
    t=(j-5)*.262
    ring(C if not j%5 else S,1.66+.69*sin(t),.69*cos(t),.014,.018)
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
cyl(D,0,.063,.84,.78,n=48)
cyl(M,.063,.023,.742,n=48)
cyl(B,.086,.009,.574,n=48)
ring('PadLight',.086,.646,.055,.009)
ring(S,.086,.705,.016,.008)
for j in range(4):
    t=j*pi/2
    box(D,.751*cos(t),.751*sin(t),.066,.14,.18,.052,.015,t)
    box('PadLight',.755*cos(t),.755*sin(t),.094,.04,.096,.009,rot=t)
save('Pad',.002)

# Painted landing circle and inset taxi lanes. Collision belongs to the continuous floor.
for i in range(-11,12):
    for j in range(-11,12):
        box('Deck' if rng.random()<.7 else 'DeckB',i*4,j*4,-.06,3.986,3.986,.12,.046)
for j in range(12):
    a=tau*j/12
    ring(O,.012,10.8,.14,.009,start=a+.023,end=a+.501,n=14)
    ring(S,.013,10.48,.032,.006,start=a+.023,end=a+.501,n=14)
    box(A,11.1*cos(a),11.1*sin(a),.019,.12,.37,.017,rot=a)
for s in (-1,1):
    for x in [12.65,18.4,27.2]:
        box(S,x*s,0,.013,.08,72,.013)
        for j in range(-8,9):
            box(O,(x+.38)*s,4*j,.012,.15,1.7,.014)
            box(C,(x-.27)*s,4*j,.014,.063,.58,.014)
    for j in range(-5,6):
        box(M,0,j*8+2,.012,61,.12,.012)
        for k in range(3):
            for t in (-1,1):
                box(A if j%2 else C,s*14.2+t*.29,j*8+k*.53,.022,.69,.115,.015,rot=-t*.48)
    for j in range(21):
        box(O,(j-10)*2.44,s*22.4,.017,1.3,.26,.016,rot=-.48)
save('Apron',0)
# Thrust fault. Jagged slabs, heat seams and suspended fragments.
for j in range(106):
    t=rand(0,tau);r=rand(11,53); h=(58-r)*rand(.27,.84)
    if sin(t)<-.45:h*=.42
    x=r*cos(t);y=r*sin(t)
    w=rand(5,15);d=rand(5,14)
    rim=[(w*rand(.6,1)*cos(a*.25*pi),d*rand(.65,1)*sin(a*pi*.25)) for a in range(8)]
    rows=[[(x+u+cos(t)*(1-f)*h*.45,y+v+sin(t)*(1-f)*h*.45,f*h+rand(-1.5,1.5)-(u*cos(t)+v*sin(t))*.57) for u,v in rim] for f in [-.48,.88,1]]
    link(rows,K if j%3 else 'Basalt')
    if r<31 and j%2:
        a=rows[-1][3]
        tube(L,(a[0]+2,a[1],-3),a,.41,.21)
for j in range(154):
    t=rand(0,tau);r=rand(6,39);z=rand(4,48)-r*.18
    w=rand(.14,1.16)
    box(K if j%4 else L,r*cos(t),r*sin(t),z,w*2,w*.9,w,.1,t,t*.97)
cyl(L,0,9,26,15)
cyl(F,6,126,4.4,3.4)
for j in range(22):
    t=rand(0,tau);p=rand(0,3)
    path(H if j%3 else F,[((6+p+rand(-1,1))*cos(t+z*.027),(6+p+rand(-1,1))*sin(t+z*.027),z) for z in range(6,112,2)],rand(.04,.18))
for j in range(5):
    path(H if j%2 else F,[(rand(5,13)*cos(t),rand(5,13)*sin(t),z) for z,t in [(i*1.6+8,j*1.35+i*.05) for i in range(52)]],.08)
for j in range(24):
    t=rand(0,tau)
    ring(H if j%3 else F,rand(61,64),rand(28,37),rand(.2,.85),.29,start=t,end=t+rand(.34,1.4),n=32)
save('Rift',0)
for j in range(96):
    t=j*tau/96;r=rand(211,292);h=rand(5,28);x=r*cos(t);y=r*sin(t)
    tube('Rock',(x,y,-17),(x+rand(-17,17),y,h),rand(29,52),rand(3,17),7)
for j in range(87):
    t=rand(0,tau);r=rand(129,184);h=rand(5,32)
    if .75<t<2.48: h*=.42
    x=r*cos(t);y=r*sin(t)
    box('City',x,y,h*.5,rand(5,12),9,h,.4,t)
    if j%3==0:mast(x,y,h,7)
save('Horizon',0)
box(D,0,0,.25,4,.42,.5,.07)
for x in [-1.85,1.85]:
    box(W,x,0,.61,.24,.45,1.22,.05)
    box(A,x,0,1.245,.16,.28,.065)
for z in [.65,1.1]:box(M,0,0,z,3.8,.13,.094)
save('Barrier',.012)
