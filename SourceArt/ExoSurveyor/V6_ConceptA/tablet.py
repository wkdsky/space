import bpy
from pathlib import Path
from math import pi

out = Path(__file__).resolve().parent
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

ti = material('Terminal_Titanium', (.82,.79,.73), .39,.36)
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
# The original digitizer, scanner and three-axis hand registration frame are retained.
panel('Pressure casting',-.71,0,0,1.35,35.6,24.2,1.7,ti,.19)
panel('Bond gasket',.05,0,0,.44,35.84,24.36,1.76,rubber)
panel('Porcelain titanium bezel',.46,0,0,.73,35.65,24.15,1.7,ti,.14)
panel('Display gasket',.87,0,.18,.40,32.35,20.22,1.06,rubber)
panel('Touch glass',1.075,0,.18,.12,31.85,19.75,.8,glass,.025)
for s in (-1,1):
 for t in (-1,1):
  for x,d,w,h,m in [(0,3.25,2.8,4.37,rubber),(1.63,.10,.54,1.94,rim),(-1.63,.10,.54,1.94,rim)]:
   pad=box('Impact bumper',(x,s*16.92,t*10.95),(d,w,h),m,min(.58,.43*d))
   pad.rotation_euler.x=-s*t*.52
 panel('Back plate',-1.411,8.46*s,0,.23,13.88,19.27,1.65,rubber)
 if s==1:panel('Bridge',-1.431,0,0,.21,12.92,15.52,1.21,rubber)
 for j in range(31):
  box('Rear grip',(-1.55,s*11.01,-7.65+j*.5),(.07,7.51,.10),rim,.025)
 box('Lock key',(0,18.01*s,6.2),(1.15,.53,2.63),amber,.18)
 for z in range(-6,4):
  box('Grip',(0,17.93*s,z),(1.84,.27,.57),rubber,.13)
 for z in (-10.48,10.48):barrel('Security bolt',(-1.43,s*5.2,z),.25,.18,rim,'X',12)
 barrel('Camera recess',(.98,s*4.44,11.09),.45,.35,rim,'X')
 barrel('Standby lens',(1.15,s*4.44,11.09),.31,.12,led,'X')
 panel('Back spline',-1.44,0,10.97*s,.31,15.92,1.07,.52,rim)
 panel('Power strip',.91,5*s,-11.42,.26,1.38,.21,.09,led,.02)
panel('Optical strip',.92,0,11.09,.25,6.1,1.03,.49,rubber)
for y in (-1.92,0,1.92):barrel('Sensor',(1.055,y,11.09),.26,.039,glass,'X')
for i in (-1,0,1):
 panel('F1',.87,i*2.91,-10.81,.3,2.72,1.02,.24,rubber)
 panel('Keycap',1.02,i*2.91,-10.81,.15,2.52,.82,.25,rim)
 panel('Tactile index',1.105,i*2.91,-10.81,.04,.32,.21,.09,ti,.01)
barrel('Induction pad',(-1.595,0,-.05),5.47,.18,rim,'X',64)
barrel('Magnetic recess',(-1.705,0,-.05),4.41,.10,rubber,'X',64)
for rad,th,m in [(5.2,.15,ti),(4.59,.13,rim)]:
 bpy.ops.mesh.primitive_torus_add(major_radius=rad,minor_radius=th,major_segments=64,minor_segments=10,location=(-1.73,0,-.05),rotation=(0,pi/2,0))
 obj=bpy.context.object;obj.data.materials.append(m);parts.append(obj)
panel('Ring hinge',-1.642,0,6.05,.44,3.56,2.32,.4,ti)
barrel('Pivot',(-1.647,0,6.44),.28,3.29,rim,'Y')
for s in (-1,1):panel('Latch arm',-1.65,s*1.44,5.47,.39,.37,1.7,.18,rim)
panel('Scanner recess',-1.54,0,8.3,.40,6.40,1.34,.50,rubber,.055)
panel('Scanner aperture',-1.77,0,8.3,.27,5.20,.54,.23,led,.035)
# Folding eye at the top edge
for y in (-1.12,1.12):box('Bail',(-.75,y,12.42),(.45,.42,1.63),rim,.16)
barrel('Eye crossbar',(-.75,0,13.01),.23,2.41,rim,'Y')
export('SM_CommsTerminal')
import sys
from mathutils import Vector
S=bpy.context.scene;S.render.engine='CYCLES';S.cycles.samples=5;S.cycles.use_denoising=True
S.render.resolution_percentage=100;S.render.resolution_x=1100;S.render.resolution_y=820
S.world=bpy.data.worlds.new('Studio');S.world.color=(.56,.54,.5)
def aim(o,pos):
 o.location=pos;o.rotation_euler=(-Vector(pos)).to_track_quat('-Z','Y').to_euler()
for pos in [(32,-24,40),(-28,12,38)]:
 bpy.ops.object.light_add(type='AREA');o=bpy.context.object;aim(o,pos);o.data.energy=25000;o.data.size=36
bpy.ops.object.camera_add();cam=S.camera=bpy.context.object;cam.data.type='ORTHO';cam.data.ortho_scale=44
bpy.context.preferences.filepaths.save_version=0
for side in (1,-1):
 aim(cam,(side*85,-21,14))
 S.render.filepath=str(out.parents[2]/'Saved/MarsEcoBaseRedo/R8_Blender_Previews'/('tablet_'+('front' if side>0 else 'rear')+'.png'))
 bpy.ops.render.render(write_still=True)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'SM_CommsTerminal.blend'),relative_remap=False)
