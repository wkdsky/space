"""Author the Noctis three-strata shaft and Fabricator cathedral kit in metres."""
from pathlib import Path
import bpy
import json
import math
import random
from mathutils import Vector, Matrix

root = Path(__file__).resolve().parents[2]
out = root / 'SourceArt/MarsSystem/Mars/Underground/NoctisCathedral'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
rng = random.Random(91073)
swatches = {'Basalt':'413c39','BasaltAsh':'504945','Ironstone':'59453b','SlagSkin':'6f4635',
            'Melt':'e04e22','Slate':'36434b','SlateBed':'46535a','Rime':'61757c',
            'Ice':'80b5c1','Cold':'2cc8e8','Shale':'795642','Ochre':'91694e',
            'Silt':'6a4d40','Steel':'505356','Carbon':'373838','Rust':'885f45',
            'Paint':'b0a594','Amber':'e8b040','Mineral':'b07849'}
swatches.update(Stone='47413e', Concrete='90887a', Grease='252322', MoltenSlag='e04e22')
mats={}
for name,color in swatches.items():
    m=bpy.data.materials.new(name)
    rgb=tuple((int(color[i:i+2],16)/255)**2.2 for i in (0,2,4))+(1,)
    m.diffuse_color=rgb
    m.use_nodes=True
    bs=next(n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
    bs.inputs['Base Color'].default_value=rgb
    bs.inputs['Roughness'].default_value=.34 if name=='Ice' else .92
    bs.inputs['Specular IOR Level'].default_value=.19
    mats[name]=m
verts,faces,inks=[],[],[]
models={}
stats={}
def piece(points,polys,ink):
    start=len(verts)
    verts.extend(points)
    faces.extend(tuple(start+i for i in f) for f in polys)
    inks.extend([ink]*len(polys) if isinstance(ink,str) else ink)
def rings(rows,ink):
    n=len(rows[0])
    polys=[tuple(reversed(range(n))),tuple(range((len(rows)-1)*n,len(rows)*n))]
    polys.extend((i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j) for i in range(len(rows)-1) for j in range(n))
    piece([p for row in rows for p in row],polys,ink)
def tube(a,b,r,ink,n=6,end=None,phase=0):
    a,b=Vector(a),Vector(b)
    basis=(b-a).to_track_quat('Z','Y').to_matrix()
    rings([[p+basis@Vector((radius*math.cos(j*math.tau/n+phase),radius*math.sin(j*math.tau/n+phase),0)) for j in range(n)] for p,radius in ((a,r),(b,r if end is None else end))],ink)
def beam(a,b,w,h,ink):
    a,b=Vector(a),Vector(b)
    basis=(b-a).to_track_quat('Z','Y').to_matrix()
    rings([[p+basis@Vector((s*w/2,t*h/2,0)) for s,t in ((-1,-1),(1,-1),(1,1),(-1,1))] for p in (a,b)],ink)
def rock(p,r,ink,n=7,lean=.15):
    x,y,z=p
    sx,sy,sz=r
    contour=[(math.cos(i*math.tau/n)*rng.uniform(.8,1),math.sin(i*math.tau/n)*rng.uniform(.83,1)) for i in range(n)]
    rings([[(x+sx*(a*s+offset),y+sy*b*s,z+sz*(h+rng.uniform(-.05,.05))) for a,b in contour] for h,s,offset in ((0,.80,0),(.45,1,.03),(.96,.63,lean))],ink)
def finish(name,limit=2200):
    key='SM_Noctis_'+name
    mesh=bpy.data.meshes.new(key)
    # UE FBX mirrors the second horizontal axis. Author in UE local coordinates.
    mesh.from_pydata([(p[0],-p[1],p[2]) for p in verts],[],[f[::-1] for f in faces])
    slots=list(dict.fromkeys(inks))
    for s in slots:mesh.materials.append(mats[s])
    for f,s in zip(mesh.polygons,inks):f.material_index=slots.index(s)
    mesh.update()
    uv = mesh.uv_layers.new(name='Surface')
    for face in mesh.polygons:
        axes = sorted(range(3), key=lambda a: abs(face.normal[a]))[:2]
        for idx in face.loop_indices:
            p = mesh.vertices[mesh.loops[idx].vertex_index].co
            uv.data[idx].uv = (p[axes[0]] / 2, p[axes[1]] / 2)
    obj=bpy.data.objects.new(key,mesh)
    scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    mesh.calc_loop_triangles()
    count=len(mesh.loop_triangles)
    assert count<=limit,(key,count)
    bpy.ops.export_scene.fbx(filepath=str(out/(key+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE')
    models[name]=obj
    stats[name]=count
    verts.clear();faces.clear();inks.clear()

def box(x,y,z,sx,sy,sz,ink):
    rings([[(x+a*sx/2,y+b*sy/2,z+c*sz/2) for a,b in ((-1,-1),(1,-1),(1,1),(-1,1))] for c in (-1,1)],ink)

def polar(r,a,z):
    return (r*math.cos(a),r*math.sin(a),z)

def band(outer,inner,z0,z1,ink,n=32,phase=0):
    rows=[[polar(r,math.tau*i/n+phase,z) for i in range(n)] for r,z in ((outer,z0),(outer,z1),(inner,z1),(inner,z0))]
    piece(sum(rows,[]),[(j*n+i,j*n+(i+1)%n,((j+1)%4)*n+(i+1)%n,((j+1)%4)*n+i) for j in range(4) for i in range(n)],ink)

def section(a,b,width,height,ink):
    # Transported rectangular cross-section, with its broad flange horizontal.
    a,b=Vector(a),Vector(b)
    delta=b-a
    side=delta.cross(Vector((0,0,1))).normalized()
    if side.length<.1:side=Vector((1,0,0))
    up=side.cross(delta).normalized()
    rings([[p+width*.5*s*side+height*.5*t*up for s,t in ((-1,-1),(-1,1),(1,1),(1,-1))] for p in (a,b)],ink)

for stage,surface in enumerate(('Ironstone','Slate','Basalt')):
    h=6
    n=20
    # Matching rim positions stitch any two modules. Slipped middle beds create broad fracture planes.
    rows=[]
    for j,(rr,z) in enumerate(((6.12,0),(6.27,2.75),(6.12,6))):
        rows.append([polar(rr+(.18*math.sin(i*4.3+stage) if j==1 else 0),math.tau*i/n,z+(.54*math.sin(i*2.5+stage) if j==1 else 0)) for i in range(n)])
    for j in range(2):
        for i in range(n):
            p,q=i,(i+1)%n
            piece([rows[j][p],rows[j][q],rows[j+1][q],rows[j+1][p]],[(0,3,2,1)],surface if (i+2*j)%5 else ('Rust','SlateBed','BasaltAsh')[stage])
    band(6.14,5.78,.13,.36,'Steel',20)
    band(6.18,5.88,3.47,3.63,'Carbon',20)
    for i in range(12):
        a=i*math.tau/12
        tube(polar(5.77,a,.245),polar(5.71,a,.245),.068,'Paint',6)
        if stage==0:section(polar(5.93,a,.43),polar(6.01,a+.10,3.4),.21,.17,'Rust')
        if stage==1:
            for da,r in ((-.026,.088),(.02,.13)):tube(polar(5.82,a+da,0),polar(5.82,a+da,6),r,'Steel',8)
        if stage==2:
            for j in range(3):
                section(polar(5.96,a+j*.032,1+j*.43),polar(5.96,a+(j+1)*.032,1+(j+1)*.43),.055,.085,'MoltenSlag')
    finish('CageWall_'+('UpperStratum','MidStratum','LowerStratum')[stage])
# A deep steel coffer surrounds a recessed ladder and its lit hood.
for y in (-.94,.94):
    box(.24,y,1.60,.63,.19,3.24,'Steel')
    tube((.05,y*.70,.15),(.05,y*.70,2.98),.07,'Rust',8)
    for z in (.27,1.55,2.84):tube((-.10,y,z),(-.15,y,z),.085,'Paint',6)
for i in range(10):tube((.03,-.69,.29+i*.275),(.03,.69,.29+i*.275),.042,'Paint',7)
box(.65,0,1.57,.16,1.95,3.24,'Carbon')
box(.22,0,3.22,.85,2.17,.24,'Steel')
box(-.22,0,3.14,.08,1.05,.07,'Amber')
finish('CagePortalFrame')
tube((0,0,-.34),(0,0,-.025),5.76,'Carbon',32)
band(5.76,3.73,-.025,.008,'Steel')
for i in range(24):
    a=i*math.tau/24
    section(polar(.18,a,.016),polar(3.78,a,.016),.048,.034,'Steel')
    if i%6 in (0,5):continue
    tube(polar(4.48,a,0),polar(4.48,a,1.15),.068,'Rust')
    for z in (.48,1.12):section(polar(4.48,a,z),polar(4.48,a+math.tau/24,z),.071,.08,'Steel')
for z,rr in ((-.15,5.8),(.04,3.8)):band(rr,rr-.11,z,z+.09,'Rust')
finish('CagePlatformRing',2800)

# Ten-metre airlock with a single walk-through front opening and a sealed back.
box(0,0,-.14,10.1,8.2,.28,'Steel')
box(0,0,5,10.15,8.2,.25,'Carbon')
box(-5,0,2.48,.25,8.2,5,'Steel')
for side in (-1,1):
    box(0,side*4,2.48,10.1,.22,5,'Steel')
    box(5,side*3,2.48,.3,2,5,'Steel')
    for i in range(6):
        x=-4.65+i*1.84
        box(x,side*3.79,2.4,.22,.38,4.82,'Carbon')
        section((x,side*3.68,3.96),(x,side*3.06,4.78),.25,.27,'Rust')
        box(x,side*3.54,2.78,.43,.10,.18,'Amber')
    for z in (.55,.79,1.03):tube((-4.8,side*3.73,z),(4.8,side*3.73,z),.085,'Rust')
box(4.98,0,4.50,.32,4,1,'Carbon')
for i in range(12):
    for s in (-1,1):
        section((-4.6+i*.78,s*1.78,.018),(-4.34+i*.78,s*2.08,.018),.10,.029,'Paint')
finish('BufferAirlock',1600)

# Flat-topped, concentric faceted crown, with broad keyed voussoirs.
n=32
phase=math.pi/n
levels=((24,0),(24,4.12),(23.82,10.8),(22.8,17.8),(18,21.9),(13.4,22.95),(7.2,23.66),(2.8,24))
rows=[]
for j,(r,z) in enumerate(levels):
    rows.append([polar(r+(.29*math.sin(i*3.13+j) if 1<j<6 else 0),phase+i*math.tau/n,z+(.53*math.sin(i*2.2+j) if 1<j<5 else 0)) for i in range(n)])
for j in range(len(rows)-1):
    for i in range(n):
        a,b=i,(i+1)%n
        if j==0 and i in (15,31):continue
        piece([rows[j][a],rows[j][b],rows[j+1][b],rows[j+1][a]],[(0,3,2,1)],('Basalt','Stone','Basalt','BasaltAsh','Stone')[(i//3+2*j)%5])
piece(rows[-1],[tuple(reversed(range(n)))],'Stone')
for i in range(16):
    a=phase+i*math.tau/16
    for (r,z),(r2,z2) in zip(levels[3:-2],levels[4:-1]):
        section(polar(r-.12,a,z-.20),polar(r2-.12,a,z2-.20),.78,.40,'Stone')
# East freight pocket and west airlock interface. The annular passage is sealed at its outer end.
for s in (-1,1):
    for side in (-1,1):box(s*(25.35 if s==1 else 24.93),side*2.40,2.05,3.15 if s==1 else 2.25,.19,4.13,'Steel')
    box(s*(25.35 if s==1 else 24.93),0,4.14,3.15 if s==1 else 2.25,4.94,.24,'Carbon')
    if s==1:box(26.89,0,2.02,.22,4.92,4.15,'Carbon')
# Eroded columnar basalt exposures interrupt the wall at the geological bedding breaks.
for i in range(32):
    a=(i+.5)*math.tau/32
    if abs(math.sin(a))<.15:continue
    for j in range(3):
        t=a+(j-1)*.043
        rise=3.3+4.2*(.5+.5*math.cos(i*.73))+1.8*math.sin(i*1.9+j)
        tube(polar(22.74+j*.12,t,-.18),polar(22.99+j*.12,t+.018,rise),.99+j*.11,('Basalt','Stone','BasaltAsh')[(i+j)%3],6,.63+.20*j,.18*i)
    if i%2==0:
        section(polar(22.95,a-.09,11.8+.55*math.sin(i)),polar(22.85,a+.10,12.10+.55*math.sin(i)),.84,.51,'Basalt')
for i in range(6):
    a=math.tau*(i+.5)/6
    tube(polar(13.25,a,21.99),polar(13.25,a,23.08),1.66,'BasaltAsh',8,2.22)
finish('CathedralDome',4500)
band(24.12,7.92,-.35,0,'Stone',64)
for s in (-1,1):box(s*(25.35 if s==1 else 24.91),0,-.17,3.18 if s==1 else 2.30,4.95,.34,'Steel')
finish('CathedralFloor')
# Faceted pedestal with separate plinth, chamfered pier, banded formwork and rock buttresses.
for z,h,r1,r2,mat in [(0,.72,1.92,1.88,'Stone'),(.72,2.46,1.65,1.21,'Concrete'),(3.18,15.6,1.22,1.10,'Concrete'),(18.78,2.44,1.12,1.61,'Concrete'),(21.22,.78,1.65,1.68,'Stone')]:
    tube((0,0,z),(0,0,z+h),r1,mat,8,r2,math.pi/8)
for i in range(7):
    a=i*math.tau/7
    rock(polar(1.28,a,-.03),(.72,.78,2.4+.78*math.sin(i*3.2)),'Basalt',6)
for z in (3.23,8.45,13.6,18.76):band(1.24-(z-3)*.005,1.04,z,z+.11,'Rust',8,math.pi/8)
for y in (-.39,.39):tube((-1.10,y,3.20),(-1.02,y,20),.075,'Steel')
finish('CathedralPillar',1100)
# Recessed slag bath, load-bearing perimeter and flush, open slotted center grate.
band(8.08,6.43,-.44,-.016,'Rust',48)
band(6.52,6.29,-.91,-.02,'Carbon',48)
tube((0,0,-1.12),(0,0,-.84),6.51,'MoltenSlag',48)
for i in range(22):
    a=i*2.39996
    r=1.3+4.66*math.sqrt(i/22)
    rock(polar(r,a,-.84),(.36+.2*math.sin(i)**2,.65,.085),'SlagSkin',5)
for i in range(-16,17):
    y=i*.38
    dx=math.sqrt(6.50**2-y*y)
    box(0,y,-.075,dx*2,.10,.14,'Steel')
for x in (-4.4,-2.2,0,2.2,4.4):box(x,0,-.22,.21,2*math.sqrt(6.4**2-x*x),.27,'Carbon')
for i in range(48):
    a=i*math.tau/48
    section(polar(6.62,a,.013),polar(7.88,a,.013),.12,.028,'Steel')
for i in range(16):
    a=i*math.tau/16
    for r in (6.68,7.77):tube(polar(r,a,.01),polar(r,a,.04),.094,'Paint',6)
finish('CrucibleHearth',3400)
# Dropped middle span and pitched, sheared right truss. Wheel bogies remain at the ends.
nodes=[(-16,0,0),(-12,0,-.16),(-8,0,-.30),(-4,.15,-1.08),(0,.42,-3.28),(4,.65,-4.32),(8,.85,-4.66),(12,1.05,-5.4)]
for sign in (-1,1):
    for j,(a,b) in enumerate(zip(nodes,nodes[1:])):
        x,y,z=a;xx,yy,zz=b
        for lift in (0,2.05):section((x,y+sign*1.18,z+lift),(xx,yy+sign*1.18,zz+lift),.34,.37,'Rust')
        section((x,y+sign*1.18,z),(xx,yy+sign*1.18,zz+2.05),.17,.22,'Steel')
        section((x,y+sign*1.18,z),(x,y+sign*1.18,z+2.05),.17,.22,'Steel')
        if sign==1:section((x,y-1.2,z),(x,y+1.2,z),.24,.24,'Carbon')
for x in (-13,-11):
    for y in (-1.32,1.32):tube((x,y-.13,-.35),(x,y+.13,-.35),.60,'Carbon',12)
box(-3.2,0,-1.26,2.6,2.90,.64,'Steel')
finish('CollapsedGantry',1400)
for i in range(5):
    dx=(i-2)*.27
    pts=[(dx,0,0),(dx+.28,.25,-2.1),(dx+.48,.67,-5.4),(dx+.45,1.40,-8.3),(dx+.79,2.15,-10.2-i*.49)]
    for a,b in zip(pts,pts[1:]):tube(a,b,.095 if i%2 else .13,'Grease',6)
for z,y in ((-.45,.06),(-2.3,.31),(-5.2,.64)):box(.29,y,z,1.55,.32,.15,'Steel')
finish('CableWaterfall',800)
for s in (-1,1):
    box(0,s*2.26,2.04,.81,.50,4.12,'Steel')
    box(-.48,s*2.35,2.04,.20,.35,4.28,'Carbon')
    tube((-.55,s*2.33,.52),(-.55,s*2.33,3.50),.12,'Rust',8)
    for z in (.26,1.03,3.15,3.88):tube((-.57,s*2.25,z),(-.65,s*2.25,z),.12,'Paint',6)
box(0,0,4.28,.95,5.12,.53,'Steel')
for i in range(9):section((-.49,-2.10+i*.48,4.08),(-.49,-1.89+i*.48,4.44),.15,.040,'Ochre')
finish('NorthFreightDoor',1400)
box(0,0,1.99,.26,2.02,3.98,'Steel')
for z in (.39,2.03,3.56):box(-.165,0,z,.10,1.97,.13,'Rust')
for i in (-1,1):section((-.18,-.88,2+i*.22),(-.18,.84,2+i*1.3),.13,.10,'Carbon')
finish('FreightLeaf',350)
for i,obj in enumerate(models.values()):obj.location=((i%4)*54,(i//4)*54,0)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'NoctisCathedral.blend'))
(out/'layout.json').write_text(json.dumps(dict(triangles=stats,colors=swatches),indent=2))

