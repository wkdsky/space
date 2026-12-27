import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from rig import *
def studio():
 s=b.context.scene
 s.render.engine='CYCLES';s.cycles.device='GPU'
 prefs=b.context.preferences.addons['cycles'].preferences;prefs.compute_device_type='OPTIX';prefs.refresh_devices()
 for dev in prefs.devices:dev.use=dev.type=='OPTIX'
 s.cycles.samples=5 if 'draft' in sys.argv else 16;s.cycles.use_denoising=True
 s.cycles.max_bounces=4;s.cycles.diffuse_bounces=2;s.cycles.sample_clamp_indirect=4
 s.render.resolution_percentage=100;s.render.film_transparent=True
 s.render.image_settings.color_mode='RGBA';s.render.image_settings.file_format='PNG'
 s.world=b.data.worlds.new('Polar atelier');s.world.color=(.10,.13,.18)
 s.view_settings.view_transform='AgX';s.view_settings.look='AgX - Medium High Contrast'
 s.view_settings.exposure=-.42
 for p,en,size,col in [((3,-3,4),345,2.6,(1,.94,.89)),((-2,2,3),540,2,(.56,.82,1)),((3,2,2.85),96,2.4,(.83,.91,1)),((.2,-1.5,3),70,1,(1,.94,.82))]:
  b.ops.object.light_add(type='AREA',location=p);l=b.context.object;l.data.energy=en;l.data.shape='DISK';l.data.size=size;l.data.color=col;l.rotation_euler=(-V(p)).to_track_quat('-Z','Y').to_euler()
 b.ops.object.camera_add();cam=s.camera=b.context.object;cam.data.type='ORTHO'
 return s
def enable(obj):
 for o in b.context.scene.objects:
  if o.type=='MESH':o.hide_render=o!=obj
def capture(obj,rig,frame,angle,file,w=700,h=700,face=False):
 s=b.context.scene;cam=s.camera
 s.frame_set(int(frame),subframe=frame%1);b.context.view_layer.update()
 ev=obj.evaluated_get(b.context.evaluated_depsgraph_get())
 coords=np.empty(len(ev.data.vertices)*3,dtype='f');ev.data.vertices.foreach_get('co',coords)
 coords=coords.reshape(-1,3)
 R=(-V(angle)).to_track_quat('-Z','Y')
 projected=coords@np.array(R.to_matrix())
 lo=projected.min(0);hi=projected.max(0);center=R@V((lo+hi)*.5)+obj.location
 width=max(hi[0]-lo[0],(hi[1]-lo[1])*w/h)*1.105
 if face:
  center=rig.pose.bones[COL].head+rig.location+X*.22
  width=(.64 if 'Juvenile' not in obj.name else .52) if frame>=23 else (1.015 if 'Juvenile' not in obj.name else .75)
  if file.startswith('old'):width=.73
  elif file.startswith('prev'):width=.59
  elif 0<frame<23:width=(.685+.33*max(0,1-frame/20))
  width*=max(1,w/h)
 cam.data.ortho_scale=width
 cam.location=center+V(angle).normalized()*5;cam.rotation_euler=R.to_euler()
 s.render.resolution_x=w;s.render.resolution_y=h
 s.render.filepath=str(TOOLS/(file+'.png'))
 b.ops.render.render(write_still=True)
def fresh():
 b.ops.wm.read_factory_settings(use_empty=True);b.context.preferences.filepaths.save_version=0
 s=b.context.scene;s.render.fps=30;s.frame_start=0;s.frame_end=36
 return s
front=(1,0,.018);three=(1,.84,.38);side=(0,1,.06)
if __name__=='__main__' and 'draft' in sys.argv:
 s=fresh();studio()
 for young in (False,True):
  obj,rig,act,rev,F,stats=make(young)
  enable(obj)
  for i,(f,a) in enumerate([(36,front),(36,three),(0,front),(0,three),(12.6,front)]):
   s.frame_set(int(f),subframe=f%1)
   print('KEYS',f,[round(k.value,3) for k in obj.data.shape_keys.key_blocks],obj.data.materials[0].node_tree.nodes['HeatAlpha'].outputs[0].default_value,rig.pose.bones[COL].head,flush=True)
   capture(obj,rig,f,a,'test%d%d'%(young,i),600,540,a==front)
