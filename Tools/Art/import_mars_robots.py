"""Import the staged Mars skins. Fail if a joint changed sides or lost its parent."""
import json
from pathlib import Path
import unreal as u

root = Path(__file__).resolve().parents[2]
src = root / 'Saved/RobotSwap'
rigs = root / 'SourceArt/MarsSystem/Mars/Tripo/Tripo_2K/Mars_Robots_Rigged'
dest = '/Game/Space/Planets/MarsSystem/Mars/Creatures/Robots'
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ml = u.MaterialEditingLibrary
world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()


def task(file, folder):
    t = u.AssetImportTask()
    t.set_editor_properties(dict(filename=str(file), destination_name=file.stem, destination_path=folder,
                                 automated=True, replace_existing=True, replace_existing_settings=True, save=False))
    return t


def material(name, strength):
    path = dest + '/M_' + name
    mat = lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        'M_' + name, dest, u.Material, u.MaterialFactoryNew())
    ml.delete_all_material_expressions(mat)
    mat.set_editor_properties(dict(two_sided=True, used_with_skeletal_mesh=True))
    prop = u.MaterialProperty
    for i, suffix in enumerate(('Base', 'MR', 'Normal', 'Glow')):
        texture = lib.load_asset(dest + '/Textures/T_' + name + '_' + suffix)
        assert texture
        typ = {'Normal': 'NORMAL', 'MR': 'MASKS'}.get(suffix, 'COLOR')
        compression = {'Normal': 'NORMALMAP', 'MR': 'MASKS'}.get(suffix, 'DEFAULT')
        texture.set_editor_properties(dict(compression_settings=getattr(u.TextureCompressionSettings, 'TC_' + compression),
                                            srgb=typ == 'COLOR', flip_green_channel=suffix == 'Normal'))
        assert lib.save_loaded_asset(texture, False)
        sample = ml.create_material_expression(mat, u.MaterialExpressionTextureSample, -700, i*260)
        sample.set_editor_properties(dict(texture=texture, sampler_type=getattr(u.MaterialSamplerType, 'SAMPLERTYPE_' + typ)))
        if suffix == 'MR':
            assert ml.connect_material_property(sample, 'B', prop.MP_METALLIC)
            assert ml.connect_material_property(sample, 'G', prop.MP_ROUGHNESS)
        elif suffix == 'Base':
            assert ml.connect_material_property(sample, 'RGB', prop.MP_BASE_COLOR)
        elif suffix == 'Glow':
            mul = ml.create_material_expression(mat, u.MaterialExpressionMultiply, -300, i*260)
            mul.set_editor_property('const_b', strength)
            assert ml.connect_material_expressions(sample, 'RGB', mul, 'A')
            assert ml.connect_material_property(mul, '', prop.MP_EMISSIVE_COLOR)
        elif name.endswith('_Armor'):
            scale = ml.create_material_expression(mat, u.MaterialExpressionConstant3Vector, -520, i*260+155)
            scale.set_editor_property('constant', u.LinearColor(.85, .85, 1))
            mul = ml.create_material_expression(mat, u.MaterialExpressionMultiply, -300, i*260)
            assert ml.connect_material_expressions(sample, 'RGB', mul, 'A')
            assert ml.connect_material_expressions(scale, '', mul, 'B')
            assert ml.connect_material_property(mul, '', prop.MP_NORMAL)
        else:
            assert ml.connect_material_property(sample, 'RGB', prop.MP_NORMAL)
    ml.recompile_material(mat)
    assert lib.save_loaded_asset(mat, False)
    return mat


def import_rig(key, spec):
    t = task(src / ('SK_' + key + '.fbx'), dest)
    opt = u.FbxImportUI()
    opt.set_editor_properties(dict(automated_import_should_detect_type=False, import_as_skeletal=True, import_mesh=True,
                                   import_animations=False, import_materials=False, import_textures=False,
                                   create_physics_asset=False, mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH))
    opt.skeletal_mesh_import_data.set_editor_properties(dict(
        convert_scene=True, convert_scene_unit=True, force_front_x_axis=False, update_skeleton_reference_pose=True,
        normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS))
    t.options = opt
    tools.import_asset_tasks([t])
    sk = next(m for m in t.get_objects() if isinstance(m, u.SkeletalMesh))
    rp = sk.skeleton.get_reference_pose()
    bones = {str(b) for b in rp.get_bone_names()}
    assert bones == set(spec['parents']), (key, bones ^ set(spec['parents']))
    component = u.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(sk)
    for name, xyz in spec['pivots_mm'].items():
        position = rp.get_ref_bone_pose(name, u.AnimPoseSpaces.WORLD).translation
        assert (position - u.Vector(*xyz)/10).length() < .02, (name, position, xyz)
        if spec['parents'][name]:
            assert str(component.get_parent_bone(name)) == spec['parents'][name], name
    assert len(sk.materials) == 2
    slots = list(sk.materials)
    for slot in slots:
        slot.material_interface = material(str(slot.material_slot_name), spec['emission'])
    sk.materials = slots
    assert lib.save_loaded_asset(sk.skeleton, False)
    assert lib.save_loaded_asset(sk, False)
    u.log('ROBOT_SKIN %s bones=%d %s' % (key, len(bones), sk.get_bounds()))


prev = u.SystemLibrary.get_console_variable_int_value('Interchange.FeatureFlags.Import.FBX')
u.SystemLibrary.execute_console_command(world, 'Interchange.FeatureFlags.Import.FBX 0')
try:
    specs = json.loads((rigs / 'rig_manifest.json').read_text('utf8'))['models']
    textures = [task(p, dest + '/Textures') for p in src.glob('T_Mars_Robot_*') if p.suffix in ('.png', '.jpg')]
    assert len(textures) == 24
    tools.import_asset_tasks(textures)
    for key, spec in specs.items():
        spec['emission'] = {'Light_Cyan': .98, 'Medium_Amber': 1.14, 'Heavy_Crimson': 1.13}[key]
        import_rig(key, spec)
finally:
    u.SystemLibrary.execute_console_command(world, 'Interchange.FeatureFlags.Import.FBX ' + str(prev))

