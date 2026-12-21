"""Author the B3 pool, room fixtures, and BM exchange on L_SpaceWorld."""

import unreal as u


DEST = '/Game/Space/Planets/MarsSystem/Mars/B3'
ICEGILL = 'Mars_Icegill'
ASSETS = u.EditorAssetLibrary
EDITOR = u.get_editor_subsystem(u.UnrealEditorSubsystem)
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
V = u.Vector
R = u.Rotator
MATH = u.MathLibrary


def asset(name):
    result = ASSETS.load_asset(f'{DEST}/{name}')
    assert result, name
    return result


def blueprint(name, parent=None, duplicate=None):
    path=f'{DEST}/{name}'
    if ASSETS.does_asset_exist(path):
        return ASSETS.load_asset(path)
    if duplicate:
        return ASSETS.duplicate_asset(duplicate,path)
    factory=u.BlueprintFactory()
    factory.set_editor_property('parent_class',parent)
    return u.AssetToolsHelpers.get_asset_tools().create_asset(name,DEST,u.Blueprint,factory)


def by_label():
    return {actor.get_actor_label(): actor for actor in ACTORS.get_all_level_actors()}


assert not EDITOR.get_game_world()
if EDITOR.get_editor_world().get_name() != 'L_SpaceWorld':
    assert LEVEL.load_level('/Game/Space/Maps/L_SpaceWorld')
old = by_label()
pool = old['MC_MVP_B3_IcePoolGrid']
planet = old['Mars_PlanetAnchor']
frame = pool.get_actor_transform()
if not pool.get_editor_property('voronoi'):
    frame.rotation = MATH.compose_rotators(R(yaw=180), pool.get_actor_rotation()).quaternion()
frame.scale3d = V(1,1,1)


def location(position, basis=frame):
    return MATH.transform_location(basis, V(*position))


def rotation(yaw, basis=frame, pitch=0):
    return MATH.compose_rotators(R(pitch=pitch,yaw=yaw),
                                 MATH.transform_rotation(basis, R()))


def put(actor, position, yaw=0, basis=frame, pitch=0):
    actor.set_actor_location_and_rotation(location(position,basis), rotation(yaw,basis,pitch), False, False)
    return actor


def spawn(kind, label, position, yaw=0, basis=frame, pitch=0):
    actor = ACTORS.spawn_actor_from_class(kind, location(position,basis), rotation(yaw,basis,pitch))
    assert actor, label
    actor.set_actor_label(label)
    root = actor.get_editor_property('root_component')
    if root and root.get_editor_property('mobility') == u.ComponentMobility.STATIC:
        root.set_editor_property('mobility',u.ComponentMobility.MOVABLE)
    actor.attach_to_actor(planet, "", u.AttachmentRule.KEEP_WORLD, u.AttachmentRule.KEEP_WORLD,
                          u.AttachmentRule.KEEP_WORLD, False)
    return actor


def dimensions(component, x, y, z):
    component.set_world_scale3d(V(x/100,y/100,z/100))


cube = ASSETS.load_asset('/Engine/BasicShapes/Cube')
plane = ASSETS.load_asset('/Engine/BasicShapes/Plane')
steel = asset('B3_Steel')
graphite = asset('B3_Graphite')
concrete = asset('B3_Concrete')
yellow = asset('B3_Hazard')
water = asset('M_B3_Water')
lens = asset('M_B3_Lens')
floor_actors = []
mesh_editor = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
for mesh_name in ('SM_B3_HeatingValveBody','SM_B3_TerminalConsole','SM_B3_CryoCondenser'):
    mesh = asset(mesh_name)
    if mesh_editor.get_simple_collision_count(mesh) == 0:
        mesh_editor.add_simple_collisions(mesh,u.ScriptingCollisionShapeType.BOX)
        assert ASSETS.save_loaded_asset(mesh)


def block(name, lo, hi, material=concrete, floor=False, collision=True, basis=frame):
    actor = spawn(u.StaticMeshActor, 'MC_B3MVP_'+name, tuple((a+b)*.5 for a,b in zip(lo,hi)), basis=basis)
    comp = actor.static_mesh_component
    comp.set_static_mesh(cube)
    comp.set_material(0,material)
    dimensions(comp, *(b-a for a,b in zip(lo,hi)))
    comp.set_collision_profile_name('BlockAll' if collision else 'NoCollision')
    if floor:
        floor_actors.append(actor)
    return actor


def place_mesh(name, suffix, position, yaw=0):
    actor = spawn(u.StaticMeshActor, 'MC_B3MVP_'+name, position, yaw)
    actor.static_mesh_component.set_static_mesh(asset('SM_B3_'+suffix))
    actor.static_mesh_component.set_collision_profile_name('NoCollision')
    return actor


def water_surface(name, center, size):
    actor = spawn(u.StaticMeshActor, 'MC_B3MVP_'+name, (*center,0.))
    mesh = actor.static_mesh_component
    mesh.set_static_mesh(plane)
    dimensions(mesh,*size,100)
    mesh.set_material(0,water)
    mesh.set_collision_profile_name('NoCollision')
    mesh.set_editor_property('cast_shadow',False)


def light(name, position, color, intensity, radius, basis=frame):
    actor = spawn(u.PointLight, 'MC_B3MVP_'+name, position,basis=basis)
    comp = actor.point_light_component
    comp.set_editor_property('mobility',u.ComponentMobility.MOVABLE)
    comp.set_light_color(u.LinearColor(*color,1))
    comp.set_intensity(intensity)
    comp.set_attenuation_radius(radius)
    comp.set_cast_shadows(False)
    return actor


terminal = old['MC_B3_ControlTerminal']
zone = old['MC_B3_Zone']
legacy_school = old.get('MC_B3_Icegills')
school_tags = list(legacy_school.get_editor_property('tags')) if legacy_school else []
if 'Mars' not in {str(tag) for tag in school_tags}:
    school_tags.append('Mars')
old_floors = {actor.get_actor_label() for actor in zone.get_editor_property('floor_actors')
              if u.SystemLibrary.is_valid(actor)}
for label, actor in old.items():
    if label.startswith(('MC_B3MVP_', 'MC_S22_B3_Pier_', 'MC_R_B3_Machine_', 'MC_R_B3_Pipe_',
                         'MC_MVP_B3_Ladder_', 'MC_MVP_B3_Feeder_', 'MC_Joint_B3_Pool',
                         'MC_BL_B3_Column_','MC_B3_PoolInspectionLight_', 'MC_B3_IceEggs_',
                         'MC_R2_B3_Flicker_')) or label in {
        'MC_S22_B3_PoolBottom', 'MC_S22_B3_WestDeck', 'MC_S22_B3_EastDeck', 'MC_S22_B3_EntryPlatform',
        'MC_MVP_B3_Bridge', 'MC_B3_BrittleIce', 'MC_R_B3_Desk', 'MC_R_B3_Storage', 'MC_Resource_B3',
        'MC_B3_Icegills', 'MC_MVP_B3_PatrolFish', 'MC_V2_B3_CommunicatorRecovery',
        'MC_B3_TerminalSlot', 'MC_B3_SlotRail_-1', 'MC_B3_SlotRail_1',
    }:
        ACTORS.destroy_actor(actor)

pool.set_actor_rotation(rotation(0),False)
pool.set_editor_properties(dict(voronoi=True, cols=9, rows=9, pool_depth=340., pier_cells=[], outlet_cells=[],
    escape_wells=[u.Vector2D(-1100,2050), u.Vector2D(1100,2050)],
    safe_platforms=[V(-1100,2260,90),V(1100,2260,90),V(0,2700,70),V(-250,0,90),V(250,0,90)],
    voronoi_materials=[asset('M_B3_'+name) for name in (
        'IceIntact','IceLightCrack','IceDeepCrack','IceWhiteSeam','IceWetSeam')],
    shatter_sound=asset('S_B3_Return'), JuvenileBeaconSound=asset('S_B3_IceGillBeacon'),
    JuvenileRippleMesh=ASSETS.load_asset('/Engine/BasicShapes/Plane'),
    JuvenileRippleMaterial=ASSETS.load_asset('/Game/Space/Planets/MarsSystem/Mars/RefAssets/M_Mars_B3_Ripples')))

outer_bed = old['MC_S22_B3_OuterFloor']
put(outer_bed,(0,0,-385))
block('PoolBasin',(-1810,-1810,-380),(1810,2190,-340),steel,True)
block('PoolNorthWall',(-1880,-1880,-340),(1880,-1800,238),concrete)
block('NorthBulkhead',(-2699,-3460,-70),(2699,-3370,1001),concrete)
block('NorthWalkway',(-2700,-3370,-68),(2700,-2800,0),steel,True)
for side in (-1,1):
    x1,x2 = sorted((side*1800,side*1880))
    block(f'PoolSideWall_{side}',(x1,-1800,-340),(x2,1800,238))
    block(f'SideGallery_{side}',(min(side*1880,side*2700),-2800,-68),
          (max(side*1880,side*2700),3000,0),steel,True)
block('NorthGallery',(-1880,-2810,-68),(1880,-1880,0),steel,True)
block('EntryBackfill',(-2700,2990,-68),(2700,3600,0),steel,True)

for index,(x1,x2) in enumerate([(-1800,-1220),(-980,980),(1220,1800)]):
    block(f'EntryDeckSolid{index}',(x1,1800,45),(x2,2600,90),steel,True)
    block(f'SouthPoolWall{index}',(x1,1800,-340),(x2,1855,45))
for index,x in enumerate((-1100,1100)):
    block(f'WellTunnelRoof{index}',(x-120,1800,45),(x+120,1930,90),steel,True)
    block(f'WellRearDeck{index}',(x-120,2170,45),(x+120,2600,90),steel,True)
    block(f'WellRearWall{index}',(x-120,2170,-340),(x+120,2210,45))
    frame_mesh = place_mesh(f'WellFrame{index}','LadderWellFrame',(x,2050,93),180)
    frame_mesh.static_mesh_component.set_editor_property('cast_shadow',False)
    frame_mesh.set_actor_scale3d(V(1.005,1.005,1.))
    water_surface(f'WellWater{index}',(x,1985),(240,370))
    light(f'WellLight{index}',(x,2030,-55),(.17,.72,1.),310,415)
    guide = asset('M_B3_WellGuide')
    for edge in (-1,1):
        mouth_x = x + edge*115
        block(f'WellMouthGuideSide{index}_{edge}',(mouth_x-2,1799,-272),(mouth_x+2,1803,-36),guide,collision=False)
    for z in (-272,-36):
        block(f'WellMouthGuideRail{index}_{z}',(x-115,1799,z-2),(x+115,1803,z+2),guide,collision=False)
    for edge in (-1,1):
        for height,offset in ((-161.,118.),(96.,124.)):
            y = 2050 + edge*offset
            block(f'WellGuideY{index}_{edge}_{height}',(x-120,y-2,height),(x+120,y+2,height+2),guide,collision=False)
            wall_x = x + edge*offset
            block(f'WellGuideX{index}_{edge}_{height}',(wall_x-2,1932,height),(wall_x+2,2168,height+2),
                  guide,collision=False)
    for dx in (-130,130):
        block(f'WellTunnelSide{index}_{dx}',(x+dx-10,1855,-340),(x+dx+10,2170,44),steel)

# The dry deck meets the original airlock height across a continuous transition.
ramp = spawn(u.StaticMeshActor,'MC_B3MVP_EntryRamp',(0,2800,25.5))
ramp_rotation = MATH.make_rot_from_xy(V(1,0,0),V(0,400,-90))
ramp.set_actor_rotation(MATH.compose_rotators(ramp_rotation,rotation(0)),False)
ramp.static_mesh_component.set_static_mesh(cube)
dimensions(ramp.static_mesh_component,3600,412,40)
ramp.static_mesh_component.set_material(0,steel)
floor_actors.append(ramp)
for side in (-1,1):
    block(f'EntrySideFill{side}',(min(side*1800,side*2700),1800,-60),
          (max(side*1800,side*2700),3000,0),steel,True)

water_surface('PoolWater',(0,0),(3600,3600))
shell = place_mesh('CenterIsland','CentralIslandShell',(0,0,0))
# Independently authored collision preserves the tower entrances and the clear 0.9 m ring.
island_collision = block('IslandCollision',(-360,-360,-340),(360,360,90),floor=True).static_mesh_component
island_collision.set_visibility(False)
island_collision.set_editor_property('cast_shadow',False)
for side in (-1,1):
    for offset in (-178,178):
        block(f'GlassPanelX_{side}_{offset}',(side*265-6,offset-75,90),(side*265+6,offset+75,400),
              steel).static_mesh_component.set_visibility(False)
        block(f'GlassPanelY_{side}_{offset}',(offset-75,side*265-6,90),(offset+75,side*265+6,400),
              steel).static_mesh_component.set_visibility(False)

put(terminal,(0,-100,90),180)
terminal_mesh = terminal.get_editor_property('mesh')
terminal_mesh.set_static_mesh(asset('SM_B3_TerminalConsole'))
terminal_mesh.set_relative_location(V(),False,False)
terminal_mesh.set_relative_scale3d(V(1,1,1))
for name in ('screen_mesh','left_screen','right_screen'):
    screen = terminal.get_editor_property(name)
    screen.set_visibility(False)
    screen.set_collision_profile_name('NoCollision')
for name in ('screen_content','left_screen_content','right_screen_content'):
    terminal.get_editor_property(name).set_visibility(False)
conditions = terminal.get_editor_property('conditions')
requirements = [r for r in conditions.get_editor_property('requirements')
                if str(r.get_editor_property('id')) not in ('Mars_B3_Heating_Complete','Mars_B3_Bridge_Down')]
requirements.append(u.JTSFacilityRequirement(source=u.JTSFacilityFact.FLAG,id='Mars_B3_Heating_Complete'))
conditions.set_editor_property('requirements',requirements)
conditions.set_editor_property('mode',u.JTSConditionMode.ALL)
terminal.set_editor_properties(dict(pending_prerequisite_flag='Mars_B3_Heating_Complete',
    pending_prerequisite_prompt=u.Text('需先激活全部 4 座中央供暖阀')))
if 'MC_B3_TerminalTaskLight' in old:
    put(old['MC_B3_TerminalTaskLight'],(0,-60,357))

bridge = spawn(u.JTSB3Bridge,'MC_B3MVP_Bridge',(0,360,90))
bridge.set_editor_properties(dict(automatic=True,span=1440.,segment_mesh=asset('SM_B3_BridgeDeckSegment'),
                                  island_indicator=shell))
bridge.get_editor_property('folded_deck').set_static_mesh(asset('SM_B3_BridgeRailFrame'))
bridge.get_editor_property('folded_deck').set_relative_location(V(0,-130,-13),False,False)
bridge.get_editor_property('folded_deck').set_relative_scale3d(V(1,1,1))
valves = []
for index,(tag,pos,yaw) in enumerate([
    ('North',(0,-1800,100),0), ('West',(-1800,0,100),-90),
    ('East',(1800,0,100),90), ('South',(0,1860,100),0),
]):
    valve = spawn(u.JTSB3HeatingValve,'MC_B3MVP_Valve_'+tag,pos,yaw)
    valve.set_editor_properties(dict(bridge=bridge,valve_index=index,ratchet_sound=asset('S_B3_Ratchet'),
        return_sound=asset('S_B3_Return'),deployed_body_offset=V(273,0,0) if tag=='South' else V()))
    valve_mesh = valve.get_editor_property('mesh')
    valve_mesh.set_static_mesh(asset('SM_B3_HeatingValveBody'))
    if tag == 'South':
        valve_mesh.set_relative_location(V(0,0,77),False,False)
        manifold = block('SouthValveManifold',(-70,1804,90),(70,1827,235),steel,collision=False)
        manifold.attach_to_component(valve_mesh,'',u.AttachmentRule.KEEP_WORLD,u.AttachmentRule.KEEP_WORLD,
                                     u.AttachmentRule.KEEP_WORLD,False)
    if tag == 'North': offset = (0,202,151)
    elif tag == 'East': offset = (-202,0,148)
    elif tag == 'West': offset = (202,0,148)
    else: offset = (0,158,182)
    task_light = light('ValveFace_'+tag,tuple(p+d for p,d in zip(pos,offset)),(.82,.91,1.),155,475)
    task_light.attach_to_component(valve_mesh,'',u.AttachmentRule.KEEP_WORLD,u.AttachmentRule.KEEP_WORLD,
                                   u.AttachmentRule.KEEP_WORLD,False)
    valve.get_editor_property('wheel').set_static_mesh(asset('SM_B3_RatchetHandwheel'))
    valves.append(valve)
bridge.set_editor_property('heating_valves',valves)

condenser_bp = blueprint('BP_B3_CondenserUnit',u.JTSB3Condenser)
condenser_defaults = u.get_default_object(condenser_bp.generated_class())
condenser_defaults.get_editor_property('mesh').set_static_mesh(asset('SM_B3_CryoCondenser'))
condenser_defaults.get_editor_property('mesh').set_collision_profile_name('BlockAll')
condenser_defaults.set_editor_properties(dict(vapor_mesh=ASSETS.load_asset('/Engine/BasicShapes/Sphere'),
    vapor_material=asset('M_B3_CryoMist')))
u.BlueprintEditorLibrary.compile_blueprint(condenser_bp)
assert ASSETS.save_loaded_asset(condenser_bp)
for index in (0,1,2,3,5,6,7,8):
    p = ((index%3-1)*1200,(index//3-1)*1200)
    condenser = spawn(condenser_bp.generated_class(),f'MC_B3MVP_C{index+1}',(*p,0))
    condenser.set_editor_properties(dict(pool=pool,zone=index,bridge_clearance=bridge if index==7 else None))
    condenser_mesh = condenser.get_editor_property('mesh')
    condenser_mesh.set_static_mesh(asset('SM_B3_CryoCondenser'))
    condenser_mesh.set_collision_profile_name('BlockAll')
    light(f'WaterLighting{index}',(*p,-235),(.14,.62,1.),630,980)
    light(f'CondenserSideFill{index}',(p[0]+170,p[1]-240,-151),(.37,.64,.87),410,465)
    light(f'CondenserFaceFill{index}',(p[0]+110,p[1]+165,206),(.65,.79,.97),330,445)
for x,y in [(-1280,-1250), (1230,-1160), (-1250,1230), (1260,1210)]:
    light(f'WorkingLight{x}_{y}',(x,y,635),(.74,.90,1.),2550,1575)
light('IslandLight',(0,130,540),(.60,.86,1.),2200,1200)
for x in (-1570,1570):
    for y in (-2320,40,2360):
        light(f'CeilingFill{x}_{y}',(x,y,814),(.51,.65,.82),1450,1590)
for x,y in ((-1450,-2620),(1450,-2620),(-2200,-510),(2200,-510),(-2200,1640),(2200,1640)):
    light(f'HighWallFill{x}_{y}',(x,y,560),(.52,.67,.87),1950,2050)
for x,y in [(-500,-200),(500,200),(-1200,1770),(1200,1770)]:
    light(f'BasinFill{x}_{y}',(x,y,-153),(.18,.46,.78),390,790)


def ladder(name, pos, yaw, landing):
    visual = place_mesh(f'LadderMesh_{name}','IndustrialLadder',pos,yaw)
    station = spawn(u.JTSPoolLadder,f'MC_B3MVP_Ladder_{name}',pos,yaw)
    station.set_editor_properties(dict(pool=pool,fixed_landing=V(*landing),use_fixed_landing=True))
    station.get_editor_property('reach').set_box_extent(V(65,85,110))
    return visual


ladder('West',(-367,0,0),90,(0,-70,90))
ladder('East',(367,0,0),-90,(0,-70,90))
ladder('North',(0,-367,0),180,(0,-70,90))
ladder('South',(-233,372,0),0,(0,-74,90))
ladder('EntryWest',(-1100,2140,0),180,(0,-124,90))
ladder('EntryEast',(1100,2140,0),180,(0,-124,90))


def fish_blueprint(age):
    juvenile = age == 'Juvenile'
    bp = blueprint('BP_B3_IceGill_'+age, duplicate='/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_IcegillPatrol')
    assert bp
    defaults = u.get_default_object(bp.generated_class())
    defaults.set_editor_properties(dict(specimen_id=ICEGILL, life_stage=(
        u.JTSCreatureLifeStage.JUVENILE if juvenile else u.JTSCreatureLifeStage.ADULT),
        defends_nest=False))
    tactics = defaults.get_editor_property('creature_tactics')
    tactics.set_editor_properties(dict(tactic=u.JTSCreatureTactic.ICE_PATROL, aquatic_patrol=True, passive=False,
        body_mesh=asset('SM_B3_IceGill_'+age),body_material=None,body_size=V(1,1,1),body_offset=V(),
        detect_radius=1800. if juvenile else 1000.,attack_speed=280. if juvenile else 460.,
        damage=3.5 if juvenile else 32.,
        underwater_impact_shake=u.load_class(None,'/Script/space.JTSGroundTremorShake') if not juvenile else None))
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    ASSETS.save_loaded_asset(bp)
    return bp.generated_class()


fish = {age:fish_blueprint(age) for age in ('Adult','Juvenile')}
groups = [
    ('Adult',(-1260,-1380,-211),[(-1260,-1380,-211),(1260,1380,-211),
        (1260,-1380,-211),(-1260,1380,-211),(-400,-1450,-211),(400,-1450,-211),
        (-400,1450,-211),(400,1450,-211),(-1450,-400,-211),(-1450,400,-211),
        (1450,-400,-211),(1450,400,-211)]),
    ('Juvenile',(-1270,1030,-119),[(-1270,1030,-119),(-1205,1100,-149),(-1380,940,-101),(-1120,970,-155)]),
    ('Juvenile',(1375,-1110,-142),[(1375,-1110,-142),(1310,-1020,-108),(1490,-1170,-118)]),
    ('Juvenile',(870,1520,-120),[(870,1520,-120),(950,1590,-98),(785,1470,-128)]),
]
for index,(age,center,positions) in enumerate(groups):
    anchor_list = [spawn(u.TargetPoint,f'MC_B3MVP_{age}Spawn{index}_{n}',p,45*n)
                   for n,p in enumerate(positions)]
    settlement = spawn(u.JTSPlanetEnemySettlement,f'MC_B3MVP_{age}Settlement{index}',center)
    settlement.set_editor_properties(dict(enemy_class=fish[age], enemy_count=len(positions),
        spawn_anchors=anchor_list,use_authored_anchor_pose=True,maintain_population=True,individual_respawn_delay=90.,
        tags=school_tags))

catalog = ASSETS.load_asset('/Game/Space/Ships/Analysis/DA_AnalysisCatalog')
entries = list(catalog.get_editor_property('entries'))
matching = next((e for e in entries if str(e.get_editor_property('specimen_id')).lower() == ICEGILL.lower()),None)
if not matching:
    matching = u.JTSAnalysisEntry(item_id=u.JTSItemId.MOON_ANT_CORPSE,specimen_id=ICEGILL)
    entries.append(matching)
matching.set_editor_properties(dict(name=u.Text('冰鳃'), description=u.Text('幼体成群追踪振动；成年体循幼体信标逼近，亮鳃预警后重咬。'),
    has_creature_life_stages=True, sample_mesh=asset('SM_B3_IceGill_Adult')))
catalog.set_editor_property('entries',entries)
ASSETS.save_loaded_asset(catalog)

island = old['MC_V3_BM_ControlIsland']
exchange_screen = island.get_editor_property('standby_screen')
exchange_screen.set_visibility(True)
exchange_screen.set_hidden_in_game(False)
exchange_screen.set_relative_location(V(170,-201,170),False,False)
exchange_screen.set_relative_rotation(R(yaw=-90),False,False)
console_frame = island.get_actor_transform()
console_frame.scale3d = V(1,1,1)
block('ExchangeBezel',(89,-199,125),(251,-187,215),graphite,collision=False,basis=console_frame)
block('ExchangeConsoleStand',(99,-191,20),(241,-154,125),steel,basis=console_frame)
light('ExchangeWorkLight',(165,-287,242),(.79,.87,1.),110,305,basis=console_frame)
block('ExchangeButtonTray',(93,-239,97),(247,-186,112.5),graphite,collision=False,basis=console_frame)
for mesh in island.get_components_by_class(u.StaticMeshComponent):
    if mesh.get_name() in ('WingSupportL','WingSupportR'):
        sign = -1 if mesh.get_editor_property('relative_location').y < 0 else 1
        mesh.set_relative_location(V(91,sign*93,59.5),False,False)
        mesh.set_relative_rotation(R(),False,False)
        mesh.set_relative_scale3d(V(.60,.23,.79))
exchange_buttons = []
for index,(module,name) in enumerate([(u.JTSB3Module.BIOLOGY,'BIO'),(u.JTSB3Module.TERRAIN,'MAP'),(u.JTSB3Module.CONDENSER,'CRYO')]):
    lateral = 170 + 49 - 49*index
    button = spawn(u.JTSB3ModuleButton,'MC_B3MVP_Exchange_'+name,(lateral,-212,119),-90,console_frame)
    button.set_editor_properties(dict(module=module,vermicake_cost=1,biology_specimen=ICEGILL,biology_planet='Mars'))
    mesh = button.get_editor_property('mesh')
    mesh.set_static_mesh(cube)
    mesh.set_relative_scale3d(V(.52,.40,.13))
    mesh.set_material(0,yellow)
    exchange_buttons.append(button)
island.set_editor_property('b3_exchange_buttons',exchange_buttons)

survivors = by_label()
zone.set_editor_property('floor_actors',[survivors[name] for name in sorted(old_floors)
    if name in survivors and not name.startswith('MC_B3MVP_')] + floor_actors)
zone.get_editor_property('bounds').set_box_extent(V(2745,3645,755))
put(zone,(0,0,390))
ACTORS.clear_actor_selection_set()
assert LEVEL.save_current_level()
u.log('B3 room, reusable geometry, four valve links, ten juveniles and twelve adults, and three BM offers saved')
