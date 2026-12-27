"""Unreal editor authoring. Call import_kit(), then arrange() in a clean editor world."""
import unreal as u
A=u.get_editor_subsystem(u.EditorActorSubsystem)
L=u.get_editor_subsystem(u.LevelEditorSubsystem)
E=u.get_editor_subsystem(u.UnrealEditorSubsystem)
V=u.Vector
R=u.Rotator
dest='/Game/Space/FrontEnd'
maps=[dest+'/Maps/L_Entry',dest+'/Maps/L_PreLaunchLobby','/Game/Space/Maps/L_EarthLaunchPrototype']
def prop(a,n):return a.get_editor_property(n)
def put(a,**kw):
 for n,v in kw.items():a.set_editor_property(n,v)
def log(*x):u.log('PORT '+' '.join(map(str,x)))

from pathlib import Path
root=Path(u.Paths.project_dir()).resolve()
kit=dest+'/Spaceport'
EA=u.EditorAssetLibrary
AT=u.AssetToolsHelpers.get_asset_tools()
ME=u.MaterialEditingLibrary
MP=u.MaterialProperty
color=u.LinearColor
# Linear reflectance, roughness, metalness
surface={
 'Ivory':((.72,.76,.83),.34,.18),'Frame':((.042,.059,.095),.36,.54),
 'Alloy':((.18,.226,.29),.31,.62),'Silver':((.5,.61,.71),.25,.58),
 'Glass':((.02,.085,.15),.15,.38),'Rubber':((.014,.019,.026),.72,.04),
 'Paint':((.96,.38,.052),.41,.18),'Deck':((.107,.138,.20),.33,.42),
 'DeckB':((.127,.156,.215),.37,.38),'Stone':((.235,.13,.125),.81,.04),
 'Basalt':((.153,.079,.067),.88,.03),'Rock':((.136,.108,.164),.92,.01),
 'City':((.145,.17,.28),.57,.18)}
emission={'Cyan':(42,322,470),'Amber':(464,162,15),'PadLight':(40,344,560),
 'Gold':(490,290,26),'Green':(83,475,110),'Heat':(985,56,112),
 'Haze':(138,12,18),'Mist':(8,85,132),'Bloom':(500,96,9),'Lava':(890,158,13),'Flare':(2400,1150,780)}

# Both player and flight cameras use EV 0. Match presentation cameras to them.
exposure=2**-6.25
emission={k:tuple(c*exposure for c in rgb) for k,rgb in emission.items()}
sky="""// Directional dusk sky. Cloud detail is anchored to the launch site, not to the UI.
struct NoiseField {
 float h(float2 p){
  float3 q=frac(float3(p.xyx)*float3(.1031,.1030,.0973));
  q+=dot(q,q.yzx+33.33);
  return frac((q.x+q.y)*q.z);
 }
 float n(float2 p){
  float2 g=floor(p),f=frac(p); f=f*f*(3.-2.*f);
  return lerp(lerp(h(g),h(g+float2(1,0)),f.x),lerp(h(g+float2(0,1)),h(g+1.),f.x),f.y);
 }
 float fb(float2 p){
  float f=0;float w=.54;
  [unroll] for(int i=0;i<5;i++){f+=w*n(p);p=mul(float2x2(1.66,1.23,-1.23,1.66),p)+5.6;w*=.49;}
  return f;
 }
};
NoiseField nf;
float3 d=-normalize(V);
float x=atan2(-d.x,d.y),y=asin(clamp(d.z,-1.,1.));
float2 uv=float2(x,y);
float2 dst=(uv-float2(.30,.26))*float2(1.,1.95);
float red=exp(-dot(dst,dst)*6.);
float3 col=lerp(float3(.1,.145,.325),float3(.006,.012,.051),smoothstep(-.07,.35,y));
col+=float3(.24,.012,.034)*red+float3(.58,.11,.078)*exp(-abs(y-.04)*13.)*red;
float2 p=uv*float2(5,16)+float2(T*.007,3.2);
float cloud=nf.fb(p+nf.fb(p*.6)*1.7);
col+=float3(.15,.065,.097)*smoothstep(.48,.82,cloud)*(.32+red*1.25);
float2 stars=uv*221;
col+=smoothstep(.985,.999,nf.h(floor(stars)))*saturate(1.-length(frac(stars)-.5)*4.)*smoothstep(.02,.28,y)*1.5;
float2 m=(uv-float2(-.106,.32))/.039;
float r=length(m);
float moon=nf.fb(m*3.4);
float sun=saturate(.29+.76*m.x+.44*sqrt(saturate(1.-r*r)));
col+=float3(.85,.86,1.)*(exp(-r*1.4)*.29+(1.-smoothstep(.96,1.,r))*(.12+moon*moon*1.65)*sun);
return 1.025*col;"""
def make_mat(name):
    path=kit+'/M_Port_'+name
    mat=EA.load_asset(path) if EA.does_asset_exist(path) else AT.create_asset('M_Port_'+name,kit,u.Material,u.MaterialFactoryNew())
    ME.delete_all_material_expressions(mat)
    def node(cls,x=-450,y=0,**kw):
        a=ME.create_material_expression(mat,cls,x,y)
        put(a,**kw)
        return a
    def output(a,k):assert ME.connect_material_property(a,'',k)
    def vec(v,y=0):return node(u.MaterialExpressionConstant3Vector,y=y,constant=color(*v,1))
    def shader(code,inputs):
        pins=[]
        for k in inputs:
            p=u.CustomInput()
            put(p,input_name=k)
            pins.append(p)
        custom=node(u.MaterialExpressionCustom,inputs=pins,output_type=u.CustomMaterialOutputType.CMOT_FLOAT3,code=code)
        for j,(k,cls) in enumerate(inputs.items()):
            assert ME.connect_material_expressions(node(cls,-860,j*160),'',custom,k)
        return custom
    if name in surface:
        rgb,rough,metal=surface[name]
        output(vec(rgb),MP.MP_BASE_COLOR)
        output(node(u.MaterialExpressionConstant,y=220,r=rough),MP.MP_ROUGHNESS)
        output(node(u.MaterialExpressionConstant,y=320,r=metal),MP.MP_METALLIC)
        if name in ('City','Rock','Glass'):output(vec(tuple(exposure*c for c in ((3,3.9,8) if name!='Glass' else (.5,2.2,4))),440),MP.MP_EMISSIVE_COLOR)
    else:
        put(mat,two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT)
        if name=='Sky':
            put(mat,is_sky=True)
            out=shader(sky,dict(V=u.MaterialExpressionCameraVectorWS,T=u.MaterialExpressionTime))
        elif name in ('Haze','Mist','Bloom'):
            put(mat,two_sided=False,blend_mode=u.BlendMode.BLEND_ADDITIVE)
            out=shader(f'return float3{emission[name]}*pow(saturate(dot(N,V)),6.);',dict(N=u.MaterialExpressionPixelNormalWS,V=u.MaterialExpressionCameraVectorWS))
            output(node(u.MaterialExpressionConstant,y=250,r=.45),MP.MP_OPACITY)
        elif name in ('Heat','Lava','Flare','Cyan'):
            rgb=emission[name]
            out=shader(f"return float3{rgb}*(.88+.12*sin(T*2.6-P.z*.009)+.06*sin(T*5.9+P.x*.018));",dict(P=u.MaterialExpressionWorldPosition,T=u.MaterialExpressionTime))
        else:out=vec(emission[name])
        output(out,MP.MP_EMISSIVE_COLOR)
    ME.recompile_material(mat)
    assert EA.save_loaded_asset(mat,False)
    return mat
def import_kit():
    materials={k:make_mat(k) for k in [*surface,*emission,'Sky']}
    for p in sorted((root/'SourceArt/FrontEnd/Spaceport').glob('SM_Port_*.fbx')):
        task=u.AssetImportTask()
        options=u.FbxImportUI()
        put(options,import_as_skeletal=False,import_materials=False,import_textures=False,automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH)
        put(options.static_mesh_import_data,combine_meshes=True,auto_generate_collision=False,generate_lightmap_u_vs=False)
        put(task,filename=str(p),destination_path=kit,destination_name=p.stem,automated=True,replace_existing=True,save=False,options=options,factory=u.FbxFactory())
        AT.import_asset_tasks([task])
        sm=EA.load_asset(kit+'/'+p.stem)
        assert sm,p
        slots=[str(prop(slot,'material_slot_name')) for slot in prop(sm,'static_materials')]
        log(p.stem,slots,sm.get_bounds().box_extent)
        for j,key in enumerate(slots):sm.set_material(j,materials[key])
        assert EA.save_loaded_asset(sm,False)

# A single datum in metres relative to the landed ship for all three worlds.
P=lambda x,y,z: V(-840+100*x,340+100*y,100*z)
def spawn(cls,label,loc,rot=None):
    a=A.spawn_actor_from_class(cls,loc,rot or R())
    a.set_actor_label('Port_'+label)
    a.set_folder_path('LaunchPort/'+label.split('_')[0])
    return a
def mesh(label,asset,pos,scale=1,yaw=0,mat=None,shadow=True):
    a=spawn(u.StaticMeshActor,label,P(*pos),R(yaw=yaw))
    sm=a.static_mesh_component
    assert asset,label
    sm.set_static_mesh(asset)
    sm.set_collision_profile_name('NoCollision')
    sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    sm.set_cast_shadow(shadow)
    if mat:sm.set_material(0,mat)
    a.set_actor_scale3d(V(*(scale if isinstance(scale,tuple) else (scale,)*3)))
    return a
def material(k):return EA.load_asset(kit+'/M_Port_'+k)
def prop_mesh(k,pos,scale=1,yaw=0,suffix=''):
    return mesh(k+suffix,EA.load_asset(kit+'/SM_Port_'+k),pos,scale,yaw,shadow=k not in ('Horizon','Rift','Apron'))
def glow(k,pos,r,suffix):
    return mesh('FX_'+suffix,EA.load_asset('/Engine/BasicShapes/Sphere'),pos,tuple(v*2 for v in r),mat=material(k),shadow=False)
def solid(label,pos,dims,yaw=0,visible=False):
    a=mesh('Foundation_'+label,EA.load_asset('/Engine/BasicShapes/Cube'),pos,dims,yaw,material('Frame'),False)
    c=a.static_mesh_component
    c.set_collision_profile_name('BlockAll')
    c.set_collision_enabled(u.CollisionEnabled.QUERY_AND_PHYSICS)
    if not visible:
        a.set_actor_hidden_in_game(True)
        c.set_visibility(False)
    return a
def light(name,pos,r,flux,rgb):
    a=spawn(u.PointLight,'Lights_'+name,P(*pos))
    c=a.light_component
    put(c,mobility=u.ComponentMobility.MOVABLE,attenuation_radius=r*100,source_radius=85,cast_shadows=False,intensity=flux*exposure)
    c.set_light_color(color(*rgb,1))
def lighting():
    sun=spawn(u.DirectionalLight,'Lights_Sun',P(0,0,25),R(pitch=-30,yaw=-34))
    put(sun.light_component,mobility=u.ComponentMobility.MOVABLE,intensity=290*exposure,light_source_angle=4,atmosphere_sun_light=False)
    sun.light_component.set_light_color(color(1,.54,.445,1))
    sky=spawn(u.SkyLight,'Lights_Sky',P(0,0,15))
    put(sky.light_component,mobility=u.ComponentMobility.MOVABLE,intensity=1.1,lower_hemisphere_is_black=False)
    post=spawn(u.PostProcessVolume,'Lights_Grade',P(0,0,1))
    put(post,unbound=True)
    settings=prop(post,'settings')
    for k,v in dict(auto_exposure_method=u.AutoExposureMethod.AEM_MANUAL,auto_exposure_bias=0,
                    auto_exposure_apply_physical_camera_exposure=False,motion_blur_amount=0,bloom_intensity=.52,
                    bloom_threshold=.8,vignette_intensity=.28).items():
        put(settings,**{'override_'+k:True,k:v})
    put(post,settings=settings)
    light('Key',(4,-22,5.8),16,20500,(.61,.79,1))
    light('Bow',(4,-10,7),22,32000,(.51,.69,1))
    light('Rim',(-10,2,7),24,52000,(1,.21,.125))
    light('Gate',(17,22,5.4),28,93000,(.08,.62,1))
    light('Fault',(-50,126,29),63,310000,(1,.165,.037))
    light('Fill',(-6,-19,4.7),13,12800,(1,.62,.48))
def set_scene():
    mesh('Sky',EA.load_asset(dest+'/Models/SM_FE_Moon'),(0,0,0),20000,mat=material('Sky'),shadow=False)
    prop_mesh('Horizon',(0,0,-.8))
    prop_mesh('Apron',(0,0,0))
    mesh('Field',EA.load_asset('/Engine/BasicShapes/Cube'),(0,0,-1.6),(640,640,2),mat=material('Deck'),shadow=False)
    prop_mesh('Gate',(15.7,29,0),.955,-14)
    glow('Mist',(15.7,29,20),(2,2,36),'Guide')
    prop_mesh('Terminal',(77,114,0),.84,-9)
    prop_mesh('Spire',(4,107,0),.695)
    prop_mesh('Pavilion',(8.6,44,0),.84)
    prop_mesh('Orb',(8.6,44,6.21),1.49,suffix='_Roof')
    prop_mesh('Hangar',(34,5,0),1, -14)
    prop_mesh('Hangar',(-34,14,0),1,23,'_East')
    prop_mesh('Terminal',(-69,-71,0),.97,29,'_South')
    prop_mesh('Spire',(30,-77,0),.93,suffix='_South')
    prop_mesh('Pavilion',(0,-47,0),1,180,'_South')
    prop_mesh('Tanker',(-7.45,-13.25,0),.70,156)
    prop_mesh('Orb',(7.6,-12.6,0),.78)
    glow('Mist',(7.6,-12.6,1.30),(.60,.60,.60),'Orb')
    for j,(x,y) in enumerate([(12,-13),(-21,6),(21,6),(-17,-16),(17,-16)]):
        prop_mesh('Beacon',(x,y,0),.94,0,'_'+str(j))
    prop_mesh('Rift',(-50,147,-2))
    glow('Haze',(-50,147,47),(21,21,100),'Column')
    glow('Bloom',(-50,147,12),(25,22,13),'Embers')
    glow('Haze',(-50,147,60),(61,61,8),'Crown')
    for j in range(16):
        v=j*4-30
        for s in (-1,1):
            prop_mesh('Barrier',(v,32*s,0),1,0,'_Y%d_%d'%(j,s))
            if abs(v)>12:prop_mesh('Barrier',(32*s,v,0),1,90,'_X%d_%d'%(j,s))
    lighting()
def arrange():
    assert not E.get_game_world()
    assert not u.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    # Keep the assembled craft as the only interactive ship. Front-end worlds get visual components only.
    assert L.load_level(maps[2])
    ship=next(a for a in A.get_all_level_actors() if isinstance(a,u.JTSSpacecraftActor))
    ship.set_actor_location_and_rotation(P(0,0,1.92),R(yaw=-55),False,False)
    visuals=[]
    for c in ship.get_components_by_class(u.StaticMeshComponent):
        if c.static_mesh and c.is_visible() and not prop(c,'hidden_in_game') and not c.get_name().startswith(('Col','Plume_')):
            visuals.append((c.get_name(),c.static_mesh.get_path_name(),c.get_world_transform(),[m.get_path_name() if m else '' for m in c.get_materials()]))
    assert visuals
    log('ship',[(n,m.split('/')[-1]) for n,m,_,_ in visuals])
    pads=[P(x,-17.5,.004) for x in (3.45,1.15,-1.15,-3.45)]
    cam=P(0,-24.98,1.11)
    facing=R(yaw=90,pitch=-1.25)
    for i in (2,1,0):
        if i!=2:assert L.load_level(maps[i])
        actors=list(A.get_all_level_actors())
        for a in actors:
            label=a.get_actor_label()
            if label.startswith('Port_') or (i!=2 and label.startswith('FE_') and not isinstance(a,(u.JTSEntryPresentationStage,u.JTSPreLaunchLobbyStage,u.AmbientSound))) or (i==2 and label in ['DirectionalLight','SkyAtmosphere','SkyLight','ExponentialHeightFog','VolumetricCloud','SM_SkySphere']):
                assert A.destroy_actor(a),label
        set_scene()
        actors=A.get_all_level_actors()
        if i==2:
            floor=next(a for a in actors if a.get_actor_label()=='Floor')
            floor.set_actor_location(P(0,0,-.01),False,False)
            floor.static_mesh_component.set_material(0,material('Frame'))
            starts=[a for a in actors if isinstance(a,u.PlayerStart)]
            for j,v in enumerate(pads):
                a=starts[j] if j<len(starts) else spawn(u.PlayerStart,'Spawn_'+str(j),v+V(0,0,100))
                a.set_actor_location_and_rotation(v+V(0,0,100),R(yaw=90),False,False)
            # Simple guard volumes, including an uninterrupted perimeter behind the rails.
            for s in (-1,1):
                solid('X'+str(s),(s*31.9,0,2.25),(.38,64,4.5))
                solid('Y'+str(s),(0,s*31.9,2.25),(64,.38,4.5))
            solid('Hangar',(34,5,3.9),(21.3,12.3,7.8),-14)
            solid('East',(-34,14,3.9),(21.3,12.3,7.8),23)
            solid('Gate',(15.7,29,2),(19,10,4),-14)
            solid('GateBase',(15.7,29,2),(14,17,4))
            solid('Tanker',(-7.45,-13.25,.99),(4.62,1.84,1.98),156)
            solid('Orb',(7.6,-12.6,.8),(1.13,1.13,1.6))
            # Keep random placement on the open apron. Crew and ship exclusions remain server-owned.
            area=next(a for a in actors if isinstance(a,u.JTSResourceSpawnArea))
            area.set_actor_location(P(0,-3,0),False,False)
            area.set_actor_scale3d(V(1.44,1.4,1))
            put(area,ground_trace_start_height=10)
        else:
            # Selection lights exist only on the two presentation maps.
            for j,v in enumerate(pads):
                a=prop_mesh('Pad',(0,0,0),suffix='_'+str(j))
                a.set_actor_location(v,False,False)
                c=a.static_mesh_component
                slot=c.get_material_index('PadLight')
                assert slot>=0
                c.set_material(slot,material(['Amber','PadLight','Gold','Green'][j]))
            for n,asset,t,mats in visuals:
                a=mesh('Ship_'+n,EA.load_asset(asset),(0,0,0))
                a.set_actor_transform(t,False,True)
                c=a.static_mesh_component
                for idx,m in enumerate(mats):
                    if m and m.startswith('/Game/') and EA.does_asset_exist(m):c.set_material(idx,EA.load_asset(m))
        if i==1:
            stage=next(a for a in actors if isinstance(a,u.JTSPreLaunchLobbyStage))
            pawn=u.get_default_object(u.load_class(None,dest+'/Blueprints/BP_FE_LobbyAstronaut.BP_FE_LobbyAstronaut_C'))
            lift=9.5-pawn.mesh.get_relative_transform().translation.z
            view=spawn(u.CameraActor,'Departure',P(0,-21.5,1.8),R(yaw=90,pitch=0))
            put(view.camera_component,constrain_aspect_ratio=False,field_of_view=90)
            put(stage,presentation_offsets=[v+V(0,0,lift) for v in pads],presentation_rotation=R(yaw=-90),departure_view=view)
            c=prop(stage,'lobby_camera')
            c.set_relative_transform(u.Transform(location=cam,rotation=facing),False,False)
            c.set_field_of_view(76)
        if i==0:
            stage=next(a for a in actors if isinstance(a,u.JTSEntryPresentationStage))
            preview=prop(stage,'preview_mesh')
            foot=pads[2]+V(0,0,9.5)
            preview.set_relative_location(foot,False,False)
            preview.set_relative_rotation(R(yaw=194),False,False)
            home=(P(-1.9,-27.1,2.8),R(yaw=72,pitch=1))
            views={}
            for key,loc,rot,fov in [('Home',*home,80),('Full',foot+V(125,-570,135),R(yaw=90,pitch=-3.6),50),('Head',foot+V(88,-264,180),R(yaw=98,pitch=-3),35)]:
                v=u.JTSMenuCameraView()
                put(v,transform=u.Transform(location=loc,rotation=rot),fov=fov)
                views[key]=v
            put(stage,views=views)
            stage.show_view('Home')
        E.set_level_viewport_camera_info(*(home if i==0 else (cam,facing)))
        assert L.save_current_level()
        log('SAVED',maps[i],len(A.get_all_level_actors()))
