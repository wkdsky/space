"""Author the B3 ice pool using the existing station geometry as its coordinate frame."""
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import sys
import tempfile
import zlib
from collections import Counter

import unreal as u

sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / 'Tools/Editor'))
import rebuild_mars_station_structure as structure
from author_mars_underground_flow import MAP, asset, offset, save, setp
from author_mars_b1_b2 import REF, mesh_part, prototype, protected_state, supply

V = u.Vector
PREFIX = 'MC_MVP_B3_'
TAG = 'MarsB3MVP'
S22 = 'MC_S22_B3_'
GRID = PREFIX + 'IcePoolGrid'
BRIDGE = PREFIX + 'Bridge'
COLS, ROWS = 12, 14
CELL_SIZE = 400
CELLS = COLS * ROWS
HALF_X, HALF_Y = COLS * CELL_SIZE // 2, ROWS * CELL_SIZE // 2
PIER_ACTORS = (-1200, -400, 400, 1200)
PIER_ROWS = (1, 4, 9, 12)
OUTLETS = (36, 47, 156, 167)
DECKS = ('EntryPlatform', 'EndPlatform', 'PoolBottom', 'WestDeck', 'EastDeck')
RECOVERY = 'MC_V2_B3_CommunicatorRecovery'
LEGACY_HAZARD = 'MC_B3_IceLoad'
LEGACY_FLOOR = 'MC_B3_BrittleIce'
PLANET_IDS = ('Mars', 'MarI', 'MarII')
ART = '/Game/Space/Environment/MarsSystem/Chapter/Refined/'


def segment_distance(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    fraction = max(0, min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - a[0] - fraction * dx, y - a[1] - fraction * dy)


def tile_texture(kind, destination):
    """Write one small deterministic RGBA texture without external Python packages."""
    size = 128
    raw = bytearray()
    lines = [
        ((.08, .02), (.28, .28)), ((.28, .28), (.43, .31)), ((.43, .31), (.57, .61)),
        ((.57, .61), (.73, .65)), ((.73, .65), (.90, 1.0)), ((.43, .31), (.61, .15)),
        ((.61, .15), (.67, .02)), ((.57, .61), (.42, .77)), ((.42, .77), (.07, .91)),
        ((.73, .65), (.95, .56)), ((.28, .28), (.11, .46)),
    ]
    for iy in range(size):
        raw.append(0)
        y = (iy + .5) / size
        for ix in range(size):
            x = (ix + .5) / size
            radius = math.hypot(x - .5, y - .5)
            grain = ((ix * 3677 + iy * 7297) ^ (ix * iy * 1709)) % 23 - 11
            seam = 1 - min(1, min(x, y, 1 - x, 1 - y) * 40)
            veins = math.cos((x + y * .65) * 29 + math.sin(y * 14) * 2)
            alpha = 255
            if kind == 'Cracked':
                crack = min(segment_distance(x, y, a, b) for a, b in lines)
                if crack < .012:
                    color = (14, 40, 76)
                elif crack < .023:
                    color = (189, 241, 255)
                else:
                    color = (55, 141, 193)
            elif kind == 'Thick':
                color = (130 + veins * 7, 198 + veins * 6, 233 + veins * 4)
            elif kind == 'Thin':
                color = (61 + veins * 14, 210 + veins * 10, 184 + veins * 20)
            elif kind == 'Water':
                wave = math.cos(56 * radius + math.sin(x * 19) * .6)
                color = (10 + wave * 6, 72 + wave * 35, 134 + wave * 38)
                alpha = int(148 + wave * 30)
            elif kind == 'Ripples':
                line = min(abs(radius - r) for r in (.22, .35, .45))
                color = (104, 218, 255)
                alpha = int(215 * max(0, 1 - line / .022))
            else:
                body = math.hypot((x - .44) / .34, (y - .5 - .05 * math.sin(x * 10)) / .27)
                tail = segment_distance(x, y, (.55, .46), (.88, .64))
                color = (5, 12, 26)
                alpha = int(175 * max(0, 1 - min(body, tail / .115)))
            detail = 0 if kind in ('Ripples', 'Shadow') else grain * .45 - 42 * seam
            raw.extend([*(int(max(0, min(255, c + detail))) for c in color), alpha])

    def chunk(code, data):
        return struct.pack('!I', len(data)) + code + data + struct.pack('!I', zlib.crc32(code + data))

    destination.write_bytes(b'\x89PNG\r\n\x1a\n'
                            + chunk(b'IHDR', struct.pack('!2I5B', size, size, 8, 6, 0, 0, 0))
                            + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def tile_material(kind):
    name = 'M_Mars_B3_' + kind
    overlay = kind in ('Ripples', 'Shadow')
    exists = u.EditorAssetLibrary.does_asset_exist(REF + name)
    if exists and overlay:
        return asset(REF + name)
    texture_name = 'T_Mars_B3_' + kind
    texture_exists = u.EditorAssetLibrary.does_asset_exist(REF + texture_name)
    if not texture_exists:
        with tempfile.TemporaryDirectory(prefix='MarsB3_') as directory:
            source = Path(directory) / (texture_name + '.png')
            tile_texture(kind, source)
            task = setp(u.AssetImportTask(), filename=str(source), destination_path=REF.rstrip('/'), automated=True)
            u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = asset(REF + texture_name)
    if not texture_exists:
        save(texture)
    result = (asset(REF + name) if exists else u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, REF.rstrip('/'), u.Material, u.MaterialFactoryNew()))
    graph = u.MaterialEditingLibrary
    graph.delete_all_material_expressions(result)
    setp(result, blend_mode=u.BlendMode.BLEND_TRANSLUCENT if overlay or kind == 'Water' else u.BlendMode.BLEND_OPAQUE,
         shading_model=u.MaterialShadingModel.MSM_UNLIT if overlay else u.MaterialShadingModel.MSM_DEFAULT_LIT)
    if kind == 'Water':
        setp(result, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    sample = setp(graph.create_material_expression(result, u.MaterialExpressionTextureSample, -350, 0), texture=texture)
    if overlay or kind == 'Water':
        assert graph.connect_material_property(sample, 'A', u.MaterialProperty.MP_OPACITY), kind
    if overlay:
        assert graph.connect_material_property(sample, 'RGB', u.MaterialProperty.MP_EMISSIVE_COLOR), kind
    else:
        albedo = setp(graph.create_material_expression(result, u.MaterialExpressionMultiply, -100, 0),
                      const_b=.018 if kind == 'Water' else .27)
        assert graph.connect_material_expressions(sample, 'RGB', albedo, 'A'), kind
        assert graph.connect_material_property(albedo, '', u.MaterialProperty.MP_BASE_COLOR), kind
        roughness = setp(graph.create_material_expression(result, u.MaterialExpressionConstant, -100, 170), r=.28)
        assert graph.connect_material_property(roughness, '', u.MaterialProperty.MP_ROUGHNESS), kind
        if kind == 'Water':
            specular = setp(graph.create_material_expression(result, u.MaterialExpressionConstant, -100, 260), r=.15)
            assert graph.connect_material_property(specular, '', u.MaterialProperty.MP_SPECULAR), kind
    graph.recompile_material(result)
    save(result)
    return result


def make_prototypes():
    mats = {kind: tile_material(kind) for kind in ('Thick', 'Cracked', 'Water', 'Thin', 'Ripples', 'Shadow')}
    cube = asset('/Engine/BasicShapes/Cube')
    plane = asset('/Engine/BasicShapes/Plane')
    cylinder = asset('/Engine/BasicShapes/Cylinder')
    metal = asset(ART + 'M_MP_PowerMetal')
    green = asset(ART + 'M_MP_PowerGreen')
    amber = asset(ART + 'M_MP_PowerOrange')

    def configure_grid(cdo):
        setp(cdo, cell_mesh=cube, ripple_mesh=plane,
             cell_materials=[mats[key] for key in ('Thick', 'Cracked', 'Water', 'Thin')],
             ripple_material=mats['Ripples'], shadow_material=mats['Shadow'],
             warning_sound=asset('/Game/Space/Environment/MarsSystem/Chapter/Audio/S_Mars_IceCrack'))

    def part(name, mesh, material, location, scale):
        return (name, mesh, material, location, scale, False, None)

    def configure_feeder(cdo):
        mesh_part(cdo.mesh, cube, metal, (0, 0, 0), (100, 100, 100), True)
        cdo.light.set_relative_location(V(0, 0, 110), False, False)

    feeder_parts = [
        part('FeedHopper', cylinder, amber, (0, 0, 54), (88, 88, 56)),
        part('FeedStatus', cube, green, (0, -52, 21), (63, 7, 24)),
        part('FeedChute', cube, amber, (0, 53, 26), (58, 38, 24)),
    ]
    ladder_parts = [
        part(f'Rail{n}', cube, amber, (x, 0, 14), (9, 11, 235))
        for n, x in enumerate((-32, 32))
    ] + [
        part(f'Rung{n}', cube, metal, (0, 0, z), (67, 13, 10))
        for n, z in enumerate(range(-78, 114, 29))
    ]

    def configure_bridge(cdo):
        mesh_part(cdo.deck, cube, metal, (0, 0, 0), (250, 400, 12), False)
        mesh_part(cdo.folded_deck, cube, amber, (0, 0, 0), (45, 70, 130), False)

    eel_mesh = asset(ART + 'SM_MP_Icegill')

    def configure_eel(cdo):
        tactics = cdo.get_component_by_class(u.JTSCreatureTacticsComponent)
        setp(cdo, TacticsTemplate=tactics)
        setp(tactics, tactic=u.JTSCreatureTactic.ICE_AMBUSH, passive=False, body_mesh=eel_mesh,
             body_material=eel_mesh.get_material(0), body_offset=V(0, 0, 19), body_size=V(1, 1, 1),
             detect_radius=1000, attack_speed=255, damage=3)

    blueprints = {
        'grid': prototype('IcePoolGrid', u.JTSIcePoolGrid, configure_grid),
        'feeder': prototype('FeederDevice', u.JTSFeederDevice, configure_feeder, feeder_parts),
        'ladder': prototype('PoolLadder', u.JTSPoolLadder, parts=ladder_parts),
        'bridge': prototype('B3Bridge', u.JTSB3Bridge, configure_bridge),
        'eel': prototype('Icegill', u.JTSPlanetSurfaceCreature, configure_eel,
                         source='/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_Icegill', reference_tactics=True),
    }
    for bp in blueprints.values():
        save(bp)
    return {key: bp.generated_class() for key, bp in blueprints.items()}


def local_bounds(actor):
    component = actor.get_component_by_class(u.StaticMeshComponent)
    assert component and component.static_mesh, actor.get_actor_label()
    low, high = component.get_local_bounds()
    scale = component.get_world_scale()
    return V(low.x * scale.x, low.y * scale.y, low.z * scale.z), V(high.x * scale.x, high.y * scale.y, high.z * scale.z)


def pool_geometry(actors):
    bottom = actors[S22 + 'PoolBottom']
    entry = actors[S22 + 'EntryPlatform']
    _, bottom_high = local_bounds(bottom)
    _, entry_high = local_bounds(entry)
    rotation = bottom.get_actor_transform().rotation
    up = rotation.get_axis_z()
    origin = bottom.get_actor_location()
    depth = (entry.get_actor_location() + up * entry_high.z - origin).dot(up)
    return u.Transform(location=origin + up * depth, rotation=rotation.rotator(), scale=V(1, 1, 1)), depth - bottom_high.z


def fit_pool(actors, planet, frame):
    def resize(label, xyz, size):
        actor = actors[label]
        pose = offset(frame, xyz)
        pose.scale3d = V(*(v / 100 for v in size))
        structure.attach(actor, pose, planet)

    for label, xyz, size in (
        ('EntryPlatform', (0, -3200, -20), (5400, 800, 40)),
        ('EndPlatform', (0, 3200, -20), (5400, 800, 40)),
        ('PoolBottom', (0, 0, -220), (4800, 5600, 40)),
        ('WestDeck', (-2550, 0, -20), (300, 5600, 40)),
        ('EastDeck', (2550, 0, -20), (300, 5600, 40)),
    ):
        resize(S22 + label, xyz, size)

    pier_cells = []
    for strip, row in enumerate(PIER_ROWS):
        y = (row + .5) * CELL_SIZE - HALF_Y
        start = 0 if strip % 2 == 0 else 4
        for segment in range(4):
            col = start + segment * 2
            x = (col + 1) * CELL_SIZE - HALF_X
            resize(f'{S22}Pier_{PIER_ACTORS[segment]}_{PIER_ACTORS[strip]}', (x, y, -20), (800, 400, 40))
            pier_cells.extend((row * COLS + col, row * COLS + col + 1))
    recovery = actors[RECOVERY]
    structure.attach(recovery, offset(frame, (0, 0, -149)), planet)
    recovery.get_component_by_class(u.BoxComponent).set_box_extent(V(HALF_X, HALF_Y, 51))
    return pier_cells, [V(x, y, 0) for y in (-3080, 3080) for x in range(-2000, 2001, 400)]


def level_state(actors):
    records = {}
    for label, actor in actors.items():
        if not (label.startswith('MC_S22_') or label == 'MC_B3_ControlTerminal'):
            continue
        parent = actor.get_attach_parent_actor()
        meshes = []
        for part in actor.get_components_by_class(u.StaticMeshComponent):
            meshes.append((part.get_name(), part.static_mesh.get_path_name() if part.static_mesh else None,
                           str(part.get_collision_enabled()), str(part.get_collision_profile_name()),
                           tuple(part.get_material(i).get_path_name() if part.get_material(i) else None
                                 for i in range(part.get_num_materials()))))
        records[label] = (protected_state(actor), parent.get_path_name() if parent else None, sorted(meshes))
    planets = {str(a.get_planet_id()): structure.planet_signature(a) for a in actors.values()
               if isinstance(a, u.JTSPlanetAnchor) and str(a.get_planet_id()) in PLANET_IDS}
    assert set(planets) == set(PLANET_IDS)
    assert 'MC_B3_ControlTerminal' in records
    return records, planets


def verify(sub, actors, frame, pier_cells, check_traces):
    grid = actors[GRID]
    bridge = actors[BRIDGE]
    owned = [a for a in sub.get_all_level_actors() if TAG in map(str, a.tags)]
    counts = Counter(a.get_actor_label() for a in owned)
    assert len(counts) == 25 and set(counts.values()) == {1}, counts
    assert LEGACY_HAZARD not in actors
    assert list(grid.get_editor_property('pier_cells')) == pier_cells
    assert list(grid.get_editor_property('outlet_cells')) == list(OUTLETS)
    assert len(set(pier_cells)) == 32 and not set(pier_cells).intersection(OUTLETS)
    boxes = grid.get_components_by_class(u.BoxComponent)
    assert (grid.get_editor_property('cols'), grid.get_editor_property('rows')) == (COLS, ROWS)
    assert len(boxes) == CELLS, len(boxes)
    assert sum(box.get_collision_enabled() != u.CollisionEnabled.NO_COLLISION for box in boxes) == CELLS - len(pier_cells)
    error = max((frame.inverse_transform_location(grid.get_cell_center(index))
                 - V((index % COLS + .5) * CELL_SIZE - HALF_X,
                     (index // COLS + .5) * CELL_SIZE - HALF_Y, 0)).length() for index in range(CELLS))
    assert error < .02, error
    extent = bridge.deck_collision.get_scaled_box_extent()
    assert math.isclose(extent.x * 2, 250, abs_tol=.02) and math.isclose(extent.y * 2, 5700, abs_tol=.02), extent
    assert bridge.deck_collision.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
    assert str(bridge.get_editor_property('required_flag')) == 'Mars_B3_Restarted'
    floors = [a.get_actor_label() for a in actors['MC_B3_Zone'].get_editor_property('floor_actors')]
    assert len(floors) == len(set(floors)) and GRID in floors and BRIDGE in floors and LEGACY_FLOOR not in floors
    assert all(S22 + name in floors for name in ('EntryPlatform', 'EndPlatform', 'PoolBottom'))
    eel = actors['MC_B3_Icegills']
    assert eel.get_editor_property('enemy_count') == 5
    eel_class = eel.get_editor_property('enemy_class')
    assert eel_class.get_name() == 'BP_Mars_Icegill_C'
    tactics = u.get_default_object(eel_class).get_component_by_class(u.JTSCreatureTacticsComponent)
    assert tactics.get_editor_property('tactic') == u.JTSCreatureTactic.ICE_AMBUSH
    feeders = [a for a in owned if isinstance(a, u.JTSFeederDevice)]
    ladders = [a for a in owned if isinstance(a, u.JTSPoolLadder)]
    assert len(feeders) == 3 and len(ladders) == 16
    for actor in feeders + ladders:
        assert actor.get_editor_property('pool') == grid, actor.get_actor_label()
    if LEGACY_FLOOR in actors:
        assert all(c.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
                   for c in actors[LEGACY_FLOOR].get_components_by_class(u.StaticMeshComponent))

    assert structure.vec(actors[RECOVERY].get_component_by_class(u.BoxComponent).get_unscaled_box_extent()) == [2400, 2800, 51]
    traced = 0
    if check_traces:
        world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
        up = frame.rotation.get_axis_z()
        for index in range(CELLS):
            center = grid.get_cell_center(index)
            if index in pier_cells:
                continue
            # With ice and bridge excluded the entire footprint must open onto the real pool bottom.
            hit = u.SystemLibrary.line_trace_single(world, center + up * 18, center - up * 223,
                                                   u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [grid, bridge],
                                                   u.DrawDebugTrace.NONE, True)
            actual = hit.to_tuple()[9] if hit else None
            assert actual == actors[S22 + 'PoolBottom'], (index, actual.get_actor_label() if actual else None)
            traced += 1

    local = {a.get_actor_label(): (a.get_class().get_name(),
                                  structure.vec(frame.inverse_transform_location(a.get_actor_location())),
                                  structure.vec(a.get_actor_transform().rotation.euler()))
             for a in owned}
    config = dict(actors=local, piers=pier_cells, outlets=OUTLETS, floors=floors,
                  span=float(extent.y * 2), eel=structure.vec(frame.inverse_transform_location(eel.get_actor_location())),
                  feeder_cells={a.get_actor_label(): a.get_editor_property('bait_cell') for a in feeders})
    digest = hashlib.sha256(json.dumps(config, sort_keys=True).encode()).hexdigest()
    u.log(f'MARS_B3_VERIFY cells=168 ice=136 pier_cells=32 outlets={OUTLETS} feeders=3 ladders=16 '
          f'bridge_cm=250x5700 icegills=5 duplicates=0 floor_actors={len(floors)} '
          f'pool_bottom_traces={traced} alignment_error_cm={error:.6f} digest={digest}')
    return digest


def author():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_path_name().split('.')[0] != MAP:
        assert levels.load_level(MAP), MAP
    sub, actors, planet = structure.context()
    before = level_state(actors)
    frame, depth = pool_geometry(actors)
    piers, platforms = fit_pool(actors, planet, frame)
    previous = None
    if GRID in actors and actors[GRID].get_editor_property('cols') == COLS:
        previous = verify(sub, actors, frame, piers, False)
    if os.environ.get('MARS_B3_RECHECK') == '1':
        assert previous, 'Expected the previous serialized authoring pass'

    # The obsolete hazard controlled this slab. Leave its actor in place with its old physics and visual retired.
    old = actors.get(LEGACY_HAZARD)
    if old:
        affected = [a.get_actor_label() for a in old.get_editor_property('affected_floors') if a]
        assert set(affected) <= {LEGACY_FLOOR}, affected
        assert sub.destroy_actor(old), LEGACY_HAZARD
        del actors[LEGACY_HAZARD]
    if LEGACY_FLOOR in actors:
        for component in actors[LEGACY_FLOOR].get_components_by_class(u.StaticMeshComponent):
            component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            component.set_visibility(False, True)

    zone = actors['MC_B3_Zone']
    floors = [a for a in zone.get_editor_property('floor_actors') if a and a.get_actor_label() != LEGACY_FLOOR
              and TAG not in map(str, a.tags)]
    for actor in sub.get_all_level_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX) and TAG in map(str, actor.tags):
            assert label not in before[0] and sub.destroy_actor(actor), label
            actors.pop(label, None)

    classes = make_prototypes()
    sub, actors, planet = structure.context()

    def place(label, kind, xyz, yaw=0, **properties):
        actor = structure.spawn(sub, actors, planet, PREFIX + label, classes[kind], offset(frame, xyz, yaw), 'B3')
        actor.tags = list(actor.tags) + [TAG]
        setp(actor, **properties)
        return actor

    grid = place('IcePoolGrid', 'grid', (0, 0, 0), cols=COLS, rows=ROWS, pier_cells=piers, outlet_cells=list(OUTLETS),
                 pool_depth=depth, safe_platforms=platforms)
    place('Feeder_EntryWest', 'feeder', (-610, -3075, 53), pool=grid, bait_cell=4)
    place('Feeder_EntryEast', 'feeder', (610, -3075, 53), pool=grid, bait_cell=7)
    place('Feeder_CenterPier', 'feeder', (515, -1000, 53), pool=grid, bait_cell=69)
    bridge = place('Bridge', 'bridge', (0, 0, 0), span=5700, required_flag='Mars_B3_Restarted')
    for n, (x, y) in enumerate(zip((-1800, -600, 600, 1800), (-2200, -1000, 1000, 2200))):
        for name, lx, ly, yaw in (('West', -2345, y, 90), ('East', 2345, y, -90),
                                   ('Entry', x, -2745, 0), ('End', x, 2745, 180)):
            place(f'Ladder_{name}_{n + 1}', 'ladder', (lx, ly, -102), yaw, pool=grid)

    for end, y in (('Entry', -3190), ('End', 3175)):
        for label, x, item in (('Food', -1330, u.JTSWorldPickupItemType.FOOD),
                               ('Water', -1140, u.JTSWorldPickupItemType.WATER)):
            pickup = structure.spawn(sub, actors, planet, PREFIX + f'Supply_{end}_{label}', u.JTSWorldPickupActor,
                                     offset(frame, (x, y, 24)), 'B3')
            pickup.tags = list(pickup.tags) + [TAG]
            supply(pickup, item)

    setp(zone, floor_actors=floors + [grid, bridge])
    eel = actors['MC_B3_Icegills']
    assert isinstance(eel, u.JTSPlanetEnemySettlement)
    structure.attach(eel, offset(frame, (0, 0, 25)), planet)
    setp(eel, enemy_class=classes['eel'], enemy_count=5, spawn_radius=2220,
         minimum_spacing=450, maintain_population=False)
    after = level_state(actors)
    resized = {S22 + name for name in DECKS}
    changed = {name for name in before[0] if before[0][name] != after[0].get(name)}
    assert all(name in resized or name.startswith(S22 + 'Pier_') for name in changed), changed
    assert before[1] == after[1]
    digest = verify(sub, actors, frame, piers, True)
    if previous:
        assert digest == previous, (previous, digest)
        u.log(f'MARS_B3_IDEMPOTENT reload_and_rebuild={digest} duplicates=0')
    assert levels.save_current_level(), MAP
    u.log(f'MARS_B3_SAVED map={MAP} blueprints={len(classes)} protected_actors={len(before[0])} protected_planets={len(before[1])}')


if __name__ == '__main__':
    author()
