"""Run in Unreal's Python console with L_SpaceWorld open after the Stage R3 authoring pass."""
import math
from pathlib import Path
import sys

import unreal as u

sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / 'Tools/Editor'))
import rebuild_mars_station_structure as structure
import rebuild_mars_v3_underground as underground
import author_mars_underground_flow as flow

V = u.Vector
MAP = '/Game/Space/Maps/L_SpaceWorld'
REF = '/Game/Space/Environment/MarsSystem/Chapter/'
STAGE = REF + 'Refined/StageR2/'
WINGS = ('B1', 'B2', 'B3', 'B4')
CAMERA = u.CollisionChannel.ECC_CAMERA
setp = structure.setp


def asset(path):
    obj = u.load_asset(path)
    assert obj, path
    return obj


def clear_glass():
    name = 'M_MarsR2_LiftClearGlass'
    path = STAGE + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        return asset(path)
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, STAGE.rstrip('/'), u.Material, u.MaterialFactoryNew())
    setp(mat, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, shading_model=u.MaterialShadingModel.MSM_UNLIT)
    editor = u.MaterialEditingLibrary
    tint = setp(editor.create_material_expression(mat, u.MaterialExpressionConstant3Vector, -360, 0),
                constant=u.LinearColor(.20, .30, .33, 1))
    edge = setp(editor.create_material_expression(mat, u.MaterialExpressionFresnel, -360, 170),
                exponent=4.0, base_reflect_fraction=.045)
    strength = setp(editor.create_material_expression(mat, u.MaterialExpressionMultiply, -110, 170), const_b=.32)
    editor.connect_material_expressions(edge, '', strength, 'A')
    editor.connect_material_property(strength, '', u.MaterialProperty.MP_OPACITY)
    editor.connect_material_property(tint, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    editor.recompile_material(mat)
    assert u.EditorAssetLibrary.save_loaded_asset(mat, False)
    return mat


class MeshParts:
    """Add saved instance components under a specific door leaf, cabin or button."""
    def __init__(self, actor):
        self.actor = actor
        self.system = u.get_engine_subsystem(u.SubobjectDataSubsystem)
        self.lib = u.SubobjectDataBlueprintFunctionLibrary
        self.parts = {c.get_name(): c for c in actor.get_components_by_class(u.SceneComponent)}

    def add(self, name, parent, pos, size, mat, *, mesh=None, yaw=0, roll=0, solid=False):
        c = self.parts.get(name)
        if c is None:
            handles = self.system.k2_gather_subobject_data_for_instance(self.actor)
            parent_handle = next(h for h in handles if self.lib.get_associated_object(self.lib.get_data(h)) == parent)
            handle, reason = self.system.add_new_subobject(u.AddNewSubobjectParams(
                parent_handle=parent_handle, new_class=u.StaticMeshComponent))
            assert self.lib.is_handle_valid(handle), (name, reason)
            assert self.system.rename_subobject(handle, name), name
            c = self.lib.get_associated_object(self.lib.get_data(handle))
            self.parts[name] = c
        c.set_mobility(u.ComponentMobility.MOVABLE)
        c.set_static_mesh(mesh or asset('/Engine/BasicShapes/Cube'))
        c.set_relative_location(V(*pos), False, False)
        c.set_relative_rotation(u.Rotator(yaw=yaw, roll=roll), False, False)
        c.set_relative_scale3d(V(*(n / 100 for n in size)))
        c.set_material(0, mat)
        c.set_collision_profile_name('BlockAllDynamic' if solid else 'NoCollision')
        c.set_cast_shadow(solid)
        return c


def guide_light(sub, actors, planet, label, frame, pos, intensity, radius, color):
    actor = structure.spawn(sub, actors, planet, label, u.PointLight, underground.pose(frame, pos), 'Access')
    light = actor.point_light_component
    light.set_mobility(u.ComponentMobility.MOVABLE)
    light.set_intensity(intensity)
    light.set_attenuation_radius(radius)
    light.set_light_color(u.LinearColor(*color, 1))
    light.set_cast_shadows(False)
    return actor


def guides(sub, actors, planet, hub, mats):
    for wing, (x, y, _) in underground.WINGS.items():
        frame = underground.pose(hub, (0, 0, 0), math.degrees(math.atan2(y, x)))
        for side in (-1, 1):
            label = f'MC_Access_Hub_{wing}_Guide_{side}'
            structure.mesh_actor(sub, actors, planet, label, asset('/Engine/BasicShapes/Cube'),
                                 underground.pose(frame, (789, side * 227, 4), scale=V(2.17, .08, .035)),
                                 mats['guide'], False, 'Access')
        guide_light(sub, actors, planet, f'MC_Access_Hub_{wing}_Bounce', frame, (670, 0, 307), 680, 630, (.74, .80, .80))


def security_door(door, mats):
    parts = MeshParts(door)
    root = door.root_component
    for side, leaf in ((-1, door.left_leaf), (1, door.right_leaf)):
        slot = 'L' if side < 0 else 'R'
        for face in (-1, 1):
            prefix = f'Security{slot}{"Front" if face < 0 else "Back"}'
            parts.add(prefix + 'Actuator', root, (face * 78, side * 272, 245), (16, 76, 77), mats['wall'])
            parts.add(prefix + 'ActuatorInset', root, (face * 87, side * 272, 245), (6, 60, 63), mats['dark'])
            for offset in (-16, 0, 16):
                parts.add(prefix + f'Piston{offset+16}', root, (face * 92, side * 272 + offset, 245), (6, 8, 49), mats['alloy'])
            for index, z in enumerate((111, 232)):
                parts.add(prefix + f'LockSocket{index}', leaf, (face * 28, -side * 75, z), (13, 54, 23), mats['dark'])
                parts.add(prefix + f'LockBolt{index}', leaf, (face * 36, -side * 77, z), (7, 47, 11), mats['alloy'])
        parts.add(f'Security{slot}Track', root, (0, side * 267, 326), (100, 77, 13), mats['alloy'])

    for face in (-1, 1):
        prefix = 'SensorApproach' if face < 0 else 'SensorExit'
        y = face * 271
        parts.add(prefix + 'Body', root, (face * 82, y, 147), (18, 67, 71), mats['alloy'])
        parts.add(prefix + 'Face', root, (face * 94, y, 147), (8, 55, 60), mats['dark'])
        for offset in (-14, 0, 14):
            parts.add(prefix + f'Vent{offset+14}', root, (face * 99, y + offset, 130), (3, 7, 10), mats['wall'])
        parts.add(prefix + 'RangeStrip', root, (face * 99, y, 151), (3, 41, 3), mats['guide'])
        parts.add(prefix + 'Scanner', root, (face * 99, y, 166), (3, 22, 11), mats['guide'])


def terminal(sub, actors, planet, mats, wing):
    control = underground.floor_frame(actors[f'MC_S22_{wing}_Control_Floor'])
    room = underground.pose(control, tuple(-n for n in underground.CONTROL))
    label = f'MC_{wing}_ControlTerminal'
    term = actors.get(label)
    if term is None:
        cls = asset(flow.BP + 'BP_Mars_ControlTerminal').generated_class()
        term = structure.spawn(sub, actors, planet, label, cls, underground.pose(control, (0, 230, 0)), 'Access')
        setp(term, credential_id=f'Mars_Badge_{wing}', restarting_flag=f'Mars_{wing}_Restarting',
             restarted_flag=f'Mars_{wing}_Restarted', pause_on_damage=wing != 'B4')
        structure.requirements(term, ['Mars_Power'])
    # Each widget is mounted in front of the actual panel, including the angled wings.
    for screen, content, width, height in (
        (term.screen_mesh, term.screen_content, 480, 270),
        (term.left_screen, term.left_screen_content, 320, 224),
        (term.right_screen, term.right_screen_content, 320, 224),
    ):
        rotation = screen.relative_rotation
        content.set_draw_size(u.Vector2D(width, height))
        content.set_relative_location(screen.relative_location - u.MathLibrary.get_right_vector(rotation) * 5.8, False, False)
        content.set_relative_rotation(u.Rotator(yaw=rotation.yaw - 90), False, False)
        content.set_relative_scale3d(V(1, 56 / width, 40 / height))
        content.set_cast_shadow(False)
        screen.set_material(0, mats['dark'])
    lights = []
    for zone, frame, position, intensity, radius in (
        ('Control', control, (0, 50, 388), 5200, 1280), ('Threshold', room, (0, -3100, 470), 7200, 1920),
        ('AisleWest', room, (-1300, -1150, 500), 7500, 2400), ('AisleEast', room, (1300, 1120, 500), 7500, 2400),
        ('Rear', room, (0, 2560, 515), 7200, 2270),
    ):
        name = f'MC_{wing}_OnlineLight_{zone}'
        lights.append(actors.get(name) or guide_light(sub, actors, planet, name, frame, position,
                                                     intensity, radius, (.73, .86, 1)))
    setp(term, contactless_activation=True, online_lights=lights)


def install_security_door(sub, actors, planet, hub, wing, mats):
    label = f'MC_{wing}_LabAccess'
    if label in actors:
        configure_lab_latch(actors[label], wing)
        return actors[label]
    # These are thresholds on the existing walkable approaches. Keep the leaf plane
    # perpendicular to the local corridor pitch so collision is flush to its floor.
    location, forward = {
        'B1': ((-2343.43, 0, 296.72), (-.967, 0, -.254)),
        'B2': ((2188.29, -404.56, 306.64), (.969, .004, -.249)),
        'B3': ((796.62, 5194.31, -113.46), (-.011, .935, -.355)),
        'B4': ((0, -2322.62, 298.51), (0, -.967, -.253)),
    }[wing]
    position = hub.transform_location(V(*location))
    frame = u.Transform(location=position, rotation=u.MathLibrary.make_rot_from_xz(
        structure.direction(hub, V(*forward)), planet.get_radial_up_vector(position)))
    door = structure.spawn(sub, actors, planet, label, u.JTSAutomaticAccessDoor, frame, 'Access')
    parts = MeshParts(door)
    parts.add('Frame', door.root_component, (0, 0, 365), (135, 635, 72), mats['dark'], solid=True)
    cube = asset('/Engine/BasicShapes/Cube')
    for side, leaf in ((-1, door.left_leaf), (1, door.right_leaf)):
        leaf.set_relative_location(V(0, side * 120, 0), False, False)
        leaf.set_collision_profile_name('NoCollision')
        prefix = 'Left' if side < 0 else 'Right'
        for suffix, y, z, size, mat in (
            ('Base', 0, 61, (51, 240, 122), mats['wall']),
            ('Vision', 0, 183, (16, 148, 122), mats['glass']),
            ('Edge', side * 98, 183, (51, 46, 126), mats['dark']),
            ('Nose', -side * 98, 183, (51, 46, 126), mats['dark']),
            ('Crown', 0, 286, (51, 240, 84), mats['wall']),
        ):
            parts.add(prefix + suffix, leaf, (0, y, z), size, mat, solid=True)
        parts.add('ArmorJamb' + prefix, door.root_component, (0, side * 276, 168), (140, 78, 336), mats['dark'], solid=True)
    for face, light in ((1, door.status_light), (-1, door.reverse_status_light)):
        light.set_static_mesh(cube)
        light.set_relative_location(V(face * 72, 0, 365), False, False)
        light.set_relative_scale3d(V(.05, 4.44, .10))
        light.set_material(0, mats['locked'])
    setp(door, display_name=f'{wing} 安全门', required_carried_item=u.JTSItemId.PORTABLE_COMMUNICATOR,
         missing_device_prompt='需要携带移动通讯器', authorized_prompt='通讯器已识别 · 可以通行',
         locked_material=mats['locked'], authorized_material=mats['authorized'],
         detection_center=V(0, 0, 155), activation_half_extents=V(435, 272, 208),
         safety_half_extents=V(138, 247, 208), leaf_travel=V(0, 243, 0))
    configure_lab_latch(door, wing)
    return door


def configure_lab_latch(door, wing):
    door.modify()
    setp(door, unlocked_flag=f'Mars_{wing}_LabAccess_Opened', require_manual_activation=False,
         required_carried_item=u.JTSItemId.PORTABLE_COMMUNICATOR,
         authorized_prompt='自动感应门', missing_device_prompt='首次通行需携带移动通讯器')



def ensure_wing_route(sub, actors, planet, wing, hub):
    prefix = f'MC_S22_Hall_{wing}_'
    if any(name.startswith(prefix) and name.endswith('_Floor') for name in actors):
        return
    airlock = underground.floor_frame(actors[f'MC_S22_{wing}_Airlock_Floor'])
    room = underground.pose(airlock, tuple(-n for n in underground.AIRLOCK))
    underground.replace_hall(sub, actors, planet, wing, hub, room)
    hall = asset(STAGE + 'M_MarsR2_HallBlack')
    for name, actor in actors.items():
        if name.startswith(prefix) and isinstance(actor, u.StaticMeshActor):
            actor.static_mesh_component.set_material(0, hall)


def lift_button(button, parts, mats, cabin):
    mesh = button.mesh
    mesh.set_material(0, mats['dark'])
    mesh.set_relative_scale3d(V(.12, .43, .57))
    # The actor root is scaled. Express decorative parts in equivalent local units.
    face = -1 if cabin else 1
    parts.add('Bezel', mesh, (-face * 17, 0, 0), (75, 115, 113), mats['alloy'])
    parts.add('Inset', mesh, (face * 44, 0, 0), (18, 91, 89), mats['dark'])
    # Circular status halo and two directional chevrons with a separate landing index.
    for index in range(16):
        angle = index * math.tau / 16
        parts.add(f'Halo{index:02d}', mesh, (face * 57, 30 * math.cos(angle), 27 * math.sin(angle)),
                  (5, 12, 3.6), mats['guide'], roll=math.degrees(angle) + 90)
    stop = button.get_editor_property('stop')
    arrows = (-1, 1) if cabin else ((-1,) if stop == 1 else (1,))
    for index, direction in enumerate(arrows):
        z = 9 if index == 0 and cabin else -9 if cabin else 0
        for side in (-1, 1):
            parts.add(f'Chevron{index}{"L" if side < 0 else "R"}', mesh, (face * 58, side * 8, z),
                      (6, 20, 4), mats['guide'], roll=side * direction * 34)
    for index in range(stop + 1 if not cabin else 2):
        parts.add(f'Index{index}', mesh, (face * 57, -10 + 20 * index, -37), (5, 12, 3), mats['guide'])


def install_elevator(sub, actors, planet, hub, mats):
    label = 'MC_CentralElevator'
    lift = actors.get(label)
    if lift is not None:
        return lift

    frame = underground.pose(hub, (0, 0, 0), 4.17)
    lift = structure.spawn(sub, actors, planet, label, u.JTSPhysicalElevator, frame, 'Access')
    height = frame.inverse_transform_location(actors['MC_R_Lift_Housing'].get_actor_location()).z
    setp(lift, upper_offset=V(0, 0, height), door_travel=V(0, 111, 0),
         threshold_center=V(223, 0, 110), threshold_half_extent=V(78, 112, 110))
    structure.requirements(lift, ['Mars_Power', 'Mars_LiftDoor_Opened'])

    cylinder = asset('/Engine/BasicShapes/Cylinder')
    floor = lift.cabin_floor
    floor.set_static_mesh(cylinder)
    floor.set_relative_location(V(0, 0, -12), False, False)
    floor.set_relative_scale3d(V(4.58, 4.58, .24))
    floor.set_material(0, mats['dark'])
    parts = MeshParts(lift)
    root = lift.root_component
    parts.add('RoofDisk', lift.cabin, (0, 0, 270), (452, 452, 17), mats['wall'], mesh=cylinder, solid=True)

    for index in range(12):
        yaw = 15 + index * 30
        angle = math.radians(yaw)
        x, y = math.cos(angle), math.sin(angle)
        opening = index in (0, 11)
        start = 254 if opening else -4
        parts.add(f'ShaftGlass{index}_0', root, (279*x, 279*y, (start+height)/2),
                  (12, 153, height-start), mats['glass'], yaw=yaw, solid=True)
        if opening:
            continue
        parts.add(f'ShaftGlass{index}_1', root, (279*x, 279*y, height+157),
                  (12, 153, 323), mats['glass'], yaw=yaw, solid=True)
        if index % 2 == 0:
            parts.add(f'ShaftRail{index}_0', root, (283*x, 283*y, height/2),
                      (35, 26, height), mats['dark'], yaw=yaw, solid=True)
            parts.add(f'ShaftRail{index}_1', root, (283*x, 283*y, height+157),
                      (35, 26, 329), mats['dark'], yaw=yaw, solid=True)
        for suffix, radius, z, size, material, solid in (
            ('Toe', 216, 36, (20, 117, 55), 'dark', True), ('Glass', 215, 147, (12, 117, 180), 'glass', True),
            ('Flange', 214, 244, (25, 117, 25), 'wall', True), ('Signal', 202, 239, (5, 102, 6), 'guide', False),
        ):
            parts.add(f'Cab{suffix}{index}', lift.cabin, (radius*x, radius*y, z), size, mats[material], yaw=yaw, solid=solid)

    for prefix, left, right, x, z in (
        ('Cabin', lift.cabin_left, lift.cabin_right, 206, 0),
        ('Lower', lift.lower_left, lift.lower_right, 272, 0),
        ('Upper', lift.upper_left, lift.upper_right, 272, height),
    ):
        for side, leaf in ((-1, left), (1, right)):
            leaf.set_relative_location(V(x, side*54, z), False, False)
            name = prefix + ('Left' if side < 0 else 'Right')
            parts.add(name + 'Bottom', leaf, (0, 0, 47), (22, 108, 94), mats['dark'], solid=True)
            parts.add(name + 'Glass', leaf, (0, 0, 159), (16, 108, 131), mats['glass'], solid=True)
            parts.add(name + 'Top', leaf, (0, 0, 231), (24, 108, 13), mats['alloy'], solid=True)
        if prefix != 'Cabin':
            for side in (-1, 1):
                parts.add(f'Portal{prefix}{side}', root, (268, side*138, z+123), (91, 53, 244), mats['dark'], solid=True)
            parts.add(f'Portal{prefix}Crown', root, (267, 0, z+251), (104, 335, 35), mats['dark'], solid=True)
            parts.add(f'Portal{prefix}Threshold', root, (254, 0, z-12), (55, 214, 23), mats['alloy'], solid=True)
    return lift


def elevator(sub, actors, planet, hub, mats):
    lift = install_elevator(sub, actors, planet, hub, mats)
    frame = lift.get_actor_transform()
    top = lift.get_editor_property('upper_offset').z
    setp(lift, cabin_camera_arm_limit=175.0)
    zone = actors.get('MC_CentralElevator_Zone')
    if zone is None:
        zone = structure.spawn(sub, actors, planet, 'MC_CentralElevator_Zone', u.JTSInteriorZone, frame, 'Access')
        setp(zone, zone_id='Mars_CentralElevator', planet=planet, display_name='中央电梯', floor_actors=[lift])
    bottom, ceiling = -35, top - 105
    zone.set_actor_location(frame.transform_location(V(0, 0, (bottom + ceiling) / 2)), False, False)
    zone.bounds.set_box_extent(V(248, 248, (ceiling - bottom) / 2))
    for component in lift.get_components_by_class(u.StaticMeshComponent):
        name = component.get_name()
        if 'Glass' in name:
            component.set_material(0, mats['glass'])
            component.set_cast_shadow(False)
        if name.startswith('ShaftGlass'):
            # Keep the shaft wall below the upper landing's floor and out of the cabin glazing.
            if name.endswith('_1'):
                bottom_z, end = top + 12, top + 319
            else:
                bottom_z, end = (254 if name.startswith(('ShaftGlass0_', 'ShaftGlass11_')) else -4), top - 18
            component.set_relative_location(V(component.relative_location.x, component.relative_location.y, (bottom_z + end) / 2), False, False)
            component.set_relative_scale3d(V(component.relative_scale3d.x, component.relative_scale3d.y, (end - bottom_z) / 100))
        if name.startswith(('ShaftRail', 'ShaftGlass')):
            component.set_collision_response_to_channel(CAMERA, u.CollisionResponseType.ECR_IGNORE)
    for label, stop, cabin, position in (
        ('MC_Station_Elevator', 1, False, (335, -145, top + 101)),
        ('MC_Hub_Elevator', 0, False, (335, -145, 101)),
        ('MC_CentralElevator_CabinButton', 0, True, (108, 143, 113)),
    ):
        button = actors.get(label)
        if button is None:
            button = structure.spawn(sub, actors, planet, label, u.JTSPhysicalElevatorButton,
                                     underground.pose(frame, position), 'Access')
            button.mesh.set_static_mesh(asset('/Engine/BasicShapes/Cube'))
            setp(button, stop=stop, cabin_button=cabin, elevator=lift, display_name='轿厢面板' if cabin else '电梯呼叫面板')
            if cabin:
                keep = u.AttachmentRule.KEEP_WORLD
                assert button.attach_to_component(lift.cabin, '', keep, keep, keep, False)
        lift_button(button, MeshParts(button), mats, cabin)


def main():
    editor = u.get_editor_subsystem(u.LevelEditorSubsystem)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if world.get_name() != 'L_SpaceWorld':
        assert editor.load_level(MAP)
    sub, actors, planet = structure.context()
    hub = underground.floor_frame(actors['MC_S22_Hub_Floor'])
    mats = dict(dark=asset(REF + 'Materials/M_Mars_Dark'), wall=asset(REF + 'Materials/M_Mars_Wall'),
                alloy=asset(REF + 'Materials/M_Mars_Alloy'), glass=clear_glass(),
                guide=underground.material('Access_Guide', (.23, .67, .59), emission=.9),
                locked=asset(STAGE + 'M_MarsR2_Access_red'), authorized=asset(STAGE + 'M_MarsR2_Access_green'))
    guides(sub, actors, planet, hub, mats)
    for wing in WINGS:
        ensure_wing_route(sub, actors, planet, wing, hub)
        door = install_security_door(sub, actors, planet, hub, wing, mats)
        security_door(door, mats)
        frame = door.get_actor_transform()
        for name, x in (('Approach', -365), ('Exit', 390)):
            guide_light(sub, actors, planet, f'MC_Access_{wing}_{name}', frame, (x, 0, 246), 730, 560, (.62, .73, .78))
        terminal(sub, actors, planet, mats, wing)
    elevator(sub, actors, planet, hub, mats)
    assert editor.save_current_level()
    u.log('Mars access authoring complete')


if __name__ == '__main__':
    main()
