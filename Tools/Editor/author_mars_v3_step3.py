"""Author the BM battery equipment on saved Step 1/2 L_SpaceWorld. Run with PIE stopped."""
import math
import sys
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_mars_v3_step1 as design
from author_mars_b1_b2 import material, mesh_part, prototype
from author_mars_underground_flow import asset, save

V, R = u.Vector, u.Rotator
station, pose, setp = design.station, design.pose, design.setp
MVP = 'MC_MVP_BM_'
PREFIX = 'MC_V3_BM_'
TAG = 'MarsV3BMEquipment'
ISLAND = PREFIX + 'ControlIsland'
DECK_TOP = 113.
BUTTON_FORWARD = 26.
CARD_CENTERS = (33, 0, -33)
CARD_BUTTON_FORWARD = 22.
FRONT_READING_DISTANCE = 490.
BEZEL_WIDTH = 113.
HOPPERS = (
    (-2490, -2650, 0), (-2490, -1050, 0), (2490, -2340, 180),
    (2490, 2580, 180), (1480, -3440, 90), (1570, 3440, -90),
)


def make_headlight_beam():
    beam = material('V3BMHeadlightBeam', (.81, .90, 1.), .68, .15)
    setp(beam, blend_mode=u.BlendMode.BLEND_ADDITIVE, two_sided=True)
    graph = u.MaterialEditingLibrary
    def node(kind, x, **settings):
        return setp(graph.create_material_expression(beam, kind, x, -320), **settings)
    fade = (
        node(u.MaterialExpressionLocalPosition, -800),
        node(u.MaterialExpressionComponentMask, -640, r=False, g=False, b=True, a=False),
        node(u.MaterialExpressionMultiply, -480, const_b=.01),
        node(u.MaterialExpressionAdd, -320, const_b=.5),
        node(u.MaterialExpressionSaturate, -160),
        node(u.MaterialExpressionMultiply, 0, const_b=.34),
        node(u.MaterialExpressionDepthFade, 160, fade_distance_default=90.),
    )
    for source, target in zip(fade, fade[1:]):
        assert graph.connect_material_expressions(source, '', target, '')
    assert graph.connect_material_property(fade[-1], '', u.MaterialProperty.MP_OPACITY)
    graph.recompile_material(beam)
    return beam


def prototypes():
    cube, cylinder, cone = (asset('/Engine/BasicShapes/' + n) for n in ('Cube', 'Cylinder', 'Cone'))
    palette = {
        'Paint': ((.79, .19, .035), .11, None), 'Enamel': ((.70, .77, .77), .07, None),
        'Steel': ((.12, .18, .21), .04, None), 'Rubber': ((.025, .030, .032), .12, None),
        'Grip': ((1., .65, .04), .32, None), 'Lamp': ((.85, .94, 1.), 2.2, None),
        'Status': ((.12, .85, 1.), .9, None), 'Glass': ((.12, .42, .39), .43, .24),
        'Cell': ((.30, 1., .68), .65, None),
    }
    mats = {name: material('V3BM' + name, *values) for name, values in palette.items()}
    beam = make_headlight_beam()

    def part(name, mesh, mat, xyz, size, collision=False, rotation=None):
        return name, mesh, mats[mat], xyz, size, collision, rotation

    def configure_turner(obj):
        obj.interaction_bounds.set_box_extent(V(110, 112, 70))
        setp(obj, walk_behind=True, bidirectional=True, use_headlight=True, handle_offset=V(138, 0, 49),
             excavated_item=u.JTSItemId.VERMICAKE, excavation_spacing=900., travel_speed=105., soil_recovery_seconds=75.)
        setp(obj.headlight, intensity=64000., attenuation_radius=1060., outer_cone_angle=26.,
             inner_cone_angle=19., light_color=u.Color(234, 243, 255), volumetric_scattering_intensity=3.6)
        obj.headlight.set_relative_rotation(R(pitch=-18), False, False)
        mesh_part(obj.headlight_beam, cone, beam, (340, 0, 0), (365, 365, 680), False, R(pitch=90))
        setp(obj.headlight_beam, cast_shadow=False, affect_distance_field_lighting=False)

    turner_parts = [
        part('Chassis', cube, 'Steel', (0, 0, -9), (145, 188, 30)),
        part('OrangeCowling', cube, 'Paint', (0, 0, 24), (135, 173, 53)),
        part('Motor', cube, 'Steel', (0, 0, 50), (88, 98, 32)),
        part('Drum', cylinder, 'Steel', (0, 0, -34), (73, 73, 153), rotation=R(roll=90)),
        *(part(f'DrumPaddle{i}', cube, 'Enamel', (25 * math.cos(a), 0, -34 + 25 * math.sin(a)),
               (15, 155, 13), rotation=R(pitch=-math.degrees(a)))
          for i, a in enumerate(math.tau * j / 7 for j in range(7))),
    ]
    for index, sign in enumerate((-1, 1)):
        y = sign * 88
        turner_parts += [
            part(f'Wheel{index}', cylinder, 'Rubber', (0, y, -37), (79, 79, 40), rotation=R(roll=90)),
            part(f'WheelHub{index}', cylinder, 'Enamel', (0, sign * 109, -37), (39, 39, 5), rotation=R(roll=90)),
        ]
        for j, side in enumerate((-1, 1)):
            y = side * 49
            turner_parts += [
                part(f'Arm{index}{j}', cube, 'Steel', (sign * 97, y, 35), (94, 8, 9), rotation=R(pitch=sign * 19)),
                part(f'Grip{index}{j}', cylinder, 'Grip', (sign * 139, y * .76, 50), (15, 15, 47), rotation=R(roll=90)),
                part(f'Pod{index}{j}', cube, 'Steel', (sign * 68, side * 71, 43), (25, 30, 23)),
                part(f'Lens{index}{j}', cube, 'Lamp', (sign * 82, side * 71, 43), (4, 22, 14)),
            ]

    def configure_hopper(obj):
        mesh_part(obj.mesh, cube, mats['Enamel'], (0, 0, 37), (78, 72, 74), True)
        setp(obj, intake_radius=200.)

    hopper_parts = [
        part('Plinth', cube, 'Steel', (0, 0, 8), (91, 86, 16), True),
        part('IntakeThroat', cube, 'Rubber', (0, 0, 75), (52, 54, 6)),
        part('FrontServicePanel', cube, 'Steel', (39, 0, 52), (4, 55, 31)),
        part('StatusLED', cube, 'Status', (42, 0, 62), (3, 31, 4)),
    ]
    for i, sign in enumerate((-1, 1)):
        hopper_parts += [
            part(f'EndFlare{i}', cube, 'Enamel', (sign * 37, 0, 101), (8, 77, 54), True, R(pitch=-sign * 27)),
            part(f'SideFlare{i}', cube, 'Enamel', (0, sign * 34, 100), (98, 8, 55), True, R(roll=sign * 23)),
            part(f'EndRim{i}', cube, 'Paint', (sign * 50, 0, 128), (10, 90, 8)),
            part(f'SideRim{i}', cube, 'Paint', (0, sign * 41, 128), (100, 8, 8)),
        ]

    # Each face points out into an aisle. The forward face has two additional angled display wings.
    main_panels = ((101, 0, 157, 0), (-101, 0, 157, 180), (0, -115, 157, -90), (0, 115, 157, 90))
    wings = ((105, 122, 157, 16), (105, -122, 157, -16))
    scale = .126
    wing_sine, wing_cosine = math.sin(math.radians(16)), math.cos(math.radians(16))
    wing_depth = 8 * math.cos(math.radians(9)) + 61 * math.sin(math.radians(9))
    bezel_gap = 122 - BEZEL_WIDTH * (1 + wing_cosine) / 2 - (4 + wing_depth / 2) * wing_sine
    assert 5. <= bezel_gap <= 8., bezel_gap
    u.log(f'MARS_V3_STEP3_BEZEL_GAP cm={bezel_gap:.2f}')

    def configure_island(obj):
        for comp, (x, y, z, yaw) in zip([*obj.main_screens, obj.upgrade_screen, obj.stats_screen], (*main_panels, *wings)):
            comp.set_relative_location(V(x, y, z), False, False)
            comp.set_relative_rotation(R(pitch=9, yaw=yaw), False, False)
            comp.set_relative_scale3d(V(scale, scale, scale))

    island_parts = [
        part('Footing', cube, 'Steel', (0, 0, 10), (254, 308, 20), True),
        part('FootingOrange', cube, 'Paint', (0, 0, 23), (245, 298, 10)),
        part('IslandChassis', cube, 'Enamel', (0, 0, 62), (168, 148, 72), True),
        part('ColumnPedestal', cylinder, 'Steel', (0, 0, 124), (118, 118, 65), True),
        part('ReactorCell', cylinder, 'Cell', (0, 0, 207), (37, 37, 83)),
        part('ReactorCap', cylinder, 'Steel', (0, 0, 253), (114, 114, 14)),
        part('ReactorCapTrim', cylinder, 'Paint', (0, 0, 260), (115.5, 115.5, 4)),
        part('FrontWingBase', cube, 'Paint', (94, 0, 106), (126, 356, 14)),
        part('WingSupportL', cube, 'Steel', (92, 139, 65), (38, 22, 70)),
        part('WingSupportR', cube, 'Steel', (92, -139, 65), (38, 22, 70)),
    ]
    for i, (x, y, _, yaw) in enumerate(main_panels[1:], 1):
        forward_x, forward_y = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        island_parts += [
            part(f'SideDeck{i}', cube, 'Paint', (x + forward_x * 5, y + forward_y * 5, 106),
                 (70, 56 if i > 1 else 117, 14), rotation=R(yaw=yaw)),
            part(f'SideDeckSupport{i}', cube, 'Steel', (x, y, 65), (38, 36, 70), rotation=R(yaw=yaw)),
        ]
    for i, a in enumerate(math.tau * j / 8 for j in range(8)):
        x, y = math.cos(a), math.sin(a)
        island_parts += [
            part(f'GlassFace{i}', cube, 'Glass', (x * 52, y * 52, 208), (2, 45, 83), rotation=R(yaw=math.degrees(a))),
            part(f'ColumnRib{i}', cube, 'Steel', (x * 52 - y * 22, y * 52 + x * 22, 208), (6, 5, 86), rotation=R(yaw=math.degrees(a))),
        ]
    for i, (x, y, z, yaw) in enumerate((*main_panels, *wings)):
        front = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0)
        xyz = (x - front.x * 4, y - front.y * 4, z - 1)
        island_parts += [
            part(f'DisplayBezel{i}', cube, 'Paint', xyz, (8, BEZEL_WIDTH, 61), rotation=R(pitch=9, yaw=yaw)),
            part(f'DisplayStand{i}', cube, 'Steel', (xyz[0] - 5 * front.x, xyz[1] - 5 * front.y, 123),
                 (16, 19, 24), rotation=R(yaw=yaw)),
        ]

    def configure_button(color):
        def configure(obj):
            mesh_part(obj.mesh, cylinder, mats[color], (0, 0, 14), (15, 15, 6), True, R(pitch=10))
        return configure

    pedestal = [
        part('PedestalFoot', cylinder, 'Rubber', (0, 0, 3), (22, 22, 6), True),
        part('PedestalHousing', cylinder, 'Steel', (0, 0, 8), (19, 19, 10), True),
    ]
    recipes = {
        'turner': ('V3BM_DualTurner', u.JTSWindrowTurner, configure_turner, turner_parts),
        'hopper': ('V3BM_AutoIntake', u.JTSBMIntakeHopper, configure_hopper, hopper_parts),
        'island': ('V3BM_ControlIsland', u.JTSBMControlIsland, configure_island, island_parts),
        'power': ('V3BM_PowerButton', u.JTSBMPanelButton, configure_button('Cell'), pedestal),
        'choice': ('V3BM_UpgradeButton', u.JTSBMPanelButton, configure_button('Grip'), pedestal),
    }
    blueprints = {key: prototype(*recipe) for key, recipe in recipes.items()}
    for obj in [beam, *mats.values(), *blueprints.values()]:
        save(obj)

    def apply_instance(key, actor):
        # Blueprint template updates can leave serialized transforms on existing placed actors.
        _, _, configure, parts = recipes[key]
        configure(actor)
        meshes = {c.get_name(): c for c in actor.get_components_by_class(u.StaticMeshComponent)}
        for name, mesh, mat, location, size, collision, rotation in parts:
            mesh_part(meshes[name], mesh, mat, location, size, collision, rotation)

    return {k: bp.generated_class() for k, bp in blueprints.items()}, main_panels, wings, apply_instance


def run():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert not editor.get_game_world(), 'Stop PIE before authoring'
    if not editor.get_editor_world() or editor.get_editor_world().get_name() != 'L_SpaceWorld':
        assert levels.load_level(design.MAP)
    sub, actors, planet = station.context()
    assert sum(design.MAIN_LIGHT_TAG in map(str, a.tags) for a in actors.values()) == 48
    signature = station.planet_signature(planet)
    room = design.room_frame(actors, 'BM')
    protected_labels = ('MC_BM_ControlTerminal', 'MC_BM_SurfaceShortcut', 'MC_BM_Shortcut',
                        PREFIX + 'SealedBreachWall', 'MC_BM_Worms')
    protected = {label: actors[label].get_actor_transform() for label in protected_labels}
    worms = actors['MC_BM_Worms']
    reduction = worms.get_editor_property('reduction_flag')
    assert str(reduction) == 'Mars_B4_Restarted'
    classes, main, wings, apply_instance = prototypes()
    sub, actors, planet = station.context()
    obsolete = tuple(MVP + suffix for suffix in ('Hopper_', 'Mouth_', 'Screener_', 'Cable', 'FuelCellGlow',
        'FeedTray', 'BioFuelCell', 'FuelSample_', 'DemoVermicake', 'DemoFurrow'))
    obsolete += ('MC_B4_BioFuelCell', 'MC_MVP_B4_Hopper_')
    retired = {k: a for k, a in actors.items() if k.startswith(obsolete)}
    for i in range(1, 7):
        label = f'{MVP}Turner_{i:02}'
        if actors[label].get_class() != classes['turner']:
            retired[label] = actors[label]
    controller = actors['MC_Power']
    setp(controller, powered_actors=[a for a in controller.get_editor_property('powered_actors') if a and a not in retired.values()])
    for label, a in retired.items():
        assert sub.destroy_actor(a), label
        del actors[label]

    def spawn(label, key, basis, xyz, yaw=0):
        actor = station.spawn(sub, actors, planet, label, classes[key], pose(basis, xyz, yaw), 'V3/BM')
        apply_instance(key, actor)
        if TAG not in map(str, actor.tags):
            actor.tags = [*actor.tags, TAG]
        return actor

    island = spawn(ISLAND, 'island', room, (0, 0, 0), -90)
    basis = island.get_actor_transform()
    buttons = []
    for i, (x, y, _, yaw) in enumerate(main):
        delta = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0) * BUTTON_FORWARD
        button = spawn(PREFIX + f'PowerButton_{i + 1}', 'power', basis, (x + delta.x, y + delta.y, DECK_TOP), yaw)
        setp(button, island=island, choice_index=-1)
        buttons.append(button)
    x, y, _, yaw = wings[0]
    yaw_rad = math.radians(yaw)
    for i, side in enumerate(CARD_CENTERS):
        # Line up each button with its card from the main console's front approach.
        card_x, card_y = x - side * math.sin(yaw_rad), y + side * math.cos(yaw_rad)
        button_y = card_y * (1. - CARD_BUTTON_FORWARD / FRONT_READING_DISTANCE)
        button = spawn(PREFIX + f'UpgradeButton_{i + 1}', 'choice', basis,
                       (card_x + CARD_BUTTON_FORWARD, button_y, DECK_TOP), yaw)
        setp(button, island=island, choice_index=i)
        buttons.append(button)

    for i, (x, y, yaw) in enumerate(HOPPERS, 1):
        spawn(PREFIX + f'Intake_{i:02}', 'hopper', room, (x, y, 0), yaw)

    for i, x in enumerate((-475, 475, -1230, 1230, -2050, 2050), 1):
        bed = actors[f'{MVP}Bed_{i:02}']
        loc = room.transform_location(V(x, 0, 0))
        bed.set_actor_location(loc, False, False)
        y = -2310 if i % 2 else 2310
        yaw = 90 if i % 2 else -90
        turner = spawn(f'{MVP}Turner_{i:02}', 'turner', room, (x, y, 78), yaw)
        setp(turner, bed=bed, terminal=None, initial_progress=0., initially_reverse=False, travel_length=4620.)
        assert turner.get_editor_property('bidirectional') and turner.get_editor_property('excavated_item') == u.JTSItemId.VERMICAKE

    assert worms.get_editor_property('reduction_flag') == reduction
    assert all(design.same_pose(actors[k].get_actor_transform(), t) for k, t in protected.items())
    assert not any(k.startswith(obsolete) for k in actors)
    for button in buttons:
        foot = next(c for c in button.get_components_by_class(u.StaticMeshComponent) if c.get_name() == 'PedestalFoot')
        floor = basis.inverse_transform_location(foot.get_world_location()).z - foot.get_editor_property('relative_scale3d').z * 50.
        assert math.isclose(floor, DECK_TOP, abs_tol=.01), (button.get_actor_label(), floor)
        assert math.isclose(basis.inverse_transform_location(button.mesh.get_world_location()).z, DECK_TOP + 14., abs_tol=.01)
    assert math.isclose(basis.inverse_transform_location(island.stats_screen.get_world_location()).y, wings[1][1], abs_tol=.01)
    assert_clear_approaches(editor.get_editor_world(), basis)
    assert station.planet_signature(planet) == signature, 'planet_signature changed'
    assert levels.save_current_level()
    u.log('MARS_V3_STEP3_AUTHORED planet_signature_unchanged=True turners=6 hoppers=6 buttons=7 cables=0')


def assert_clear_approaches(world, basis):
    # Sample a standing player's width and torso height along the four approaches
    # and both lanes wrapping around the island in the room's radial frame.
    routes = [((650, 0), (180, 0)), ((-650, 0), (-180, 0)),
              ((0, 263), (0, 201)), ((0, -263), (0, -201)),
              ((-710, 215), (710, 215)), ((-710, -215), (710, -215))]
    for (ax, ay), (bx, by) in routes:
        across = V(0, 1, 0) if ax != bx else V(1, 0, 0)
        for side in (-39, 0, 39):
            for height in (72, 137):
                start, end = (basis.transform_location(V(x, y, height) + across * side)
                              for x, y in ((ax, ay), (bx, by)))
                hit = u.SystemLibrary.line_trace_single(world, start, end, u.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                        True, [], u.DrawDebugTrace.NONE, False)
                assert not hit, (ax, ay, bx, by, side, height, hit.to_tuple()[9].get_actor_label())


if __name__ == '__main__':
    run()
