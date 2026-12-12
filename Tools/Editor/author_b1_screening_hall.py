"""Author the B1 blockout in the existing SpaceWorld room frame (centimetres)."""
import math
import unreal as u

A = u.get_editor_subsystem(u.EditorActorSubsystem)
L = u.get_editor_subsystem(u.LevelEditorSubsystem)
E = u.EditorAssetLibrary
M = u.MaterialEditingLibrary
V = u.Vector
prop = lambda obj, name, value: obj.set_editor_property(name, value)
folder = '/Game/Space/Planets/MarsSystem/Mars/ScreeningHall'
actors = {a.get_actor_label(): a for a in A.get_all_level_actors()}
floor = actors['MC_S22_B1_Floor']
assert '/L_SpaceWorld.' in floor.get_path_name()
frame = u.Transform(location=floor.get_actor_location(), rotation=floor.get_actor_rotation())
parent = floor.get_attach_parent_actor()
cube = u.load_asset('/Engine/BasicShapes/Cube')
sphere = u.load_asset('/Engine/BasicShapes/Sphere')
cylinder = u.load_asset('/Engine/BasicShapes/Cylinder')
tools = u.AssetToolsHelpers.get_asset_tools()
E.make_directory(folder)

def material(name, rgb, fog=False):
    path = folder + '/M_' + name
    if E.does_asset_exist(path) and not fog:
        return u.load_asset(path)
    mat = u.load_asset(path) if E.does_asset_exist(path) else tools.create_asset('M_' + name, folder, u.Material, u.MaterialFactoryNew())
    M.delete_all_material_expressions(mat)
    def expr(cls):
        return M.create_material_expression(mat, cls)
    color = expr(u.MaterialExpressionConstant3Vector)
    prop(color,'constant',u.LinearColor(*rgb,1))
    if fog:
        prop(mat,'blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
        prop(mat,'shading_model',u.MaterialShadingModel.MSM_UNLIT)
        prop(mat,'two_sided',True)
        prop(mat,'disable_depth_test',True)
        M.connect_material_property(color,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
        custom = expr(u.MaterialExpressionCustom)
        prop(custom,'output_type',u.CustomMaterialOutputType.CMOT_FLOAT1)
        def local(node):
            dst = expr(u.MaterialExpressionTransformPosition)
            ts = u.MaterialPositionTransformSource
            prop(dst,'transform_source_type',ts.TRANSFORMPOSSOURCE_WORLD)
            prop(dst,'transform_type',ts.TRANSFORMPOSSOURCE_LOCAL)
            M.connect_material_expressions(node,'',dst,'')
            return dst
        cam, pos = expr(u.MaterialExpressionCameraPositionWS),expr(u.MaterialExpressionWorldPosition)
        dist = expr(u.MaterialExpressionDistance)
        M.connect_material_expressions(cam,'',dist,'A')
        M.connect_material_expressions(pos,'',dist,'B')
        inputs = dict(C=local(cam),P=local(pos),RangeCm=dist,SceneZ=expr(u.MaterialExpressionSceneDepth),
                      FaceZ=expr(u.MaterialExpressionPixelDepth),Face=expr(u.MaterialExpressionTwoSidedSign))
        pins=[]
        for key in inputs:
            pin=u.CustomInput()
            prop(pin,'input_name',key)
            pins.append(pin)
        prop(custom,'inputs',pins)
        prop(custom,'code','''if(Face>0) return 0;
float3 d=P-C;
float3 safeD=sign(d+1e-8)*max(abs(d),1e-5);
float3 a=(-50-C)/safeD, b=(50-C)/safeD;
float3 hit=min(a,b);
float t0=max(0,max(hit.x,max(hit.y,hit.z)));
float t1=min(1,SceneZ/max(FaceZ,0.001));
float mid=.5*(t0+t1);
float3 sample=C+d*mid;
float variation=.90+.10*sin(sample.x*.17+sample.y*.23)*cos(sample.z*.24);
float profile=1-.25*smoothstep(34,50,sample.z);
return 1-exp(-max(0,t1-t0)*RangeCm*.018*variation*profile);''')
        for key,node in inputs.items():
            assert M.connect_material_expressions(node,'',custom,key), key
        M.connect_material_property(custom,'',u.MaterialProperty.MP_OPACITY)
    else:
        M.connect_material_property(color,'',u.MaterialProperty.MP_BASE_COLOR)
    M.recompile_material(mat)
    assert E.save_loaded_asset(mat)
    return mat

materials = {k:material(k,c) for k,c in dict(Low=(.09,.41,.25),High=(.025,.21,.15),Rim=(.86,.45,.08),
    Rack=(.045,.18,.32),Metal=(.12,.16,.17),Shell=(.28,.20,.14),Young=(.72,.69,.54),
    Read=(.65,.035,.025),Ready=(.02,.7,.18)).items()}
materials['Fog']=material('SporeMist',(.105,.137,.096),True)
materials['Glass']=u.load_asset('/Game/Space/Planets/MarsSystem/Chapter/Access/CentralShaft/M_CSL_ClearObservationGlass')
# The diagram is in metres east/north from the inside southwest corner.
def world(x,y,z):
    return u.MathLibrary.transform_location(frame,V(x*100-1800,y*100-3600,z+20))
def pose(a,x,y,z,yaw=0):
    theta=math.radians(yaw)
    rot=u.MathLibrary.make_rot_from_xz(floor.get_actor_forward_vector()*math.cos(theta)+floor.get_actor_right_vector()*math.sin(theta),floor.get_actor_up_vector())
    a.modify()
    a.set_actor_location_and_rotation(world(x,y,z),rot,False,True)
def spawn(cls,n,x,y,z,yaw=0,tags=()):
    key='MC_B1_Screening_'+n
    a=actors.get(key)
    if not a:
        a=A.spawn_actor_from_class(cls,world(x,y,z),floor.get_actor_rotation())
        a.set_actor_label(key)
        a.set_folder_path('Mars/B1/ScreeningHall')
        actors[key]=a
    a.modify()
    if isinstance(a,u.StaticMeshActor):
        a.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
    if parent:
        a.set_owner(parent)
        if not a.get_attach_parent_actor():
            keep=u.AttachmentRule.KEEP_WORLD
            a.attach_to_actor(parent,'',keep,keep,keep,False)
    pose(a,x,y,z,yaw)
    prop(a,'tags',['PlanetSurfaceContent',*tags])
    return a
def mesh(n,x,y,z,dim,mat,yaw=0,shape=None,block=True,tags=()):
    a=spawn(u.StaticMeshActor,n,x,y,z,yaw,['JTS.NoWallClimb',*tags])
    c=a.static_mesh_component
    c.modify()
    c.set_static_mesh(shape or cube)
    c.set_material(0,materials[mat])
    a.set_actor_scale3d(V(*(v/100 for v in dim)))
    c.set_collision_profile_name('BlockAll' if block else 'NoCollision')
    return a

# Keep the airlock, access triggers, lights, slab and terminal actor identities.
for n,a in list(actors.items()):
    if (n=='MC_Resource_B1' or (n.startswith('MC_MVP_B1_') and not n.endswith('WaistLamp')) or
        n.startswith(('MC_BL_B1_Column_', 'MC_V3_B1_AmbientSpore_'))):
        assert A.destroy_actor(a),n
        del actors[n]

zone=actors['MC_B1_Zone']
hall_depth=34.8
door_y=28.5
control_depth=hall_depth-door_y
control_mid_y=(hall_depth+door_y)/2
pose(zone,18,hall_depth/2,390)
zone.bounds.set_box_extent(V(1805,hall_depth*50+5,415))
prop(zone,'floor_actors',[floor])
prop(zone,'tags',['PlanetSurfaceContent','ScreeningHall'])
prop(zone,'display_name','B1 孢子培养与样本初筛大厅')
for name,x,y,w,d in [('West',-.1,hall_depth/2,20,hall_depth*100),('East',36.1,hall_depth/2,20,hall_depth*100),('North',18,hall_depth+.1,3640,20)]:
    mesh('Wall'+name,x,y,410,(w,d,820),'Metal')
for i,x in enumerate((12.5,23.5)):
    mesh('ControlReturn'+str(i),x,control_mid_y,410,(14,control_depth*100,820),'Metal',tags=['LouseBarrier'])
mesh('ControlCeiling',18,control_mid_y,362,(1100,control_depth*100,14),'Metal',tags=['HallRadarControl'])
for i,x in enumerate((14.72,21.28)):
    mesh('WindowSill'+str(i),x,28.5,55,(444,15,110),'Metal',tags=['LouseBarrier'])
    mesh('Window'+str(i),x,28.5,180,(444,12,140),'Glass')
    mesh('WindowHeader'+str(i),x,28.5,535,(444,15,570),'Metal')
door=spawn(u.JTSAutomaticAccessDoor,'ControlDoor',18,door_y,0,90)
prop(door,'player_toggles_door',True)
for c,offset,scale in [(door.left_leaf,(0,-52,132),(.14,1.04,2.64)),(door.right_leaf,(0,52,132),(.14,1.04,2.64))]:
    c.set_static_mesh(cube); c.set_material(0,materials['Rack'])
    c.set_relative_location(V(*offset),False,False); c.set_relative_scale3d(V(*scale))
prop(door,'leaf_travel',V(0,110,0))
mesh('DoorHeader',18,28.5,542,(220,18,556),'Metal')
# Reuse the existing wired terminal and fittings as a rigid assembly.
terminal=actors['MC_B1_ControlTerminal']
shift=world(18,hall_depth-.7,0)-terminal.get_actor_location()
for n in ('MC_B1_ControlTerminal','MC_B1_TerminalTaskLight','MC_B1_TerminalSlot','MC_B1_SlotRail_-1','MC_B1_SlotRail_1'):
    a=actors[n]
    if a.get_attach_parent_actor()!=terminal:
        a.modify(); a.set_actor_location(a.get_actor_location()+shift,False,True)

low=[(17.8,4.8,230,110,84,-6),(14.9,4.1,95,105,69,23),(24.4,5.8,180,105,85,14),
 (9.4,5.6,205,115,78,-12),(11.4,13.4,230,110,85,26),(19.6,12.1,140,100,73,-18),
 (23.4,16.4,210,110,88,12),(29.2,15.4,180,100,76,-7),(6.2,15.5,165,105,81,9),
 (12.6,24.5,212,110,86,-5),(22,24.7,202,111,79,6),(29.4,25.2,166,102,82,-15),(18,26.8,172,90,80,0)]
high=[(26.5,7.5,215,175,162,8),(13.7,15.1,231,177,166,22),(21.1,18.1,210,180,172,10),(10.2,26.25,218,172,168,-4)]
for group,items in [('G',low),('H',high)]:
    for i,(x,y,w,d,h,angle) in enumerate(items,1):
        key=group+str(i)
        solid=mesh(key,x,y,h/2,(w,d,h),'Low' if group=='G' else 'High',angle,tags=['LousePlatform'])
        def part(label,ox,oy,z,dims,mat,shape=None):
            a=math.radians(angle)
            return mesh(key+label,x+(ox*math.cos(a)-oy*math.sin(a))/100,
                y+(ox*math.sin(a)+oy*math.cos(a))/100,z,dims,mat,angle,shape,False)
        if group=='G' and i not in (4,12,13):
            solid.static_mesh_component.set_visibility(False)
            part('Top',0,0,h-6,(w,d,12),'Low')
            for ix in (-1,1):
                for iy in (-1,1):
                    part('Leg%d%d'%(ix,iy),ix*(w/2-11),iy*(d/2-11),(h-12)/2,(12,12,h-12),'Metal')
            if i in (3,9):
                part('LowerTray',0,0,19,(w-12,d-12,8),'Low')
        elif group=='H':
            part('ServicePanel',0,-d/2-1,h*.52,(w*.76,4,h*.55),'Metal')
            part('Latch',w*.27,-d/2-5,h*.50,(7,7,h*.21),'Rim')
            for j in range(3):
                part('Vent'+str(j),-w*.16,-d/2-5,h*.41+j*8,(w*.31,4,3),'Rack')
        # Four narrow strips leave the platform's top colour readable.
        for side in (-1,1):
            part('EdgeX'+str(side),0,side*(d/2-2),h-.75,(w,4,2),'Metal' if group=='G' else 'Rim')
            part('EdgeY'+str(side),side*(w/2-2),0,h-.75,(4,d,2),'Metal' if group=='G' else 'Rim')
        # Remove the obsolete full-width trim if reauthoring an earlier blockout.
        old=actors.get('MC_B1_Screening_'+key+'Lip')
        if old: A.destroy_actor(old)
for i,(x,y,w,rot,h) in enumerate([(7.2,20.4,1440,0,300),(31.5,20.5,900,0,290),(3.65,10.2,755,-23,300),(31.95,10.3,830,-21,295)],1):
    mesh('Rack'+str(i),x,y,(h+60)/2,(w,150,h-60),'Rack',rot,tags=['HallRadarRack'])
    for end in (-1,1):
        dx=(w/2-8)*end/100
        mesh('Rack%dFoot%d'%(i,end),x+dx*math.cos(math.radians(rot)),y+dx*math.sin(math.radians(rot)),30,(12,150,60),'Metal',rot)

def fact(flag):
    req=u.JTSFacilityRequirement()
    prop(req,'id',flag)
    return req
def controller(n,x,y,z,flag,title,req=(),auto=False,tags=()):
    a=spawn(u.JTSFacilityController,n,x,y,z,tags=tags)
    prop(a,'completed_flag',flag); prop(a,'display_name',title); prop(a,'automatic',auto)
    prop(a,'always_replicate_state',True)
    prop(a.conditions,'requirements',[fact(f) for f in req])
    if not auto:
        a.mesh.set_static_mesh(cube); a.mesh.set_relative_scale3d(V(.34,.46,.60)); a.mesh.set_material(0,materials['Metal'])
        a.status_light.set_static_mesh(cube); a.status_light.set_relative_location(V(0,0,46),False,False)
        a.status_light.set_relative_scale3d(V(.86,.86,.22))
        prop(a,'inactive_material',materials['Read']); prop(a,'active_material',materials['Ready'])
    return a
for i,(key,title,cost) in enumerate([('Bio','生物数据',1),('Plan','地形数据',2),('Key','通风密钥',3)]):
    a=controller('Exchange'+key,15.75,1.1+.62*i,95,'B1Survey'+key,'B1 '+title+' · '+str(cost)+' 矿石')
    prop(a,'tags',['PlanetSurfaceContent','Hall'+key+'Data'])
    if key=='Key': prop(a,'followup_flag','B1VentPermit')
    prop(a,'repair_costs',{u.JTSResourceType.ORE:cost})
    mesh('ExchangeStand'+key,15.75,1.1+.62*i,37,(34,44,74),'Rack')
for i,y in enumerate((25,15.5,5.5),1):
    flags=[]
    for s,x in [('L',.48),('R',35.52)]:
        flag='B1Vent%d%s'%(i,s); flags.append(flag)
        fan=controller('Fan%d%s'%(i,s),x,y,116,flag,'排风扇 F%d-%s'%(i,s),('Mars_BM_Powered','B1SurveyKey'),tags=['HallFan'])
        prop(fan,'followup_flag','B1VentPermit')
        prop(fan,'locked_prompt','需要地下供电与 B1 通风密钥')
        prop(fan,'syncing_sound',u.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Audio/S_Noctis_VentWarning'))
        hub=mesh('FanRotor%d%s'%(i,s),x,y,214,(18,148,148),'Rack',shape=sphere,block=False)
        hub.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
        for b in range(3):
            blade=mesh('FanBlade%d%s%d'%(i,s,b),x+(.11 if s=='L' else -.11),y,214,(7,130,12),'Rim',block=False)
            blade.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
            blade.add_actor_local_rotation(u.Rotator(roll=b*60),False,False)
            blade.attach_to_actor(hub,'',*[u.AttachmentRule.KEEP_WORLD]*3,False)
        prop(fan,'powered_actors',[hub])
    controller('Pair'+str(i),18,y,310,'B1Air'+str(i),'',flags,True)
# Box fog tiles share exact boundaries. Side pockets clear individually before pair completion.
def fog_tile(n,x0,x1,y0,y1,flag):
    # Ground camera is 168 cm high. Thin upper fringe keeps the standing view inside the bank.
    half=89
    a=actors['MC_B1_Spores'] if n=='South' else spawn(u.JTSFacilityHazard,'Mist'+n,(x0+x1)/2,(y0+y1)/2,half)
    pose(a,(x0+x1)/2,(y0+y1)/2,half)
    prop(a,'completed_flag',flag or 'None'); prop(a,'fog_clear_power_flag','None')
    prop(a,'spore_fog_volumes',[]); prop(a,'max_fog_top_height_cm',2*half); prop(a,'damage_per_second',4)
    a.bounds.set_box_extent(V((x1-x0)*50,(y1-y0)*50,half))
    a.visual.set_static_mesh(cube); a.visual.set_material(0,materials['Fog'])
    a.visual.set_relative_location(V(0,0,0),False,False); a.visual.set_relative_scale3d(V(x1-x0,y1-y0,half/50))
    a.visual.set_visibility(True); a.visual.set_hidden_in_game(False)
    a.visual.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
for n,lo,hi in [('South',0,3.6),('SM',7.4,13.6),('MN',17.4,23.1),('North',26.9,28.5)]:
    fog_tile(n,0,36,lo,hi,'')
for n,lo,hi in [('NW',0,12.5),('NE',23.5,36)]:
    fog_tile(n,lo,hi,door_y,hall_depth,'')
for i,y in enumerate((25,15.5,5.5),1):
    for k,x0,x1,flag in [('L',0,2.5,'B1Vent%dL'%i),('C',2.5,33.5,'B1Air%d'%i),('R',33.5,36,'B1Vent%dR'%i)]:
        fog_tile(str(i)+k,x0,x1,y-1.9,y+1.9,flag)
# Editable route points live under the corresponding settlement spawn anchor.
routes=[
 [(24.8,25.8),(22.3,27),(18,25.2),(14.4,26.5),(11.6,28.2),(7.6,27.3),(7.8,24.2),(9,23),(12.5,22.1),(17.5,23.2),(23.5,22.2)],
 [(10,17.6),(13.5,18.2),(16.6,18),(18.15,16.2),(17.6,14.6),(14.5,12.6),(10,10.7),(8.8,11),(8.2,13.6),(8.9,16.2)],
 [(31.2,13.8),(32.1,15.2),(31.8,16.8),(27.2,17.3),(23.5,20.4),(20.7,20.45),(18.5,19.4),(18.7,17.1),(20,15.5),(22.4,14.3),(26,13.6)],
 [(7.6,5.2),(9,4),(11.6,3.1),(13.1,6.5),(14.3,7.1),(20.6,7.2),(21.8,9.3),(22,13),(21.6,14.2),(19.5,14.2),(17.4,13.3),(15,10.4),(9.5,8)],
 [(28.8,9.4),(29.6,8.2),(29.6,6.6),(28,4.9),(25.3,3.8),(22.4,4.1),(22,5.5),(22.6,7.8),(24.6,9.8),(27,9.9)],
 [(5.2,28),(6,20.4),(4.6,15.8),(4.8,10.2),(5.4,3.3)],
 [(31.6,3.5),(29.7,10.4),(26.5,14.5),(28.8,20.5),(27,25.5),(31.2,28.1)]]
# Additional adults start on the opposite sides of two existing patrol loops.
for loop in (routes[0], routes[2]):
    middle=len(loop)//2
    routes.append(loop[middle:]+loop[:middle])
nests=[(2.4,1.7,4.7,3.4),(33.6,1.7,4.7,3.4),(6.25,30.25,12.4,3.4),(29.75,30.25,12.4,3.4)]
for i,(x,y,w,d) in enumerate(nests):
    mesh('Nest'+str(i),x,y,3,(w*100,d*100,12),'Shell',shape=sphere,block=False,tags=['LouseNest'])
    for j in range(8):
        mesh('Egg%d_%d'%(i,j),x+(j%4-1.5)*w/4,y+(j//4-.5)*d*.47,9,(52,42,27),'Shell',shape=sphere,block=False)
settlement=actors['MC_B1_Woodlice']
source='/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_WoodlouseB1B2'
for young in (False,True):
    species='BioLouseYoung' if young else 'BioLouseAdult'
    dest=folder+'/BP_'+species
    bp=u.load_asset(dest) if E.does_asset_exist(dest) else E.duplicate_asset(source,dest)
    c=u.get_default_object(bp.generated_class())
    c.modify(); prop(c,'tags',[species]); prop(c,'specimen_id',species)
    tactic=c.get_editor_property('creature_tactics')
    tactic.modify()
    bounds=tactic.get_editor_property('body_mesh').get_bounds()
    size=V(20,14,12.5) if young else V(40,28,25)
    scale=V(*(a/(2*b) for a,b in zip(size.to_tuple(),bounds.box_extent.to_tuple())))
    prop(tactic,'body_size',scale); prop(tactic,'body_offset',V(0,0,(bounds.box_extent.z-bounds.origin.z)*scale.z))
    prop(tactic,'body_material',materials['Young' if young else 'Shell'])
    body=c.get_editor_property('body')
    body.modify()
    body.set_sphere_radius(9 if young else 18)
    assert u.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp,False)
    s=spawn(u.JTSPlanetEnemySettlement,'Brood',18,16,18,tags=['Mars']) if young else settlement
    pose(s,18,16,22)
    prop(s,'enemy_class',bp.generated_class())
    anchors=[]
    paths=routes
    if young:
        paths=[]
        for x,y,w,d in nests:
            columns=6 if w>5 else 3
            for j in range(columns):
                for side in (-1,1):
                    paths.append([(x+((j+.5)/columns-.5)*w,y+side*.21*d)])
        # Small broods beside the patrol loops can hear local calls without waking a distant nest.
        for route in routes[:5]:
            x,y=route[0]
            for dx in (-.36,.36):
                for dy in (-.27,.27):
                    paths.append([(x+dx,y+dy)])
    for i,path in enumerate(paths):
        if not young and i<5:
            signed=sum(x*path[(j+1)%len(path)][1]-y*path[(j+1)%len(path)][0] for j,(x,y) in enumerate(path))
            if (signed<0)!=(i in (0,2,4)):
                path=[path[0],*path[:0:-1]]
        anchor=spawn(u.TargetPoint,('J' if young else 'A')+str(i+1),*path[0],8,tags=['LouseShuttle'] if not young and i in (5,6) else [])
        anchors.append(anchor)
        if not young:
            for j,(x,y) in enumerate(path):
                wp=spawn(u.TargetPoint,'P%d_%02d'%(i+1,j),x,y,5,tags=['PatrolPoint',str(j)])
                wp.attach_to_actor(anchor,'',*[u.AttachmentRule.KEEP_WORLD]*3,False)
    prop(s,'spawn_anchors',anchors); prop(s,'enemy_count',len(anchors))
    prop(s,'maintain_population',True); prop(s,'individual_respawn_delay',60)
    prop(s,'suppression_flag','None'); prop(s,'reduction_flag','None')
# Aim the editor viewport into the new hall.
eye=world(18,1.3,233)
A.select_nothing()
L.editor_set_game_view(True)
view=u.MathLibrary.make_rot_from_xz(world(18,22,120)-eye,floor.get_actor_up_vector())
u.get_editor_subsystem(u.UnrealEditorSubsystem).set_level_viewport_camera_info(eye,view)
assert L.save_current_level()
print('B1 screening hall saved')

