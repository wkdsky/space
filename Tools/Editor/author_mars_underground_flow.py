"""Author the second-stage Mars station in the existing SpaceWorld. Run with the editor Python console."""
from pathlib import Path
import sys
import unreal as u

sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / 'Tools/Editor'))
import rebuild_mars_station_structure as structure

MAP = '/Game/Space/Maps/L_SpaceWorld'
BP = '/Game/Space/Blueprints/Planets/Mars/Chapter/'
REF = '/Game/Space/Environment/MarsSystem/Chapter/Refined/'
LOGS = '/Game/Space/Data/Planets/Mars/Logs/'
WINGS = ('B1', 'B2', 'B3', 'B4')
BADGES = ['Mars_Badge_' + wing for wing in WINGS]
VAULT_MISSING_CREDENTIAL_PROMPT = '需要 B1、B2、B3、B4 四区权限'
V = u.Vector
setp = structure.setp
# The west end of the southwest wall gives the lens a sightline around the shaft liner.
HUB_CAMERA_WALL = 'MC_S22_Hub_Wall_34'
HUB_CAMERA_HEIGHT = 720
HUB_CAMERA_AIM = (548, 851, 175)


def asset(path):
    obj = u.load_asset(path)
    assert obj, path
    return obj


def save(obj):
    assert u.EditorAssetLibrary.save_loaded_asset(obj, False), obj.get_path_name()


def hub_camera_meshes(world):
    names = ['SM_MP_Security_Camera_' + part for part in ('Mount', 'Gimbal')]
    editor = u.EditorAssetLibrary
    missing = [name for name in names if not editor.does_asset_exist(REF + name)]
    if missing:
        u.SystemLibrary.execute_console_command(world, 'Interchange.FeatureFlags.Import.FBX 0')
        source = Path(u.Paths.project_dir()).resolve() / 'SourceArt/MarsStation/Refined'
        tasks = []
        for name in missing:
            options = setp(u.FbxImportUI(), import_mesh=True, import_as_skeletal=False,
                           import_materials=False, import_textures=False, import_animations=False,
                           mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,
                           automated_import_should_detect_type=False)
            setp(options.static_mesh_import_data, combine_meshes=True, auto_generate_collision=True,
                 generate_lightmap_u_vs=False, convert_scene=True, force_front_x_axis=False)
            tasks.append(setp(u.AssetImportTask(), filename=str(source / (name + '.fbx')),
                              destination_path=REF.rstrip('/'), destination_name=name,
                              options=options, automated=True, save=False))
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
        materials = {slot: asset(REF + 'M_' + slot) for slot in ('MP_Palette', 'MP_Luminous')}
        for name in missing:
            mesh = asset(REF + name)
            for index, slot in enumerate(mesh.get_editor_property('static_materials')):
                mesh.set_material(index, materials[str(slot.material_slot_name)])
            save(mesh)
    return [asset(REF + name) for name in names]


def camera_component(actor, parent, component_class, name):
    for component in actor.get_components_by_class(component_class):
        if component.get_name() == name:
            assert component.get_attach_parent() == parent, name
            return component
    system = u.get_engine_subsystem(u.SubobjectDataSubsystem)
    lib = u.SubobjectDataBlueprintFunctionLibrary
    handles = system.k2_gather_subobject_data_for_instance(actor)
    parent_handle = next(h for h in handles if lib.get_associated_object(lib.get_data(h)) == parent)
    handle, reason = system.add_new_subobject(u.AddNewSubobjectParams(parent_handle=parent_handle, new_class=component_class))
    assert lib.is_handle_valid(handle), (name, reason)
    assert system.rename_subobject(handle, name), name
    return lib.get_associated_object(lib.get_data(handle))


def configure_hub_camera(actors, planet):
    camera = actors['MC_Camera_Hub']
    wall = actors[HUB_CAMERA_WALL].static_mesh_component
    floor = actors['MC_S22_Hub_Floor']
    up = floor.get_actor_up_vector()
    floor_top = floor.get_actor_location() + up * 20
    floor_frame = u.Transform(location=floor_top, rotation=floor.get_actor_rotation())
    inward = -wall.get_forward_vector()
    low, high = wall.get_local_bounds()
    panel = wall.get_world_transform().transform_location(V(low.x, (low.y + high.y) / 2, 0))
    mount_location = panel + up * (HUB_CAMERA_HEIGHT - (panel - floor_top).dot(up))
    mount_rotation = u.MathLibrary.make_rot_from_zx(up, inward)

    mount_mesh, body_mesh = hub_camera_meshes(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world())
    camera.modify()
    mount = camera.mesh
    mount.modify()
    mount.set_mobility(u.ComponentMobility.MOVABLE)
    mount.set_static_mesh(mount_mesh)
    setp(mount, override_materials=[])
    structure.attach(camera, u.Transform(location=mount_location, rotation=mount_rotation, scale=V(1, 1, 1)), planet)

    pivot = camera_component(camera, mount, u.JTSSecurityCameraTrackerComponent, 'CameraGimbal')
    body = camera_component(camera, pivot, u.StaticMeshComponent, 'CameraHead')
    for part in (pivot, body):
        part.modify()
        part.set_mobility(u.ComponentMobility.MOVABLE)
    pivot.set_is_replicated(True)
    pivot_offset = V(41, 0, -17)  # The swivel joint from the split FBX, measured from the rear plate.
    pivot.set_relative_location(pivot_offset, False, False)
    mount_frame = u.Transform(location=mount_location, rotation=mount_rotation)
    target_local = mount_frame.inverse_transform_location(floor_frame.transform_location(V(*HUB_CAMERA_AIM)))
    pivot.set_relative_rotation(u.MathLibrary.make_rot_from_x(target_local - pivot_offset), False, False)
    setp(pivot, view_half_angle=52., view_distance=2350., sight_origin_offset=V(62, 0, 0),
         yaw_limit=50., pitch_limit=25., turn_speed_degrees_per_second=55.)
    body.set_static_mesh(body_mesh)
    body.set_relative_transform(u.Transform(), False, False)
    body.set_collision_profile_name('BlockAllDynamic')
    body.set_collision_response_to_channel(u.CollisionChannel.ECC_CAMERA, u.CollisionResponseType.ECR_IGNORE)
    setp(body, can_ever_affect_navigation=False)
    # The parent planet's network distance is measured from its center, far below this prop.
    setp(camera, break_presentation_mesh=body, refresh_on_entry=actors['MC_Hub_Zone'], use_local_network_relevancy=True)


def blueprint(name, parent, configure):
    path = BP + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        bp = asset(path)
    else:
        factory = setp(u.BlueprintFactory(), parent_class=parent)
        bp = u.AssetToolsHelpers.get_asset_tools().create_asset(name, BP.rstrip('/'), u.Blueprint, factory)
    obj = u.get_default_object(bp.generated_class())
    assert isinstance(obj, parent), path
    configure(obj)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    return bp.generated_class()


def shape(part, pos, size, material, yaw=0):
    part.set_static_mesh(asset('/Engine/BasicShapes/Cube'))
    part.set_relative_location(V(*pos), False, False)
    part.set_relative_rotation(u.Rotator(yaw=yaw), False, False)
    part.set_relative_scale3d(V(*(s / 100 for s in size)))
    part.set_material(0, asset(REF + material))


def terminal_model(obj):
    shape(obj.mesh, (0, 0, 51), (205, 82, 102), 'M_MP_PowerDark')
    for part, x, y, yaw in ((obj.left_screen, -66, 19, 15), (obj.screen_mesh, 0, 28, 0),
                             (obj.right_screen, 66, 19, -15)):
        shape(part, (x, y, 127), (62, 9, 46), 'M_MP_ReaderReading', yaw)
    obj.cradle_device_mesh.set_static_mesh(asset(REF + 'SM_MP_Flow_Communicator'))
    obj.cradle_device_mesh.set_relative_location(V(0, -17, 108), False, False)
    shape(obj.status_light, (73, -38, 99), (29, 8, 6), 'M_MP_Amber')
    setp(obj, idle_material=asset(REF + 'M_MP_Amber'), reading_material=asset(REF + 'M_MP_ReaderReading'),
         ready_material=asset(REF + 'M_MP_Green'), read_seconds=30)
    structure.requirements(obj, ['Mars_Power'])


def configure_seed_vault_reader(obj):
    # Mount the reader just in front of the hall-side jamb, clear of the passage and its sightline.
    obj.reader.set_relative_location(V(158, 223, 125), False, False)
    obj.status_light.set_relative_location(V(174, 223, 133), False, False)


def configure_seed_vault_access(obj):
    setp(obj, required_credential_ids=BADGES, required_credential_count=len(BADGES),
         missing_credential_prompt=VAULT_MISSING_CREDENTIAL_PROMPT)
    configure_seed_vault_reader(obj)


def park_seed_vault_arena_blocker(actor):
    # Set the component's stored collision while the actor is enabled. Planet presentation
    # can later enable the actor, and only the encounter should re-enable the component.
    actor.set_actor_enable_collision(True)
    actor.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    actor.static_mesh_component.set_visibility(False)
    actor.set_actor_hidden_in_game(True)
    actor.set_actor_enable_collision(False)


def gate_model(obj, vault):
    width, height = (400, 400) if vault else (600, 500)
    for leaf, side in ((obj.left_leaf, -1), (obj.right_leaf, 1)):
        shape(leaf, (0, side * width / 4, height / 2), (24, width / 2, height), 'M_MP_PowerMetal')
    shape(obj.frame, (0, 0, height + 12), (55, width + 30, 24), 'M_MP_PowerDark')
    shape(obj.reader, (37, width / 2 - 22, 125), (29, 36, 54), 'M_MP_PowerDark')
    shape(obj.status_light, (53, width / 2 - 22, 133), (4, 26, 28), 'M_MP_Amber')
    if vault:
        shape(obj.exterior_seal, (16, 0, 154), (6, 180, 16), 'M_MP_PowerGold')
    setp(obj, require_manual_activation=True, single_sided_reader=True, required_held_item=u.JTSItemId.PORTABLE_COMMUNICATOR,
         unlocked_flag='Mars_SeedVault_Open' if vault else 'Mars_B4_TunnelGate_Open',
         display_name='种子库门禁' if vault else 'B4 输料闸', activation_prompt='[E] 读取通讯器',
         missing_device_prompt='请手持移动通讯器',
         locked_material=asset(REF + 'M_MP_Amber'), reading_material=asset(REF + 'M_MP_ReaderReading'),
         denied_material=asset(REF + 'M_MP_ReaderDenied'), authorized_material=asset(REF + 'M_MP_Green'),
         detection_center=V(0, 0, height / 2), activation_half_extents=V(320, width / 2 + 60, height / 2 + 20),
         safety_half_extents=V(110, width / 2 + 20, height / 2), leaf_travel=V(0, width / 2 + 10, 0))
    if vault:
        configure_seed_vault_access(obj)
    else:
        setp(obj, required_credential_ids=BADGES[-1:], required_credential_count=1,
             missing_credential_prompt='需要 B4 权限')


def offset(frame, xyz, yaw=0):
    return u.Transform(location=frame.transform_location(V(*xyz)),
                       rotation=(frame.rotation * u.Rotator(yaw=yaw).quaternion()).rotator(), scale=V(1, 1, 1))


def rim_surface(planet, point):
    hit = planet.project_point_to_surface(point)
    if hit and hit.blocking_hit:
        return hit.impact_point
    # Command-line editors can load the surface mesh before a Chaos body is available.
    component = planet.get_gameplay_surface_actor().get_component_by_class(u.StaticMeshComponent)
    frame = component.get_world_transform()
    center = frame.inverse_transform_location(planet.get_planet_center())
    ray = (frame.inverse_transform_location(point) - center).normal()
    mesh, _ = u.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
        component.static_mesh, u.DynamicMesh(), u.GeometryScriptCopyMeshFromAssetOptions(), u.GeometryScriptMeshReadLOD())
    queries = u.GeometryScript_MeshQueries
    distance = 0
    for i in range(queries.get_num_triangle_i_ds(mesh)):
        valid, a, b, c = queries.get_triangle_positions(mesh, i)
        if not valid:
            continue
        edge1, edge2 = b - a, c - a
        normal = ray.cross(edge2)
        determinant = edge1.dot(normal)
        if abs(determinant) < 1e-9:
            continue
        delta = center - a
        cross = delta.cross(edge1)
        x, y = delta.dot(normal) / determinant, ray.dot(cross) / determinant
        if min(x, y) >= 0 and x + y <= 1:
            distance = max(distance, edge2.dot(cross) / determinant)
    assert distance > 0, 'No surface triangle at collapse pit rim'
    return frame.transform_location(center + ray * distance)


def author():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    if u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world().get_path_name().split('.')[0] != MAP:
        assert levels.load_level(MAP)
    sub, actors, planet = structure.context()
    signature = structure.planet_signature(planet)
    survivor = actors['MC_SupervisorRemains_5']
    power = actors['MC_Power']
    assert str(power.get_editor_property('completed_flag')) == 'Mars_Power'

    def place(label, cls, transform):
        if cls == u.PointLight:
            lamp = actors.get(label)
            if not lamp:
                lamp = sub.spawn_actor_from_class(cls, transform.translation, transform.rotation.rotator())
                lamp.set_actor_label(label)
                actors[label] = lamp
            lamp.point_light_component.set_mobility(u.ComponentMobility.MOVABLE)
        return structure.spawn(sub, actors, planet, label, cls, transform, 'UndergroundFlow')

    def remove(label):
        old = actors.pop(label, None)
        if old:
            assert sub.destroy_actor(old), label

    def floor(room):
        slab = actors['MC_S22_' + room + '_Floor']
        return u.Transform(location=slab.get_actor_location() + slab.get_actor_up_vector() * 20,
                           rotation=slab.get_actor_rotation(), scale=V(1, 1, 1))

    def block(label, frame, pos, size, material):
        return structure.block(sub, actors, planet, label, frame, pos, size, material)

    terminal_cls = blueprint('BP_Mars_ControlTerminal', u.JTSControlTerminal, terminal_model)
    vault_cls = blueprint('BP_Mars_SeedVaultDoor', u.JTSAutomaticAccessDoor, lambda obj: gate_model(obj, True))
    tunnel_cls = blueprint('BP_Mars_TunnelGate', u.JTSAutomaticAccessDoor, lambda obj: gate_model(obj, False))
    dock_bp = asset(BP + 'BP_Ship_PortableCommunicatorDock')
    dock = u.get_default_object(dock_bp.generated_class())
    permits = list(dict.fromkeys([str(x) for x in dock.get_editor_property('scannable_permit_ids')] +
                                 ['MarsEcologyAccess'] + BADGES))
    setp(dock, scannable_permit_ids=permits)
    u.BlueprintEditorLibrary.compile_blueprint(dock_bp)
    save(dock_bp)
    # Compiling existing Blueprints can replace their level instances on a second run.
    sub, actors, planet = structure.context()

    for index, wing in enumerate(WINGS):
        remove('MC_Badge_' + wing)
        remove('MC_SupervisorRemains_' + wing[-1])
        desk = offset(floor(wing + '_Control'), (0, 230, 0))
        term = place('MC_' + wing + '_ControlTerminal', terminal_cls, desk)
        setp(term, credential_id=BADGES[index], restarting_flag='Mars_' + wing + '_Restarting',
             restarted_flag='Mars_' + wing + '_Restarted', pause_on_damage=wing != 'B4',
             supervisor_log=asset(LOGS + 'DA_Log_' + wing))
        structure.requirements(term, ['Mars_Power'])
        # A recessed receiver remains on the desktop when the portable unit is removed.
        structure.block(sub, actors, planet, 'MC_' + wing + '_TerminalSlot', desk,
                        (0, -17, 103), (43, 28, 2), 'Dark', collision=False)
        for side in (-1, 1):
            structure.block(sub, actors, planet, 'MC_' + wing + '_SlotRail_' + str(side), desk,
                            (side * 23, -17, 105), (4, 32, 6), 'Alloy', collision=False)
        assert term.screen_mesh.static_mesh and term.cradle_device_mesh.static_mesh

    vault_frame = floor('SeedVault')
    if not isinstance(actors['MC_SeedVault_Door'], u.JTSAutomaticAccessDoor):
        remove('MC_SeedVault_Door')
    vault = place('MC_SeedVault_Door', vault_cls, offset(vault_frame, (0, -1200, 0), -90))
    configure_seed_vault_access(vault)
    assert vault.exterior_seal.static_mesh
    park_seed_vault_arena_blocker(actors['MC_Tuantuan_ArenaDoor'])

    b4 = floor('B4')
    remove('MC_S22_B4_WormCap')
    gate = place('MC_B4_TunnelGate', tunnel_cls, offset(b4, (1875, 1800, 0), 180))
    assert gate.get_editor_property('single_sided_reader')
    # Reuse the existing cap as the far wall of the transfer chamber.
    block('MC_S22_B4_TunnelCap', b4, (2685, 1800, 250), (42, 684, 540), 'Dark')
    chamber_floor = block('MC_B4_TransferFloor', b4, (2235, 1800, -20), (902, 684, 40), 'Dark')
    block('MC_B4_TransferRoof', b4, (2235, 1800, 520), (902, 684, 40), 'Dark')
    for side in (-1, 1):
        block('MC_B4_TransferWall_' + str(side), b4, (2235, 1800 + side * 320, 250), (902, 40, 500), 'Wall')
    chamber = place('MC_B4_TransferZone', u.JTSInteriorZone, offset(b4, (2235, 1800, 250)))
    setp(chamber, planet=planet, zone_id='B4_Transfer', display_name='输料过渡室', floor_actors=[chamber_floor])
    chamber.bounds.set_box_extent(V(450, 325, 280))

    inside = actors['MC_B4_Shortcut']
    pit = actors['MC_S22_SurfaceCollapsePit']
    landing = actors['MC_Soil_Exit']
    pit_frame = u.Transform(location=landing.get_actor_location(), rotation=pit.get_actor_rotation(), scale=V(1, 1, 1))
    surface = rim_surface(planet, pit_frame.transform_location(V(180, 0, 0)))
    outside = place('MC_B4_SurfaceShortcut', u.JTSInteriorTransit,
                    structure.radial_frame(planet, surface, pit.get_actor_right_vector()))
    outside.mesh.set_static_mesh(inside.mesh.static_mesh)
    inside_landing = place('MC_B4_ShortcutArrival', u.TargetPoint, offset(b4, (1430, 0, 110)))
    for obj, dest, is_inside, title in ((inside, landing, True, '从内侧挖通塌方通道'),
                                        (outside, inside_landing, False, '沿塌方通道返回 B4')):
        setp(obj, destination=dest, inside_endpoint=is_inside, inside_unlock_flag='Mars_B4_WormHole_Open',
             display_name=title, prompt_label='塌方通道')
        structure.requirements(obj, ['Mars_B4_Restarted'])

    main_labels = ['MC_' + name + '_Light' for name in ('Hub', *WINGS, 'SeedVault')]
    main_labels += ['MC_Hall_' + name + '_Light' for name in ('West', 'East', 'North', 'South', 'Vault')]
    work_lights = [a for label, a in actors.items() if isinstance(a, u.Light) and
                   label.startswith(tuple('MC_R_' + w + '_WorkLight' for w in WINGS))]
    powered = [a for a in power.get_editor_property('powered_actors') if a]
    for lamp in [actors[label] for label in main_labels] + work_lights:
        assert isinstance(lamp, u.Light), lamp.get_actor_label()
        if lamp not in powered:
            powered.append(lamp)
    for label in main_labels:
        main = actors[label]
        emergency = place(label + '_Emergency', u.PointLight,
                          u.Transform(location=main.get_actor_location(), rotation=main.get_actor_rotation(), scale=V(1, 1, 1)))
        light = emergency.point_light_component
        light.set_mobility(u.ComponentMobility.MOVABLE)
        light.set_light_color(u.LinearColor(1, .27, .06, 1))
        light.set_intensity(min(90., main.point_light_component.get_editor_property('intensity') * .09))
        light.set_attenuation_radius(main.point_light_component.get_editor_property('attenuation_radius'))
        light.set_cast_shadows(False)
        assert emergency not in powered
    for wing in WINGS:
        lamp = place('MC_' + wing + '_ControlLight', u.PointLight, offset(floor(wing + '_Control'), (0, 10, 335)))
        light = lamp.point_light_component
        light.set_mobility(u.ComponentMobility.MOVABLE)
        light.set_intensity(950)
        light.set_attenuation_radius(880)
        light.set_cast_shadows(False)
        if lamp not in powered:
            powered.append(lamp)
    setp(power, powered_actors=powered)

    configure_hub_camera(actors, planet)
    vault_camera = actors['MC_Camera_SeedVault']
    assert isinstance(vault_camera, u.JTSBreakableObstacle) and vault_camera.mesh.static_mesh
    setp(vault_camera, refresh_on_entry=actors['MC_SeedVault_Zone'])
    frame = floor('SeedVault')
    loc = frame.transform_location(V(880, 650, 480))
    rotation = u.MathLibrary.make_rot_from_xz(frame.transform_location(V(0, 0, 140)) - loc, frame.rotation.get_axis_z())
    structure.attach(vault_camera, u.Transform(location=loc, rotation=rotation, scale=vault_camera.get_actor_scale3d()), planet)
    assert structure.planet_signature(planet) == signature
    assert actors['MC_SupervisorRemains_5'] == survivor
    assert len({str(x) for x in u.get_default_object(dock_bp.generated_class()).get_editor_property('scannable_permit_ids')}
               & set(BADGES + ['MarsEcologyAccess'])) == 5
    verify()
    assert levels.save_current_level()
    u.log('MARS_UNDERGROUND_SAVED terminals=4 gates=2 paired_shortcuts=1 emergency_lights=11 cameras=2 planet_verified=1')


def verify():
    sub, actors, planet = structure.context()
    all_actors = sub.get_all_level_actors()
    terminals = [a for a in all_actors if isinstance(a, u.JTSControlTerminal)]
    assert len(terminals) == 4
    for wing, badge in zip(WINGS, BADGES):
        term = actors['MC_' + wing + '_ControlTerminal']
        assert term in terminals and str(term.get_editor_property('credential_id')) == badge
        assert term.get_editor_property('supervisor_log') == asset(LOGS + 'DA_Log_' + wing)
        assert term.get_editor_property('pause_on_damage') == (wing != 'B4')
        assert [str(req.id) for req in term.conditions.get_editor_property('requirements')] == ['Mars_Power']
        assert all(part.static_mesh for part in (term.mesh, term.left_screen, term.screen_mesh, term.right_screen,
                                                  term.cradle_device_mesh, term.status_light))
        slab = actors['MC_S22_' + wing + '_Control_Floor']
        target = slab.get_actor_location() + slab.get_actor_up_vector() * 20 + slab.get_actor_right_vector() * 230
        assert (term.get_actor_location() - target).length() < 2, wing + ' control room placement'
        assert 'MC_Badge_' + wing not in actors and 'MC_SupervisorRemains_' + wing[-1] not in actors
    assert 'MC_SupervisorRemains_5' in actors and 'MC_S22_B4_WormCap' not in actors
    dock = u.get_default_object(asset(BP + 'BP_Ship_PortableCommunicatorDock').generated_class())
    assert set(BADGES + ['MarsEcologyAccess']).issubset(map(str, dock.get_editor_property('scannable_permit_ids')))
    for label, badges in (('MC_SeedVault_Door', BADGES), ('MC_B4_TunnelGate', BADGES[-1:])):
        gate = actors[label]
        assert gate.get_editor_property('single_sided_reader') and gate.get_editor_property('require_manual_activation')
        assert gate.get_editor_property('required_held_item') == u.JTSItemId.PORTABLE_COMMUNICATOR
        assert list(map(str, gate.get_editor_property('required_credential_ids'))) == badges
        assert gate.get_editor_property('required_credential_count') == len(badges)
        assert gate.left_leaf.static_mesh and gate.right_leaf.static_mesh and gate.reader.static_mesh
    inside, outside = actors['MC_B4_Shortcut'], actors['MC_B4_SurfaceShortcut']
    for endpoint, arrival, first in ((inside, 'MC_Soil_Exit', True), (outside, 'MC_B4_ShortcutArrival', False)):
        assert endpoint.get_editor_property('destination') == actors[arrival]
        assert endpoint.get_editor_property('inside_endpoint') == first
        assert str(endpoint.get_editor_property('inside_unlock_flag')) == 'Mars_B4_WormHole_Open'
        assert [str(req.id) for req in endpoint.conditions.get_editor_property('requirements')] == ['Mars_B4_Restarted']
    mains = set(actors['MC_Power'].get_editor_property('powered_actors'))
    backups = [a for a in all_actors if a.get_actor_label().endswith('_Light_Emergency')]
    assert len(backups) == 11
    for lamp in backups:
        main = actors[lamp.get_actor_label().removesuffix('_Emergency')]
        assert main in mains and lamp not in mains
        assert 0 < lamp.point_light_component.get_editor_property('intensity') < main.point_light_component.get_editor_property('intensity')
    for room in ('Hub', 'SeedVault'):
        assert actors['MC_Camera_' + room].get_editor_property('refresh_on_entry') == actors['MC_' + room + '_Zone']
    u.log('MARS_UNDERGROUND_VERIFIED')


if __name__ == '__main__':
    author()

