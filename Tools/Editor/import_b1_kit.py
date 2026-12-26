"""Import the B1 kit in UE from Tools/Art/b1_trim.py and build_mars_b1.py outputs."""
import json
from pathlib import Path
import unreal as u

out=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'B1Workshop'
root='/Game/Space/Planets/MarsSystem/Mars/ScreeningHall/Kit'
lib=u.EditorAssetLibrary
ml=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
get=lambda o,k:o.get_editor_property(k)

def asset(name):
    path=root+'/'+name
    return lib.load_asset(path) if lib.does_asset_exist(path) else None

def task(p):
    t=u.AssetImportTask()
    t.set_editor_properties(dict(filename=str(p),destination_path=root,destination_name=p.stem,
        automated=True,replace_existing=True,replace_existing_settings=True,save=False))
    return t

def textures():
    for suffix,mode in (('D','DEFAULT'),('ORME','MASKS'),('N','NORMALMAP')):
        name='T_B1_'+suffix
        tools.import_asset_tasks([task(out/(name+'.png'))])
        a=asset(name)
        assert a,name
        a.set_editor_properties(dict(srgb=suffix=='D',flip_green_channel=False,
            compression_settings=getattr(u.TextureCompressionSettings,'TC_'+mode)))
        assert lib.save_loaded_asset(a,False)
        print('B1 texture',name)

def material(s):
    name='M_B1_'+s
    a=asset(name) or tools.create_asset(name,root,u.Material,u.MaterialFactoryNew())
    a.modify()
    ml.delete_all_material_expressions(a)
    def node(kind,x,y,**kw):
        n=ml.create_material_expression(a,getattr(u,'MaterialExpression'+kind),x,y)
        if kw:n.set_editor_properties(kw)
        return n
    def prop(n,p,c=''):
        assert ml.connect_material_property(n,c,getattr(u.MaterialProperty,'MP_'+p)),p
    def link(n,c,d,k):
        assert ml.connect_material_expressions(n,c,d,k),(n,k)
    def code(text,inputs,x,y,size=3):
        pins=[]
        for key in inputs:
            pin=u.CustomInput()
            pin.set_editor_property('input_name',key)
            pins.append(pin)
        n=node('Custom',x,y,code=text,inputs=pins,output_type=getattr(u.CustomMaterialOutputType,'CMOT_FLOAT'+str(size)))
        for key,v in inputs.items():
            if isinstance(v,tuple):link(v[0],v[1],n,key)
            else:link(v,'',n,key)
        return n
    def color(k):return node('Constant3Vector',-480,0,constant=u.LinearColor(*k,1))
    if s=='Pane':
        a.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
            translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING))
        prop(color((.14,.33,.39)),'BASE_COLOR')
        prop(node('Constant',-260,210,r=.17),'ROUGHNESS')
        prop(code("return .19+.52*F;",dict(F=node('Fresnel',-670,390)),-260,360,1),'OPACITY')
    elif s in ('Idle','Active'):
        a.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
        prop(color((2.1,.08,.018) if s=='Idle' else (.05,2.2,.58)),'EMISSIVE_COLOR')
    elif s=='Wind':
        a.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_ADDITIVE,shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True))
        # The impeller supplies rotation. The UV pulse runs away from the nozzle, not around it.
        prop(color((.35,.78,.90)),'EMISSIVE_COLOR')
        prop(code("""float seed=floor(UV.x+.0001);
float t=frac(UV.x+.0001);
float wave=frac(t*.84 - Clock*(1.87+.49*sin(seed*48.)) + seed*.381966);
float pulse=smoothstep(.16,.49,wave)*(1.-smoothstep(.49,.56,wave));
float profile=1.-abs(UV.y*2.-1.);
return .60*profile*profile*pulse*smoothstep(.01,.13,t)*(1.-smoothstep(.55,.99,t));""",
             dict(UV=node('TextureCoordinate',-850,370),Clock=node('Time',-850,580)),-470,370,1),'OPACITY')
    elif s=='Immersed':
        # Per-view optical depth from the breathing point. Camera zoom cannot lengthen the view.
        a.set_editor_properties(dict(material_domain=u.MaterialDomain.MD_POST_PROCESS,
            blendable_location=u.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING))
        cam=node('CameraPositionWS',-1260,200)
        delta=node('Subtract',-960,30)
        link(node('WorldPosition',-1260,-90),'',delta,'A');link(cam,'',delta,'B')
        offset=node('VectorParameter',-960,380,parameter_name='HeadOffset',default_value=u.LinearColor(0,0,0,1))
        scene=node('SceneTexture',-960,610,scene_texture_id=u.SceneTextureId.PPI_POST_PROCESS_INPUT0)
        prop(code("""float3 v=Span-Origin.xyz;
float dist=length(v);
// Sample a continuous, slowly advecting shell, so opaque objects beyond
// the extinction distance cannot leave silhouettes in the turbulence.
float3 q=fmod(Eye,8192.)+Origin.xyz+Span*(203./max(.01,length(Span)));
q*=.000766990394;
float3 p=q*19.+float3(.27,-.13,.10)*Clock;
float curl=sin(p.x+1.25*sin(p.y))*cos(p.z+sin(p.x));
float fold=sin(dot(q,float3(41.,13.,25.))-.41*Clock+2.*curl+sin(2.*p.z));
float wisp=sin(dot(q,float3(82.,57.,67.))+.83*Clock+3.1*fold+3.4*curl);
float mist=.55*curl+.33*fold+.12*wisp;
float d=max(0.,dist-39.)/161.;
float transmit=exp(-2.84*d*d*(1.+.18*mist))*(1.-smoothstep(203.,262.,dist));
float3 fog=lerp(float3(.066,.191,.193),float3(.372,.524,.307),.45+.48*mist);
return lerp(Scene.rgb,fog,(1.-transmit)*smoothstep(0.,1.,Blend));""",
            dict(Span=delta,Origin=offset,Blend=(offset,'A'),Eye=cam,Clock=node('Time',-960,860),Scene=scene),-430,150),'EMISSIVE_COLOR')
    elif s=='Mist':
        a.set_editor_properties(dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,shading_model=u.MaterialShadingModel.MSM_UNLIT,
            two_sided=True,disable_depth_test=True))
        def local(n,y):
            ts=u.MaterialPositionTransformSource
            m=node('TransformPosition',-960,y,transform_source_type=ts.TRANSFORMPOSSOURCE_WORLD,
                   transform_type=ts.TRANSFORMPOSSOURCE_LOCAL)
            link(n,'',m,'')
            return m
        cam=node('CameraPositionWS',-1350,80)
        hit=node('WorldPosition',-1350,410)
        time=node('Time',-940,760)
        delta=node('Subtract',-1050,-270)
        link(hit,'',delta,'A');link(cam,'',delta,'B')
        start=node('ScalarParameter',-1450,1000,parameter_name='VentStart',default_value=0.,
                   use_custom_primitive_data=True,primitive_data_index=0)
        duration=node('ScalarParameter',-1450,1190,parameter_name='VentDuration',default_value=0.,
                      use_custom_primitive_data=True,primitive_data_index=1)
        direction=node('ScalarParameter',-1450,1370,parameter_name='VentDirection',default_value=0.,
                       use_custom_primitive_data=True,primitive_data_index=2)
        half_width=node('ScalarParameter',-1450,1540,parameter_name='BankHalfWidth',default_value=0.,
                        use_custom_primitive_data=True,primitive_data_index=3)
        def wake(name,index,y):
            return node('VectorParameter',-1440,y,parameter_name=name,default_value=u.LinearColor(0,0,0,0),
                        use_custom_primitive_data=True,primitive_data_index=index)
        # Only the back face contributes. Clip the ray at scene depth and the bank's entry plane.
        mist=code("""if (Side>0) return 0;
float3 ray=ExitPos-Eye;
float3 inv=sign(ray+1e-7)/max(abs(ray),1e-6);
float3 nearT=min((-50-Eye)*inv,(50-Eye)*inv);
float t0=max(0,max(nearT.x,max(nearT.y,nearT.z)));
float t1=min(1,Depth/max(FaceDepth,.001));
if (t1<=t0) return 0;
float3 anchor=fmod(Cam,8192.);
float phase=Duration>0.?saturate((Clock-Start)/max(.01,Duration)):0.;
if (phase>=1.) return 0;
// Spacing in centimetres keeps long views from turning into ten visible strata.
float distanceCm=length(Span)*(t1-t0);
float stride=max(14.,distanceCm/72.);
float transmit=1.;
float3 fog=0.;
[loop] for(int j=0;j<72;++j) {
 float fromCm=j*stride;
 float stepCm=min(stride,distanceCm-fromCm);
 if(stepCm<=0.)break;
 float u=lerp(t0,t1,(fromCm+.5*stepCm)/distanceCm);
 float3 loc=(Eye+ray*u)*.02;
 float3 w=(anchor+Span*u)*.000766990394;
 float3 f=w*19.+float3(.27,-.13,.10)*Clock;
 float surge=0., crest=0., clear=0.;
 if (phase>0.) {
  float travel=abs(Direction)>.5 ? .5*(1.+loc.x*Direction) : 1.-abs(loc.x);
  float width=abs(Direction)>.5 ? .27 : .118;
  float front=(phase-.08-.92*travel)/width;
  float drive=smoothstep(-2.,-.15,front)*(1.-smoothstep(.4,2.8,front));
  float angle=loc.y*7.3+loc.z*2.1+Clock*4.5+travel*9.;
  float roll=sin(angle+1.3*sin(6.*loc.z-Clock*3.2));
  float drag=loc.y*loc.y*.53+.26*abs(loc.z-.17);
  float edge=front+.36-.75*drag+.23*roll+.10*cos(angle*2.3);
  // A denser bow wave curls outwards and rolls up the banks before breaking.
  crest=exp(-5.*(edge+.38)*(edge+.38))*drive;
  surge=drive*roll;
  f+=drive*float3(1.6*cos(angle),sin(angle)*1.8,-1.4*roll)-float3(4.,1.,3.)*crest;
  loc.z-=.19*crest+.14*surge;
  clear=max(smoothstep(-.48,.55,edge),smoothstep(.93,1.,phase));
 }
 // Air pulls small rolling eddies off the banks as the purge front reaches each section.
 float wake=0., rim=0., vortex=0.;
 float3 jet=loc.y<0.?South.xyz:North.xyz;
 if(jet.y>0.) {
  float edgeCm=(1.-abs(loc.y))*HalfWidth;
  float arrival=saturate(1.-abs(loc.x)*jet.z);
  float age=Clock-jet.x-jet.y*(.08+.92*arrival);
  wake=smoothstep(-.32,.46,age)*(1.-smoothstep(18.,160.,edgeCm));
  float theta=arrival*24.-Clock*3.5+loc.z*3.2+sin(f.y*2.);
  vortex=sin(theta+1.8*cos(theta*.7+loc.z*4.+Clock*1.8));
  f+=wake*float3(2.1*cos(theta),.022*edgeCm+1.75*vortex,-1.7*sin(theta*.8));
  float lip=24.+17.*vortex+12.*loc.z+8.*cos(theta*2.3);
  rim=wake*(1.-smoothstep(lip-17.,lip+48.,edgeCm));
 }
 float swirl=sin(f.x+1.25*sin(f.y))*cos(f.z+sin(f.x));
 float fold=sin(dot(w,float3(41.,13.,25.))-.41*Clock+2.*swirl+sin(2.*f.z));
 float thread=sin(dot(w,float3(82.,57.,67.))+.83*Clock+3.1*fold+3.4*swirl);
 float drift=.55*swirl+.33*fold+.12*thread;
 float ceiling=.85+.14*drift+.04*fold+.08*wake*vortex-.60*rim;
 float bank=1.-smoothstep(ceiling-.15,ceiling+.055,loc.z);
 float density=bank*(1.+drift*.55+crest*1.5)*(1.-clear)*pow(saturate(1.-rim),2.);
 float a=1.-exp(-.018*stepCm*density);
 float lift=saturate(.45+.5*loc.z);
 float3 tint=lerp(float3(.016,.058,.063),float3(.145,.238,.138),saturate(.04+.71*lift+.4*drift));
 tint+=float3(.132,.173,.102)*(crest+.41*wake*saturate(vortex+drift))+float3(.052,.043,.011)*lift*smoothstep(.4,.91,drift);
 fog+=transmit*a*tint;
 transmit*=1.-a;
 if(transmit<.005)break;
}
return float4(fog/max(.001,1.-transmit),1.-transmit);""",
            dict(Eye=local(cam,80),ExitPos=local(hit,410),Clock=time,Span=delta,Cam=cam,Start=start,Duration=duration,Direction=direction,
                 HalfWidth=half_width,South=wake('SouthWake',4,1770),North=wake('NorthWake',8,1990),
                 Depth=node('SceneDepth',-960,960),FaceDepth=node('PixelDepth',-960,1180),Side=node('TwoSidedSign',-960,1370)),-560,350,4)
        for slot,alpha,y in [('OPACITY',True,400),('EMISSIVE_COLOR',False,80)]:
            mask=node('ComponentMask',-260,y,r=not alpha,g=not alpha,b=not alpha,a=alpha)
            link(mist,'',mask,'');prop(mask,slot)
    else:
        def tex(key,mode,y):
            return node('TextureSample',-940,y,texture=asset('T_B1_'+key),
                        sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+mode))
        base=tex('D','COLOR',-400);pack=tex('ORME','MASKS',0)
        prop(base,'BASE_COLOR','RGB');prop(tex('N','NORMAL',360),'NORMAL','RGB')
        for slot,c in (('AMBIENT_OCCLUSION','R'),('ROUGHNESS','G'),('METALLIC','B')):prop(pack,slot,c)
        radiance=dict(Tint=(base,'RGB'),Glow=(pack,'A'))
        scatter=''
        if s=='Brood':
            # Soft rim on the thin brood-sac membrane, without a translucent draw per animal.
            radiance.update(Membrane=node('VertexColor',-930,530),Rim=node('Fresnel',-710,530))
            scatter=' + Membrane.b * Rim * float3(.27,.077,.029)'
        base_glow="0.013 + 1.12 * Glow" if s=='Brood' else "0.064 + 1.48 * Glow"
        gl=code("return Tint * ("+base_glow+")"+scatter+";",radiance,-410,220)
        prop(gl,'EMISSIVE_COLOR')
        if s=='Brood':
            # The mask increases from hip to claw. Opposite tripods alternate.
            gait=node('ScalarParameter',-1060,1280,parameter_name='Stride',default_value=1.,
                      use_custom_primitive_data=True,primitive_data_index=0)
            move=code("""float phase=Clock*11.5 + dot(fmod(Center,4096.)*(6.2831853/4096.),float3(7,5,3));
float wave=sin(phase)*(Mask.g>.37 ? -1:1);
return float3(wave*2.1,.24*sin(phase*.65),max(wave,0)*1.93)*Mask.r*Stride;""",
                dict(Clock=node('Time',-1060,740),Center=node('ObjectPositionWS',-1060,920),
                     Mask=node('VertexColor',-1060,1100),Stride=gait),-580,780)
            t=node('Transform',-250,770,transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                   transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            link(move,'',t,'');prop(t,'WORLD_POSITION_OFFSET')
    ml.recompile_material(a)
    assert lib.save_loaded_asset(a,False)
    print('B1 material',name)
    return a

def cassette():
    # Recess the graphite liner under the four metal corners. Keep the shared
    # B-deck light, its material indices and other rooms' geometry intact.
    path='/Game/Space/Planets/MarsSystem/Chapter/Refined/BDeckLighting/SM_BL_CeilingCassette'
    source=lib.load_asset(path)
    name='SM_B1_Cassette'
    geo=u.GeometryScript_AssetUtils
    mesh,result=geo.copy_mesh_from_static_mesh(source,u.DynamicMesh(),u.GeometryScriptCopyMeshFromAssetOptions(),u.GeometryScriptMeshReadLOD())
    assert result==u.GeometryScriptOutcomePins.SUCCESS
    graphite=source.get_material_index('MarsB_Graphite')
    assert graphite>=0
    indices=set()
    for k in range(mesh.get_triangle_count()):
        if mesh.get_triangle_material_id(k)[0]==graphite:
            tri,ok=mesh.get_triangle_indices(k)
            assert ok
            indices.update((tri.x,tri.y,tri.z))
    for i in indices:
        p,ok=mesh.get_vertex_position(i)
        assert ok
        if abs(p.y)>60.:
            p.y*=.965
            assert mesh.set_vertex_position(i,p,True)[1]
    target=asset(name) or lib.duplicate_asset(path,root+'/'+name)
    _,result=geo.copy_mesh_to_static_mesh(mesh,target,u.GeometryScriptCopyMeshToAssetOptions(),u.GeometryScriptMeshWriteLOD())
    assert result==u.GeometryScriptOutcomePins.SUCCESS
    assert target.get_num_triangles(0)==source.get_num_triangles(0)
    def slots(sm):return [m.material_slot_name for m in get(sm,'static_materials')]
    assert slots(target)==slots(source)
    assert lib.save_loaded_asset(target,False)
    print('B1 cassette',target.get_num_triangles(0))

def fog_presets():
    # Keep timing, direction, and the local camera material in the shared tile defaults.
    for suffix,seconds,axis in [('Bank',0.,0),('West',1.18,-1),('East',1.18,1),('Lane',4.8,0)]:
        name='BP_B1_Mist'+suffix
        bp=asset(name)
        if not bp:
            factory=u.BlueprintFactory()
            factory.set_editor_property('parent_class',u.JTSFacilityHazard)
            bp=tools.create_asset(name,root,u.Blueprint,factory)
        cdo=u.get_default_object(bp.generated_class())
        cdo.modify()
        cdo.set_editor_properties(dict(vent_seconds=seconds,vent_direction=axis,immersed_view=asset('M_B1_Immersed')))
        u.BlueprintEditorLibrary.compile_blueprint(bp)
        assert 'UP_TO_DATE' in str(get(bp,'status')),get(bp,'status')
        assert lib.save_loaded_asset(bp,False)
        print('B1 preset',name,get(u.get_default_object(bp.generated_class()),'vent_seconds'))

def import_brood_lods(a,details):
    sm=u.get_editor_subsystem(u.StaticMeshEditorSubsystem) or u.get_default_object(u.StaticMeshEditorSubsystem)
    sizes=[1.,.115,.042]
    for i in (1,2):
        src=out/(a.get_name()+'_LOD'+str(i)+'.fbx')
        assert src.is_file(),src
        assert sm.import_lod(a,i,str(src))==i
        assert a.get_num_triangles(i)==details['lods'][i-1]
    assert sm.set_lod_screen_sizes(a,sizes)
    assert len(get(a,'static_materials'))==1
    print('B1 LOD',a.get_name(),[a.get_num_triangles(i) for i in range(3)],list(sm.get_lod_screen_sizes(a)))

def meshes(only=None):
    catalog=json.loads((out/'catalog.json').read_text())
    flag='Interchange.FeatureFlags.Import.FBX'
    prev=u.SystemLibrary.get_console_variable_int_value(flag)
    u.SystemLibrary.execute_console_command(world,flag+' 0')
    try:
        for name,details in catalog.items():
            if only and name not in only:continue
            full='SM_B1_'+name
            t=task(out/(full+'.fbx'))
            o=u.FbxImportUI()
            o.set_editor_properties(dict(automated_import_should_detect_type=False,import_mesh=True,
                import_materials=False,import_textures=False,import_animations=False,
                mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,original_import_type=u.FBXImportType.FBXIT_STATIC_MESH))
            o.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True,auto_generate_collision=name in ('MainConsole','Dual','Triple','Reader','DoorLeaf','Fan'),
                generate_lightmap_u_vs=False,normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                vertex_color_import_option=u.VertexColorImportOption.REPLACE))
            t.options=o
            tools.import_asset_tasks([t])
            a=asset(full)
            assert a,full
            for i,slot in enumerate(get(a,'static_materials')):
                key=str(get(slot,'imported_material_slot_name'))
                mat=asset('M_B1_'+key)
                assert mat,(full,key)
                a.set_material(i,mat)
            if details.get('lods'):
                import_brood_lods(a,details)
            assert lib.save_loaded_asset(a,False)
            size=(a.get_bounding_box().max-a.get_bounding_box().min).to_tuple()
            assert all(abs(x-y)<.5 for x,y in zip(size,details['dim'])),(full,size,details)
            print('B1 imported',full,a.get_num_triangles(0),a.get_bounding_box())
    finally:u.SystemLibrary.execute_console_command(world,flag+' '+str(prev))

if __name__=='__main__':
    textures()
    for n in ('Alloy','Pane','Idle','Active','Wind','Immersed','Mist','Brood'):material(n)
    meshes()
    cassette()
    fog_presets()
