"""Generate the Noctis NX kit in metres, axes in NM_Settlement convention.
Run from a background Blender process. The placement manifest is editor-only.
"""
import bpy
import json
import math
import random
from pathlib import Path
from mathutils import Vector

root = Path(__file__).resolve().parents[2]
out = root/'Saved/R6/warehouse'
out.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
font = bpy.data.fonts.load('C:/Windows/Fonts/bahnschrift.ttf')
rng = random.Random(8465)
system = '/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/'
bindings = {key:system+'M_Noctis_'+key for key in ['GunmetalSteel','TitaniumArmor','AccentTrim','DeckGrate','MarsRock']}
bindings['RailGlow'] = system+'M_NM_RailGlow'
mats = {key:bpy.data.materials.new(key) for key in bindings}
assets, instances, auth, unload, lights, carriers = {}, [], {}, {}, [], []
layout = dict(assets=assets, instances=instances, auth=auth, unload=unload,
              materials=bindings, lights=lights, carriers=carriers)
floor = -28
def world(x,y,z=0):
    return [x,y,round(z+floor,5)]
def place(key,x=0,y=0,z=0,yaw=0,scale=1):
    instances.append([key, world(x,y,z), yaw, scale])
def light(x,y,z,col,cd,r):
    lights.append([world(x,y,z),col,cd,r])

# Vertex-tinted enamel and luminous ceramic share the existing Noctis PBR atlas.
Ti, Fe, Gr, Ore = 'TitaniumArmor','GunmetalSteel','DeckGrate','MarsRock'
black, graphite, grey, white = '17242E','304250','738893','E2EBE7'
orange, mint, blue, red = 'F58025','22CFB6','319FE5','DF3624'
warm, cool, ice, glow = '*FF8B35','*58FFC9','*6FDAFF','*D4F5FF'
pale, peach, green = [203,229,255],[255,158,85],[93,250,230]
P,F,S,C = [],[],[],[]
def add(v,f,mat,smooth=False):
    idx = len(P)
    P.extend(v)
    for j,face in enumerate(f):
        F.append(tuple(idx+i for i in face))
        S.append(smooth if isinstance(smooth,bool) else smooth[j])
        C.append(mat if isinstance(mat,str) else mat[j])
def strip(rows,ink,smooth=False,closed=False):
    n=len(rows[0])
    faces,inks,sm=[],[],[]
    for level in range(len(rows)-1+int(closed)):
        a=level*n
        b=((level+1)%len(rows))*n
        for i in range(n):
            j=(i+1)%n
            faces.append((a+i,a+j,b+j,b+i))
            inks.append(ink if isinstance(ink,str) else ink[level])
            sm.append(smooth if isinstance(smooth,bool) else smooth[level])
    if not closed:
        a=n*(len(rows)-1)
        faces.extend([tuple(reversed(range(n))),tuple(range(a,a+n))])
        inks.extend([ink]*2 if isinstance(ink,str) else [ink[0],ink[-1]])
        sm.extend([False,False])
    add([p for row in rows for p in row],faces,inks,sm)
def corners(w,h,c):
    w,h=w*.5,h*.5
    if not c:return [(-w,-h),(w,-h),(w,h),(-w,h)]
    assert min(w,h)>c,(w,h,c)
    return [(-w+c,-h),(w-c,-h),(w,-h+c),(w,h-c),(w-c,h),(-w+c,h),(-w,h-c),(-w,-h+c)]
def box(x,y,z,w,d,h,ink,c=0,axis='Z'):
    if axis=='X':strip([[(x+a,y+b,z+t) for b,t in corners(d,h,c)] for a in (-w/2,w/2)],ink)
    elif axis=='Y':strip([[(x+a,y+b,z+t) for t,a in corners(h,w,c)] for b in (-d/2,d/2)],ink)
    else:strip([[(x+a,y+b,z+t) for a,b in corners(w,d,c)] for t in (-h/2,h/2)],ink)
def beam(a,b,w,d,ink):
    a,b=Vector(a),Vector(b)
    basis=(b-a).to_track_quat('Z','Y').to_matrix()
    strip([[v+basis@Vector((x,y,0)) for x,y in corners(w,d,0)] for v in (a,b)],ink)
def turned(x,y,profile,inks,n=32,closed=False,axis='Z'):
    def ring(r,z):
        xy=[(r*math.cos(math.tau*i/n),r*math.sin(math.tau*i/n)) for i in range(n)]
        if axis=='Y':return [(x+t,z,y+s) for s,t in xy]
        if axis=='X':return [(z,x+s,y+t) for s,t in xy]
        return [(x+s,y+t,z) for s,t in xy]
    pairs=zip(profile[1:]+[profile[0]],profile)
    smooth=[abs(a[1]-b[1])>.0001 for a,b in pairs]
    strip([ring(*r) for r in profile],inks,smooth,closed)
def pipe(a,b,r,mat,n=24):
    a,b=Vector(a),Vector(b)
    basis=(b-a).to_track_quat('Z','Y').to_matrix()
    strip([[v+basis@Vector((r*math.cos(math.tau*i/n),r*math.sin(math.tau*i/n),0)) for i in range(n)] for v in (a,b)],mat,True)
def text(body,p,w,h,ink,facing='+X'):
    # Real cut lettering, flat-backed and opaque, visible without a font actor.
    data=bpy.data.curves.new('Print','FONT')
    data.body=body
    data.font=font
    data.space_character=1.09
    data.resolution_u=5
    data.fill_mode='BOTH'
    o=bpy.data.objects.new('Print',data)
    scene.collection.objects.link(o)
    bpy.context.view_layer.update()
    m=o.to_mesh()
    v=[v.co.copy() for v in m.vertices]
    lo,hi=([fn(q[i] for q in v) for i in range(2)] for fn in (min,max))
    def point(q):
        x,y,z=p
        u=(q.x-(lo[0]+hi[0])/2)*w/(hi[0]-lo[0])
        t=(q.y-(lo[1]+hi[1])/2)*h/(hi[1]-lo[1])
        return {'+X':(x,y-u,z+t),'-X':(x,y+u,z+t),'+Y':(x+u,y,z+t),'-Y':(x-u,y,z+t),
                'deck':(x-t,y-u,z)}[facing]
    # Local right is -Y for a player looking down -X.
    add([point(q) for q in v],[tuple(reversed(f.vertices[:])) for f in m.polygons if f.normal.z>.1],ink)
    o.to_mesh_clear()
    bpy.data.objects.remove(o,do_unlink=True)
    bpy.data.curves.remove(data)
def finish(name,solid=False):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata([(x,-y,z) for x,y,z in P],[],[f[::-1] for f in F])
    mesh.update()
    assert not mesh.validate(),name
    slots=[]
    uv=mesh.uv_layers.new(name='Surface')
    col=mesh.color_attributes.new(name='Color',type='BYTE_COLOR',domain='CORNER')
    for face,ink,smooth in zip(mesh.polygons,C,S):
        key=ink if ink in mats else 'RailGlow' if ink.startswith('*') else 'AccentTrim'
        if key not in slots:
            slots.append(key)
            mesh.materials.append(mats[key])
        face.material_index=slots.index(key)
        face.use_smooth=smooth
        rgb='FFFFFF' if key==ink else ink[-6:]
        linear=tuple((int(rgb[i:i+2],16)/255.)**2.2 for i in (0,2,4))+(1.,)
        a,b=sorted(range(3),key=lambda i:abs(face.normal[i]))[:2]
        size={Ti:4.,Fe:2.,Gr:2.7,Ore:1.5}.get(key,2.)
        for idx in face.loop_indices:
            col.data[idx].color=linear
            p=mesh.vertices[mesh.loops[idx].vertex_index].co
            uv.data[idx].uv=(p[a]/size,.125+.082*math.sin(p[b]*.81)) if key=='AccentTrim' else (p[a]/size,p[b]/size)
    o=bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(o)
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active=o
    mesh.calc_loop_triangles()
    tri=len(mesh.loop_triangles)
    bbox=[tuple(round(fn(p[i] for p in P),4) for i in range(3)) for fn in (min,max)]
    if name.startswith('SM_Cargo_') and name!='SM_Cargo_Yoke':
        assert 300<=tri<=1000 and 300<=len(F)<=1000,(name,tri,len(F))
        assert bbox[0][2]==0 and bbox[1][2]<=1.2 and max(abs(x) for x,y,z in P)<=.801 and max(abs(y) for x,y,z in P)<=.581,bbox
    assets[name]=dict(triangles=tri,faces=len(F),slots=slots,solid=solid,bounds=bbox)
    print(name,assets[name])
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,axis_forward='-Y',
                             axis_up='Z',mesh_smooth_type='FACE',colors_type='SRGB',
                             use_tspace=False,bake_anim=False)
    bpy.data.objects.remove(o,do_unlink=True)
    bpy.data.meshes.remove(mesh)
    for group in (P,F,S,C):group.clear()

def pallet():
    box(0,0,.16,1.6,1.16,.115,Fe,.11)
    for y in (-.42,0,.42):
        box(0,y,.055,1.5,.18,.11,black,.04)
        if y:
            for x in (-.749,.749):box(x,y,.058,.006,.13,.055,grey)
    for s in (-1,1):
        for x in (-.58,.58):box(x,.573*s,.164,.19,.016,.062,orange)

pallet()
# Ore hopper: open double wall, folded lip and irregular chunks.
strip([[(a,b,z) for a,b in corners(w,d,.09)] for w,d,z in
       [(1.18,.82,.21),(1.52,1.1,.87),(1.58,1.16,.91),(1.58,1.16,.98),(1.43,1.01,.98),(1.11,.75,.31)]],
      [graphite,grey,orange,Fe,black])
for s in (-1,1):
    for x in (-.49,0,.49):beam((x,.41*s,.23),(x,.549*s,.88),.09,.058,Fe)
    box(.703*s,0,.64,.064,.48,.21,orange)
    box(.741*s,0,.64,.028,.26,.089,black)
for i in range(4):
    for j in range(3):
        x,y=-.51+i*.334,-.31+j*.308
        z=rng.uniform(.93,1.12)-.07*abs(j-1)
        points=[(math.cos(math.tau*k/5)*rng.uniform(.17,.26),math.sin(math.tau*k/5)*rng.uniform(.15,.23)) for k in range(5)]
        strip([[(x+a*r,y+b*r,h+rng.uniform(-.022,.022)) for a,b in points]
               for r,h in [(.62,.62),(1,z-.14),(.54,z)]],Ore)
finish('SM_Cargo_Ore')

pallet()
turned(0,.684,[(.33,-.76),(.405,-.71),(.46,-.60),(.46,-.53),(.438,-.51),(.438,.51),
               (.46,.53),(.46,.60),(.405,.71),(.33,.76)],
       [Fe,Ti,orange,Fe,Ti,Fe,mint,Ti,Fe],24,axis='X')
for s in (-1,1):
    for y in (-.34,.34):box(.49*s,y,.315,.125,.19,.21,Fe)
    box(0,s*.454,.69,.725,.05,.14,graphite)
    for i in (0,2):box(s*(i-.99)*.214,s*.481,.69,.167,.008,.051,ice if i==1 else warm if i==2 else cool)
    pipe((.759*s,0,.684),(.79*s,0,.684),.167,black)
    add([(.796*s,a,.684+b) for a,b in corners(.21,.052,0)], [tuple(range(4))[::s]],cool if s>0 else warm)
finish('SM_Cargo_Mix')

def billets():
    for j in range(3):
        for i in range(3):
            y,z=(i-1)*.322,.356+.249*j
            box(0,y,z,1.49,.309,.236,Fe,.035,'X')
            for s in (-1,1):
                for k,(w,h,mat) in enumerate(((.273,.20,'9F4935'),(.202,.132,'*512111'))):
                    add([(s*(.748+k*.002),y+a,z+b) for a,b in corners(w,h,.026)], [tuple(range(8))[::s]],mat)
    for x in (-.47,.47):
        strip([[(x+t,y,z+.606) for y,z in corners(d,h,.069)]
               for t,h,d in ((-.058,.849,1.053),(.058,.849,1.053),(.058,.762,.97),(-.058,.762,.97))],Ti,closed=True)
        for s in (-1,1):
            box(x,s*.533,.606,.191,.035,.2,black)
            box(x,s*.553,.606,.132,.013,.074,orange)
pallet()
billets()
finish('SM_Cargo_Steel')

def kits():
    strip([[(a,b,z) for a,b in corners(w,d,c)] for w,d,z,c in [
        (1.38,.92,.216,.125),(1.5,1.03,.31,.13),(1.5,1.03,.86,.13),(1.43,.97,.916,.11),
        (1.49,1.02,.95,.14),(1.49,1.02,1.067,.14),(1.375,.91,1.124,.105)]],
        [Fe,Ti,graphite,black,Fe,Ti])
    box(0,0,1.14,.79,.67,.037,graphite,.107)
    for i in range(5):box(-.24+i*.12,0,1.165,.057,.418,.014,black)
    for s in (-1,1):
        box(.754*s,0,.637,.028,.69,.326,graphite,.053,'X')
        box(.771*s,0,.639,.009,.575,.087,mint)
        for x in (-.48,.48):
            box(x,.524*s,.66,.174,.085,.778,Fe,.042,'Y')
            box(x,.567*s,.81,.117,.021,.251,grey)
            box(x,.571*s,.813,.089,.016,.086,black)
            box(x,0,1.128,.153,.906,.053,Fe,.026)
        box(0,.525*s,.69,.644,.046,.329,black,.064,'Y')
        box(0,.552*s,.726,.526,.012,.064,cool)
        for j in range(3):box(.184-.059*j,.552*s,.625,.038,.011,.039,white)
pallet()
kits()
finish('SM_Cargo_Kits')

# Open-sided lifting yoke. The top clevis is at 1.95m in cargo space.
for x in (-.592,.592):
    box(x,0,1.294,.133,1.402,.093,Fe,.035)
    for s in (-1,1):
        box(x,s*.656,.72,.138,.095,1.17,orange,.031)
        box(x,s*.656,.313,.153,.114,.298,graphite,.034)
        box(x,s*.618,.117,.159,.192,.107,Fe)
        beam((x,.61*s,1.33),(.14*x,.115*s,1.713),.079,.095,Fe)
box(0,0,1.725,.602,.456,.183,orange,.063)
box(0,0,1.857,.267,.288,.186,Fe,.04)
for s in (-1,1):box(0,.23*s,1.73,.345,.017,.052,warm)
finish('SM_Cargo_Yoke')

def barrier(a,b):
    x,y=a
    u,v=b
    length=math.dist(a,b)
    count=math.ceil(length/2.5)
    for i in range(count+1):
        px,py=x+i*(u-x)/count,y+i*(v-y)/count
        box(px,py,.554,.094,.094,1.108,Fe)
        box(px,py,.113,.164,.164,.226,graphite)
        box(px,py,.874,.103,.103,.091,orange)
    for z,w,h,ink in [(.124,.09,.184,Fe),(.57,.051,.059,grey),(1.083,.097,.099,orange)]:
        beam((x,y,z),(u,v,z),w,h,ink)

# The shell includes the floor collision and four solid walls, with penetrations
# for the 3.1m cabin doors and the two 3.12m supply risers.
box(-21.32,0,-.235,55.36,45,.47,Gr)
box(-49.14,0,4.25,.28,45,8.5,graphite)
for s in (-1,1):
    box(6.26,12.025*s,4.25,.26,20.95,8.5,Ti)
    box(-21.32,s*22.63,4.25,55.36,.26,8.5,Ti)
    for i in range(11):
        x=3.78-5.01*i
        box(x,s*22.37,4.07,4.955,.22,4.94,graphite,.33,'Y')
        box(x,s*22.21,4.07,4.79,.13,4.716,Ti,.28,'Y')
        box(x,s*22.105,4.398,3.95,.09,.625,Fe,.132,'Y')
        box(x,s*22.04,4.399,3.34,.045,.107,warm if s>0 else cool)
        for j in range(6):box(x-1.25+.185*j,s*22.106,2.33,.1,.093,.46,Fe)
    for i in range(4):
        y=s*(4.6+i*5)
        box(6.14,y,4.172,.39,4.76,6.74,Fe,.32,'X')
        box(5.917,y,4.172,.15,4.337,6.255,Ti,.265,'X')
        box(5.802,y,3.91,.11,3.82,1.586,graphite,.157,'X')
        text(('NX-S  /  N3' if s>0 else 'NX-M  /  N4') if i==1 else 'NX', (5.735,y,3.91),2.96 if i==1 else 1.486,.561 if i==1 else .926,orange if s>0 else mint,'-X')
    for y in [2.8,8.3,13.9,19.47]:
        box(-48.863,s*y,4.065,.236,5.18,7.706,Fe,.277,'X')
        box(-48.673,s*y,4.314,.206,4.914,6.803,Ti,.214,'X')
        for d in (-1,1):box(-48.533,s*y+2.06*d,4.153,.092,.128,5.82,warm if s>0 else cool)
    barrier((-47.87,21.48*s),(5.22,21.48*s))
    barrier((5.22,21.48*s),(5.22,3.47*s))
barrier((-47.87,-21.48),(-47.87,21.48))
box(6.26,0,5.9,.26,3.10,5.2,Ti)
for x,w in ((-28,42),(1.68,9.36)):box(x,0,8.635,w,45,.27,Fe)
for y,d in ((0,30),(20.75,3.5),(-20.75,3.5)):box(-5,y,8.635,4,d,.27,Fe)
for s in (-1,1):
    def flange(p,z):
        pts=[]
        for i in range(32):
            a=math.tau*i/32
            x,y=math.cos(a),math.sin(a)
            r=p if p else 2/max(abs(x),abs(y))
            pts.append((-5+x*r,17*s+y*r,z))
        return pts
    strip([flange(r,z) for r,z in ((0,8.5),(0,8.77),(1.56,8.77),(1.56,8.5))],Fe,[False,False,True,False],True)
    turned(-5,17*s,[(1.785,8.349),(1.785,8.497),(1.306,8.497),(1.306,8.349)],Ti,closed=True)

# Paired lattice girders with recessed, baffled line fittings.
for i in range(8):
    x=-2.52 if i==1 else 3.21-7.215*i
    for s in (-1,1):
        box(x,21.978*s,4.201,.442,.654,8.392,Fe)
        beam((x,21.8*s,5.985),(x,19.55*s,7.97),.514,.392,Ti)
        box(x,s*21.566,4.29,.229,.126,2.657,Ti)
    for z in [7.544,8.322]:box(x,0,z,.461,44.36,.207,Ti)
    for j in range(28):
        y=-21.63+1.545*j
        beam((x,y,7.627 if j%2==0 else 8.251),(x,y+1.545,8.251 if j%2==0 else 7.627),.166,.162,Fe)
    for y in (-17,-9,0,9,17):
        if i==1 and abs(y)==17:continue
        box(x,y,7.282,.644,5.84,.330,graphite,.152)
        box(x,y,7.125,.524,5.671,.128,Ti,.095)
        for d in (-1,1):box(x+.122*d,y,7.055,.142,5.358,.025,glow)
        if abs(y)==9 or (abs(y)==17 and i in (3,5)) or y==0:
            light(x,y,6.687,pale if y==0 else ([255,215,183] if y>0 else [180,236,255]),1050,10.7)
for s in (-1,1):
    for yy in (2.92,11.13,19.9):
        box(-21.32,yy*s,7.957,55.192,.422,.406,Fe)
        for d in (-1,1):pipe((-48.95,yy*s+.32*d,7.964),(6.3,yy*s+.32*d,7.964),.08,grey)
finish('SM_B1_Shell',True)
place('SM_B1_Shell')

# Flat signage has no collision. Central express lane, fan-outs and AGV bays.
for s in (-1,1):
    tint=orange if s>0 else mint
    led=warm if s>0 else cool
    for y,w in ((3.404,.18),(3.716,.062),(11.517,.122),(14.324,.122),(18.506,.101),(20.93,.101)):
        box(-20.41,s*y,.006,49.724,w,.009,tint)
    for y in (3.14,10.94,18.081):
        for i in range(20):box(2.51-2.43*i,y*s,.007,1.12,.082,.011,white)
    for i in range(7):
        x=-2.21-6.31*i
        box(x,3.407*s,.016,1.068,.123,.012,led)
        for y in (12.87,19.736):
            for d in (-1,1):
                beam((x,y*s,.01),(x+.453,y*s+d*.386,.01),.112,.011,tint)
    for y in (6.77,16.912):
        box(-2.39,s*y,.012,.163,5.242,.017,tint)
        for i in range(10):beam((-2.208,y*s-2.39+i*.51,.011),(-1.671,y*s-2.07+i*.51,.011),.166,.013,tint)
    for xx in (-10.77,-25.47,-39.21):
        for zz in (1.4,7.326,.212):
            box(xx,22.19*s,zz,11.34,.435,.188,Fe)
    # Canted wayfinding blade projecting from each edge of the spine.
    for x in (-9.295,-25.455):
        y=s*5.27
        for t in (-1,1):box(x,y+1.466*t,6.57,.128,.117,1.64,Fe)
        box(x,y,5.719,.185,3.78,1.109,Ti,.133,'X')
        box(x+.118,y,5.717,.098,3.603,.958,black,.097,'X')
        box(x+.187,y+1.621*s,5.716,.035,.116,.73,led)
        text('NX-S  /  N3' if s>0 else 'NX-M  /  N4',(x+.191,y,5.71),2.91,.484,led)
for x in (-5.06,-20.55,-32.533):
    for j in (0,1):
        for s in (-1,1):beam((x+j*.786,0,.014),(x+j*.786+.612,1.13*s,.014),.185,.011,white)
text('NX',(.253,0,.015),3.442,2.465,white,'deck')
text('STORE',(-2.44,0,.015),3.68,.724,grey,'deck')
finish('SM_B1_Wayfinding')
place('SM_B1_Wayfinding')

def inventory(draw,point):
    start=len(P)
    pallet()
    draw()
    for i in range(start,len(P)):
        P[i]=tuple(a+b*1.197 for a,b in zip(point,P[i]))

for s,key,draw in [(1,'Steel',billets),(-1,'Kits',kits)]:
    tint,led=(orange,warm) if s>0 else (mint,cool)
    # A complete six-bay cassette. Shared across the repeated rack islands.
    for x in (-3.372,-1.124,1.124,3.372):
        for d in (-1,1):
            box(x,d*.904,.298,.302,.348,.596,Fe,.054)
            box(x,d*.904,2.527,.171,.199,4.952,Ti,.029)
            box(x,d*1.001,2.714,.089,.023,4.332,graphite)
            if abs(x)>3:
                box(x,d*.89,.874,.311,.355,1.248,tint,.064)
                for z in (.619,1.124):box(x,d*.89,z,.321,.365,.116,black,.046)
                box(x,d*.904,4.979,.244,.274,.216,graphite)
        box(x,0,4.881,.173,2.102,.18,Ti)
    for z in (.426,2.613):
        box(0,0,z,6.937,2.156,.162,Fe,.086)
        for d in (-1,1):
            box(0,d*1.082,z,.0+6.953,.101,.265,tint,.066,'Y')
            box(0,d*.773,z+.102,6.844,.079,.077,Ti)
            for j in (-1,0,1):
                x=j*2.248
                box(x,d*1.139,z,1.36,.043,.223,black,.047,'Y')
                for i in (0,1,2):box(x-.49+.111*i,d*1.164,z,.069,.022,.087,led)
                box(x+.277,d*1.164,z,.51,.014,.093,grey)
                for i in (0,1,2,3):box(x+.115+.076*i,d*1.173,z,.031,.009,.094,white)
        for j in (-1,0,1):
            inventory(draw,(j*2.248,0,z+.081))
    for d in (-1,1):
        box(0,d*.942,4.781,6.958,.26,.266,Ti,.076,'Y')
        box(0,d*1.081,4.806,6.464,.024,.084,led)
        for x in (-3.546,3.546):
            beam((x,.81*d,.714),(x,-.81*d,2.585),.087,.069,Fe)
            beam((x,-.81*d,2.629),(x,.81*d,4.645),.087,.069,Fe)
            box(x,0,2.407,.161,2.111,.415,tint,.088,'X')
        for z in (.31,.856):
            box(d*3.693,0,z,.116,2.224,.123,orange,.044,'X')
        for y in (-1.042,1.042):
            box(d*3.693,y,.493,.131,.131,.986,Fe)
            box(d*3.693,y,.991,.148,.157,.103,led)
    name='SM_B1_Rack_'+key
    finish(name,True)
    for y in (7.821,16.649):
        for x in ((-8.65,-18.9,-29.15,-39.4) if y<8 else (-19.071,-29.167)):
            place(name,x,s*y)

    # Moving product exits the vertical press and travels to a robot transfer tray.
    for d in (-1,1):
        for x in (-1.257,1.257):
            box(x,1.334*d,3.777,.363,.416,7.554,Ti,.058)
            box(x,d*1.334,.667,.567,.562,1.334,Fe,.097)
            box(x,d*1.557,3.64,.161,.067,3.983,led)
            box(x,d*1.334,6.916,.536,.568,.781,tint,.078)
            pipe((x,d*1.028,1.019),(x,d*1.028,6.731),.081,Fe)
        box(-3.53,.887*d,.682,8.876,.181,.508,Fe,.087,'Y')
        box(-3.53,1.009*d,.697,8.718,.075,.176,tint)
        for i in range(6):box(-1.379-i*1.13,1.051*d,.696,.65,.026,.068,led)
        for x in (-7.522,-4.531,-2.179):
            box(x,d*.733,.376,.347,.456,.752,Ti,.073)
            box(x,d*.733,.134,.486,.669,.267,Fe,.057)
        box(.045,d*1.446,5.928,3.173,.238,1.156,graphite,.164,'Y')
        text('F4' if s>0 else 'F5',(.045,d*1.576,5.928),1.261,.607,led,'+Y' if d>0 else '-Y')
        box(-.026,d*1.446,5.491,2.504,.289,.063,tint)
    box(-3.53,0,.613,8.932,1.705,.335,black)
    for i in range(32):pipe((.741-.271*i,-.814,.817),(.741-.271*i,.814,.817),.103,grey)
    for z,r,h,mat in [(7.726,1.572,.546,Fe),(7.374,1.517,.156,tint),(7.186,1.461,.176,Ti),
                      (6.893,1.408,.406,graphite),(6.637,1.451,.112,led),(6.405,1.593,.334,Fe)]:
        turned(0,0,[(r,z-h/2),(r,z+h/2),(1.12,z+h/2),(1.12,z-h/2)],mat,closed=True)
    name='SM_B1_Unloader_'+key
    finish(name,True)
    place(name,-5,s*17)
    unload['F4' if s>0 else 'F5']=[world(-5,s*17,.92),world(-12,s*17,.92)]
    light(-6.217,s*17,4.477,peach if s>0 else green,533,7.26)
    for lane in (12.855,19.677):
        carriers.append([world(-11.933,s*lane),world(-31.5 if lane<13 else -24.223,s*lane),'SM_Cargo_'+key])

def terminal(code,title,tint,led):
    # Independent plinth, backlit signal mast, operator's reader and printed fascia.
    box(-.207,0,.079,2.85,3.96,.158,Fe,.437)
    box(-.207,0,.173,2.68,3.731,.068,graphite,.367)
    for d in (-1,1):
        box(-.18,1.629*d,.221,1.873,.081,.038,led)
        box(-.998,1.253*d,3.346,.39,.442,6.296,Ti,.088)
        box(-.779,1.253*d,3.612,.093,.255,5.675,black,.046)
        box(-.711,1.253*d,3.512,.055,.115,5.169,led,.023)
        box(-.998,1.253*d,.732,.588,.649,1.093,Fe,.101)
        box(-.998,1.253*d,6.547,.511,.526,.289,tint,.079)
        for z in (1.069,4.383,5.604):box(-.998,1.253*d,z,.536,.551,.213,graphite,.061)
    box(-.983,0,3.002,.249,2.273,5.43,Fe,.181,'X')
    box(-.828,0,3.128,.136,1.944,4.791,graphite,.171,'X')
    box(-.743,0,3.215,.053,1.756,1.756,tint,.251,'X')
    number = 'N'+str(2+'BCD'.index(code))
    text(number,(-.702,0,3.211),1.32,1.02,black)
    box(-.786,0,4.937,.562,3.771,1.364,Ti,.238,'X')
    box(-.437,0,4.937,.193,3.563,1.129,black,.161,'X')
    text('AUTH-'+number,(-.329,0,4.993),2.822,.532,led)
    box(-.319,0,4.567,.027,2.943,.048,tint)
    box(-.712,0,2.052,.147,2.035,.474,Ti,.064,'X')
    text(title,(-.628,0,2.053),1.716,.185,black)
    for d in (-1,1):
        box(.241,d*.741,.732,.576,.321,1.114,Ti,.066)
        box(.539,d*.741,.769,.051,.178,.591,graphite)
        box(.581,d*.741,.875,.044,.062,.211,led)
    box(.148,0,.605,.497,1.287,.762,Fe,.093)
    box(.398,0,.759,.042,.965,.524,black,.065,'X')
    for j in range(5):box(.425,0,.572+j*.081,.038,.839,.041,grey)
    box(.292,0,1.195,.912,2.112,.343,graphite,.149)
    box(.273,0,1.392,.901,2.062,.129,Ti,.108)
    box(.497,0,1.472,.312,1.397,.049,black,.048)
    for j in range(10):
        for i in range(3):box(.412+.086*i,-.401+.094*j,1.509,.063,.069,.028,grey if j else led)
    box(.481,.548,1.511,.213,.117,.039,led,.029)
    box(-.033,0,1.661,.249,1.792,.665,Fe,.085,'X')
    box(.104,0,1.657,.062,1.664,.557,black,.056,'X')
    box(.147,.537,1.682,.022,.382,.369,tint,.038,'X')
    text(number,(.173,.537,1.681),.295,.218,black)
    text('AUTH-'+number,(.152,-.176,1.782),.832,.099,led)
    for i in range(13):box(.149,.222-.067*i,1.606,.018,.046,.103,led if i<8 else grey)
    key='SM_B1_Auth_'+code
    finish(key,True)
for code,title,tint,led,col,x,y,guards in [
    ('B','THERMAL',blue,ice,[116,201,255],-44.3,0,[(-36.7,-2.1),(-36.7,2.1),(-40.2,0)]),
    ('C','REFINERY',orange,warm,peach,-43.9,15.37,[(-36.1,13.93),(-36.1,17.25),(-39.6,15.37)]),
    ('D','ASSEMBLY',mint,cool,green,-43.9,-15.37,[(-36.1,-13.93),(-36.1,-17.25),(-39.6,-15.37)])]:
    terminal(code,title,tint,led)
    place('SM_B1_Auth_'+code,x,y)
    light(x+1.608,y,3.192,col,330,5.12)
    light(x+2.651,y,5.919,pale,831,8.719)
    auth[code]=dict(trigger=world(x+1.727,y,1.106),guards=[world(px,py) for px,py in guards])
(out/'layout.json').write_text(json.dumps(layout,indent=2),encoding='utf8')
