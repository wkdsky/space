"""Render the actual saved masters with the same studio lights and AgX view."""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from studio import *
samples={}
for age in ['A','J','prevJ','oldJ','prevA','oldA']:
 if 'moving' in sys.argv and age not in ('A','J'):continue
 old=age.startswith('old');prev=age.startswith('prev');baby=age.endswith('J')
 name='SK_JTS_ThermalWorm'+('_Juvenile' if baby else '')
 path=(Path('SourceArt/ThermalWorm')/(name+'.blend')).resolve() if old else (OUT.parent/'R4A_Worm/ThermalWorm_R4A_Master.blend' if prev else MASTER)
 b.ops.wm.open_mainfile(filepath=str(path),load_ui=False)
 s=b.context.scene
 for o in list(s.objects):
  if o.type in ('LIGHT','CAMERA'):b.data.objects.remove(o,do_unlink=True)
 obj=b.data.objects[name+('' if old else '_R4A' if prev else '_R4A2')]
 rig=obj.modifiers[0].object
 enable(obj)
 studio();s.render.use_persistent_data=True
 s.cycles.samples=24
 s.cycles.denoiser='OPTIX'
 s.cycles.use_denoising=True
 s.cycles.adaptive_threshold=.055
 for key,h in [('C',0),('H',1),('D',.70),('P',.45),('I',.20)]:
  if key in 'DPI' and age!='A':continue
  if (old or prev) and key!='C':continue
  frame=36*((1-h)/1.95 if h>=.35 else 1-h/.525)
  s.frame_set(int(frame),subframe=frame%1)
  if age=='A':
   measured=[m.node_tree.nodes['HeatAlpha'].outputs[0].default_value for m in obj.data.materials]
   assert max(abs(q-h) for q in measured)<1e-5
   samples[key]=dict(frame=frame,heat=measured,hinge_deg=degrees(rig.pose.bones['Petal_UL'].rotation_quaternion.angle))
  for tag,angle in [('F',front),('Q',three),('L',side),('B',(-1,0,.29)),('T',(.0001,0,1))]:
   if key=="C" and "moving" in sys.argv:continue
   if key in 'DPI' and tag not in 'FQ':continue
   if (old or prev) and tag not in ('FQ' if baby else 'Q'):continue
   if tag=='B' and baby or tag=='T' and not baby:continue
   w,height=(1184,1184) if tag=='F' else (1512,1120)
   capture(obj,rig,frame,angle,age+key+tag,w,height,tag=='F')
(TOOLS/'samples.json').write_text(json.dumps(samples,indent=2))
