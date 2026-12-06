import bpy
from pathlib import Path
from math import pi

out = Path(__file__).resolve().parents[2] / 'SourceArt' / 'Communicator'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
bpy.context.scene.unit_settings.scale_length = .01

def material(name, rgb, metal, rough):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1)
    m.use_nodes = True
    node = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    for key, value in [('Base Color', (*rgb, 1)), ('Metallic', metal), ('Roughness', rough)]:
        node.inputs[key].default_value = value
    return m

ti = material('Terminal_Titanium', (.21,.235,.24), .78,.38)
rubber = material('Terminal_Elastomer', (.027,.032,.035), .05,.72)
rim = material('Terminal_Graphite', (.065,.079,.083), .68,.35)
glass = material('Terminal_Glass', (.014,.037,.041), .33,.22)
pin = material('Terminal_Contact', (.45,.29,.12), .78,.34)
led = material('Terminal_Indicator', (.14,.56,.49), .18,.35)
parts = []

def finish(obj, name, mat, bevel):
    obj.name = name
    obj.data.materials.append(mat)
    mod = obj.modifiers.new('Radius','BEVEL')
    mod.width, mod.segments = bevel, 3
    obj.modifiers.new('Surface normals','WEIGHTED_NORMAL')
    parts.append(obj)
    return obj

def box(name, pos, size, mat, bevel=.18):
    bpy.ops.mesh.primitive_cube_add(size=1,location=pos)
    obj=bpy.context.object
    obj.dimensions=size
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(obj,name,mat,bevel)

def barrel(name,pos,r,d,mat,axis='Z',verts=24):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts,radius=r,depth=d,location=pos)
    obj=bpy.context.object
    if axis=='X': obj.rotation_euler.y=pi/2
    if axis=='Y': obj.rotation_euler.x=pi/2
    return finish(obj,name,mat,.055)

def export(name):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in parts:
        bpy.context.view_layer.objects.active=obj
        for modifier in list(obj.modifiers):
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        obj.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    bpy.ops.object.join()
    obj=bpy.context.object
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    obj.name=name
    obj.data.name=name
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',add_leaf_bones=False)
    parts.clear()

# Extrude the outline in the YZ plane so the broad face has a generous corner radius
# independently of the small edge break around the thin shell.
def panel(name, x, y, z, depth, width, height, radius, mat, edge=.06):
    from math import cos, sin
    outline = []
    for cy, cz, angle in [(1,1,0),(-1,1,90),(-1,-1,180),(1,-1,270)]:
        for i in range(9):
            a=(angle+i*90/8)*pi/180
            outline.append((y+cy*(width/2-radius)+radius*cos(a),
                            z+cz*(height/2-radius)+radius*sin(a)))
    n=len(outline)
    verts=[(x+side*depth/2, yy, zz) for side in [-1,1] for yy,zz in outline]
    faces=[tuple(reversed(range(n))),tuple(range(n,2*n))]
    faces.extend((i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n))
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(verts,[],faces);mesh.update()
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj)
    return finish(obj,name,mat,edge)

amber=material('Terminal_Amber',(.95,.34,.035),.1,.32)
panel('Rear armor',-.70,0,0,1.4,35.6,24.2,1.7,rim,.16)
panel('Perimeter seal',.05,0,0,.48,35.9,24.45,1.8,rubber)
panel('Machined front frame',.46,0,0,.73,35.65,24.15,1.7,ti,.11)
panel('Display gasket',.87,0,.18,.40,32.35,20.22,1.06,rubber)
panel('Bonded glass',1.075,0,.18,.12,31.85,19.75,.8,glass,.025)
# The idle face remains legible to other players when no local widget is drawing.
def legend(value,y,z,size):
    from mathutils import Quaternion
    curve=bpy.data.curves.new(value,'FONT')
    curve.body=value;curve.size=size;curve.align_x='CENTER';curve.align_y='CENTER'
    obj=bpy.data.objects.new(value,curve);bpy.context.collection.objects.link(obj)
    obj.location=(1.15,y,z);obj.rotation_mode='QUATERNION';obj.rotation_quaternion=Quaternion((1,1,1),2*pi/3)
    bpy.ops.object.select_all(action='DESELECT');obj.select_set(True);bpy.context.view_layer.objects.active=obj
    bpy.ops.object.convert(target='MESH');obj=bpy.context.object;obj.data.materials.append(led);parts.append(obj)
legend('JTS   /   EXPEDITION',0,6.55,.78)
legend('COMMS',0,.9,3.25)
for i in range(7):
    height=.52+i*.22
    panel('Signal scale',1.153,(i-3)*.61,-3.6+height/2,.026,.41,height,.065,led,.005)
for y in (-12.9,12.9):
    panel('Glass index',1.15,y,-7.6,.024,2.1,.055,.02,led,.004)
for side in (-1,1):
    for end in (-1,1):
        pad=box('Chamfer guard',(0,side*16.92,end*10.95),(3.25,2.80,4.37),rubber,.68)
        pad.rotation_euler.x=-side*end*.52
        slot=box('Guard insert',(1.63,side*16.92,end*10.95),(.10,.54,1.94),rim,.23)
        slot.rotation_euler.x=pad.rotation_euler.x
    panel('Rear grip rail',-1.51,side*16.62,-.35,.49,1.50,14.5,.70,rubber,.11)
    for z in (-6,-4,-2,0,2,4,6):
        box('Grip texture',(-1.77,side*16.62,z),(.12,1.12,.16),rubber,.05)
for y,mat in [(-4.45,led),(4.45,amber)]:
    barrel('Indicator recess',(.95,y,11.04),.46,.35,rim,'X')
    barrel('Status lens',(1.15,y,11.04),.31,.12,mat,'X')
panel('Speaker inlet',.90,0,11.04,.22,5.90,.96,.46,rubber)
for y in [-1.8,-1.2,-.6,0,.6,1.2,1.8]:
    barrel('Speaker port',(1.025,y,11.04),.13,.035,rim,'X',12)
for i in (-1,0,1):
    y=i*2.92
    panel('Key well',.86,y,-10.65,.26,2.81,1.23,.32,rubber)
    panel('Sealed key',1.04,y,-10.63,.19,2.56,1.01,.24,rim)
    if not i:
        panel('Home mark',1.15,y,-10.63,.03,.49,.34,.08,ti,.01)
    else:
        for j in (-1,1):
            mark=box('Chevron',(1.15,y,-10.63+j*.08),(.03,.38,.09),ti,.018)
            mark.rotation_euler.x=i*j*.42
for y,mat in [(-4.90,led),(4.90,amber)]:
    panel('Key lamp',1.01,y,-10.65,.17,.27,.70,.11,mat,.024)
    panel('Dock light',.74,y,-11.74,.28,1.28,.25,.11,mat,.024)
for z in (1.55,4.35):
    box('Volume rocker',(0,18.03,z),(1.28,.48,2.14),rubber,.24)
panel('Rear service cover',-1.43,0,-1,.27,23.6,14.8,1.03,rim)
for y in (-10.55,10.55):
    for z in (-7.6,5.7):
        barrel('Service screw',(-1.66,y,z),.27,.16,ti,'X',12)
# Rear scan aperture, centered on the emitter transform in the communicator item.
panel('Scanner recess',-1.54,0,8.3,.40,6.40,1.34,.50,rubber,.055)
panel('Scanner aperture',-1.77,0,8.3,.27,5.20,.54,.23,led,.035)
export('SM_CommsTerminal')

panel('Mount casting',.6,0,0,1.2,39,27.3,1.5,rim,.16)
panel('Charging bed',1.5,0,0,.7,35.8,24.5,1.4,rubber)
for side in (-1,1):
    box('Guide rail',(2.1,side*18.69,-3.4),(2.8,1.15,14.4),ti,.38)
    for z in (-10.5,10.5):
        barrel('Mount bolt',(1.34,side*17.8,z),.5,.23,ti,'X',8)
for y in (-5,-3,-1,1,3,5):
    barrel('Pogo pin',(2.02,y,-8),.31,.38,pin,'X')
box('Retention shoe',(2.7,0,-12.68),(3.15,30.6,1.35),rubber,.40)
export('SM_CommsCradle')
