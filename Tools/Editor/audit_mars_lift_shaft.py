"""Verify the central lift enclosure in a live L_SpaceWorld PIE world."""

from collections import Counter
import math

import unreal as u

V = u.Vector
VISIBILITY = u.TraceTypeQuery.TRACE_TYPE_QUERY1
CAMERA = u.TraceTypeQuery.TRACE_TYPE_QUERY2
NO_DEBUG = u.DrawDebugTrace.NONE
LINER = 'MC_CSL_Shaft'
SHROUD = 'MC_CSL_T3_Shroud'
GUARD = 'MC_CSL_T3_CameraGuard'
CLOSURES = 'MC_CSL_T3_Closures'
INTERIOR = 'MC_CSL_T3_Interior'
GLAZING = 'MC_CSL_T3_Glazing'
CAVERN = 'MC_CSL_T3_Cavern'
HUB_FRAME = 'MC_CSL_HubFrame'
HUB_CALL = 'MC_Hub_Elevator'
LOWER_LEAF_PREFIX = 'CSLLowerLeafCollision'
STOPS = tuple(range(10, 91, 10))
EYE_POSITIONS = ((0, 0), (198, 0), (-198, 0), (0, 198), (0, -198))


def _point(radius, yaw, z):
    angle = math.radians(yaw)
    return V(radius*math.cos(angle), radius*math.sin(angle), z)


def _ray_to_radius(start, direction, radius):
    a = direction.x**2 + direction.y**2
    b = start.x*direction.x + start.y*direction.y
    c = start.x**2 + start.y**2 - radius**2
    return start + direction*((math.sqrt(b*b-a*c)-b)/a)


def _xyz(point):
    return [round(axis, 3) for axis in point.to_tuple()]


class ShaftAudit:
    """Trace the collision liner, roof seats and camera guard separately from the glass."""

    def __init__(self, world, lift):
        self.world = world
        self.lift = lift
        self.frame = lift.get_actor_transform()
        self.top = lift.get_editor_property('upper_offset').z
        self.actors = {actor.get_actor_label():actor
                       for actor in u.GameplayStatics.get_all_actors_of_class(world,u.Actor)}
        self.counts = Counter()
        self.blockers = Counter()
        self.failures = []

    def trace(self, first, last, ignore, query=VISIBILITY, sweep_radius=0):
        start = self.frame.transform_location(first)
        end = self.frame.transform_location(last)
        if sweep_radius:
            return u.SystemLibrary.sphere_trace_single(self.world,start,end,sweep_radius,query,
                                                       False,ignore,NO_DEBUG,True)
        return u.SystemLibrary.line_trace_single(self.world,start,end,query,True,ignore,NO_DEBUG,True)

    def cast(self, first, last, ignore, query=VISIBILITY, sweep_radius=0):
        hit = self.trace(first, last, ignore, query, sweep_radius)
        return hit.to_tuple()[9].get_actor_label() if hit else None

    def check(self, kind, first, last, hit, allowed=None):
        self.counts[kind] += 1
        if hit and (allowed is None or hit in allowed):
            self.blockers[f'{kind}/{hit}'] += 1
            return
        self.failures.append({'check':kind, 'from':_xyz(first), 'to':_xyz(last), 'hit':hit})

    def sightlines(self):
        hub_call = self.actors[HUB_CALL]
        for height in STOPS:
            for x,y in EYE_POSITIONS:
                start = V(x,y,self.top*height/100+150)
                for yaw in range(0,360,5):
                    for pitch in (-70,-45,-20,0,20,45,70):
                        direction = _point(1,yaw,math.tan(math.radians(pitch)))
                        end = _ray_to_radius(start,direction,380)
                        if end.z > self.top:
                            # This ray reaches the station access rather than the underground sidewall.
                            # The annular seam and actual car/camera are checked separately.
                            at_top = start + (end-start)*((self.top-start.z)/(end.z-start.z))
                            if math.hypot(at_top.x,at_top.y) < 306:
                                self.counts['surface_access_directions'] += 1
                                continue
                        hit = self.cast(start,end,[self.lift,hub_call])
                        allowed = (LINER,SHROUD,CLOSURES,HUB_FRAME,'MC_CSL_HubCollar','MC_CSL_SurfaceCollar',
                                   'MC_CSL_SurfaceThreshold','MC_R_Flow_ConcreteFoundation',
                                   'MC_S22_Hub_Floor','MC_S22_Hub_OuterFloor',
                                   'MC_S22_Hub_Roof','MC_S22_Hub_OuterRoof')
                        if not hit:
                            door_hit = self.trace(start,end,[hub_call])
                            if door_hit:
                                result = door_hit.to_tuple()
                                if result[9] == self.lift and result[10].get_name().startswith(LOWER_LEAF_PREFIX):
                                    hit = LOWER_LEAF_PREFIX
                                    allowed += (LOWER_LEAF_PREFIX,)
                        if hit and hit.startswith('MC_R_DomeDeck_'):
                            allowed += (hit,)
                        self.check('shaft_sightlines',start,end,hit,allowed)

    def seams_and_skins(self):
        for yaw in range(0,360,3):
            for radius in (310,320,337,354):
                for z, above, below in ((self.top,5,-70),(1020,65,-65)):
                    first = _point(radius,yaw,z+above)
                    last = _point(radius,yaw,z+below)
                    allowed = (LINER,SHROUD,CLOSURES,'MC_CSL_SurfaceCollar',
                               'MC_R_Flow_ConcreteFoundation','MC_R_Dome_Footing','MC_CSL_SurfaceThreshold',
                               'MC_S22_Hub_Roof','MC_S22_Hub_OuterRoof')
                    hit = self.cast(first,last,[self.lift])
                    if hit and hit.startswith('MC_R_DomeDeck_'):
                        allowed += (hit,)
                    self.check('seam_rays',first,last,hit,allowed)
            for z in (450,680,932,1130,1410,1740,2080,2400,2700):
                first,last = _point(269,yaw,z),_point(338,yaw,z)
                self.check('inner_skin_rays',first,last,
                           self.cast(first,last,[self.lift,self.actors[CLOSURES],
                                                 self.actors['MC_R_Flow_ConcreteFoundation']]),(LINER,))
                first,last = _point(338,yaw,z),_point(380,yaw,z)
                hit = self.cast(first,last,[self.lift,self.actors[CLOSURES]])
                self.counts['outside_liner_rays'] += 1
                if hit in (SHROUD, GLAZING, CAVERN):
                    self.failures.append({'check':'outside_liner_rays', 'from':_xyz(first), 'to':_xyz(last), 'hit':hit})
        for x,y in EYE_POSITIONS:
            first,last = V(x,y,-5),V(x,y,-100)
            self.check('pit_floor_rays',first,last,self.cast(first,last,[self.lift,self.actors['MC_S22_Hub_OuterFloor']]),
                       (LINER,SHROUD))

    def camera_guard(self):
        guard = self.actors[GUARD].static_mesh_component
        detail = self.actors[INTERIOR].static_mesh_component
        channel = u.CollisionChannel.ECC_CAMERA
        assert guard.get_collision_response_to_channel(channel) == u.CollisionResponseType.ECR_BLOCK
        assert detail.get_collision_response_to_channel(channel) == u.CollisionResponseType.ECR_IGNORE
        assert guard.get_collision_response_to_channel(u.CollisionChannel.ECC_PAWN) == u.CollisionResponseType.ECR_IGNORE
        actors = [self.lift] + [self.actors[label] for label in
                  ('MC_CSL_HubFrame','MC_CSL_HubCollar','MC_CSL_SurfaceCollar',
                   'MC_CSL_Headhouse','MC_CSL_SurfaceThreshold',
                   'MC_R_Flow_ConcreteFoundation','MC_S22_Hub_Roof','MC_S22_Hub_OuterRoof')]
        actors += [a for label,a in self.actors.items() if label.startswith('MC_R_DomeDeck_')]
        for z in (320,550,960,1020,1080,1420,1960,2380,self.top-60,self.top-3):
            for x,y in EYE_POSITIONS:
                first = V(x,y,z)
                for yaw in range(0,360,5):
                    direction = _point(1,yaw,0)
                    last = _ray_to_radius(first,direction,363)
                    hit = self.cast(first,last,actors,CAMERA,12)
                    self.check('camera_sphere_sweeps',first,last,hit,(GUARD,))

    def closed_hub(self):
        # At M3 the B0 leaves must carry the full door seal on their own.
        assert self.lift.get_stop() == 1 and self.lift.get_phase() == u.JTSElevatorPhase.STOPPED
        faces = (self.lift.lower_left, self.lift.lower_right)
        assert all(abs(abs(p.get_editor_property('relative_location').y) - 40.5) < .1 for p in faces)
        solids = (LINER, CLOSURES, HUB_FRAME, self.lift.get_actor_label())
        ignored = [actor for label, actor in self.actors.items() if label not in solids]

        def sweep(first, last):
            hit = u.SystemLibrary.sphere_trace_single_by_profile(
                self.world, self.frame.transform_location(first), self.frame.transform_location(last),
                30., 'Pawn', False, ignored, NO_DEBUG, True)
            if hit:
                result = hit.to_tuple()
                return result[9].get_actor_label(), result[10].get_name()
            return None, None

        for yaw in range(0, 360, 5):
            for z in (35, 90, 155, 225, 295, 350, 415):
                for skew in (-35, 0, 35):
                    first, last = _point(440, yaw, z), _point(117, yaw + skew, z)
                    hit, _ = sweep(first, last)
                    self.check('b0_closed_pawn_sweeps', first, last, hit, solids)
        for y in (-45, -32, -16, 0, 16, 32, 45):
            for height in (35, 95, 152, 222, 265):
                first, last = V(436, y, height), V(212, y, height)
                hit, component = sweep(first, last)
                closed_leaf = component and component.startswith(LOWER_LEAF_PREFIX)
                self.check('b0_closed_leaf_seams', first, last, hit if closed_leaf else None, (solids[-1],))
            for height in (290, 304):
                first, last = V(436, y, height), V(212, y, height)
                hit, component = sweep(first, last)
                if hit == solids[-1] and not component.startswith(LOWER_LEAF_PREFIX):
                    hit = None
                self.check('b0_closed_header_seams', first, last, hit, (CLOSURES, HUB_FRAME, solids[-1]))

    def run(self):
        assert not self.actors[LINER].static_mesh_component.get_editor_property('visible')
        glass = self.actors[GLAZING].static_mesh_component
        assert glass.get_material(0).get_editor_property('blend_mode') == u.BlendMode.BLEND_TRANSLUCENT
        assert glass.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
        assert self.actors[CAVERN].static_mesh_component.get_editor_property('visible')
        shroud = self.actors[SHROUD].static_mesh_component
        assert shroud.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
        assert shroud.static_mesh.get_bounding_box().min.z >= 419.9
        interior = self.actors[INTERIOR].static_mesh_component
        assert interior.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
        assert interior.static_mesh.get_bounding_box().min.z >= 419.9
        frame_bounds = self.actors[HUB_FRAME].static_mesh_component.static_mesh.get_bounding_box()
        assert frame_bounds.min.x >= 245. and max(abs(frame_bounds.min.y), abs(frame_bounds.max.y)) <= 181.
        self.closed_hub()
        self.sightlines()
        self.seams_and_skins()
        self.camera_guard()
        return {'counts':dict(self.counts),'blockers':dict(self.blockers),
                'failures':self.failures}


class LiveCameraAudit:
    """Sample the possessed pawn's spring arm and camera manager during actual rides."""

    def __init__(self, lift):
        self.lift = lift
        self.frame = lift.get_actor_transform()
        self.top = lift.get_editor_property('upper_offset').z
        self.samples = []

    def sample(self, controller, pawn, heading, requested_pitch, ride):
        boom = pawn.get_component_by_class(u.SpringArmComponent)
        camera = u.GameplayStatics.get_player_camera_manager(self.lift.get_world(),0)
        world = camera.get_camera_location()
        local = self.frame.inverse_transform_location(world)
        player = self.frame.inverse_transform_location(pawn.get_actor_location())
        car = self.frame.inverse_transform_location(self.lift.cabin_floor.get_world_location())
        forward = self.frame.inverse_transform_direction(camera.get_actor_forward_vector())
        view = u.MathLibrary.inverse_transform_direction(self.frame,
            u.MathLibrary.get_forward_vector(camera.get_camera_rotation()))
        radial = math.hypot(local.x,local.y)
        camera_z_valid = local.z >= -80 and (local.z <= self.top or car.z <= local.z <= car.z+405)
        active = (controller.get_view_target() == pawn and not pawn.is_first_person_view()
                  and boom.get_editor_property('do_collision_test')
                  and boom.get_editor_property('probe_channel') == u.CollisionChannel.ECC_CAMERA
                  and self.lift.get_phase() == u.JTSElevatorPhase.TRAVELING)
        inside = radial < 299 and camera_z_valid
        self.samples.append({'ride':ride,'height_pct':round(100*car.z/self.top,3),
                             'heading':heading,'requested_pitch':requested_pitch,
                             'view_yaw':round(math.degrees(math.atan2(view.y,view.x)),2)%360,
                             'view_pitch':round(math.degrees(math.asin(max(-1,min(view.z,1)))),2),
                             'pawn_local':_xyz(player),'camera_local':_xyz(local),
                             'camera_world':_xyz(world),'radius_cm':round(radial,3),
                             'camera_collision_fix':boom.is_collision_fix_applied(),
                             'camera_active':active,'inside':inside})
        return self.samples[-1]

    def result(self):
        bins = Counter(round(s['height_pct']/10)*10 for s in self.samples)
        return {'samples':self.samples,'height_bins':dict(sorted(bins.items())),
                'max_radius_cm':max((s['radius_cm'] for s in self.samples),default=None),
                'failures':[s for s in self.samples if not s['inside'] or not s['camera_active']]}



