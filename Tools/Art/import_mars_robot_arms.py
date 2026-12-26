"""Import joint-space armatures and set the DA_MarsRobots visual banks."""
from pathlib import Path
import unreal as u

root=Path(__file__).resolve().parents[2]
src=root/'Saved/SkillTreeRelay/R7'
base='/Game/Space/Planets/MarsSystem/Mars/Creatures/Robots'
dest=base+'/Modules'
lib=u.EditorAssetLibrary
ml=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
load=lib.load_asset


def start(name, folder=dest, **props):
    global mat
    path=folder+'/'+name
    mat=load(path) if lib.does_asset_exist(path) else tools.create_asset(name,folder,u.Material,u.MaterialFactoryNew())
    ml.delete_all_material_expressions(mat)
    mat.set_editor_properties(props)


def node(kind,x,y,**kw):
    a=ml.create_material_expression(mat,getattr(u,'MaterialExpression'+kind),x,y)
    a.set_editor_properties(kw)
    return a


def finish():
    ml.recompile_material(mat)
    assert lib.save_loaded_asset(mat,False)
    return mat


def out(key,a,channel=''):
    assert ml.connect_material_property(a,channel,getattr(u.MaterialProperty,'MP_'+key))


def shader(y,code,width=3,**inputs):
    pins=[]
    for k in inputs:
        p=u.CustomInput()
        p.set_editor_property('input_name',k)
        pins.append(p)
    n=node('Custom',-400,y,code=code,inputs=pins,output_type=getattr(u.CustomMaterialOutputType,'CMOT_FLOAT'+str(width)))
    for k,v in inputs.items():
        a,channel=v if isinstance(v,tuple) else (v,'')
        assert ml.connect_material_expressions(a,channel,n,k)
    return n


def color(y,*rgb):
    return node('Constant3Vector',-360,y,constant=u.LinearColor(*rgb,1))


def team():
    return node('ScalarParameter',-1100,-360,parameter_name='IsFleet',default_value=0.,
                use_custom_primitive_data=True,primitive_data_index=0)


tint='float3 hue=lerp(float3(1,.006,.012),float3(.003,.275,1),Fleet);'
# Preserve the original sRGB detail, masks and normals. Only the intensity
# of each painted trace is taken from the historic coloured emission map.
for kind in ('Light_Cyan','Medium_Amber','Heavy_Crimson'):
    for layer in ('Armor','Hardware'):
        key='Mars_Robot_'+kind+'_'+layer
        start('M_'+key,base,two_sided=True,used_with_skeletal_mesh=True)
        samples={}
        for j,k in enumerate(('Base','MR','Normal','Glow')):
            st={'Normal':'NORMAL','MR':'MASKS'}.get(k,'COLOR')
            samples[k]=node('TextureSample',-1050,270*j,texture=load(base+'/Textures/T_'+key+'_'+k),
                            sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+st))
        out('METALLIC',samples['MR'],'B')
        out('ROUGHNESS',samples['MR'],'G')
        out('NORMAL',samples['Normal'],'RGB')
        inputs={'Fleet':team(),'Paint':(samples['Base'],'RGB'),'LightMapRGB':(samples['Glow'],'RGB')}
        common=tint+"""
float g=max(LightMapRGB.r,max(LightMapRGB.g,LightMapRGB.b));
float l=max(Paint.r,max(Paint.g,Paint.b));
float mask=saturate((l-min(Paint.r,min(Paint.g,Paint.b))-.028)*3.8);
"""
        out('BASE_COLOR',shader(0,common+'return lerp(float3(.48,.57,.66)*l,hue*l,mask);',**inputs))
        out('EMISSIVE_COLOR',shader(540,common+'return hue*(g*2.4+mask*l*.42);',**inputs))
        finish()

materials={}
for k,b in [('Gunmetal',.028),('Steel',.052),('Insulator',.006),('Flux',.025),('Badge',.03),('Plasma',.085)]:
    start('M_R7_'+k,**({'used_with_instanced_static_meshes':True} if k=='Gunmetal' else {}))
    out('BASE_COLOR',color(0,b*.38,b*.68,b))
    out('METALLIC',node('Constant',-300,190,r=.68))
    out('ROUGHNESS',node('Constant',-300,340,r=.62))
    out('SPECULAR',node('Constant',-300,420,r=.16))
    if k=='Badge':
        enh=node('ScalarParameter',-960,500,parameter_name='Enhanced',use_custom_primitive_data=True,primitive_data_index=1)
        out('EMISSIVE_COLOR',shader(500,'return float3(3.4,4.1,5.0)*Enhanced;',Enhanced=enh))
    elif k in ('Flux','Plasma'):
        t=node('Time',-900,520)
        normal=node('PixelNormalWS',-900,730)
        eye=node('CameraVectorWS',-900,950)
        code=tint+"""
float pulse=1+Heavy*.24*sin(T*2.0);
float d=saturate(dot(N,V));
return pulse*hue*"""
        code+='(1.2+1.45*d*d);' if k=='Plasma' else '1.85;'
        pulse=node('ScalarParameter',-730,1100,parameter_name='Reactor',use_custom_primitive_data=True,primitive_data_index=2)
        out('EMISSIVE_COLOR',shader(520,code,Fleet=team(),Heavy=pulse,T=t,N=normal,V=eye))
    materials[k]=finish()

start('M_R7_Marker',two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT,blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
      translucency_pass=u.MaterialTranslucencyPass.MTP_AFTER_DOF)
uv=node('TextureCoordinate',-1100,0)
tier=node('ScalarParameter',-1100,200,parameter_name='Tier')
ink=node('VectorParameter',-1100,400,parameter_name='Team',default_value=u.LinearColor(1,.01,.01,1))
fade=node('VertexColor',-1100,630)
# Distance to the nearest edge of the regular polygon, with a dark keyline.
shape="""
float2 p=2*UV-1;
float n=Tier<.5?3:(Tier<1.5?4:6);
float a=6.2831853/n;
float t=atan2(p.x,-p.y);
float e=abs(length(p)*cos((frac(t/a)-.5)*a)-.76*cos(.5*a));
"""
out('OPACITY',shader(360,shape+'return Alpha*(1-smoothstep(.145,.19,e));',1,UV=uv,Tier=tier,Alpha=(fade,'A')))
out('EMISSIVE_COLOR',shader(0,shape+'return TeamColor*2.15*(1-smoothstep(.056,.097,e));',UV=uv,Tier=tier,TeamColor=ink))
marker=finish()

# Rebuild the existing material in place so the live pane keeps its collision and material slot.
mine='/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine'
start('M_NM_DeckPane',mine,blend_mode=u.BlendMode.BLEND_TRANSLUCENT,two_sided=False,
    translucency_pass=u.MaterialTranslucencyPass.MTP_BEFORE_DOF,
    translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
out('BASE_COLOR',color(-220,.043,.092,.105))
out('ROUGHNESS',node('Constant',-390,0,r=.26))
out('SPECULAR',node('Constant',-390,160,r=.12))
out('EMISSIVE_COLOR',color(320,.004,.012,.018))
out('OPACITY',node('Fresnel',-390,520,exponent=5.5,base_reflect_fraction=.078))
finish()

world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
u.SystemLibrary.execute_console_command(world,'Interchange.FeatureFlags.Import.FBX 0')
tasks=[]
for path in sorted(src.glob('SM_R7_*.fbx')):
    t=u.AssetImportTask()
    opt=u.FbxImportUI()
    opt.set_editor_properties(dict(automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,
        import_mesh=True,import_materials=False,import_textures=False,import_animations=False,original_import_type=u.FBXImportType.FBXIT_STATIC_MESH))
    opt.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True,generate_lightmap_u_vs=False,auto_generate_collision=False))
    t.set_editor_properties(dict(filename=str(path),automated=True,save=False,replace_existing=True,destination_path=dest,options=opt))
    tasks.append(t)
assert len(tasks)==14
tools.import_asset_tasks(tasks)
parts={}
for task in tasks:
    name=Path(task.filename).stem
    obj=load(dest+'/'+name)
    assert obj,name
    for i,s in enumerate(obj.static_materials):
        obj.set_material(i,materials[str(s.material_slot_name)])
    k=name[6:]
    parts[k]=obj
    box=obj.get_bounding_box()
    u.log('R7 '+name+' '+str(box))
    if '_' in k:
        seat,kind=k.split('_')
        y={'Front':0,'Carriage':-7,'LaserSeat':0,'Prism':-2.5,'Rail':6.8}[seat]
        x={'Pistol':20.43,'Gun':28.63,'Laser':23.13,'Cannon':38.2}[kind]
        if seat=='Front':x=10+x*.66
        assert abs(box.max.x-x)<1.5 and box.min.y<y<box.max.y
        socket=obj.find_socket('Muzzle')
        if not socket:
            socket=u.new_object(u.StaticMeshSocket,outer=obj)
            socket.set_editor_property('socket_name','Muzzle')
            obj.add_socket(socket)
        socket.set_editor_property('relative_location',u.Vector(x,y,0))
    assert lib.save_loaded_asset(obj,False)
profile=load(base+'/DA_MarsRobots')
profile.set_editor_properties(dict(tier_marker=marker,gunmetal=materials['Gunmetal']))
def bank(seat):
    return [parts[seat+'_'+kind] for kind in ['Pistol','Gun','Laser']]
for tier in ('light','medium','heavy'):
    gait=profile.get_editor_property(tier)
    primary=bank('Front' if tier=='light' else 'Carriage') if tier!='heavy' else [None,None,parts['Prism_Laser'],parts['Rail_Cannon']]
    gait.set_editor_properties(dict(primary_arm=primary,secondary_arm=bank('LaserSeat') if tier=='medium' else []))
    profile.set_editor_property(tier,gait)
assert lib.save_loaded_asset(profile,False)
u.log('R7 Modules bound')

