"""Align the existing SpaceWorld B1 hall with the screening-room plan."""
import math
import re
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
assert '/L_SpaceWorld.' in floor.get_path_name() and not u.EditorLevelLibrary.get_pie_worlds(False)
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
materials['Fog']=E.load_asset(folder+'/M_SporeMist') if E.does_asset_exist(folder+'/M_SporeMist') else material('SporeMist',(.105,.137,.096),True)
materials['Glass']=u.load_asset('/Game/Space/Planets/MarsSystem/Chapter/Access/CentralShaft/M_CSL_ClearObservationGlass')
# Use the B1 spoke on the hub's local tangent plane. The curved approach ends
# at the south threshold. The deck normal points outwards at its centre.
hub = actors['MC_S22_Hub_Floor']
center = parent.get_actor_location()
radial = hub.get_actor_location() - center
radius = radial.length()
up = radial / radius
angle = math.radians(-144)
north = hub.get_actor_forward_vector()*math.cos(angle) + hub.get_actor_right_vector()*math.sin(angle)
west = hub.get_actor_forward_vector()*math.sin(angle)-hub.get_actor_right_vector()*math.cos(angle)
deck_radius = radius + 55.7
entry = 4865.

def arc(s):
    a = s/radius
    normal = up*math.cos(a) + north*math.sin(a)
    return u.Transform(center+normal*deck_radius, u.MathLibrary.make_rot_from_zx(normal,west))

threshold = arc(entry)
frame = arc(entry + radius*math.asin(1600/deck_radius))
frame.translation = threshold.translation
def world(x,y,z):
    # b1.html uses metres east and north from the inside southwest corner.
    return u.MathLibrary.transform_location(frame,V(1800-x*100,y*100,z))

def pose(a,x,y,z,yaw=0,pitch=0):
    a.modify()
    rot = u.MathLibrary.transform_rotation(frame, u.Rotator(yaw=yaw,pitch=pitch))
    a.set_actor_location_and_rotation(world(x,y,z),rot,False,True)
    return a

def on_arc(name,s,x=0,z=0,yaw=0,pitch=0):
    t = arc(s)
    a = actors[name]
    a.modify()
    a.set_actor_location_and_rotation(u.MathLibrary.transform_location(t,V(x,0,z)),
        u.MathLibrary.transform_rotation(t,u.Rotator(yaw=yaw,pitch=pitch)),False,True)
    return a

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

# Replace the superseded annex, double shell and straight airlock only in B1.
def remove(name):
    actor = actors.pop(name,None)
    if actor:
        assert A.destroy_actor(actor), name

liner = actors['MC_V3_Hall_B1_Liner']
liner.modify()
research = '/Game/Space/Planets/MarsSystem/Mars/ResearchRooms/Meshes/'
def module(name):
    asset = E.load_asset(research+'SM_'+name)
    assert asset,name
    return asset

liner.static_mesh_component.set_static_mesh(module('Transit_Screening'))
on_arc('MC_B1_LabAccess',3795,yaw=-90)
on_arc('MC_MVP_B1_WaistLamp',4430,-225,24)
for i,s in enumerate((4070,4595)):
    pre = 'MC_BL_B1_Airlock'
    on_arc(pre+'_%d_Cassette'%i,s,z=535)
    on_arc(pre+'_%d_Light'%i,s,z=490,yaw=90,pitch=-90)
    side = -1 if i==0 else 1
    on_arc(pre+'Egress_%d_Marker'%i,s,side*300,82,180 if side>0 else 0)
    on_arc(pre+'Egress_%d_Light'%i,s,side*279,82,180 if side>0 else 0,-18)
airlock=on_arc('MC_B1_Airlock_Zone',(entry+3795)/2,z=235)
airlock.bounds.set_box_extent(V(345,563,305))
prop(airlock,'floor_actors',[liner])
prop(airlock,'use_deck_gravity',False)
for name in list(actors):
    if (name.startswith(('MC_MBA_B1_', 'MC_Joint_B1_', 'MC_V3_B1_ShellCorner_', 'MC_V3_B1_Control_ShellCorner_', 'MC_V3_B1_Airlock_', 'MC_R2_B1_WallMark_',
                         'MC_S22_B1_Airlock_', 'MC_S22_B1_Control_', 'MC_S22_B1_RampPillar_',
                         'MC_S22_B1_N_', 'MC_S22_B1_E_', 'MC_S22_B1_W_', 'MC_S22_B1_S_Outer',
                         'MC_BL_B1_AnnexColumn','MC_BL_B1_AnnexTransferGirder'))
        or name in ('MC_S22_B1_OuterFloor','MC_S22_B1_OuterRoof','MC_R_Supervisor_Desk1')):
        remove(name)

def slab(name,x,y,z,w,d,h):
    a=pose(actors['MC_S22_B1_'+name],x,y,z)
    a.set_actor_scale3d(V(w,d,h))
slab('Floor',18,16,-20,36,32,.4)
slab('Roof',18,16,820,36.4,32.4,.4)
for suffix,x in [('0Side',7.8),('End',28.2)]:
    slab('S_Inner_'+suffix,x,-.1,400,15.6,.2,8)
slab('S_Inner_0Header',18,-.1,612,4.8,.2,3.76)
zone=pose(actors['MC_B1_Zone'],18,16,390)
zone.bounds.set_box_extent(V(1800,1600,415))
prop(zone,'floor_actors',[floor])
prop(zone,'tags',['PlanetSurfaceContent','ScreeningHall'])
prop(zone,'display_name','B1 孢子培养与样本初筛大厅')
control=pose(actors['MC_B1_Control_Zone'],18,30.2,175)
control.bounds.set_box_extent(V(545,174,192))
prop(control,'floor_actors',[floor])
hall_depth=32
door_y=28.4
control_depth=hall_depth-door_y
control_mid_y=(hall_depth+door_y)/2
for name,x,y,w,d in [('West',-.1,hall_depth/2,20,hall_depth*100),('East',36.1,hall_depth/2,20,hall_depth*100),('North',18,hall_depth+.1,3640,20)]:
    mesh('Wall'+name,x,y,410,(w,d,820),'Metal')
for i,x in enumerate((12.48,23.52)):
    mesh('ControlReturn'+str(i),x,control_mid_y,410,(14,control_depth*100,820),'Metal',tags=['LouseBarrier'])
mesh('ControlCeiling',18,control_mid_y,362,(1104,control_depth*100,14),'Metal',tags=['HallRadarControl'])
for i,x in enumerate((14.52,21.48)):
    mesh('WindowSill'+str(i),x,door_y,55,(408,15,110),'Metal',tags=['LouseBarrier'])
    mesh('Window'+str(i),x,door_y,180,(408,12,140),'Glass')
    mesh('WindowHeader'+str(i),x,door_y,535,(408,15,570),'Metal')
door=spawn(u.JTSAutomaticAccessDoor,'ControlDoor',18,door_y,0,90)
prop(door,'player_toggles_door',True)
for c,offset,scale in [(door.left_leaf,(0,-72,132),(.14,1.44,2.64)),(door.right_leaf,(0,72,132),(.14,1.44,2.64))]:
    c.set_static_mesh(cube); c.set_material(0,materials['Rack'])
    c.set_relative_location(V(*offset),False,False); c.set_relative_scale3d(V(*scale))
prop(door,'leaf_travel',V(0,150,0))
prop(door,'safety_half_extents',V(110,160,180))
mesh('DoorHeader',18,door_y,542,(288,18,556),'Metal')
# Keep the functional screens and dock on the original terminal. Its top
# screen reaches 214 cm before scaling, above the 175.5 cm desk mesh.
terminal=pose(actors['MC_B1_ControlTerminal'],18,31.15,0)
terminal.set_actor_scale3d(V(210/320,105/116.2,155/214))
for name,x in [('TerminalSlot',0),('SlotRail_-1',-23),('SlotRail_1',23)]:
    a=actors['MC_B1_'+name]
    pose(a,18-x*(2.1/320),31.15-.17*105/116.2,(103 if x==0 else 105)*155/214)
    a.set_actor_scale3d(terminal.get_actor_scale3d()*(V(.04,.32,.06) if x else V(.43,.28,.02)))
pose(actors['MC_B1_TerminalTaskLight'],18,30.25,271)
for name,x,w,m,angle in [('Dual',14.65,175,module('B3_FuturisticConsoleMediumA'),180),
                         ('Triple',21.35,200,terminal.mesh.static_mesh,0)]:
    a=spawn(u.StaticMeshActor,'Workstation'+name,x,31.15,0,angle,['JTS.NoWallClimb'])
    c=a.static_mesh_component
    c.set_static_mesh(m)
    bounds=m.get_bounding_box()
    a.set_actor_scale3d(V(w,95,145)/(bounds.max-bounds.min))
    c.set_collision_profile_name('BlockAll')

# Bring the original ceiling lights, supports and fault indicators inside the new envelope.
for i,y in enumerate((3,9.2,15.4,21.6,27.6)):
    for j,x in enumerate((6,18,30)):
        prefix='MC_BL_B1_Bay_%d_%d_'%(i,j)
        pose(actors[prefix+'Cassette'],x,y,797)
        light=pose(actors[prefix+'Light'],x,y,741,90,-90)
        # Same fixture count now covers only 36 x 32 metres.
        light.get_component_by_class(u.LightComponent).set_intensity(1880)
for i in range(2):
    x=(9,27)[i]
    pose(actors['MC_BL_B1_LongitudinalGirder_'+str(i)],x,16,795,90).set_actor_scale3d(V(32,1.35,1.15))
    x=(14.7,21.3)[i]
    pose(actors['MC_BL_B1_Annex_%d_Cassette'%i],x,30.2,354)
    pose(actors['MC_BL_B1_Annex_%d_Light'%i],x,30.2,313,90,-90)
    x=(4.5,31.5)[i]
    y=(6.5,24.8)[i]
    pose(actors['MC_BL_B1_DamagedCassette_'+str(i)],x,y,797)
    pose(actors['MC_R2_B1_Flicker_'+str(1+i*3)],x,y,756)
    x=(14.8,21.2)[i]
    pose(actors['MC_BL_B1_EntryJamb_%d_Marker'%(i*2)],x,.02,61)
    pose(actors['MC_BL_B1_EntryJamb_%d_Light'%(i*2)],x,.16,59,90)
for i,y in enumerate((6,16,26)):
    pose(actors['MC_BL_B1_TransverseGirder_'+str(i)],18,y,788).set_actor_scale3d(V(36,1.35,1.14))
pose(actors['MC_R2_B1_BeaconBracket'],18,28.21,308)
pose(actors['MC_R2_B1_Beacon'],18,28.04,308)
pose(actors['MC_Audio_B1Hum'],18,16,515)

# Project SVG centres and clockwise rotations at 25 pixels/metre.
# Width, depth and height come from the B1_Assets target dimensions (cm).
low=[(490,688,230,110,80,6),(416,704,68,68,85,-14),(654,666,180,100,85,-8),
     (278,666,200,110,82,10),(334,494,230,110,85,-24),(538,524,144,85,68,14),
     (644,432,210,110,85,-10),(774,442,175,100,82,6),(198,428,180,100,85,0),
     (356,226,210,110,85,6),(592,222,210,110,85,-6),(778,206,170,95,80,10),
     (490,170,170,95,80,0)]
high=[(712,630,125,115,165,-8),(394,452,210,155,165,-24),
      (580,388,180,160,165,-10),(301,192,165,165,170,0)]

def plan(x,y):
    return (x-40)/25,(830-y)/25

for group,items in [('G',low),('H',high)]:
    for i,(x,y,w,d,h,angle) in enumerate(items,1):
        x,y=plan(x,y)
        key=group+str(i)
        solid=mesh(key,x,y,h/2,(w,d,h),'Low' if group=='G' else 'High',angle,tags=['LousePlatform'])
        def part(label,ox,oy,z,dims,mat,shape=None):
            a=math.radians(angle)
            return mesh(key+label,x-(ox*math.cos(a)-oy*math.sin(a))/100,
                y+(ox*math.sin(a)+oy*math.cos(a))/100,z,dims,mat,angle,shape,False)
        if key in ('G2','G6'):
            # Keep a single stable jump surface for the pair of overturned chairs.
            for old in list(actors):
                if old.startswith(tuple('MC_B1_Screening_'+key+s for s in ('Top','Leg','Edge'))):
                    remove(old)
            solid.static_mesh_component.set_visibility(False)
            solid.static_mesh_component.set_hidden_in_game(True)
            for j,dx in enumerate([0] if key=='G2' else [-38,38]):
                def chair(label,px,py,pz,dims,mat):
                    if key=='G6':
                        py,pz=pz-42.5,34-py
                        dims=(dims[0],dims[2],dims[1])
                    part('Chair%d%s'%(j,label),px+dx,py,pz,dims,mat)
                chair('Seat',0,0,49,(61,55,12),'Low')
                chair('Back',0,29,65,(58,10,40),'Rack')
                chair('Post',0,0,25,(11,11,40),'Metal')
                chair('Base',0,0,4,(68,68,8),'Metal')
                for side in (-1,1):
                    chair('Arm'+str(side),side*30,0,59,(7,39,14),'Metal')
            continue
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
            part('EdgeX'+str(side),0,side*(d/2-2),h-1,(w,4,2),'Metal' if group=='G' else 'Rim')
            part('EdgeY'+str(side),side*(w/2-2),0,h-1,(4,d,2),'Metal' if group=='G' else 'Rim')
        # Remove the obsolete full-width trim if reauthoring an earlier blockout.
        old=actors.get('MC_B1_Screening_'+key+'Lip')
        if old: A.destroy_actor(old)
# Full runs end at the side walls, with an uninterrupted 60 cm crawl space.
for i,(px,py,w,d,h,rot) in enumerate([(221,321,1420,155,300,0),(827,321,880,150,290,0),
                                     (140,555,768,150,290,24),(835,555,825,150,300,22)],1):
    x,y=plan(px,py)
    angle=math.radians(rot)
    inset=(w*math.cos(angle)+d*abs(math.sin(angle)))/200
    x=max(inset,min(36-inset,x))
    mesh('Rack'+str(i),x,y,(h+60)/2,(w,d,h-60),'Rack',rot,tags=['HallRadarRack'])
    for end in (-1,1):
        dx=(w/2-8)*end/100
        mesh('Rack%dFoot%d'%(i,end),x-dx*math.cos(angle),y+dx*math.sin(angle),30,(12,d,60),'Metal',rot)

# Keep the live power/key requirements and fan controller bindings.
fan_y=[plan(0,y)[1] for y in (202.5,427.5,662.5)]
for i,y in enumerate(fan_y,1):
    for side,direction in [('L',1),('R',-1)]:
        key=str(i)+side
        def inward(m):
            return m if direction>0 else 36-m
        fan=pose(actors['MC_B1_Screening_Fan'+key],inward(.68),y,111,180 if direction>0 else 0)
        mesh('FanMount'+key,inward(.26),y,111,(52,46,60),'Metal')
        rear=mesh('FanHousing'+key,inward(.32),y,251,(220,220,64),'Metal',shape=cylinder)
        rear.add_actor_local_rotation(u.Rotator(pitch=90),False,True)
        hub=mesh('FanRotor'+key,inward(.73),y,251,(24,48,48),'Rack',shape=sphere,block=False)
        for b in range(3):
            blade=mesh('FanBlade'+key+str(b),inward(.71),y,251,(8,206,17),'Rim',block=False)
            blade.add_actor_local_rotation(u.Rotator(roll=b*60),False,True)
            if blade.get_attach_parent_actor()!=hub:
                blade.attach_to_actor(hub,'',*[u.AttachmentRule.KEEP_WORLD]*3,False)
        prop(fan,'powered_actors',[hub])
    pose(actors['MC_B1_Screening_Pair'+str(i)],18,y,310)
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
for n,lo,hi in [('South',0,4.8),('SM',8.6,14.2),('MN',18,23.2),('North',27,door_y)]:
    fog_tile(n,0,36,lo,hi,'')
for n,lo,hi in [('NW',0,12.48),('NE',23.52,36)]:
    fog_tile(n,lo,hi,door_y,hall_depth,'')
for i,y in enumerate(fan_y,1):
    for k,x0,x1,flag in [('L',0,2.5,'B1Vent%dL'%i),('C',2.5,33.5,'B1Air%d'%i),('R',33.5,36,'B1Vent%dR'%i)]:
        fog_tile(str(i)+k,x0,x1,y-1.9,y+1.9,flag)
# Editable route points live under the corresponding settlement spawn anchor.
# The red loops start at their diagram markers. Blue rack uprights are
# outside the two shuttle paths. Bend P6 slightly west around the G9 cart.
routes=[
 [(360,150),(448,192),(542,191),(650,191),(650,264),(460,272),(350,282),(260,242),(248,150)],
 [(478,486),(456,396),(326,392),(296,420),(282,517),(356,551)],
 [(630,342),(698,390),(822,414),(822,480),(724,476),(598,468),(534,416),(526,346)],
 [(257,612),(218,710),(348,756),(386,644),(542,652),(586,514),(502,491),(460,596)],
 [(758,588),(766,672),(690,714),(598,702),(606,626),(672,582)],
 [(186,126),(212,221),(226,322),(210,384),(164,407),(162,449),(176,555),(184,744)],
 [(818,746),(787,624),(797,546),(795,493),(733,481),(729,418),(756,322),(739,231),(741,173),(822,126)]]
routes=[[plan(x,y) for x,y in path] for path in routes]
nests=[(*plan(x,y),w/25,d/25) for x,y,w,d in
       [(108,781,128,90),(872,781,128,90),(193,77,298,86),(787,77,298,86)]]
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
    size=V(40,30,25) if young else V(80,56,42)
    scale=V(*(a/(2*b) for a,b in zip(size.to_tuple(),bounds.box_extent.to_tuple())))
    prop(tactic,'body_size',scale); prop(tactic,'body_offset',V(0,0,(bounds.box_extent.z-bounds.origin.z)*scale.z))
    prop(tactic,'body_material',materials['Young' if young else 'Shell'])
    body=c.get_editor_property('body')
    body.modify()
    body.set_sphere_radius(12 if young else 21)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp,False)
    s=spawn(u.JTSPlanetEnemySettlement,'Brood',18,16,18,tags=['Mars']) if young else settlement
    pose(s,18,16,22)
    prop(s,'enemy_class',bp.generated_class())
    anchors=[]
    paths=routes
    if young:
        paths=[]
        # Keep the original brood counts independent of the nest footprint.
        for (x,y,w,d),columns in zip(nests,(3,3,6,6)):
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
# Remove only previously generated route points no longer used by the seven patrols.
for n in sorted(actors,reverse=True):
    match=re.fullmatch(r'MC_B1_Screening_([PAJ])(\d+)(?:_(\d+))?',n)
    if match:
        kind,index,point=match.groups()
        count=len(anchors) if kind=='J' else len(routes)
        if int(index)>count or (kind=='P' and int(point)>=len(routes[int(index)-1])):
            remove(n)

assert L.save_current_level()
print('B1 screening hall saved')
