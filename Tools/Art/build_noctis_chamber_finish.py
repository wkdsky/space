"""Build the Noctis chamber lining, freight call station and ramp threshold in Blender."""
import math
import random
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

root = Path(__file__).resolve().parents[2]
out = root / "SourceArt/MarsSystem/Mars/Underground/NoctisExits"
bpy.ops.wm.read_factory_settings(use_empty=True)
# Same tile indices as the foundry kit. These dry finishes have no baked scratches.
swatches = [
    "494847", "939592", "ab7039", "9e9786",
    "343638", "504e4c", "b58247", "84674f",
    "605b56", "56534e", "bf9043", "42454a",
    "645951", "6a6057", "aaa79a", "d7e9ef",
]
atlas = bpy.data.images.new("T_Noctis_MatteFinish", width=64, height=64, alpha=True)
texels = []
for y in range(64):
    for x in range(64):
        color = bytes.fromhex(swatches[(3-y//16)*4+x//16])
        texels.extend((*[v/255 for v in color], 1))
atlas.pixels[:] = texels
atlas.file_format = "PNG"
atlas.filepath_raw = str(out / "T_Noctis_MatteFinish.png")
atlas.save()

vertices, polygons, tiles = [], [], []
def piece(points, faces, colors):
    base = len(vertices)
    vertices.extend(tuple(p) for p in points)
    polygons.extend(tuple(base+i for i in face) for face in faces)
    tiles.extend([colors]*len(faces) if isinstance(colors,int) else colors)

def solid(rings, color):
    width = len(rings[0])
    points = [p for ring in rings for p in ring]
    faces = [tuple(reversed(range(width))), tuple(range(len(points)-width, len(points)))]
    for k in range(len(rings)-1):
        for j in range(width):
            a=k*width+j
            b=k*width+(j+1)%width
            faces.append((a,b,b+width,a+width))
    piece(points,faces,color)

def block(cx,cy,z0,z1,w,d,bevel,tile):
    x,y=w/2,d/2
    perimeter=[(-x+bevel,-y),(x-bevel,-y),(x,-y+bevel),(x,y-bevel),
               (x-bevel,y),(-x+bevel,y),(-x,y-bevel),(-x,-y+bevel)]
    solid([[(cx+i,cy+j,z) for i,j in perimeter] for z in (z0,z1)],tile)

def export(name):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(vertices,[],polygons)
    mesh.update()
    uv=mesh.uv_layers.new(name="Finish")
    for face,tile in zip(mesh.polygons,tiles):
        for idx in face.loop_indices:
            uv.data[idx].uv=((tile%4+.5)/4,(3-tile//4+.5)/4)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    assert all(e.is_manifold for e in bm.edges),name
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")),use_selection=True,
                             axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE")
    vertices.clear()
    polygons.clear()
    tiles.clear()

# Origin and envelope match the existing freight interaction component.
block(-.08,0,-.50,-.34,1.13,1.08,.11,3)
block(-.10,0,-.39,.31,1.04,.91,.10,11)
block(-.09,0,.29,.39,1.10,.98,.10,0)
block(-.08,0,.39,.42,.94,.81,.09,11)
block(.433,0,.125,.185,.045,.78,.015,10)
block(.446,0,-.22,.08,.055,.61,.01,4)
block(.479,0,-.132,-.022,.031,.29,.01,1)
export("SM_Noctis_FreightCallStation")

# The retained octagonal shell carries collision. This inset rock face wraps seven
# walls as one folded surface and leaves the original eighth-side portal clear.
rng=random.Random(603)
sections=21
levels=[-4.40,-2.27,-.98,.78,1.94,2.99]
columns=[]
for i in range(sections+1):
    sector=(6+i//3)%8
    frac=(i%3)/3
    if i==sections:
        sector,frac=4,1
    t=(sector+.5)*math.tau/8
    a=Vector((math.cos(t),math.sin(t)))*6.95
    b=Vector((math.cos(t+math.pi/4),math.sin(t+math.pi/4)))*6.95
    col=[]
    for j,z in enumerate(levels):
        f=frac+(rng.uniform(-.105,.105) if i%3 else 0)
        point=a.lerp(b,f)
        # Stepped bedding, buttressed at the corners and tucked into the ceiling.
        relief=[.39,.48,.30,.34,.45,.77][j]+(.24 if i%3==0 else .0)+rng.uniform(.03,.21)
        xy=point-point.normalized()*relief
        height=z+(.19*math.sin(i*.50+j*.9)+rng.uniform(-.12,.12) if 0<j<len(levels)-1 else 0)
        col.append((xy.x,xy.y,height))
    columns.append(col)
def idx(i,j):return i*len(levels)+j
pts=[p for col in columns for p in col]
faces=[];colors=[]
tones=[(0,5,9),(0,9,8),(5,9,8),(0,5,9),(5,8,9)]
for i in range(sections):
    for j in range(len(levels)-1):
        a,b,c,d=idx(i,j),idx(i+1,j),idx(i+1,j+1),idx(i,j+1)
        pair=[(a,b,c),(a,c,d)] if (i+j)%2 else [(a,b,d),(b,c,d)]
        faces.extend(pair)
        tone=rng.choice(tones[j])
        colors.extend([tone,tone if rng.random()<.85 else rng.choice(tones[j])])
# Close the back and ends of the lining, including the cut face at the portal.
count=len(pts)
pts += [(x*1.095,y*1.095,z) for x,y,z in pts]
front=faces.copy()
faces.extend(tuple(v+count for v in reversed(face)) for face in front)
colors.extend([0]*len(front))
edge=[idx(i,0) for i in range(sections+1)]+[idx(sections,j) for j in range(1,len(levels))]+[idx(i,len(levels)-1) for i in reversed(range(sections))]+[idx(0,j) for j in reversed(range(1,len(levels)-1))]
for i,a in enumerate(edge):
    b=edge[(i+1)%len(edge)]
    faces.append((a,b,b+count,a+count))
    colors.append(5)
piece(pts,faces,colors)
# Sloped basalt cheeks tuck into the shell at both sides of the threshold.
for side in (-1,1):
    solid([[(side*x,y,z) for x,y,z in row] for row in (
        [(2.78,-6.64,-3.62),(3.45,-5.84,-3.62),(2.76,-5.48,-3.62),(2.55,-6.18,-3.62)],
        [(2.80,-6.64,.42),(3.49,-5.84,.62),(2.86,-5.60,.53),(2.59,-6.18,.41)],
        [(2.70,-6.64,2.98),(3.43,-5.84,2.98),(2.69,-5.52,2.98),(2.48,-6.18,2.98)],
    )],5)
export("SM_Noctis_SkylightRockLining")

# A one-piece bedded basalt surround. The mouth follows the graded gallery floor.
# Measured last two metres of the gallery, in the threshold mesh's author frame.
rows=[
    ((2.642,.372,-.279),(-2.016,2.300,-.261)),
    ((2.570,.178,-.202),(-2.298,1.483,-.184)),
    ((2.530,-.021,-.120),(-2.464,.639,-.104)),
    ((2.520,-.220,-.030),(-2.520,-.220,-.030)),
    ((2.520,-.420,.0),(-2.520,-.420,.0)),
    ((2.520,-.565,.0),(-2.520,-.565,.0)),
]
profiles=[]
for right,left in rows:
    a,b=map(Vector,(right,left))
    v=(a-b).normalized()*.09
    a+=v;b-=v
    # The level hall floor overlaps the end of the graded stone. Carry its
    # finished elevation across the overlap before easing back to the grade.
    def bed_height(p):
        blend=max(0,min(1,(.55-p.y)/.36))
        return (p.z+.025)*(1-blend)+.041*blend
    profiles.append([(a.x,a.y,bed_height(a)),(b.x,b.y,bed_height(b)),
                     (b.x,b.y,b.z-.092),(a.x,a.y,a.z-.092)])
solid(profiles,0)
for side in (-1,1):
    block(side*2.56,-.06,-.16,.22,.37,.62,.069,5)
    block(side*2.58,-.045,.19,2.96,.29,.54,.06,0)
solid([[(-2.71,y,3.14),(2.71,y,3.14),(2.71,y,2.92),(2.30,y,2.76),
        (-2.30,y,2.76),(-2.71,y,2.92)] for y in (-.295,.205)],5)
export("SM_Noctis_RampPortalApron")

