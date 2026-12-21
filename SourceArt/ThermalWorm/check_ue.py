import unreal as u
base='/Game/Space/Planets/MarsSystem/Mars'
dest=base+'/Creatures/ThermalWorm/'
def prop(o,key):return o.get_editor_property(key)
def asset(key):
 v=u.load_asset(dest+key)
 assert v,key
 return v
def log(v):u.log_warning('WORM '+str(v))
bp=u.load_asset(base+'/RefAssets/BP_Mars_Earthworm')
c=u.get_default_object(bp.generated_class())
t=next(x for x in c.get_components_by_class(u.ActorComponent) if x.get_name()=='Tactics')
m=c.get_component_by_class(u.SkeletalMeshComponent)
abp=asset('ABP_JTS_ThermalWorm').generated_class()
a=u.get_default_object(abp)
adult=asset('SK_JTS_ThermalWorm')
young=asset('SK_JTS_ThermalWorm_Juvenile')
closing=asset('Anim_UntamedToTamed')
opening=asset('Anim_TamedToUntamed')
for o,key,v in [(a,'closing',closing),(a,'opening',opening),(m,'anim_class',abp),(m,'skeletal_mesh_asset',adult),(t,'adult_worm_mesh',adult),(t,'young_worm_mesh',young),(t,'worm_transition',closing)]:
 assert prop(o,key)==v,(key,prop(o,key))
assert prop(t,'worm_heat_effect')
assert adult.skeleton==young.skeleton==asset('SK_JTS_ThermalWorm_Skeleton')
for body in [adult,young]:
 assert len(body.materials)==5
 for slot in body.materials:
  assert slot.material_interface==asset(str(slot.material_slot_name))
log('BP and materials OK')
for clip in (closing,opening):
 assert abs(clip.get_play_length()-1.2)<.0001
ext=u.AnimPoseExtensions
def sample(clip,frame):
 return ext.get_anim_pose_at_time(clip,frame/30.,u.AnimPoseEvaluationOptions())
def transform(p,key):return ext.get_bone_pose(p,key,u.AnimPoseSpaces.WORLD)
for f in range(37):
 p=sample(closing,f)
 q=sample(opening,36-f)
 if f==0:
  names=[str(k) for k in ext.get_bone_names(p)]
  log(names)
  assert all(k in names for k in ['Root','Petal_UL','Petal_LL','InnerMaw_Retract','Head_Root_Tuck','Spine_11','Neck_Collar_Sheath'])
 for k in names:
  x=transform(p,k);y=transform(q,k)
  assert (x.translation-y.translation).length()<.3,(f,k,x,y)
 if f in (0,12,24,30,36):
  point=transform(p,'Head_Root_Tuck').translation
  scale=transform(p,'InnerMaw_Retract').scale3d.x
  log((f,point,scale))
  assert abs(point.x-(14.5 if f>=30 else 24.5))<.05,point
  assert abs(scale-({0:1,12:.25}.get(f,.15)))<.001,scale
log('PASS')
