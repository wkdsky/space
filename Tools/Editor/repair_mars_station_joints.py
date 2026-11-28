"""Build watertight Mars station connections in the open L_SpaceWorld editor.

Run with the Unreal Python editor command `py Tools/Editor/repair_mars_station_joints.py`.
The lift, gameplay actors and exterior station kit remain independently authored.
"""

import math
import re
import sys
from pathlib import Path

import unreal as u

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import rebuild_mars_station_structure as station
from author_mars_underground_flow import configure_seed_vault_reader, park_seed_vault_arena_blocker
from rebuild_mars_v3_underground import floor_frame, pose

V = u.Vector
MAP = '/Game/Space/Maps/L_SpaceWorld'
ROOT = station.ROOT + '/StationJoints'
PREFIX = 'MC_Joint_'
WINGS = ('B1', 'B2', 'B3', 'B4')
SECTORS = (*WINGS, 'SeedVault')
HALL_PANEL = re.compile(r'MC_S22_Hall_(B[1-4]|SeedVault)(?:_(Approach|Return))?_(\d+)_(Floor|Roof|Wall-?1|OuterFloor|OuterRoof|OuterWall-?1)$')


def unit_frame(actor):
    return u.Transform(location=actor.get_actor_location(), rotation=actor.get_actor_rotation())


def room_frame(actors, wing):
    if wing == 'B3':
        return pose(floor_frame(actors['MC_S22_B3_EntryPlatform']), (0, 3200, 0))
    return floor_frame(actors[f'MC_S22_{wing}_Floor'])


def old_panels(actors, sector):
    panels = []
    for label, actor in actors.items():
        match = HALL_PANEL.fullmatch(label)
        if match and match[1] == sector and match[4] == 'Floor':
            panels.append(((match[2] == 'Return', int(match[3])), actor))
    assert panels, f'{sector}: no original hall floor panels'
    return [a for _, a in sorted(panels, key=lambda record: record[0])]


def hall_sill(actors, sector):
    return floor_frame(actors[f'MC_S22_{sector}_Airlock_Floor' if sector in WINGS else 'MC_S22_SeedVault_Floor'])


def door_for(actors, sector):
    return actors[f'MC_{sector}_LabAccess' if sector in WINGS else 'MC_SeedVault_Door']


def hall_spine(actors, sector):
    """Use the level's hall poses, including both halves of an authored offset hall."""
    panels = old_panels(actors, sector)
    original = [floor_frame(panel).translation for panel in panels]
    start = floor_frame(actors['MC_S22_Hub_Floor'])
    direction = original[0] - start.translation
    up = start.rotation.get_axis_z()
    direction = (direction - up * direction.dot(up)).normal()
    mouth = start.translation + direction * 870
    sill = hall_sill(actors, sector)
    door = sill.inverse_transform_location(door_for(actors, sector).get_actor_location())
    # The plates at either end lie in the receiving floor's plane. Within the
    # hall their shared ring accommodates pitch and yaw at the same vertex.
    points = [mouth, start.translation + direction * 939, *original,
              sill.transform_location(V(0, door.y, 1)),
              sill.transform_location(V(0, -1080 if sector == 'SeedVault' else -420, 1))]
    return [point for i, point in enumerate(points) if i == 0 or (point - points[i-1]).length() > 8]


def frames(points, planet, initial_up=None, end_up=None):
    sections = []
    for i, point in enumerate(points):
        before = (point - points[max(0, i-1)]).normal()
        ahead = (points[min(i+1, len(points)-1)] - point).normal()
        tangent = (before + ahead).normal()
        radial = initial_up if i == 0 and initial_up else end_up if i == len(points)-1 and end_up else planet.get_radial_up_vector(point)
        right = tangent.cross(radial).normal()
        sections.append((point, right, right.cross(tangent).normal()))
    return sections


def staggered_sections(sections):
    # Move the under-deck joints off the liner joints while keeping the
    # projected support surface at the same grade along each span.
    shifted = [sections[0]]
    for first, second in zip(sections, sections[1:]):
        shifted.append(tuple(a+(b-a)*.37 for a,b in zip(first,second)))
    shifted.append(sections[-1])
    return shifted


class SolidMesh:
    """Closed extrusions with explicit materials and shared positions at each seam."""

    def __init__(self, frame):
        self.frame = frame
        self.mesh = u.DynamicMesh()

    def prism(self, rings, material=0):
        origin = self.frame.inverse_transform_location
        rings = [[origin(v) for v in ring] for ring in rings]
        positions = [v for ring in rings for v in ring]
        triangles = []

        def face(first, second, third, fourth, outward):
            a, b, c = (positions[i] for i in (first, second, third))
            if (c-a).cross(b-a).dot(outward) < 0:
                second, fourth = fourth, second
            triangles.extend((u.IntVector(first, second, third), u.IntVector(first, third, fourth)))

        for index, (first, second) in enumerate(zip(rings, rings[1:])):
            center = sum((*first, *second), V()) / 8
            for i in range(4):
                j = (i+1) % 4
                base = index*4
                face(base+i, base+4+i, base+4+j, base+j, (first[i]+first[j]+second[i]+second[j])/4-center)
        face(0,1,2,3,rings[0][0] - rings[1][0])
        last = (len(rings)-1)*4
        face(last,last+1,last+2,last+3,rings[-1][0] - rings[-2][0])
        uvs = [u.Vector2D(p.x/100, p.y/100 + p.z/100) for p in positions]
        self.mesh.append_buffers_to_mesh(u.GeometryScriptSimpleMeshBuffers(
            vertices=positions, triangles=triangles, uv0=uvs), material)

    def strip(self, sections, bounds, material=0):
        left, right, bottom, top = bounds
        self.prism([[p + across*x + up*z for x,z in ((left,bottom), (right,bottom), (right,top), (left,top))]
                    for p,across,up in sections], material)

    def tunnel(self, sections, opening, shell):
        # Both skins share their vertices at the corners. The skins only meet
        # at the ends, so no intersecting wall and roof faces can show inside.
        def ring(bounds):
            left, right, bottom, top = bounds
            corners = ((left, bottom), (right, bottom), (right, top), (left, top))
            return [[self.frame.inverse_transform_location(p + across*x + up*z) for x, z in corners]
                    for p, across, up in sections]

        inner, outer = ring(opening), ring(shell)
        positions = [v for a, b in zip(inner, outer) for v in (*a, *b)]
        surfaces = ([], [])

        def face(a, b, c, d, outward, material):
            p, q, r = (positions[i] for i in (a, b, c))
            if (r-p).cross(q-p).dot(outward) < 0:
                b, d = d, b
            surfaces[material].extend(((a, b, c), (a, c, d)))

        for index in range(len(sections) - 1):
            base = index * 8
            center = sum((*inner[index], *inner[index + 1]), V()) / 8
            for corner in range(4):
                next_corner = (corner + 1) % 4
                for offset, direction in ((0, -1), (4, 1)):
                    a, b = base + offset + corner, base + offset + next_corner
                    edge = (positions[a] + positions[b] + positions[a+8] + positions[b+8]) / 4
                    face(a, a+8, b+8, b, (edge-center)*direction, int(corner != 0))
        for index, neighbor in ((0, 1), (len(sections)-1, len(sections)-2)):
            base = index * 8
            outward = inner[index][0] - inner[neighbor][0]
            for corner in range(4):
                a, b = base + corner, base + (corner+1) % 4
                face(a, b, b+4, a+4, outward, int(corner != 0))

        for material, faces in enumerate(surfaces):
            used = list(dict.fromkeys(i for triangle in faces for i in triangle))
            local = {i: offset for offset, i in enumerate(used)}
            vertices = [positions[i] for i in used]
            self.mesh.append_buffers_to_mesh(u.GeometryScriptSimpleMeshBuffers(
                vertices=vertices, triangles=[u.IntVector(*(local[i] for i in triangle)) for triangle in faces],
                uv0=[u.Vector2D(v.x/100, (v.y+v.z)/100) for v in vertices]), material)

    def asset(self, name, materials):
        path = ROOT + '/SM_MarsJoint_' + name
        if u.EditorAssetLibrary.does_asset_exist(path):
            asset = u.load_asset(path)
            _, outcome = u.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(
                self.mesh, asset, u.GeometryScriptCopyMeshToAssetOptions(), u.GeometryScriptMeshWriteLOD())
        else:
            options = u.GeometryScriptCreateNewStaticMeshAssetOptions(enable_collision=True,
                collision_mode=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE,
                enable_recompute_normals=True, enable_recompute_tangents=True)
            asset, outcome = u.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(self.mesh, path, options)
        assert asset and outcome == u.GeometryScriptOutcomePins.SUCCESS, (path, outcome)
        asset.set_editor_property('static_materials', [u.StaticMaterial(material_interface=mat, material_slot_name=slot)
                                                       for slot, mat in materials])
        asset.get_editor_property('body_setup').set_editor_property('collision_trace_flag', u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        assert u.EditorAssetLibrary.save_loaded_asset(asset, False), path
        return asset


def ramp_sections(actors, wing):
    frame = room_frame(actors, wing)
    # Flats at both ends keep the incline flush where it seats on either deck.
    profile = ((2875, -1), (2960, 0), (3010, 5), (3540, 278), (3610, 301), (3710, 301), (3780, 297))
    return [(frame.transform_location(V(-400, y, z)), frame.rotation.get_axis_x(), frame.rotation.get_axis_z())
            for y,z in profile]


class StationJoints:
    def __init__(self, sub, actors, planet):
        self.sub, self.actors, self.planet = sub, actors, planet
        asset = u.load_asset
        self.deck = asset(station.ROOT + '/StageR2/M_MarsR2_Deck')
        self.wall = asset(station.ROOT + '/StageR2/M_MarsR2_Wall')
        self.backing = asset('/Game/Space/Environment/MarsSystem/Chapter/Materials/M_Mars_Dark')
        self.alloy = asset('/Game/Space/Environment/MarsSystem/Chapter/Materials/M_Mars_Alloy')
        self.warning = asset('/Game/Space/Environment/MarsSystem/Chapter/Access/CentralShaft/M_CSL_Hazard')
        self.glass = asset('/Game/Space/Environment/MarsSystem/Chapter/Access/CentralShaft/M_CSL_Glass')
        self.cube = asset('/Engine/BasicShapes/Cube')
        assert all((self.deck, self.wall, self.backing, self.alloy, self.warning, self.glass, self.cube))

    def mesh(self, name, frame, asset, material=None, collision=True):
        actor = station.mesh_actor(self.sub, self.actors, self.planet, PREFIX + name, asset, frame,
                                   material, collision, 'Joints')
        component = actor.static_mesh_component
        component.set_cast_shadow(False)
        component.set_editor_property('generate_overlap_events', False)
        return actor

    def box(self, name, frame, xyz, size, material, collision=True):
        return self.mesh(name, pose(frame, xyz, scale=V(*(n/100 for n in size))), self.cube, material, collision)

    def solid(self, name, mesh, materials):
        return self.mesh(name, mesh.frame, mesh.asset(name, materials))

    def add_floors(self, zone, *actors):
        current = list(zone.get_editor_property('floor_actors'))
        zone.set_editor_property('floor_actors', list(dict.fromkeys(current + list(actors))))

    def deactivate(self, actor):
        component = actor.static_mesh_component
        component.set_editor_property('visible', False)
        component.set_collision_profile_name('NoCollision')
        component.set_cast_shadow(False)

    def hall(self, sector):
        points = hall_spine(self.actors, sector)
        frame = hall_sill(self.actors, sector)
        hub = floor_frame(self.actors['MC_S22_Hub_Floor'])
        sections = frames(points, self.planet, hub.rotation.get_axis_z(), frame.rotation.get_axis_z())
        inner = SolidMesh(frame)
        self.liner_geometry(sector, inner, sections)
        walk = self.solid(f'{sector}_HallLiner', inner, [('Deck', self.deck), ('Liner', self.wall)])
        underlay = SolidMesh(frame)
        underlay.strip(staggered_sections(sections), (-325,325,-27,-2))
        support = self.solid(f'{sector}_DeckUnderlay', underlay, [('Deck', self.deck)])
        outer = SolidMesh(frame)
        for bounds in ((-390,390,-76,-46), (-390,-347,-50,556), (347,390,-50,556), (-390,390,552,582)):
            outer.strip(sections, bounds)
        self.solid(f'{sector}_HallBacking', outer, [('Opaque backing', self.backing)])
        for panel in old_panels(self.actors, sector):
            label = panel.get_actor_label()
            zone = self.actors[label.replace('MC_S22_', 'MC_').removesuffix('_Floor') + '_Zone']
            zone.set_editor_property('floor_actors', [walk, support])
        for label, actor in self.actors.items():
            match = HALL_PANEL.fullmatch(label)
            if match and match[1] == sector:
                self.deactivate(actor)
        if sector in WINGS:
            zone = self.actors[f'MC_{sector}_Airlock_Zone']
            self.add_floors(zone, walk, support)
            if sector == 'B3':
                # The saved B3 door is 5 m in front of this airlock's mouth.
                station.room_zone(self.sub, self.actors, self.planet, 'B3_EntryConnector',
                                  pose(frame, (0,-755,0)), 600, 610, 500, [walk, support])
            self.airlock(sector, frame)
        else:
            self.add_floors(self.actors['MC_SeedVault_Zone'], walk, support)
            self.box('SeedVault_HeadSeal', frame, (0,-1242,451), (620,112,110), self.wall)
            self.box('SeedVault_HeadBacking', frame, (0,-1280,491), (695,130,100), self.backing)
            configure_seed_vault_reader(door_for(self.actors, sector))
            park_seed_vault_arena_blocker(self.actors['MC_Tuantuan_ArenaDoor'])
        for side in (-1, 1):
            y = frame.inverse_transform_location(door_for(self.actors, sector).get_actor_location()).y
            if sector in WINGS:
                # The visible jamb starts at x=237. Keep the casing clear of the sliding leaves.
                self.box(f'{sector}_JambSeal_{side}', frame, (side*293,y,258), (54,145,516), self.wall)
                self.box(f'{sector}_JambBacking_{side}', frame, (side*341,y,269), (52,193,556), self.backing)
            else:
                self.box(f'SeedVault_JambSeal_{side}', frame, (side*253,y-70,210), (105,145,420), self.wall)
                self.box(f'SeedVault_JambBacking_{side}', frame, (side*307,y-65,245), (120,163,490), self.backing)
        if sector in WINGS:
            self.box(f'{sector}_HeadSeal', frame, (0,y,445), (620,145,126), self.wall)
            self.box(f'{sector}_HeadBacking', frame, (0,y,523), (740,193,116), self.backing)

    @staticmethod
    def liner_geometry(sector, inner, sections):
        if sector == 'B3':
            inner.tunnel(sections, (-298, 298, 0, 498), (-348, 348, -40, 540))
        else:
            inner.strip(sections, (-339, 339, -40, 0))
            # 6 m clear throat. Both floor and ceiling seat inside the uprights.
            inner.strip(sections, (-342, -300, -2, 504), 1)
            inner.strip(sections, (300, 342, -2, 504), 1)
            inner.strip(sections, (-348, 348, 500, 540), 1)

    def airlock(self, wing, frame):
        # At the hall end both floor slabs overlap the splice. B3's entry slab
        # starts at the door plane, so its seam gets the same metal tread.
        y = 540
        tread = self.box(f'{wing}_AirlockTread', frame, (0,y,-14), (618,236,30), self.alloy)
        self.add_floors(self.actors[f'MC_{wing}_Airlock_Zone'], tread)
        self.add_floors(self.actors[f'MC_{wing}_Zone'], tread)
        jamb_depth, backing_depth = (132,140) if wing == 'B1' else (176,200)
        for side in (-1,1):
            self.box(f'{wing}_AirlockJamb_{side}', frame, (side*319,y,250), (42,jamb_depth,504), self.wall)
            self.box(f'{wing}_AirlockJambBacking_{side}', frame, (side*359,y,250), (42,backing_depth,552), self.backing)
        self.box(f'{wing}_AirlockHeader', frame, (0,y,518), (676,176,42), self.wall)
        self.box(f'{wing}_AirlockHeaderBacking', frame, (0,y,557), (770,200,40), self.backing)

    def control(self, wing):
        frame = room_frame(self.actors, wing)
        sections = ramp_sections(self.actors, wing)
        ramp = SolidMesh(frame)
        ramp.strip(sections, (-150,150,-38,0))
        ramp_actor = self.solid(f'{wing}_ControlRamp', ramp, [('Deck', self.deck)])
        old = self.actors[f'MC_S22_{wing}_ControlRamp_0_Floor']
        approach = self.actors[f'MC_S22_{wing}_ControlApproach']
        self.deactivate(old)
        self.deactivate(approach)
        zone = self.actors[f'MC_{wing}_Zone']
        floors = [a for a in zone.get_editor_property('floor_actors') if a not in (old,approach,ramp_actor)]
        zone.set_editor_property('floor_actors', floors + [ramp_actor])
        self.add_floors(self.actors[f'MC_{wing}_Control_Zone'], ramp_actor)
        for side in (-1, 1):
            rail = SolidMesh(frame)
            # The hall wall takes over at y=3600. Keep the railing entirely on the hall side.
            first = (frame.transform_location(V(-400,3025,24.25)), frame.rotation.get_axis_x(), frame.rotation.get_axis_z())
            stations = [first] + [(p,r,up) for p,r,up in sections if 3025 < frame.inverse_transform_location(p).y < 3580]
            p, r, up = stations[-1]
            stations.append((frame.transform_location(V(-400,3586,294)), r, up))
            for lo, hi, mat in ((7,18,0), (54,63,0), (107,116,1)):
                rail.strip(stations, (side*146-4,side*146+4,lo,hi), mat)
            self.solid(f'{wing}_Rail_{side}', rail, [('Steel', self.alloy), ('Safety yellow', self.warning)])
            for i, (a,b) in enumerate(zip(stations, stations[1:])):
                start, end = (frame.inverse_transform_location(node[0]) for node in (a,b))
                count = max(1, math.ceil((end.y-start.y)/155))
                for j in range(count):
                    sample = start + (end-start) * (j/count)
                    name = f'{wing}_RailPost_{side}_{i}_{j}'
                    self.box(name, frame, (sample.x+side*146, sample.y, sample.z+58), (9,12,116), self.alloy)
            # The opening between horizontal tubes is smaller than the capsule diameter.
        window = self.box(f'{wing}_ControlGlass', frame, (250,3620,525), (718,22,262), self.glass)
        component = window.static_mesh_component
        component.set_collision_response_to_channel(u.CollisionChannel.ECC_VISIBILITY, u.CollisionResponseType.ECR_IGNORE)
        for height in (400,650):
            self.box(f'{wing}_WindowSash_{height}', frame, (250,3610,height), (718,30,12), self.alloy)
        for x in (-100,250,600):
            self.box(f'{wing}_WindowMullion_{x}', frame, (x,3610,525), (12,30,252), self.alloy)

    def b3_pool(self):
        frame = room_frame(self.actors, 'B3')
        zone = self.actors['MC_B3_Zone']
        for side in (-1, 1):
            for key, xyz, size in (
                ('Ends', (0,side*2800,-8), (5400,24,18)),
                ('Sides', (side*2400,0,-8), (24,5614,18)),
            ):
                self.add_floors(zone, self.box(f'B3_Pool{key}_{side}', frame, xyz, size, self.alloy))

    def b4_transfer(self):
        frame = room_frame(self.actors, 'B4')
        tread = self.box('B4_TransferTread', frame, (2720,1800,-14), (250,619,30), self.alloy)
        self.add_floors(self.actors['MC_B4_Zone'], tread)
        self.add_floors(self.actors['MC_B4_TransferZone'], tread)
        self.box('B4_TransferRoofBacking', frame, (3130,1800,559), (962,750,40), self.backing)
        self.box('B4_TransferFloorBacking', frame, (3130,1800,-55), (962,750,40), self.backing)
        for side in (-1,1):
            self.box(f'B4_TransferSideBacking_{side}', frame, (3130,1800+side*350,250), (962,30,560), self.backing)
        self.box('B4_TransferEndBacking', frame, (3609,1800,250), (30,750,560), self.backing)
        self.box('B4_ShortcutBacking', frame, (2780,0,206), (34,475,425), self.backing)

    def ecology_threshold(self):
        frame = unit_frame(self.actors['MC_R_EcologyEntranceDoor'])
        # This plate spans from the inside deck onto the existing terrain-facing ramp.
        mesh = SolidMesh(frame)
        profile = ((-203,1), (-167,2), (-91,7), (-49,9), (30,9), (65,7), (110,-5),
                   (150,-5), (205,-6), (242,-18), (285,-32), (400,-47), (530,-61), (655,-75))
        sections = [(frame.transform_location(V(x,0,z)),frame.rotation.get_axis_y(),frame.rotation.get_axis_z())
                    for x,z in profile]
        mesh.strip(sections, (-286,286,-25,0))
        self.solid('EcologyEntranceTread', mesh, [('Alloy', self.alloy)])

    def keep_entries_clear(self):
        b3 = room_frame(self.actors,'B3')
        desk = self.actors['MC_R_Supervisor_Desk3']
        # The desk was saved inside the B3 approach. Keep it on the entry deck.
        station.attach(desk,pose(b3,(2150,-3030,0),scale=desk.get_actor_scale3d()),self.planet)
        b1 = room_frame(self.actors,'B1')
        # Move the affected ends of the workshop's optional parkour lanes and
        # their trim together. Intermediate obstacles retain their authored poses.
        for route, step, x, y in ((1,0,-485,-3314), (2,0,485,-3314), (1,1,-320,-3060),
                                  (2,1,350,-3060), (1,20,-462,2260), (1,21,-550,2540), (1,22,-655,2796)):
            key = f'{route}_{step:02}'
            obstacle = self.actors.get(f'MC_MVP_B1_Parkour_{key}')
            if not obstacle:
                continue
            local = b1.inverse_transform_location(obstacle.get_actor_location())
            delta = b1.rotation.get_axis_x()*(x-local.x) + b1.rotation.get_axis_y()*(y-local.y)
            for label, actor in self.actors.items():
                if label == f'MC_MVP_B1_Parkour_{key}' or label.startswith(f'MC_MVP_B1_ParkourTrim_{key}'):
                    actor.set_actor_location(actor.get_actor_location()+delta,False,False)


def rebuild(save=False):
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert editor.get_editor_world().get_name() == 'L_SpaceWorld', MAP
    assert not editor.get_game_world(), 'Stop PIE before authoring station geometry'
    sub, actors, planet = station.context()
    with u.ScopedEditorTransaction('Repair Mars station joints'):
        joints = StationJoints(sub, actors, planet)
        for sector in SECTORS:
            joints.hall(sector)
        for wing in WINGS:
            joints.control(wing)
        joints.b3_pool()
        joints.b4_transfer()
        joints.ecology_threshold()
        joints.keep_entries_clear()
    if save:
        assert u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
    return sum(label.startswith(PREFIX) for label in actors)


if __name__ == '__main__':
    u.log(f'Mars station joint actors: {rebuild(save=True)}')


