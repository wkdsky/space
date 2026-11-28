"""Stage R2 level authoring. Run in the editor or with -run=pythonscript."""

import json
import math
import sys
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rebuild_mars_station_structure as structure

MAP = '/Game/Space/Maps/L_SpaceWorld'
V = u.Vector
setp = structure.setp
WINGS = {'B1': (-1, 0, 800), 'B2': (1, 0, 1200), 'B3': (0, 1, 1000), 'B4': (0, -1, 900)}
WIDTH, DEPTH, DISTANCE = 5400, 7200, 7400
AIRLOCK, CONTROL = (0, -4140, 0), (0, 4040, 300)
GUIDE = 'MC_R_Guide_DomeOperations'
LIGHT_ROOMS = ('Hub', *WINGS, 'SeedVault', *('Hall_' + r for r in ('West', 'East', 'North', 'South', 'Vault')))
RETIRED = {'MC_' + room + '_Light' + suffix for room in LIGHT_ROOMS for suffix in ('', '_Emergency')}
RETIRED.update('MC_' + wing + '_ControlLight' for wing in WINGS)
B3_DECKS = ('EntryPlatform', 'EndPlatform', 'PoolBottom', 'WestDeck', 'EastDeck')
FLASH_OFFSETS = ((-1420, -2130), (1460, -1380), (-1360, 550), (1420, 1750), (100, 2820))
MATERIALS = structure.ROOT + '/StageR2'
RED, GREEN = (.95, .012, .025), (.016, .88, .13)
VAULT_SIGN_FLAGS = [f'Mars_{wing}_Restarted' for wing in WINGS]


def pose(frame, xyz, yaw=0, scale=None):
    return u.Transform(location=frame.transform_location(V(*xyz)),
                       rotation=(frame.rotation * u.Rotator(yaw=yaw).quaternion()).rotator(),
                       scale=scale if scale is not None else V(1, 1, 1))


def floor_frame(actor):
    return u.Transform(location=actor.get_actor_location() + actor.get_actor_up_vector() * 20,
                       rotation=actor.get_actor_rotation())


def in_mars(actor):
    while actor:
        if (actor.get_actor_label().startswith(('MC_', 'Mars_', 'MarI_', 'MarII_'))
                or str(actor.get_folder_path()).startswith('MarsChapter')
                or 'Mars' in map(str, actor.tags)):
            return True
        actor = actor.get_attach_parent_actor()
    return False


def retired(label, actor):
    return label in RETIRED or label.startswith((
        'MC_Hub_StatusPillar', 'MC_R_LogStand_', 'MC_R_GuideStand_', 'MC_Log_',
        'MC_R_Guide_Sector', 'MC_R_Sign_Sector',
    )) or (isinstance(actor, u.Light) and any(label.startswith(f'MC_R_{wing}_WorkLight') for wing in WINGS))


def purge(sub, actors):
    removed = {label: a for label, a in actors.items() if label != GUIDE and in_mars(a) and (
        retired(label, a) or isinstance(a, (u.TextRenderActor, u.JTSReadableDocument)))}
    power = actors['MC_Power']
    powered = list(power.get_editor_property('powered_actors'))
    kept = [a for a in powered if a and a not in removed.values()]
    if powered != kept:
        setp(power, powered_actors=kept)
    for label, actor in removed.items():
        assert sub.destroy_actor(actor), label
        del actors[label]
    for actor in actors.values():
        if isinstance(actor, u.JTSControlTerminal) and in_mars(actor):
            setp(actor, supervisor_log=None)
    bp = u.load_asset('/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_ControlTerminal')
    default = u.get_default_object(bp.generated_class())
    if default.get_editor_property('supervisor_log'):
        setp(default, supervisor_log=None)
        assert u.EditorAssetLibrary.save_loaded_asset(bp, False)
    return len(removed)


class Surface:
    """Read the real Mars mesh in commandlets, where Chaos queries may be unavailable."""

    def __init__(self, planet):
        component = planet.get_gameplay_surface_actor().get_component_by_class(u.StaticMeshComponent)
        self.frame = component.get_world_transform()
        self.center = self.frame.inverse_transform_location(planet.get_planet_center())
        self.mesh, _ = u.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
            component.static_mesh, u.DynamicMesh(), u.GeometryScriptCopyMeshFromAssetOptions(),
            u.GeometryScriptMeshReadLOD())
        self.spatial = u.GeometryScript_MeshSpatial
        _, self.bvh = self.spatial.build_bvh_for_mesh(self.mesh)
        self.options = u.GeometryScriptSpatialQueryOptions()
        box = component.static_mesh.get_bounding_box()
        self.outside = max((box.min - self.center).length(), (box.max - self.center).length()) * 3
        self.planet = planet

    def at(self, point):
        ray = (self.frame.inverse_transform_location(point) - self.center).normal()
        _, hit, _ = self.spatial.find_nearest_ray_intersection_with_mesh(
            self.mesh, self.bvh, self.center + ray * self.outside, ray * -1, self.options)
        assert hit.hit, 'No ray hit on the Mars surface mesh'
        return self.frame.transform_location(hit.hit_position)

    def cover(self, point):
        return (self.at(point) - point).dot(self.planet.get_radial_up_vector(point))


def rock_gap(a, a_size, b, b_size):
    """Conservative separation along the two room frames and their cross axes."""
    a_axes = [a.rotation.get_axis_x(), a.rotation.get_axis_y(), a.rotation.get_axis_z()]
    b_axes = [b.rotation.get_axis_x(), b.rotation.get_axis_y(), b.rotation.get_axis_z()]
    a_extent = [size / 2 + 70 for size in a_size]
    b_extent = [size / 2 + 70 for size in b_size]
    difference = b.transform_location(V(0, 0, b_size[2] / 2)) - a.transform_location(V(0, 0, a_size[2] / 2))
    axes = a_axes + b_axes + [x.cross(y).normal() for x in a_axes for y in b_axes if x.cross(y).length() > .001]
    return max(abs(difference.dot(axis)) - sum(abs(axis.dot(x)) * size for x, size in zip(a_axes, a_extent))
               - sum(abs(axis.dot(y)) * size for y, size in zip(b_axes, b_extent)) for axis in axes)


def wing_envelopes(frame, height, wing):
    bottom = -200 if wing == 'B3' else 0
    rooms = [(pose(frame, (0, 0, bottom)), (WIDTH, DEPTH, height - bottom)),
             (pose(frame, AIRLOCK), (800, 1000, 500)), (pose(frame, CONTROL), (1200, 800, 400))]
    if wing == 'B4':
        rooms.append((pose(frame, (3135, 1800, 0)), (902, 684, 540)))
    return rooms


def layout(actors, planet, surface):
    hub = floor_frame(actors['MC_S22_Hub_Floor'])
    vault = floor_frame(actors['MC_S22_SeedVault_Floor'])
    origin = actors['MC_R_Lift_Housing'].get_actor_location()
    rooms = {}
    for wing, (x, y, height) in WINGS.items():
        outward = hub.rotation.get_axis_x() * x + hub.rotation.get_axis_y() * y
        ground = surface.at(origin + outward * DISTANCE)
        up = planet.get_radial_up_vector(ground)
        depth = 2800
        for _ in range(24):
            frame = structure.radial_frame(planet, ground - up * depth, outward)
            cover, gap = math.inf, math.inf
            for envelope, (w, d, h) in wing_envelopes(frame, height, wing):
                gap = min(gap, rock_gap(envelope, (w, d, h), vault, (2400, 2400, 1000)))
                cover = min(cover, *(surface.cover(envelope.transform_location(V(
                    (w + 140) * (i/8 - .5), (d + 140) * (j/10 - .5), h + 70)))
                    for i in range(9) for j in range(11)))
            if cover >= 840 and gap >= 420:
                rooms[wing] = frame
                break
            depth += max(850 - cover, min(500, 460 - gap), 40)
        assert wing in rooms, f'{wing} could not satisfy both rock and roof clearance'
    return hub, vault, rooms


def migrate_wing(actors, planet, wing, old, new):
    old_control = floor_frame(actors[f'MC_S22_{wing}_Control_Floor'])
    new_control = pose(new, CONTROL)
    prefixes = tuple(f'MC_{part}{wing}' for part in ('', 'R_', 'MVP_', 'V2_', 'Audio_', 'Resource_'))
    candidates = {a for label, a in actors.items() if label.startswith(prefixes)
                  and not isinstance(a, u.JTSInteriorZone)
                  and label != 'MC_B4_SurfaceShortcut'}
    for actor in sorted(candidates, key=lambda a: a.get_actor_label()):
        if actor.get_attach_parent_actor() in candidates:
            continue  # Attached props follow their authored parent.
        location = actor.get_actor_location()
        control_local = old_control.inverse_transform_location(location)
        src, dst = (old_control, new_control) if abs(control_local.y) <= 410 and abs(control_local.x) <= 625 else (old, new)
        relative = src.rotation.inversed() * actor.get_actor_transform().rotation
        transform = u.Transform(location=dst.transform_location(src.inverse_transform_location(location)),
                                rotation=(dst.rotation * relative).rotator(), scale=actor.get_actor_scale3d())
        structure.attach(actor, transform, planet)
    # Existing freestanding control and airlock fixtures outside the main hall follow their thresholds.
    for suffix, y in (('ControlTerminal', 230), ('TerminalSlot', 213), ('SlotRail_-1', 213), ('SlotRail_1', 213)):
        label = f'MC_{wing}_{suffix}'
        assert abs(new_control.inverse_transform_location(actors[label].get_actor_location()).y - y) < 2, label


def build_wing(sub, actors, planet, wing, frame, height, old_frame):
    args = sub, actors, planet
    prefix = f'MC_S22_{wing}_'
    holes = {'S': [(0, 600, 0, 500)], 'N': [(250, 700, 400, 650), (-400, 300, 300, 650)]}
    if wing == 'B4':
        holes['E'] = [(1800, 600, 0, 500), (0, 400, 0, 400)]
    b3 = wing == 'B3'
    floors = structure.shell(*args, wing, frame, WIDTH, DEPTH, height, holes, floor=not b3, z0=-200 if b3 else 0)
    if b3:
        # Retain the shallow central pool placeholder and its recovery volume for Stage R3.
        decks = [((0, -2700, -20), (5400, 1800, 40)), ((0, 2700, -20), (5400, 1800, 40)),
                 ((0, 0, -220), (3600, 3600, 40)), ((-2250, 0, -20), (900, 3600, 40)),
                 ((2250, 0, -20), (900, 3600, 40))]
        floors = [structure.block(*args, prefix + name, frame, position, size, 'Dark')
                  for name, (position, size) in zip(B3_DECKS, decks)]
        floors += [a for label, a in actors.items() if label.startswith(prefix + 'Pier_')]
        structure.room_zone(*args, wing, pose(frame, (0, 0, -200)), WIDTH, DEPTH, height + 200, floors)
    structure.shell(*args, wing + '_Airlock', pose(frame, AIRLOCK), 800, 1000, 500,
                    {'N': [(0, 600, 0, 500)], 'S': [(0, 600, 0, 500)]})
    structure.shell(*args, wing + '_Control', pose(frame, CONTROL), 1200, 800, 400,
                    {'S': [(250, 700, 100, 350), (-400, 300, 0, 350)]})

    ramp = []
    forward = V(0, 620, 300).normal()
    ramp_frame = u.Transform(location=frame.transform_location(V(-400, 3290, 150)), rotation=u.MathLibrary.make_rot_from_xy(
        frame.rotation.get_axis_x(), structure.direction(frame, forward)))
    ramp.append(structure.block(*args, prefix + 'ControlRamp_0_Floor', ramp_frame,
                                (0, 0, -20), (300, math.hypot(620, 300) + 4, 40), 'Dark'))
    ramp.append(structure.block(*args, prefix + 'ControlApproach', frame, (-400, 3620, 280),
                                (300, 160, 40), 'Dark'))
    setp(actors[f'MC_{wing}_Zone'], floor_actors=floors + ramp)
    for label, actor in list(actors.items()):
        if ((label.startswith(prefix + 'ControlRamp_') and label != prefix + 'ControlRamp_0_Floor')
                or label.startswith(f'MC_{wing}_ControlRamp_')):
            assert sub.destroy_actor(actor), label
            del actors[label]
        elif old_frame and label.startswith((prefix + 'Column_', prefix + 'Pier_', prefix + 'RampPillar_')):
            q = old_frame.inverse_transform_location(actor.get_actor_location())
            if label.startswith(prefix + 'RampPillar_'):
                q.y += 1200
            structure.attach(actor, pose(frame, (q.x, q.y, q.z), scale=actor.get_actor_scale3d()), planet)


def relocate_b4(sub, actors, planet, frame):
    positions = {'MC_B4_TunnelGate': ((2725, 1800, 0), 180), 'MC_B4_Shortcut': ((2550, 0, 100), 0),
                 'MC_B4_ShortcutArrival': ((2330, 0, 110), 0), 'MC_B4_TransferZone': ((3135, 1800, 250), 0),
                 'MC_B4_TransferFloor': ((3135, 1800, -20), 0), 'MC_B4_TransferRoof': ((3135, 1800, 520), 0),
                 'MC_B4_TransferWall_-1': ((3135, 1480, 250), 0), 'MC_B4_TransferWall_1': ((3135, 2120, 250), 0),
                 'MC_S22_B4_TunnelCap': ((3585, 1800, 250), 0)}
    for label, (xyz, yaw) in positions.items():
        actor = actors[label]
        structure.attach(actor, pose(frame, xyz, yaw, actor.get_actor_scale3d()), planet)
    cap = structure.block(sub, actors, planet, 'MC_S22_B4_WormOpeningPlug', frame,
                          (2745, 0, 200), (40, 400, 400), 'Dark')
    # The transit teleports when unlocked, while this backing closes the unused geometric opening.
    cap.static_mesh_component.set_collision_profile_name('BlockAll')


def replace_hall(sub, actors, planet, wing, hub, frame):
    hall = f'Hall_{wing}'
    prefix = f'MC_S22_{hall}_'
    old_length = 0
    for label, actor in list(actors.items()):
        if any(label.startswith(p) and label[len(p):].split('_', 1)[0].isdigit() for p in (prefix, f'MC_{hall}_')):
            if label.startswith(prefix) and label.endswith('_Floor'):
                old_length += actor.get_actor_scale3d().y * 100 - 8
            assert sub.destroy_actor(actor), label
            del actors[label]
    x, y, _ = WINGS[wing]
    outward = hub.rotation.get_axis_x() * x + hub.rotation.get_axis_y() * y
    end = pose(frame, (0, AIRLOCK[1] - 500, 0)).translation
    start = hub.translation + outward * 940
    # A shallow offset lengthens the hall while keeping both thresholds and their approach axes.
    cross = hub.rotation.get_axis_z().cross(outward)
    side = 1 if wing in ('B1', 'B3') else -1
    middle = (start + end) / 2 + cross * (side * 460)
    tangent = (end - start).normal()
    parts = [structure.corridor(sub, actors, planet, hall + '_Approach', start, middle, outward, tangent),
             structure.corridor(sub, actors, planet, hall + '_Return', middle, end, tangent, frame.rotation.get_axis_y())]
    # Overlap the opaque outer skins at bends so the radial segments do not open a sightline to the atmosphere.
    for label, actor in actors.items():
        if label.startswith(prefix) and '_Outer' in label:
            scale = actor.get_actor_scale3d()
            scale.y += .96
            actor.set_actor_scale3d(scale)
    length = sum(part['length_m'] for part in parts)
    if old_length:
        assert length > old_length / 100, f'{wing}: new hall length {length:.2f} vs {old_length / 100:.2f} m'
    return length


def material(name, color, roughness=.64, emission=0, specular=.12):
    name = 'M_MarsR2_' + name
    path = MATERIALS + '/' + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        return u.load_asset(path)
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIALS, u.Material, u.MaterialFactoryNew())
    mel = u.MaterialEditingLibrary
    rgb = setp(mel.create_material_expression(mat, u.MaterialExpressionConstant3Vector, -400, 0),
               constant=u.LinearColor(*(value * emission if emission else value for value in color), 1))
    if emission:
        setp(mat, shading_model=u.MaterialShadingModel.MSM_UNLIT)
        mel.connect_material_property(rgb, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        mel.connect_material_property(rgb, '', u.MaterialProperty.MP_BASE_COLOR)
        for prop, value in ((u.MaterialProperty.MP_ROUGHNESS, roughness), (u.MaterialProperty.MP_SPECULAR, specular)):
            expr = setp(mel.create_material_expression(mat, u.MaterialExpressionConstant, -400, 120), r=value)
            mel.connect_material_property(expr, '', prop)
    setp(mat, used_with_instanced_static_meshes=True)
    mel.recompile_material(mat)
    assert u.EditorAssetLibrary.save_loaded_asset(mat, False), path
    return mat


def configure_materials(actors):
    mats = dict(wall=material('Wall', (.047, .043, .037), .64), deck=material('Deck', (.024, .026, .027), .60),
                hall=material('HallBlack', (.003, .003, .003), .72, specular=0),
                frame=material('SignFrame', (.015, .018, .02), .56), glyph=material('DoorGlyph', (.009, .01, .013)),
                stencil=material('WallMark', (.47, .42, .30), .74), red=material('LockedRed', RED, emission=5),
                green=material('ClearedGreen', GREEN, emission=4), dim=material('BeaconDim', RED, emission=.23),
                beacon=material('BeaconRed', RED, emission=12), spore=material('SporeSkin', (.27, .31, .035)),
                mycelium=material('Mycelium', (.13, .18, .038)))
    shell_prefixes = tuple(f'MC_S22_{name}_' for name in ('Hub', 'SeedVault', 'Hall', *WINGS))
    for label, actor in actors.items():
        if not isinstance(actor, u.StaticMeshActor):
            continue
        if label.startswith('MC_S22_Hall_'):
            actor.static_mesh_component.set_material(0, mats['hall'])
        elif label.startswith(shell_prefixes) or label.startswith('MC_B4_Transfer'):
            face = 'deck' if label.endswith(('Floor', 'Deck', 'Platform', 'PoolBottom', 'ControlApproach')) else 'wall'
            actor.static_mesh_component.set_material(0, mats[face])
        elif label.startswith('MC_MVP_B1_PressFloor'):
            actor.static_mesh_component.set_material(0, mats['deck'])
    for label, actor in actors.items():
        if label.startswith(('MC_MVP_B1_GuideAir_', 'MC_MVP_B1_GuideRamp_')):
            # Keep the charged guide behavior, with no ambient emission while uncharged.
            setp(actor, uncharged_intensity=0)
            setp(actor.light, affects_world=True)
            for mesh in actor.get_components_by_class(u.StaticMeshComponent):
                mesh.set_material(0, mats['frame'])
        elif label.startswith('MC_MVP_B1_Sac_'):
            actor.mesh.set_material(0, mats['spore'])
        elif label.startswith('MC_MVP_B1_Barrier_'):
            actor.mesh.set_material(0, mats['mycelium'])
        elif label.startswith(('MC_MVP_B1_WorkLight_', 'MC_MVP_B2_Switch_', 'MC_MVP_B2_InsectTrap_')):
            actor.mesh.set_material(0, mats['frame'])
        elif label.startswith('MC_MVP_B2_CeilingPanel_'):
            actor.static_mesh_component.set_material(0, mats['wall'])
        elif label.startswith('MC_MVP_B2_LightZone_'):
            setp(actor, cycle_in_idle=False)
        elif label.endswith('_ControlTerminal') and isinstance(actor, u.JTSControlTerminal) and in_mars(actor):
            setp(actor, idle_material=mats['frame'])
            for panel in (actor.status_light, actor.left_screen, actor.screen_mesh, actor.right_screen):
                panel.set_material(0, mats['frame'])
    # The permanent proxy slab was visibly emissive. Retain the hazard bounds and moving fog.
    actors['MC_B1_Spores'].visual.set_visibility(False)
    return mats


SEGMENTS = dict(top=(0, 4, 6, 1), middle=(0, 0, 6, 1), bottom=(0, -4, 6, 1),
                left_top=(-3, 2, 1, 4), left_bottom=(-3, -2, 1, 4),
                right_top=(3, 2, 1, 4), right_bottom=(3, -2, 1, 4))
DIGITS = {'2': ('top', 'right_top', 'middle', 'left_bottom', 'bottom'),
          '3': ('top', 'right_top', 'middle', 'right_bottom', 'bottom'),
          '4': ('left_top', 'right_top', 'middle', 'right_bottom')}


def glyph_parts(wing):
    b = [(-3, 0, 1, 9), (0, 4, 6, 1), (0, 0, 6, 1), (0, -4, 6, 1),
         (3, 2, 1, 3.5), (3, -2, 1, 3.5)]
    digit = ([(0, 0, 1, 8), (0, -4, 5, 1), (-1, 4, 3, 1)] if wing == 'B1'
             else [SEGMENTS[key] for key in DIGITS[wing[1]]])
    return [(x - 4.5, z, w, h) for x, z, w, h in b] + [(x + 4.5, z, w, h) for x, z, w, h in digit]


def part(component, xyz, size):
    component.set_relative_location(V(*xyz), False, False)
    component.set_relative_scale3d(V(*(dimension / 100 for dimension in size)))


def configure_hub_neon(sign, name, cube, mats):
    is_vault = name == 'SeedVault'
    setp(sign, cleared_flag='None' if is_vault else f'Mars_{name}_Restarted',
         cleared_flags=VAULT_SIGN_FLAGS if is_vault else [],
         locked_material=mats['red'], cleared_material=mats['green'],
         locked_color=u.LinearColor(*RED, 1), cleared_color=u.LinearColor(*GREEN, 1))
    sign.frame.set_static_mesh(cube)
    sign.frame.set_material(0, mats['frame'])
    part(sign.frame, (0, 0, 0), (12, 344, 155))
    for mesh, mat in ((sign.neon, mats['red']), (sign.glyph, mats['glyph'])):
        mesh.set_static_mesh(cube)
        mesh.set_material(0, mat)
        mesh.clear_instances()
    # The sign looks into the hub along +X, so +Y appears on the viewer's left.
    slots = [(126 - 84 * i, 74, wing, 3.5) for i, wing in enumerate(WINGS)] if is_vault else [(0, 320, name, 11)]
    for center, width, wing, glyph_scale in slots:
        sign.neon.add_instance(pose(u.Transform(), (7, center, 0), scale=V(.045, width/100, 1.30)))
        for px, pz, pw, ph in glyph_parts(wing):
            sign.glyph.add_instance(pose(u.Transform(), (11, center - px * glyph_scale, pz * glyph_scale),
                                         scale=V(.06, pw * glyph_scale / 100, ph * glyph_scale / 100)))
    sign.wall_wash.set_relative_location(V(90, 0, -113), False, False)
    sign.wall_wash.set_intensity(275)
    sign.wall_wash.set_attenuation_radius(335)
    sign.wall_wash.set_light_color(u.LinearColor(*RED, 1))


def install_visuals(sub, actors, planet, hub, rooms, mats):
    cube = u.load_asset('/Engine/BasicShapes/Cube')
    for name, (x, y) in {**{w: d[:2] for w, d in WINGS.items()}, 'SeedVault': (2**-.5, 2**-.5)}.items():
        outward = hub.rotation.get_axis_x() * x + hub.rotation.get_axis_y() * y
        location = hub.translation + outward * 907 + hub.rotation.get_axis_z() * 693
        facing = u.MathLibrary.make_rot_from_xz(outward * -1, hub.rotation.get_axis_z())
        frame = u.Transform(location=location, rotation=facing)
        sign = structure.spawn(sub, actors, planet, f'MC_R2_Hub_{name}_Neon', u.JTSDoorNeonSign, frame, 'R2')
        configure_hub_neon(sign, name, cube, mats)
        # Seat the mounting frame against the curved hub wall above the corridor aperture.
        for side in (-1, 1):
            structure.mesh_actor(sub, actors, planet, f'MC_R2_Hub_{name}_Bracket_{side}', cube,
                                 pose(frame, (-56, side * 133, 0), scale=V(1.23, .3, 1.15)),
                                 mats['frame'], False, 'R2')

    for index, (wing, frame) in enumerate(rooms.items()):
        beacon = structure.spawn(sub, actors, planet, f'MC_R2_{wing}_Beacon', u.JTSControlBeaconLight,
                                 pose(frame, (250, 3580, 590)), 'R2')
        setp(beacon, restarted_flag=f'Mars_{wing}_Restarted', pulse_offset=index*.23,
             offline_material=mats['beacon'], online_material=mats['green'], dim_material=mats['dim'])
        beacon.lens.set_static_mesh(cube)
        beacon.lens.set_material(0, mats['beacon'])
        part(beacon.lens, (0, 0, 0), (76, 16, 36))
        structure.mesh_actor(sub, actors, planet, f'MC_R2_{wing}_BeaconBracket', cube,
                             pose(frame, (250, 3592, 590), scale=V(.93, .28, .52)), mats['frame'], False, 'R2')
        for i, (x, y) in enumerate(FLASH_OFFSETS):
            flash = structure.spawn(sub, actors, planet, f'MC_R2_{wing}_Flicker_{i + 1}', u.JTSFaultyFlickerLight,
                                    pose(frame, (x, y, WINGS[wing][2] - 98)), 'R2')
            flash.flash_light.set_intensity(125000 if i == 0 else 68000)
            flash.flash_light.set_attenuation_radius(3300 if i == 0 else 2675)
            flash.flash_light.set_light_color(u.LinearColor(.84, .9, 1, 1))
        for i, (x, z, w, h) in enumerate(glyph_parts(wing)):
            structure.mesh_actor(sub, actors, planet, f'MC_R2_{wing}_WallMark_{i}', cube,
                                 pose(frame, (-2698, -2070 - x*53, 327 + z*53), 90, V(w*.53, .065, h*.53)),
                                 mats['stencil'], False, 'R2')


def protected(actors):
    def transform_values(actor):
        t = actor.get_actor_transform()
        return (structure.vec(t.translation), structure.vec(t.rotation.euler()), structure.vec(t.scale3d))

    return {label: (transform_values(a), tuple(c.static_mesh.get_path_name()
            for c in a.get_components_by_class(u.StaticMeshComponent) if c.static_mesh))
            for label, a in actors.items()
            if (isinstance(a, u.JTSPlanetAnchor) or label in (GUIDE, 'MC_R_Lift_Housing')
                or label.endswith('_Surface') or 'Dome' in label
                or label.startswith(('MC_S25_', 'MC_Solar_', 'MC_Sector_')))
            and (label == GUIDE or not isinstance(a, (u.TextRenderActor, u.JTSReadableDocument)))
            and not retired(label, a)}


def audit(surface=None):
    sub, actors, planet = structure.context()
    surface = surface or Surface(planet)
    hub, vault, rooms = layout(actors, planet, surface)
    errors, report = [], {}

    def check(test, reason):
        if not test:
            errors.append(reason)

    text_count = sum(isinstance(a, u.TextRenderActor) and in_mars(a) for a in actors.values())
    check(text_count == 0, 'Mars text actors remain')
    docs = [k for k, a in actors.items() if isinstance(a, u.JTSReadableDocument) and in_mars(a)]
    check(docs == [GUIDE], f'Mars documents: {docs}')
    check(not any(retired(k, a) for k, a in actors.items()), 'Retired props or lights remain')
    powered = actors['MC_Power'].get_editor_property('powered_actors')
    check(all(a and not retired(a.get_actor_label(), a) for a in powered), 'Invalid powered actor references')
    check(all(not a.get_editor_property('supervisor_log') for a in actors.values()
              if isinstance(a, u.JTSControlTerminal) and in_mars(a)), 'Terminal still references a supervisor log')
    check(not actors['MC_B1_Spores'].visual.is_visible(), 'B1 static spore slab is visible')
    check(all(not a.get_editor_property('cycle_in_idle') for k, a in actors.items()
              if k.startswith('MC_MVP_B2_LightZone_')), 'B2 idle greenhouse cycle still lights the room')
    check('MC_V2_B3_CommunicatorRecovery' in actors, 'B3 recovery volume was lost')
    for wing, frame in rooms.items():
        height = WINGS[wing][2]
        label = f'MC_S22_{wing}_'
        zone = actors[f'MC_{wing}_Zone']
        extent = zone.bounds.get_unscaled_box_extent()
        check(abs(extent.x - 2725) < 1 and abs(extent.y - 3625) < 1, f'{wing} zone dimensions')
        skin = [a for k, a in actors.items() if k.startswith(label) and k.endswith(('OuterRoof', 'OuterFloor'))]
        faces = [actors.get(label + edge + '_Outer_End') for edge in 'NSEW']
        check(len(skin) == 6 and all(faces) and all(a.static_mesh_component.get_collision_enabled() !=
              u.CollisionEnabled.NO_COLLISION for a in skin + [a for a in faces if a]), f'{wing} opaque shell faces')
        check(abs(actors[label + 'OuterRoof'].get_actor_scale3d().x * 100 - WIDTH - 140) < 1
              and abs(actors[label + 'OuterRoof'].get_actor_scale3d().y * 100 - DEPTH - 140) < 1, f'{wing} roof area')
        clearance = min(rock_gap(e, size, vault, (2400, 2400, 1000)) for e, size in wing_envelopes(frame, height, wing))
        check(clearance >= 400, f'{wing} SeedVault rock clearance {clearance:.1f} cm')
        for name, xyz in (('Airlock', AIRLOCK), ('Control', CONTROL)):
            expected = pose(frame, xyz).translation
            check((floor_frame(actors[label + name + '_Floor']).translation - expected).length() < 1,
                  f'{wing} {name} floor alignment')
        hall_prefix = f'MC_S22_Hall_{wing}_'
        roofs = [a for k, a in actors.items() if k.startswith((label, hall_prefix)) and k.endswith('OuterRoof')]
        cover = math.inf
        for roof in roofs:
            t = roof.get_actor_transform()
            grid = range(-50, 51, 10) if roof == actors[label + 'OuterRoof'] else (-50, 0, 50)
            cover = min(cover, *(surface.cover(t.transform_location(V(x, y, 50))) for x in grid for y in grid))
        check(cover >= 800, f'{wing} roof cover {cover:.1f} cm')
        hall_length = sum(a.get_actor_scale3d().y * 100 - 8 for k, a in actors.items()
                          if k.startswith(hall_prefix) and k.endswith('_Floor'))
        sign = actors[f'MC_R2_Hub_{wing}_Neon']
        beacon = actors[f'MC_R2_{wing}_Beacon']
        check(sign.neon.get_instance_count() == 1 and sign.glyph.get_instance_count() == len(glyph_parts(wing))
              and str(sign.get_editor_property('cleared_flag')) == f'Mars_{wing}_Restarted', f'{wing} door sign')
        check(str(beacon.get_editor_property('restarted_flag')) == f'Mars_{wing}_Restarted'
              and beacon.local_light.get_editor_property('attenuation_radius') <= 500, f'{wing} control lamp')
        flashers = [a for k, a in actors.items() if k.startswith(f'MC_R2_{wing}_Flicker_')]
        check(len(flashers) == 5 and all(not a.flash_light.is_visible() for a in flashers), f'{wing} flicker blackout')
        marks = [a for k, a in actors.items() if k.startswith(f'MC_R2_{wing}_WallMark_')]
        check(len(marks) == len(glyph_parts(wing)) and all(a.static_mesh_component.get_collision_enabled() ==
              u.CollisionEnabled.NO_COLLISION for a in marks), f'{wing} wall mark collision')
        report[wing] = dict(room_m=[54, 72, height/100], floor_m2=3888, target_distance_m=DISTANCE/100,
                            roof_cover_m=round(cover/100, 3), seed_vault_rock_m=round(clearance/100, 3),
                            hall_m=round(hall_length/100, 3), flicker_lights=len(flashers))
    sign = actors['MC_R2_Hub_SeedVault_Neon']
    check(sign.neon.get_instance_count() == len(VAULT_SIGN_FLAGS)
          and list(map(str, sign.get_editor_property('cleared_flags'))) == VAULT_SIGN_FLAGS, 'SeedVault slots')
    b4 = rooms['B4']
    for label, xyz in {'MC_B4_TunnelGate': (2725, 1800, 0), 'MC_B4_TransferZone': (3135, 1800, 250),
                       'MC_B4_Shortcut': (2550, 0, 100)}.items():
        check((actors[label].get_actor_location() - pose(b4, xyz).translation).length() < 1, label + ' alignment')
    check(actors['MC_B4_SurfaceShortcut'].get_editor_property('destination') == actors['MC_B4_ShortcutArrival'],
          'B4 surface return pairing')
    return dict(errors=errors, mars_text_count=text_count, documents=docs, rooms=report)


def rebuild():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_name() != 'L_SpaceWorld':
        assert levels.load_level(MAP), MAP
    sub, actors, planet = structure.context()
    before = protected(actors)
    signature = structure.planet_signature(planet)
    surface = Surface(planet)
    hub, _, rooms = layout(actors, planet, surface)
    removed = purge(sub, actors)
    for wing, frame in rooms.items():
        old = None
        if actors[f'MC_{wing}_Zone'].bounds.get_unscaled_box_extent().x < 2600:
            old = floor_frame(actors[f'MC_S22_{wing}_' + ('EntryPlatform' if wing == 'B3' else 'Floor')])
            if wing == 'B3':
                old.translation = old.transform_location(V(0, 2100, 0))
            migrate_wing(actors, planet, wing, old, frame)
        build_wing(sub, actors, planet, wing, frame, WINGS[wing][2], old)
        replace_hall(sub, actors, planet, wing, hub, frame)
    relocate_b4(sub, actors, planet, rooms['B4'])
    mats = configure_materials(actors)
    install_visuals(sub, actors, planet, hub, rooms, mats)
    after = protected(actors)
    changed = sorted(label for label in before.keys() | after.keys() if before.get(label) != after.get(label))
    assert not changed, f'Protected actors changed: {changed}'
    assert structure.planet_signature(planet) == signature, 'Mars surface changed'
    result = audit(surface)
    result.update(removed=removed, protected_actors=len(before))
    u.log('STAGE_R2_AUDIT ' + json.dumps(result, sort_keys=True))
    assert not result['errors'], result['errors']
    assert levels.save_current_level()
    return result


if __name__ == '__main__':
    rebuild()
