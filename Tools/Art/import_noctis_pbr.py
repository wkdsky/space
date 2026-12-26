"""UE Python. Run the surfaces pass first, then the mesh pass after FBX export."""
from pathlib import Path
import unreal as u

src = Path(__file__).resolve().parents[2]/'Saved/Noctis'
dest = '/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine'
tools = u.AssetToolsHelpers.get_asset_tools()
lib = u.EditorAssetLibrary
ml = u.MaterialEditingLibrary
families = 'MarsRock TitaniumArmor GunmetalSteel DeckGrate AccentTrim'.split()
parts = 'Cavern DistrictA DistrictB DistrictC DistrictD Drift Walk Trim Concourse Roads Rails Barriers BreachRock Trusses Reclaim Detail Signal'.split()

def load(name):
    obj = lib.load_asset(dest+'/'+name)
    assert obj,name
    return obj

def task(file,opt=None):
    t = u.AssetImportTask()
    t.set_editor_properties(dict(filename=str(file),destination_path=dest,automated=True,
                                 replace_existing=True,save=False))
    if opt: t.set_editor_property('options',opt)
    return t

def surfaces():
    layers = ['BaseColor','Normal','ORM','EmissiveMask']
    files = [src/f'T_Noctis_{m}_{k}.png' for m in families for k in layers]
    assert all(p.exists() for p in files)
    tools.import_asset_tasks([task(p) for p in files])
    for m in families:
        maps = {}
        for layer in layers:
            tex = load(f'T_Noctis_{m}_{layer}')
            if layer!='BaseColor':
                compression = u.TextureCompressionSettings
                tex.set_editor_properties(dict(compression_settings=compression.TC_NORMALMAP if layer=='Normal' else compression.TC_MASKS,srgb=False))
            else:
                tex.set_editor_property('srgb',True)
            assert lib.save_loaded_asset(tex,False)
            maps[layer] = tex
        name = 'M_Noctis_'+m
        mat = load(name) if lib.does_asset_exist(dest+'/'+name) else tools.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
        ml.delete_all_material_expressions(mat)
        mat.set_editor_property('two_sided',True)
        def node(kind,x,y,**props):
            n=ml.create_material_expression(mat,getattr(u,'MaterialExpression'+kind),x,y)
            if props:n.set_editor_properties(props)
            return n
        def wire(a,b,pin,channel=''):
            assert ml.connect_material_expressions(a,channel,b,pin),pin
        def connect(a,key,channel=''):
            assert ml.connect_material_property(a,channel,getattr(u.MaterialProperty,'MP_'+key)),key
        def sample(k,y,s):
            return node('TextureSample',-900,y,texture=maps[k],sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+s))
        base = sample('BaseColor',-600,'COLOR')
        connect(sample('Normal',-300,'NORMAL'),'NORMAL')
        orm = sample('ORM',0,'MASKS')
        for ch,key in zip('RGB',['AMBIENT_OCCLUSION','ROUGHNESS','METALLIC']):
            connect(orm,key,ch)
        if m=='AccentTrim':
            tint = node('VertexColor',-900,330)
            paint = node('Multiply',-510,-540)
            wire(base,paint,'A','RGB')
            wire(tint,paint,'B')
            connect(paint,'BASE_COLOR')
            mask = node('Multiply',-470,320)
            wire(sample('EmissiveMask',550,'MASKS'),mask,'A','R')
            wire(tint,mask,'B')
            power = node('Multiply',-250,320,const_b=2.2)
            wire(mask,power,'A')
            connect(power,'EMISSIVE_COLOR')
        else:
            connect(base,'BASE_COLOR','RGB')
        ml.recompile_material(mat)
        assert lib.save_loaded_asset(mat,False)
        print('NM2 surface',name)

def finish_tangents(mesh):
    # Long world-space spans contain short seam triangles. Compute a fresh
    # orthonormal tangent frame from the full-precision UVs in UE.
    editor=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    settings=editor.get_lod_build_settings(mesh,0)
    settings.set_editor_properties(dict(recompute_tangents=True,use_mikk_t_space=False,compute_weighted_normals=False,
                                        use_full_precision_u_vs=True,use_high_precision_tangent_basis=True))
    editor.set_lod_build_settings(mesh,0,settings)

def meshes():
    opts=u.FbxImportUI()
    opts.set_editor_properties(dict(automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,
         original_import_type=u.FBXImportType.FBXIT_STATIC_MESH,import_mesh=True,import_materials=False,import_textures=False,import_animations=False))
    opts.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True,generate_lightmap_u_vs=False,auto_generate_collision=False,
         normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS,vertex_color_import_option=u.VertexColorImportOption.REPLACE))
    mats = {k:load('M_Noctis_'+k) for k in families}
    for part in parts:
        path=src/f'SM_NM_{part}.fbx'
        exterior=part in ('Reclaim','Detail','Signal')
        opts.static_mesh_import_data.set_editor_property('normal_import_method',
            u.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS if exterior else u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
        tools.import_asset_tasks([task(path,opts)])
        mesh=load(path.stem)
        names=[str(slot.material_slot_name) for slot in mesh.static_materials]
        print('NM2 mesh',part,mesh.get_num_triangles(0),names)
        for i,n in enumerate(names):
            if exterior:
                mesh.set_material(i,load('M_NM_Signal' if part=='Signal' else 'M_NM_Enamel'))
            else:
                mesh.set_material(i,mats[n.removeprefix('NM2_')])
        if part in ('Cavern','Roads'):finish_tangents(mesh)
        mesh.get_editor_property('body_setup').set_editor_properties(dict(collision_trace_flag=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE,double_sided_geometry=True))
        assert lib.save_loaded_asset(mesh,False)

