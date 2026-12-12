"""Import the B3 Blender exports and author Unreal-only surface responses."""

import math
from pathlib import Path
import random
import struct
import wave

import unreal as u


ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / 'SourceArt/MarsSystem/Mars/B3'
AUDIO = ART / 'Audio'
AUDIO.mkdir(parents=True, exist_ok=True)
DEST = '/Game/Space/Planets/MarsSystem/Mars/B3'
ASSETS = u.EditorAssetLibrary
TOOLS = u.AssetToolsHelpers.get_asset_tools()
MATERIALS = u.MaterialEditingLibrary
COLORS = {
    'M_B3_IceIntact': ((.064, .23, .34), (0,0,0), .31),
    'M_B3_IceLightCrack': ((.16, .33, .44), (0,0,0), .42),
    'M_B3_IceDeepCrack': ((.013, .066, .096), (0,0,0), .47),
    'M_B3_IceWhiteSeam': ((.66,.86,.95), (0,0,0), .2),
    'M_B3_IceWetSeam': ((.002,.010,.016), (0,0,0), .2),
    'M_B3_Water': ((.024, .13, .20), (0,0,0), .22),
    'M_B3_CryoMist': ((.10,.69,.88), (0,0,0), .2),
    'M_B3_WellGuide': ((.08,.80,.62), (0,0,0), .2),
    'M_B3_Lens': ((.055, .076, .090), (.06, .42, .72), .33),
    'M_B3_Jaw': ((.11, .20, .23), (0, 0, 0), .64),
    'M_B3_Glass': ((.020, .16, .24), (.006, .024, .04), .26),
}
PROCEDURAL_SURFACES = {'M_B3_Water','M_B3_CryoMist','M_B3_WellGuide'} | {
    name for name in COLORS if name.startswith('M_B3_Ice')
}


def create_material(name, base, emissive, roughness):
    asset = ASSETS.load_asset(f'{DEST}/{name}') if ASSETS.does_asset_exist(f'{DEST}/{name}') else None
    refresh = globals().get('B3_REFRESH_SURFACES', False)
    if asset and not (refresh and name in PROCEDURAL_SURFACES and (refresh is True or name in refresh)) and (
        name != 'M_B3_Jaw' or 'JawOpen' in MATERIALS.get_scalar_parameter_names(asset)):
        return asset
    if asset:
        MATERIALS.delete_all_material_expressions(asset)
    else:
        asset = TOOLS.create_asset(name, DEST, u.Material, u.MaterialFactoryNew())
    translucent = name in ('M_B3_Water', 'M_B3_Glass')
    if name in PROCEDURAL_SURFACES:
        build_ice_and_water(asset, name, base)
    elif translucent:
        asset.set_editor_property('blend_mode', u.BlendMode.BLEND_TRANSLUCENT)
        asset.set_editor_property('two_sided', True)
        asset.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
        opacity = MATERIALS.create_material_expression(asset, u.MaterialExpressionConstant, -450, 300)
        opacity.set_editor_property('r', .25 if name == 'M_B3_Water' else .20)
        MATERIALS.connect_material_property(opacity, '', u.MaterialProperty.MP_OPACITY)
        tint = MATERIALS.create_material_expression(asset, u.MaterialExpressionConstant3Vector, -450, 150)
        tint.set_editor_property('constant', u.LinearColor(*base,1))
        MATERIALS.connect_material_property(tint, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        color = MATERIALS.create_material_expression(asset, u.MaterialExpressionConstant3Vector, -500, 0)
        color.set_editor_property('constant', u.LinearColor(*base,1))
        MATERIALS.connect_material_property(color, '', u.MaterialProperty.MP_BASE_COLOR)
        rough = MATERIALS.create_material_expression(asset, u.MaterialExpressionConstant, -450, 140)
        rough.set_editor_property('r', roughness)
        MATERIALS.connect_material_property(rough, '', u.MaterialProperty.MP_ROUGHNESS)
        glow = MATERIALS.create_material_expression(asset, u.MaterialExpressionVectorParameter, -450, 240)
        glow.set_editor_property('parameter_name', 'StatusGlow')
        glow.set_editor_property('default_value', u.LinearColor(*emissive,1))
        MATERIALS.connect_material_property(glow, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    if name == 'M_B3_Jaw':
        add_jaw_motion(asset)
    MATERIALS.recompile_material(asset)
    ASSETS.save_loaded_asset(asset)
    return asset


def build_ice_and_water(asset, name, base):
    is_water = name == 'M_B3_Water'
    is_mist = name == 'M_B3_CryoMist'
    asset.set_editor_properties(dict(two_sided=True, shading_model=u.MaterialShadingModel.MSM_UNLIT,
        blend_mode=u.BlendMode.BLEND_TRANSLUCENT if is_water or is_mist else u.BlendMode.BLEND_OPAQUE))

    def node(kind, x, y, **properties):
        result = MATERIALS.create_material_expression(asset, kind, x, y)
        result.set_editor_properties(properties)
        return result

    def connect(source, target, name):
        assert MATERIALS.connect_material_expressions(source, '', target, name), name

    def hlsl(description, code, sources, output):
        inputs = []
        for label, _ in sources:
            entry = u.CustomInput()
            entry.set_editor_property('input_name',label)
            inputs.append(entry)
        result = node(u.MaterialExpressionCustom, -250, 30, description=description, code=code,
                      inputs=inputs, output_type=output)
        for label, source in sources:
            connect(source, result, label)
        return result

    def output(expr, prop):
        assert MATERIALS.connect_material_property(expr, '', prop)

    color = node(u.MaterialExpressionConstant3Vector, -720, 20, constant=u.LinearColor(*base,1))
    if name in ('M_B3_IceWhiteSeam','M_B3_IceWetSeam','M_B3_WellGuide'):
        output(color,u.MaterialProperty.MP_EMISSIVE_COLOR)
        return
    uv = node(u.MaterialExpressionTextureCoordinate,-720,120)
    if is_water:
        time = node(u.MaterialExpressionTime,-720,220)
        view = node(u.MaterialExpressionCameraVectorWS, -900, 320)
        tangent_view = node(u.MaterialExpressionTransform, -720, 320,
            transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
            transform_type=u.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
        connect(view, tangent_view, MATERIALS.get_material_expression_input_names(tangent_view)[0])
        scene_depth = node(u.MaterialExpressionSceneDepth, -720, 420)
        surface_depth = node(u.MaterialExpressionPixelDepth, -720, 520)
        optical = hlsl('Wave normals and blue depth attenuation', '''
            float2 p = UV * 8.0;
            float a = p.x*3.3 + 1.1*sin(p.y*2.6+Clock*.92) - Clock*1.8;
            float b = p.y*5.4 + p.x*.7 + 1.6*sin(p.x*1.8-Clock*.8) + Clock*1.2;
            float3 normal = normalize(float3(.085*cos(a)+.024*cos(b), .03*cos(a)+.073*cos(b), 1.0));
            float grazing = pow(1.0-saturate(abs(dot(normal, normalize(View)))), 3.4);
            float thickness = max(0.0, Behind - Surface);
            float attenuation = 1.0 - exp(-thickness / 90.0);
            float capillary = sin(p.x*23.0+p.y*18.0+sin(b)*1.5-Clock*2.1);
            float shimmer = pow(saturate(.5+.24*sin(a)+.19*sin(b)+.07*capillary),5.0);
            float3 deepBlue = Tint * float3(.34,.31,.53);
            float3 tint = lerp(Tint*.62, deepBlue, attenuation);
            tint += float3(.022,.074,.111) * (shimmer*.45 + grazing*.20);
            return float4(tint, saturate(.27 + .74*attenuation + .08*grazing));
            ''', [('Tint',color),('UV',uv),('Clock',time),('View',tangent_view),
                  ('Behind',scene_depth),('Surface',surface_depth)], u.CustomMaterialOutputType.CMOT_FLOAT4)
        glow = node(u.MaterialExpressionComponentMask,-30,20,r=True,g=True,b=True,a=False)
        coverage = node(u.MaterialExpressionComponentMask,-30,170,r=False,g=False,b=False,a=True)
        connect(optical, glow, MATERIALS.get_material_expression_input_names(glow)[0])
        connect(optical, coverage, MATERIALS.get_material_expression_input_names(coverage)[0])
        output(glow,u.MaterialProperty.MP_EMISSIVE_COLOR)
        output(coverage,u.MaterialProperty.MP_OPACITY)
    elif is_mist:
        fresnel = node(u.MaterialExpressionFresnel,-720,220,exponent=1.65,base_reflect_fraction=0.)
        density = hlsl('Soft vapor edges', '''
            float noise = sin(UV.x*56. + 2.*sin(UV.y*32.))*sin(UV.y*47.);
            return (1.-Edge)*(.14+.09*noise);
            ''', [('UV',uv),('Edge',fresnel)],u.CustomMaterialOutputType.CMOT_FLOAT1)
        output(density,u.MaterialProperty.MP_OPACITY)
        output(color,u.MaterialProperty.MP_EMISSIVE_COLOR)
        MATERIALS.set_material_usage(asset,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    else:
        color_pattern = hlsl('Thin ice bloom and frozen striations', '''
            float grain = sin(UV.x*57.+1.3*cos(UV.y*23.))*sin(UV.y*52.+sin(UV.x*19.));
            float clouds = sin(UV.x*3.7+sin(UV.y*4.1))*cos(UV.y*3.9-sin(UV.x*2.8));
            float ridges = pow(saturate(.5+.5*sin(UV.x*16.+UV.y*13.+2.0*clouds)),12.0);
            return Tint*(.80+.06*grain+.15*clouds+.15*ridges);
            ''', [('Tint',color),('UV',uv)],u.CustomMaterialOutputType.CMOT_FLOAT3)
        output(color_pattern,u.MaterialProperty.MP_EMISSIVE_COLOR)


def add_jaw_motion(asset):
    def expression(kind, x, y, **properties):
        node = MATERIALS.create_material_expression(asset, kind, x, y)
        node.set_editor_properties(properties)
        return node

    def link(source, target, name):
        inputs = MATERIALS.get_material_expression_input_names(target)
        if name == 'Input':
            name = inputs[0]
        assert MATERIALS.connect_material_expressions(source, '', target, name), (name, inputs)

    position = expression(u.MaterialExpressionWorldPosition, -980, 480)
    local = expression(u.MaterialExpressionTransformPosition, -760, 480,
                       transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                       transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    link(position, local, 'Input')
    state = expression(u.MaterialExpressionScalarParameter, -760, 630, parameter_name='JawOpen')
    inputs = [u.CustomInput(), u.CustomInput()]
    for custom_input, label in zip(inputs, ('Local', 'Open')):
        custom_input.set_editor_property('input_name', label)
    rotation = expression(u.MaterialExpressionCustom, -500, 480, output_type=u.CustomMaterialOutputType.CMOT_FLOAT3,
        description='Icegill lower jaw displacement',
        inputs=inputs,
        code='''float3 hinge = float3(77, 0, -6);
float3 p = Local - hinge;
float s, c;
sincos(saturate(Open) * 0.57, s, c);
return float3(c * p.x + s * p.z, p.y, c * p.z - s * p.x) - p;''')
    link(local, rotation, 'Local')
    link(state, rotation, 'Open')
    world_offset = expression(u.MaterialExpressionTransform, -220, 480,
                              transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                              transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(rotation, world_offset, 'Input')
    assert MATERIALS.connect_material_property(world_offset, '', u.MaterialProperty.MP_WORLD_POSITION_OFFSET)


def import_task(path):
    task = u.AssetImportTask()
    task.set_editor_properties(dict(filename=str(path), destination_path=DEST, destination_name=path.stem,
                                    automated=True, replace_existing=True, save=True))
    return task


def sound(name, descending):
    file = AUDIO / (name + '.wav')
    random_source = random.Random(171 if descending else 810)
    with wave.open(str(file), 'wb') as wav:
        wav.setparams((1, 2, 24000, 0, 'NONE', ''))
        for n in range(3600 if descending else 2500):
            t = n / 24000
            pitch = 1690 - t*3900 if descending else 2130
            signal = math.exp(-t*48) * (math.sin(math.tau*pitch*t)*.28
                     + math.sin(math.tau*pitch*1.617*t)*.20 + random_source.uniform(-1,1)*.29)
            wav.writeframesraw(struct.pack('<h', int(signal*27000)))
    return import_task(file)


def icegill_sound():
    file = AUDIO / 'S_B3_IceGillBeacon.wav'
    noise = random.Random(448)
    with wave.open(str(file), 'wb') as wav:
        wav.setparams((1, 2, 24000, 0, 'NONE', ''))
        for n in range(12960):
            t = n / 24000
            rise = min(t * 180, 1)
            chirp = math.sin(math.tau * (310*t + 270*t*t)) * (0.72 + .28*math.sin(math.tau*16*t))
            splash = noise.uniform(-1,1) * .32 * math.exp(-t*17)
            wav.writeframesraw(struct.pack('<h', int(21000*rise*(chirp*.56*math.exp(-t*6)+splash))))
    return import_task(file)


materials = {name: create_material(name,*parameters) for name,parameters in COLORS.items()}
tasks = []
files = sorted(ART.glob('SM_B3_*.fbx'))
assert len(files) == 11, files
selected = globals().get('B3_IMPORT_MESHES')
if selected is not None:
    files = [path for path in files if path.stem in selected]
for path in files:
    task = import_task(path)
    options = u.FbxImportUI()
    options.set_editor_properties(dict(automated_import_should_detect_type=False,
        mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True,
        import_materials=True, import_textures=False, import_animations=False,
        original_import_type=u.FBXImportType.FBXIT_STATIC_MESH))
    options.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True,
        auto_generate_collision=False, generate_lightmap_u_vs=False))
    task.set_editor_property('options', options)
    tasks.append(task)

if selected is None:
    tasks.extend([sound('S_B3_Ratchet',False), sound('S_B3_Return',True), icegill_sound()])
TOOLS.import_asset_tasks(tasks)
for path in files:
    asset = ASSETS.load_asset(f'{DEST}/{path.stem}')
    assert isinstance(asset,u.StaticMesh), path
    for index, slot in enumerate(asset.get_editor_property('static_materials')):
        name = str(slot.get_editor_property('imported_material_slot_name'))
        if name.startswith(('B3_Status', 'B3_Gear_')):
            asset.set_material(index,materials['M_B3_Lens'])
        elif name == 'B3_Glass' and path.stem.endswith('CentralIslandShell'):
            asset.set_material(index,materials['M_B3_Glass'])
        elif name == 'B3_Jaw':
            asset.set_material(index,materials['M_B3_Jaw'])
    ASSETS.save_loaded_asset(asset)
    u.log(f'B3 SURVEY {asset.get_name()} {asset.get_bounding_box()}')
u.log(f'B3 imported {len(files)} meshes and saved Unreal materials')
