"""Build the low-poly Noctis loading and junction modules, in metres."""
import bpy
import bmesh
import json
import math
import os
import random
from mathutils import Matrix, Vector
from pathlib import Path

root = Path(__file__).resolve().parents[2]
out = root / "SourceArt/MarsSystem/Mars/Underground/NoctisJunction"
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
rng = random.Random(7036)
colors = ["494847","939592","ab7039","9e9786","343638","504e4c","b58247","84674f",
          "605b56","56534e","bf9043","42454a","645951","6a6057","aaa79a","d7e9ef"]
mat = bpy.data.materials.new("Noctis matte iron and basalt")
mat.use_nodes = True
shader = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
shader.inputs["Roughness"].default_value = .78
tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
tex.image = bpy.data.images.load(str(out.parent / "NoctisExits/T_Noctis_MatteFinish.png"))
mat.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
band = bpy.data.materials.new("Branch enamel")
band.diffuse_color = (.73,.18,.038,1)
rock = bpy.data.materials.new("Quarried charcoal basalt")
rock.use_nodes = True
surface = next(n for n in rock.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
rock.diffuse_color = (.065,.057,.051,1)
surface.inputs["Base Color"].default_value = rock.diffuse_color
surface.inputs["Roughness"].default_value = .93
surface.inputs["Specular IOR Level"].default_value = .19
export_names = set(os.environ.get("NOCTIS_EXPORT_MESHES", "").split())
vertices, polygons, tiles = [], [], []
models, stats = {}, {}
def piece(v, f, tile):
    offset = len(vertices)
    vertices.extend(v)
    polygons.extend(tuple(offset+i for i in face) for face in f)
    tiles.extend(tile if isinstance(tile,list) else [tile]*len(f))
def rings(rows,tile):
    n=len(rows[0])
    faces=[tuple(reversed(range(n))),tuple(range((len(rows)-1)*n,len(rows)*n))]
    faces.extend((k*n+i,k*n+(i+1)%n,(k+1)*n+(i+1)%n,(k+1)*n+i)
                 for k in range(len(rows)-1) for i in range(n))
    piece([v for row in rows for v in row],faces,tile)
def box(p,size,tile,cut=.06,rot=None):
    x,y,z=[v/2 for v in size]
    b=min(x,y)*cut
    corners=[(-x+b,-y),(x-b,-y),(x,-y+b),(x,y-b),(x-b,y),(-x+b,y),(-x,y-b),(-x,-y+b)] if b else [(-x,-y),(x,-y),(x,y),(-x,y)]
    r=rot if rot is not None else Matrix.Identity(3)
    rings([[Vector(p)+r@Vector((i,j,k)) for i,j in corners] for k in (-z,z)],tile)
def beam(a,b,w,d,tile):
    a,b=Vector(a),Vector(b)
    box((a+b)/2,(w,d,(a-b).length),tile,0,(b-a).to_track_quat('Z','Y').to_matrix())
def tube(a,b,r,tile,n=10,r2=None):
    a,b=Vector(a),Vector(b)
    m=(b-a).to_track_quat('Z','Y').to_matrix()
    rings([[c+m@Vector((rad*math.cos(i*math.tau/n),rad*math.sin(i*math.tau/n),0)) for i in range(n)]
           for c,rad in [(a,r),(b,r if r2 is None else r2)]],tile)
def done(name,limit):
    name='SM_Noctis_'+name
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(vertices,[],polygons)
    mesh.materials.append(mat)
    extras={}
    for tile,material in [(-1,band),(-2,rock)]:
        if tile in tiles:
            extras[tile]=len(mesh.materials)
            mesh.materials.append(material)
    uv=mesh.uv_layers.new(name='Matte swatch')
    for face,t in zip(mesh.polygons,tiles):
        face.material_index=extras.get(t,0)
        for i in face.loop_indices:uv.data[i].uv=((t%4+.5)/4,(3-t//4+.5)/4)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges),name
    bm.to_mesh(mesh)
    bm.free()
    obj=bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    mesh.calc_loop_triangles()
    count=len(mesh.loop_triangles)
    assert count<=limit,(name,count,limit)
    if not export_names or name[10:] in export_names:
        bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE')
    stats[name]=count
    models[name[10:]]=obj
    vertices.clear()
    polygons.clear()
    tiles.clear()

# Tightly contiguous triangular slabs, with the rear face of each row buried.
def panel(rows,back):
    for row,nxt in zip(rows,rows[1:]):
        for j in range(len(row)-1):
            a,b,c,d=row[j],row[j+1],nxt[j+1],nxt[j]
            for tri in [(a,b,c),(a,c,d)]:
                rings([tri,[Vector(p)+Vector(back) for p in tri]],-2)
rows=[]
for j,z in enumerate([-.35,1.5,3.65,5.4]):
    rows.append([(x+(rng.uniform(-.42,.42) if 0<i<4 else 0),
                  rng.uniform(.06,.55) if i not in (0,4) else .2,z+(rng.uniform(-.38,.38) if 0<i<4 and j in (1,2) else 0))
                  for i,x in enumerate([-2,-1.1,0,1.2,2])])
panel(rows,(0,-.8,0))
box((0,.30,2.50),(.57,.68,5.30),5,.42)
box((0,.59,2.52),(.29,.19,5.28),11,.34)
for z in (.48,3.55,4.9):
    box((0,.62,z),(.49,.17,.16),9,.35)
    for x in (-.16,.16):tube((x,.67,z),(x,.745,z),.046,11,6)
done("LoadingWallSeg",1800)
# One four-metre-long vault bay spans the 24-m hall.
roof=[(-12.3,5.28),(-9.2,6.55),(-5.3,7.37),(0,7.68),(5.3,7.37),(9.2,6.55),(12.3,5.28)]
panel([[(x,y,z) for y,z in roof] for x in (-2,0,2)],(0,0,.35))
for (y,z),(yy,zz) in zip(roof,roof[1:]):
    beam((0,y,z-.07),(0,yy,zz-.07),.32,.32,11)
done("LoadingVaultRoof",1800)
# These gables close the stepped crown over each end wall.
for (y,z),(yy,zz) in zip(roof,roof[1:]):
    face=[(0,y,5.2),(0,yy,5.2),(0,yy,zz+.26),(0,y,z+.26)]
    rings([face,[(.34,b,c) for a,b,c in face]],-2)
done("LoadingVaultGable",160)
# Sleepers anchor both rails, with rail heads just above the paving.
for y in (-.65,.65):
    box((0,y,.065),(4,.11,.10),1,0)
for x in (-1.52,-.51,.51,1.52):box((x,0,.016),(.20,1.70,.045),11,0)
done("LoadingTrack",140)
tube((-.04,0,0),(.04,0,0),.34,15,16)
done("LockLens",100)
# Rim and radial shoulders flank the flat haul surface.
box((0,0,-.26),(4,4,.52),5,0)
for x in (-1.84,1.84):box((x,0,-.015),(.12,4,.05),11,0)
done("BasaltDeck",160)
for y in (-.67,.67):
    for z,w in [(0,.36),(.42,.17),(.83,.40)]:box((0,y,z),(20,w,.14 if w>.2 else .85),11 if z!=.83 else 2,0)
    for x in (-9.45,9.45):tube((x,y-.19,-.08),(x,y+.19,-.08),.27,1,10)
for x in range(-9,10,2):
    beam((x,-.65,.7),(x+1,.65,.7),.1,.1,1)
box((2,0,.8),(2.4,2.2,.44),2)
tube((2,-.65,.55),(2,.65,.55),.47,11,12)
for x in (1.65,2.35):tube((x,0,.4),(x,0,-2.48),.045,1,8)
box((2,0,-2.52),(1,.57,.62),2)
for a,b in [((2,0,-2.6),(2,0,-3.23)),((2,0,-3.23),(2.32,0,-3.38)),((2.32,0,-3.38),(2.51,0,-3.08))]:tube(a,b,.105,11,8)
done("OverheadCrane",1600)
# Open sheet-metal tub tilted on a skew wheelset.
tilt=Matrix.Rotation(.64,3,'X')
def cart(p):return Vector((0,0,1.22))+tilt@Vector(p)
def tubrow(x,y,z):return [cart((i*x,j*y,z)) for i,j in [(-1,-1),(1,-1),(1,1),(-1,1)]]
outer=tubrow(.94,.51,-.54)
lip=tubrow(1.39,.88,.61)
inside=tubrow(1.31,.80,.61)
bottom=tubrow(.87,.44,-.42)
for i in range(4):
    j=(i+1)%4
    rings([[outer[i],outer[j],lip[j],lip[i]],[bottom[i],bottom[j],inside[j],inside[i]]],2)
    beam(lip[i],lip[j],.12,.12,1)
box(cart((0,0,-.49)),(1.9,1.03,.1),11,0,tilt)
for x in (-.75,.75):
    tube((x,-.76,.32),(x,.76,.32),.09,11)
    for y in (-.66,.66):tube((x,y-.11,.32),(x,y+.11,.32),.32,11,10)
for i in range(24):
    x=rng.uniform(-1.7,1.7);y=rng.uniform(-2.15,-.65);r=rng.uniform(.13,.43)
    tube((x,y,0),(x+.07,y+.05,r*.9),r,rng.choice([0,5,8,11]),5,r*.57)
done("MineCartTipped",1100)
# Walk-in shed, open front and service window.
for x in (-2.2,2.2):
    box((x,0,1.4),(.12,3,2.8),9,0)
    for y in [-1.42,-.95,-.48,0,.48,.95,1.42]:box((x,y,1.36),(.19,.10,2.72),11,0)
box((0,1.50,1.4),(4.5,.13,2.8),9,0)
box((0,0,2.87),(4.95,3.58,.23),11)
for x in (-2.19,-.72,1.,2.19):box((x,-1.52,1.38),(.14,.18,2.76),2,0)
box((.73,-1.5,.54),(2.94,.18,1.08),9,0)
box((0,-1.52,2.57),(4.52,.19,.46),9,0)
box((.75,-1.51,1.10),(3.12,.48,.10),1)
box((.22,.72,1.02),(3.26,.84,.12),1)
for x in (-1.2,1.61):box((x,.73,.50),(.12,.70,1),11,0)
done("MinerShack",1200)
# Cardinal facets have a continuous lintel above each opening.
angles=[(i-.5)*math.tau/16 for i in range(17)]
def dome(i,level):
    a=angles[i]
    r,h=[(18.35,-.8),(18.0,2.35),(17.85,4.75),(16.95,6.9),(12.7,8.85),(6.55,10.48),(3.0,10.75)][level]
    if level in (1,3,4,5):
        r+=.42*math.sin(3*a+.8*level)
        h+=.34*math.cos(4*a+.7*level)
    return Vector((r*math.cos(a),r*math.sin(a),h))
for i in range(16):
    for level in range(6):
        q=[dome(i,level),dome(i+1,level),dome(i+1,level+1),dome(i,level+1)]
        spans=[(0,1)] if i%4 or level>=2 else [(0,.15),(.85,1)]
        for lo,hi in spans:
            a,b=q[0].lerp(q[1],lo),q[0].lerp(q[1],hi)
            c,d=q[3].lerp(q[2],hi),q[3].lerp(q[2],lo)
            for tri in [(a,b,c),(a,c,d)]:
                rings([tri,[Vector((p.x*1.035,p.y*1.035,p.z+.24)) for p in tri]],-2)
# Deep octagonal curb surrounds a recessed cap. The ribs follow the rock profile.
def octagon(r,z):
    return [Vector((r*math.cos(i*math.pi/4),r*math.sin(i*math.pi/4),z)) for i in range(8)]
def curb(outer,inner,bottom,top,tile):
    for i in range(8):
        j=(i+1)%8
        rings([[octagon(r,z)[k] for r,k in [(outer,i),(outer,j),(inner,j),(inner,i)]]
               for z in (bottom,top)],tile)
curb(3.62,2.74,10.30,10.96,11)
curb(3.67,2.67,10.24,10.32,9)
curb(2.76,2.39,10.54,10.80,5)
rings([octagon(2.78,10.80),octagon(2.78,11.04)],-2)
for i in range(1,16,2):
    points=[dome(i,h) for h in range(7)]
    for a,b in zip(points,points[1:]):
        a,b=[Vector((p.x*.986,p.y*.986,p.z-.16)) for p in (a,b)]
        beam(a,b,.31,.40,11)
    for p in points[1:-1]:
        box((p.x*.986,p.y*.986,p.z-.16),(.47,.47,.28),9,.35)
done("JunctionBasaltDome",3800)
# Continuous fan of peripheral basalt paving around the recessed centre.
for i in range(32):
    a=i*math.tau/32;b=(i+1)*math.tau/32
    for r,s in [(.05,7.55),(7.55,12.4),(12.4,18.55)]:
        def paving(t,r):
            return (r*math.cos(t),r*math.sin(t),-.035 if r<=12.4 else -.56)
        face=[paving(a,r),paving(a,s),paving(b,s),paving(b,r)]
        rings([face,[(x,y,z-.32) for x,y,z in face]],-2)
tube((0,0,-.35),(0,0,-.035),.07,5)
done("JunctionBasaltFloor",1800)
tube((0,0,-.21),(0,0,.035),7.5,11,8)
for i in range(8):
    a=i*math.tau/8;b=(i+1)*math.tau/8
    for r,s,tile in [(1.32,5.9,9),(6.,6.65,11),(6.70,7.35,1)]:
        face=[(d*math.cos(t),d*math.sin(t),.055) for d,t in [(r,a+.002),(s,a+.002),(s,b-.002),(r,b-.002)]]
        rings([face,[(x,y,z-.06) for x,y,z in face]],tile)
    tube((6.95*math.cos(a),6.95*math.sin(a),.045),(6.95*math.cos(a),6.95*math.sin(a),.075),.115,11,6)
tube((0,0,.03),(0,0,.08),1.28,1,8)
done("OctagonTurntable",1400)
# Gate front faces +X. Three cast circular lamp wells sit over the lintel.
for y in (-2.85,2.85):
    box((0,y,2.23),(.9,.66,4.46),11)
    box((.50,y,2.23),(.16,.8,4.46),1)
    box((0,y,.25),(1.42,1.16,.50),9)
box((0,0,4.52),(1.14,6.62,.85),11)
box((.37,0,5.09),(.58,6.5,.29),2)
for y in (-1.92,0,1.92):
    tube((.49,y,4.57),(.79,y,4.57),.50,1,12)
    tube((.78,y,4.57),(.86,y,4.57),.39,4,12)
done("MainGateFrame",1400)
box((0,0,2.05),(.43,2.58,4.1),9)
for z in (.3,1.07,1.86,2.65,3.46,3.94):
    box((.23,0,z),(.20,2.47,.19),11)
for y in (-1.16,1.16):box((.23,y,2.05),(.21,.13,3.88),1,0)
beam((.37,-.98,.5),(.37,.97,3.62),.19,.14,2)
done("MainGateLeaf",550)
for x in (0,-4.4):
    for y in (-3.18,3.18):
        beam((x,y,.08),(x+.23,y*.78,6.77),.42,.52,11)
        box((x,y,.25),(1.05,1.06,.50),9)
for y in (-3.17,3.17):
    for z in (.85,2.05,3.4):beam((0,y,z),(-4.4,y,z),.18,.15,1)
    beam((0,y,.45),(-4.25,y*.82,5.97),.23,.21,2)
    beam((-4.4,y,.45),(0,y*.82,5.97),.23,.21,11)
    beam((.24,y*.78,6.62),(-4.3,y*.78,6.62),.48,.55,11)
for z in (.77,2.05,3.4,5.7):beam((-4.4,-3,z),(-4.4,3,z),.17,.17,1)
for x in (.23,-4.18):beam((x,-2.8,6.77),(x,2.8,6.77),.58,.56,11)
tube((-2,-1.75,6.33),(-2,1.75,6.33),.67,11,12)
for y in (-1.07,1.07):tube((-2,y,6.30),(-2,y,2.83),.065,1,8)
done("CageHeadframe",1700)
# Pipe runs use a separate enamel slot for each branch's bands.
tube((0,0,0),(4,0,0),.215,11,12)
for x in (.08,3.92):
    tube((x-.065,0,0),(x+.065,0,0),.30,1,12)
    for i in range(6):
        y=.263*math.cos(i*math.tau/6);z=.263*math.sin(i*math.tau/6)
        tube((x-.08,y,z),(x+.08,y,z),.034,11,6)
for x in (.43,2.94):tube((x,0,0),(x+.39,0,0),.226,-1,12)
done("ConduitPipeStraight",600)
pts=[(.68*math.sin(i*math.pi/12),.68*(1-math.cos(i*math.pi/12)),0) for i in range(7)]
for i,(a,b) in enumerate(zip(pts,pts[1:])):tube(a,b,.224,-1 if i in (1,4) else 11,12)
done("ConduitPipeElbow",600)
tube((-.08,0,0),(.08,0,0),.273,1,12)
box((0,0,.33),(.18,.17,.24),11)
box((0,0,.50),(.46,.43,.1),2)
done("ConduitPipeBracket",600)
# A short repeating course, with staggered joints and chamfered paving arrises.
box((0,0,-.277),(4,4,.442),-2,0)
for row in range(5):
    edges = [-2,-1.0,1.0,2] if row%2 else [-2,0,2]
    for a,b in zip(edges,edges[1:]):
        box(((a+b)/2,-2+(row+.5)*.8,-.026),(b-a-.014,.788,.052),-2,.035)
done("BasaltPavers",450)
box((0,0,-.245),(32.16,24.20,.44),-2,0)
for j in range(10):
    y=-12.10+(j+.5)*2.42
    edges=[-16.08]+[x for x in range(-16+(2 if j%2 else 4),16,4)]+[16.08]
    for a,b in zip(edges,edges[1:]):
        box(((a+b)/2,y,-.016),(b-a-.019,2.401,.032),-2,.015)
done("LoadingPaving",2800)

# The enamel headers share their steel support with the gantry. Coordinates below
# are the game's tangent frame; FBX import mirrors Blender Y.
def mech(p):
    return Vector((p[0],-p[1],p[2]))
def anchored_run(points):
    path=[mech(p) for p in points]
    for a,b in zip(path,path[1:]):
        d=(b-a).normalized()
        tube(a,b,.185,11,12)
        count=max(1,math.ceil((b-a).length/2.7))
        for j in range(count):
            p=a.lerp(b,(j+.5)/count)
            tube(p-.24*d,p+.24*d,.192,-1,12)
            tube(p+.25*d,p+.33*d,.23,9,12)
    for p in path[1:-1]:
        box(p,(.45,.45,.45),11,.42)
    tip=path[-1]
    tube(tip-Vector((0,0,.14)),tip+Vector((0,0,.22)),.35,9,12)
    tube(tip-Vector((0,0,.20)),tip-Vector((0,0,.09)),.42,11,12)
def pipe_bridge(a,b):
    a,b=mech(a),mech(b)
    down=Vector((0,0,-.55))
    beam(a,b,.24,.20,11)
    beam(a+down,b+down,.22,.17,11)
    n=math.ceil((b-a).length/1.5)
    for j in range(n):
        p=a.lerp(b,j/n)
        q=a.lerp(b,(j+1)/n)
        beam(p+(down if j%2 else down*0),q+(down*0 if j%2 else down),.10,.10,9)
    for j in range(1,n,2):
        p=a.lerp(b,j/n)
        box(p+Vector((0,0,.14)),(.42,.40,.26),11,.28)
def mount(x,y,h,foot):
    box(mech((x,y,(h+foot)/2)),(.51,.56,h-foot),11,.32)
    for z in (foot+.14,h-.16):
        box(mech((x,y,z)),(.80,.82,.23),9,.27)
        for s in (-1,1):
            tube(mech((x+s*.29,y+.27,z+.08)),mech((x+s*.29,y+.27,z+.16)),.064,11,6)
for name,side in [('Furnace',1),('IceVein',-1)]:
    xx=-1.28
    anchored_run([(xx,side*17.85,5.40),(xx,side*4.18,5.40),
                  (xx,side*3.58,4.80),(xx,side*3.58,3.93)])
    pipe_bridge((xx,side*17.87,5.05),(xx,side*4.29,5.05))
    mount(xx,side*4.29,5.09,.02)
    beam(mech((xx,side*16.60,4.59)),mech((xx,side*18.16,4.99)),.40,.38,11)
    beam(mech((xx,side*16.64,4.64)),mech((xx,side*18.16,5.11)),.29,.27,9)
    box(mech((xx,side*3.81,3.72)),(.83,1.37,.43),11,.28)
    done("Header"+name,3400)
anchored_run([(-17.7,-2.06,3.42),(-15.62,-4.57,3.42),(-2.88,-4.57,3.42),
              (-2.26,-4.57,2.80),(-2.26,-4.57,2.32)])
pipe_bridge((-17.8,-2.04,3.06),(-15.62,-4.57,3.06))
pipe_bridge((-15.62,-4.57,3.06),(-2.76,-4.57,3.06))
mount(-2.76,-4.57,3.11,.02)
mount(-14.9,-4.57,3.11,-.35)
box(mech((-2.44,-4.57,2.12)),(1.15,.78,.39),11,.27)
done("HeaderCamp",3400)

box((0,0,-.075),(1.15,.99,.15),11,.22)
box((0,0,-.012),(1.08,.92,.024),9,.18)
for x in (-.45,.45):
    for y in (-.37,.37):tube((x,y,-.012),(x,y,.026),.053,11,6)
done("ConsolePlinth",220)
# Cast slate enclosure, amber selector, recessed instrument panel and kick grille.
box((0,.04,.85),(.85,.61,1.68),11,.30)
box((0,-.27,1.22),(.75,.12,.74),5,.28)
box((0,-.34,1.36),(.55,.05,.22),4,.13)
for i in range(4):box((-.18+i*.1,-.373,1.36),(.059,.018,.043),6,.18)
for x,t in [(-.22,2),(0,9),(.22,6)]:
    tube((x,-.338,1.06),(x,-.393,1.06),.070,11,10)
    tube((x,-.39,1.06),(x,-.412,1.06),.047,t,10)
for z in (.28,.36,.44,.52):box((0,-.278,z),(.57,.063,.027),4,0)
for x in (-.40,.40):
    box((x,-.235,.83),(.07,.11,1.34),9,.32)
    box((x,-.248,1.49),(.075,.14,.23),2,.22)
done("CageConsole",800)
box((0,0,-.021),(3.04,2.70,.042),9,.075)
for i in range(-9,10):
    for j in range(-7,8):
        x,y=i*.148,j*.161
        a=.039 if (i+j)%2 else -.039
        foot=[(x-a,y-.043),(x+.020,y-.013),(x+a,y+.043),(x-.020,y+.013)]
        rings([[(px,py,-.002) for px,py in foot],
               [(x+.85*(px-x),y+.85*(py-y),.009) for px,py in foot]],9)
done("CageTreadPlate",4500)
box((0,0,0),(4,.66,.32),-2,.095)
box((0,.20,-.09),(4,.16,.22),11,.12)
done("VaultSpringer",100)
for z,w,h in [(-.055,.29,.11),(-.28,.114,.38),(-.49,.36,.10)]:
    box((0,0,z),(4,w,h),11,.03)
beam((0,-.03,-.46),(0,-1.77,-1.33),.18,.18,9)
box((0,-.88,-.49),(.27,1.78,.20),11,.12)
box((0,-1.72,-.94),(.47,.19,1.07),5,.29)
done("CraneRunway",180)
# One continuous intrados through the ramp's change in grade. Edge returns
# overlap the wall stone vertically so a grazing view sees a finished reveal.
profile=[(-2.76,2.77),(-2.36,2.77),(-2.36,3.24),(-2.05,3.63),
         (-1.49,4.11),(-.83,4.37),(0,4.46),(.83,4.37),(1.49,4.11),
         (2.05,3.63),(2.36,3.24),(2.36,2.77),(2.76,2.77)]
for (y,z),(yy,zz) in zip(profile,profile[1:]):
    face=[(0,y,z),(4,y,z),(4,yy,zz),(0,yy,zz)]
    # Offset outward as well as upward on the vertical haunch returns.
    dy,dz=yy-y,zz-z
    norm=Vector((0,-dz,dy)).normalized()*.22
    rings([face,[Vector(p)+norm for p in face]],-2)
done("RampVaultLining",200)
for (y,z),(yy,zz) in zip(profile[1:-2],profile[2:-1]):
    beam((0,y*.985,z-.059),(0,yy*.985,zz-.059),.19,.16,11)
done("RampVaultRib",200)
# Surveyed centre lines in the Noctis tangent frame. Local Z zero is the hall paving.
routes=json.loads((out/"haul_routes.json").read_text())
for name,path in routes.items():
    points=[Vector((x,-y,z-261.3)) for x,y,z in path]
    width=2.58
    def profile(w,h):
        verts=[]
        for i,p in enumerate(points):
            t=points[min(i+1,len(points)-1)]-points[max(i-1,0)]
            right=Vector((-t.y,t.x,0)).normalized()
            verts.append(p+right*w+Vector((0,0,h)))
        return verts
    for section,polygon in enumerate([
        [(-width,-.30),(width,-.30),(width,0),(-width,0)],
        [(-width-.46,-.30),(-width,-.30),(-width,2.6),(-width+.38,3.46),(-width-.46,4.22)],
        [(width,-.30),(width+.46,-.30),(width+.46,4.22),(width-.38,3.46),(width,2.6)],
        [(-width-.46,4.22),(-width+.38,3.46),(0,3.94),(width-.38,3.46),(width+.46,4.22),(0,4.48)]]):
        profiles=[profile(w,h) for w,h in polygon]
        rings([[line[k] for line in profiles] for k in range(len(points))],rng.choice([0,5,9,11]) if section else 5)
    dist=0
    for i in range(1,len(points)-1):
        dist+=(points[i]-points[i-1]).length
        if dist<4.4:continue
        dist=0
        for side in (-1,1):
            for w,h,ww,hh in [(2.51,.02,2.51,2.63),(2.51,2.63,2.12,3.43),(2.12,3.43,.04,3.90)]:
                beam(profile(w*side,h)[i],profile(ww*side,hh)[i],.14,.12,11)
    done("Haul"+name,3600)
assert sum(stats['SM_Noctis_'+n] for n in ('MainGateFrame','MainGateLeaf','CageHeadframe'))<=3200
# Keep the approach side of conveyor bay 27. Its old cart, runway and lifting
# tackle on the loading side were superseded by the hall's aligned track kit.
bpy.ops.import_scene.fbx(filepath=str(out.parent/'Tunnels/SM_NT_27_BlastGate.fbx'))
bay=next(o for o in bpy.context.selected_objects if o.type=='MESH')
bay.name='SM_Noctis_ConveyorReturn'
bm=bmesh.new()
bm.from_mesh(bay.data)
# In the source bay's local metres, measured at the loading wall's inner face.
normal=Vector((-.951650,.299553,.068049))
plane=normal*((11.94-18.839378)/normal.length_squared)
cut=bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),
                          plane_co=plane,plane_no=normal,clear_inner=True,dist=.00002)
bmesh.ops.holes_fill(bm,edges=[e for e in cut['geom_cut'] if isinstance(e,bmesh.types.BMEdge) and e.is_boundary])
bm.to_mesh(bay.data)
bm.free()
bay.data.calc_loop_triangles()
stats[bay.name]=len(bay.data.loop_triangles)
models['ConveyorReturn']=bay
if not export_names or 'ConveyorReturn' in export_names:
    bpy.ops.export_scene.fbx(filepath=str(out/(bay.name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE')
# Save an exploded library with every mesh independently selectable.
for branch,hex_color in [('Furnace','E04E22'),('IceVein','2CC8E8'),('Camp','E8B040')]:
    enamel=band.copy()
    enamel.name=branch+' enamel'
    channels=[int(hex_color[i:i+2],16)/255 for i in (0,2,4)]
    rgb=[v/12.92 if v<=.04045 else ((v+.055)/1.055)**2.4 for v in channels]
    enamel.diffuse_color=(*rgb,1)
    enamel.use_nodes=True
    coat=next(n for n in enamel.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
    coat.inputs['Base Color'].default_value=enamel.diffuse_color
    coat.inputs['Roughness'].default_value=.68
    models['Header'+branch].data.materials[1]=enamel
for i,obj in enumerate(models.values()):obj.location=((i%4)*42,(i//4)*42,0)
tex.image.pack()
bpy.ops.wm.save_as_mainfile(filepath=str(out/'NoctisJunction.blend'))
(out/'triangles.json').write_text(json.dumps(stats,indent=2))

