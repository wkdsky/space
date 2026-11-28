"""Author the central shaft assets and instances in the open L_SpaceWorld."""
import math
from pathlib import Path
import sys

import unreal as u

ROOT = Path(u.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'Tools/Editor'))
import rebuild_mars_station_structure as structure
import rebuild_mars_v3_underground as underground
from refine_mars_access_round2 import MeshParts, guide_light

V = u.Vector
ACTOR_FOLDER = 'CentralShaft'
STATION_FOLDER = 'MarsChapter/Station' + ACTOR_FOLDER
MAP = '/Game/Space/Maps/L_SpaceWorld'
CONTENT = '/Game/Space/Environment/MarsSystem/Chapter/Access/CentralShaft'
PREFIX = 'MC_CSL_'
CAMERA = u.CollisionChannel.ECC_CAMERA
VISIBILITY = u.CollisionChannel.ECC_VISIBILITY
setp = structure.setp

PALETTE = {
    'Graphite': ((.075, .091, .105), .42, .53, 0),
    'Black': ((.022, .028, .034), .18, .68, 0),
    'Alloy': ((.27, .33, .37), .65, .38, 0),
    'Enamel': ((.71, .75, .72), .18, .42, 0),
    'Orange': ((.88, .235, .037), .12, .48, 0),
    'Hazard': ((.83, .427, .047), .13, .6, 0),
    'Milky': ((.67, .85, 1), .04, .35, .48),
    'Amber': ((1, .27, .044), .03, .36, 3.1),
    'Cyan': ((.044, .85, .69), .08, .36, 2.6),
    'Tread': ((.074, .086, .091), .34, .78, 0),
    'Label': ((.89, .93, .85), .15, .52, .35),
    'Concrete': ((.123, .145, .157), .08, .83, 0),
    'ConcreteAlt': ((.101, .122, .135), .10, .74, 0),
    'Basalt': ((.024, .030, .037), .16, .79, 0),
    'LinerSteel': ((.235, .279, .303), .53, .45, 0),
    'WarmMark': ((.84, .25, .049), .18, .55, .09),
    'CoolGuide': ((.16, .63, .71), .08, .46, .55),
    'WarmGuide': ((.89, .39, .107), .08, .45, .50),
    'ReviewDesk': ((.088, .122, .152), .04, .83, 0),
    'IceEggShell': ((.075, .24, .26), .05, .52, 0),
    'IceEggVeil': ((.13, .36, .31), .02, .48, .11),
    'CavernBasalt': ((.235, .129, .096), .04, .94, 0),
    'CavernBed': ((.32, .203, .147), .01, .91, 0),
}
MESHES = ('Apron', 'Threshold', 'CabinFloor', 'CabinLining', 'CabinWall', 'LeafLeft', 'LeafRight',
          'Headhouse', 'Standby', 'HubStandby', 'Powered', 'HubPowered', 'Console', 'ConsoleUp', 'COPButton')
SHAFT_MESHES = {
    'T3_Liner': PREFIX + 'Shaft',
    'T3_Shroud': PREFIX + 'T3_Shroud',
    'T3_Glazing': PREFIX + 'T3_Glazing',
    'T3_Cavern': PREFIX + 'T3_Cavern',
    'T3_CameraGuard': PREFIX + 'T3_CameraGuard',
    'T3_Closures': PREFIX + 'T3_Closures',
    'T3_Interior': PREFIX + 'T3_Interior',
    'T3_HubPortal': PREFIX + 'HubFrame',
}
SHAFT_PHYSICS_MESHES = ('T3_Liner', 'T3_Closures')
SHAFT_VIEW_MESHES = ('T3_Shroud', 'T3_Glazing', 'T3_Cavern')
COMPLEX = {'Apron', 'Threshold', 'Headhouse', 'T3_CameraGuard', 'T3_HubPortal', *SHAFT_PHYSICS_MESHES}
SHAFT_WASH = ((325, 90, 85), (765, 272, 75), (1205, 90, 85),
              (1645, 272, 75), (2085, 90, 85), (2525, 272, 75), (2700, 90, 70))
CABIN_LIGHT_INTENSITY = 155
CUTS = {
    'MC_R_DomeDeck_0_0': ('DomeDeckCenter', 294),
    'MC_R_DomeDeck_-400_0': ('DomeDeckWest', 294),
    'MC_R_DomeDeck_400_0': ('DomeDeckEast', 294),
    'MC_R_DomeDeck_0_-400': ('DomeDeckSouth', 294),
    'MC_R_DomeDeck_0_400': ('DomeDeckNorth', 294),
    'MC_R_Flow_ConcreteFoundation': ('Foundation', 296),
    'MC_R_Dome_Footing': ('DomeFooting', 296),
    'MC_S22_Hub_Floor': ('HubFloor', 317),
    'MC_S22_Hub_Roof': ('HubRoof', 296),
    'MC_S22_Hub_OuterRoof': ('HubRoofBacking', 296),
}
RETIRED = {'MC_R_StationAccessDoor', 'MC_R_StationAccessLamp', 'MC_R_Flow_LiftPowerGlow'}


def asset(path):
    obj = u.load_asset(path)
    assert obj, path
    return obj


def save(obj):
    assert u.EditorAssetLibrary.save_loaded_asset(obj, False), obj.get_path_name()


def context():
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert editor.get_editor_world().get_path_name().split('.')[0] == MAP
    assert editor.get_game_world() is None, 'Stop PIE before authoring'
    return level, *structure.context()


def material(key):
    name = 'M_CSL_' + key
    path = CONTENT + '/' + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        return asset(path)
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, CONTENT, u.Material, u.MaterialFactoryNew())
    edit = u.MaterialEditingLibrary

    def vector(port, color, y):
        node = setp(edit.create_material_expression(mat, u.MaterialExpressionConstant3Vector, -310, y),
                    constant=u.LinearColor(*color, 1))
        edit.connect_material_property(node, '', port)

    def scalar(port, value, y):
        node = setp(edit.create_material_expression(mat, u.MaterialExpressionConstant, -310, y), r=value)
        edit.connect_material_property(node, '', port)

    if key == 'ShaftGlazing':
        setp(mat, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
             translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        color, metal, rough, emission = (.12, .24, .28), 0, .29, 0
        scalar(u.MaterialProperty.MP_OPACITY, .12, 580)
    elif key == 'Glass':
        setp(mat, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
             translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        color, metal, rough, emission = (.055, .125, .153), 0, .18, .10
        scalar(u.MaterialProperty.MP_OPACITY, .25, 580)
        scalar(u.MaterialProperty.MP_SPECULAR, .79, 470)
    else:
        color, metal, rough, emission = PALETTE[key]
    vector(u.MaterialProperty.MP_BASE_COLOR, color, 0)
    scalar(u.MaterialProperty.MP_METALLIC, metal, 150)
    scalar(u.MaterialProperty.MP_ROUGHNESS, rough, 240)
    if emission:
        vector(u.MaterialProperty.MP_EMISSIVE_COLOR, tuple(v * emission for v in color), 350)
    edit.recompile_material(mat)
    save(mat)
    return mat


def import_meshes(keys=MESHES, mesh_folder=None, destination=CONTENT):
    materials = {k:material(k) for k in (*PALETTE, 'Glass', 'ShaftGlazing')}
    tools = u.AssetToolsHelpers.get_asset_tools()
    mesh_folder = Path(mesh_folder) if mesh_folder is not None else ROOT / 'Saved/Task2Meshes'
    for key in keys:
        name = 'SM_CSL_' + key
        filename = mesh_folder / (name + '.fbx')
        assert filename.is_file(), filename
        ui = setp(u.FbxImportUI(), import_mesh=True, import_materials=False, import_textures=False,
                   import_animations=False, import_as_skeletal=False, mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,
                   automated_import_should_detect_type=False)
        setp(ui.static_mesh_import_data, combine_meshes=False, auto_generate_collision=False,
             one_convex_hull_per_ucx=True, generate_lightmap_u_vs=True)
        task = setp(u.AssetImportTask(), filename=str(filename), destination_path=destination,
                    destination_name=name, automated=True, save=False, replace_existing=True,
                    replace_existing_settings=True, options=ui)
        tools.import_asset_tasks([task])
        mesh = asset(destination + '/' + name)
        for i, slot in enumerate(mesh.get_editor_property('static_materials')):
            mesh.set_material(i, materials[str(slot.material_slot_name)])
        if key == 'CabinFloor':
            dm, outcome = u.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
                mesh,u.DynamicMesh(),u.GeometryScriptCopyMeshFromAssetOptions(),u.GeometryScriptMeshReadLOD())
            assert outcome == u.GeometryScriptOutcomePins.SUCCESS
            opts = setp(u.GeometryScriptCollisionFromMeshOptions(),
                        method=u.GeometryScriptCollisionGenerationMethod.CONVEX_HULLS, simplify_hulls=False)
            u.GeometryScript_Collision.set_static_mesh_collision_from_mesh(dm,mesh,opts)
            hulls = mesh.get_editor_property('body_setup').get_editor_property('agg_geom').get_editor_property('convex_elems')
            assert len(hulls)==1, f'Expected one cabin collision hull, found {len(hulls)}'
        if key in COMPLEX or key == 'ReviewTerminal':
            setp(mesh.get_editor_property('body_setup'), collision_trace_flag=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        if key in SHAFT_PHYSICS_MESHES:
            enable_nanite(mesh)
        save(mesh)
    return {key: str(asset(destination + '/SM_CSL_' + key).get_bounding_box()) for key in keys}


def mesh_for(key):
    return asset(CONTENT + '/SM_CSL_' + key)


def enable_nanite_material_usage(mesh):
    edit = u.MaterialEditingLibrary
    usage = u.MaterialUsage.MATUSAGE_NANITE
    for slot in mesh.get_editor_property('static_materials'):
        mat = slot.get_editor_property('material_interface')
        if isinstance(mat, u.Material) and not edit.has_material_usage(mat, usage):
            edit.set_base_material_usage(mat, usage, True)
            save(mat)


def enable_nanite(mesh):
    subsystem = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    if not subsystem:
        return False
    enable_nanite_material_usage(mesh)
    settings = subsystem.get_nanite_settings(mesh)
    if settings.enabled:
        return False
    settings.set_editor_property('enabled', True)
    subsystem.set_nanite_settings(mesh, settings, True)
    return True


def update_emissive_materials():
    edit = u.MaterialEditingLibrary
    for key in ('Milky', 'CoolGuide', 'WarmGuide'):
        mat = material(key)
        color, _, _, strength = PALETTE[key]
        node = edit.get_material_property_input_node(mat, u.MaterialProperty.MP_EMISSIVE_COLOR)
        assert isinstance(node, u.MaterialExpressionConstant3Vector), key
        value = u.LinearColor(*(channel * strength for channel in color), 1)
        if not node.get_editor_property('constant').equals(value):
            mat.modify()
            node.modify()
            node.set_editor_property('constant', value)
            edit.recompile_material(mat)
            save(mat)


def cut_mesh(component, frame, name, radius):
    path = CONTENT + '/SM_CSL_' + name
    source = component.static_mesh
    if source.get_name() == 'SM_CSL_' + name:
        return source
    dupe = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else u.EditorAssetLibrary.duplicate_loaded_asset(source, path)
    assert dupe, path
    geom = u.GeometryScript_AssetUtils
    dm, result = geom.copy_mesh_from_static_mesh(source, u.DynamicMesh(), u.GeometryScriptCopyMeshFromAssetOptions(),
                                                 u.GeometryScriptMeshReadLOD())
    assert result == u.GeometryScriptOutcomePins.SUCCESS, (name, result)
    cframe = component.get_world_transform()
    xf = u.MathLibrary.make_relative_transform(cframe, frame)
    # Work in centimetres about the lift, avoiding triangles at planetary coordinates.
    xforms = u.GeometryScript_MeshTransforms
    xforms.transform_mesh(dm, xf)
    radius = float(radius)
    polygon = [u.Vector2D(radius*math.cos(i*math.tau/64), radius*math.sin(i*math.tau/64)) for i in range(64)]
    cutter = u.GeometryScript_Primitives.append_simple_extrude_polygon(
        u.DynamicMesh(), u.GeometryScriptPrimitiveOptions(), u.Transform(location=V(0, 0, xf.translation.z - 700)),
        polygon, 1400.0)
    dm = u.GeometryScript_MeshBooleans.apply_mesh_boolean(
        dm, u.Transform(), cutter, u.Transform(), u.GeometryScriptBooleanOperation.SUBTRACT,
        u.GeometryScriptMeshBooleanOptions())
    rigid = u.Transform(location=xf.translation, rotation=xf.rotation.rotator())
    xforms.transform_mesh(dm, u.MathLibrary.invert_transform(rigid))
    xforms.transform_mesh(dm, u.Transform(scale=V(*(1/d for d in xf.scale3d.to_tuple()))))
    _, result = geom.copy_mesh_to_static_mesh(dm, dupe, u.GeometryScriptCopyMeshToAssetOptions(),
                                              u.GeometryScriptMeshWriteLOD())
    assert result == u.GeometryScriptOutcomePins.SUCCESS, (name, result)
    setp(dupe.get_editor_property('body_setup'), collision_trace_flag=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    save(dupe)
    return dupe


def geometry_cuts():
    _, _, actors, _ = context()
    frame = actors['MC_CentralElevator'].get_actor_transform()
    return [cut_mesh(actors[label].static_mesh_component, frame, name, radius).get_name()
            for label, (name, radius) in CUTS.items()]


def place_mesh(sub, actors, planet, frame, key, pos=(0,0,0), collision=False, label=None):
    return structure.mesh_actor(sub, actors, planet, PREFIX + (label or key), mesh_for(key), underground.pose(frame, pos),
                                collision=collision, folder=ACTOR_FOLDER)


def place_observation_shaft(sub, actors, planet, frame):
    responses = u.CollisionResponseType
    for key, label in SHAFT_MESHES.items():
        actor = place_mesh(sub, actors, planet, frame, key, collision=key not in (*SHAFT_VIEW_MESHES, 'T3_Interior'),
                           label=label.removeprefix(PREFIX))
        component = actor.static_mesh_component
        if key == 'T3_CameraGuard':
            component.set_collision_enabled(u.CollisionEnabled.QUERY_ONLY)
            component.set_collision_response_to_all_channels(responses.ECR_IGNORE)
            component.set_collision_response_to_channel(CAMERA, responses.ECR_BLOCK)
            component.set_visibility(False, False)
            component.set_hidden_in_game(True, False)
        elif key != 'T3_HubPortal':
            component.set_collision_response_to_channel(CAMERA, responses.ECR_IGNORE)
            if key in SHAFT_PHYSICS_MESHES:
                component.set_collision_enabled(u.CollisionEnabled.QUERY_ONLY)
                component.set_collision_response_to_channel(VISIBILITY, responses.ECR_BLOCK)
                component.set_collision_response_to_channel(u.CollisionChannel.ECC_PAWN, responses.ECR_BLOCK)
                if key == 'T3_Liner':
                    component.set_visibility(False, False)
                    component.set_cast_shadow(False)
        if key == 'T3_Glazing':
            component.set_cast_shadow(False)
        setp(component, can_ever_affect_navigation=False)


def rebuild_hub_enclosure(actors, mesh_folder):
    keys = ('T3_Shroud', 'T3_Interior', 'T3_HubPortal')
    import_meshes(keys, mesh_folder)
    for key in keys:
        component = actors[SHAFT_MESHES[key]].static_mesh_component
        component.modify()
        component.set_static_mesh(mesh_for(key))
    for key in ('T3_Shroud', 'T3_Interior'):
        assert actors[SHAFT_MESHES[key]].static_mesh_component.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
    assert actors[SHAFT_MESHES['T3_HubPortal']].static_mesh_component.get_collision_response_to_channel(
        u.CollisionChannel.ECC_PAWN) == u.CollisionResponseType.ECR_BLOCK


def set_cabin_light(light):
    light.modify()
    light.set_intensity(CABIN_LIGHT_INTENSITY)
    light.set_attenuation_radius(325)
    light.set_specular_scale(.35)
    light.set_cast_shadows(False)


def configure_shaft_lighting(sub, actors, planet, lift):
    frame = lift.get_actor_transform()
    top = lift.get_editor_property('upper_offset').z
    for key in SHAFT_PHYSICS_MESHES:
        mesh = mesh_for(key)
        if enable_nanite(mesh):
            save(mesh)
    for label in ('T3_Interior', 'T3_CameraGuard', 'HubCollar', 'HubFrame'):
        component = actors[PREFIX + label].static_mesh_component
        component.modify()
        component.set_cast_shadow(False)
    # Channel 1 keeps the wash on shaft surfaces as the car passes each fixture.
    for label in ('T3_Shroud', 'T3_Closures', 'T3_Interior', 'HubFrame', 'T3_Glazing'):
        component = actors[PREFIX + label].static_mesh_component
        component.modify()
        channels = component.get_editor_property('lighting_channels')
        channels.set_editor_property('channel1', True)
        component.set_editor_property('lighting_channels', channels)

    cabin_lights = {light.get_name(): light for light in lift.get_components_by_class(u.PointLightComponent)}
    for index in range(2):
        set_cabin_light(cabin_lights[f'CSLCabinLight{index}'])

    active_wash = set()
    for index, (height, yaw, strength) in enumerate(SHAFT_WASH):
        angle = math.radians(yaw)
        pos = (268 * math.cos(angle), 268 * math.sin(angle), height)
        label = PREFIX + f'T3_Wash{index:02d}'
        active_wash.add(label)
        color = (.73, .89, 1) if index % 2 == 0 else (1, .80, .57)
        actor = guide_light(sub, actors, planet, label, frame, pos, strength, 325, color)
        actor.set_folder_path(STATION_FOLDER)
        light = actor.point_light_component
        light.set_lighting_channels(False, True, False)
        light.set_specular_scale(.22)
    for label, actor in list(actors.items()):
        if label.startswith(PREFIX + 'ShaftLamp') or (
                label.startswith(PREFIX + 'T3_Wash') and label not in active_wash):
            assert sub.destroy_actor(actor), label

    for station, x, y, height, strength, radius, color in (
            ('Surface', 355, 276, top + 411, 160, 485, (.77, .87, 1)),
            ('Hub', 510, 390, 475, 200, 560, (.72, .85, 1))):
        for index in range(4):
            pos = (x if index % 2 == 0 else -x, -y if index < 2 else y, height)
            guide_light(sub, actors, planet, PREFIX + f'{station}Wash{index}', frame, pos,
                        strength, radius, color).set_folder_path(STATION_FOLDER)
    update_emissive_materials()


def configure_cavern_lighting(sub, actors, planet, frame):
    for row, z in enumerate((1215, 1625, 2050, 2460)):
        for index, yaw in enumerate((11, 101, 191, 281)):
            angle = math.radians(yaw)
            pos = (628 * math.cos(angle), 628 * math.sin(angle), z - 36)
            tint = (1., .77, .56) if (row + index) % 3 != 1 else (.75, .87, 1.)
            label = PREFIX + f'T3_CavernLamp_{row}_{index}'
            actor = guide_light(sub, actors, planet, label, frame, pos, 280, 540, tint)
            actor.set_folder_path(STATION_FOLDER)
            light = actor.point_light_component
            light.set_source_radius(38)
            light.set_specular_scale(.12)
            light.set_indirect_lighting_intensity(0)
            light.set_volumetric_scattering_intensity(0)


def finish_shaft():
    level, sub, actors, planet = context()
    lift = actors['MC_CentralElevator']
    place_observation_shaft(sub, actors, planet, lift.get_actor_transform())
    configure_shaft_lighting(sub, actors, planet, lift)
    configure_cavern_lighting(sub, actors, planet, lift.get_actor_transform())
    assert level.save_current_level()
    return {'shaft_wash_count': len(SHAFT_WASH), 'cabin_intensity': CABIN_LIGHT_INTENSITY}


def add_mesh(parts, name, parent, key, pos, scale=(1,1,1), yaw=0):
    part = parts.add(name, parent, pos, tuple(v*100 for v in scale), None, mesh=mesh_for(key), yaw=yaw)
    part.set_cast_shadow(key not in ('CabinWall', 'LeafLeft', 'LeafRight'))
    return part


def add_blocker(parts, name, parent, pos, size, yaw=0, camera=True, visibility=False):
    cube = asset('/Engine/BasicShapes/Cube')
    part = parts.add(name, parent, pos, size, None, mesh=cube, yaw=yaw, solid=True)
    part.set_visibility(False, False)
    part.set_cast_shadow(False)
    part.set_collision_response_to_channel(VISIBILITY, u.CollisionResponseType.ECR_BLOCK if visibility else u.CollisionResponseType.ECR_IGNORE)
    if not camera:
        part.set_collision_response_to_channel(CAMERA, u.CollisionResponseType.ECR_IGNORE)
    return part


def clear_old_components(lift):
    system = u.get_engine_subsystem(u.SubobjectDataSubsystem)
    lib = u.SubobjectDataBlueprintFunctionLibrary
    handles = system.k2_gather_subobject_data_for_instance(lift)
    removed = []
    for handle in handles:
        obj = lib.get_associated_object(lib.get_data(handle))
        if isinstance(obj, u.StaticMeshComponent) and obj != lift.cabin_floor and not obj.get_name().startswith('CSL'):
            removed.append(handle)
    if removed:
        assert system.delete_subobjects(handles[0], removed) == len(removed), len(removed)


def cabin_light(parts, name, parent, pos):
    handles = parts.system.k2_gather_subobject_data_for_instance(parts.actor)
    handle = next(h for h in handles if parts.lib.get_associated_object(parts.lib.get_data(h)) == parent)
    light = parts.parts.get(name)
    if light is None:
        new, error = parts.system.add_new_subobject(u.AddNewSubobjectParams(parent_handle=handle, new_class=u.PointLightComponent))
        assert parts.lib.is_handle_valid(new), error
        assert parts.system.rename_subobject(new, name), name
        light = parts.lib.get_associated_object(parts.lib.get_data(new))
    light.set_mobility(u.ComponentMobility.MOVABLE)
    light.set_relative_location(V(*pos),False,False)
    light.set_light_color(u.LinearColor(.78,.88,1,1))
    set_cabin_light(light)


def configure_cabin(lift):
    clear_old_components(lift)
    f = lift.cabin_floor
    f.set_static_mesh(mesh_for('CabinFloor'))
    f.set_editor_property('override_materials', [])
    f.set_relative_location(V(0,0,0),False,False)
    f.set_relative_scale3d(V(1,1,1))
    parts = MeshParts(lift)
    parent = lift.cabin
    add_mesh(parts, 'CSLCabinLining', parent, 'CabinLining', (0,0,0))
    add_blocker(parts,'CSLCeiling',parent,(0,0,397),(461,478,34),camera=True,visibility=True)
    for yaw in range(60,301,30):
        angle = math.radians(yaw)
        x,y = 243*math.cos(angle),243*math.sin(angle)
        add_mesh(parts,f'CSLWall{yaw}',parent,'CabinWall',(x,y,0),yaw=yaw)
        add_blocker(parts,f'CSLWallCollision{yaw}',parent,(x+4*math.cos(angle),y+4*math.sin(angle),207),
                    (8,131,414),yaw=yaw)
    shell = material('Graphite')
    trim = material('Alloy')
    for side, tag in ((-1, 'Left'), (1, 'Right')):
        for key in ('CSLChamfer', 'CSLChamferCollision', 'CSLJamb'):
            old = parts.parts.get(key + tag)
            if old:
                old.set_static_mesh(None)
                old.set_collision_profile_name('NoCollision')
        for x, skin in ((208, 'Inner'), (252, 'Outer')):
            parts.add('CSLCabinPocket' + tag + skin, parent, (x, side * 124, 155), (7, 92, 310),
                      shell if skin == 'Outer' else trim, solid=True)
        parts.add('CSLCabinPocket' + tag + 'End', parent, (230, side * 170, 155), (50, 7, 310),
                  shell, solid=True)
        parts.add('CSLCabinReturn' + tag, parent, (194, side * 174, 202), (39, 9, 404),
                  trim, yaw=-side * 19, solid=True)
        parts.add('CSLCabinFace' + tag, parent, (203, side * 83, 157), (4, 7, 296), material('Orange'))
    parts.add('CSLCOPBackplate', parent, (-239, 0, 147), (8, 100, 54), shell)
    parts.add('CSLCabinDoorHeader', parent, (230, 0, 345), (49, 337, 79), trim, solid=True)
    add_blocker(parts,'CSLCabinLintel',parent,(230,0,346),(49,337,74),visibility=True)
    for index, x in enumerate((-121,121)):
        cabin_light(parts,f'CSLCabinLight{index}',parent,(x,0,353))
    return parts


def configure_doors(lift, parts, top):
    handles = parts.system.k2_gather_subobject_data_for_instance(lift)
    obsolete = []
    for handle in handles:
        obj = parts.lib.get_associated_object(parts.lib.get_data(handle))
        if isinstance(obj, u.StaticMeshComponent) and obj.component_has_tag('ElevatorSection'):
            obsolete.append(handle)
    if obsolete:
        assert parts.system.delete_subobjects(handles[0], obsolete) == len(obsolete)

    for prefix, left, right, x, z in (
            ('Cabin', lift.cabin_left, lift.cabin_right, 230, 0),
            ('Lower', lift.lower_left, lift.lower_right, 282, 0),
            ('Upper', lift.upper_left, lift.upper_right, 282, top)):
        for side, leaf, tag in ((-1, left, 'Left'), (1, right, 'Right')):
            leaf.set_relative_location(V(x, side * 40.5, z), False, False)
            base = 'CSL' + prefix + 'Leaf'
            add_mesh(parts, base + tag, leaf, 'Leaf' + tag, (0, 0, 0))
            add_blocker(parts, base + 'Collision' + tag, leaf, (0, 0, 152.5),
                        (16, 81, 305), visibility=True)
    setp(lift, door_travel=V(0, 84, 0), threshold_center=V(260, 0, 152.5),
         threshold_half_extent=V(48, 78, 152.5), cabin_half_extent=V(209, 171, 190),
         cabin_camera_arm_limit=265., boarding_seconds=3., lower_stop_label='B0', upper_stop_label='M3')
    structure.requirements(lift,['Mars_Power'])


def panel_text_material():
    path = CONTENT + '/M_CSL_PanelText'
    if u.EditorAssetLibrary.does_asset_exist(path):
        return asset(path)

    # Reuse the engine font's distance-field mask and page handling.
    text = u.EditorAssetLibrary.duplicate_asset('/Engine/EngineMaterials/DefaultTextMaterialOpaque', path)
    assert text, path
    edit = u.MaterialEditingLibrary
    color = edit.get_material_property_input_node(text, u.MaterialProperty.MP_BASE_COLOR)
    output = edit.get_material_property_input_node_output_name(text, u.MaterialProperty.MP_BASE_COLOR)
    assert color
    glow = setp(edit.create_material_expression(text, u.MaterialExpressionMultiply, -240, -200), const_b=1.65)
    assert edit.connect_material_expressions(color, output, glow, 'A')
    assert edit.connect_material_property(glow, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    text.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    edit.recompile_material(text)
    save(text)
    return text


def configure_button_text(button, cabin):
    text_material = panel_text_material()
    for text, z, size in ((button.panel_text, 4 if cabin else 15, 14),
                          (button.call_light, -8 if cabin else -19, 8)):
        text.modify()
        text.set_text_material(text_material)
        text.set_relative_location(V(15.2, 0, z), False, False)
        text.set_world_size(size)
    button.panel_text.set_text('B0' if button.get_editor_property('stop') == 0 else 'M3')
    button.call_light.set_text('')


def mount_button(button, lift, frame, pos, stop, cabin=False):
    button.modify()
    setp(button, elevator=lift, stop=stop, cabin_button=cabin,
         display_name=('B0 地下大厅' if stop == 0 else 'M3 地表') if cabin else
                      ('B0 地下大厅外呼' if stop == 0 else 'M3 地表外呼'),
         button_legend='B0' if stop == 0 else 'M3')
    if cabin:
        rules = (u.AttachmentRule.KEEP_WORLD,) * 3
        assert button.attach_to_component(lift.cabin,'',*rules,False)
    button.set_actor_transform(underground.pose(frame, pos), False, True)
    parts = MeshParts(button)
    # The native root remains the ordinary Visibility interaction target.
    for component in button.get_components_by_class(u.StaticMeshComponent):
        if component != button.mesh and not component.get_name().startswith('CSL'):
            component.set_visibility(False, False)
            component.set_collision_profile_name('NoCollision')
            component.set_static_mesh(None)
    root = button.mesh
    root.set_relative_scale3d(V(1,1,1))
    root.set_static_mesh(mesh_for('COPButton' if cabin else 'ConsoleUp' if stop == 0 else 'Console'))
    root.set_editor_property('override_materials',[])
    root.set_collision_enabled(u.CollisionEnabled.QUERY_ONLY)
    root.set_collision_response_to_all_channels(u.CollisionResponseType.ECR_IGNORE)
    root.set_collision_response_to_channel(VISIBILITY,u.CollisionResponseType.ECR_BLOCK)
    # GeometryScript collision is inappropriate for a movable console mesh with many small parts.
    hitbox = add_blocker(parts, 'CSLConsoleHit', root, (2, 0, 0),
                         (26, 40, 38) if cabin else (26, 45, 67), camera=False, visibility=True)
    hitbox.set_collision_enabled(u.CollisionEnabled.QUERY_ONLY)
    hitbox.set_collision_response_to_all_channels(u.CollisionResponseType.ECR_IGNORE)
    hitbox.set_collision_response_to_channel(VISIBILITY,u.CollisionResponseType.ECR_BLOCK)
    configure_button_text(button, cabin)


def configure_buttons(sub, actors, lift, frame, top):
    mount_button(actors['MC_Station_Elevator'], lift, frame, (382, -155, top + 123), 1)
    mount_button(actors['MC_Hub_Elevator'], lift, frame, (339, -152, 123), 0)
    lower_label = 'MC_CentralElevator_CabinB0'
    upper_label = 'MC_CentralElevator_CabinM3'
    lower = actors.get(lower_label) or actors.get('MC_CentralElevator_CabinButton')
    assert lower, 'Missing existing cabin control'
    lower.set_actor_label(lower_label)
    upper = actors.get(upper_label)
    if not upper:
        upper = sub.spawn_actor_from_class(u.JTSPhysicalElevatorButton, lower.get_actor_location())
        upper.set_actor_label(upper_label)
        upper.set_folder_path(lower.get_folder_path())
    mount_button(lower, lift, frame, (-233, 25, 147), 0, cabin=True)
    mount_button(upper, lift, frame, (-233, -25, 147), 1, cabin=True)


def configure_headhouse():
    level, sub, actors, planet = context()
    lift = actors['MC_CentralElevator']
    frame = lift.get_actor_transform()
    top = lift.get_editor_property('upper_offset').z
    assert abs(top - 2800) < 5
    lift.modify()
    parts = configure_cabin(lift)
    configure_doors(lift, parts, top)
    for label,(key,_) in CUTS.items():
        component = actors[label].static_mesh_component
        component.modify()
        component.set_static_mesh(mesh_for(key))

    # Two floors use the same aperture. The threshold and roof collars overlap the liner.
    place_mesh(sub,actors,planet,frame,'Apron',(0,0,top),True,'SurfaceCollar')
    place_mesh(sub,actors,planet,frame,'Threshold',(0,0,top),True,'SurfaceThreshold')
    place_mesh(sub,actors,planet,frame,'Apron',(0,0,.65),True,'HubCollar')
    place_mesh(sub,actors,planet,frame,'Headhouse',(0,0,top),True)
    place_observation_shaft(sub, actors, planet, frame)
    configure_shaft_lighting(sub, actors, planet, lift)
    configure_cavern_lighting(sub, actors, planet, frame)
    for key,z in (('Standby',top),('HubStandby',0)):
        place_mesh(sub,actors,planet,frame,key,(0,0,z))
    powered = []
    for key,z in (('Powered',top),('HubPowered',0)):
        actor = place_mesh(sub,actors,planet,frame,key,(0,0,z))
        actor.static_mesh_component.set_editor_property('component_tags',['FacilityPowerVisual'])
        actor.static_mesh_component.set_visibility(False,False)
        actor.set_actor_hidden_in_game(True)
        powered.append(actor)

    station_access = actors['MC_R_EcologyEntranceDoor']
    retired = [a for label,a in actors.items()
               if label in RETIRED or label.startswith(('MC_R_DomeLift_', 'MC_R_LiftRoom_'))]
    assert station_access not in retired
    power = actors['MC_Power']
    power.modify()
    current = [a for a in power.get_editor_property('powered_actors') if a and a not in retired and a not in powered]
    setp(power, powered_actors=current + powered)
    for a in retired:
        assert sub.destroy_actor(a), a.get_actor_label()
    basis = actors['MC_R_Lift_Housing']
    assert basis.static_mesh_component.set_static_mesh(None) or basis.static_mesh_component.static_mesh is None
    basis.static_mesh_component.set_collision_profile_name('NoCollision')
    basis.set_actor_enable_collision(False)

    configure_buttons(sub, actors, lift, frame, top)
    zone = actors['MC_CentralElevator_Zone']
    zone.bounds.set_box_extent(V(288,275,zone.bounds.get_unscaled_box_extent().z))
    for label,z in (('MC_Station_Arrival',top),('MC_Hub_Arrival',0)):
        a=actors[label]
        a.set_actor_location(frame.transform_location(V(395,0,z+112)),False,True)
    debug=actors['Space_DebugTravel']
    entries=list(debug.get_editor_property('stage_shortcuts'))
    for entry in entries:
        if str(entry.id)=='MarsRepairCombiner':
            entry.set_editor_property('facility_flags',[n for n in entry.facility_flags if str(n)!='Mars_LiftDoor_Opened'])
    debug.set_editor_property('stage_shortcuts',entries)
    reveal = actors['MC_R_Flow_PowerReveal']
    reveal_frame = reveal.get_actor_transform()
    def reveal_local(pos):
        return reveal_frame.inverse_transform_location(frame.transform_location(V(*pos)))
    setp(reveal,camera_start=reveal_local((1050,-1010,top+465)),
         camera_end=reveal_local((870,-665,top+401)),focus=reveal_local((0,0,top+242)))
    assert level.save_current_level()
    return {'removed':[label for label,a in actors.items() if a in retired],
            'power':[str(req.id) for req in lift.conditions.requirements], 'cabin_camera_cm':265}


def close_for_build():
    level, _, _, _ = context()
    assert level.save_current_level()
    def close(_):
        u.unregister_slate_post_tick_callback(handle)
        u.SystemLibrary.quit_editor()
    handle=u.register_slate_post_tick_callback(close)
    return True


def run(action, mesh_folder=None):
    return {'import':lambda: import_meshes((*MESHES, *SHAFT_MESHES), mesh_folder),
            'refresh':lambda: import_meshes(('CabinFloor','Apron','CabinLining','Headhouse',*SHAFT_MESHES), mesh_folder),
            'import_shaft':lambda: import_meshes(SHAFT_MESHES, mesh_folder), 'finish_shaft':finish_shaft,
            'cuts':geometry_cuts, 'build':configure_headhouse, 'close':close_for_build,
            'save':lambda: context()[0].save_current_level()}[action]()
