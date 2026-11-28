"""Run the Mars MVP route collision and enclosure audit on L_SpaceWorld.

Run in the editor with `py Tools/Editor/audit_mars_station_joints.py`. The editor
fixture poses the sliding leaves open and restores them before returning. PIE
callers can pass the live character and the actual opened doors to StationAudit.
"""

from collections import Counter
from contextlib import contextmanager
from dataclasses import dataclass
import json
import math
from pathlib import Path
import sys

import unreal as u

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from rebuild_mars_station_structure import context
from rebuild_mars_v3_underground import floor_frame
from repair_mars_station_joints import WINGS, SECTORS, door_for, frames, hall_sill, hall_spine, ramp_sections, room_frame, unit_frame

V = u.Vector
NONE = u.DrawDebugTrace.NONE
BLOCK = u.CollisionResponseType.ECR_BLOCK
PAWN = u.CollisionChannel.ECC_PAWN
VISIBILITY = u.TraceTypeQuery.TRACE_TYPE_QUERY1
OBJECTS = [getattr(u.ObjectTypeQuery, f'OBJECT_TYPE_QUERY{i}') for i in range(1, 7)]
STEP_CM = 15
MAX_STEP_CM = 10
DOORS = ('MC_B4_TunnelGate', 'MC_R_EcologyEntranceDoor')


@dataclass
class Route:
    name: str
    sections: list
    enclosed: bool = True

    def samples(self):
        for i, (a, b) in enumerate(zip(self.sections, self.sections[1:])):
            count = max(1, math.ceil((b[0]-a[0]).length()/STEP_CM))
            for j in range(count + int(i == len(self.sections)-2)):
                s = j/count
                yield (a[0] + (b[0]-a[0])*s, (a[1] + (b[1]-a[1])*s).normal(),
                       a[2] + (b[2]-a[2])*s, a[3] + (b[3]-a[3])*s)


def local_route(name, frame, points, across=None, enclosed=True):
    if not across:
        heading = V(*points[-1][:3]) - V(*points[0][:3])
        across = V(heading.y, -heading.x, 0).normal()
    side = u.MathLibrary.transform_direction(frame, across)
    return Route(name, [(frame.transform_location(V(x,y,z)),side,floor,body) for x,y,z,floor,body in points], enclosed)


def routes(actors, planet):
    hub = floor_frame(actors['MC_S22_Hub_Floor'])
    for sector in SECTORS:
        sill = hall_sill(actors, sector)
        door = door_for(actors, sector).get_actor_location()
        spine = hall_spine(actors, sector)
        first = hub.translation + (spine[0] - hub.translation).normal()*610
        sections = frames([first, *spine], planet, hub.rotation.get_axis_z(), sill.rotation.get_axis_z())
        # Cover the full clear mouth with rays and run the capsule as close to
        # either jamb as its own radius allows. Blend the columns at the taper.
        points = []
        for point, across, _ in sections:
            difference = abs(sill.inverse_transform_location(point).y - sill.inverse_transform_location(door).y)
            narrow = 193 if sector == 'SeedVault' else 226
            width = min(285, narrow + max(0, difference-160)*.33)
            radius = (point-hub.translation).length()
            if radius < 1100:
                width = min(width, 268)
            body = min(width-63, 122 if sector == 'SeedVault' and difference < 170 else width-63)
            points.append((point, across, width, body))
        yield Route(f'{sector}/HubHall', points)
        if sector == 'SeedVault':
            yield local_route('SeedVault/SafetyDoor', sill, [(0,y,0,193,122) for y in (-1375,-1200,-1120,-1020)])
            yield local_route('SeedVault/Hall', sill, [(0,y,0,192,120) for y in (-1020,-740,-420)])
            continue
        airlock_start = -990 if sector == 'B3' else -447
        yield local_route(f'{sector}/AirlockHall', sill, [(0,y,0,w,b) for y,w,b in (
            (airlock_start,221,165), (-335,221 if sector != 'B3' else 276,165 if sector != 'B3' else 216),
            (-230,280,224), (350,289,228), (675,288,227), (920,282,223))])
        frame = room_frame(actors, sector)
        ramp = ramp_sections(actors, sector)
        control = [(p,side,139,91) for p,side,_ in ramp]
        control.insert(0, (frame.transform_location(V(-400,2820 if sector == 'B3' else 2750,0)),frame.rotation.get_axis_x(),139,91))
        control.append((frame.transform_location(V(-400,3815,300)),frame.rotation.get_axis_x(),139,91))
        yield Route(f'{sector}/ControlRampApproach', control)
        # Two aisles leave the working equipment and the pool's intentional ice breakage intact.
        x = {'B1':-1960,'B2':-2515,'B3':-2540,'B4':-2600}[sector]
        floor, body = (72,36) if sector == 'B4' else (116,66)
        yield local_route(f'{sector}/HallAisle', frame, [(x,y,0,floor,body) for y in (-3180,0,3040)])
        if sector != 'B3':
            entry_y, entry_width = (-3454,8) if sector == 'B1' else (-3370,52)
            yield local_route(f'{sector}/HallEntryCrossing', frame, [(q,entry_y,0,entry_width,entry_width/2) for q in (0,x)])
            if sector == 'B1':
                yield local_route('B1/HallRampCrossing', frame, [(q,2850,0,36,18) for q in (x,-1050)])
                yield local_route('B1/HallRampTurn', frame, [(-1050,y,0,35,18) for y in (2850,2940)])
                yield local_route('B1/HallRampLanding', frame, [(q,2940,0,15,7) for q in (-1050,-400)])
            else:
                end_y = 2820 if sector == 'B4' else 2890
                yield local_route(f'{sector}/HallRampCrossing', frame, [(q,end_y,0,52,24) for q in (x,-400)])
            yield local_route(f'{sector}/HallAisleEntry', frame, [(x,y,0,floor,body) for y in (entry_y,-3180)])
        for end, y in (('Entry', -3300), ('End', 2875)):
            if sector == 'B3':
                yield local_route(f'B3/{end}Platform', frame, [(x,y,0,95,45) for x in (-2540,0,2540)])
    b3 = room_frame(actors, 'B3')
    yield local_route('B3/EastDeck', b3, [(2540,y,0,125,75) for y in (-3160,0,3140)])
    for side in (-1,1):
        for index, x in enumerate(range(-2200,2201,400)):
            yield local_route(f'B3/IceEndSeam{side}/{index}', b3, [(x,side*y,0,110,62) for y in (2900,2800,2670)])
        for index, y in enumerate(range(-2600,2601,400)):
            yield local_route(f'B3/IceSideSeam{side}/{index}', b3, [(side*x,y,0,110,62) for x in (2515,2400,2290)])
    b4 = room_frame(actors, 'B4')
    yield local_route('B4/TunnelTransfer', b4, [(x,1800,0,278,213) for x in (2420,2725,3000,3410)])
    yield local_route('B4/Shortcut', b4, [(x,0,0,125,70) for x in (2260,2330,2400)])
    exit_point = actors['MC_B4_Shortcut'].get_editor_property('destination').get_actor_location()
    exit_door = actors['MC_B4_SurfaceShortcut'].get_actor_location()
    up = planet.get_radial_up_vector(exit_point)
    away = exit_point-exit_door
    forward = (away-up*away.dot(up)).normal()
    exit_frame = u.Transform(location=exit_point,rotation=u.MathLibrary.make_rot_from_yz(forward,up))
    yield local_route('Surface/B4ShortcutLanding', exit_frame, [(0,y,-112,62,26) for y in (0,65,135)], enclosed=False)
    dome = unit_frame(actors['MC_R_EcologyEntranceDoor'])
    yield local_route('Surface/EcologyEntrance', dome, [(x,0,z,w,b) for x,z,w,b in (
        (-480,0,245,180),(-187,0,128,77),(-110,0,124,75),(98,-4,124,75),
        (190,-23,155,96),(330,-40,192,132),(490,-54,206,140),(655,-74,210,140))], enclosed=False)


def xyz(point):
    return [round(d, 3) for d in point.to_tuple()]


def underground_boundary(label):
    return label.startswith(('MC_Joint_', 'MC_S22_', 'MC_CSL_', 'MC_B4_Transfer', 'MC_MVP_B3_IcePoolGrid'))


def walk_surface(label):
    return (underground_boundary(label) and not any(s in label for s in ('OuterFloor','Backing','Wall','Jamb','Header'))
            or label.startswith(('MC_R_DomeDeck_', 'MC_R_Flow_Entry', 'MC_R_Flow_ConcreteFoundation'))
            or label.startswith(('MC_MVP_B4_Aisle_', 'MC_MVP_B4_Concrete_'))
            or label in ('Mars_Surface','MC_R_EcologyEntranceDoor'))


def ray_directions():
    for yaw in range(0, 360, 10):
        for pitch in (-72, -42, -18, 0, 18, 42, 72):
            az, tilt = math.radians(yaw), math.radians(pitch)
            yield math.cos(az)*math.cos(tilt), math.sin(az)*math.cos(tilt), math.sin(tilt)
    yield 0, 0, -1
    yield 0, 0, 1


class StationAudit:
    def __init__(self, world, actors, planet, pawn, sight=True):
        self.world, self.actors, self.planet = world, actors, planet
        self.hub = floor_frame(actors['MC_S22_Hub_Floor'])
        self.capsule = pawn.get_component_by_class(u.CapsuleComponent)
        self.radius, self.half = self.capsule.get_scaled_capsule_size()
        self.floor_angle = pawn.get_component_by_class(u.CharacterMovementComponent).get_walkable_floor_z()
        self.profile = self.capsule.get_collision_profile_name()
        self.ignore = [pawn]
        # For the enclosure pass only the authored structural shell can be an
        # endpoint. Furniture, enemies, doors and the planet cannot mask a leak.
        self.sight_ignore = [pawn, planet.get_gameplay_surface_actor()]
        self.directions = tuple(ray_directions())
        self.sight = sight
        self.stats = Counter()
        self.failures = []
        self.failure_counts = Counter()
        self.max_step = 0

    def fail(self, route, check, where, **details):
        key = route, check
        self.failure_counts[key] += 1
        if self.failure_counts[key] <= 50:
            self.failures.append(dict(route=route, check=check, hub_cm=xyz(self.hub.inverse_transform_location(where)), **details))

    def floor(self, route, sample, up, previous):
        def trace(point):
            self.stats['floor_rays'] += 1
            hit = u.SystemLibrary.line_trace_single_by_profile(self.world, point + up*53, point - up*126,
                         self.profile, False, self.ignore, NONE, False)
            return hit.to_tuple() if hit else None

        def valid(h):
            return h and walk_surface(h[9].get_actor_label()) and h[7].dot(up) >= self.floor_angle and not h[1]

        h = trace(sample)
        if not valid(h):
            side = (sample-self.hub.translation).cross(up).normal()
            for offset in (side,up.cross(side)):
                first, second = trace(sample-offset*.3), trace(sample+offset*.3)
                if valid(first) and valid(second) and abs((first[5]-second[5]).dot(up)) <= MAX_STEP_CM:
                    self.stats['edge_disambiguations'] += 1
                    h = first
                    break
        if h:
            label = h[9].get_actor_label()
            if valid(h):
                if previous:
                    # Compare within both supporting planes so a grade change
                    # is allowed, while an actual lip or missing board fails.
                    gap = h[5] - previous[0]
                    residual = min(abs(gap.dot(normal)/normal.dot(up)) for normal in (previous[1], h[7]))
                    self.max_step = max(self.max_step, residual)
                    if residual > MAX_STEP_CM + .05:
                        self.fail(route, 'step', sample, rise_cm=round(residual,3), hit=label)
                return h[5], h[7]
            self.fail(route, 'floor_not_walkable', sample, hit=label, up_dot=round(h[7].dot(up),3))
        else:
            self.fail(route, 'floor_missing', sample)
        return None

    def body(self, route, foot, up, normal):
        self.stats['radial_capsules'] += 1
        lift = self.radius*(1/max(.3,normal.dot(up))-1)+8
        transform = u.Transform(location=foot + up*(self.half+lift), rotation=u.MathLibrary.make_rot_from_z(up))
        overlaps = u.SystemLibrary.component_overlap_components(self.capsule, transform, OBJECTS, u.PrimitiveComponent, self.ignore)
        blockers = [(c.get_owner().get_actor_label(),c.get_name()) for c in (overlaps or ())
                    if c.get_collision_response_to_channel(PAWN) == BLOCK]
        if blockers:
            self.fail(route, 'capsule_blocked', foot, blockers=blockers)
        self.stats['floor_sweeps'] += 1
        # Sphere sweep supplies the lower, rounded contact of a radially
        # oriented capsule. The full capsule occupancy above uses Chaos too.
        sphere = u.SystemLibrary.sphere_trace_single_by_profile(self.world, foot+up*(self.radius+42),
                 foot+up*(self.radius-42), self.radius-2, self.profile, False, self.ignore, NONE, False)
        if not sphere or not walk_surface(sphere.to_tuple()[9].get_actor_label()):
            self.fail(route,'floor_sweep',foot,hit=sphere.to_tuple()[9].get_actor_label() if sphere else None)

    def stops_at_shell(self, eye, delta):
        self.stats['enclosure_rays'] += 1
        end = eye + delta*29000
        ignored = self.sight_ignore
        while hit := u.SystemLibrary.line_trace_single(self.world, eye, end, VISIBILITY, True, ignored, NONE, False):
            blocker = hit.to_tuple()[9]
            if underground_boundary(blocker.get_actor_label()):
                return True
            ignored = [*ignored, blocker]
        return False

    def enclosure(self, route, point, up, across):
        eye = point + up*148
        right = (across - up*across.dot(up)).normal()
        forward = up.cross(right)
        for x,y,z in self.directions:
            delta = right*x + forward*y + up*z
            if self.stops_at_shell(eye, delta):
                continue
            # Test the four corners of a sub-centimetre square perpendicular
            # to the ray to resolve exact triangle-edge intersections in Chaos.
            # The diagonal offsets move off both mesh axes even along a hall.
            tangent = delta.cross(up).normal()
            if tangent.length() < .9:
                tangent = right
            bitangent = delta.cross(tangent).normal()
            offsets = (tangent*.32 + bitangent*.24, tangent*.32 - bitangent*.24)
            if all(self.stops_at_shell(eye + offset*sign, delta) for offset in offsets for sign in (-1,1)):
                self.stats['enclosure_edge_disambiguations'] += 1
            else:
                self.fail(route,'open_to_void',eye,direction=xyz(delta),relative_direction=xyz(V(x,y,z)))

    def strip(self, route):
        floor_columns = (-1, -.8, -.6, -.4, -.2, 0, .2, .4, .6, .8, 1)
        body_columns = (-1, -.5, 0, .5, 1)
        previous = [None] * len(floor_columns)
        for index, (center, side, floor_width, body_width) in enumerate(route.samples()):
            self.stats['stations'] += 1
            for i, lane in enumerate(floor_columns):
                point = center + side*(lane*floor_width)
                previous[i] = self.floor(route.name,point,self.planet.get_radial_up_vector(point),previous[i])
            for lane in body_columns:
                point = center + side*(lane*body_width)
                up = self.planet.get_radial_up_vector(point)
                hit = self.floor(route.name,point,up,None)
                if hit:
                    self.body(route.name,hit[0],up,hit[1])
                if route.enclosed and self.sight and lane in (-1,0,1):
                    self.enclosure(route.name,hit[0] if hit else point,up,side)
            if index % 8 == 7:
                yield

    def safety_fittings(self):
        for wing in WINGS:
            frame = room_frame(self.actors, wing)
            for x in range(-88,590,30):
                for z in range(425,640,30):
                    self.stats['window_rays'] += 1
                    point = frame.transform_location(V(x,3620,z))
                    along = frame.rotation.get_axis_y()
                    hit = u.SystemLibrary.line_trace_single_by_profile(self.world,point+along*64,point-along*64,
                          self.profile,False,self.ignore,NONE,False)
                    if not hit or not hit.to_tuple()[9].get_actor_label().startswith((f'MC_Joint_{wing}_ControlGlass',f'MC_Joint_{wing}_Window')):
                        self.fail(wing, 'unguarded_window', point)
            for y,z in ((3050,37),(3270,145),(3530,273)):
                point = frame.transform_location(V(-400,y,z))
                side, up = frame.rotation.get_axis_x(), frame.rotation.get_axis_z()
                for sign in (-1,1):
                    at = point + up*58
                    self.stats['rail_rays'] += 1
                    hit = u.SystemLibrary.line_trace_single_by_profile(self.world,at,at+side*(sign*163),self.profile,
                          False,self.ignore,NONE,False)
                    if not hit or not hit.to_tuple()[9].get_actor_label().startswith(f'MC_Joint_{wing}_Rail'):
                        self.fail(wing,'unguarded_ramp',at)
        for label,actor in self.actors.items():
            if label.startswith('MC_Joint_') and actor.static_mesh_component.get_editor_property('cast_shadow'):
                self.fail(label,'new_vsm_caster',actor.get_actor_location())

        door = unit_frame(self.actors['MC_R_EcologyEntranceDoor'])
        # The outside is open air. At the wall penetration, rays into the
        # jambs and header must stop in the door frame or vestibule casing.
        for x in range(-150,16,15):
            for sign in (-1,1):
                for z in (75,165,255,350):
                    at = door.transform_location(V(x,sign*98,z))
                    self.portal_casing(at,door.transform_location(V(x,sign*350,z)))
            for y in (-125,0,125):
                at = door.transform_location(V(x,y,290))
                self.portal_casing(at,door.transform_location(V(x,y,470)))

    def portal_casing(self, start, end):
        self.stats['surface_casing_rays'] += 1
        hit = u.SystemLibrary.line_trace_single_by_profile(self.world,start,end,self.profile,
                     False,self.ignore,NONE,False)
        if not hit or hit.to_tuple()[9].get_actor_label() not in ('MC_R_EcologyEntranceDoor','MC_R_Flow_EntryVestibule'):
            self.fail('Surface/EcologyEntrance','open_portal_casing',start)

    def batches(self):
        all_routes = list(routes(self.actors,self.planet))
        for route in all_routes:
            yield from self.strip(route)
        self.safety_fittings()
        return {'routes':len(all_routes),'checks':dict(self.stats),'max_step_cm':round(self.max_step,3),
                'failure_count':sum(self.failure_counts.values()),
                'failure_counts':{' '.join(key):n for key,n in self.failure_counts.items()},
                'failures':self.failures}

    def run(self):
        batches = self.batches()
        while True:
            try:
                next(batches)
            except StopIteration as done:
                return done.value


@contextmanager
def editor_open_doors(actors):
    originals = []
    try:
        for door in [door_for(actors,sector) for sector in SECTORS] + [actors[label] for label in DOORS]:
            travel = door.get_editor_property('leaf_travel')
            for leaf, sign in ((door.left_leaf,-1),(door.right_leaf,1)):
                location = leaf.get_editor_property('relative_location').to_tuple()
                originals.append((leaf,location))
                leaf.set_relative_location(V(*location)+travel*sign,False,False)
        yield
    finally:
        for leaf, location in originals:
            leaf.set_relative_location(V(*location),False,False)


def editor_batches(sight=True):
    assert not u.EditorLevelLibrary.get_pie_worlds(True), 'Stop PIE before running the editor audit'
    sub, actors, planet = context()
    world = planet.get_world()
    assert world.get_name() == 'L_SpaceWorld', world.get_name()
    defaults = u.get_default_object(u.JTSCharacter)
    radius, half = defaults.get_component_by_class(u.CapsuleComponent).get_scaled_capsule_size()
    pawn = sub.spawn_actor_from_class(u.JTSCharacter,planet.get_planet_center(),u.Rotator(),True)
    assert pawn
    pawn.get_component_by_class(u.CapsuleComponent).set_capsule_size(radius,half,False)
    try:
        with editor_open_doors(actors):
            return (yield from StationAudit(world,actors,planet,pawn,sight).batches())
    finally:
        sub.destroy_actor(pawn)


def write_report(report, output):
    if output:
        Path(output).write_text(json.dumps(report,indent=2),encoding='utf-8')


def run_editor(sight=True, output=None):
    batches = editor_batches(sight)
    while True:
        try:
            next(batches)
        except StopIteration as done:
            write_report(done.value, output)
            return done.value


def start_editor_audit(output):
    assert getattr(u, '_mars_station_joint_audit', None) is None, 'Mars station audit already running'
    batches = editor_batches()

    def unregister():
        u.unregister_slate_post_tick_callback(handle)
        u._mars_station_joint_audit = None

    def tick(_delta):
        try:
            for _ in range(4):
                next(batches)
        except StopIteration as done:
            unregister()
            write_report(done.value, output)
            u.log(f'Mars joint audit {done.value["checks"]} with {done.value["failure_count"]} failures. Report {output}')
        except Exception:
            unregister()
            batches.close()
            raise

    handle = u.register_slate_post_tick_callback(tick)
    u._mars_station_joint_audit = handle
    return handle


if __name__ == '__main__':
    output = Path(u.Paths.project_saved_dir())/'MarsStationJointAudit.json'
    start_editor_audit(output)
