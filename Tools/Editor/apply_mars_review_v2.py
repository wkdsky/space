"""Apply the Mars base review to the authored SpaceWorld map."""
import math
from pathlib import Path
import sys

import unreal as u

ROOT = Path(u.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'Tools/Editor'))
import author_mars_b1_b2 as workshop
import rebuild_mars_surface_lift as lift
import rebuild_mars_station_structure as structure
from refine_mars_access_round2 import MeshParts, configure_lab_latch

V = u.Vector
setp = structure.setp
B4_ASSETS = '/Game/Space/Environment/MarsSystem/Chapter/Refined/SoilFactory'
B4_TURNER_SPEED = 510.
MESH_EXPORT = ROOT / 'Saved/MarsReviewV3Meshes'


def apply_lift(level, actors, mesh_export=MESH_EXPORT):
    lift.import_meshes(('Headhouse', 'T3_HubPortal', 'LeafLeft', 'LeafRight',
                        'Console', 'ConsoleUp', 'COPButton'), mesh_export)
    elevator = actors['MC_CentralElevator']
    frame = elevator.get_actor_transform()
    top = elevator.get_editor_property('upper_offset').z
    elevator.modify()
    lift.configure_doors(elevator, lift.configure_cabin(elevator), top)
    lift.configure_buttons(level, actors, elevator, frame, top)


def clean_b1_platforms(sub, actors):
    removed = workshop.remove_retired_workshop_pipes(sub, actors)
    for index in (2, 4, 6):
        sac = actors[f'MC_MVP_B1_PlatformSac_{index:02}']
        if sac.get_editor_property('blast_damage') != workshop.PLATFORM_SAC_BLAST_DAMAGE:
            sac.modify()
            setp(sac, blast_damage=workshop.PLATFORM_SAC_BLAST_DAMAGE)
    return removed


def apply_b1(sub, actors, planet):
    prefix = 'MC_MVP_B1_'
    for label, actor in list(actors.items()):
        if label.startswith(tuple(prefix + p for p in ('Parkour_', 'ParkourTrim_', 'PlatformSac_', 'SacRoot_'))):
            assert sub.destroy_actor(actor), label
            actors.pop(label)
        elif label.startswith(prefix + 'FogBand_'):
            actor.modify()
            actor.visual.set_static_mesh(None)
    cloud = lift.asset(workshop.REF + 'BP_Mars_SporeFogCloud')
    cloud.modify()
    u.get_default_object(cloud.generated_class()).visual.set_static_mesh(None)
    lift.save(cloud)
    keys = ('Frame', 'Press', 'Tray', 'Sac')
    room = workshop.Wing('B1', sub, actors, planet, {'Cube': lift.asset('/Engine/BasicShapes/Cube')},
                         {k: lift.asset(workshop.REF + 'M_Mars_Bio_' + k) for k in keys})
    sac_class = lift.asset(workshop.REF + 'BP_Mars_SporeSac').generated_class()
    workshop.workshop_platforms(room, sac_class)
    clean_b1_platforms(sub, actors)


def b4_frame(actors):
    floor = actors['MC_S22_B4_Floor']
    xf = floor.get_actor_transform()
    mesh = floor.static_mesh_component.static_mesh.get_bounding_box()
    return u.Transform(location=xf.transform_location(V(0, 0, mesh.max.z)),
                       rotation=xf.rotation.rotator(), scale=V(1, 1, 1))


def make_vermicake():
    root = '/Game/Space/Data/Items'
    name = 'DA_Item_Vermicake'
    item = u.load_asset(root + '/' + name) if u.EditorAssetLibrary.does_asset_exist(root + '/' + name) else None
    if not item:
        factory = setp(u.DataAssetFactory(), data_asset_class=u.JTSItemDefinition)
        item = u.AssetToolsHelpers.get_asset_tools().create_asset(name, root, u.JTSItemDefinition, factory)
    mesh = lift.asset(B4_ASSETS + '/SM_CSL_Vermicake')
    current = setp(item.get_editor_property('held_presentation'), override_prototype_profile=True,
                   mesh=mesh, mesh_scale=1.0, grip_transform=u.Transform(location=V(0, 0, 14)))
    setp(item, item_id=u.JTSItemId.VERMICAKE, display_name='蚓珀块', description='投进生物电堆的腐殖质团块。',
         primary_category=u.JTSItemCategory.UTILITY,
         capability_mask=u.JTSItemCapability.HOLDABLE.value | u.JTSItemCapability.STACKABLE_RESOURCE.value,
         max_stack_size=8, combat_damage=0.,
         world_pickup_mesh=mesh, world_pickup_width=36., held_presentation=current,
         accent_color=u.LinearColor(.62, .28, .061, 1))
    lift.save(item)
    configure_vermicake_discovery(item)


def configure_vermicake_discovery(item=None):
    item = item or lift.asset('/Game/Space/Data/Items/DA_Item_Vermicake')
    catalog = lift.asset('/Game/Space/Ships/Analysis/DA_AnalysisCatalog')
    entries = list(catalog.get_editor_property('entries'))
    matching = [entry for entry in entries if entry.get_editor_property('item_id') == u.JTSItemId.VERMICAKE]
    if not matching:
        entry = setp(u.JTSAnalysisEntry(), item_id=u.JTSItemId.VERMICAKE, name=item.display_name,
                     description=item.description, sample_mesh=item.world_pickup_mesh)
        entries.append(entry)
        matching.append(entry)
    elif all(not entry.get_editor_property('initially_known') for entry in matching):
        return
    for entry in matching:
        entry.set_editor_property('initially_known', False)
    catalog.modify()
    catalog.set_editor_property('entries', entries)
    lift.save(catalog)


def configure_hand_scanner():
    item = lift.asset('/Game/Space/Data/Items/DA_Item_PortableCommunicator')
    projection = lift.asset('/Game/Space/Ships/Analysis/Materials/M_ShipScanner_Projection')
    # The mesh's screen faces +X. The emitter row sits on the rear shell, across Y.
    item.modify()
    item.set_editor_property('hand_scan_projection_material', projection)
    item.set_editor_property('hand_scan_emitter_transform', u.Transform(
        location=V(-3.7, 0, 25.5), rotation=u.Rotator(yaw=180)))
    item.set_editor_property('hand_scan_emitter_half_width', 7.1)
    lift.save(item)


def clean_b4_bed_layout(sub, actors):
    retired_props = {'MC_R_B4_Desk', 'MC_R_B4_Storage', 'MC_R_Supervisor_Desk4',
                     'MC_R_Sign_B4_Header', 'Sign_B4_Header'}
    retired_prefixes = ('MC_R_B4_Machine_', 'MC_R_B4_Pipe_')
    labels = sorted(label for label in actors if label in retired_props or label.startswith(retired_prefixes))
    for label in labels:
        assert sub.destroy_actor(actors[label]), label
        del actors[label]
    return labels


def clear_b4_travel_lanes(actors):
    frame = b4_frame(actors)
    moved = []
    column_rows = (
        (-1200, -2580, (-1800, -800, 200, 1200)),
        (0, -2580, (-1380, -380, 620, 1620)),
        (1200, 2580, (-1800, -800, 440, 1200)),
    )
    for row_x, x, wall_y in column_rows:
        for row_y, y in zip((-1800, -800, 200, 1200), wall_y):
            label = f'MC_S22_B4_Column_{row_x}_{row_y}'
            column = actors[label]
            height = frame.inverse_transform_location(column.get_actor_location()).z
            column.modify()
            column.set_actor_location(frame.transform_location(V(x, y, height)), False, False)
            moved.append(label)

    # Keep the mining nodes in the entry-side alcove, clear of the beds and cross-aisle.
    spawner = actors['MC_Resource_B4']
    spawner.modify()
    spawner.set_actor_location_and_rotation(frame.transform_location(V(-1840, -3180, 1)),
                                           frame.rotation.rotator(), False, False)
    setp(spawner, radius=350., resource_density=18.4)
    return moved


def apply_b4(sub, actors, planet):
    lift.PALETTE['VermicakeSoil'] = ((.15, .062, .025), .14, .88, 0)
    lift.import_meshes(('B4FuelCell', 'Vermicake'), MESH_EXPORT, B4_ASSETS)
    make_vermicake()
    frame = b4_frame(actors)
    prefix = 'MC_MVP_B4_'
    cube = lift.asset('/Engine/BasicShapes/Cube')
    cylinder = lift.asset('/Engine/BasicShapes/Cylinder')
    dark = lift.material('Graphite')
    amber = lift.material('Hazard')
    concrete = lift.asset(workshop.REF + 'M_Mars_Bio_B4Concrete')
    soil = lift.material('VermicakeSoil')
    zone = actors['MC_B4_Zone']
    floors = [a for a in zone.get_editor_property('floor_actors') if a and not a.get_actor_label().startswith(prefix)]
    clean_b4_bed_layout(sub, actors)
    clear_b4_travel_lanes(actors)
    terminal = actors['MC_B4_ControlTerminal']
    terminal.modify()
    setp(terminal, read_seconds=58., external_power_required_prompt='辅助生物电源不足 · 请向电堆投料')
    terminal_local = frame.inverse_transform_location(terminal.get_actor_location())
    toward_control = 1 if terminal_local.y > 0 else -1
    setp(actors['MC_B4_Worms'], reduction_flag='Mars_B4_Restarted')

    def pose(pos, yaw=0):
        return workshop.offset(frame, pos, yaw)

    def move(label, pos, yaw=0):
        actor = actors[prefix + label]
        actor.modify()
        structure.attach(actor, pose(pos, yaw), planet)
        return actor

    def block(label, pos, size, mat, collision=False, yaw=0, primitive=cube):
        tr = pose(pos, yaw)
        tr.scale3d = V(*(n / 100 for n in size))
        return structure.mesh_actor(sub, actors, planet, prefix + label, primitive, tr, mat, collision, 'B4')

    def pickup(label, pos, yaw):
        actor = structure.spawn(sub, actors, planet, prefix + label, u.JTSWorldPickupActor, pose(pos, yaw), 'B4')
        actor.modify()
        actor.initialize_item(u.JTSWorldPickupItemType.VERMICAKE)
        return actor

    # Six beds span 47.3 m with five aligned 1.9 m concrete paths.
    columns = [-2050, -1230, -410, 410, 1230, 2050]
    index_order = (2, 3, 1, 4, 0, 5)
    for bed_index, x_index in enumerate(index_order, 1):
        x = columns[x_index]
        suffix = f'{bed_index:02}'
        bed = move('Bed_' + suffix, (x, 0, 0), 90)
        bed.bounds.set_box_extent(V(2500, 315, 140))
        bed.soil_mesh.set_relative_scale3d(V(50, 6.3, .20))
        floors.append(bed)
        direction = toward_control if bed_index % 2 else -toward_control
        turner = move('Turner_' + suffix, (x, -2310 * direction, 78), 90 * direction)
        setp(turner, bed=bed, terminal=None, walk_behind=True, travel_speed=B4_TURNER_SPEED, travel_length=4620.,
             initial_progress=0., initially_reverse=False, excavated_item=u.JTSItemId.VERMICAKE,
             excavation_spacing=480., handle_offset=V(-126, 0, 29))
        parts = MeshParts(turner)
        for side, word in ((-1, 'Left'), (1, 'Right')):
            parts.add('PushRail' + word, turner.root_component, (-95, side * 45, 8),
                      (109, 10, 10), dark)
            parts.add('Grip' + word, turner.root_component, (-145, side * 45, 29),
                      (29, 21, 20), amber, solid=True)
        for pair, y in ((1, 1025), (2, -1230)):
            move(f'Mouth_{pair}_{suffix}', (x + (100 if pair == 1 else -120), y, 10))
    for index in range(5):
        x = (columns[index] + columns[index + 1]) / 2
        floors.append(block(f'Concrete_{index + 1}', (x, 0, -1), (190, 5000, 6), concrete, True))
    for name, y in (('West', -2600), ('East', 2600)):
        floors.append(block('Aisle_' + name, (0, y, -1), (5330, 196, 6), concrete, True))
    setp(zone, floor_actors=floors)

    start = columns[index_order[0]]
    for offset in (-35, 35):
        block('DemoFurrow' + str(offset), (start + offset, -2190 * toward_control, 8),
              (20, 52, 12), soil)
    pickup('DemoVermicake', (start + 165, -2150 * toward_control, 12), 24)

    cell_pos = V(620, 2950 * toward_control, 2)
    cell = structure.spawn(sub, actors, planet, prefix + 'BioFuelCell', u.JTSBioFuelCell,
                           pose(cell_pos.to_tuple(), -90 * toward_control), 'B4')
    cell.modify()
    cell.mesh.set_static_mesh(lift.asset(B4_ASSETS + '/SM_CSL_B4FuelCell'))
    cell.mesh.set_collision_enabled(u.CollisionEnabled.QUERY_ONLY)
    cell.mesh.set_collision_response_to_all_channels(u.CollisionResponseType.ECR_IGNORE)
    tank = MeshParts(cell).add('TankInteraction', cell.mesh, (0, 0, 115), (164, 161, 225), dark, solid=True)
    tank.set_visibility(False, False)
    vents = []
    light = structure.spawn(sub, actors, planet, prefix + 'FuelCellGlow', u.PointLight,
                            pose((cell_pos.x, cell_pos.y - 105 * toward_control, 145)), 'B4')
    light.point_light_component.set_mobility(u.ComponentMobility.MOVABLE)
    light.point_light_component.set_intensity(1400.)
    light.point_light_component.set_attenuation_radius(460.)
    light.point_light_component.set_light_color(u.LinearColor(.19, 1, .59, 1))
    light.point_light_component.set_cast_shadows(False)
    vents.append(light)
    for i, (dx, dy, yaw) in enumerate(((-92, -116, 40), (-153, -143, 145), (-37, -133, -18)), 1):
        pickup(f'FuelSample_{i}', (cell_pos.x + dx, cell_pos.y + dy * toward_control, 3), yaw)
    block('FeedTray', (cell_pos.x - 175, cell_pos.y - 101 * toward_control, 14), (39, 45, 29),
          amber, yaw=-32, primitive=cylinder)

    route = (V(cell_pos.x, cell_pos.y + 92 * toward_control, 10),
             V(cell_pos.x + 265, cell_pos.y + 100 * toward_control, 10),
             V(cell_pos.x + 265, (abs(terminal_local.y) - 145) * toward_control, 25),
             V(terminal_local.x, (abs(terminal_local.y) - 145) * toward_control, terminal_local.z - 54),
             V(terminal_local.x, terminal_local.y, terminal_local.z - 45))
    for index, (a, b) in enumerate(zip(route, route[1:]), 1):
        delta = b - a
        rotation = u.MathLibrary.make_rot_from_x(delta).quaternion()
        for lateral in (-8, 8):
            tr = u.Transform(location=frame.transform_location((a + b) * .5 + V(lateral, 0, 0)),
                             rotation=(frame.rotation * rotation).rotator(),
                             scale=V(delta.length() / 100. + .06, .12, .11))
            structure.mesh_actor(sub, actors, planet, prefix + f'Cable_{index}_{lateral}',
                                 cube, tr, dark, False, 'B4')
        for i in range(max(1, int(delta.length() / 180))):
            marker = a + delta * ((i + .5) / max(1, int(delta.length() / 180))) + V(0, 0, 8)
            vents.append(block(f'CablePower_{index}_{i}', marker.to_tuple(), (14, 18, 4), lift.material('Cyan')))
    for marker in vents:
        marker.set_actor_hidden_in_game(True)
    setp(cell, terminal=terminal, feedstock=u.JTSItemId.VERMICAKE, powered_indicators=vents,
         stable_power_flag='Mars_B4_Restarted', seconds_per_item=9., maximum_reserve=84.)
    u.log('MARS_REVIEW_V2_B4 beds=6 widths_cm=630 aisles_cm=190 feedstock_samples=4')


def apply():
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert not editor.get_game_world(), 'Stop PIE before level authoring'
    if editor.get_editor_world().get_path_name().split('.')[0] != lift.MAP:
        assert level.load_level(lift.MAP)
    _, sub, actors, planet = lift.context()
    apply_lift(sub, actors)
    for wing in ('B1', 'B2', 'B3', 'B4'):
        configure_lab_latch(actors[f'MC_{wing}_LabAccess'], wing)
    apply_b1(sub, actors, planet)
    apply_b4(sub, actors, planet)
    configure_hand_scanner()
    assert level.save_current_level(), lift.MAP
    u.log('MARS_REVIEW_V2_SAVED')


if __name__ == '__main__':
    apply()
