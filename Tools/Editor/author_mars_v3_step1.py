"""Migrate L_SpaceWorld's saved Mars station to v3 Step 1, then audit and save.

Run in the editor with PIE stopped: py Tools/Editor/author_mars_v3_step1.py
On a migrated map the script reapplies the presentation fixes and audits.
"""
import itertools
import json
import math
import re
import sys
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rebuild_mars_station_structure as station
from rebuild_mars_v3_underground import GREEN, MAP, Surface, configure_hub_neon, floor_frame, glyph_parts, pose
from repair_mars_station_joints import SolidMesh
from author_mars_underground_flow import camera_component, configure_seed_vault_reader, hub_camera_meshes, shape

V = u.Vector
setp = station.setp
WINGS = ('BR', 'B3', 'B2', 'B1', 'BM')
LEGACY = {'BR': 'SeedVault', 'BM': 'B4'}
HEIGHT = dict(BR=1000, B1=800, B2=1200, B3=1000, BM=900)
P = 'MC_V3_'
BM_WALLMARK_Y = -2740
STAGE = station.ROOT + '/StageR2/M_MarsR2_'
BREACH, AUTH = 'Mars_BM_Breach_Open', 'Mars_BR_Authorized'
MAIN_LIGHT_TAG = 'MarsV3MainLight'
LOG = '/Game/Space/Data/Planets/Mars/Logs/DA_Log_HubDirector'
ACCESS_LIGHT = re.compile(r'MC_Access_B[123M]_(?:Approach|Exit)$')
MAIN = re.compile(ACCESS_LIGHT.pattern + r'|MC_(?:B[123M]_(?:OnlineLight_|TerminalTaskLight)|B3_PoolInspectionLight_|CSL_HubWash)')
OLD = re.compile(r'MC_(?:(?:S22_)?Hall_(?:B[1-4]|SeedVault)_|Joint_(?:B[1-4]|SeedVault)_(?:HallLiner|HallBacking|DeckUnderlay)$|S22_Hub_(?:Outer)?Wall_\d+$|Access_Hub_|R2_B4_WallMark_|Hub_StatusPillar|R_Corridor_(?:West|East|North|South)\d+$)')


def hub_frame(a):
    floor = floor_frame(a['MC_S22_Hub_Floor'])
    return u.Transform(location=floor.translation, rotation=u.MathLibrary.make_rot_from_zx(
        floor.rotation.get_axis_z(), a['MC_CentralElevator'].get_actor_forward_vector()))


def room_frame(a, name):
    if name == 'B3':
        return pose(floor_frame(a['MC_S22_B3_EntryPlatform']), (0, 3200, 0))
    return floor_frame(a[f'MC_S22_{name}_Floor'])


def direction(hub, degrees):
    angle = math.radians(degrees)
    return station.direction(hub, V(math.cos(angle), math.sin(angle), 0))


def axes(frame):
    return (frame.rotation.get_axis_x(), frame.rotation.get_axis_y(), frame.rotation.get_axis_z())


def envelope(label, frame, center, size):
    return label, pose(frame, center), tuple(n/2 for n in size)


def room_boxes(name, frame):
    h = HEIGHT[name]
    if name == 'BR':
        return [envelope(name, frame, (0,0,500), (2540,2540,1140))]
    bottom = -800 if name == 'B3' else 0
    bounds = [(name, (0,0,(h+bottom)/2), (5540,7340,h-bottom+140)),
              (name+'/Airlock', (0,-4140,250), (940,1140,640)),
              (name+'/Control', (0,4040,500), (1340,940,540))]
    if name == 'BM':
        bounds.append(('BM/Transfer', (3130,1800,250), (988,750,630)))
    return [envelope(label,frame,center,size) for label,center,size in bounds]


def gap(first, second):
    _, a, ha = first
    _, b, hb = second
    ax, bx = axes(a), axes(b)
    delta = b.translation-a.translation
    normals = (*ax,*bx,delta.normal(),*(p.cross(q).normal() for p in ax for q in bx if p.cross(q).length()>.0001))
    return max(abs(delta.dot(n))-sum(abs(n.dot(k))*h for k,h in zip(ax,ha))
               -sum(abs(n.dot(k))*h for k,h in zip(bx,hb)) for n in normals)


def cover(surface, bounds, step=175):
    _, frame, (x,y,z) = bounds
    nx, ny = max(1, math.ceil(2*x/step)), max(1, math.ceil(2*y/step))
    return min(surface.cover(frame.transform_location(V(x*(2*i/nx-1),y*(2*j/ny-1),z)))
               for i in range(nx+1) for j in range(ny+1)), (nx+1)*(ny+1)


def sections_for(hub, room, door, name):
    heading = direction(hub, 72*WINGS.index(name))
    start = hub.translation+heading*939
    right, forward, up = axes(room)
    hub_up = axes(hub)[2]
    mouth = room.transform_location(V(0,-1200 if name=='BR' else -4640,0))
    approach = mouth-forward*(155 if name=='BR' else 190)
    if name!='BR' and (door-mouth).dot(forward) < -65:
        approach = door-forward*125
    length = (approach-start).length()
    count = max(4,math.ceil(length/225))
    sections = [(start,heading.cross(hub_up).normal(),hub_up)]
    for i in range(1,count+1):
        t = i/count
        point = (start*(2*t**3-3*t*t+1) + heading*(length*(t**3-2*t*t+t))
                 + approach*(-2*t**3+3*t*t) + forward*(length*(t**3-t*t)))
        tangent = (start*(6*t*t-6*t)+heading*(length*(3*t*t-4*t+1))
                   +approach*(-6*t*t+6*t)+forward*(length*(3*t*t-2*t))).normal()
        across = tangent.cross((hub_up*(1-t)+up*t).normal()).normal()
        sections.append((point,across,across.cross(tangent).normal()))
    sections.append((mouth+forward*(8 if name=='BR' else 108),right,up))
    return sections


def hall_boxes(name, sections):
    result = []
    for i, ((a,x,up),(b,y,vu)) in enumerate(zip(sections,sections[1:])):
        frame = u.Transform(location=(a+b)/2,
                            rotation=u.MathLibrary.make_rot_from_yx((b-a).normal(),(x+y).normal()))
        local = [frame.inverse_transform_location(p+across*s+vertical*z)
                 for p,across,vertical in ((a,x,up),(b,y,vu)) for s in (-390,390) for z in (-76,582)]
        ranges = [(min(getattr(v,k) for v in local),max(getattr(v,k) for v in local)) for k in 'xyz']
        result.append(envelope(f'{name}/Hall/{i}',frame,tuple((lo+hi)/2 for lo,hi in ranges),
                               tuple(hi-lo for lo,hi in ranges)))
    return result


def bounds_for(rooms, sections):
    return {n:room_boxes(n,rooms[n])+hall_boxes(n,sections[n]) for n in WINGS}


def clearances(bounds):
    return [(gap(a,b),a[0],b[0]) for first,second in itertools.combinations(WINGS,2)
            for a,b in itertools.product(bounds[first],bounds[second])]


def find_layout(a, planet, surface):
    hub = hub_frame(a)
    old = {n:room_frame(a,LEGACY.get(n,n)) for n in WINGS}
    door = {n:old[n].inverse_transform_location(a['MC_SeedVault_Door' if n=='BR' else
            f'MC_{LEGACY.get(n,n)}_LabAccess'].get_actor_location()) for n in WINGS}
    # BM's approach has no access leaf. Reference its fixed airlock mouth.
    door['BM'] = V(0,-4140,0)
    for distance in range(8300,10801,350):
        rooms, sections = {}, {}
        roof_limits = {}
        for i,n in enumerate(WINGS):
            d = direction(hub,72*i)
            ground = surface.at(hub.translation+d*(4200 if n=='BR' else distance))
            up = planet.get_radial_up_vector(ground)
            for depth in range(2450,5201,160):
                frame = station.radial_frame(planet, ground-up*depth,d)
                hall = sections_for(hub,frame,frame.transform_location(door[n]),n)
                boxes = room_boxes(n,frame)+hall_boxes(n,hall)
                worst = min((cover(surface,b,450)[0],b[0]) for b in boxes)
                roof_limits[n] = max(roof_limits.get(n,(-math.inf,'')),worst)
                if worst[0] >= 865:
                    rooms[n], sections[n] = frame,hall
                    break
        if len(rooms)==5:
            worst = min(clearances(bounds_for(rooms,sections)))
            if worst[0]>=400:
                return hub,old,rooms,sections
            u.log(f'MARS_V3_LAYOUT distance={distance} clearance={worst}')
        else:
            u.log(f'MARS_V3_LAYOUT distance={distance} cover={roof_limits}')
    raise RuntimeError('Cannot place five wings with required cover and clearance')


def member(label, name):
    previous = LEGACY.get(name,name)
    if label=='MC_B4_SurfaceShortcut':
        return False
    if name=='BR':
        return label.startswith(('MC_SeedVault_','MC_S22_SeedVault_','MC_Joint_SeedVault_',
                                 'MC_Camera_SeedVault','MC_Tuantuan_','MC_R_Vault_','MC_Encounter_Tuantuan'))
    if label==f'MC_R_Supervisor_Desk{previous[-1]}' or name=='B2' and label=='MC_Audio_GreenhouseFlutter':
        return True
    if label==f'MC_Resource_{previous}':
        return True
    return any(label.startswith(f'MC_{p}{previous}_')
               for p in ('','MVP_','R_','R2_','V2_','S22_','Joint_','Resource_','Audio_','Access_'))


def rename(label):
    return re.sub(r'(?<=_)B4(?=_|$)','BM',label).replace('SeedVault','BR')


def remove_legacy(sub,a):
    retired = {'MC_R2_Hub_SeedVault_Reveal','MC_SeedVault_CollarNote','MC_B4_TunnelGate',
               'MC_B4_LabAccess','MC_R_Hub_Status'}
    removed = {k:v for k,v in a.items() if OLD.match(k) or k in retired or
               isinstance(v,u.JTSFaultyFlickerLight) and any(member(k,n) for n in ('B2','B3','BM'))}
    power = a['MC_Power']
    setp(power,powered_actors=[x for x in power.get_editor_property('powered_actors')
                              if x and x not in removed.values() and not MAIN.match(rename(x.get_actor_label()))])
    for k,actor in removed.items():
        assert sub.destroy_actor(actor),k
        del a[k]
    return len(removed)


def migrate(a, old, rooms):
    counts = {}
    for name in WINGS:
        members = {actor:k for k,actor in a.items() if member(k,name)}
        expected = {}
        for actor in members:
            t = actor.get_actor_transform()
            expected[actor] = u.Transform(
                location=rooms[name].transform_location(old[name].inverse_transform_location(t.translation)),
                rotation=(rooms[name].rotation*old[name].rotation.inversed()*t.rotation).rotator(), scale=t.scale3d)
        for actor,label in members.items():
            if actor.get_attach_parent_actor() not in members:
                actor.set_actor_transform(expected[actor],False,False)
            new = rename(label) if name in LEGACY else label
            if new!=label:
                actor.set_actor_label(new)
                a[new] = a.pop(label)
                if isinstance(actor,u.JTSInteriorZone):
                    setp(actor,zone_id=str(actor.get_editor_property('zone_id')).replace(LEGACY[name],name),
                         display_name=str(actor.get_editor_property('display_name')).replace(LEGACY[name],name))
        for actor,label in members.items():
            assert same_pose(actor.get_actor_transform(),expected[actor]),label
        counts[name] = len(members)
    return counts


def same_pose(a,b):
    return ((a.translation-b.translation).length()<.1 and (a.scale3d-b.scale3d).length()<.001
            and all(x.dot(y)>.999999 for x,y in zip(axes(a),axes(b))))


def glyphs(name):
    b = [(-3.5,0,1,9,0),(0,4,6,1,0),(.5,0,7,1,0),(.5,-4,7,1,0),
         (2.5,2,1,3,0),(3.5,-2,1,3,0)]
    letters = {
        'M': [(-3.5,0,1,9,0),(3.5,0,1,9,0),(-1.75,2.2,1,5.7,-38),(1.75,2.2,1,5.7,38)],
        'R': [(-3,0,1,9,0),(.5,4,6,1,0),(.5,.2,6,1,0),(3,2.1,1,3,0),(1.6,-2.1,1,5.2,-43)],
    }
    suffix = [(x+4.5,z,w,h,r) for x,z,w,h,r in letters[name[-1]]] if name in LEGACY else [
        (x,z,w,h,0) for x,z,w,h in glyph_parts(name)[6:]]
    return [(x-4.5,z,w,h,r) for x,z,w,h,r in b] + suffix


def main_light(label):
    return bool(MAIN.match(label) or label.startswith(P+'Main_'))


def material(name):
    return u.load_asset(STAGE+name)


class Build:
    def __init__(self, sub, actors, planet):
        self.args = (sub,actors,planet)
        self.sub, self.a, self.planet = self.args
        self.cube = u.load_asset('/Engine/BasicShapes/Cube')
        self.wall, self.deck, self.dark = map(material,('Wall','Deck','HallBlack'))

    def block(self, name, frame, xyz, size, mat=None, collision=True):
        return station.mesh_actor(*self.args,P+name,self.cube,pose(frame,xyz,scale=V(*(n/100 for n in size))),
                                  mat or self.wall,collision,'V3/Geometry')

    def solid(self,name,geometry,materials):
        mesh = geometry.asset('V3_'+name,materials)
        return station.mesh_actor(*self.args,P+name,mesh,geometry.frame,None,True,'V3/Geometry')

    def ring(self, hub):
        wall = SolidMesh(hub)
        opening = math.degrees(math.asin(.3))
        for heading in range(0,360,72):
            for start,end,bottom in ((heading-opening,heading+opening,500),
                                     (heading+opening,heading+72-opening,-43)):
                for i in range(8):
                    step = (end-start)/8
                    # Cover the shared edge between adjacent collision prisms.
                    dirs = [direction(hub,start+step*i-.08),direction(hub,start+step*(i+1)+.08)]
                    wall.prism([[hub.translation+d*r+axes(hub)[2]*z for r,z in
                                 ((1000,bottom),(1070,bottom),(1070,1043),(1000,1043))] for d in dirs])
        self.solid('Hub_WallShell',wall,[('Wall',self.wall)])

    def room_seams(self,rooms):
        for n,frame in rooms.items():
            groups = [(n,frame,2400 if n=='BR' else 5400,2400 if n=='BR' else 7200,HEIGHT[n])]
            if n!='BR':
                groups += [(n+'_Airlock',pose(frame,(0,-4140,0)),800,1000,500),
                           (n+'_Control',pose(frame,(0,4040,300)),1200,800,400)]
            for key,frame,w,d,h in groups:
                floor = self.a[f'MC_S22_{key}_OuterFloor']
                bottom = frame.inverse_transform_location(floor.get_actor_location()).z-10
                for x,y in itertools.product((-1,1),repeat=2):
                    self.block(f'{key}_ShellCorner_{x}_{y}',frame,(x*(w/2+35),y*(d/2+35),(h+57+bottom)/2),
                               (70,70,h+57-bottom),self.dark)
                for label,actor in self.a.items():
                    prefix = f'MC_S22_{key}_'
                    if label.startswith(prefix) and re.fullmatch(r'[NSEW]_Outer_(?:End|\d+Side)',label[len(prefix):]):
                        t = actor.get_actor_transform()
                        t.translation += axes(t)[2]*2.5
                        t.scale3d += V(0,0,1.15)
                        actor.set_actor_transform(t,False,False)
                        actor.static_mesh_component.set_cast_shadow(True)

    def ceiling_joints(self,rooms):
        for n in ('B2','B3','BR'):
            prefix = f'MC_S22_{n}_'
            room, height = rooms[n], HEIGHT[n]
            for label,actor in self.a.items():
                part = label.removeprefix(prefix)
                if label.startswith(prefix) and re.fullmatch(r'[NSEW]_(?:Inner|Outer)_\w+',part):
                    t = actor.get_actor_transform()
                    z = room.inverse_transform_location(t.translation).z
                    bottom, top = z-t.scale3d.z*50, z+t.scale3d.z*50
                    if top>=height-1:
                        # Seat both skins inside the outer roof while leaving door headers and sills in place.
                        new_top = height+65
                        t.translation += axes(room)[2]*((bottom+new_top)/2-z)
                        t.scale3d = V(t.scale3d.x,t.scale3d.y,(new_top-bottom)/100)
                        actor.set_actor_transform(t,False,False)
                    self.two_sided_shadow(actor)
                    if n in ('B2','B3') and '_Outer_' in part:
                        actor.static_mesh_component.set_material(0,self.dark)
                elif label in (prefix+'Roof',prefix+'OuterRoof') or label.startswith(P+n+'_ShellCorner_'):
                    self.two_sided_shadow(actor)
                    if n in ('B2','B3') and part=='OuterRoof':
                        actor.static_mesh_component.set_material(0,self.dark)
            if n in ('B2','B3'):
                self.ceiling_flashing(n,room,height)

    def ceiling_flashing(self,name,room,height):
        # The stepped returns overlap at the corners and cover the exposed edges of both roof skins.
        for side in (-1,1):
            along_y = self.block(f'{name}_CeilingSeal_X{side}',room,(side*2655,0,height-86),
                                 (160,7270,260),self.dark)
            along_x = self.block(f'{name}_CeilingSeal_Y{side}',room,(0,side*3555,height-88),
                                 (5160,160,264),self.dark)
            self.two_sided_shadow(along_y)
            self.two_sided_shadow(along_x)
        if name=='B2':
            for label,actor in list(self.a.items()):
                if label.startswith('MC_MVP_B2_CeilingPanel_'):
                    actor.static_mesh_component.set_material(0,self.deck)
                    self.two_sided_shadow(actor)
                elif label.startswith('MC_S22_B2_RampPillar_'):
                    center = room.inverse_transform_location(actor.get_actor_location())
                    size = actor.get_actor_scale3d()*100
                    cap = self.block(label.removeprefix('MC_S22_')+'_CeilingCap',room,
                                     (center.x,center.y,height-22),(size.x+8,size.y+8,112),self.dark)
                    self.two_sided_shadow(cap)

    @staticmethod
    def two_sided_shadow(actor):
        mesh = actor.static_mesh_component
        mesh.set_cast_shadow(True)
        setp(mesh,cast_shadow_as_two_sided=True)

    def corridor(self,name,hub,sections):
        mesh = SolidMesh(hub)
        mesh.tunnel(sections,(-300,300,0,500),(-390,390,-76,582))
        liner = self.solid(f'Hall_{name}_Liner',mesh,[('Deck',self.deck),('Liner',self.wall)])
        for i, (first,second) in enumerate(zip(sections,sections[1:])):
            a,b = first[0],second[0]
            frame = u.Transform(location=(a+b)/2,
                                rotation=u.MathLibrary.make_rot_from_yx((b-a).normal(),(first[1]+second[1]).normal()))
            station.room_zone(*self.args,f'V3Hall_{name}_{i:02}',frame,665,(b-a).length()+80,520,[liner])
        for label in (f'MC_{name}_Zone',f'MC_{name}_Airlock_Zone',f'MC_{name}_EntryConnector_Zone'):
            if label in self.a:
                zone = self.a[label]
                setp(zone,floor_actors=[a for a in zone.get_editor_property('floor_actors') if a]+[liner])

    def lamp(self,name,frame,xyz,intensity,radius,color,on=True):
        actor = station.spawn(*self.args,P+name,u.PointLight,pose(frame,xyz),'V3/Lighting')
        light = actor.point_light_component
        light.set_mobility(u.ComponentMobility.MOVABLE)
        light.set_intensity(intensity)
        light.set_attenuation_radius(radius)
        light.set_light_color(u.LinearColor(*color,1))
        light.set_cast_shadows(True)
        light.set_indirect_lighting_intensity(0)
        light.set_volumetric_scattering_intensity(0)
        light.set_visibility(on)
        if name.startswith('Main_'):
            self.tag_main_light(actor)

    @staticmethod
    def tag_main_light(actor):
        if MAIN_LIGHT_TAG not in [str(tag) for tag in actor.tags]:
            actor.tags = [*actor.tags,MAIN_LIGHT_TAG]

    def warning(self,name,frame,xyz,green=False,radius=800):
        self.lamp('Warning_'+name,frame,xyz,38 if green else 32,radius,
                  (.35,1.,.10) if green else (1.,.045,.055))
        self.block('Lens_'+name,frame,xyz,(15,15,27),material('ClearedGreen' if green else 'BeaconDim'),False)

    def blackout_mains(self):
        power = self.a['MC_Power']
        setp(power,powered_actors=[actor for actor in power.get_editor_property('powered_actors')
                                  if actor and not main_light(actor.get_actor_label())])
        for label,actor in self.a.items():
            if main_light(label):
                actor.get_component_by_class(u.LightComponent).set_visibility(False)
                self.tag_main_light(actor)

    def lighting(self,hub,rooms,sections):
        for wing in ('B1','B2','B3','BM'):
            setp(self.a[f'MC_{wing}_ControlTerminal'],online_lights=[])
        beacon = self.a['MC_R2_B1_Beacon']
        setp(beacon,lit_intensity=0,offline_material=self.dark,dim_material=self.dark)
        beacon.lens.set_material(0,self.dark)
        beacon.local_light.set_intensity(0)
        for i,n in enumerate(WINGS):
            frame = pose(hub,(0,0,0),72*i)
            for flank in (-1,1):
                self.warning(f'Hub_{n}_{flank}',frame,(850,flank*326,99),n=='BM')
            for end,s in enumerate((sections[n][1],sections[n][-2])):
                point,across,up = s
                frame = u.Transform(location=point,rotation=u.MathLibrary.make_rot_from_zx(up,across))
                for flank in (-1,1):
                    self.warning(f'Hall_{n}_{end}_{flank}',frame,(flank*270,0,86),n=='BM')
            point,across,up = sections[n][len(sections[n])//2]
            frame = u.Transform(location=point,rotation=u.MathLibrary.make_rot_from_zx(up,across))
            self.lamp(f'Main_Hall_{n}',frame,(0,0,458),1350,1350,(.88,.92,1),False)
        self.lamp('Main_Hub',hub,(0,0,950),2500,1460,(.88,.92,1),False)
        self.lamp('Main_BR',rooms['BR'],(0,0,945),3400,2100,(.85,.92,1),False)

    def br_combat_lights(self,room):
        for x,y in itertools.product((-1,1),repeat=2):
            name = f'BR_Combat_{x}_{y}'
            self.lamp(name,room,(x*690,y*700,780),74,1850,(.59,.71,1))
            light = self.a[P+name].point_light_component
            light.set_source_radius(110)
            light.set_soft_source_radius(52)
        fill = self.a.pop(P+'BR_CeilingFill',None)
        if fill:
            assert self.sub.destroy_actor(fill)
        # The emergency lights remain soft, while the cover pillars keep their collision.
        for label,actor in self.a.items():
            if label.startswith('MC_Tuantuan_ChargePillar_'):
                actor.static_mesh_component.set_cast_shadow(False)

    def room_warnings(self,rooms):
        for n in ('B2','B3','BM'):
            for x,y in itertools.product((-1,1),repeat=2):
                if n=='BM':
                    y_pos = -3290 if (x,y)==(-1,-1) else y*3060
                    name = f'{n}_{x}_{y}'
                    self.warning(name,rooms[n],(x*2480,y_pos,155),radius=2050)
                    if (x,y)==(-1,-1):
                        lens = self.a[P+'Lens_'+name]
                        lens.set_actor_location(rooms[n].transform_location(V(-2689,-3500,155)),False,False)
                else:
                    self.warning(f'{n}_{x}_{y}',rooms[n],(x*2560,y*3450,125))

    def sign_glyph(self,actor,name):
        actor.glyph.clear_instances()
        for x,z,w,h,r in glyphs(name):
            actor.glyph.add_instance(u.Transform(location=V(11,-x*11,z*11), rotation=u.Rotator(roll=-r),
                                                 scale=V(.06,w*.11,h*.11)))

    def bm_wallmark(self,room):
        parts = glyphs('BM')
        prefix = P+'BM_WallMark_'
        for label in list(self.a):
            if label.startswith(prefix) and int(label.removeprefix(prefix))>=len(parts):
                assert self.sub.destroy_actor(self.a.pop(label)),label
        for i,(x,z,w,h,r) in enumerate(parts):
            mount = pose(room,(-2696,BM_WALLMARK_Y-x*53,327+z*53),90)
            mount.rotation *= u.Rotator(pitch=r).quaternion()
            self.block(f'BM_WallMark_{i:02}',mount,(0,0,0),(w*53,6.5,h*53),material('WallMark'),False)

    def signs(self,hub,rooms):
        mats = {k:material(m) for k,m in (('frame','SignFrame'),('glyph','DoorGlyph'),('red','LockedRed'),
                                          ('green','ClearedGreen'))}
        for i,n in enumerate(WINGS):
            d,up = direction(hub,72*i),axes(hub)[2]
            frame = u.Transform(location=hub.translation+d*974+up*646,
                                rotation=u.MathLibrary.make_rot_from_xz(-d,up))
            old = LEGACY.get(n,n)
            actor = self.a.pop(f'MC_R2_Hub_{old}_Neon')
            for side in (-1,1):
                key = f'MC_R2_Hub_{old}_Bracket_{side}'
                assert self.sub.destroy_actor(self.a.pop(key)),key
            label = f'MC_R2_Hub_{n}_Neon'
            actor.set_actor_label(label)
            self.a[label] = actor
            station.attach(actor,frame,self.planet)
            configure_hub_neon(actor,'B1',self.cube,mats)
            if n=='BM':
                setp(actor,cleared_flag='None',locked_material=mats['green'],locked_color=u.LinearColor(*GREEN,1))
                actor.neon.set_material(0,mats['green'])
                actor.wall_wash.set_light_color(u.LinearColor(*GREEN,1))
            else:
                setp(actor,cleared_flag=AUTH if n=='BR' else f'Mars_{n}_Restarted')
            actor.wall_wash.set_intensity(115)
            for side in (-1,1):
                self.block(f'HubSign_{n}_Mount_{side}',frame,(-32,side*133,0),(67,30,110),mats['frame'],False)

    def mount_br_camera(self,room):
        camera = self.a['MC_Camera_BR']
        right, _, up = axes(room)
        mount = u.Transform(location=room.transform_location(V(1200,1090,875)),
                            rotation=u.MathLibrary.make_rot_from_zx(up,-right))
        world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
        mount_mesh, head_mesh = hub_camera_meshes(world)
        camera.mesh.set_static_mesh(mount_mesh)
        setp(camera.mesh,override_materials=[])
        station.attach(camera,mount,self.planet)
        head = camera_component(camera,camera.mesh,u.StaticMeshComponent,'CameraHead')
        head.set_mobility(u.ComponentMobility.MOVABLE)
        head.set_static_mesh(head_mesh)
        head.set_collision_profile_name('BlockAllDynamic')
        head.set_collision_response_to_channel(u.CollisionChannel.ECC_CAMERA,u.CollisionResponseType.ECR_IGNORE)
        setp(head,can_ever_affect_navigation=False)
        pivot = V(41,0,-17)
        aim = mount.inverse_transform_location(room.transform_location(V(0,0,140)))-pivot
        head.set_relative_location_and_rotation(pivot,u.MathLibrary.make_rot_from_xz(aim,V(0,0,1)),False,False)
        setp(camera,break_presentation_mesh=head)

    def fixup(self,rooms):
        for name in WINGS:
            self.sign_glyph(self.a[f'MC_R2_Hub_{name}_Neon'],name)
        self.bm_wallmark(rooms['BM'])
        self.blackout_mains()
        self.room_warnings(rooms)
        self.ceiling_joints(rooms)
        self.mount_br_camera(rooms['BR'])
        self.br_combat_lights(rooms['BR'])
        habitat = rooms['B2'].inverse_transform_location(self.a['MC_B2_Moths'].get_actor_location())
        flutter = self.a['MC_Audio_GreenhouseFlutter']
        flutter.set_actor_location(rooms['B2'].transform_location(V(habitat.x,habitat.y,habitat.z+150)),False,False)

    def access(self,rooms):
        wall = station.spawn(*self.args,P+'BM_SealedBreachWall',u.JTSFacilityController,
                             pose(rooms['BM'],(2735,1800,250),scale=V(.70,6.08,5.08)),'V3/Geometry')
        # Automatic controllers exclude interaction. Requiring the same flag
        # lets this controller observe a grant without ever granting it itself.
        setp(wall,completed_flag=BREACH,automatic=True,hide_mesh_when_active=True,can_be_damaged=False)
        station.requirements(wall,[BREACH])
        mesh = wall.get_component_by_class(u.StaticMeshComponent)
        mesh.set_static_mesh(self.cube)
        mesh.set_material(0,self.wall)
        mesh.set_collision_profile_name('BlockAll')
        self.br_access()
        setp(self.a['MC_BM_ControlTerminal'],tracking_label='BM 主控终端')
        shortcut = self.a.pop('MC_B4_SurfaceShortcut')
        setp(shortcut,display_name='沿坍方通道返回 BM')
        shortcut.set_actor_label('MC_BM_SurfaceShortcut')
        self.a['MC_BM_SurfaceShortcut'] = shortcut

    def br_access(self):
        door = self.a['MC_BR_Door']
        setp(door,display_name='BR 种子库门禁',required_credential_ids=[],required_credential_id=AUTH,
             required_credential_count=1,locked_prompt='BR 未授权',missing_credential_prompt='BR 未授权')
        station.requirements(door,[AUTH])
        configure_seed_vault_reader(door)

    def director(self,hub):
        data = u.load_asset(LOG)
        setp(data,body='B1 菌丝工坊、B2 授粉温室和 B3 鱼菜共生池已进入保护停机。各区工艺设备须由主管重新登记才能重启。\n'
                       '火卫一中转港说，要用漫游车在斯蒂克尼陨坑旁压出一个从轨道就能看见的巨大嫩芽徽记，'
                       '拍十周年纪念照。昨晚起就一直联系不上他们。')
        at = pose(hub,(-430,-495,144),55)
        doc = station.spawn(*self.args,'MC_Hub_DirectorLog',u.JTSReadableDocument,at,'V3/Signage')
        shape(doc.get_component_by_class(u.StaticMeshComponent),(0,0,0),(8,42,31),'M_MP_PowerGold')
        setp(doc,document=data,display_name=data.get_editor_property('title'))
        self.block('Hub_DirectorLogShelf',at,(0,0,-35),(40,105,20))
        return data


def current_layout(a):
    hub = hub_frame(a)
    rooms = {n:room_frame(a,n) for n in WINGS}
    doors = {n:a['MC_BR_Door' if n=='BR' else f'MC_{n}_LabAccess'].get_actor_location()
             for n in WINGS if n!='BM'}
    doors['BM'] = rooms['BM'].transform_location(V(0,-4140,0))
    return hub,rooms,{n:sections_for(hub,rooms[n],doors[n],n) for n in WINGS}


def audit(a, surface, hub, rooms, sections):
    errors = []
    def check(condition,evidence):
        if not condition:
            errors.append(evidence)
    bounds = bounds_for(rooms,sections)
    pairs = clearances(bounds)
    distance,*closest = min(pairs)
    check(distance>=400,f'Rock clearance {distance:.2f} cm between {closest}')
    cover_m, sampled = {},0
    for n,items in bounds.items():
        result = [cover(surface,b) for b in items]
        minimum = min(v for v,_ in result)
        cover_m[n] = round(minimum/100,3)
        sampled += sum(count for _,count in result)
        check(minimum>=800,f'{n} cover {minimum:.2f} cm')
    # The protected elevator shaft pierces the real mesh. Measure the Hub
    # backing everywhere except the existing lift penetration.
    hub_samples = [(surface.cover(hub.transform_location(V(x,y,1070))),x,y)
                   for x,y in itertools.product(range(-1075,1076,43),repeat=2)]
    open_shaft = [(x,y) for depth,x,y in hub_samples if depth < 0 and math.hypot(x,y)<500]
    covered = [depth for depth,x,y in hub_samples if (x,y) not in open_shaft]
    cover_m['Hub'] = round(min(covered)/100,3)
    sampled += len(covered)
    check(min(covered)>=800,f'Hub cover outside lift shaft {min(covered):.2f} cm')
    angles = {}
    for i,n in enumerate(WINGS):
        sign = a[f'MC_R2_Hub_{n}_Neon']
        q = hub.inverse_transform_location(sign.get_actor_location())
        angles[n] = round(math.degrees(math.atan2(q.y,q.x))%360,3)%360
        check(abs(angles[n]-72*i)<.01,n+' sign bearing')
        q = hub.inverse_transform_location(rooms[n].translation)
        actual = (math.degrees(math.atan2(q.y,q.x))+180-72*i)%360-180
        check(abs(actual)<.02,n+' room bearing')
        flag = AUTH if n=='BR' else 'None' if n=='BM' else f'Mars_{n}_Restarted'
        check(sign.neon.get_instance_count()==1 and sign.glyph.get_instance_count()==len(glyphs(n))
              and not list(sign.get_editor_property('cleared_flags')) and str(sign.get_editor_property('cleared_flag'))==flag,
              n+' sign configuration')
        check(sign.neon.get_material(0).get_name().endswith('ClearedGreen' if n=='BM' else 'LockedRed'),
              n+' initial neon material')
        for label,_,_ in room_boxes(n,rooms[n]):
            key = label.replace('/','_')
            if key=='BM_Transfer':
                continue
            for face in ('OuterFloor','OuterRoof','N_Outer_End','S_Outer_End','W_Outer_End','E_Outer_End'):
                c = a[f'MC_S22_{key}_{face}'].static_mesh_component
                check(c.is_visible() and c.get_collision_enabled()!=u.CollisionEnabled.NO_COLLISION,f'{key} {face}')
    alerts = {n:sum(k.startswith(P+'Warning_'+n+'_') for k in a)
              for n in ('Hub',*('Hall_'+n for n in WINGS),'B1','B2','B3','BM','BR')}
    check(alerts=={'Hub':10,**{'Hall_'+n:4 for n in WINGS},'B1':0,'B2':4,'B3':4,'BM':4,'BR':0},'Warning lights')
    flashes = [x for x in a.values() if isinstance(x,u.JTSFaultyFlickerLight)
               and (x.get_actor_location()-hub.translation).length()<20000]
    check(len(flashes)==5 and all(member(x.get_actor_label(),'B1') for x in flashes),'Flicker allocation')
    mains = [x for k,x in a.items() if main_light(k)]
    access_lights = [x for k,x in a.items() if ACCESS_LIGHT.fullmatch(k)]
    check(len(access_lights)==8,'Four airlocks with distinct approach and exit lights')
    combat = [x for k,x in a.items() if k.startswith(P+'BR_Combat_')]
    surface_power = a['MC_Power'].get_editor_property('powered_actors')
    check(all(not x.get_component_by_class(u.LightComponent).is_visible() and x not in surface_power
              and MAIN_LIGHT_TAG in [str(tag) for tag in x.tags] for x in mains),
          'Main light blackout')
    check(len(combat)==4 and all(x.point_light_component.is_visible() and x not in surface_power for x in combat),
          'Independent BR lighting')
    pillars = [actor.static_mesh_component for label,actor in a.items()
               if label.startswith('MC_Tuantuan_ChargePillar_')]
    check(len(pillars)==2 and all(not c.get_editor_property('cast_shadow')
                                 and c.get_collision_enabled()!=u.CollisionEnabled.NO_COLLISION for c in pillars),
          'BR pillar collision and ceiling shadow correction')
    check(all(not a[f'MC_{n}_ControlTerminal'].get_editor_property('online_lights') for n in ('B1','B2','B3','BM')),
          'Legacy main light bindings')
    wall = a[P+'BM_SealedBreachWall']
    check(not wall.get_editor_property('can_be_damaged') and str(wall.get_editor_property('completed_flag'))==BREACH
          and str(wall.get_component_by_class(u.StaticMeshComponent).get_collision_profile_name())=='BlockAll',
          'Breach wall flag/collision')
    br = a['MC_BR_Door']
    requirements = br.get_component_by_class(u.JTSFacilityConditionComponent).get_editor_property('requirements')
    check(str(br.get_editor_property('required_credential_id'))==AUTH
          and not br.get_editor_property('required_credential_ids')
          and [str(req.get_editor_property('id')) for req in requirements]==[AUTH],
          'BR single physical credential and facility flag')
    check(a['MC_BM_SurfaceShortcut'].get_editor_property('destination')==a['MC_BM_ShortcutArrival']
          and bool(a['MC_BM_Shortcut'].get_editor_property('destination')),'Worm shortcut links')
    legacy = [k for k in a if not k.startswith('MC_S25_') and
              (k.startswith('MC_Hub_StatusPillar') or re.search(r'(?:_|^)B4(?:_|$)|SeedVault',k))]
    check(not legacy,f'Legacy labels {legacy}')
    mark = [x for k,x in a.items() if k.startswith(P+'BM_WallMark_')]
    check(len(mark)==len(glyphs('BM')),'BM wallmark has only the current glyph parts')
    camera = a['MC_Camera_BR']
    head = camera.get_editor_property('break_presentation_mesh')
    local = rooms['BR'].inverse_transform_location(camera.get_actor_location())
    target = rooms['BR'].transform_location(V(0,0,140))
    check(head and (local-V(1200,1090,875)).length()<.1
          and head.get_forward_vector().dot((target-head.get_world_transform().translation).normal())>.9999,
          'BR camera wall mount and arena aim')
    for n in ('B2','B3','BR'):
        prefix = f'MC_S22_{n}_'
        for label,actor in a.items():
            if not label.startswith(prefix):
                continue
            part = label.removeprefix(prefix)
            if part in ('Roof','OuterRoof') or re.fullmatch(r'[NSEW]_(?:Inner|Outer)_\w+',part):
                mesh = actor.static_mesh_component
                check(mesh.get_editor_property('cast_shadow_as_two_sided'),label+' two-sided shadow')
                if part not in ('Roof','OuterRoof') and not part.endswith('Sill'):
                    t = actor.get_actor_transform()
                    top = rooms[n].inverse_transform_location(t.translation).z+t.scale3d.z*50
                    check(abs(top-HEIGHT[n]-65)<.1,label+' roof overlap')
        if n in ('B2','B3'):
            seals = [actor.static_mesh_component for label,actor in a.items() if label.startswith(f'{P}{n}_CeilingSeal_')]
            check(len(seals)==4 and all(c.get_editor_property('cast_shadow_as_two_sided') for c in seals),
                  n+' continuous opaque ceiling returns')
    flutter = rooms['B2'].inverse_transform_location(a['MC_Audio_GreenhouseFlutter'].get_actor_location())
    check(abs(flutter.x)<2700 and abs(flutter.y)<3600 and 0<flutter.z<HEIGHT['B2'],'Flutter audio is in B2')
    return dict(errors=errors,bearings_deg=angles,roof_cover_m=cover_m,cover_samples=sampled,
                clearance_pairs=len(pairs),clearance_m=round(distance/100,3),nearest_envelopes=closest,
                existing_lift_bore_samples=len(open_shaft),
                warning_lights=alerts,main_lights_off=len(mains),airlock_lights_off=len(access_lights),
                br_combat_lights=len(combat),b1_faulty_flicker_lights=len(flashes),
                corridor_lengths_m={n:round(sum((b[0]-a[0]).length() for a,b in zip(s,s[1:]))/100,2)
                                    for n,s in sections.items()})


def run():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert not editor.get_game_world(),'Stop PIE before authoring'
    world = editor.get_editor_world()
    if not world or world.get_name()!='L_SpaceWorld':
        assert levels.load_level(MAP)
    sub,a,planet = station.context()
    surface = Surface(planet)
    signature = station.planet_signature(planet)
    if P+'Hub_WallShell' in a:
        hub, rooms, sections = current_layout(a)
        Build(sub,a,planet).fixup(rooms)
        assert station.planet_signature(planet)==signature,'Mars surface changed'
        result = audit(a,surface,hub,rooms,sections)
        assert not result['errors'],result['errors']
        assert levels.save_current_level()
        u.log('MARS_V3_STEP1_FIXUP '+json.dumps(result,sort_keys=True))
        return result
    hub,old,rooms,sections = find_layout(a,planet,surface)
    unrelated = {k:(x.get_actor_transform(),x.get_attach_parent_actor()) for k,x in a.items()
                 if not any(member(k,n) for n in WINGS)}
    removed = remove_legacy(sub,a)
    moved = migrate(a,old,rooms)
    build = Build(sub,a,planet)
    build.ring(hub)
    build.room_seams(rooms)
    for n in WINGS:
        build.corridor(n,hub,sections[n])
    build.signs(hub,rooms)
    build.lighting(hub,rooms,sections)
    build.access(rooms)
    build.fixup(rooms)
    document = build.director(hub)
    assert station.planet_signature(planet)==signature,'Mars surface changed'
    protected = 0
    for k,(t,parent) in unrelated.items():
        if k in a and not k.startswith('MC_R2_Hub_') and k!='MC_Hub_DirectorLog':
            assert same_pose(t,a[k].get_actor_transform()) and a[k].get_attach_parent_actor()==parent,k
            protected += 1
    result = audit(a,surface,hub,rooms,sections)
    result.update(migrated_actors=moved,protected_actor_poses=protected,retired_actors=removed)
    u.log('MARS_V3_STEP1 '+json.dumps(result,sort_keys=True))
    assert not result['errors'],result['errors']
    assert u.EditorAssetLibrary.save_loaded_asset(document,False)
    assert levels.save_current_level()
    return result


if __name__=='__main__':
    report = run()
    path = Path(u.Paths.project_saved_dir())/'MarsV3Step1Audit.json'
    previous = json.loads(path.read_text(encoding='utf-8')) if path.exists() else {}
    path.write_text(json.dumps(previous | report,indent=2),encoding='utf-8')
