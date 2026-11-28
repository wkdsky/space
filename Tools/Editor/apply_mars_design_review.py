"""Apply the Mars design-review assets and level instance settings in L_SpaceWorld."""
from pathlib import Path
import sys

import unreal as u

ROOT = Path(u.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'Tools/Editor'))
import author_mars_b1_b2 as b1b2
import author_mars_b3_pool as b3
import author_mars_underground_flow as flow
import rebuild_mars_surface_lift as lift
import rebuild_mars_v3_underground as underground
import repair_mars_station_joints as joints

V = u.Vector
setp = lift.setp
asset = lift.asset
save = lift.save
PROPS = flow.REF + 'DesignReview'
MESH_FOLDER = ROOT / 'Saved/MarsReviewMeshes'


def configure_lift(sub, actors):
    elevator = actors['MC_CentralElevator']
    frame = elevator.get_actor_transform()
    top = elevator.get_editor_property('upper_offset').z
    lift.configure_buttons(sub, actors, elevator, frame, top)


def configure_terminal(obj):
    shell = obj.mesh
    shell.set_static_mesh(asset(PROPS + '/SM_CSL_ReviewTerminal'))
    shell.set_relative_transform(u.Transform(), False, False)
    shell.set_editor_property('override_materials', [])
    for component, key, x in (
            (obj.left_clamp, 'Left', -25), (obj.right_clamp, 'Right', 25)):
        component.set_static_mesh(asset(PROPS + '/SM_CSL_ReviewClamp' + key))
        component.set_relative_location(V(x, -29, 124), False, False)

    tray_height = 115.0
    obj.cradle_tray.set_static_mesh(asset(PROPS + '/SM_CSL_ReviewCradleTray'))
    obj.cradle_tray.set_relative_location(V(0, -26, tray_height), False, False)
    device = asset(flow.REF + 'SM_MP_Flow_Communicator')
    obj.cradle_device_mesh.set_static_mesh(device)
    obj.cradle_device_mesh.set_relative_location(V(0, -26, tray_height - device.get_bounding_box().min.z), False, False)
    obj.cradle_device_mesh.set_relative_rotation(u.Rotator(yaw=-90), False, False)
    flow.shape(obj.status_light, (0, -54, 118), (20, 4, 4), 'M_MP_Amber')
    for bezel, widget, x, y, z, yaw, width, height, pixels in (
            (obj.screen_mesh, obj.screen_content, 0, 30, 169, 0, 134, 84, (480, 270)),
            (obj.left_screen, obj.left_screen_content, -112, 22, 164, 14, 81, 68, (320, 224)),
            (obj.right_screen, obj.right_screen_content, 112, 22, 164, -14, 81, 68, (320, 224))):
        flow.shape(bezel, (x, y, z), (width + 6, 10, height + 6), 'M_MP_PowerDark', yaw)
        bezel.set_material(0, lift.material('Alloy'))
        rotation = u.Rotator(yaw=yaw)
        widget.set_draw_size(u.Vector2D(*pixels))
        widget.set_relative_location(V(x, y, z) - u.MathLibrary.get_right_vector(rotation) * 5.65, False, False)
        widget.set_relative_rotation(u.Rotator(yaw=yaw - 90), False, False)
        widget.set_relative_scale3d(V(1, width / pixels[0], height / pixels[1]))
    setp(obj, contactless_activation=False, mechanical_cradle=True, clamp_travel=7.0, device_lift=16.0)


def place_light(sub, actors, planet, label, frame, position, intensity, radius, tint):
    transform = underground.pose(frame, position)
    actor = actors.get(label)
    if not actor:
        actor = sub.spawn_actor_from_class(u.PointLight, transform.translation, transform.rotation.rotator())
        actor.set_actor_label(label)
        actors[label] = actor
    light = actor.point_light_component
    light.set_mobility(u.ComponentMobility.MOVABLE)
    lift.structure.spawn(sub, actors, planet, label, u.PointLight, transform, 'DesignReview')
    light.set_attenuation_radius(radius)
    light.set_light_color(u.LinearColor(*tint, 1))
    light.set_intensity(intensity)
    light.set_cast_shadows(True)
    return actor


def configure_terminals(sub, actors, planet):
    path = flow.BP + 'BP_Mars_ControlTerminal'
    bp = asset(path)
    configure_terminal(u.get_default_object(bp.generated_class()))
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    configure_terminal(u.get_default_object(bp.generated_class()))
    save(bp)
    # The four placed consoles retain their own power setup, timers and credentials.
    for wing in flow.WINGS:
        console = actors[f'MC_{wing}_ControlTerminal']
        configure_terminal(console)
        actor = place_light(sub, actors, planet, f'MC_{wing}_TerminalTaskLight',
                            console.get_actor_transform(), (12, -108, 263), 205, 320, (.86, .94, 1))
        light = actor.point_light_component
        light.set_source_radius(31)
        light.set_soft_source_radius(38)
        light.set_specular_scale(.26)


def configure_ice_eggs(sub, actors, planet):
    pool = actors[b3.GRID]
    floor = -pool.get_editor_property('pool_depth')
    mesh = asset(PROPS + '/SM_CSL_ReviewIceEggCluster')
    for index, (x, y, yaw) in enumerate(((-520, -1360, -24), (720, 860, 36)), 1):
        transform = underground.pose(pool.get_actor_transform(), (x, y, floor + 1), yaw)
        eggs = lift.structure.spawn(sub, actors, planet, f'MC_B3_IceEggs_{index}', u.StaticMeshActor,
                                    transform, 'DesignReview')
        eggs.static_mesh_component.set_static_mesh(mesh)
        eggs.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)


def fix_vitals_glow():
    mat = asset('/Game/Space/Characters/Materials/M_CharacterVitalsStrip')
    # Lumen screen traces can pick up opaque emissive even when the primitive
    # is excluded from the Lumen scene. The indicator renders after opaque GI.
    setp(mat, blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
         output_translucent_velocity=True, enable_responsive_aa=True)
    edit = u.MaterialEditingLibrary
    opacity = edit.get_material_property_input_node(mat, u.MaterialProperty.MP_OPACITY)
    if not opacity:
        opacity = setp(edit.create_material_expression(mat, u.MaterialExpressionConstant, -285, 290), r=1.0)
        edit.connect_material_property(opacity, '', u.MaterialProperty.MP_OPACITY)
    edit.recompile_material(mat)
    save(mat)


def finish_b3_portal(sub, actors, planet):
    door = actors['MC_B3_LabAccess']
    frame = door.get_actor_transform()
    spec = joints.StationJoints(sub, actors, planet)
    sill = joints.hall_sill(actors, 'B3')
    hub = joints.floor_frame(actors['MC_S22_Hub_Floor'])
    sections = joints.frames(joints.hall_spine(actors, 'B3'), planet,
                            hub.rotation.get_axis_z(), sill.rotation.get_axis_z())
    tunnel = joints.SolidMesh(sill)
    spec.liner_geometry('B3', tunnel, sections)
    hallway = spec.solid('B3_HallLiner', tunnel, [('Deck', spec.deck), ('Liner', spec.wall)])
    lining = joints.SolidMesh(frame)
    # Extrude a single U-shaped surround. Common vertices eliminate the
    # overlapping lintel/jamb surfaces exposed by the sloping passage.
    outline = [(-430, -10), (-308, -10), (-308, 405), (308, 405),
               (308, -10), (430, -10), (430, 615), (-430, 615)]
    vertices = [V(x, y, z) for x in (-100, 102) for y, z in outline]
    front = [(0, 1, 2), (0, 2, 7), (2, 3, 7), (3, 6, 7), (3, 4, 5), (3, 5, 6)]
    triangles = [u.IntVector(*face) for face in front]
    triangles += [u.IntVector(c + 8, b + 8, a + 8) for a, b, c in front]
    for a in range(8):
        b = (a + 1) % 8
        triangles += [u.IntVector(b, a, a + 8), u.IntVector(b, a + 8, b + 8)]
    lining.mesh.append_buffers_to_mesh(u.GeometryScriptSimpleMeshBuffers(
        vertices=vertices, triangles=triangles,
        uv0=[u.Vector2D(v.y / 100, v.z / 100) for v in vertices]), 0)
    reveal = spec.solid('B3_DoorSurround', lining, [('Liner', spec.wall)])
    reveal.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    # The exterior station and dome cast long shadows from the directional
    # light. The opaque hall must occlude them before they reach the doorway.
    for actor in (hallway, actors['MC_Joint_B3_HallBacking'], reveal):
        component = actor.static_mesh_component
        component.set_cast_shadow(True)
        setp(component, cast_shadow_as_two_sided=True)
    for suffix in ('JambSeal_-1', 'JambSeal_1', 'JambBacking_-1', 'JambBacking_1', 'HeadSeal', 'HeadBacking'):
        actors['MC_Joint_B3_' + suffix].static_mesh_component.set_visibility(False, False)


def creatures(sub, actors, planet):
    eel_blueprint = b1b2.REF + 'BP_Mars_Icegill'

    def configure_fish(cdo):
        tactics = cdo.get_component_by_class(u.JTSCreatureTacticsComponent)
        setp(cdo, TacticsTemplate=tactics)
        setp(tactics, tactic=u.JTSCreatureTactic.ICE_PATROL, passive=False, attack_speed=365,
             detect_radius=1550, damage=2.0, body_size=V(.67, .67, .67))

    fish = b1b2.prototype('IcegillPatrol', u.JTSPlanetSurfaceCreature, configure_fish,
                          source=eel_blueprint, reference_tactics=True)
    save(fish)
    pool = actors[b3.GRID]
    pose = pool.get_actor_transform()
    settlement = lift.structure.spawn(sub, actors, planet, 'MC_MVP_B3_PatrolFish',
                                     u.JTSPlanetEnemySettlement, underground.pose(pose, (0, -970, 25)), 'B3')
    settlement.tags = list(dict.fromkeys([str(tag) for tag in settlement.tags] + ['Mars']))
    setp(settlement, enemy_class=fish.generated_class(), enemy_count=6, spawn_radius=1550,
         minimum_spacing=460, maintain_population=False)
    depth = pool.get_editor_property('pool_depth')
    for i, (x, y) in enumerate(((-980, -1790), (960, -1520), (-875, -425), (940, 200), (0, 1530))):
        place_light(sub, actors, planet, f'MC_B3_PoolInspectionLight_{i+1}', pose,
                    (x, y, -min(150, depth * .72)), 4200, 1480, (.51, .76, 1))
    star = asset(PROPS + '/SM_CSL_ReviewStunStar')
    for path in (b1b2.REF + 'BP_Mars_WoodlouseB1B2', flow.BP + 'BP_Mars_Woodlouse', flow.BP + 'BP_Mars_Larva'):
        bp = asset(path)
        tactics = u.get_default_object(bp.generated_class()).get_component_by_class(u.JTSCreatureTacticsComponent)
        setp(tactics, stun_star_mesh=star)
        save(bp)


def apply():
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    if editor.get_editor_world().get_name() != 'L_SpaceWorld':
        assert level.load_level(lift.MAP)
    lift.import_meshes(('Headhouse', 'Standby', 'Powered', 'Console'), MESH_FOLDER)
    lift.import_meshes(('ReviewTerminal', 'ReviewClampLeft', 'ReviewClampRight', 'ReviewStunStar',
                        'ReviewCradleTray', 'ReviewIceEggCluster'), MESH_FOLDER, PROPS)
    _, sub, actors, planet = lift.context()
    configure_lift(sub, actors)
    configure_terminals(sub, actors, planet)
    fix_vitals_glow()
    finish_b3_portal(sub, actors, planet)
    creatures(sub, actors, planet)
    configure_ice_eggs(sub, actors, planet)
    assert level.save_current_level()
    u.log('MARS_DESIGN_REVIEW_SAVED')


if __name__ == '__main__':
    apply()
