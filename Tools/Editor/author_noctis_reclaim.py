"""Apply only the hub in an already assembled SpaceWorld."""
from pathlib import Path
import json,math
import unreal as u

root=Path(__file__).resolve().parents[2]
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
eu=u.get_editor_subsystem(u.UnrealEditorSubsystem)
assert eu.get_editor_world().get_name()=='L_SpaceWorld' and not eu.get_game_world()
actors={a.get_actor_label():a for a in ed.get_all_level_actors()}
owner=actors['NM_Settlement']
planet=actors['Mars_PlanetAnchor']
mine=owner.get_actor_transform()
M=u.MathLibrary
V=u.Vector
keep=u.AttachmentRule.KEEP_WORLD

def position(p):return M.transform_location(mine,V(*(100*v for v in p)))
def rotation(yaw,pitch=0):return M.compose_rotators(u.Rotator(yaw=yaw,pitch=pitch),mine.rotation.rotator())
def asset(key):
    a=u.EditorAssetLibrary.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/SM_NM_'+key)
    assert a,key
    return a
def place(cls,name,p,yaw=0,pitch=0):
    a=actors.get(name)
    if not a:
        a=ed.spawn_actor_from_class(cls,position(p),rotation(yaw,pitch))
        a.set_actor_label(name)
        a.set_folder_path('Mars/NoctisMine/Reclaim')
        a.set_editor_property('tags',['PlanetSurfaceContent'])
        a.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        a.attach_to_actor(planet,'',keep,keep,keep,False)
        a.set_owner(planet)
        actors[name]=a
    a.set_actor_location_and_rotation(position(p),rotation(yaw,pitch),False,True)
    return a

for key in ['Reclaim','Detail','Signal','DeckGlass','Viewport']:
    a=place(u.StaticMeshActor,'NM_'+key,(0,0,0))
    sm=a.static_mesh_component
    sm.set_static_mesh(asset(key))
    sm.set_collision_profile_name('NoCollision' if key in ('Detail','Signal') else 'BlockAllDynamic')
    sm.set_editor_property('cast_shadow',key in ('Detail','Reclaim'))
# One independently bounded bed. Share the steerable vehicle class without
# enrolling these machines in the BM terminal or spawning BM resource drops.
bed=place(u.JTSSoilBed,'NM_Field',(-133,0,5.05))
bed.bounds.set_box_extent(V(1060,720,140))
bed.soil_mesh.set_static_mesh(u.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Cube'))
bed.soil_mesh.set_material(0,u.EditorAssetLibrary.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/BM/MI_BM_MVP_Loam'))
bed.soil_mesh.set_editor_properties(dict(relative_location=V(0,0,-11),relative_scale3d=V(21.2,14.4,.22)))
field=place(u.JTSInteriorZone,'NM_Cultivation',(-133,0,7))
field.bounds.set_box_extent(V(1180,901,211))
field.set_editor_properties(dict(planet=planet,zone_id='Mars_Mine_Cultivation',display_name='复垦区',
    priority=8,use_deck_gravity=True,floor_actors=[bed,actors['NM_Reclaim']]))
turner=u.EditorAssetLibrary.load_blueprint_class('/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_V3BM_DualTurner')
for i in range(4):
    a=place(turner,'NM_Turner%d'%i,(-138.3+(i//2)*10.6,(i%2*2-1)*4.15,5.83),180*(i//2))
    a.set_editor_properties(dict(tags=['PlanetSurfaceContent','SteerableTurner'],bed=bed,terminal=None,
        rideable=True,walk_behind=True,bidirectional=True,handle_offset=V(138,0,49),driver_offset=V(-57,0,78),
        use_headlight=True,allow_worm_jams=False,travel_length=1700,excavated_item=u.JTSItemId.NONE))
active=u.EditorAssetLibrary.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/M_NM_Order')
assert active
# Reuse the authoritative station actors, retaining the original actions, slots and owner.
for key,p,yaw,w in json.loads((root/'Saved/Noctis/reclaim.json').read_text()):
    a=place(u.JTSMineStation,'NM_'+key,p,yaw,math.degrees(.60))
    a.set_actor_scale3d(V(.93,w,.023))
    sm=a.get_editor_property('mesh')
    sm.set_editor_property('override_materials',[])
    sm.set_static_mesh(asset('Touch'))
    sm.set_editor_property('cast_shadow',False)
    a.set_editor_property('active_material',active if key.startswith('Assign') else None)
    if key in ('Plow','Crop','Select'):
        a.set_editor_property('title',dict(Plow='翻土车升级',Crop='生物加工 · 收获',Select='选择机体或全队')[key])
# Only the front aperture needs a barrier. Robots follow the server path without pawn collision.
barrier=place(u.StaticMeshActor,'NM_HangarBarrier',(-109.71,0,1.77))
barrier.set_actor_scale3d(V(.26,5.76,3.62))
sm=barrier.static_mesh_component
sm.set_static_mesh(u.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Cube'))
sm.set_collision_profile_name('BlockAllDynamic')
sm.set_collision_response_to_all_channels(u.CollisionResponseType.ECR_IGNORE)
sm.set_collision_response_to_channel(u.CollisionChannel.ECC_PAWN,u.CollisionResponseType.ECR_BLOCK)
sm.set_visibility(False)
sm.set_hidden_in_game(True)
sm.set_editor_property('cast_shadow',False)
# The floor projection code queries the actor list for each gravity volume.
for zone in owner.get_editor_property('platforms'):
    floors=list(zone.get_editor_property('floor_actors'))
    zone.set_editor_property('floor_actors',list(dict.fromkeys(floors+[actors['NM_Reclaim'],actors['NM_DeckGlass']])))
stairs=owner.get_editor_property('stairs')
points=list(stairs.get_editor_property('points'))[:5]
stairs.set_editor_property('points',points+[position(p) for p in [
    (-115,-12.1,.4),(-117,-12.1,.4),(-129.5,-12.1,5.4),(-131,-12.1,5.4),(-131,-8,5.4),(-133,-6.3,5.4)]])
owner.set_editor_properties(dict(stairs=stairs,fall_return=position((-100,0,1.12)),
    berths=[position((-111.45-i*1.84,s*3.12,.035)) for i in range(6) for s in (-1,1)]))
for name,x,y in [('IL_Node_H',-96.4,10.52),('IL_Farm',-121.65,-7.85),('IL_Hub',-96.4,-10.52)]:
    for suffix,z in [('',-.01),('_Light',2.12)]:
        if name+suffix in actors:place(None,name+suffix,(x,y,z))
for name,p,power,r,temp in [
    ('Light9',(-127.8,0,8.29),1700,940,4950),('Light11',(-98,0,9),4800,1840,4150),
    ('RH_Field',(-137.5,0,8.24),2950,1250,4450),('RH_Door',(-116,0,8.32),1500,960,5450),
    ('RH_Bridge',(-109.1,0,8.26),2100,850,5900),('RH_Gate',(-108.8,0,3.64),610,580,7700),
    ('RH_Bay',(-116,0,3.94),740,820,7700),('RH_Entry',(-123,-9,3.82),680,860,4250),
    ('RH_Escape',(-126,3,3.87),750,1070,4800),
    ('RH_Rim',(-99,-3,6),3200,1350,5700)] + [
    ('RH_Parking%d_%d'%(i,s), (x,2.82*s,3.36),1670,508,6700)
    for i,x in enumerate((-113.3,-118.8)) for s in (-1,1)] + [
    ('RH_Rock%d'%s,(-112,15.42*s,10),1980,1920,3950) for s in (-1,1)] + [
    ('RH_Flank%d'%s,(-104,12*s,9),3300,1570,4600) for s in (-1,1)] + [
    ('RH_Aisle%d'%s,(-118,7*s,8.36),1100,800,5500) for s in (-1,1)]:
    a=place(u.PointLight,'NM_'+name,p)
    a.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=power,
        attenuation_radius=r,use_temperature=True,temperature=temp,source_radius=21,cast_shadows=False,
        max_draw_distance=7200,max_distance_fade_range=1500,use_inverse_squared_falloff=True))

import runpy
runpy.run_path(str(root/'Tools/Editor/author_mine_waymark.py'))
