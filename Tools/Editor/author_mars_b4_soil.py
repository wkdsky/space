"""Build and validate the soil factory in the existing B4 floor frame."""
import hashlib
import json
import math
import os
from pathlib import Path
import random
import sys
from collections import Counter

import unreal as u

sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / 'Tools/Editor'))
import rebuild_mars_station_structure as structure
from author_mars_b1_b2 import material, mesh_part, prototype, protected_state
from author_mars_b3_pool import level_state, local_bounds
from author_mars_underground_flow import MAP, asset, offset, save, setp

V = u.Vector
PREFIX = 'MC_MVP_B4_'
TAG = 'MarsB4MVP'
S22 = 'MC_S22_B4_'
DEVICES = ('MC_B4_ControlTerminal', 'MC_B4_Shortcut', 'MC_B4_TunnelGate')
ROWS = (-2900, -2140, -1260, -350, 770, 2510)
LENGTH = 5000
PROGRESS = (.02, .84, .20, .98, .09, .73)
ART = '/Game/Space/Environment/MarsSystem/Chapter/Refined/'
CHAPTER = '/Game/Space/Environment/MarsSystem/Chapter/Materials/'


def beam_material():
    beam = material('B4HeadlightBeam', (.72, .84, 1), .17, .055)
    graph = u.MaterialEditingLibrary
    setp(beam, blend_mode=u.BlendMode.BLEND_ADDITIVE, two_sided=True)
    node = graph.create_material_expression
    link = graph.connect_material_expressions
    local = node(beam, u.MaterialExpressionLocalPosition, -900, -480)
    axis = setp(node(beam, u.MaterialExpressionComponentMask, -720, -480), r=False, g=False, b=True, a=False)
    full_axis = setp(node(beam, u.MaterialExpressionMultiply, -560, -480), const_b=.01)
    shifted = setp(node(beam, u.MaterialExpressionAdd, -405, -480), const_b=.5)
    saturated = node(beam, u.MaterialExpressionSaturate, -250, -480)
    strength = setp(node(beam, u.MaterialExpressionMultiply, -100, -480), const_b=.15)
    fade = setp(node(beam, u.MaterialExpressionDepthFade, 75, -480), fade_distance_default=125.)
    for source, target in zip((local, axis, full_axis, shifted, saturated, strength),
                              (axis, full_axis, shifted, saturated, strength, fade)):
        assert link(source, '', target, ''), target.get_class().get_name()
    assert graph.connect_material_property(fade, '', u.MaterialProperty.MP_OPACITY)
    graph.recompile_material(beam)
    save(beam)
    return beam


def make_prototypes():
    cube = asset('/Engine/BasicShapes/Cube')
    cylinder = asset('/Engine/BasicShapes/Cylinder')
    cone = asset('/Engine/BasicShapes/Cone')
    shaft = beam_material()
    soil = asset('/Game/Space/Environment/MoonV3/Materials/M_MS3_ExcavatedSoil')
    alloy = asset(ART + 'M_MP_PowerMetal')
    orange = asset(ART + 'M_MP_PowerOrange')
    dark = asset(CHAPTER + 'M_Mars_Dark')
    floor = material('B4Concrete', (.26, .28, .30))
    save(floor)
    dust = material('B4BurrowDust', (.68, .29, .11), .38)
    setp(dust, used_with_instanced_static_meshes=True)
    u.MaterialEditingLibrary.recompile_material(dust)
    save(dust)

    def part(name, primitive, mat, p, size, collision=False, rotation=None):
        return name, primitive, mat, p, size, collision, rotation

    def configure_bed(cdo):
        cdo.bounds.set_box_extent(V(LENGTH / 2, 200, 140))
        mesh_part(cdo.soil_mesh, cube, soil, (0, 0, -4), (LENGTH, 400, 20), True)

    def configure_turner(cdo):
        cdo.interaction_bounds.set_box_extent(V(68, 147, 75))
        setp(cdo, use_headlight=True)
        setp(cdo.headlight, intensity=48000, attenuation_radius=2350, outer_cone_angle=26,
             inner_cone_angle=15, light_color=u.Color(255, 225, 177), volumetric_scattering_intensity=3.5)
        mesh_part(cdo.headlight_beam, cone, shaft, (780, 0, 0), (980, 740, 1560), False, u.Rotator(pitch=90))
        setp(cdo.headlight_beam, cast_shadow=False, affect_distance_field_lighting=False)

    turner = [
        part('Beam', cube, orange, (3, 0, 17), (109, 292, 33)),
        part('Roller', cylinder, alloy, (-12, 0, -22), (71, 71, 248), rotation=u.Rotator(roll=90)),
        part('Motor', cube, dark, (9, 0, 55), (75, 86, 62)),
        part('ControlPod', cube, orange, (24, -66, 53), (53, 38, 62)),
    ]
    for index, y in enumerate((-122, 122)):
        turner.append(part(f'Crawler{index}', cube, dark, (0, y, -34), (132, 43, 68)))
        turner.append(part(f'Guide{index}', cube, alloy, (4, y, 8), (112, 32, 28)))
    screener = [
        part('Frame', cube, alloy, (0, 0, 37), (145, 166, 74), True),
        part('Deck', cube, orange, (0, 0, 106), (150, 171, 29), True, u.Rotator(pitch=10)),
        part('Screen', cube, dark, (0, 0, 122), (130, 146, 10), False, u.Rotator(pitch=10)),
        part('Motor', cylinder, dark, (28, -66, 84), (38, 38, 44), False, u.Rotator(roll=90)),
    ]
    hopper = [
        part('Base', cube, alloy, (0, 0, 25), (101, 98, 50), True),
        part('Bin', cube, orange, (0, 0, 99), (151, 149, 98), True),
        part('Rim', cube, alloy, (0, 0, 154), (164, 160, 17)),
        part('Contents', cube, soil, (0, 0, 163), (143, 139, 8)),
        part('Discharge', cube, dark, (56, 0, 55), (103, 62, 33), False, u.Rotator(pitch=13)),
    ]

    worm = asset(ART + 'SM_MP_Burrow_Worm')

    def configure_worm(cdo):
        tactics = cdo.get_component_by_class(u.JTSCreatureTacticsComponent)
        setp(cdo, TacticsTemplate=tactics)
        setp(tactics, tactic=u.JTSCreatureTactic.BURROW_BITE, passive=False, body_mesh=worm,
             body_material=worm.get_material(0), body_offset=V(0, 0, 0), body_size=V(1, 1, 1),
             burrow_dust_material=dust, burrow_hit_half_extent=V(68, 61, 126), damage=4)

    blueprints = {
        'Bed': prototype('SoilBed', u.JTSSoilBed, configure_bed),
        'Turner': prototype('WindrowTurner', u.JTSWindrowTurner, configure_turner, turner),
        'Screener': prototype('B4Screener', u.Actor, parts=screener),
        'Hopper': prototype('B4Hopper', u.Actor, parts=hopper),
        'Worm': prototype('Earthworm', u.JTSPlanetSurfaceCreature, configure_worm,
                          source='/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_Worm', reference_tactics=True),
    }
    for bp in blueprints.values():
        save(bp)
    return {name: bp.generated_class() for name, bp in blueprints.items()}, cube, cylinder, floor, dark


def snapshot_protected(actors):
    structures, planets = level_state(actors)
    endpoints = {}
    for label in DEVICES:
        actor = actors[label]
        endpoints[label] = (protected_state(actor), actor.get_attach_parent_actor().get_path_name(),
                            tuple((p.get_name(), p.static_mesh.get_path_name() if p.static_mesh else None,
                                   str(p.get_collision_enabled()), str(p.get_collision_profile_name()))
                                  for p in actor.get_components_by_class(u.StaticMeshComponent)))
    return structures, planets, endpoints


def b4_frame(actors):
    floor = actors[S22 + 'Floor']
    low, high = local_bounds(floor)
    rotation = floor.get_actor_transform().rotation
    # The protected floor slab extends 40 cm beneath each wall.
    assert math.isclose(high.x - low.x, 5480, abs_tol=.1) and math.isclose(high.y - low.y, 7280, abs_tol=.1), (low, high)
    return u.Transform(location=floor.get_actor_location() + rotation.get_axis_z() * high.z,
                       rotation=rotation.rotator(), scale=V(1, 1, 1))


def local_box(frame, actor):
    low, high = local_bounds(actor)
    center = frame.inverse_transform_location(actor.get_actor_location())
    return center + low, center + high


def verify(sub, actors, frame, trace):
    owned = [a for a in sub.get_all_level_actors() if TAG in map(str, a.tags)]
    labels = Counter(a.get_actor_label() for a in owned)
    assert len(labels) == 37 and set(labels.values()) == {1}, labels
    rows = []
    terminal = actors[DEVICES[0]]
    settlement = actors['MC_B4_Worms']
    zone = actors['MC_B4_Zone']
    floors = [a.get_actor_label() for a in zone.get_editor_property('floor_actors')]
    assert len(floors) == len(set(floors)) and S22 + 'Floor' in floors
    columns = [local_box(frame, a) for name, a in actors.items() if name.startswith(S22 + 'Column_')]
    assert len(columns) == 12
    props = [actors[PREFIX + name] for name in ('Screener_1', 'Screener_2', 'Hopper_1', 'Hopper_2')]
    # Check the bed surface separately from legacy machine props. The access traces below still test those props.
    legacy_machines = [a for name, a in actors.items() if name.startswith('MC_R_B4_Machine_')]
    trace_count = 0
    for index, y in enumerate(ROWS):
        suffix = f'_{index + 1:02d}'
        bed = actors[PREFIX + 'Bed' + suffix]
        turner = actors[PREFIX + 'Turner' + suffix]
        center = frame.inverse_transform_location(bed.get_actor_location())
        extent = bed.bounds.get_scaled_box_extent()
        placement = frame.inverse_transform_location(turner.get_actor_location())
        half = turner.interaction_bounds.get_scaled_box_extent()
        assert (extent - V(LENGTH / 2, 200, 140)).length() < .05 and (center - V(0, y, 0)).length() < .05
        assert bed.get_actor_label() in floors and turner.get_editor_property('bed') == bed
        assert turner.get_editor_property('terminal') == terminal
        assert (placement - V(LENGTH * (PROGRESS[index] - .5), y, 78)).length() < .05
        assert turner.get_editor_property('initially_reverse') == bool(index % 2)
        assert math.isclose(turner.get_editor_property('travel_speed'), 150) and math.isclose(
            turner.get_editor_property('travel_length'), LENGTH)
        assert turner.get_editor_property('use_headlight') and not turner.headlight.is_visible()
        assert turner.headlight_beam.static_mesh and not turner.headlight_beam.is_visible()
        # Each chassis must clear the protected structural columns throughout its travel.
        for low, high in columns:
            assert placement.y + half.y <= low.y + .05 or placement.y - half.y >= high.y - .05, (index, placement, half, low, high)
        assert abs(center.x) + extent.x <= 2500.05
        assert turner.interaction_bounds.get_collision_response_to_channel(u.CollisionChannel.ECC_PAWN).value == 0
        if index:
            assert y - ROWS[index - 1] - 400 >= 300
        rows.append((structure.vec(center), structure.vec(placement), structure.vec(half)))
        if trace:
            world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
            for x in (-2430, -1200, 0, 1200, 2430):
                if any(low.x - 4 <= x <= high.x + 4 and low.y - 4 <= y <= high.y + 4 for low, high in columns):
                    continue
                hit = u.SystemLibrary.line_trace_single(world, frame.transform_location(V(x, y, 42)),
                                                       frame.transform_location(V(x, y, -35)),
                                                       u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [turner, *legacy_machines],
                                                       u.DrawDebugTrace.NONE, True)
                hit_actor = hit.to_tuple()[9] if hit else None
                assert hit_actor == bed, (index, x, hit_actor.get_actor_label() if hit_actor else None)
                trace_count += 1
    anchors = list(settlement.get_editor_property('spawn_anchors'))
    assert len(anchors) == len(set(anchors)) == settlement.get_editor_property('enemy_count') == 12
    assert settlement.get_editor_property('maintain_population')
    assert settlement.get_editor_property('individual_respawn_delay') == 90
    assert str(settlement.get_editor_property('reduction_flag')) == 'Mars_B4_Restarted'
    worm_class = settlement.get_editor_property('enemy_class')
    tactics = u.get_default_object(worm_class).get_component_by_class(u.JTSCreatureTacticsComponent)
    assert worm_class.get_name() == 'BP_Mars_Earthworm_C'
    assert tactics.get_editor_property('tactic') == u.JTSCreatureTactic.BURROW_BITE
    positions = [frame.inverse_transform_location(a.get_actor_location()) for a in anchors]
    assert all(abs(p.y - ROWS[i % 6]) <= 120 and abs(p.x) <= 2280 for i, p in enumerate(positions))
    assert all(a.get_editor_property('static_mesh_replicate_movement') for a in anchors)
    assert all(p.get_components_by_class(u.StaticMeshComponent) for p in props)

    for label, xyz in {
        'MC_B4_TunnelGate': (2725, 1800, 0), 'MC_B4_TransferZone': (3135, 1800, 250),
        'MC_B4_Shortcut': (2550, 0, 100),
    }.items():
        assert (frame.inverse_transform_location(actors[label].get_actor_location()) - V(*xyz)).length() < .1, label

    clearance_traces = 0
    if trace:
        world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
        # Clear centerlines for the airlock, the two wall aisles and the approaches to the
        # raised control ramp, shortcut and tunnel. Doors may be closed during authoring.
        routes = [
            ((0, -4050, 105), (0, -3260, 105)),
            ((-2590, -3260, 105), (2590, -3260, 105)),
            ((-2600, -3260, 105), (-2600, 2950, 105)),
            ((2600, -3260, 105), (2600, 2950, 105)),
            ((-400, 2810, 105), (-400, 2960, 105)),
            ((1770, 0, 105), (2490, 0, 105)),
            ((1820, 1800, 105), (3190, 1800, 105)),
        ]
        ignored = [actors[name] for name in DEVICES[1:]]
        ignored += [a for name, a in actors.items() if name.startswith(S22 + 'TunnelCap')]
        for start, end in routes:
            hit = u.SystemLibrary.sphere_trace_single(world, frame.transform_location(V(*start)),
                                                     frame.transform_location(V(*end)), 42,
                                                     u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignored,
                                                     u.DrawDebugTrace.NONE, True)
            assert not hit, (start, end, hit.to_tuple()[9].get_actor_label() if hit else None)
            clearance_traces += 1
    record = dict(rows=rows, floors=floors,
                  mouths=[structure.vec(p) for p in positions],
                  props={a.get_actor_label(): structure.vec(frame.inverse_transform_location(a.get_actor_location())) for a in props},
                  classes={a.get_actor_label(): a.get_class().get_name() for a in owned})
    digest = hashlib.sha256(json.dumps(record, sort_keys=True).encode()).hexdigest()
    u.log(f'MARS_B4_VERIFY beds=6 bed_cm=400x5000 turners=6 speed_cm_s=150 '
          f'min_between_beds_cm={min(b - a - 400 for a, b in zip(ROWS, ROWS[1:]))} '
          f'side_aisle_cm=200 worm_mouths=12 restarted_mouths=6 respawn_s=90 '
          f'screeners=2 hoppers=2 floor_actors={len(floors)} duplicates=0 '
          f'bed_traces={trace_count} access_traces={clearance_traces} digest={digest}')
    return digest


def author():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_path_name().split('.')[0] != MAP:
        assert levels.load_level(MAP), MAP
    sub, actors, planet = structure.context()
    before = snapshot_protected(actors)
    frame = b4_frame(actors)
    old_turner = actors.get(PREFIX + 'Turner_01')
    previous = verify(sub, actors, frame, False) if old_turner and old_turner.headlight_beam.static_mesh else None
    if os.environ.get('MARS_B4_RECHECK') == '1':
        assert previous, 'Expected to reopen the saved first pass'
    zone = actors['MC_B4_Zone']
    floors = [a for a in zone.get_editor_property('floor_actors') if a and TAG not in map(str, a.tags)]
    for actor in sub.get_all_level_actors():
        if TAG in map(str, actor.tags):
            label = actor.get_actor_label()
            assert label.startswith(PREFIX) and label not in before[0] and sub.destroy_actor(actor), label
            actors.pop(label, None)
    classes, cube, cylinder, concrete, dark = make_prototypes()

    def place(name, kind, xyz, scale=V(1, 1, 1), yaw=0, **properties):
        pose = offset(frame, xyz, yaw)
        pose.scale3d = scale
        actor = structure.spawn(sub, actors, planet, PREFIX + name, classes[kind], pose, 'B4')
        actor.tags = list(actor.tags) + [TAG]
        setp(actor, **properties)
        return actor

    def mesh(name, primitive, mat, xyz, size, collision):
        pose = offset(frame, xyz)
        pose.scale3d = V(*(n / 100 for n in size))
        actor = structure.mesh_actor(sub, actors, planet, PREFIX + name, primitive, pose, mat, collision, 'B4')
        actor.tags = list(actor.tags) + [TAG]
        return actor

    for idx, y in enumerate((-1500, 1500), 1):
        fog = structure.spawn(sub, actors, planet, PREFIX + f'Scattering_{idx}', u.LocalFogVolume,
                              offset(frame, (0, y, 350)), 'B4')
        fog.set_actor_scale3d(V(29, 29, 29))
        fog.tags = list(fog.tags) + [TAG]
        medium = fog.get_component_by_class(u.LocalFogVolumeComponent)
        medium.set_radial_fog_extinction(.18)
        medium.set_height_fog_extinction(0)
        medium.set_fog_albedo(u.LinearColor(.72, .66, .57, 1))
        medium.set_fog_emissive(u.LinearColor(0, 0, 0, 1))
        medium.set_fog_phase_g(.22)

    terminal = actors[DEVICES[0]]
    for index, y in enumerate(ROWS):
        suffix = f'_{index + 1:02d}'
        bed = place('Bed' + suffix, 'Bed', (0, y, 0))
        floors.append(bed)
        place('Turner' + suffix, 'Turner', (LENGTH * (PROGRESS[index] - .5), y, 78),
              scale=V(1, 1.32, 1), bed=bed, terminal=terminal, travel_length=LENGTH,
              initial_progress=PROGRESS[index], initially_reverse=bool(index % 2))
    for index, (a, b) in enumerate(zip(ROWS, ROWS[1:]), 1):
        floors.append(mesh(f'Concrete_{index}', cube, concrete, (0, (a + b) / 2, -1), (LENGTH, 300, 6), True))
    for label, x in (('West', -2600), ('East', 2600)):
        floors.append(mesh('Aisle_' + label, cube, concrete, (x, 0, -1), (196, 6900, 6), True))

    place('Screener_1', 'Screener', (1050, 3020, 0))
    place('Screener_2', 'Screener', (-1490, 3020, 0))
    place('Hopper_1', 'Hopper', (1300, 3250, 0), yaw=180)
    place('Hopper_2', 'Hopper', (-1720, 3250, 0))
    anchors = []
    randomizer = random.Random(404)
    for pair in (0, 1):
        for index, y in enumerate(ROWS):
            # First six in the array keep one active mouth per bed after restart.
            sign = -1 if (index + pair) % 2 else 1
            x = sign * randomizer.uniform(1260, 2230)
            mouth = mesh(f'Mouth_{pair + 1}_{index + 1:02d}', cylinder, dark,
                         (x, y + randomizer.uniform(-115, 115), 10), (107, 77, 8), False)
            setp(mouth, static_mesh_replicate_movement=True)
            anchors.append(mouth)
    setp(zone, floor_actors=floors)
    settlement = actors['MC_B4_Worms']
    assert isinstance(settlement, u.JTSPlanetEnemySettlement)
    structure.attach(settlement, offset(frame, (0, -300, 25)), planet)
    setp(settlement, spawn_anchors=anchors, enemy_class=classes['Worm'], enemy_count=len(anchors),
         spawn_radius=3500, maintain_population=True, individual_respawn_delay=90., reduction_flag='Mars_B4_Restarted')

    assert before == snapshot_protected(actors), 'A protected actor or planet signature changed'
    digest = verify(sub, actors, frame, True)
    if previous:
        assert digest == previous, (previous, digest)
        u.log(f'MARS_B4_IDEMPOTENT reload_and_rebuild={digest} duplicates=0')
    assert levels.save_current_level(), MAP
    u.log(f'MARS_B4_SAVED map={MAP} blueprints={len(classes)} protected_structure={len(before[0])} '
          f'protected_endpoints={len(before[2])} protected_planets={len(before[1])}')


if __name__ == '__main__':
    author()
