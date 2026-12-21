import unreal as u
base='/Game/Space/Planets/MarsSystem/Mars'
dest=base+'/Creatures/ThermalWorm'
lib=u.EditorAssetLibrary
def asset(name):
 a=u.load_asset(dest+'/'+name)
 assert a,name
 return a
def setp(o,**kw):
 for k,v in kw.items():o.set_editor_property(k,v)
def compile_save(bp):
 u.BlueprintEditorLibrary.compile_blueprint(bp)
 assert lib.save_loaded_asset(bp,False)
adult=asset('SK_JTS_ThermalWorm')
young=asset('SK_JTS_ThermalWorm_Juvenile')
close=asset('Anim_UntamedToTamed')
open_clip=asset('Anim_TamedToUntamed')
for mesh in (adult,young):
 assert mesh.skeleton==adult.skeleton
 assert len(mesh.materials)==5 and all(m.material_interface for m in mesh.materials)
for seq in [close,open_clip]:assert abs(seq.get_play_length()-1.2)<.04
name='ABP_JTS_ThermalWorm'
if lib.does_asset_exist(dest+'/'+name):
 anim=asset(name)
else:
 factory=u.AnimBlueprintFactory()
 setp(factory,target_skeleton=adult.skeleton,parent_class=u.load_class(None,'/Script/space.JTSThermalWormAnimInstance'))
 anim=u.AssetToolsHelpers.get_asset_tools().create_asset(name,dest,u.AnimBlueprint,factory)
 assert anim
setp(u.get_default_object(anim.generated_class()),closing=close,opening=open_clip)
compile_save(anim)
bp=u.load_asset(base+'/RefAssets/BP_Mars_Earthworm')
c=u.get_default_object(bp.generated_class())
t=next(x for x in c.get_components_by_class(u.ActorComponent) if x.get_name()=='Tactics')
m=c.get_component_by_class(u.SkeletalMeshComponent)
fx=u.load_asset(base+'/Creatures/BR_StasisIsopod/VFX/NS_BR_Phase2_PressureLeaks')
assert fx
setp(t,adult_worm_mesh=adult,young_worm_mesh=young,worm_transition=close,worm_heat_effect=fx)
setp(m,skeletal_mesh_asset=adult,override_materials=[],animation_mode=u.AnimationMode.ANIMATION_BLUEPRINT,anim_class=anim.generated_class(),relative_location=u.Vector(0,0,0),relative_rotation=u.Rotator(0,0,0),relative_scale3d=u.Vector(1,1,1))
compile_save(bp)
u.log_warning('WORM BOUND '+str(bp))
