"""Refresh the equipment in an existing hub without rebuilding the entrance or the mine."""
import math
import unreal as u

ed=u.get_editor_subsystem(u.EditorActorSubsystem)
eu=u.get_editor_subsystem(u.UnrealEditorSubsystem)
assert eu.get_editor_world().get_name()=='L_SpaceWorld' and not eu.get_game_world()
actors={a.get_actor_label():a for a in ed.get_all_level_actors()}
owner=actors['NM_Settlement']
planet=actors['Mars_PlanetAnchor']
V=u.Vector
M=u.MathLibrary
keep=u.AttachmentRule.KEEP_WORLD
mine=owner.get_actor_transform()

def asset(key):
    mesh=u.EditorAssetLibrary.load_asset('/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/SM_NM_'+key)
    assert mesh,key
    return mesh

def place(cls,name,p,yaw=0,pitch=0):
    loc=M.transform_location(mine,V(*(100*v for v in p)))
    rot=M.compose_rotators(u.Rotator(yaw=yaw,pitch=pitch),mine.rotation.rotator())
    a=actors.get(name)
    if not a:
        a=ed.spawn_actor_from_class(cls,loc,rot)
        a.set_actor_label(name)
        a.set_folder_path('Mars/NoctisMine/Reclaim')
        a.set_editor_property('tags',['PlanetSurfaceContent'])
        a.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        a.attach_to_actor(planet,'',keep,keep,keep,False)
        a.set_owner(planet)
        actors[name]=a
    assert isinstance(a,cls),name
    a.set_actor_location_and_rotation(loc,rot,False,True)
    return a

def author_facilities():
    # Only the three reimported layers and the new west extension are in
    # scope here. Retain every other level transform, including the three docks.
    for key in ('Reclaim','Detail','Signal'):
        assert actors['NM_'+key].static_mesh_component.get_editor_property('static_mesh')==asset(key)
    origin=(0,0,0)
    def part(key,slot,p=origin,solid=False,inverse=False,suffix='',cart=None):
        name='NM_RH'+key+suffix
        a=place(u.StaticMeshActor,name,p)
        parent=cart or owner
        if a.get_attach_parent_actor()!=parent:
            a.attach_to_actor(parent,'',keep,keep,keep,False)
        tags=['PlanetSurfaceContent','JTS.NoWallClimb']
        if cart:
            a.set_actor_transform(cart.get_actor_transform(),False,True)
            tags+=['RH.TurnerPart','RH.'+key]
        elif slot:
            tags+=['RH.Facility','RH.'+str(slot)]
        if inverse:tags.append('RH.Inverse')
        if solid:tags.append('RH.Solid')
        a.set_editor_property('tags',tags)
        sm=a.static_mesh_component
        sm.set_static_mesh(asset('RH'+key))
        sm.set_collision_profile_name('BlockAllDynamic' if solid else 'NoCollision')
        visible=not slot or inverse or (cart is not None and key in ('Push','Single'))
        sm.set_visibility(visible)
        if not visible:sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        sm.set_editor_property('cast_shadow',not key.endswith('Light') and key!='Glass')
        return a

    bay=part('Bay',0,solid=True)
    zone=place(u.JTSInteriorZone,'NM_WestNursery',(-155,-25.25,7.05))
    zone.bounds.set_box_extent(V(1003,281,246))
    zone.set_editor_properties(dict(planet=planet,zone_id='Mars_Mine_WestNursery',display_name='复垦区',
        priority=17,use_deck_gravity=True,floor_actors=[bay,actors['NM_Reclaim']]))
    def notice(a,height):
        tags=[t for t in a.get_editor_property('tags') if not str(t).startswith('RH.Height=')]
        a.set_editor_property('tags',tags+['RH.Height='+str(height)])
    notice(actors['NM_BioFeed'],85)
    notice(actors['NM_Doser'],248)
    stations=list(owner.get_editor_property('stations'))
    def console(name,slot,title,p,yaw,w,h,pitch=90):
        a=place(u.JTSMineStation,'NM_'+name,p,yaw,pitch)
        a.set_editor_properties(dict(mine=owner,action=u.JTSMineAction.VISUAL,slot=slot,title=title,
            tags=['PlanetSurfaceContent','RH.Dock' if slot==53 else 'RH.Console']))
        a.set_actor_scale3d(V(h,w,.031))
        sm=a.get_editor_property('mesh')
        sm.set_static_mesh(asset('Touch'))
        sm.set_visibility(False)
        sm.set_editor_property('cast_shadow',False)
        sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        sm.set_collision_response_to_all_channels(u.CollisionResponseType.ECR_IGNORE)
        sm.set_collision_response_to_channel(u.CollisionChannel.ECC_VISIBILITY,u.CollisionResponseType.ECR_BLOCK)
        height={53:0,49:103,18:221}.get(slot,370 if slot>=701 else 258)
        notice(a,height)
        if a not in stations:stations.append(a)

    part('Seal',47,solid=True,inverse=True)
    for key in ('Port','PortLight'):part(key,47,solid=key=='Port')
    for key in ('Doser','DoserLight'):part(key,12,solid=key=='Doser')
    for key in ('BioCompost','BioFertilizer','Doser','Spread'):
        sm=actors['NM_'+key].get_editor_property('mesh')
        sm.set_visibility(False)
        sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    for key in ('Swarm','SwarmLight','RatioLight'):
        part(key,15 if key=='RatioLight' else 49,(-125.9,-21.36,5),key=='Swarm')
    console('Swarm',49,'虫群统计屏',(-125.9,-21.14,6.515),-90,2.65,1.29,math.degrees(1.24))
    for i,slot in enumerate((15,52,152)):
        x=-147.5-i*5
        for key in ('Nursery','Glass','NurseryLight'):
            part(key,slot,(x,-25.25,5),key=='Nursery',suffix=str(i+1))
        console('Incubator%d'%(i+1),slot,'幼虫培养仓 %02d'%(i+1),(x,-23.59,6.1),-90,1.42,.75)
    for key in ('Composter','ComposterLight'):part(key,18,(-162.5,-25.25,5),key=='Composter')
    for key in ('Return','ReturnLight'):part(key,18)
    console('AutoFeed',18,'自动制肥机',(-162.5,-23.51,6.48),-90,2.2,.8)
    for i in range(5):
        y=-18+9*i
        part('FanLight',701+i,(-178,y,5),suffix=str(i+1))
        console('Blower%d'%(i+1),701+i,'吹风机 %02d'%(i+1),(-177.01,y,6.25),180,3.6,1.38)
    # One fixed announcement over the docks. Grabbing any of the three
    # machines acknowledges this fleet update even away from the bays.
    console('DockNotice',53,'翻土车',(-155,22.32,8.45),90,.1,.1)
    for i in range(3):
        cart=actors['NM_Turner%d'%i]
        tags=list(cart.get_editor_property('tags'))
        if 'RH.Turner' not in map(str,tags):cart.set_editor_property('tags',tags+['RH.Turner'])
        # Preview the same push configuration before BeginPlay. Runtime
        # restores the native rideable meshes when the seat is unlocked.
        for component in cart.get_components_by_class(u.StaticMeshComponent):
            component.set_visibility(False)
        for key in ('Push','Track','Single','Wide','Twin','Giant'):
            part(key,53,suffix=str(i),cart=cart)
    owner.set_editor_property('stations',stations)

author_facilities()
