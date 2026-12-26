"""Read actual unsplit mesh loops without applying the bevel modifiers."""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io_r2 import *
import bpy
bpy.ops.wm.open_mainfile(filepath=str(master))
views=[
('生态球玻璃   /   160 × 40','DomePressure',(2,-4,2)),
('两段式气闸   /   圆肩','AirlockCasing',(3,-5,2)),
('西连廊   /   变向拱壳','ArcadePressure.001',(-3,-5,3)),
('生活舱   /   连续扁拱','Hab | continuous vault',(-3,-4,2)),
('通信锅   /   抛物面','Lab | paraboloid',(2,-3,3)),
('井坑   /   玻璃护栏','PitRailGlass',(1,-4,2)),
('升降井   /   上段玻璃','ShaftPressure',(1,-4,1.3)),
('轿壁   /   全景玻璃','CabPressure',(1,-4,1.6)),
('轿厢   /   整体扶手','CabRail',(2,-4,2.85))]
out=[]
for title,name,eye in views:
    o=bpy.data.objects[name];me=o.data
    out.append([title,name,eye,[tuple(o.matrix_world@v.co) for v in me.vertices],[list(f.vertices) for f in me.polygons]])
subprocess.run(['python','-X','utf8','-B',str(Path(__file__).with_name('plates.py')),'wire'],input=json.dumps(out).encode(),check=True)
