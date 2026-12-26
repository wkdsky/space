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
bed=place(u.JTSSoilBed,'NM_Field',(-151,0,5))
bed.bounds.set_box_extent(V(2700,2250,140))
bed.soil_mesh.set_static_mesh(u.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Cube'))
bed.soil_mesh.set_material(0,u.EditorAssetLibrary.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/BM/MI_BM_MVP_Loam'))
bed.soil_mesh.set_editor_properties(dict(relative_location=V(0,0,-11),relative_scale3d=V(54,45,.22)))
# A single steering volume contains both the docks and soil, so a chassis
# sweep can cross their boundary. The stairs share the H deck volume.
def deck_zone(name,center,extent,floors):
    zone=place(u.JTSInteriorZone,'NM_'+name,center)
    zone.bounds.set_box_extent(V(*extent))
    zone.set_editor_properties(dict(planet=planet,zone_id='Mars_Mine_'+name,display_name='复垦区',
        priority=18,use_deck_gravity=True,floor_actors=floors))
    return zone

def no_grip(a):
    tags=list(a.get_editor_property('tags'))
    if 'JTS.NoWallClimb' not in map(str,tags):
        a.set_editor_property('tags',tags+['JTS.NoWallClimb'])

for key in ('Reclaim','DeckGlass','Viewport','Field'):
    no_grip(actors['NM_'+key])
for key in ('FieldAccess','RH_Access','RH_Landing'):
    old=actors.pop('NM_'+key,None)
    if old:assert ed.destroy_actor(old)
deck_zone('Cultivation',(-150,2.75,7.6),(2800,2535,310),[bed,actors['NM_Reclaim']])
floors=[actors['NM_'+k] for k in ['Walk','Reclaim','Drift','DeckGlass']]
hub=deck_zone('HubDeck',(-105,0,4),(1700,1740,690),floors)
hub.set_editor_property('priority',15)
no_grip(hub)
# Translate the complete interior assembly from its current datum. Preserve
# camera offsets, transit destinations, access flags and the surface end.
prefix='MC_Shaft2_'
offset=position((-119,24,5))-actors[prefix+'RefugeBay'].get_actor_location()
for key in ('RefugeBay','BlastDoor','CeilingLight0','CeilingLight1','ShaftLight','RideLiner',
            'RideViewLower','RideViewUpper','ArrivalInside','SupplyCabinet','RefugeZone','TransitInside','Rungs'):
    a=actors[prefix+key if key!='Rungs' else 'MC_NT_Light_Rungs2']
    if offset.length()>.01:
        assert a.set_actor_location(a.get_actor_location()+offset,False,True),key
bay=actors[prefix+'RefugeBay']
actors[prefix+'RefugeZone'].set_editor_property('floor_actors',[bay,actors['NM_Reclaim']])
link=deck_zone('ExitLink',(-119,19.7,7),(163,538,245),[actors['NM_Reclaim'],bay])
no_grip(link)
place(None,'MC_NT_Light_Shaft2',(-119,20.7,8))
turner=u.EditorAssetLibrary.load_blueprint_class('/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_V3BM_DualTurner')
# Retire the old fourth field-only machine, leaving the shared BM fleet intact.
extra=actors.get('NM_Turner3')
if extra and extra.get_editor_property('bed')==bed:
    assert ed.destroy_actor(extra)
for i,x in enumerate((-150,-155,-160)):
    a=place(turner,'NM_Turner%d'%i,(x,25.15,5.78),-90)
    a.set_editor_properties(dict(tags=['PlanetSurfaceContent','SteerableTurner'],bed=bed,terminal=None,
        rideable=True,walk_behind=True,bidirectional=True,handle_offset=V(138,0,49),driver_offset=V(-57,0,78),
        use_headlight=True,allow_worm_jams=False,travel_length=4500,excavated_item=u.JTSItemId.NONE))
active=u.EditorAssetLibrary.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/M_NM_Order')
assert active
# New interaction points share the settlement clock, validation and team snapshot.
bio={
    'BioFeed':('BIO_FEED',0,'生物投料口'),
    'BioSupply':('BIO_MODE',0,'食物和水'),
    'BioCompost':('BIO_MODE',1,'肥料'),
    'BioFood':('BIO_OUTLET',0,'食物出口'),
    'BioWater':('BIO_OUTLET',1,'水出口'),
    'BioFertilizer':('BIO_OUTLET',2,'肥料出口'),
    'Spread':('SPREAD',0,'复垦土壤'),
    'Doser':('DOSER',0,'墙侧供肥机')}
stations=list(owner.get_editor_property('stations'))
for key,p,yaw,w,*shape in json.loads((root/'Saved/Noctis/reclaim.json').read_text()):
    pitch,length=shape or (.60,.93)
    a=place(u.JTSMineStation,'NM_'+key,p,yaw,math.degrees(pitch))
    if key in bio:
        action,slot,title=bio[key]
        a.set_editor_properties(dict(mine=owner,action=getattr(u.JTSMineAction,action),slot=slot,title=title))
        if a not in stations:stations.append(a)
    depth={'Make2':.56,'Spread':.02}.get(key,.023)
    a.set_actor_scale3d(V(length,w,depth))
    if key in ('BioFood','BioWater','BioFertilizer'):
        supply=key[3:]
        model=asset('Fertilizer') if supply=='Fertilizer' else u.EditorAssetLibrary.load_asset(
            '/Game/Space/Data/Items/DA_Item_'+supply).get_editor_property('world_pickup_mesh')
        assert model
        a.set_editor_property('active_geometry',model)
    if key in ('Make0','Make2'):
        tags=list(a.get_editor_property('tags'))
        if 'IntegratedTouchPanel' not in map(str,tags):
            a.set_editor_property('tags',tags+['IntegratedTouchPanel'])
    sm=a.get_editor_property('mesh')
    sm.set_editor_property('override_materials',[])
    # Recreate the thin query body after moving a previously placed pad,
    # even if its mesh and scale are unchanged.
    sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    sm.set_static_mesh(asset('Touch'))
    sm.set_collision_enabled(u.CollisionEnabled.QUERY_ONLY)
    sm.set_collision_response_to_all_channels(u.CollisionResponseType.ECR_IGNORE)
    sm.set_collision_response_to_channel(u.CollisionChannel.ECC_VISIBILITY,
        u.CollisionResponseType.ECR_OVERLAP if key=='Spread' else u.CollisionResponseType.ECR_BLOCK)
    sm.set_visibility(key not in ('Make2','Spread','BioFeed','BioFood','BioWater','BioFertilizer'))
    sm.set_editor_property('cast_shadow',False)
    material=active if key.startswith('Assign') or key in ('BioSupply','BioCompost','Doser') else None
    if key=='Make1':
        material=actors['NM_Signal'].static_mesh_component.get_material(0)
        sm.set_visibility(False)
        sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    a.set_editor_property('active_material',material)
    if key in ('Plow','Crop','Select'):
        a.set_editor_property('title',dict(Plow='翻土车升级',Crop='蠕窝换零件',Select='选择机体或全队')[key])
    if key in ('Make0','Make2'):
        a.set_editor_property('title','战略指挥' if key=='Make0' else '机器人工厂 · 俯视放置')
owner.set_editor_property('stations',stations)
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
    (-113.01,-13.47,.4),(-113.01,-15.62,.4),(-107.88,-15.62,.4),(-107.49,-13.95,.4),
    (-107,-12,.4),(-106.48,-9.89,.4),
    (-102,-9.89,.4),(-102,-7.9,.4),(-103,-7.9,.4),(-108.1,-7.9,2.05),
    (-109.55,-7.9,2.05),(-109.55,-13.1,2.05),(-111,-13.1,2.05),(-117.5,-13.1,5.4),
    (-119,-13.1,5.4),(-119,-4,5.4),(-122,-4,5.4),(-127,0,5.4)]])
owner.set_editor_properties(dict(stairs=stairs,fall_return=position((-100,0,1.12)),
    berths=[position((-111.45-i*1.84,s*3.12,.035)) for i in range(6) for s in (-1,1)]))
for name,x,y in [('IL_Node_H',-96.4,10.52),('IL_Farm',-121.65,-7.85),('IL_Hub',-96.4,-10.52)]:
    for suffix,z in [('',-.01),('_Light',2.12)]:
        if name+suffix in actors:place(None,name+suffix,(x,y,z))
for name,p,power,r,temp in [
    ('Light9',(-127.8,0,8.29),1700,940,4950),('Light11',(-98,0,9),4800,1840,4150),
    ('RH_Field',(-155,24.95,8.51),3100,1100,4450),('RH_Door',(-116,0,9.82),2800,1230,5450),
    ('RH_Bridge',(-109.1,0,9.76),2100,850,5900),('RH_Gate',(-108.8,0,3.64),610,580,7700),
    ('RH_Bay',(-116,0,3.94),740,820,7700),('RH_Entry',(-123,-9,3.82),680,860,4250),
    ('RH_Escape',(-126,3,3.87),750,1070,4800),
    ('RH_Rim',(-99,-3,6),3200,1350,5700),
    ('RH_Feeder',(-129,19,8.6),2100,760,5000),
    ('RH_Link',(-119,16.75,8.04),1100,660,4900),
    ('RH_Holo',(-115,0,6.54),160,370,10500)] + [
    ('RH_Loam%d_%d'%(i,j),(x,y,9.68),4750,1430,4900)
    for i,x in enumerate((-130,-143,-156,-170)) for j,y in enumerate((-15,0,15))] + [
    ('RH_Parking%d_%d'%(i,s), (x,2.82*s,3.36),1670,508,6700)
    for i,x in enumerate((-113.3,-118.8)) for s in (-1,1)] + [
    ('RH_Rock%d'%s,(-112,15.42*s,10),1980,1920,3950) for s in (-1,1)] + [
    ('RH_Return%d'%s,(-114.8,19.2*s,8.28),2550,960,4450) for s in (-1,1)] + [
    ('RH_Flank%d'%s,(-104,12*s,9),3300,1570,4600) for s in (-1,1)] + [
    ('RH_Aisle%d'%s,(-115,7*s,9.86),2050,820,5500) for s in (-1,1)]:
    a=place(u.PointLight,'NM_'+name,p)
    a.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=power,
        attenuation_radius=r,use_temperature=True,temperature=temp,source_radius=21,cast_shadows=False,
        max_draw_distance=7200,max_distance_fade_range=1500,use_inverse_squared_falloff=True))

import runpy
runpy.run_path(str(root/'Tools/Editor/author_reclaim_facilities.py'))
if 'NM_D1_ReclaimArrow' not in actors:
    runpy.run_path(str(root/'Tools/Editor/author_mine_waymark.py'))
