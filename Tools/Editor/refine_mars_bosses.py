"""Configure chapter-specific boss art on existing generic combat/phase rules."""
from pathlib import Path
import json,runpy
import unreal as u

def attack(windup,active,recovery,damage,reach=500,radius=250,cooldown=5,arc=130):
 a=u.JTSBossAttack()
 for k,v in dict(windup=windup,active=active,recovery=recovery,damage=damage,reach=reach,radius=radius,cooldown=cooldown,arc_degrees=arc).items():a.set_editor_property(k,v)
 return a

def stage(threshold,walk,charge,attacks,summon=None,count=0):
 p=u.JTSBossPhase()
 for k,v in dict(enter_below_health=threshold,walk_speed=walk,charge_speed=charge,attacks=attacks,summon_class=summon,summon_count=count).items():p.set_editor_property(k,v)
 return p

def configure_tuantuan(c,base,forms,flip_clearance_cm):
 phase=c.get_component_by_class(u.JTSBossPhaseComponent)
 combat=c.combat
 steering=c.get_component_by_class(u.JTSPlanetSurfaceSteeringComponent)
 enum=u.JTSBossAction
 larva=u.load_class(None,'/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_Larva.BP_Mars_Larva_C')
 assert larva
 for obj in (c,c.health,phase,combat,steering):obj.modify()
 c.set_editor_property('extra_player_health',260)
 c.health.set_editor_property('max_health',1050)
 phases=[stage(1,185,1050,{
            enum.CHARGE:attack(1.2,1.55,1.25,29,radius=200,cooldown=4.8),
            enum.SLAM:attack(.85,.24,1.05,26,475,305,3.8),
            enum.SWEEP:attack(.68,.38,.95,21,630,250,3.4,175)}),
         stage(.68,210,1125,{
            enum.SLAM:attack(.9,.28,.96,28,535,330,3.7),
            enum.SWEEP:attack(.72,.4,.88,23,660,250,3.2,180)},larva,3),
         stage(.34,300,1430,{
            enum.CHARGE:attack(.82,1.2,.85,33,radius=225,cooldown=3.6),
            enum.SLAM:attack(.68,.23,.78,30,525,325,2.9),
            enum.SWEEP:attack(.60,.36,.70,27,690,270,2.7,195)}),
         stage(.17,355,1620,{
            enum.CHARGE:attack(.65,1.05,.72,38,radius=235,cooldown=3.1),
            enum.SLAM:attack(.55,.22,.61,34,545,335,2.5),
            enum.SWEEP:attack(.5,.34,.60,31,710,280,2.3,205)})]
 tuning=((base,.62,95,.82),(base,1,110,.68),(forms[0],1.35,145,.40),(forms[1],1.65,175,.28))
 for phase_data,(form,multiplier,turn,pause) in zip(phases,tuning):
  for key,value in dict(form=form,damage_multiplier=multiplier,turn_speed_degrees=turn,attack_pause=pause).items():
   phase_data.set_editor_property(key,value)
 phases[1].set_editor_property('summon_interval',13)
 phases[1].set_editor_property('max_live_summons',8)
 phase.set_editor_property('flipped_mesh_offset',u.Vector(0,0,flip_clearance_cm))
 phase.set_editor_property('cooperative_flip',True)
 phase.set_editor_property('phases',phases)
 steering.set_editor_property('body_radius',265)
 for key,value in dict(stagger_on_charge_obstacle=True,charge_obstacle_stagger_seconds=6,
                       stagger_seconds=.9,stagger_threshold=0,arena_body_inset=420,
                       turn_speed_degrees=95,turn_acceleration_degrees=360).items():
  combat.set_editor_property(key,value)


def apply_tuantuan_encounter():
 """Apply encounter balance and Seed Vault collision to the existing assets."""
 from rebuild_mars_station_structure import block, context
 from rebuild_mars_v3_underground import floor_frame

 levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
 world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
 if not world or world.get_name()!='L_SpaceWorld':
  assert levels.load_level('/Game/Space/Maps/L_SpaceWorld')
 sub,actors,planet=context()
 encounter=actors['MC_Encounter_Tuantuan']
 bp=u.load_asset('/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_Tuantuan')
 assert encounter.get_editor_property('boss_class')==bp.generated_class()
 bp.modify()
 c=u.get_default_object(bp.generated_class())
 folder='/Game/Space/Creatures/Tuantuan/SK_MP_Tuantuan'
 base=u.load_asset(folder)
 forms=[u.load_asset(folder+'_'+name) for name in ('ShedRear','Soft')]
 assert all(mesh and mesh.skeleton==base.skeleton for mesh in forms)
 flip_clearance=json.loads((Path(u.Paths.project_dir())/'SourceArt/MarsBosses/Refined/manifest.json').read_text())['Tuantuan']['flip_clearance_cm']
 configure_tuantuan(c,base,forms,flip_clearance)
 u.BlueprintEditorLibrary.compile_blueprint(bp)
 assert u.EditorAssetLibrary.save_loaded_asset(bp,False)

 encounter.modify()
 encounter.set_editor_property('lock_arena_on_enter',False)
 room=encounter.get_editor_property('trigger_room')
 room.modify()
 room.bounds.modify()
 extent=room.bounds.get_unscaled_box_extent()
 door=actors['MC_SeedVault_Door']
 door_in_room=room.get_actor_transform().inverse_transform_location(door.get_actor_location())
 assert 1100 < abs(door_in_room.y) < 1300,door_in_room
 room.bounds.set_box_extent(u.Vector(extent.x,abs(door_in_room.y),extent.z))
 frame=floor_frame(actors['MC_S22_SeedVault_Floor'])
 for side,x,y in (('West',-680,320),('East',680,460)):
  block(sub,actors,planet,'MC_Tuantuan_ChargePillar_'+side,frame,(x,y,485),(150,150,970),'Alloy')
 assert levels.save_current_level()
 u.log('TUANTUAN_ENCOUNTER_SAVED')

def tuantuan_materials(source, folder, revision, save):
 ea=u.EditorAssetLibrary
 at=u.AssetToolsHelpers.get_asset_tools()
 name='T_MP_TuantuanPalette'
 texture=u.load_asset(folder+'/'+name) if ea.does_asset_exist(folder+'/'+name) else None
 if not texture or ea.get_metadata_tag(texture,'MarsBossRevision')!=revision:
  task=u.AssetImportTask()
  task.filename=str(source/(name+'.png'))
  task.destination_path=folder
  task.destination_name=name
  task.automated=True
  task.replace_existing=True
  at.import_asset_tasks([task])
  texture=task.get_objects()[0]
  texture.set_editor_property('filter',u.TextureFilter.TF_NEAREST)
  texture.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_EDITOR_ICON)
  texture.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
  texture.set_editor_property('srgb',True)
  ea.set_metadata_tag(texture,'MarsBossRevision',revision)
  save(texture)

 lib=u.MaterialEditingLibrary
 materials={}
 for slot,name in (('MP_Palette','M_MP_TuantuanPalette'),('MP_Luminous','M_MP_TuantuanLuminous')):
  mat=u.load_asset(folder+'/'+name) if ea.does_asset_exist(folder+'/'+name) else None
  if not mat:
   mat=at.create_asset(name,folder,u.Material,u.MaterialFactoryNew())
  if ea.get_metadata_tag(mat,'MarsBossRevision')!=revision:
   lib.delete_all_material_expressions(mat)
   mat.set_editor_property('used_with_skeletal_mesh',True)
   mat.set_editor_property('two_sided',True)
   color=lib.create_material_expression(mat,u.MaterialExpressionTextureSample,-400,0)
   color.set_editor_property('texture',texture)
   lib.connect_material_property(color,'RGB',u.MaterialProperty.MP_BASE_COLOR)
   roughness=lib.create_material_expression(mat,u.MaterialExpressionConstant,-400,200)
   roughness.set_editor_property('r',.84)
   lib.connect_material_property(roughness,'',u.MaterialProperty.MP_ROUGHNESS)
   specular=lib.create_material_expression(mat,u.MaterialExpressionConstant,-400,275)
   specular.set_editor_property('r',.24)
   lib.connect_material_property(specular,'',u.MaterialProperty.MP_SPECULAR)
   if slot=='MP_Luminous':
    intensity=lib.create_material_expression(mat,u.MaterialExpressionConstant,-400,350)
    intensity.set_editor_property('r',.25)
    emission=lib.create_material_expression(mat,u.MaterialExpressionMultiply,-160,150)
    lib.connect_material_expressions(color,'RGB',emission,'A')
    lib.connect_material_expressions(intensity,'',emission,'B')
    lib.connect_material_property(emission,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
   lib.recompile_material(mat)
   ea.set_metadata_tag(mat,'MarsBossRevision',revision)
   save(mat)
  materials[slot]=mat
 return materials


def refine_tuantuan(source,data,task,save):
 ea=u.EditorAssetLibrary
 folder='/Game/Space/Creatures/Tuantuan'
 animation_folder=folder+'/Animations'
 revision=str(data['revision'])
 world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
 assert not u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world(),'Stop PIE before reimporting Tuantuan'
 flag='Interchange.FeatureFlags.Import.FBX'
 previous=u.SystemLibrary.get_console_variable_int_value(flag)
 if previous and world:
  u.SystemLibrary.execute_console_command(world,flag+' 0')
 assert u.SystemLibrary.get_console_variable_int_value(flag)==0,'Tuantuan requires the legacy FBX importer'

 def load(path):
  return u.load_asset(path) if ea.does_asset_exist(path) else None

 def import_if_old(path,name,skeleton=None,animation=False,force=False):
  asset=load(path+'/'+name)
  if force or not asset or ea.get_metadata_tag(asset,'MarsBossRevision')!=revision:
   item=task(source/(name+'.fbx'),path,name,True,animation,skeleton)
   if not animation:
    mode=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    item.options.skeletal_mesh_import_data.set_editor_property('normal_import_method',mode)
    if asset:
     asset.get_editor_property('asset_import_data').set_editor_property('normal_import_method',mode)
   u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([item])
   objects=item.get_objects()
   assert objects,item.filename
   asset=load(path+'/'+name)
   assert asset and asset in objects,item.filename
  return asset

 base_name=data['mesh']
 base=load(folder+'/'+base_name)
 reimport=not base or ea.get_metadata_tag(base,'MarsBossRevision')!=revision
 try:
  base=import_if_old(folder,base_name,base.skeleton if base else None)
  skeleton=base.skeleton
  forms=[import_if_old(folder,base_name+'_'+variant,skeleton,force=reimport)
         for variant in ('ShedRear','Soft')]
  actions={getattr(u.JTSBossAction,{'TurnLeft':'TURN_LEFT','TurnRight':'TURN_RIGHT'}.get(clip,clip.upper())):
           import_if_old(animation_folder,'A_MP_Tuantuan_'+clip,skeleton,True,reimport)
           for clip in data['clips']}
 finally:
  if previous and world:
   u.SystemLibrary.execute_console_command(world,flag+' '+str(previous))

 materials=tuantuan_materials(source,folder,revision,save)
 for mesh in [base,*forms]:
  assert mesh.skeleton==skeleton,mesh
  slots=list(mesh.materials)
  slot_names={str(slot.material_slot_name) for slot in slots}
  assert slot_names==materials.keys(),(mesh,slot_names)
  for slot in slots:
   name=str(slot.material_slot_name)
   slot.material_interface=materials[name]
  mesh.set_editor_property('materials',slots)
 for animation in actions.values():
  assert animation.get_editor_property('skeleton')==skeleton and animation.get_play_length()>0,animation
 pose_options=u.AnimPoseEvaluationOptions()
 pose_options.optional_skeletal_mesh=base
 pose_lib=u.AnimPoseExtensions
 idle_pose=pose_lib.get_anim_pose_at_time(actions[u.JTSBossAction.IDLE],0,pose_options)
 assert pose_lib.is_valid(idle_pose)
 space=u.AnimPoseSpaces.WORLD
 for get_bone in (pose_lib.get_bone_pose,pose_lib.get_ref_bone_pose):
  root_pose=get_bone(idle_pose,'Root',space)
  head_pose=get_bone(idle_pose,'Head',space)
  assert all(abs(getattr(root_pose.scale3d,axis)-1)<.001 for axis in 'xyz'),root_pose
  assert 235<head_pose.translation.x<243,head_pose

 bp=u.load_asset('/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_Tuantuan')
 bp.modify()
 c=u.get_default_object(bp.generated_class())
 c.modify()
 c.mesh.modify()
 c.mesh.set_skeletal_mesh_asset(base)
 c.mesh.set_relative_scale3d(u.Vector(1,1,1))
 c.mesh.set_relative_location(u.Vector(),False,False)
 c.mesh.set_relative_rotation(u.Rotator(),False,False)
 c.mesh.set_editor_property('override_materials',[])
 c.set_editor_property('animations',actions)
 zones=[]
 for row in data['hit_zones']:
  low,high=row['min_m'],row['max_m']
  assert c.mesh.get_bone_index(row['bone'])>=0,row['bone']
  z=u.JTSBossHitZone()
  z.set_editor_property('bone',row['bone'])
  z.set_editor_property('center',u.Vector(*[50*(a+b) for a,b in zip(low,high)]))
  z.set_editor_property('half_extent',u.Vector(*[50*(b-a) for a,b in zip(low,high)]))
  z.set_editor_property('damage_multiplier',1)
  z.set_editor_property('blocks_movement',row['blocks_movement'])
  zones.append(z)
 c.set_editor_property('hit_zones',zones)
 steering=c.get_component_by_class(u.JTSPlanetSurfaceSteeringComponent)
 steering.set_editor_property('body_ground_clearance',15)
 configure_tuantuan(c,base,forms,data['flip_clearance_cm'])
 u.BlueprintEditorLibrary.compile_blueprint(bp)
 c=u.get_default_object(bp.generated_class())
 assert c.mesh.get_skeletal_mesh_asset()==base
 assert len(c.get_editor_property('hit_zones'))==len(zones)
 assert dict(c.get_editor_property('animations'))==actions
 phase=c.get_component_by_class(u.JTSBossPhaseComponent)
 assert [p.get_editor_property('form') for p in phase.get_editor_property('phases')[2:]]==forms
 assert abs(phase.get_editor_property('flipped_mesh_offset').z-data['flip_clearance_cm'])<.01

 save(skeleton)
 for asset in [*forms,*actions.values(),base]:
  ea.set_metadata_tag(asset,'MarsBossRevision',revision)
  save(asset)
 save(bp)
 return {'bounds':{m.get_name():str(m.get_bounds()) for m in [base,*forms]},
         'clips':{a.get_name():a.get_play_length() for a in actions.values()},
         'hit_zones':len(zones),'flip_clearance_cm':data['flip_clearance_cm']}


def refine(only=None):
 root=Path(u.Paths.project_dir()).resolve();source=root/'SourceArt/MarsBosses/Refined'
 helper=runpy.run_path(str(root/'Tools/Art/moon_surface_unreal.py'))
 task=helper['fbx_task'];imports=helper['import_tasks'];save=helper['save'];results={}
 palette='/Game/Space/Environment/MarsSystem/Chapter/Refined/'
 for name,data in json.loads((source/'manifest.json').read_text()).items():
  if only and name!=only:continue
  if name=='Tuantuan':
   results[name]=refine_tuantuan(source,data,task,save)
   continue
  folder='/Game/Space/Creatures/'+name;meshname=data['mesh'];m=u.load_asset(folder+'/'+meshname)
  reimport=not m or u.EditorAssetLibrary.get_metadata_tag(m,'MarsBossRevision')!='2'
  if reimport:imports([task(source/(meshname+'.fbx'),folder,meshname,True)])
  m=u.load_asset(folder+'/'+meshname);assert m
  slots=list(m.materials)
  for slot in slots:slot.material_interface=u.load_asset(palette+('M_MP_Luminous' if str(slot.material_slot_name)=='MP_Luminous' else 'M_MP_Palette'))
  m.set_editor_property('materials',slots);save(m);save(m.skeleton)
  pending=[]
  for clip in data['clips']:
   asset='A_MP_'+name+'_'+clip
   if reimport or not u.load_asset(folder+'/Animations/'+asset):pending.append(task(source/(asset+'.fbx'),folder+'/Animations',asset,True,True,m.skeleton))
  if pending:imports(pending)
  bp=u.load_asset('/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_'+name);c=u.get_default_object(bp.generated_class());c.mesh.set_skeletal_mesh_asset(m);c.mesh.set_relative_scale3d(u.Vector(1,1,1));c.mesh.set_relative_location(u.Vector(),False,False);c.mesh.set_relative_rotation(u.Rotator(),False,False);c.mesh.set_editor_property('override_materials',[])
  actions={}
  for clip in data['clips']:
   a=u.load_asset(folder+'/Animations/A_MP_'+name+'_'+clip);assert a,clip
   actions[getattr(u.JTSBossAction,{'TurnLeft':'TURN_LEFT','TurnRight':'TURN_RIGHT'}.get(clip,clip.upper()))]=a;save(a)
  c.set_editor_property('animations',actions)
  zones=[]
  rows=[('Body',(0,0,430),(235,235,270),1,True)]+[('Arm'+str(i),(0,0,740),(70,70,70),.8,False) for i in range(4)]
  for bone,center,extent,mult,block in rows:
   z=u.JTSBossHitZone();z.set_editor_property('bone',bone);z.set_editor_property('center',u.Vector(*center));z.set_editor_property('half_extent',u.Vector(*extent));z.set_editor_property('damage_multiplier',mult);z.set_editor_property('blocks_movement',block);zones.append(z)
  c.set_editor_property('hit_zones',zones)
  steering=c.get_component_by_class(u.JTSPlanetSurfaceSteeringComponent);steering.set_editor_property('body_radius',260);steering.set_editor_property('body_ground_clearance',15)
  if name!='Tuantuan':
   phase=c.get_component_by_class(u.JTSBossPhaseComponent)
   phase.set_editor_property('flipped_mesh_offset',u.Vector())
   enum=u.JTSBossAction
   fast=u.load_class(None,'/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_FastMiner.BP_Mars_FastMiner_C')
   phases=[stage(1,0,0,{enum.SLAM:attack(1.2,.5,1.2,25,1500,600),enum.SWEEP:attack(1.3,.8,1.5,20,1800,400)},fast,2),stage(.66,170,650,{enum.CHARGE:attack(1.3,1.8,1.3,26,500),enum.SWEEP:attack(1,.5,1.3,20,800)}),stage(.33,0,0,{enum.SLAM:attack(1.5,.4,2,15,1000,350)})]
   phases[0].set_editor_property('assembly_point_class',u.load_class(None,'/Game/Space/Blueprints/Planets/Mars/Chapter/BP_FabricatorAssembly.BP_FabricatorAssembly_C'))
   phases[1].set_editor_property('trail_hazard_class',u.load_class(None,'/Game/Space/Blueprints/Planets/Mars/Chapter/BP_FabricatorSlag.BP_FabricatorSlag_C'))
   phases[2].set_editor_property('core_copies',True);phases[2].set_editor_property('core_class',u.load_class(None,'/Game/Space/Blueprints/Planets/Mars/Chapter/BP_FabricatorCore.BP_FabricatorCore_C'));phase.set_editor_property('phases',phases)
  u.BlueprintEditorLibrary.compile_blueprint(bp)
  save(bp)
  u.EditorAssetLibrary.set_metadata_tag(m,'MarsBossRevision','2');save(m)
  results[name]={'bounds':str(m.get_bounds()),'clips':len(actions),'hit_zones':len(zones)}
 return results
