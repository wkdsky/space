from pathlib import Path
import json,os
import unreal as u
root=Path(__file__).resolve().parents[2]
src=root/'Saved/Noctis'
dest='/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine'
tools=u.AssetToolsHelpers.get_asset_tools()
lib=u.EditorAssetLibrary
ml=u.MaterialEditingLibrary
def make(name,gain):
    if lib.does_asset_exist(dest+'/'+name):return lib.load_asset(dest+'/'+name)
    m=tools.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('two_sided',True)
    v=ml.create_material_expression(m,u.MaterialExpressionVertexColor,-650,-100)
    mul=ml.create_material_expression(m,u.MaterialExpressionMultiply,-300,150)
    mul.set_editor_property('const_b',gain)
    assert ml.connect_material_expressions(v,'',mul,'A')
    assert ml.connect_material_property(v,'',u.MaterialProperty.MP_BASE_COLOR)
    assert ml.connect_material_property(mul,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    ml.recompile_material(m)
    lib.save_loaded_asset(m)
    return m
mat=make('M_NM_Ore',.21)
slots=json.loads((src/'nr_slots.json').read_text())
files=[p for p in src.glob('SM_NM_*.fbx') if p.stem not in ('SM_NM_Scout','SM_NM_Walker','SM_NM_Hauler')]
files+=[src/(k+'.fbx') for k in slots]
requested=os.getenv('NOCTIS_REFIT','').split()
if requested:files=[f for f in files if f.stem in requested]
tasks=[]
for p in files:
    t=u.AssetImportTask()
    opt=u.FbxImportUI()
    opt.set_editor_properties(dict(automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,import_mesh=True,import_materials=False,import_textures=False,import_animations=False,original_import_type=u.FBXImportType.FBXIT_STATIC_MESH))
    opt.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True,generate_lightmap_u_vs=False,auto_generate_collision=False,vertex_color_import_option=u.VertexColorImportOption.REPLACE))
    t.set_editor_properties(dict(filename=str(p),automated=True,save=False,replace_existing=True,destination_path=dest,options=opt))
    tasks.append(t)
tools.import_asset_tasks(tasks)
for p in files:
    mesh=lib.load_asset(dest+'/'+p.stem)
    assert mesh,p
    if p.stem in slots:
        names=slots[p.stem]
        assert len(mesh.static_materials)==len(names),(p,len(mesh.static_materials))
        for i,slot in enumerate(mesh.static_materials):
            name=str(slot.material_slot_name).removeprefix('NR_')
            assert name in names,(p,name)
            original='/Game/Space/Planets/MarsSystem/Mars/Environment/Shafts/M_WormBurrow_WetEarth' if name=='Earth' else dest[:-4]+'Tunnels/M_NT_'+name
            old=lib.load_asset(original)
            assert old,original
            mesh.set_material(i,old)
    else:mesh.set_material(0,mat)
    mesh.get_editor_property('body_setup').set_editor_properties(dict(collision_trace_flag=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE,double_sided_geometry=True))
    u.log('NM_MESH '+p.stem+' '+str(mesh.get_bounding_box()))
    assert lib.save_loaded_asset(mesh,False)

