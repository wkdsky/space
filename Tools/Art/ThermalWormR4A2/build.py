import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from checks import *
def archive(young):
 path=Path('SourceArt/ThermalWorm')/('SK_JTS_ThermalWorm'+('_Juvenile' if young else '')+'.blend')
 b.ops.wm.open_mainfile(filepath=str(path.resolve()),load_ui=False)
 s=b.context.scene
 rig=next(o for o in s.objects if o.type=='ARMATURE')
 mesh=next(o.data for o in s.objects if o.type=='MESH' and len(o.data.vertices)>10)
 return dict(file=str(path),fps=s.render.fps,actions={a.name:list(a.frame_range) for a in b.data.actions if 'Tamed' in a.name},
  bones={j.name:j.parent.name if j.parent else None for j in rig.data.bones},vertices=len(mesh.vertices),tris=len(mesh.loop_triangles),
  material_slots=[m.name for m in mesh.materials],rest_length_m=max(v.co.x for v in mesh.vertices)-min(v.co.x for v in mesh.vertices))
def export(obj,rig,act,rev,F,stats):
 s=b.context.scene
 s.unit_settings.system='METRIC';s.unit_settings.scale_length=.01
 obj.location=rig.location=X*0
 obj.data.transform(M.Scale(100,4),shape_keys=True);rig.data.transform(M.Scale(100,4))
 for tree in [obj.data.shape_keys]+[mat.node_tree for mat in obj.data.materials]:
  for fc in tree.animation_data.drivers:fc.driver.expression=fc.driver.expression.replace('x/','x/100/')
 ad=rig.animation_data;ad.action=None
 for clip,key in zip([act,rev],['UntamedToTamed','TamedToUntamed']):
  for fc in clip.layers[0].strips[0].channelbag(clip.slots[0]).fcurves:
   if fc.data_path.endswith('.location'):
    for pt in fc.keyframe_points:pt.co.y*=100
    fc.update()
  tr=ad.nla_tracks.new();tr.name=key
  strip=tr.strips.new(key,0,clip);strip.name=key;strip.extrapolation='NOTHING'
 b.ops.object.select_all(action='DESELECT');obj.select_set(True);rig.select_set(True)
 b.context.view_layer.objects.active=rig
 s.frame_set(36);b.context.view_layer.update()
 old=rig.name;rig.name='Armature'
 file=OUT/(obj.name+'.fbx')
 b.ops.export_scene.fbx(filepath=str(file),use_selection=True,object_types={'MESH','ARMATURE'},use_mesh_modifiers=False,
  axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR',add_leaf_bones=False,
  bake_anim=True,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=True,bake_anim_simplify_factor=0,path_mode='RELATIVE')
 rig.name=old
def proof(pack):
 obj,rig,act,rev,F,stats=pack
 s=b.context.scene
 def evaluated(frame):
  s.frame_set(frame);b.context.view_layer.update()
  ev=obj.evaluated_get(b.context.evaluated_depsgraph_get())
  return np.array([v.co[:] for v in ev.data.vertices])
 def bones():return {p.name:list(p.head) for p in rig.pose.bones}
 v=evaluated(36);cold=bones();hot=evaluated(0)
 return dict(cold=v.tolist(),hot=hot.tolist(),bones=cold,raised=bones(),groups=F.groups,faces=[list(p.vertices) for p in obj.data.polygons],
  triangles=[list(p.vertices) for p in obj.data.loop_triangles],axes={k:list(axis) for k,(_,axis,_) in F.hinges.items()})
def run():
 old=[archive(y) for y in (False,True)]
 s=fresh();studio();packs=[];report=[]
 for y in (False,True):
  pack=make(y);packs.append(pack);obj,rig,act,rev,F,stats=pack
  audit(*pack)
  stats['original']=old[y];stats['same_hierarchy']=old[y]['bones']==stats['bones']
  assert stats['same_hierarchy'] and not stats['non_manifold']
  assert not stats['open_panel_contacts'] and not stats['intrusions'] and stats['max_join_mm'] < .002
  assert not any(stats['closed_teeth_hits'].values()) and not any(stats['closed_sheath_hits'].values())
  report.append(stats)
  if not y:(TOOLS/'section.json').write_text(json.dumps(proof(pack)))
  obj.location=rig.location=V((.0,-.89 if y else .23,0))
 s.frame_set(36)
 for label,t in [('ATTACK',0),('RETRACT 35%',13),('SEAL 70%',25),('TAMED',36)]:s.timeline_markers.new(label,frame=t)
 cam=s.camera;cam.location=V((4,3,2));cam.rotation_euler=(V((-.23,.05,.24))-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=2.59
 s.render.resolution_x=1920;s.render.resolution_y=1440;s.render.filepath='//'
 for a in b.context.screen.areas:
  if a.type=='VIEW_3D':
   v=a.spaces.active;v.overlay.show_overlays=False;v.region_3d.view_distance=2.6
   v.region_3d.view_rotation=cam.rotation_euler.to_quaternion();v.region_3d.view_location=V((-.2,0,.28))
   v.shading.color_type='TEXTURE'
 for im in b.data.images:
  if im.name.startswith('T_'):im.filepath='//Textures/'+Path(im.filepath).name
 b.ops.wm.save_as_mainfile(filepath=str(MASTER),relative_remap=False,compress=True)
 for pack in packs:export(*pack)
 for stats in report:
  fresh();b.context.scene.render.fps=30
  path=OUT/(stats['name']+'.fbx')
  b.ops.import_scene.fbx(filepath=str(path),use_anim=True,anim_offset=0,use_image_search=False)
  ob=next(o for o in b.context.scene.objects if o.type=='MESH')
  r=next(o for o in b.context.scene.objects if o.type=='ARMATURE')
  actions={}
  for a in b.data.actions:
   slots=[]
   for slot in a.slots:
    curves=a.layers[0].strips[0].channelbag(slot).fcurves
    for fc in curves:
     if 'key_blocks' in fc.data_path:slots.append([fc.data_path,fc.evaluate(0),fc.evaluate(18),fc.evaluate(36)])
   actions[a.name]=[list(a.frame_range),slots]
  stats['fbx']=dict(bytes=path.stat().st_size,bones=len(r.data.bones),collar_parent=r.data.bones[COL].parent.name,
    shape_keys=list(ob.data.shape_keys.key_blocks.keys()),actions=actions,triangles=len(ob.data.loop_triangles),
    slots=len(ob.data.materials),uv=len(ob.data.uv_layers))
  assert stats['bones']=={j.name:j.parent.name if j.parent else None for j in r.data.bones}
  assert len(ob.data.loop_triangles)==stats['tris']
  print(stats['fbx'],flush=True)
 (TOOLS/'build.json').write_text(json.dumps(report,indent=2))
if __name__=='__main__':run()
