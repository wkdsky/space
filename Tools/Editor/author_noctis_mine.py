"""Assemble the replacement Noctis route on the existing Mars anchor."""
import json, math, runpy
from pathlib import Path
import unreal as u
root=Path(__file__).resolve().parents[2]
cfg=json.loads((root/'Saved/Noctis/layout.json').read_text())
src=next((root/'Docs/Mars/Noctis').glob('*/mesh/Mine.glb')).parents[1]/'data'
def data(key):return json.loads((src/(key+'.json')).read_text(encoding='utf8'))
assert u.EditorLoadingAndSavingUtils.load_map('/Game/Space/Maps/L_SpaceWorld')
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
all_actors=ed.get_all_level_actors()
old={a.get_actor_label():a for a in all_actors}
planet=old['Mars_PlanetAnchor']
V=u.Vector;R=u.Rotator;M=u.MathLibrary
base=old['MC_V3_BM_BreachPortalFrame'].get_actor_transform()
keep=u.AttachmentRule.KEEP_WORLD
loc=lambda t,p:M.transform_location(t,V(*(100*i for i in p)))
rot=lambda t,y:M.compose_rotators(R(yaw=y),t.rotation.rotator())
def frame(p,x,z,t):
    return u.Transform(location=loc(t,p),rotation=M.compose_rotators(M.make_rot_from_zx(V(*z),V(*x)),t.rotation.rotator()))
mine=frame(cfg['origin'],cfg['axes'][0],cfg['axes'][2],base)
def deck(p):
    x,y,z=p
    if x>=-156:return loc(mine,p),mine
    k=round(x)
    b=frame(*cfg['poses'][str(k)],mine)
    return loc(b,(x-k,y,z)),b
def position(p):return deck(p)[0]
def put(a,p,yaw=0,t=None):
    q,b=deck(p) if t is None else (loc(t,p),t)
    a.set_actor_location_and_rotation(q,rot(b,yaw),False,True)
    return a
def spawn(cls,label,p,yaw=0,t=None,parent=planet):
    label='NM_'+label
    a=old.get(label)
    if not a:
        a=ed.spawn_actor_from_class(cls,position(p) if t is None else loc(t,p),rot(mine,yaw))
        assert a,label
        a.set_actor_label(label)
        a.set_folder_path('Mars/NoctisMine')
        a.set_editor_property('tags',['PlanetSurfaceContent'])
        a.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        if parent:a.attach_to_actor(parent,'',keep,keep,keep,False)
    a.set_owner(planet)
    return put(a,p,yaw,t)
def asset(s):
    a=u.EditorAssetLibrary.load_asset(s if s.startswith('/') else '/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/'+s)
    assert a,s
    return a
def model(n):return asset('Mine/SM_NM_'+n)
cube=asset('/Engine/BasicShapes/Cube')
ball=asset('/Engine/BasicShapes/Sphere')
steel=asset('M_Noctis_SlateSteel')
red=asset('MI_Noctis_LED_Red')
green=asset('MI_Noctis_LED_Green')
amber=asset('MI_Noctis_LED_Amber')
blue=asset('Tunnels/M_NT_Beacon')
def shape(label,p,size,mesh=cube,mat=steel,solid=True,yaw=0):
    a=spawn(u.StaticMeshActor,label,p,yaw)
    sm=a.static_mesh_component
    sm.set_static_mesh(mesh)
    if mat:sm.set_material(0,mat)
    a.set_actor_scale3d(V(*size))
    sm.set_collision_profile_name('BlockAllDynamic' if solid else 'NoCollision')
    return a
def zone(label,p,dims,floors,priority=4,existing=None):
    a=put(existing,p) if existing else spawn(u.JTSInteriorZone,label,p)
    a.set_editor_properties(dict(planet=planet,zone_id='Mars_Mine_'+label,display_name=label,use_deck_gravity=True,priority=priority,floor_actors=floors))
    a.bounds.set_box_extent(V(*(50*i for i in dims)))
    return a
def require(a,*ids):
    req=[]
    for key in ids:
        r=u.JTSFacilityRequirement();r.set_editor_property('id',key);req.append(r)
    a.get_editor_property('conditions').set_editor_property('requirements',req)
# The original paired rooms share a rigid frame, including both cameras and the liner.
# Only the original junction faces across the haulage line now.
presets=json.loads((root/'SourceArt/MarsSystem/Mars/Underground/Shafts/RefugeAssembly.json').read_text())

if 'NM_Settlement' not in old:
    # Keep only the paired escape endpoints, room encounter and original Fabricator hall.
    remove=[]
    for a in all_actors:
        n=a.get_actor_label()
        folder=str(a.get_folder_path())
        if n.startswith('NM_'):continue
        # Keep the two surface weather exclusion centers. The retired portal cannot transfer players.
        if n=='MC_Noctis_ExitShaft_Surface':continue
        if n=='MC_Noctis_Entrance':
            a.set_editor_properties(dict(destination=None,ride_room=None,ride_guards=None,ride_boarding_point=None,ride_walls=[]))
            a.mesh.set_static_mesh(None)
            continue
        if n.startswith(('MC_FabricatorHall_','MC_Fabricator_Buffer_BlastDoor','MC_Fabricator_ArenaDoor','MC_Encounter_Fabricator','MC_Audio_FabricatorHum')):continue
        if folder=='Mars/WormKing' and n in ['MC_WormKing_Nest','MC_WormKing_DefeatFlag','MC_WormKing_Encounter','MC_WormKing_PlateCompactor']:continue
        if folder=='Mars/EscapeShafts' or n in presets:continue
        elif folder.startswith('Mars/Noctis') or folder in ['Mars/WormKing','MarsChapter/Refined/Noctis'] or n.startswith(('MC_Cage_','MC_IceBranch_','MC_Nest_Furnace','MC_Nest_Camp','MC_Nest_IceVein','MC_EmptyRoom_','MC_EmptyLink_','MC_FurnaceBranch_','MC_CampBranch_','MC_Audio_Furnace','MC_LockState_','MC_Furnace_Salvage','MC_Camp_Salvage','MC_Fabricator_','MC_Noctis_')) and n not in ('MC_Noctis_Landing','MC_Noctis_Waypoint'):
            remove.append(a)
    # Rebase the entire encounter in the same rigid frame, keeping relative orientations and scale.
    hall=old['MC_FabricatorHall_Floor'].get_actor_transform()
    target=u.Transform(location=position((-29.94,0,-37)),rotation=rot(mine,180))
    for n,a in old.items():
        if not n.startswith(('MC_FabricatorHall_','MC_Fabricator_ArenaDoor','MC_Encounter_Fabricator','MC_Audio_FabricatorHum')):continue
        local=M.inverse_transform_location(hall,a.get_actor_location())
        r=M.inverse_transform_rotation(hall,a.get_actor_rotation())
        a.set_actor_location_and_rotation(M.transform_location(target,local),M.transform_rotation(target,r),False,True)
    gate='Mars_Noctis_MainGate_Open'
    boss=old['MC_Encounter_Fabricator']
    boss.set_editor_properties(dict(defeat_facility=None,remaining_nest_modifiers=[],lock_arena_on_enter=False))
    require(boss,gate)
    door=put(old['MC_Fabricator_Buffer_BlastDoor'],(-3.9,0,-37),180)
    require(door,gate)
    door.set_editor_properties(dict(player_toggles_door=True,display_name='铸造大厅'))
    # Remove obsolete explicit references before deleting their scene objects.
    for a in all_actors:
        if isinstance(a,u.JTSInteriorZone) and a not in remove:
            fs=list(a.get_editor_property('floor_actors'))
            if any(x in remove for x in fs):a.set_editor_property('floor_actors',[x for x in fs if x and x not in remove])
    u.log('NM_REMOVE '+str(len(remove)))
    if remove:assert ed.destroy_actors(remove)
    drift=shape('Drift',(0,0,0),(1,1,1),model('Drift'),None)
    walk=shape('Walk',(0,0,0),(1,1,1),model('Walk'),None)
    walk.static_mesh_component.set_visibility(False)
    walk.static_mesh_component.set_hidden_in_game(True)
    for n in ['Cavern','Trim','Concourse','DistrictA','DistrictB','DistrictC','DistrictD']:
        shape(n,(0,0,0),(1,1,1),model(n),None,n.startswith('District') or n=='Concourse')
    platforms=[zone('Mine',(-1,0,10),(301,342,84),[walk,drift])]
    for x,d in [(-79,360),(-35,454),(20,462),(78,433),(132,425),(181,405)]:
        platforms.append(zone('District%d'%x,(x,0,11),(69,d,86),[walk,drift],3))
    zone('Lobby',(1,0,-34.6),(11,8.6,6),[drift,old['MC_FabricatorHall_Floor']],12)
    zone('Shaft',(9,0,-20),(6,6,39),[drift],13)
    old['MC_FabricatorHall_Zone'].set_editor_properties(dict(priority=11,use_deck_gravity=True))
    zone('Threshold',(-5.6,0,-35),(4.8,5.5,5.5),[drift,old['MC_FabricatorHall_Floor']],13)
    shape('BlindEnd',(-54.1,0,-35),(.32,4.85,4.1))
    # Rejoin the existing breach swarm at the portal before its original interior stations.
    swarm=old['MC_V3_BM_BreachSwarm']
    routes=list(swarm.get_editor_property('routes'))
    for i,r in enumerate(routes):
        pts=list(r.get_editor_property('waypoints'))
        first=[M.inverse_transform_location(swarm.get_actor_transform(),position((x,(i%3-1)*1.1,.05))) for x in [-316-i%3,-318,-319,-321]]
        r.set_editor_property('waypoints',first+pts[4:])
    swarm.set_editor_property('routes',routes)
    u.log('NM_PLACED')


    # Real two-stop cabin. Lobby and car call switches stay attached to their respective frames.
    lift=spawn(u.JTSPhysicalElevator,'Lift',(9,0,-37),180)
    lift.set_editor_properties(dict(upper_offset=V(0,0,3200),door_travel=V(0,141,0),threshold_center=V(248,0,152),
        threshold_half_extent=V(56,143,155),cabin_half_extent=V(245,250,185),upper_stop_label='矿区',lower_stop_label='等待室',
        travel_seconds=5.0,door_seconds=.72,boarding_seconds=.65,cabin_camera_arm_limit=210))
    keys=['Mars_Noctis_Key','Mars_Noctis_Left','Mars_Noctis_Right']
    require(lift,*keys)
    def relative(a,parent,pt):
        a.attach_to_component(parent,'',keep,keep,keep,False)
        a.root_component.set_editor_properties(dict(relative_location=V(*pt),relative_rotation=R()))
    floor=lift.get_editor_property('cabin_floor')
    floor.set_static_mesh(cube)
    floor.set_material(0,steel)
    floor.set_editor_properties(dict(relative_location=V(0,0,-11),relative_scale3d=V(5.13,5.15,.22)))
    cabin=lift.get_editor_property('cabin')
    cabin.set_editor_property('relative_location',V(0,0,3200))
    for name,x,z in [('cabin',237,0),('upper',264,3200),('lower',264,0)]:
        for s,side in [(-1,'left'),(1,'right')]:
            panel=lift.get_editor_property(name+'_'+side)
            panel.set_editor_property('relative_location',V(x,s*68,z+155))
            a=shape(name+side,(9,0,-5),(.13,1.36,3.1))
            relative(a,panel,(0,0,0))
    for i,(p,dims) in enumerate([((-242,0,171),(.12,5.15,3.5)),((0,251,171),(4.95,.1,3.5)),((0,-251,171),(4.95,.1,3.5)),((0,0,351),(5,5,.1))]):
        relative(shape('Cabin%d'%i,(9,0,-5),dims),cabin,p)
    for stop in [0,1]:
        for car in [True,False]:
            b=spawn(u.JTSPhysicalElevatorButton,'Lift%d_%d'%(stop,car),(6.1,1.9,-35.72+32*stop),180)
            b.set_editor_properties(dict(elevator=lift,stop=stop,cabin_button=car,display_name=['等待室','矿区'][stop],
                no_power_prompt='取得密钥并在左右机房授权',button_legend=['↓','↑'][stop]))
            b.mesh.set_static_mesh(cube); b.mesh.set_material(0,green if stop else amber)
            b.set_actor_scale3d(V(.22,.46,.53))
            if car:relative(b,cabin,(-228,55*(2*stop-1),126))
    # Local centimetre routes are baked into instance data so runtime has no file dependencies.
    owner=spawn(u.JTSMineSettlement,'Settlement',(0,0,0))
    def xyz(v):
        x,y,z=v
        return (-z,x,y)
    def route(pts,source=-1,destination=-1):
        r=u.JTSMineRoute()
        r.set_editor_properties(dict(points=[position(v) for v in pts],source=source,destination=destination))
        return r
    def graph(pts,*args):return route([xyz(v) for v in pts],*args)
    def dist(ps):return sum(math.dist(p,q) for p,q in zip(ps,ps[1:]))
    net=data('routes');factory=data('factories')
    roads=[];responses=[];posts=[];post_ids={};along={}
    for i,line in enumerate(net['main']):
        path=line['walkSurface']
        roads.append(graph(path))
        pipe=line['reinforcement']
        responses.append(graph([pipe[-1]]+line['distributionToGate'],round(dist(pipe)/13),i))
        for s in line['waystations']:
            closest=min(range(len(path)),key=lambda j:math.dist(path[j],s['center']))
            along[s['id']]=dist(path[:closest+1])*100
        site=factory['sites'][i]
        along[site['id']]=100*dist(path)
        for post in site['posts']:
            path_in=post.get('approach') or [post['xyz']]
            approach=[path[-1],[path[-1][0],path_in[0][1] if not post['approach'] else path[-1][1],site['aisle'][1][2]]]
            approach.append([path_in[0][0],approach[-1][1],approach[-1][2]])
            post_ids[(i,post['index']+1)]=len(posts)
            posts.append(graph(approach+path_in,-1,i))
    for r in net['reclaim']:
        responses.append(graph(r['path'],'ABCD'.index(r['from']),'ABCD'.index(r['to'])))
    guards=[]
    for g in runpy.run_path(str(Path(__file__).with_name('noctis_guard_roster.py')))['spawns']():
        h=g['home']
        if h.startswith(('L_','R_')):d=4+int(h[0]=='R');stage=int('BACK' in h)
        else:d='ABCD'.index(h[0]);stage=int(h[1])-1 if len(h)>1 else 5
        p=xyz(g['xyz'])
        if g['id']=='D1_enemy_1':p=(-107,-36.5,-5)
        entry=u.JTSMineGuard()
        entry.set_editor_properties(dict(point=position(p),district=d,stage=stage,model=['small','medium','heavy'].index(g['body']),
            hp=g['hp'],along=along.get(h,0),post=post_ids.get((d,g['slot']),-1)))
        guards.append(entry)
    models=[]
    for s,kind in zip(data('balance')['models'],['Light','Medium','Heavy']):
        cls=u.EditorAssetLibrary.load_blueprint_class('/Game/Space/Planets/MarsSystem/Mars/Blueprints/Chapter/BP_Mars_Robot'+kind)
        assert cls,kind
        it=u.JTSMineModel()
        it.set_editor_properties(dict(price=u.IntVector(*s['price']),speed=u.Vector2D(*s['v']),power=u.Vector2D(*s['d']),
            hull=u.Vector2D(*s['h']),load=u.Vector2D(*s['cap']),guard_class=cls))
        models.append(it)
    swarm.set_editor_properties(dict(drone_class=models[0].get_editor_property('guard_class'),
        medium_drone_class=models[1].get_editor_property('guard_class')))
    carts=[]
    for i in range(4):
        c=shape('Cart%d'%i,cfg['rail'][i*len(cfg['rail'])//4],(2.05,1.47,.64),cube,steel,False)
        c.set_replicates(True)
        c.set_replicate_movement(True)
        carts.append(c)
    stations=[]
    def panel(label,kind,index,p,title,mat=amber,scale=(.45,.68,1.25),mesh=cube,basis=None,yaw=0):
        a=spawn(u.JTSMineStation,label,p,yaw,basis)
        a.set_editor_properties(dict(mine=owner,action=getattr(u.JTSMineAction,kind),slot=index,title=title,active_material=green))
        sm=a.get_editor_property('mesh')
        sm.set_static_mesh(mesh)
        if mat:sm.set_material(0,mat)
        a.set_actor_scale3d(V(*scale))
        stations.append(a)
        return a
    panel('Key','KEY',0,(23,0,.76+10),'共享密钥',amber,(.47,.92,1.45))
    sides=data('access')['sides']
    for i,side in enumerate(sides):
        name=['左','右'][i]
        x,y,z=xyz(side['seat'])
        panel('PC%d'%i,'READER',i,(x+.55,y,z+1.05),name+'机房授权',[blue,amber][i],(.38,.68,1.1),yaw=135 if i==0 else -135)
        for j,p in enumerate(side['cable'][:-1]):
            a=xyz(p);b=xyz(side['cable'][j+1])
            mid=[(s+t)/2 for s,t in zip(a,b)]
            if math.dist(a,b)<.04:continue
            line=panel('Wire%d_%d'%(i,j),'INDICATOR',i,mid,'',[blue,amber][i],(math.dist(a,b),.14,.14))
            line.set_actor_rotation(M.find_look_at_rotation(position(a),position(b)),True)
        panel('Lamp%d'%i,'INDICATOR',i,(6.14,(-1 if i==0 else 1)*1.72,-2.63),'',[blue,amber][i],(.17,.41,.55))
    panel('Lever','LEVER',0,(-275,-16.8,1.03),'拾取矿车拉杆',amber,(.25,.25,1.18))
    panel('Scent','SCENT',0,(-275,-19.5,.98),'拾取蠕王信息素',blue,(.7,.7,.84),ball)
    panel('Pin','SOCKET',0,(-306,2.6,.94),'安装矿车拉杆',amber)
    panel('Print','EXCHANGE',0,(-25,-16.95,1.27),'兑换蠕虫指纹',blue,(.2,.62,.64),basis=base)
    for i in range(12):
        a=panel('Worm%d'%i,'WORM',i,(-304+i%4*1.55,-2+i//4*.94,.41),'蠕虫',None,(1,1,1),cube)
        a.set_replicate_movement(True)
        a.set_editor_properties(dict(active_material=None,active_geometry=None))
    panel('Plow','PLOW',0,(-119,3,.83),'农机',blue)
    panel('Crop','HARVEST',0,(-119,5,.83),'耕作',green)
    for i,s in enumerate('ABCD'):
        y=(i-1.5)*5
        panel('Assign'+s,'ASSIGN',i,(-98.8,y,6),'派往 '+s,amber,(.4,1.65,1.13))
        x,y,z=xyz(factory['sites'][i]['gate'])
        panel('Relay'+s,'RELAY',i,(x,y+2,z+1),s+' 厂中继',red)
    for i,s in enumerate(['轻型隼','中型岩蛛','重型驮山']):
        panel('Make%d'%i,'MANUFACTURE',i,(-115,4+i*2,1),'制造'+s)
        for j,t in enumerate(['驱动','战斗','装运']):
            panel('Tech%d%d'%(i,j),'RESEARCH',i*3+j,(-115,-11+i*3.4+j,1),s+t,blue,(.4,.56,1.2))
    panel('Select','SELECT',0,(-102,-5,4.94),'切换指派对象',blue)
    panel('Recall','ASSIGN',-1,(-102,5,4.94),'召回',blue)
    panel('Split','SPLIT',0,(-102,8,4.94),'调节产线',blue)
    guide=[(-218.55,8,.4),(-218.55,-2.4,.4)]+[[x,y,z+.4] for x,y,z in cfg['bypass'][:-2]]
    owner.set_editor_properties(dict(planet=planet,enemy_class=swarm.get_editor_property('drone_class'),enemy_count=0,guards=guards,
        platforms=platforms,fall_depth=-2550,fall_return=position((-113,0,1.12)),
        models=models,robot_profile=asset('/Game/Space/Planets/MarsSystem/Mars/Creatures/Robots/DA_MarsRobots'),
        roads=roads,responses=responses,posts=posts,patrols=[graph(r['loop']) for r in net['patrol']],
        freight=[graph(r['route']) for r in factory['rail']],track=route(cfg['rail']+[cfg['rail'][0]]),guide=route(guide),
        stairs=route([guide[-1],(-117.6,-37,-4.6),(-110,-36,-4.6),(-110,-28,-4.6),(-115,-13.8,.4),(-121,-10,.4)]),
        intake=route([(-292,9.95,.4),(-256,9.95,.4)]),stations=stations,carts=carts,
        waiting=[position((-295+2*j,8,.42)) for j in range(4)],receiving=[position((-223+j*1.45,9,.42)) for j in range(4)],
        berths=[position((-95+j%4*1.7,-6+j//4*5.7,.08)) for j in range(12)],
        breach='Mars_BM_Breach_Open',king='MarsSoilWormKing',final_boss='MarsNoctisFabricator',key_flag=keys[0],reader_flags=keys[1:],
        access_flag=gate,lever_flag='Mars_Mine_Lever',rail_flag='Mars_Mine_Rail',print_flag='Mars_Worm_Fingerprint',
        block=cube,warning=red,burning=asset('/Game/Space/Planets/MarsSystem/Mars/Creatures/Robots/M_Robot_Discharge')))
    for i,p in enumerate([(-109,-36,.2),(-124,1,6),None,(-98,0,9),(1,0,-33),(3,0,-2),(22,0,14),(40,-55,24),(40,55,24)],8):
        if p is None:continue
        a=spawn(u.PointLight,'Light%d'%i,p)
        a.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=3100,attenuation_radius=1650,cast_shadows=False))
    u.log('NM_READY %d guards, %d stations'%(len(guards),len(stations)))

# Apply only the upstream changes when the mine is already assembled.
old={a.get_actor_label():a for a in ed.get_all_level_actors()}
obsolete=[a for n,a in old.items() if n.startswith(('NM_Shaft1_','NM_Shaft2_','NM_ShaftBack','NM_ShaftTop','NM_ShaftBase'))
          or n in ['NM_Light%d'%i for i in [0,1,2,3,4,5,6,7,10]]]
if obsolete:assert ed.destroy_actors(obsolete)
for i in (8,9):
    old['NM_Light%d'%i].light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=3100))
def basis_at(p,yaw=0):
    q,b=deck(p)
    return u.Transform(location=q,rotation=rot(b,yaw))
def component(sm,c):
    sm.set_static_mesh(asset(c['mesh']))
    for i,m in enumerate(c['materials']):
        if m:sm.set_material(i,asset(m))
    sm.set_collision_profile_name(c['collision'])
def original(n,t,source=None):
    spec=presets[source or n]
    p,x,z=spec['at']
    b=frame(p,x,z,t)
    a=old.get(n)
    if not a:
        a=ed.spawn_actor_from_class(getattr(u,spec['cls']),M.transform_location(b,V()),b.rotation.rotator())
        assert a,n
        a.set_actor_label(n)
        a.set_folder_path('Mars/EscapeShafts' if n.startswith('MC_Shaft') else 'Mars/WormKing' if n.startswith('MC_WormKing') else 'Mars/Noctis/ConveyorTunnels')
        a.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        a.attach_to_actor(planet,'',keep,keep,keep,False)
        a.set_owner(planet)
        a.set_editor_property('tags',['PlanetSurfaceContent'])
        old[n]=a
    a.set_actor_location_and_rotation(M.transform_location(b,V()),b.rotation.rotator(),False,True)
    a.set_actor_scale3d(V(1,1,1))
    s=spec['settings'];cs=spec['components']
    if isinstance(a,u.StaticMeshActor):component(a.static_mesh_component,cs[0])
    if isinstance(a,u.PointLight):
        light=a.light_component
        light.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=s['intensity'],attenuation_radius=s['radius'],
            source_radius=s['source_radius'],light_color=u.Color(*s['tint'],255),cast_shadows=s['shadows'],use_inverse_squared_falloff=True))
    if isinstance(a,u.CameraActor):a.camera_component.set_editor_property('field_of_view',s['fov'])
    if isinstance(a,u.JTSAutomaticAccessDoor):
        for j,leaf in enumerate([a.left_leaf,a.right_leaf]):
            component(leaf,cs[j])
            leaf.set_editor_property('relative_location',V(0,158*j-79,0))
        a.set_editor_properties(dict(detection_center=V(0,0,140),activation_half_extents=V(265,175,165),safety_half_extents=V(105,170,165),
            leaf_travel=V(0,160,0),slide_seconds=1.05,close_delay=1.35))
    return a
for suffix in ('Breach','Conveyor','Soil','Collapse','Bypass'):
    label={'Breach':'MC_NT_01_Breach','Conveyor':'MC_NT_08_Conveyor','Soil':'MC_WormKing_SoilTunnel',
        'Collapse':'MC_NT_10_CaveIn','Bypass':'MC_NT_12_PassingBay'}[suffix]
    a=old.get(label)
    if not a:
        a=spawn(u.StaticMeshActor,'Refit'+suffix,(0,0,0))
        a.set_actor_label(label)
        a.set_folder_path('Mars/Noctis/ConveyorTunnels' if suffix!='Soil' else 'Mars/WormKing')
        old[label]=a
    put(a,(0,0,0))
    sm=a.static_mesh_component
    sm.set_editor_property('override_materials',[])
    sm.set_static_mesh(asset('Mine/SM_NR_'+suffix))
    sm.set_collision_profile_name('BlockAll')
walk=old['NM_Walk']
drift=old['NM_Drift']
entry=old['MC_NT_01_Breach']
belt=old['MC_NT_08_Conveyor']
soil=old['MC_WormKing_SoilTunnel']
side=old['MC_NT_12_PassingBay']
cross=basis_at((-303,-12.8,0),90)
junction=original('MC_NT_06_Shaft1',cross)
for i,t in [(1,cross),(2,basis_at((-127.49,9.04,0),0))]:
    prefix='MC_Shaft%d_'%i
    for key in ('RefugeBay','BlastDoor','CeilingLight0','CeilingLight1','ShaftLight','RideLiner','RideViewLower','RideViewUpper',
                'ArrivalInside','SupplyCabinet','RefugeZone','TransitInside'):
        original(prefix+key,t)
    # The recess hides the lower rungs from the two original ceiling lamps.
    foot=original('MC_NT_Light_Rungs%d'%i,t,prefix+'CeilingLight0')
    put(foot,(1.49,10.45,2.32),t=t)
    foot.light_component.set_editor_properties(dict(intensity=205,attenuation_radius=370,cast_shadows=False))
    room=old[prefix+'RefugeZone']
    room.set_editor_properties(dict(planet=planet,zone_id=prefix+'RefugeZone',use_deck_gravity=True,priority=16,
        floor_actors=[old[prefix+'RefugeBay'],junction if i==1 else drift]))
    room.bounds.set_box_extent(V(491,322,300))
    inside=old[prefix+'TransitInside']
    component(inside.mesh,presets[prefix+'TransitInside']['components'][0])
    for key in ('TransitInside','TransitSurface'):
        a=old[prefix+key];s=presets[prefix+key]['settings']
        a.set_editor_properties(dict(ride_view_start=old[s['ride_view_start']],ride_view_end=old[s['ride_view_end']],
            ride_seconds=float(s['ride_seconds']),transit_seconds=float(s['transit_seconds']),arrival_spacing=float(s['arrival_spacing']),
            ride_walls=[old[w] for w in s['ride_walls']]))
        assert a.get_editor_property('destination')==old[prefix+('ArrivalSurface' if key=='TransitInside' else 'ArrivalInside')]
# Keep both quest pickups clear of the ordinary drops around the boss's death point.
put(old['NM_Lever'],(-275,-16.8,1.03))
put(old['NM_Scent'],(-275,-19.5,.98))
cave=basis_at((-270,-19.45,.21),-18)
for n in presets:
    if n.startswith('MC_WormKing_') and not n.endswith(('Nest','Threshold','SoilTunnel')):original(n,cave)
threshold=original('MC_WormKing_Threshold',cross)
nest=zone('Nest',(-270,-19.45,5.4),(29,28,12.1),[old['MC_WormKing_Cavern'],soil]+
    [old['MC_WormKing_HardPad_'+str(j)] for j in range(1,6)],12,old['MC_WormKing_Nest'])
nest.set_editor_property('circular_radius',1360)
zone('Conveyor',(-266.4,3,2),(103.2,24,8),[walk,belt,entry,old['MC_NT_10_CaveIn'],drift],9)
zone('Refuge',(-307.6,-11,2),(19.2,18.5,7.5),[walk,junction,belt,threshold,drift],10)
zone('Neck',(-290,-13,2),(20,11,8),[soil,threshold,junction,drift],11)
for n in ['MC_BM_TransferZone','MC_BM_Zone']:
    a=old[n]
    a.set_editor_property('floor_actors',list(dict.fromkeys([f for f in a.get_editor_property('floor_actors') if f and f!=drift]+[entry,walk])))
for j in range(-318,-315):zone('Bend'+str(j),(j,0,1.7),(1.25,7,5.5),[walk,entry],11)
for j,(x,y,z) in enumerate(cfg['bypass'][::3]):
    zone('Bypass%d'%j,(x,y,z+2),(6.4,14,7.5),[side,drift,walk],10)
for name,p in [('Rupture',(-319,-1.9,2.4)),('Spill',(-313,1.4,2.8)),('Sconce01',(-304,-1.8,2.5)),('Shaft1',(-303,-14,3.7)),
    ('Sconce02',(-292,4.1,3.4)),('Sconce03',(-285,-3.8,2.6)),('Sconce04',(-273,-3.8,2.6)),('Sconce06',(-258,-3.8,2.6)),
    ('Sconce07',(-242,-3.8,2.6)),('Sconce08',(-227,-3.8,2.6)),('Bedrock09',(-220,5.1,3.5)),
    ('Bedrock10',(-209,-12,2.7)),('Search',(-193,-26,1.2)),('BayRim',(-188,-20,1.4)),
    ('Bedrock12',(-176,-24,.45)),('Bedrock13',(-164,-26,-.5)),('Lava18',(-153,-28,-.9)),('Flow19',(-142,-31,-1)),
    ('Lava20',(-130,-33,-1.6)),('Flow21',(-119,-36,-2.6)),('Shaft2',(-127.5,11,3.2))]:
    original('MC_NT_Light_'+name,basis_at(p,0))
for i in range(3):
    original('MC_NT_Light_Soil%d'%i,basis_at((-298+6*i,-12-i,3.6)), 'MC_NT_Light_Bedrock10')
for name,p,radius,power in [('Bend',(-215,-4.2,2.3),840,700),('Vault',(-273,-19,5),1390,1350)]:
    fill=original('MC_NT_Light_'+name,basis_at(p),'MC_NT_Light_Bedrock09')
    fill.light_component.set_editor_properties(dict(intensity=power,attenuation_radius=radius,cast_shadows=False))
# Relocate the original one-shot patrols with the belt and the passing bay.
for suffix,kind,p in [('BeltPatrol','RobotLight',(-276,-4,.25)),('BeltEscort','RobotMedium',(-264,-2.8,.25)),
    ('BeltWorm','Worm',(-246,-1.3,.25)),('BypassWorm','Worm',(-206,-13,-.2)),('Hauler','RobotMedium',(-192,-26,-1)),
    ('FlankerL','RobotLight',(-194,-20.9,-.9)),('FlankerR','RobotLight',(-189,-21.7,-1))]:
    def patrol_actor(cls,label):
        key='MC_NT_'+label+'_'+suffix
        a=old.get(key)
        if not a:
            a=spawn(cls,key,p)
            a.set_actor_label(key)
            a.set_folder_path('Mars/Noctis/ConveyorTunnels')
        return put(a,p,165)
    point=patrol_actor(u.TargetPoint,'Spawn')
    point.set_editor_property('tags',[])
    patrol=patrol_actor(u.JTSPlanetEnemySettlement,'Settlement')
    bp='/Game/Space/Planets/MarsSystem/Mars/Blueprints/Chapter/BP_Mars_'+kind
    enemy=u.load_class(None,bp+'.BP_Mars_'+kind+'_C')
    assert enemy,kind
    patrol.set_editor_properties(dict(tags=['Mars'],enemy_class=enemy,enemy_count=1,spawn_radius=140,
        spawn_anchors=[point],maintain_population=False,suppression_flag='Mars_Tunnel_Worms_Cleared' if kind=='Worm' else 'None'))
u.log('NM_REFIT_READY')

import runpy
runpy.run_path(str(root/'Tools/Editor/author_noctis_reclaim.py'))
runpy.run_path(str(root/'Tools/Editor/author_noctis_rail.py'))

runpy.run_path(str(Path(__file__).with_name('author_noctis_dark_passage.py')))
if (root/'Saved/Noctis/maze_checks.json').exists() and u.EditorAssetLibrary.does_asset_exist('/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/SM_NM_Barriers'):
    runpy.run_path(str(Path(__file__).with_name('author_noctis_exterior.py')))
    runpy.run_path(str(root/'Tools/Editor/author_noctis_watch.py'),init_globals={'SAVE_WATCH': False})
assert u.EditorLoadingAndSavingUtils.save_map(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world(),'/Game/Space/Maps/L_SpaceWorld')
