import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from studio import *
# All images in this directory are render layers for the six review plates.
for age in ['A','J','oldA','oldJ']:
 if len(sys.argv[sys.argv.index('--')+1:]) and 'wide' not in sys.argv and age not in sys.argv:continue
 old=age.startswith('old');baby=age.endswith('J')
 name='SK_JTS_ThermalWorm'+('_Juvenile' if baby else '')
 path=(Path('SourceArt/ThermalWorm')/(name+'.blend')).resolve() if old else MASTER
 b.ops.wm.open_mainfile(filepath=str(path),load_ui=False)
 s=b.context.scene
 for o in list(s.objects):
  if o.type in ('LIGHT','CAMERA'):b.data.objects.remove(o,do_unlink=True)
 obj=b.data.objects[name+('' if old else '_R4A')]
 rig=obj.modifiers[0].object
 enable(obj)
 studio();s.render.use_persistent_data=True
 s.cycles.samples=18
 for key,frame in [('C',36),('H',0),('R',12.6),('S',25.2)]:
  if key in 'RS' and age!='A':continue
  if age=='oldJ' and key=='H':continue
  for tag,angle in [('F',front),('Q',three),('L',side),('B',(-1,0,.27)),('T',(.0001,0,1))]:
   if key in 'RS' and tag not in 'FQ':continue
   if tag=='B' and baby:continue
   if tag=='L' and age=='oldJ':continue
   if tag=='T' and age!='J':continue
   w,h=(1120,1120) if tag=='F' else ((1616,1120) if tag=='Q' else (1136,870))
   if tag=='F':w=1952 if baby and key=='C' else 1330
   if 'wide' in sys.argv and (tag!='F' or key!='C'):continue
   capture(obj,rig,frame,angle,age+key+tag,w,h,tag=='F')
