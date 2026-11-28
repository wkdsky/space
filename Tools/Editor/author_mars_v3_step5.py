"""Import and configure the GridBUG breach on the saved L_SpaceWorld map."""
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import wave

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_mars_v3_step1 as design
from author_mars_underground_flow import BP, asset, blueprint, save

V, setp = u.Vector, design.setp
CONTENT = '/Game/Space/Creatures/GridBUG'
SOURCE = Path(u.Paths.project_dir()).resolve().parent / 'GameAssets/Creatures/GridBUG'
DIRECTOR = 'MC_V3_BM_BreachSwarm'
WALL = 'MC_V3_BM_SealedBreachWall'
WAVE = 'Mars_BM_GridBUG_Surge'
COLLAR = 'Mars_TrackingCollar'
NOCTIS = 'Mars_Noctis'
GRAPH = u.MaterialEditingLibrary
CLIPS = ('CHASE', 'ATTACK', 'DEATH', 'IDLE', 'HIT')
RIG_REVISION = 'centimetre-tracks-v1'


def material(name, skeletal, configure, unlit=False, rebuild=False):
    path = f'{CONTENT}/{name}'
    if u.EditorAssetLibrary.does_asset_exist(path):
        mat = asset(path)
        if not rebuild:
            return mat
        GRAPH.delete_all_material_expressions(mat)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, CONTENT, u.Material, u.MaterialFactoryNew())
    setp(mat, used_with_skeletal_mesh=skeletal)
    if unlit:
        setp(mat, shading_model=u.MaterialShadingModel.MSM_UNLIT)

    def node(kind, x, y, **options):
        return setp(GRAPH.create_material_expression(mat, kind, x, y), **options)

    def output(expression, pin, prop):
        assert GRAPH.connect_material_property(expression, pin, prop)

    configure(node, output)
    GRAPH.recompile_material(mat)
    save(mat)
    return mat


def wire(source, target, pin, output=''):
    assert GRAPH.connect_material_expressions(source, output, target, pin), pin


def custom(node, code, pins):
    inputs = [setp(u.CustomInput(), input_name=pin) for pin in pins]
    return node(u.MaterialExpressionCustom, -240, 170, code=code, inputs=inputs,
                output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)


def gridbug_material(texture):
    def configure(node, output):
        tex = node(u.MaterialExpressionTextureSample, -880, 0, texture=texture)
        alert = node(u.MaterialExpressionScalarParameter, -880, 350, parameter_name='Alert', default_value=0.)
        time = node(u.MaterialExpressionTime, -880, 540)
        vertex = node(u.MaterialExpressionVertexColor, -880, 715)
        # The mask preserves every stripe in the Blockbench texture and leaves charcoal texels unlit.
        emissive = custom(node, """
            float mask = saturate((Tex.r - Tex.g * 2.0) * 2.4);
            float pulse = 0.5 + 0.5 * sin(Clock * lerp(4.0, 15.0, saturate(Alert)));
            float amount = Alert < 0.0 ? 0.0 : lerp(1.5, 6.0, saturate(Alert)) * (0.64 + 0.84 * pulse);
            return float3(0.94, 0.006, 0.018) * max(mask, Core * 0.5) * amount;
        """, ('Tex', 'Alert', 'Clock', 'Core'))
        wire(tex, emissive, 'Tex', 'RGB')
        wire(alert, emissive, 'Alert')
        wire(time, emissive, 'Clock')
        wire(vertex, emissive, 'Core', 'R')
        output(tex, 'RGB', u.MaterialProperty.MP_BASE_COLOR)
        output(emissive, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
        output(node(u.MaterialExpressionConstant, -440, -180, r=.40), '', u.MaterialProperty.MP_METALLIC)
        output(node(u.MaterialExpressionConstant, -440, -80, r=.46), '', u.MaterialProperty.MP_ROUGHNESS)
    return material('M_GridBUG_CrimsonCircuit', True, configure)


def collar_material():
    name = 'M_TrackingCollar_Beacon'
    path = f'{CONTENT}/{name}'
    revision = 'crimson-fresnel-v1'
    if u.EditorAssetLibrary.does_asset_exist(path):
        existing = asset(path)
        if u.EditorAssetLibrary.get_metadata_tag(existing, 'GridBUGCollarRevision') == revision:
            return existing

    def configure(node, output):
        color = node(u.MaterialExpressionConstant3Vector, -620, 0, constant=u.LinearColor(1., .0024, .007))
        pulse = node(u.MaterialExpressionScalarParameter, -870, 280, parameter_name='BeaconPulse', default_value=1.)
        rim = node(u.MaterialExpressionFresnel, -870, 460, exponent=2.2, base_reflect_fraction=0.)
        contour = node(u.MaterialExpressionLinearInterpolate, -650, 460, const_a=.82, const_b=1.32)
        gain = node(u.MaterialExpressionMultiply, -480, 280)
        emissive = node(u.MaterialExpressionMultiply, -300, 140)
        wire(rim, contour, 'Alpha')
        wire(pulse, gain, 'A')
        wire(contour, gain, 'B')
        wire(gain, emissive, 'A')
        wire(color, emissive, 'B')
        output(emissive, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    beacon = material(name, False, configure, unlit=True, rebuild=True)
    u.EditorAssetLibrary.set_metadata_tag(beacon, 'GridBUGCollarRevision', revision)
    save(beacon)
    return beacon


def import_file(source, name, options=None):
    task = setp(u.AssetImportTask(), filename=str(source), destination_path=CONTENT, destination_name=name,
                options=options, automated=True, save=False, replace_existing=True, replace_existing_settings=True)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    result = list(task.get_objects())
    assert result, source
    return result


def import_gridbug(world):
    if u.EditorAssetLibrary.does_asset_exist(CONTENT + '/T_GridBUG'):
        texture = asset(CONTENT + '/T_GridBUG')
    else:
        texture, = import_file(SOURCE / 'texture.png', 'T_GridBUG')
        setp(texture, filter=u.TextureFilter.TF_NEAREST, srgb=True)
        save(texture)

    mesh_path = CONTENT + '/SK_GridBUG'
    mesh = asset(mesh_path) if u.EditorAssetLibrary.does_asset_exist(mesh_path) else None
    clip_names = {name: f'A_GridBUG_{name}' for name in CLIPS}
    animations = {}
    needs_import = (not mesh or u.EditorAssetLibrary.get_metadata_tag(mesh, 'GridBUGRigRevision') != RIG_REVISION
                    or any(not u.EditorAssetLibrary.does_asset_exist(f'{CONTENT}/{clip}') for clip in clip_names.values()))
    if needs_import:
        blender = os.getenv('JTS_BLENDER_EXE', r'D:\Software\blender\blender.exe')
        fbx = Path(u.Paths.project_saved_dir()).resolve() / 'GridBUG_Rigged.fbx'
        prep = Path(__file__).with_name('prepare_gridbug_fbx.py')
        subprocess.run([blender, '-b', '--factory-startup', '--python-exit-code', '1',
                        '--python', str(prep), '--', str(SOURCE / 'GRID_BUG.fbx'), str(fbx)], check=True)
        assert fbx.is_file()
        flag = 'Interchange.FeatureFlags.Import.FBX'
        prior = u.SystemLibrary.get_console_variable_int_value(flag)
        try:
            u.SystemLibrary.execute_console_command(world, f'{flag} 0')
            options = setp(u.FbxImportUI(), import_mesh=True, import_as_skeletal=True,
                           import_materials=False, import_textures=False, import_animations=False,
                           create_physics_asset=False, automated_import_should_detect_type=False,
                           skeleton=mesh.get_editor_property('skeleton') if mesh else None,
                           mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH)
            setp(options.skeletal_mesh_import_data, import_meshes_in_bone_hierarchy=True,
                 convert_scene=True, force_front_x_axis=True, convert_scene_unit=True,
                 vertex_color_import_option=u.VertexColorImportOption.REPLACE)
            imported = import_file(fbx, 'SK_GridBUG', options)
            mesh, = (obj for obj in imported if isinstance(obj, u.SkeletalMesh))
            anim_options = setp(u.FbxImportUI(), import_mesh=False, import_as_skeletal=True,
                                import_materials=False, import_textures=False, import_animations=True,
                                automated_import_should_detect_type=False, skeleton=mesh.get_editor_property('skeleton'),
                                mesh_type_to_import=u.FBXImportType.FBXIT_ANIMATION)
            setp(anim_options.anim_sequence_import_data, convert_scene=True, force_front_x_axis=True,
                 convert_scene_unit=True)
            for name, clip in clip_names.items():
                animations[name], = import_file(fbx.with_name(f'{clip}.fbx'), clip, anim_options)
        finally:
            u.SystemLibrary.execute_console_command(world, f'{flag} {prior}')
    else:
        animations = {name: asset(f'{CONTENT}/{clip}') for name, clip in clip_names.items()}

    bounds = mesh.get_bounds()
    size = bounds.box_extent * 2
    assert abs(size.z - 152.5) < 2. and abs(size.z / 2 - bounds.origin.z) < 2., bounds
    assert all(abs(got - expected) < 2. for got, expected in zip(sorted((size.x, size.y)), (115., 355.))), bounds
    evaluation = setp(u.AnimPoseEvaluationOptions(), optional_skeletal_mesh=mesh)
    for clip in animations.values():
        for t in (0., clip.get_play_length() * .5):
            pose = u.AnimPoseExtensions.get_anim_pose_at_time(clip, t, evaluation)
            assert u.AnimPoseExtensions.is_valid(pose), clip
            root = u.AnimPoseExtensions.get_bone_pose(pose, 'Root', u.AnimPoseSpaces.WORLD)
            assert all(abs(getattr(root.scale3d, axis) - 1.) < .005 for axis in 'xyz'), (clip, root)
    if needs_import:
        mats = mesh.get_editor_property('materials')
        assert len(mats) == 1, mats
        mats[0].set_editor_property('material_interface', gridbug_material(texture))
        setp(mesh, materials=mats)
        for clip in animations.values():
            save(clip)
        save(mesh.get_editor_property('skeleton'))
        u.EditorAssetLibrary.set_metadata_tag(mesh, 'GridBUGRigRevision', RIG_REVISION)
        save(mesh)
    u.log(f'MARS_V3_GRIDBUG_IMPORT source_centimetres={size} pivot={bounds.origin - bounds.box_extent} '
          f'clips={[(name, round(clip.get_play_length(), 2)) for name, clip in animations.items()]}')
    return mesh, animations


def beep():
    if u.EditorAssetLibrary.does_asset_exist(CONTENT + '/S_TrackingCollar_Beep'):
        return asset(CONTENT + '/S_TrackingCollar_Beep')
    path = Path(u.Paths.project_saved_dir()).resolve() / 'TrackingCollar_Beep.wav'
    rate = 24000
    with wave.open(str(path), 'wb') as track:
        track.setparams((1, 2, rate, 0, 'NONE', 'not compressed'))
        for i in range(round(rate * .34)):
            t = i / rate
            start, frequency = (0., 1260.) if t < .14 else (.14, 1710.)
            age = t - start
            envelope = max(0., min(age / .009, (.113 - age) / .03, 1.))
            sample = (math.sin(math.tau * frequency * age) + .18 * math.sin(math.tau * frequency * 2 * age))
            track.writeframesraw(struct.pack('<h', round(sample * 13000 * envelope)))
    sound, = import_file(path, 'S_TrackingCollar_Beep')
    save(sound)
    return sound


def configure_assets(mesh, clips):
    def configure_drone(obj):
        body = obj.get_component_by_class(u.SkeletalMeshComponent)
        setp(body, skeletal_mesh_asset=mesh, relative_rotation=u.Rotator(yaw=90.),
             override_materials=[asset(CONTENT + '/M_GridBUG_CrimsonCircuit')])
        states = u.JTSForagerState
        setp(obj, display_name='GridBUG', specimen_id='Mars_GridBUG', attack_reach=172., attack_interval=1.55,
             walk_speed=560., flee_speed=670., net_cull_distance_squared=30000. ** 2, animations={
                 states.WALK: clips['CHASE'], states.FLEE: clips['CHASE'],
                 states.ATTACK: clips['ATTACK'], states.DEAD: clips['DEATH'],
                 states.IDLE: clips['IDLE'], states.HIT: clips['HIT'],
             }, animation_play_rates={states.WALK: 1.10, states.FLEE: 1.40, states.ATTACK: 1.45})
        setp(obj.get_component_by_class(u.JTSHealthComponent), max_health=52.)
        setp(obj.get_component_by_class(u.JTSPlanetSurfaceSteeringComponent),
             body_radius=38., body_ground_clearance=42., probe_distance=53.,
             max_slope_degrees=57., heading_response=12., avoidance_commit_seconds=.20)
        tactics = obj.get_component_by_class(u.JTSCreatureTacticsComponent)
        setp(obj, TacticsTemplate=tactics)
        setp(tactics, tactic=u.JTSCreatureTactic.GRID_BUG,
             detect_radius=1150., attack_speed=675., damage=13., grid_bug_patrol_speed=580.,
             grid_bug_hit_center=V(0, 0, 70), grid_bug_hit_half_extent=V(62, 134, 72))

    path = BP + 'BP_Mars_GridBUG'
    if not u.EditorAssetLibrary.does_asset_exist(path):
        blueprint('BP_Mars_GridBUG', u.JTSPlanetSurfaceCreature, lambda _: None)
    drone_asset = asset(path)
    editor = u.BlueprintEditorLibrary
    obj = u.get_default_object(drone_asset.generated_class())
    try:
        obj.get_editor_property('TacticsTemplate')
    except Exception:
        # The native tactics subobject has no actor property that keeps its overrides in the package.
        assert editor.add_member_variable(drone_asset, 'TacticsTemplate',
                                          editor.get_object_reference_type(u.JTSCreatureTacticsComponent))
        editor.compile_blueprint(drone_asset)
    configure_drone(u.get_default_object(drone_asset.generated_class()))
    save(drone_asset)
    drone = drone_asset.generated_class()
    collar = asset(BP + 'BP_Key_Mars_TrackingCollar')
    obj = u.get_default_object(collar.generated_class())
    slots = obj.mesh.static_mesh.get_editor_property('static_materials')
    index = next((i for i, slot in enumerate(slots)
                  if 'luminous' in str(slot.material_slot_name).lower()
                  or 'luminous' in obj.mesh.get_material(i).get_name().lower()), 0)
    obj.mesh.set_material(index, collar_material())
    obj.mesh.set_relative_location(V(0, 0, -12), False, False)
    setp(obj, pickup_notice='', collect_on_contact=True, beacon_intensity=3700.,
         beacon_material_slot=index, beacon_color=u.LinearColor(1., .0024, .007), beacon_sound=beep(),
         beacon_after_collection_seconds=1.5)
    u.BlueprintEditorLibrary.compile_blueprint(collar)
    save(collar)
    return drone, collar.generated_class()


def build_routes(hub, room, hall):
    def bm(x, y, z=7):
        return room.transform_location(V(x, y, z))

    def radial(angle, distance):
        return hub.translation + design.direction(hub, angle) * distance + design.axes(hub)[2] * 7.

    center = [(p + up * 7) for p, _, up in reversed(hall)]
    stem = [bm(2790, 1800), bm(2460, 1760), bm(2440, 1090), bm(2410, -1650),
            bm(2355, -2310), bm(2325, -2850), bm(1740, -3030), bm(510, -3130),
            bm(0, -3490), bm(0, -4110), bm(0, -4450)]
    all_hall = stem + center
    hub_mouth = radial(-72, 815)
    hub_inside = radial(-70, 570)
    br = radial(0, 1200)
    paths = (
        (all_hall + [hub_mouth, hub_inside, radial(-34, 423)], br),
        (all_hall + [hub_mouth, radial(-76, 655)], br),
        (all_hall + [hub_mouth, radial(-56, 725)], br),
        (all_hall[:-1], hub_mouth),
        (stem + center[:5], hub_mouth),
        ([*stem[:3], bm(2325, -1110)], bm(2370, -2800)),
        ([*stem[:2], bm(2220, 1620)], bm(2170, 330)),
    )
    routes = []
    for i, (route, look) in enumerate(paths):
        entrance = bm(3180 + (i % 2) * 130, 1800 + (i % 3 - 1) * 95)
        points = [entrance, *route]
        configured = u.JTSBreachDroneRoute()
        setp(configured, waypoints=[room.inverse_transform_location(point) for point in points],
             station_facing=room.inverse_transform_location(look) - room.inverse_transform_location(points[-1]))
        routes.append(configured)
    return routes


def run():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert not editor.get_game_world(), 'Stop PIE before authoring'
    if editor.get_editor_world().get_name() != 'L_SpaceWorld':
        assert levels.load_level(design.MAP)
    sub, actors, planet = design.station.context()
    signature = design.station.planet_signature(planet)
    mesh, clips = import_gridbug(editor.get_editor_world())
    drone, collar = configure_assets(mesh, clips)
    hub, rooms, halls = design.current_layout(actors)
    bm = rooms['BM']
    wall = actors[WALL]
    wall_mesh = wall.get_component_by_class(u.StaticMeshComponent)
    assert str(wall_mesh.get_collision_profile_name()) == 'BlockAll' and str(wall.completed_flag) == design.BREACH
    assert not wall.get_editor_property('can_be_damaged')
    # The seal is attached to Mars. Replicate its collision state independently of planetary distance.
    setp(wall, always_replicate_state=True)

    def register_floors(zone, *supports):
        floors = list(zone.get_editor_property('floor_actors'))
        setp(zone, floor_actors=floors + [support for support in supports if support not in floors])

    tread, transfer = actors['MC_Joint_BM_TransferTread'], actors['MC_BM_TransferFloor']
    for name in ('MC_BM_Zone', 'MC_BM_TransferZone'):
        register_floors(actors[name], tread, transfer)
    # The Hub zone starts over the end of the ramp, before the Hub's flat deck begins.
    register_floors(actors['MC_Hub_Zone'], actors['MC_V3_Hall_BM_Liner'])

    director = design.station.spawn(sub, actors, planet, DIRECTOR, u.JTSBreachSwarmDirector, bm, 'V3/Breach')
    setp(director, breach_wall=wall, planet=planet, wave_id=WAVE, drone_class=drone,
         routes=build_routes(hub, bm, halls['BM']))
    encounter = actors['MC_Encounter_Tuantuan']
    # The grounded model places its Head joint 239 cm from the root. Leave 161 cm beyond it.
    setp(encounter, defeat_facility=wall, reward_class=collar, reward_delay=0., reward_forward_offset=400.)
    assert design.station.planet_signature(planet) == signature, 'planet_signature changed'
    assert levels.save_current_level()
    digest = hashlib.sha256(json.dumps(signature, sort_keys=True).encode()).hexdigest()
    u.log(f'MARS_V3_STEP5_AUTHORED drones=7 planet_signature={digest}')


if __name__ == '__main__':
    run()
