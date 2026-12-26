"""Reauthor just the screening hall in L_SpaceWorld, after import_b1_kit.py."""
import math
import re
import unreal as u

A = u.get_editor_subsystem(u.EditorActorSubsystem)
L = u.get_editor_subsystem(u.LevelEditorSubsystem)
E = u.EditorAssetLibrary
V = u.Vector
prop = lambda obj, name, value: obj.set_editor_property(name, value)
folder = '/Game/Space/Planets/MarsSystem/Mars/ScreeningHall'
actors = {a.get_actor_label(): a for a in A.get_all_level_actors()}
floor = actors['MC_S22_B1_Floor']
assert '/L_SpaceWorld.' in floor.get_path_name() and not u.EditorLevelLibrary.get_pie_worlds(False)
parent = floor.get_attach_parent_actor()
cube = u.load_asset('/Engine/BasicShapes/Cube')

def kit(n):
    asset=E.load_asset(folder+'/Kit/'+n)
    assert asset,n
    return asset

materials={n:E.load_asset(folder+'/M_'+n) for n in ('Metal','Rack')}
materials['Fog']=kit('M_B1_Mist')
materials['Glass']=u.load_asset('/Game/Space/Planets/MarsSystem/Chapter/Access/CentralShaft/M_CSL_ClearObservationGlass')
hall_depth=48.
door_y=42.4
control_depth=hall_depth-door_y
control_mid_y=(hall_depth+door_y)/2
fan_y=[hall_depth*f/6 for f in (5,3,1)]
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
frame = arc(entry + radius*math.asin(hall_depth*50/deck_radius))
frame.translation = threshold.translation
def world(x,y,z):
    # Metres east/north from the inside southwest corner. Local X is west.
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
        assert a,key
        a.set_actor_label(key)
        a.set_folder_path('Mars/B1/ScreeningHall')
        actors[key]=a
    a.modify()
    if isinstance(a,u.StaticMeshActor):
        a.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
    if isinstance(a,u.PointLight):
        a.get_component_by_class(u.PointLightComponent).set_mobility(u.ComponentMobility.MOVABLE)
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

def art(n,model,x,y,z=0,yaw=0,scale=(1,1,1),block=False,roll=0):
    a=spawn(u.StaticMeshActor,'Kit_'+n,x,y,z,yaw,['JTS.NoWallClimb'])
    c=a.static_mesh_component
    c.modify()
    c.set_static_mesh(kit('SM_B1_'+model))
    c.set_collision_profile_name('BlockAll' if block else 'NoCollision')
    if roll:a.add_actor_local_rotation(u.Rotator(roll=roll),False,True)
    a.set_actor_scale3d(V(*scale))
    return a

def match_panels(terminal):
    parts={c.get_name():c for c in terminal.get_components_by_class(u.SceneComponent)}
    scale=terminal.get_actor_scale3d()
    for sign,bezel,display in [(-1,'LeftScreen','LeftScreenContent'),(0,'ScreenMesh','ScreenContent'),(1,'RightScreen','RightScreenContent')]:
        tilt=math.radians(14*sign)
        def face(d):
            return V(sign*74.-d*math.sin(tilt),(24 if sign else 31)-d*math.cos(tilt),122.)/scale
        width,height=(51.,42.) if sign else (90.,54.)
        w,h=(320.,224.) if sign else (480.,270.)
        plate=parts[bezel]
        panel=parts[display]
        for c,p,r in [(plate,face(4.15),V(width/100,.008,height/100)/scale),
                      (panel,face(4.93),V(1.,width/w/scale.y,height/h/scale.z))]:
            c.modify()
            c.set_relative_location(p,False,True)
            c.set_relative_scale3d(r)

def fit_practical_lights():
    # Each fill belongs to an existing ceiling circuit and draws no dynamic shadow.
    circuit=actors['MC_V3_BM_MainLightingCircuit']
    circuit.modify()
    banks=list(circuit.get_editor_property('main_banks'))
    def fill(n,x,y,z,watts,radius,rgb,row):
        a=spawn(u.PointLight,'Fill_'+n,x,y,z)
        c=a.get_component_by_class(u.PointLightComponent)
        c.modify()
        prop(c,'component_tags',['JTS.Indoor.Accent'])
        prop(c,'intensity_units',u.LightUnits.LUMENS)
        c.set_cast_shadows(False)
        c.set_attenuation_radius(radius)
        c.set_source_radius(84.)
        c.set_light_color(u.LinearColor(*rgb,1.),False)
        c.set_intensity(watts)
        ref=actors['MC_BL_B1_Bay_%d_1_Light'%row]
        bank=next(b for b in banks if ref in b.get_editor_property('lights'))
        lamps=list(bank.get_editor_property('lights'))
        if a not in lamps:prop(bank,'lights',lamps+[a])
    for i,y in enumerate(fan_y):
        for j,x in enumerate((8.7,26.8)):
            fill('Beam%d%d'%(i,j),x,y,573,638.,1060.,(.68,.89,1.),4-2*i)
    fill('Entry',18,1.34,320,315.,590.,(.73,.89,1.),0)
    fill('Control',18,39.7,341,355.,665.,(.82,.94,1.),4)
    prop(circuit,'main_banks',banks)

def fit_airlock_trim(door):
    # Fit the vertical door edges between the two end plates. The cross-brace
    # laps the glass and the jamb stops below the sill on the moving leaves.
    parts={c.get_name():c for c in door.get_components_by_class(u.StaticMeshComponent)}
    for side in ('Left','Right'):
        for name,z,height in ((side+'Nose',183,122),(side+'OuterEdge',183,122),('ArmorJamb'+side,167,338)):
            c=parts[name]
            c.modify()
            tr=c.get_relative_transform()
            c.set_relative_location(V(tr.translation.x,tr.translation.y,z),False,True)
            c.set_relative_scale3d(V(tr.scale3d.x,tr.scale3d.y,height*.01))
        glass=parts[side+'Vision']
        glass.modify()
        glass.set_relative_scale3d(V(.16,1.48,1.24))
        bar=parts[side+'CrossBrace']
        bar.modify()
        bar.set_relative_scale3d(V(.53,1.60,.08))

def fit_cassettes():
    shell=kit('SM_B1_Cassette')
    for name,a in actors.items():
        if name.startswith(('MC_BL_B1_','MC_BL_Hub_LinkB1_')) and 'Cassette' in name:
            c=a.static_mesh_component
            if c.static_mesh!=shell:
                assert c.static_mesh.get_name()=='SM_BL_CeilingCassette'
                c.modify()
                c.set_static_mesh(shell)

def fit_screening_hall():
    fit_cassettes()
    fit_practical_lights()
    match_panels(actors['MC_B1_ControlTerminal'])
    for name in ('LeftClamp','RightClamp'):
        jaw=next(c for c in actors['MC_B1_ControlTerminal'].get_components_by_class(u.StaticMeshComponent) if c.get_name()==name)
        jaw.modify()
        jaw.set_static_mesh(kit('SM_B1_'+name))
        prop(jaw,'override_materials',[])
    art('Observation','ObservationFrame',18,door_y-.12)
    for i,x in enumerate((12.62,23.38)):
        art('SideWall'+str(i),'ConsoleWall',x,control_mid_y,0,-90 if i==0 else 90)
    for i,y in enumerate(fan_y,1):
        art('Overhead'+str(i),'Manifold',18,y)
        for s,x in [('L',.315),('R',35.685)]:
            art('Pressure'+str(i)+s,'FanShroud',x,y,0,-90 if s=='L' else 90)

def hull(n,x,y,z,dim,rot,tags):
    # Simple collision and analytic stack/radar footprints share the same bounds.
    a=mesh(n,x,y,z,dim,'Metal',rot,tags=tags)
    a.static_mesh_component.set_visibility(False)
    a.static_mesh_component.set_hidden_in_game(True)
    a.static_mesh_component.set_cast_shadow(False)
    return a

# Retire blockout trim, preserving the existing gameplay actors and their references.
for label in list(actors):
    if re.fullmatch(r'MC_B1_Screening_(?:[GH]\d+\D.+|Egg\d+_\d+|FanBlade\d[LR]\d|Rack\dFoot-?1)',label):
        remove(label)
liner = actors['MC_V3_Hall_B1_Liner']
liner.modify()
research = '/Game/Space/Planets/MarsSystem/Mars/ResearchRooms/Meshes/'
def module(name):
    asset = E.load_asset(research+'SM_'+name)
    assert asset,name
    return asset

def fit_transfer_skin(liner):
    # Preserve the original complex collision and zone references along the arc.
    shell=liner.static_mesh_component
    shell.modify()
    shell.set_static_mesh(module('Transit_Screening'))
    shell.set_visibility(False)
    shell.set_hidden_in_game(True)
    shell.set_cast_shadow(False)
    skin=art('Transit','Transit',18,0)
    skin.set_actor_transform(liner.get_actor_transform(),False,True)

fit_transfer_skin(liner)
fit_airlock_trim(on_arc('MC_B1_LabAccess',3795,yaw=-90))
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
slab('Floor',18,24,-20,36,48,.4)
slab('Roof',18,24,820,36.6,48.6,.4)
for suffix,x in [('0Side',7.8),('End',28.2)]:
    slab('S_Inner_'+suffix,x,-.1,400,15.6,.2,8)
slab('S_Inner_0Header',18,-.1,612,4.8,.2,3.76)
zone=pose(actors['MC_B1_Zone'],18,24,390)
zone.bounds.set_box_extent(V(1800,2400,415))
prop(zone,'floor_actors',[floor])
prop(zone,'tags',['PlanetSurfaceContent','ScreeningHall'])
prop(zone,'display_name','B1 孢子培养与样本初筛大厅')
control=pose(actors['MC_B1_Control_Zone'],18,control_mid_y,175)
control.bounds.set_box_extent(V(545,control_depth*50-6,192))
prop(control,'floor_actors',[floor])
for a in (zone,control):
    pp=pose(actors['IL_PP_'+a.get_actor_label()],18,24 if a==zone else control_mid_y,390 if a==zone else 175)
    pp.set_actor_scale3d(a.bounds.get_scaled_box_extent()/100)
for name,x,y,w,d in [('West',-.1,hall_depth/2,20,hall_depth*100),('East',36.1,hall_depth/2,20,hall_depth*100),('North',18,hall_depth+.1,3640,20)]:
    mesh('Wall'+name,x,y,410,(w,d,820),'Metal')
for i,x in enumerate((12.48,23.52)):
    mesh('ControlReturn'+str(i),x,control_mid_y,404,(14,control_depth*100,802),'Metal',tags=['LouseBarrier'])
mesh('ControlCeiling',18,control_mid_y,362,(1097,control_depth*100-11,14),'Metal',tags=['HallRadarControl'])
for i,x in enumerate((14.52,21.48)):
    mesh('WindowSill'+str(i),x,door_y,54,(408,15,112),'Metal',tags=['LouseBarrier'])
    mesh('Window'+str(i),x,door_y,180,(408,12,140),'Glass')
    mesh('WindowHeader'+str(i),x,door_y,535,(408,15,570),'Metal')
door=spawn(u.JTSAutomaticAccessDoor,'ControlDoor',18,door_y,0,90,['LouseBarrier'])
prop(door,'player_toggles_door',True)
for c,x in [(door.left_leaf,-72),(door.right_leaf,72)]:
    c.modify()
    c.set_static_mesh(kit('SM_B1_DoorLeaf'))
    prop(c,'override_materials',[])
    c.set_relative_location_and_rotation(V(0,x,132),u.Rotator(yaw=-90),False,True)
    c.set_relative_scale3d(V(1,1,1))
prop(door,'leaf_travel',V(0,150,0))
prop(door,'safety_half_extents',V(110,160,180))
mesh('DoorHeader',18,door_y,542,(288,18,556),'Metal')
art('Entry','Casing',18,door_y-.08)
art('EntryTop','Lintel',18,door_y-.14,0,scale=(.31,1,1))
art('Deck','Floor',18,24,1)
art('Ceiling','Roof',18,24,798)
for i in range(12):
    for side in (0,1):
        art('Flank%d_%d'%(side,i),'Liner',.07 if side==0 else 35.93,2+4*i,0,-90 if side==0 else 90)
# Butt the short end bays against the side tracks, clear of their diagonal braces.
for i in range(9):
    end=1 if i==0 else -1 if i==8 else 0
    art('Rear%d'%i,'Liner',2+4*i+.22*end,47.93,scale=(1-.11*abs(end),1,1))
for i in range(4):
    for side in (0,1):
        end=1 if (side,i)==(0,0) else -1 if (side,i)==(1,3) else 0
        art('South%d_%d'%(side,i),'Liner',1.95+3.9*i+20.4*side+.22*end,.07,0,180,(.975-.11*abs(end),1,1))
# Keep the three functioning readouts and the animated communicator cradle.
ty=hall_depth-.95
terminal=pose(actors['MC_B1_ControlTerminal'],18,ty,0)
scale=V(210/320,105/116.2,155/214)
terminal.set_actor_scale3d(scale)
terminal.mesh.modify()
terminal.mesh.set_static_mesh(kit('SM_B1_MainConsole'))
terminal.mesh.set_relative_scale3d(V(1,1,1)/scale)
prop(terminal.mesh,'override_materials',[])
for name,x in [('TerminalSlot',0),('SlotRail_-1',-25),('SlotRail_1',25)]:
    a=pose(actors['MC_B1_'+name],18-x*scale.x/100,ty-.17*scale.y,(107 if x==0 else 109)*scale.z)
    a.set_actor_scale3d(scale*(V(.04,.32,.06) if x else V(.43,.28,.02)))
pose(actors['MC_B1_TerminalTaskLight'],18,ty-.88,271)
for name,x in [('Dual',14.65),('Triple',21.35)]:
    a=spawn(u.StaticMeshActor,'Workstation'+name,x,ty,0,0,['JTS.NoWallClimb'])
    a.set_actor_scale3d(V(1,1,1))
    c=a.static_mesh_component
    c.modify()
    c.set_static_mesh(kit('SM_B1_'+name))
    prop(c,'override_materials',[])
    c.set_collision_profile_name('BlockAll')

# Existing lighting is bound to BM charge. Retain the power groups and damaged fixtures.
for i,y in enumerate((4.7,13.3,22,30.6,37.9)):
    for j,x in enumerate((6,18,30)):
        prefix='MC_BL_B1_Bay_%d_%d_'%(i,j)
        pose(actors[prefix+'Cassette'],x,y,797)
        lamp=pose(actors[prefix+'Light'],x,y,741,90,-90).get_component_by_class(u.LightComponent)
        lamp.modify()
        lamp.set_intensity(1020 if j==1 else 960)
        lamp.set_editor_properties(dict(use_temperature=True,temperature=5900 if i in (0,4) else 7200))
for i in range(2):
    x=(9,27)[i]
    pose(actors['MC_BL_B1_LongitudinalGirder_'+str(i)],x,24,795,90).set_actor_scale3d(V(48,1.35,1.15))
    x=(14.7,21.3)[i]
    pose(actors['MC_BL_B1_Annex_%d_Cassette'%i],x,control_mid_y,354)
    pose(actors['MC_BL_B1_Annex_%d_Light'%i],x,control_mid_y,313,90,-90)
    x=(4.5,31.5)[i]
    y=(9.95,36.6)[i]
    pose(actors['MC_BL_B1_DamagedCassette_'+str(i)],x,y,797)
    pose(actors['MC_R2_B1_Flicker_'+str(1+i*3)],x,y,756)
    x=(14.8,21.2)[i]
    pose(actors['MC_BL_B1_EntryJamb_%d_Marker'%(i*2)],x,.02,61)
    pose(actors['MC_BL_B1_EntryJamb_%d_Light'%(i*2)],x,.16,59,90)
for i,y in enumerate(fan_y):
    pose(actors['MC_BL_B1_TransverseGirder_'+str(i)],18,y,788).set_actor_scale3d(V(36,1.35,1.14))
pose(actors['MC_R2_B1_BeaconBracket'],18,door_y-.44,308)
pose(actors['MC_R2_B1_Beacon'],18,door_y-.61,308)
pose(actors['MC_Audio_B1Hum'],18,24,515)

# 115 cm jump. Four short transfers climb another 80-85 cm. The two cross aisles
# use opposed offsets so sprinting due north hits a sealed cabinet in each half.
low=[
    ('Registry',18,4.8,230,110,80,6),('TaskSeat',14.5,7.6,68,68,85,-14),
    ('SampleCart',24.1,10.5,180,100,85,-7),('ToolChest',9.3,10.7,200,110,82,10),
    ('Scope',11.8,19.1,230,110,85,-9),('Seats',18.9,18.8,144,85,68,14),
    ('Culture',23.6,23.2,210,110,85,-6),('Pipette',30,22,175,100,82,6),
    ('SampleCart',5.5,24.3,180,100,85,0),('Balance',11.8,35.5,210,110,85,7),
    ('Balance',22.6,36,210,110,85,-6),('Buffer',29.6,38,170,95,80,10),
    ('Buffer',18,39.8,170,95,80,0),
    ('Buffer',22.9,15.5,170,95,80,-13),('Culture',15.4,25.3,210,110,85,6),
    ('ToolChest',12,29.6,200,110,82,9),('SampleCart',28.4,27.45,180,100,85,-15),
    ('Registry',18.2,33.6,230,110,80,-7),('Buffer',5.2,17.6,170,95,80,5),
    ('Buffer',30.7,10,170,95,80,-9),('ToolChest',5.6,37.7,200,110,82,9)]
high=[
    ('Incubator',25.4,12,125,115,165,-7),('Biosafety',13.4,20.95,210,155,165,-9),
    ('Centrifuge',22.65,25.05,180,160,165,-6),('Autoclave',10.55,37.25,165,165,170,0)]
for group,items in [('G',low),('H',high)]:
    for i,(name,x,y,w,d,h,angle) in enumerate(items,1):
        key=group+str(i)
        hull(key,x,y,h/2,(w,d,h),angle,['LousePlatform'])
        if name=='Seats':
            for s in (-1,1):
                # The pair fell sideways. Local Z becomes longitudinal.
                a=math.radians(angle)
                art(key+str(s),'TaskSeat',x-s*.365*math.cos(a)+.425*math.sin(a),
                    y+s*.365*math.sin(a)+.425*math.cos(a),34,angle,roll=-90)
        else:
            art(key,name,x,y,0,angle)

# The radar and player collision use one footprint per run. The 60 cm undercroft
# remains open for both wall patrols, including at the two offset central barriers.
runs=[
    ('CryoRack',4,7.1,32,355,155,300,0),('Specimen',4,31.6,32,220,150,290,0),
    ('Specimen',4,4.4,14.7,220,150,290,12),('Reagent',3,31.87,15.2,275,150,300,11),
    ('Specimen',4,17,12.9,220,150,290,0),('CryoRack',3,21.15,28.9,355,155,300,-3)]
for i,(name,count,x,y,bay,d,h,angle) in enumerate(runs,1):
    a=math.radians(angle)
    w=bay*count
    inset=(w*math.cos(a)+d*abs(math.sin(a)))/200
    x=max(inset+.43,min(35.57-inset,x))
    hull('Rack'+str(i),x,y,(h+60)/2,(w,d,h-60),angle,['HallRadarRack'])
    for j in range(count):
        dx=(j-(count-1)*.5)*bay/100
        art('Bay_%d_%d'%(i,j),name,x-dx*math.cos(a),y+dx*math.sin(a),0,angle)
    for end in (-1,1):
        dx=(w/2-10)*end/100
        hull('Post%d_%d'%(i,end),x-dx*math.cos(a),y+dx*math.sin(a),30,(20,d,60),angle,['LouseBarrier'])

for i,y in enumerate(fan_y,1):
    for side,direction in [('L',1),('R',-1)]:
        key=str(i)+side
        def inward(m):
            return m if direction>0 else 36-m
        yaw=180 if direction>0 else 0
        fan=pose(actors['MC_B1_Screening_Fan'+key],inward(.72),y+1.56,134,yaw)
        fan.set_actor_scale3d(V(1,1,1))
        prop(fan,'repair_seconds',.85)
        for c,n in [(fan.mesh,'Reader'),(fan.status_light,'Diodes')]:
            c.modify()
            c.set_static_mesh(kit('SM_B1_'+n))
            prop(c,'override_materials',[])
        fan.status_light.set_relative_location(V(0,0,0),False,True)
        fan.status_light.set_relative_scale3d(V(1,1,1))
        fan.status_light.set_material(0,kit('M_B1_Idle'))
        prop(fan,'active_material',kit('M_B1_Active'))
        prop(fan,'inactive_material',kit('M_B1_Idle'))
        mesh('FanMount'+key,inward(.34),y+1.56,134,(52,53,81),'Metal')
        for name,model,dist,block in [('FanHousing','Fan',.74,True),('FanRotor','Impeller',.77,False)]:
            a=spawn(u.StaticMeshActor,name+key,inward(dist),y,128,yaw,['JTS.NoWallClimb'])
            c=a.static_mesh_component
            c.modify()
            c.set_static_mesh(kit('SM_B1_'+model))
            prop(c,'override_materials',[])
            c.set_collision_profile_name('BlockAll' if block else 'NoCollision')
            a.set_actor_scale3d(V(1,1,1))
        stream=art('Airflow'+key,'Wind',inward(.74),y,128,yaw)
        nozzle=stream.static_mesh_component
        prop(nozzle,'component_tags',['FacilityPowerVisual'])
        nozzle.set_visibility(False)
        nozzle.set_cast_shadow(False)
        prop(fan,'powered_actors',[a,stream])
    pose(actors['MC_B1_Screening_Pair'+str(i)],18,y,310)
fit_screening_hall()

# Box fog tiles share exact boundaries. Side pockets clear individually before pair completion.
def fog_tile(n,x0,x1,y0,y1,flag):
    # The crest moves above standing eye level but leaves the head clear on every bench.
    half=102
    role={'L':'West','R':'East','C':'Lane'}[n[-1]] if flag else 'Bank'
    cls=kit('BP_B1_Mist'+role).generated_class()
    key='MC_B1_Spores' if n=='South' else 'MC_B1_Screening_Mist'+n
    original_tags=list(actors[key].tags) if key in actors else []
    if key in actors and actors[key].get_class()!=cls:
        assert isinstance(actors[key],u.JTSFacilityHazard)
        remove(key)
    if n=='South' and key not in actors:
        a=spawn(cls,'MistSouth',(x0+x1)/2,(y0+y1)/2,half)
        actors.pop(a.get_actor_label())
        a.set_actor_label(key)
        actors[key]=a
    a=actors[key] if n=='South' else spawn(cls,'Mist'+n,(x0+x1)/2,(y0+y1)/2,half)
    pose(a,(x0+x1)/2,(y0+y1)/2,half)
    if original_tags:prop(a,'tags',original_tags)
    prop(a,'completed_flag',flag or 'None'); prop(a,'fog_clear_power_flag','None')
    prop(a,'spore_fog_volumes',[]); prop(a,'max_fog_top_height_cm',2*half); prop(a,'damage_per_second',6)
    a.bounds.modify(); a.visual.modify()
    a.bounds.set_box_extent(V((x1-x0)*50,(y1-y0)*50,half))
    a.visual.set_static_mesh(cube); a.visual.set_material(0,materials['Fog'])
    a.visual.set_relative_location(V(0,0,0),False,False); a.visual.set_relative_scale3d(V(x1-x0,y1-y0,half/50))
    a.visual.set_cast_shadow(False)
    a.visual.set_visibility(True); a.visual.set_hidden_in_game(False)
    a.visual.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    assert a.get_actor_label()==key and a.get_class()==cls
for n,lo,hi in [('South',0,fan_y[2]-1.9),('SM',fan_y[2]+1.9,fan_y[1]-1.9),
                ('MN',fan_y[1]+1.9,fan_y[0]-1.9),('North',fan_y[0]+1.9,door_y)]:
    fog_tile(n,0,36,lo,hi,'')
for n,lo,hi in [('NW',0,12.48),('NE',23.52,36)]:
    fog_tile(n,lo,hi,door_y,hall_depth,'')
for i,y in enumerate(fan_y,1):
    for k,x0,x1,flag in [('L',0,2.5,'B1Vent%dL'%i),('C',2.5,33.5,'B1Air%d'%i),('R',33.5,36,'B1Vent%dR'%i)]:
        fog_tile(str(i)+k,x0,x1,y-1.9,y+1.9,flag)
# P1–5 run alternating loops, P6/7 are opposing shuttles under the blue racks.
routes=[
 [(16,37.4),(19.9,38.4),(24.8,37.9),(24.9,34.2),(20.4,32.3),(14.7,33.1),(8.6,34.4),(8.5,38.5),(13.4,39.7)],
 [(14.9,18.1),(15.9,21.5),(11.5,23),(8.6,20.9),(9.5,17.7)],
 [(25.7,26.2),(30.2,25.1),(32,20.1),(25,19.3),(21.2,21.8),(20.6,26.6)],
 [(17.4,9),(12,8.5),(7.5,6.7),(11.8,3.2),(20.1,2.6),(21.6,7.3)],
 [(22.4,11.9),(23.4,13.6),(27.1,13.3),(27.8,9.3),(23,8.3)],
 [(3.6,44.9),(4.1,39.5),(4.8,32),(3.4,27.3),(3.1,20.3),(3.6,14.8),(4.1,8.6),(3.3,3.4)],
 [(32.8,4.05),(32.5,11.6),(31.9,15.2),(33,22.3),(32.3,28.5),(32.6,32),(32.9,39.7),(32.2,44.9)]]
nests=[(3,2.2,5,3.6),(33,2.2,5,3.6),(6.3,45,11.4,4.8),(29.7,45,11.4,4.8)]
for i,(x,y,w,d) in enumerate(nests):
    remove('MC_B1_Screening_Nest'+str(i))
    for j in range(4 if i<2 else 9):
        a=art('Nest%d_%d'%(i,j),'Clutch',x+math.sin(j*2.4)*w*.37,y+math.cos(j*2.4)*d*.31,0,37*j)
        if j==0:prop(a,'tags',['PlanetSurfaceContent','LouseNest'])
settlement=actors['MC_B1_Woodlice']
source='/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_WoodlouseB1B2'
for young in (False,True):
    species='BioLouseYoung' if young else 'BioLouseAdult'
    dest=folder+'/BP_'+species
    bp=u.load_asset(dest) if E.does_asset_exist(dest) else E.duplicate_asset(source,dest)
    c=u.get_default_object(bp.generated_class())
    c.modify(); prop(c,'tags',[species]); prop(c,'specimen_id',species)
    prop(c,'attack_damage',3. if young else 5.)
    health=c.get_editor_property('health')
    health.modify()
    prop(health,'max_health',18. if young else 72.)
    xp=c.get_component_by_class(u.JTSExperienceRewardComponent)
    xp.modify()
    prop(xp,'experience_reward',1 if young else 7)
    tactic=c.get_editor_property('creature_tactics')
    tactic.modify()
    prop(tactic,'body_mesh',kit('SM_B1_Young' if young else 'SM_B1_Adult'))
    prop(tactic,'body_size',V(1,1,1))
    prop(tactic,'body_offset',V(0,0,0))
    prop(tactic,'body_material',None)
    body=c.get_editor_property('body')
    body.modify()
    body.set_sphere_radius(12 if young else 21)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    print('B1 compiled',bp.get_name(),bp.get_editor_property('status'))
    assert E.save_loaded_asset(bp,False)
    s=spawn(u.JTSPlanetEnemySettlement,'Brood',18,24,18,tags=['Mars']) if young else settlement
    pose(s,18,24,22)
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
        # Independent local broods. Enough hands to form a four-level pile without
        # alerting every nest or changing the seven-adult patrol count.
        for x,y in [(12.7,37.1),(14.9,17.10),(25.7,27.25),(17.4,7.93),(22.91,13.12),
                    (12,27.5)]:
            for dx in (-.96,-.48,0,.48,.96):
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
