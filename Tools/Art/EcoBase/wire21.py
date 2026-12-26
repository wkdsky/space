"""Orthographic control-mesh views from the R2.1 master, prior to bevel application."""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io21 import *
import bpy
bpy.ops.wm.open_mainfile(filepath=str(master))
c=bpy.data.collections
def group(k):
    return list(c['SM_Eco_'+k].objects)
def single(k):return [bpy.data.objects[k]]
def center(o):
    return sum((o.matrix_world@__import__('mathutils').Vector(v) for v in o.bound_box),__import__('mathutils').Vector())/8
views=[
('生态球穹顶    /    连续纬向曲面','DomePressure',single('DomePressure'),(2,-4,2)),
('西直廊    /    实墙门洞','Arcade + HabPortal',group('HabPortal')+[o for o in group('Arcade') if center(o).x<0 and o.name.startswith(('ArcadeRib','ArcadePressure','ArchGasket'))],(-6,-6,3)),
('生活区    /    扁拱','HabShell', [o for o in group('HabShell') if any(t in o.name for t in ['continuous vault','spring glazing','sculpted bow','east dorm glazing'])],(-4,3,3)),
('科研区    /    飞翼及悬挑舱','LabShell',[o for o in group('LabShell') if o.name.startswith('Lab | facet') or o.name=='Lab | roof'],(3,-5,3)),
('通信锅    /    抛物面','Paraboloid',single('Lab | paraboloid'),(2,-3,3)),
('轿厢    /    全景玻璃','CabPressure',single('CabPressure'),(1,-4,2)),
('光伏板    /    抱箍和双轨','PVPanel',[o for o in group('PVPanel') if o.name.startswith(('Rail ','Trunnion','Clamp','IP65','DC | string'))],(1,-2,-3)),
('扭矩管    /    轴座和套筒','PVFoot',group('PVFoot'),(3,-4,2)),
('双联柜    /    单侧检修位','CombinerBody + Door',group('CombinerBody')+group('CombinerDoor')+group('CoreModule'),(1,-5,1.65))]
out=[]
for title,name,objects,eye in views:
    verts=[];faces=[]
    for o in objects:
        me=o.data;off=len(verts)
        verts.extend([tuple(o.matrix_world@v.co) for v in me.vertices])
        faces.extend([[off+i for i in f.vertices] for f in me.polygons])
    out.append([title,name,eye,verts,faces])
subprocess.run(['python','-X','utf8','-B',str(Path(__file__).with_name('plates21.py')),'11'],input=json.dumps(out).encode(),check=True)
