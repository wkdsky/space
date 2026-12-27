"""Read-only comparison of both FBX takes with every vertex in the saved master."""
from pathlib import Path
import sys, json
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from studio import *
def sample(ob,t):
 s=b.context.scene;s.frame_set(int(t),subframe=t%1)
 ev=ob.evaluated_get(b.context.evaluated_depsgraph_get())
 x=np.empty(len(ev.data.vertices)*3,dtype='f')
 ev.data.vertices.foreach_get('co',x)
 m=np.array(ev.matrix_world)
 return np.array(x.reshape(-1,3))@m[:3,:3].T+m[:3,3]
b.ops.wm.open_mainfile(filepath=str(MASTER),load_ui=False)
ref={}
samples=[i for i in range(37)]
for obj in b.context.scene.objects:
 if obj.type!='MESH':continue
 ref[obj.name]=[sample(obj,f)-np.array(obj.location) for f in samples]
 assert all(im.has_data or Path(b.path.abspath(im.filepath)).is_file() for im in b.data.images if im.name.startswith('T_'))
 assert all(n.outputs[0].default_value<1e-5 for m in obj.data.materials for n in [m.node_tree.nodes['HeatAlpha']])
report={}
for name,rows in ref.items():
 s=fresh()
 b.ops.import_scene.fbx(filepath=str(OUT/(name+'.fbx')),use_image_search=False,use_anim=True,anim_offset=0)
 rig=next(o for o in s.objects if o.type=='ARMATURE')
 ob=next(o for o in s.objects if o.type=='MESH')
 report[name]={}
 for key in ['UntamedToTamed','TamedToUntamed']:
  for data,kind in [(rig,'Armature'),(ob.data.shape_keys,'Key')]:
   act=b.data.actions[kind+'|'+key];ad=data.animation_data_create();ad.action=act;ad.action_slot=act.slots[0]
  errors=[]
  for f in samples:
   target=rows[f if key=='UntamedToTamed' else 36-f];actual=sample(ob,f)
   errors.append(float(np.max(np.linalg.norm(target-actual,axis=1))))
   if f in (0,36):print(name,key,f,errors[-1],actual.min(0),actual.max(0),target.min(0),target.max(0))
  report[name][key]=dict(frames=len(samples),max_vertex_error_m=max(errors),worst_frame=errors.index(max(errors)))
print('ROUNDTRIP',json.dumps(report),flush=True)


from mathutils import Euler
sys.path.insert(0,str(TOOLS.parent/'EcoBase'))
from spec31 import read_fbx,triangles
fit=json.loads((TOOLS/'column_fit.json').read_text('utf8'))
pts,faces,_,_=triangles(read_fbx((OUT/'SM_Eco_SpecimenBM_R4A2.fbx').read_bytes()))
transform=np.array(Euler(tuple(map(radians,fit['xyz_euler_deg'])),'XYZ').to_matrix())
xyz=ref[fit['source']][-1]@transform.T
xyz-=(xyz.min(0)+xyz.max(0))*.5
error=float(np.linalg.norm(pts-xyz*fit['display_scale'],axis=1).max())
print('Static mesh vs sealed master',error)
assert error<2e-6
report['specimen_max_error_m']=error
(TOOLS/'roundtrip.json').write_text(json.dumps(report,indent=2))
