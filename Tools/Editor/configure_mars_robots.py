"""Bind the three robot recipes to the existing encounters without rebuilding the mine."""
import runpy
import math
from pathlib import Path
import unreal as u

mars = '/Game/Space/Planets/MarsSystem/Mars'
bp_dir = mars + '/Blueprints/Chapter'
art = mars + '/Creatures/Robots'
level = '/Game/Space/Maps/L_SpaceWorld'
specs = runpy.run_path(str(Path(__file__).with_name('noctis_guard_roster.py')))['spawns']()
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
tiers = ('Light', 'Medium', 'Heavy')


def get(obj, key):
    return obj.get_editor_property(key)


def asset(path):
    obj = lib.load_asset(path)
    assert obj, path
    return obj


def save(obj):
    if isinstance(obj, u.Blueprint):
        u.BlueprintEditorLibrary.compile_blueprint(obj)
    assert lib.save_loaded_asset(obj, False), obj.get_path_name()


def ensure_asset(folder, name, cls, factory):
    path = folder + '/' + name
    if lib.does_asset_exist(path):
        return asset(path)
    return tools.create_asset(name, folder, cls, factory)


def shutdown(kind, rig, drop):
    # Fold the hips while keeping each shin vertical, so the toes stay on the floor.
    factory = u.AnimSequenceFactory()
    factory.set_editor_properties(dict(target_skeleton=rig.skeleton, preview_skeletal_mesh=rig))
    new_clip = not lib.does_asset_exist(art + '/A_Robot_' + kind + '_Shutdown')
    clip = ensure_asset(art, 'A_Robot_' + kind + '_Shutdown', u.AnimSequence, factory)
    pose = rig.skeleton.get_reference_pose()
    ctl = get(clip, 'controller')
    frames = 15
    ctl.open_bracket('Robot shutdown', False)
    try:
        ctl.set_frame_rate(u.FrameRate(30, 1), False)
        ctl.set_number_of_frames(u.FrameNumber(frames), False)

        def put(bone, keys):
            if new_clip:
                assert ctl.add_bone_curve(bone, False), bone
            ref = pose.get_ref_bone_pose(bone, u.AnimPoseSpaces.LOCAL)
            loc = [ref.translation + u.Vector(0, 0, z) for z, q in keys]
            rot = [q * ref.rotation for z, q in keys]
            assert ctl.set_bone_track_keys(bone, loc, rot, [ref.scale3d]*len(keys), False), bone

        t = [min(1., i/12.)**2 for i in range(frames+1)]
        put('J_Chassis', [(-drop*x, u.Quat(0, 0, 0, 1)) for x in t])
        put('J_HoverCore', [(-2.0*x, u.Rotator(roll=12*x, pitch=-18*x).quaternion()) for x in t])
        for leg in ('FL', 'FR', 'BL', 'BR'):
            hip = 'J_Leg_' + leg + '_Hip'
            knee = 'J_Leg_' + leg + '_Knee'
            def pivot(bone):
                return pose.get_ref_bone_pose(bone, u.AnimPoseSpaces.WORLD).translation
            span = pivot(knee) - pivot(hip)
            h = math.hypot(span.x, span.y)
            # Unreal's FBX rest axes for the rigid limbs match the component axes.
            angles = [math.asin((span.z + drop*x)/span.length()) - math.atan2(span.z, h) for x in t]
            for bone, sign in [(hip, 1), (knee, -1)]:
                put(bone, [(0., u.Quat(span.y/h*math.sin(a/2)*sign, -span.x/h*math.sin(a/2)*sign,
                                       0., math.cos(a/2))) for a in angles])
    finally:
        ctl.close_bracket(False)
    save(clip)
    return clip


factory = u.DataAssetFactory()
factory.set_editor_property('data_asset_class', u.JTSMarsRobotProfile)
profile = ensure_asset(art, 'DA_MarsRobots', u.JTSMarsRobotProfile, factory)
rigs = [asset(art + '/SK_' + name) for name in ('Light_Cyan', 'Medium_Amber', 'Heavy_Crimson')]
for kind, rig in zip(tiers, rigs):
    gait = get(profile, kind.lower())
    gait.set_editor_property('rig', rig)
    profile.set_editor_property(kind.lower(), gait)
    u.log('ROBOT_RIG ' + kind + ' ' + str(get(gait, 'rig_transform')))
noctis = mars + '/Environment/Noctis/'
profile.set_editor_properties(dict(beam=asset('/Engine/BasicShapes/Cube'),
                                   warning=asset(noctis + 'MI_Noctis_LED_Red'),
                                   burning=asset(art + '/M_Robot_Discharge')))
for kind, shot, laser in [('light', 1.8, 0.), ('medium', .44, .8), ('heavy', 1.8, 1.6)]:
    gait = profile.get_editor_property(kind)
    gait.set_editor_properties(dict(shot_damage=shot, laser_dps=laser))
    profile.set_editor_property(kind, gait)
for action, damage in [('poke', 2.5), ('sweep', 5.), ('slam', 11.), ('kick', 6.), ('hammer_swing', 8.)]:
    strike = profile.get_editor_property(action)
    strike.set_editor_property('damage', damage)
    profile.set_editor_property(action, strike)
save(profile)
names = ('轻型机器人', '中型机器人', '重型机器人')
species = ('Mars_GridBUG', 'Mars_RobotMedium', 'Mars_HeavyMiner')
clips = [shutdown(kind, rig, drop) for kind, rig, drop in zip(tiers, rigs, (14., 11., 6.))]
classes = []
for i, kind in enumerate(tiers):
    factory = u.BlueprintFactory()
    factory.set_editor_property('parent_class', u.JTSPlanetSurfaceCreature)
    bp = ensure_asset(bp_dir, 'BP_Mars_Robot' + kind, u.Blueprint, factory)
    cdo = u.get_default_object(bp.generated_class())
    cdo.set_editor_properties(dict(display_name=names[i], specimen_id=species[i],
                                   animations={u.JTSForagerState.DEAD: clips[i]}))
    # Retain the original breach wave's 300 m relevancy across the base and its lower rooms.
    if kind in ('Light', 'Medium'):
        cdo.set_editor_property('net_cull_distance_squared', 30000. ** 2)
    cdo.get_component_by_class(u.JTSCreatureTacticsComponent).set_editor_properties(dict(
        robot_profile=profile, robot_tier=getattr(u.JTSRobotTier, kind.upper())))
    cdo.get_component_by_class(u.JTSHealthComponent).set_editor_property('max_health', (14., 42., 104.)[i])
    mesh = cdo.get_component_by_class(u.SkeletalMeshComponent)
    mesh.set_skeletal_mesh_asset(rigs[i])
    mesh.set_relative_transform(get(get(profile, kind.lower()), 'rig_transform'), False, True)
    save(bp)
    classes.append(bp.generated_class())
    u.log('ROBOT_RECIPE ' + bp.get_name())

# Retain the existing boss phase timings, counts and spawn caps.
boss = asset(bp_dir + '/BP_Mars_Fabricator')
phase = u.get_default_object(boss.generated_class()).get_component_by_class(u.JTSBossPhaseComponent)
phases = list(get(phase, 'phases'))
for ph in phases:
    old = get(ph, 'summon_class')
    if old and old.get_name() == 'BP_Mars_GridBUG_C':
        ph.set_editor_property('summon_class', classes[0])
assert any(get(ph, 'summon_class') == classes[0] for ph in phases)
phase.set_editor_property('phases', phases)
save(boss)
for nest, cls in zip(('IceVein', 'Camp', 'Furnace'), classes):
    bp = asset(bp_dir + '/BP_Nest_' + nest)
    u.get_default_object(bp.generated_class()).set_editor_property('enemy_class', cls)
    save(bp)
catalog = asset('/Game/Space/Ships/Analysis/DA_AnalysisCatalog')
entries = list(get(catalog, 'entries'))
source, = [e for e in entries if str(get(e, 'specimen_id')) == species[0]]
for i, ident in enumerate(species):
    sample = next((e for e in entries if str(get(e, 'specimen_id')) == ident), None)
    if sample is None:
        sample = u.JTSAnalysisEntry()
        entries.append(sample)
    scale = get(get(profile, tiers[i].lower()), 'rig_transform').scale3d.x
    sample.set_editor_properties(dict(item_id=get(source, 'item_id'), specimen_id=ident, name=names[i],
                                      specimen_mesh=rigs[i], death_animation=clips[i], specimen_scale=scale))
catalog.set_editor_property('entries', entries)
save(catalog)

assert u.EditorLoadingAndSavingUtils.load_map(level)
ed = u.get_editor_subsystem(u.EditorActorSubsystem)
actors = {a.get_actor_label(): a for a in ed.get_all_level_actors()}
mine = actors['NM_Settlement']
wave = actors['MC_V3_BM_BreachSwarm']
assert len(get(wave, 'routes')) == 7
wave.set_editor_properties(dict(drone_class=classes[0], medium_drone_class=classes[1]))
guards = list(get(mine, 'guards'))
assert len(guards) >= len(specs)
for g, spec in zip(guards, specs):
    home = spec['home']
    district = (4 if home.startswith('L_') else 5 if home.startswith('R_') else 'ABCD'.index(home[0]))
    stage = int('BACK' in home) if district > 3 else (int(home[1])-1 if len(home)>1 else 5)
    assert (get(g, 'district'), get(g, 'stage')) == (district, stage), spec
    g.set_editor_property('hp', spec['hp'])
    g.set_editor_property('model', ['small', 'medium', 'heavy'].index(spec['body']))
models = list(get(mine, 'models'))
assert len(models) == 3
for model, cls in zip(models, classes):
    model.set_editor_property('guard_class', cls)
mine.set_editor_properties(dict(enemy_class=classes[0], robot_profile=profile, guards=guards, models=models,
                                burning=get(profile, 'burning')))

# The shaft junction faces across the conveyor. Its local Y points back to BM.
junction = actors['MC_NT_06_Shaft1']
point = u.MathLibrary.transform_location(junction.get_actor_transform(), u.Vector(1000, -3900, 25))
for tag, cls in [('Spawn', u.TargetPoint), ('Settlement', u.JTSPlanetEnemySettlement)]:
    label = 'MC_NT_' + tag + '_BeltEscort'
    source = actors['MC_NT_' + tag + '_BeltPatrol']
    actor = actors.get(label)
    if actor is None:
        actor = ed.spawn_actor_from_class(cls, point, source.get_actor_rotation())
        actor.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        actor.set_actor_label(label)
        actor.set_folder_path('Mars/Noctis/ConveyorTunnels')
        keep = u.AttachmentRule.KEEP_WORLD
        actor.attach_to_actor(get(mine, 'planet'), '', keep, keep, keep, False)
        actor.set_owner(get(mine, 'planet'))
        actors[label] = actor
    actor.set_actor_location_and_rotation(point, source.get_actor_rotation(), False, True)
    actor.set_editor_property('tags', get(source, 'tags'))
for key, i in [('BeltPatrol', 0), ('BeltEscort', 1), ('Hauler', 1), ('FlankerL', 0), ('FlankerR', 0)]:
    actor = actors['MC_NT_Settlement_' + key]
    actor.set_editor_properties(dict(enemy_class=classes[i], enemy_count=1, spawn_radius=140.,
                                     maintain_population=False, spawn_anchors=[actors['MC_NT_Spawn_' + key]]))
runpy.run_path(str(Path(__file__).with_name('author_noctis_dark_passage.py')))
assert u.EditorLoadingAndSavingUtils.save_map(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world(), level)
u.log('ROBOT_SWAP_SAVED')
