"""Build the replaceable, metre-scale B3 meshes in Blender."""

import math
from pathlib import Path

import bpy
from mathutils import Vector


ROOT = Path(__file__).resolve().parents[2] / "SourceArt" / "MarsSystem" / "Mars" / "B3"
ROOT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
bpy.context.scene.unit_settings.system = 'METRIC'


def material(name, color, metallic=0.0):
    result = bpy.data.materials.new(name)
    result.diffuse_color = (*color, 1.0)
    result.use_nodes = True
    principled = next(n for n in result.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    principled.inputs['Base Color'].default_value = (*color, 1.0)
    principled.inputs['Metallic'].default_value = metallic
    principled.inputs['Roughness'].default_value = 0.64
    return result


steel = material('B3_Steel', (0.13, 0.21, 0.25), 0.42)
dark = material('B3_Graphite', (0.035, 0.056, 0.068), 0.23)
zinc = material('B3_Zinc', (0.42, 0.53, 0.56), 0.45)
concrete = material('B3_Concrete', (0.24, 0.28, 0.30))
yellow = material('B3_Hazard', (0.85, 0.47, 0.055), 0.20)
glass = material('B3_Glass', (0.11, 0.36, 0.45))
bone = material('B3_Bone', (0.44, 0.56, 0.57))
scale = material('B3_IceGillSkin', (0.078, 0.17, 0.23))
jaw = material('B3_Jaw', (0.11, 0.20, 0.23))
fry = material('B3_JuvenileSkin', (0.19, 0.42, 0.44))
lens = material('B3_Status', (0.55, 0.59, 0.61))
marks = [material(f'B3_Gear_{i}', (0.43, 0.45, 0.47)) for i in range(1, 6)]


def finish(surface):
    obj = bpy.context.object
    obj.data.materials.append(surface)
    return obj


def box(position, dimensions, surface, yaw=0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=position, rotation=(0, 0, yaw))
    bpy.context.object.dimensions = dimensions
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(surface)


def tube(a, b, radius, surface, sides=12):
    a, b = Vector(a), Vector(b)
    delta = b - a
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=sides, radius=radius, depth=delta.length, location=(a+b)*0.5,
        rotation=delta.to_track_quat('Z', 'Y').to_euler(),
    )
    return finish(surface)


def face_mesh(vertices, faces, surface):
    mesh = bpy.data.meshes.new('B3_Panel')
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(surface)
    return obj


def octagon(width, bevel, bottom, top, surface):
    half = width / 2
    a = half - bevel
    edges = [(-a, -half), (a, -half), (half, -a), (half, a),
             (a, half), (-a, half), (-half, a), (-half, -a)]
    return face_mesh(
        [(x, y, z) for z in (bottom, top) for x, y in edges],
        [tuple(reversed(range(8))), tuple(range(8, 16))]
        + [(i, (i+1)%8, (i+1)%8+8, i+8) for i in range(8)], surface,
    )


def turn(x, y, side):
    return ((x, y), (-y, x), (-x, -y), (y, -x))[side]


def island():
    octagon(7.2, .26, -3.4, .79, concrete)
    outer = [(-3.34,-3.6),(3.34,-3.6),(3.6,-3.34),(3.6,3.34),
             (3.34,3.6),(-3.34,3.6),(-3.6,3.34),(-3.6,-3.34)]
    face_mesh([(x,y,.90) for x,y in outer] + [(x*.962,y*.962,.90) for x,y in outer]
              + [(x,y,.79) for x,y in outer],
              [(i,(i+1)%8,(i+1)%8+8,i+8) for i in range(8)]
              + [(i+16,(i+1)%8+16,(i+1)%8,i) for i in range(8)], yellow)
    octagon(7.2*.962, .26*.962, .79, .90, steel)
    for side in range(4):
        angle = side * math.pi / 2
        for x in (-2.63, -.93, .93, 2.63):
            box((*turn(x, -2.63, side), 2.51), (.14,.14,3.22), steel, angle)
        for x in (-1.79, 1.79):
            box((*turn(x, -2.65, side), 2.45), (1.54, .04, 2.82), glass, angle)
            box((*turn(x, -2.63, side), 1.02), (1.67, .12, .24), dark, angle)
        box((*turn(0, -2.63, side), 3.98), (5.4, .14, .44), steel, angle)
        box((*turn(0, -2.70, side), 3.98), (2.6, .014, .075), lens, angle)
    octagon(5.4, .16, 4.05, 4.2, dark)


def console():
    box((0,0,.075), (1.8,.95,.15), dark)
    box((0,.06,.53), (1.58,.71,.78), steel)
    box((0,0,.94), (1.8,.95,.14), zinc)
    for x in (-.58, 0, .58):
        box((x,.29,1.32), (.53,.14,.66), dark)
        box((x,.207,1.35), (.43,.03,.46), glass)
        box((x,.186,1.15), (.32,.014,.028), lens)
    for x in (-.13,.13):
        box((x,-.19,1.06), (.045,.25,.1), yellow)


def ladder():
    for x in (-.552,.552):
        tube((x,.035,-1.752),(x,.035,.9),.048,yellow,8)
        for z in (-1.70,.53):
            box((x,.103,z),(.096,.45,.20),dark)
    for i in range(10):
        z = -1.54 + i*.248
        tube((-.552,.012,z),(.552,.012,z),.031,zinc,8)
        box((0,-.034,z),(.98,.065,.03),yellow if i%3==0 else steel)


def rail():
    for x in (-1.36,1.36):
        box((x,0,-.375),(.18,2.2,.75),steel)
        box((x*.91,0,-.52),(.08,2.19,.08),zinc)
    for y in (-1,1):
        box((0,y,-.21),(2.9,.2,.42),dark)


def deck():
    for x in (-1.24,1.24):
        box((x,0,-.225),(.12,3.6,.45),steel)
        for y in (-1.67,1.67):
            box((x,y,.315),(.08,.07,.63),yellow)
        box((x,0,.62),(.09,3.6,.06),yellow)
        box((x,0,-.03),(.04,3.4,.045),lens)
    for i in range(18):
        box((0,-1.7+i*.2,-.045),(2.38,.173,.09),zinc if i%3==0 else steel)
    for x in (-.90,.90):
        tube((x,-1.63,-.35),(x,1.63,-.12),.045,dark,8)
        tube((x,-1.63,-.12),(x,1.63,-.35),.045,dark,8)


def valve():
    box((0,.115,-.04),(.94,.62,1.72),dark)
    box((0,-.265,.16),(1.07,.21,1.42),steel)
    for x in (-.57,.57):
        tube((x,-.08,-.65),(x,-.08,.50),.13,zinc)
        tube((x,-.08,-.65),(x,.405,-.65),.12,steel)
        tube((x,-.08,.50),(x,.405,.50),.12,steel)
        for z in (-.65,.50):
            tube((x,.36,z),(x,.45,z),.125,dark)
    tube((0,-.365,-.10),(0,-.45,-.10),.24,dark,16)
    box((0,-.306,.704),(.83,.208,.392),dark)
    box((0,-.422,.758),(.46,.056,.20),lens)
    for i, surface in enumerate(marks):
        box(((i-2)*.138,-.43,.585),(.092,.04,.055),surface)


def wheel():
    bpy.ops.mesh.primitive_torus_add(
        major_segments=40, minor_segments=8, major_radius=.329, minor_radius=.046,
        rotation=(math.pi/2,0,0),
    )
    finish(yellow)
    tube((0,-.09,0),(0,.09,0),.085,zinc,6)
    for i in range(5):
        angle = math.tau*i/5
        tube((0,0,0),(.325*math.sin(angle),0,.325*math.cos(angle)),.027,zinc,8)
    box((0,-.051,.268),(.057,.019,.105),yellow)
    for i in range(20):
        angle = math.tau*i/20
        tube((.185*math.sin(angle),-.034,.185*math.cos(angle)),
             (.218*math.sin(angle),-.053,.218*math.cos(angle)),.023,zinc,6)


def condenser():
    alloy = material('B3_CondenserAlloy', (.23, .33, .39), .35)
    flange = []
    for radius, z in ((.80,-.08),(.80,.035),(.71,.14),(.55,.14)):
        flange.extend((radius*math.cos(i*math.tau/24), radius*math.sin(i*math.tau/24), z) for i in range(24))
    face_mesh(flange, [(band*24+i, band*24+(i+1)%24, (band+1)*24+(i+1)%24, (band+1)*24+i)
                       for band in range(3) for i in range(24)], alloy)
    tube((0,0,-3.4),(0,0,-3.08),.8,alloy,24)
    tube((0,0,-3.08),(0,0,1.35),.42,alloy,20)
    tube((0,0,-.17),(0,0,1.29),.55,alloy,24)
    tube((0,0,1.29),(0,0,1.39),.55,lens,24)
    tube((0,0,1.39),(0,0,1.48),.51,zinc,24)
    tube((.22,0,1.48),(.27,0,1.5892),.028,steel,6)
    for side in range(4):
        angle = side*math.pi/2
        for i in range(5):
            box((*turn(0,-.48,side), .43+i*.145),(.56,.10,.052),zinc,angle)
    for i in range(8):
        angle = i*math.tau/8
        x,y = .668*math.cos(angle),.668*math.sin(angle)
        tube((x,y,.138),(x,y,.168),.034,dark,6)


def well():
    for side in range(4):
        angle = side*math.pi/2
        # Leave the pool-facing wall open below the deck for the swim passage.
        if side:
            box((*turn(0,-1.3,side),-.91),(2.4,.2,1.78),steel,angle)
        length = 2.8 if side % 2 == 0 else 2.4
        box((*turn(0,-1.3,side),-.035),(length,.2,.07),dark,angle)
        box((*turn(0,-1.265,side),.013),(2.4,.10,.021),yellow,angle)


def fish(length, width, height, juvenile):
    skin = fry if juvenile else scale
    settings = [(-.40,.03,.11),(-.29,.052,.115),(-.10,.12,.31),
                (.17,.15,.40),(.37,.101,.30),(.50,.028,.093)]
    points = [(x*length, math.cos(i*math.tau/8)*w*width,
               math.sin(i*math.tau/8)*h*height) for x,w,h in settings for i in range(8)]
    faces = [tuple(reversed(range(8))), tuple(range(40,48))]
    for row in range(5):
        faces.extend((row*8+i, row*8+(i+1)%8, (row+1)*8+(i+1)%8, (row+1)*8+i)
                     for i in range(8))
    face_mesh(points, faces, skin)
    if not juvenile:
        # The jaw has its own material and pivots at local (77, 0, -6) cm in UE.
        face_mesh([(x*length,y*width,z*height) for x,y,z in (
            (.32,-.081,-.108),(.32,.081,-.108),(.492,.034,-.103),
            (.492,-.034,-.103),(.33,-.058,-.228),(.33,.058,-.228),(.478,0,-.188),
        )], [(0,3,2,1),(0,1,5,4),(0,4,6,3),(2,6,5,1),(3,6,2),(4,5,6)], jaw)
    for sign in (-1,1):
        fin = [(.08, .115*sign, -.11), (-.18,.50*sign,-.19), (-.25,.10*sign,-.20),
               (-.04,.18*sign,-.22)]
        face_mesh([(x*length,y*width,z*height) for x,y,z in fin],
                  [(0,1,2),(0,3,1),(1,3,2),(2,3,0)], skin)
        for i in range(3):
            x = (.11+i*.067)*length
            tube((x,.143*width*sign,-.12*height),
                 (x+.05*length,.145*width*sign,.15*height), .014*length, lens, 5)
        tube((.372*length,.103*width*sign,.10*height),
             (.373*length,.112*width*sign,.10*height),.036*height,dark,8)
    for fin, surface in [
        ([(-.07,0,.30),(-.19,.015,.50),(-.27,0,.22),(-.11,.038,.29)], lens if juvenile else skin),
        ([(-.33,0,.04),(-.50,0,.37),(-.46,0,-.50),(-.40,.036,.01)], skin),
        ([(.50,.028,.09),(.24,.13,.16),(.23,0,.29),(.24,-.13,.16)], bone if not juvenile else skin),
    ]:
        face_mesh([(x*length,y*width,z*height) for x,y,z in fin],
                  [(0,1,2),(0,3,1),(1,3,2),(2,3,0)], surface)


ASSETS = [
    ('CentralIslandShell', island, (7.2,7.2,7.6)),
    ('TerminalConsole', console, (1.8,.95,1.65)),
    ('IndustrialLadder', ladder, (1.2,.45,2.7)),
    ('BridgeRailFrame', rail, (2.9,2.2,.75)),
    ('BridgeDeckSegment', deck, (2.6,3.6,1.1)),
    ('HeatingValveBody', valve, (1.4,.9,1.8)),
    ('RatchetHandwheel', wheel, (.75,.18,.75)),
    ('CryoCondenser', condenser, (1.6,1.6,5.0)),
    ('LadderWellFrame', well, (2.8,2.8,1.824)),
    ('IceGill_Adult', lambda: fish(2.4,1.2,.55,False), (2.4,1.2,.55)),
    ('IceGill_Juvenile', lambda: fish(.75,.55,.22,True), (.75,.55,.22)),
]

for suffix, build, expected in ASSETS:
    name = 'SM_B3_' + suffix
    collection = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)
    previous = set(bpy.context.scene.objects)
    build()
    objects = sorted(set(bpy.context.scene.objects)-previous, key=lambda obj: obj.name)
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    bpy.context.scene.cursor.location = (0,0,0)
    bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    joined = bpy.context.object
    for parent in list(joined.users_collection):
        parent.objects.unlink(joined)
    collection.objects.link(joined)
    joined.name = name
    joined.data.name = name
    bpy.context.view_layer.update()
    dimensions = tuple(round(v, 4) for v in joined.dimensions)
    assert all(abs(d-e) < .012 for d,e in zip(dimensions, expected)), (name,dimensions,expected)
    selected = globals().get('B3_EXPORT_MESHES')
    if selected is None or suffix in selected:
        bpy.ops.export_scene.fbx(filepath=str(ROOT/(name+'.fbx')), use_selection=True,
                                 axis_forward='-Y', axis_up='Z', add_leaf_bones=False)
    print(name, dimensions, len(joined.data.polygons), flush=True)

bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'MarsB3.blend'))
