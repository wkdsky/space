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
    if name=='M_NM_Enamel':
        matte=ml.create_material_expression(m,u.MaterialExpressionConstant,-300,300)
        matte.set_editor_property('r',.84)
        ml.connect_material_property(matte,'',u.MaterialProperty.MP_ROUGHNESS)
    ml.recompile_material(m)
    lib.save_loaded_asset(m)
    return m
# The maze pass binds named PBR slots. Legacy rail and hub materials remain local.
def clear_panel(active=False):
    name='M_NM_Order' if active else 'M_NM_Laminate'
    if lib.does_asset_exist(dest+'/'+name):return lib.load_asset(dest+'/'+name)
    m=tools.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
    m.set_editor_properties(dict(two_sided=True,blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
                                 translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF,
                                 shading_model=u.MaterialShadingModel.MSM_UNLIT))
    tint=ml.create_material_expression(m,u.MaterialExpressionConstant3Vector,-400,0)
    tint.set_editor_property('constant',u.LinearColor(.02,1.25,.84,1) if active else u.LinearColor(.045,.155,.215,1))
    alpha=ml.create_material_expression(m,u.MaterialExpressionFresnel,-400,180)
    alpha.set_editor_properties(dict(exponent=4.6,base_reflect_fraction=.115))
    assert ml.connect_material_property(tint,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert ml.connect_material_property(alpha,'',u.MaterialProperty.MP_OPACITY)
    ml.recompile_material(m)
    lib.save_loaded_asset(m)
    return m
def deck_glass():
    name='M_NM_DeckPane'
    if lib.does_asset_exist(dest+'/'+name):return lib.load_asset(dest+'/'+name)
    m=tools.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
    m.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,two_sided=False,
        translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF,
        translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING))
    def channel(kind,prop,y,**values):
        n=ml.create_material_expression(m,kind,-390,y)
        n.set_editor_properties(values)
        assert ml.connect_material_property(n,'',prop)
    mp=u.MaterialProperty
    channel(u.MaterialExpressionConstant3Vector,mp.MP_BASE_COLOR,-260,constant=u.LinearColor(.043,.092,.105,1))
    channel(u.MaterialExpressionConstant,mp.MP_ROUGHNESS,0,r=.26)
    channel(u.MaterialExpressionConstant,mp.MP_SPECULAR,160,r=.12)
    channel(u.MaterialExpressionConstant3Vector,mp.MP_EMISSIVE_COLOR,320,constant=u.LinearColor(.004,.012,.018,1))
    channel(u.MaterialExpressionFresnel,mp.MP_OPACITY,520,exponent=5.5,base_reflect_fraction=.078)
    ml.recompile_material(m)
    assert lib.save_loaded_asset(m)
    return m

def rail_material(shaft):
    name='M_NM_LampScatter' if shaft else 'M_NM_FlutedGlass'
    if lib.does_asset_exist(dest+'/'+name):return lib.load_asset(dest+'/'+name)
    m=tools.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
    m.set_editor_properties(dict(two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT,
        blend_mode=u.BlendMode.BLEND_ADDITIVE if shaft else u.BlendMode.BLEND_TRANSLUCENT,
        translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF))
    def node(kind,x,y,**props):
        n=ml.create_material_expression(m,getattr(u,'MaterialExpression'+kind),x,y)
        n.set_editor_properties(props)
        return n
    def wire(a,b,pin):
        assert ml.connect_material_expressions(a,'',b,pin),pin
    if shaft:
        color=node('VertexColor',-420,0)
        alpha=node('DepthFade',-420,200,opacity_default=.028,fade_distance_default=48.)
    else:
        # Local X follows each pane, including both perpendicular end panels.
        local=node('LocalPosition',-1100,500)
        mask=node('ComponentMask',-900,500,r=True,g=False,b=False,a=False)
        wave=node('Sine',-700,500,period=5.6)
        grain=node('Multiply',-470,500,const_b=.021)
        alpha=node('Add',-250,500,const_b=.979)
        for a,b in [(local,mask),(mask,wave)]:wire(a,b,'')
        wire(wave,grain,'A')
        wire(grain,alpha,'A')
        # Filter the opaque scene behind the laminate, leaving the inspection lens clear.
        total=None
        for i,(dx,dy) in enumerate([(-.008,0),(.008,0),(0,-.006),(0,.006),(-.004,.003),(.004,-.003)]):
            sample=node('SceneColor',-1600,200*i-920,input_mode=u.MaterialSceneAttributeInputMode.OFFSET_FRACTION,const_input=u.Vector2D(dx,dy))
            if total is None:total=sample
            else:
                pair=node('Add',-1460+i*160,200*i-960)
                wire(total,pair,'A')
                wire(sample,pair,'B')
                total=pair
        shade=node('Multiply',-480,-100,const_b=.029)
        wire(total,shade,'A')
        color=node('Add',-230,-100)
        wire(shade,color,'A')
        wire(node('Constant3Vector',-515,150,constant=u.LinearColor(.28,.42,.48,1)),color,'B')
    assert ml.connect_material_property(color,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert ml.connect_material_property(alpha,'',u.MaterialProperty.MP_OPACITY)
    ml.recompile_material(m)
    lib.save_loaded_asset(m)
    return m
slots=json.loads((src/'nr_slots.json').read_text())
files=[p for p in src.glob('SM_NM_*.fbx') if p.stem not in ('SM_NM_Docile','SM_NM_Agitated','SM_NM_Scout','SM_NM_Walker','SM_NM_Hauler')]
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
    elif any(str(s.material_slot_name).startswith('NM2_') for s in mesh.static_materials):
        for i,s in enumerate(mesh.static_materials):
            family=str(s.material_slot_name).removeprefix('NM2_')
            material=lib.load_asset(dest+'/M_Noctis_'+family)
            assert material,(p,family)
            mesh.set_material(i,material)
    elif p.stem.startswith('SM_NM_Rail'):
        kind=p.stem[10:]
        if kind in ('Frost','Sides','Shaft'):material=rail_material(kind=='Shaft')
        elif kind=='Lens':material=clear_panel()
        elif kind=='Glow':material=make('M_NM_RailGlow',9.)
        else:material=make('M_NM_Enamel',.065)
        mesh.set_material(0,material)
        if kind=='Car':
            socket=mesh.find_socket('WormCargoSocket')
            if not socket:
                socket=u.new_object(u.StaticMeshSocket,outer=mesh)
                socket.set_editor_property('socket_name','WormCargoSocket')
                mesh.add_socket(socket)
            socket.set_editor_property('relative_location',u.Vector(0,0,54))
    elif p.stem.startswith('SM_NM_RH'):
        if p.stem=='SM_NM_RHGlass':material=clear_panel(True)
        elif p.stem.endswith('Light'):material=make('M_NM_Signal',3.)
        else:material=make('M_NM_Enamel',.065)
        mesh.set_material(0,material)
    elif p.stem=='SM_NM_DeckGlass':
        mesh.set_material(0,deck_glass())
    elif p.stem in ('SM_NM_Viewport','SM_NM_Touch'):
        mesh.set_material(0,clear_panel())
        if p.stem=='SM_NM_Touch':clear_panel(True)
    elif p.stem=='SM_NM_Signal':mesh.set_material(0,make('M_NM_Signal',3.0))
    elif p.stem in ('SM_NM_Reclaim','SM_NM_Detail','SM_NM_Fertilizer'):mesh.set_material(0,make('M_NM_Enamel',.065))
    else:mesh.set_material(0,make('M_NM_Ore',0.))
    mesh.get_editor_property('body_setup').set_editor_properties(dict(collision_trace_flag=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE,double_sided_geometry=True))
    if p.stem=='SM_NM_RHBay':
        boxes=mesh.get_editor_property('body_setup').get_editor_property('agg_geom').get_editor_property('box_elems')
        assert len(boxes)==6,len(boxes)
        mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',
            u.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    if p.stem=='SM_NM_DeckGlass':
        sub=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
        sub.remove_collisions(mesh)
        assert sub.add_simple_collisions(mesh,u.ScriptCollisionShapeType.BOX)>=0
        mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',
            u.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    u.log('NM_MESH '+p.stem+' '+str(mesh.get_bounding_box()))
    assert lib.save_loaded_asset(mesh,False)

