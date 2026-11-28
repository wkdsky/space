"""Configure the BM aggregation terminal and BR access in saved L_SpaceWorld."""
import hashlib
import json
import sys
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_mars_v3_step1 as design
from author_mars_underground_flow import REF, asset, shape

V = u.Vector
SOLAR = 'Mars_Power'
AUTH = 'Mars_BR_Authorized'
OPEN = 'Mars_SeedVault_Open'
BADGES = tuple(f'Mars_Badge_B{i}' for i in range(1, 4))
LABELS = ('B1 菌丝工坊', 'B2 授粉温室', 'B3 鱼菜共生池')
SEAL_POSITION = (18, 0, 154)
SEAL_SIZE = (7, 224, 20)
OFF_MATERIAL = 'M_MarsR2_BMAggregationOff'


def settings_match(obj, settings):
    def matches(actual, expected):
        if isinstance(expected, str):
            return str(actual) == expected
        if isinstance(expected, list):
            return len(actual) == len(expected) and all(matches(a, b) for a, b in zip(actual, expected))
        if isinstance(expected, float):
            return abs(actual - expected) < .0001
        return actual == expected
    return all(matches(obj.get_editor_property(name), value) for name, value in settings.items())


def settings(obj, **values):
    if settings_match(obj, values):
        return False
    design.setp(obj, **values)
    return True


def conditions(obj, flags):
    component = obj.get_component_by_class(u.JTSFacilityConditionComponent)
    requirements = component.get_editor_property('requirements')
    match = (component.get_editor_property('mode') == u.JTSConditionMode.ALL
             and len(requirements) == len(flags)
             and all(str(r.id) == f and r.source == u.JTSFacilityFact.FLAG and not r.get_editor_property('negate')
                     for r, f in zip(requirements, flags)))
    if not match:
        design.station.requirements(obj, flags)
    return not match


def size_screen(component, pixels, width, height):
    draw = component.get_draw_size()
    scale = component.get_editor_property('relative_scale3d')
    wanted = V(1, width / pixels[0], height / pixels[1])
    if (int(draw.x), int(draw.y)) == pixels and (scale - wanted).length() < .0001:
        return False
    component.set_draw_size(u.Vector2D(*pixels))
    component.set_relative_scale3d(wanted)
    return True


def mount(component, position, yaw):
    delta = component.get_editor_property('relative_location') - position
    angle = component.get_editor_property('relative_rotation').yaw
    if delta.length() < .001 and abs(angle - yaw) < .001:
        return False
    component.set_relative_location(position, False, False)
    component.set_relative_rotation(u.Rotator(yaw=yaw), False, False)
    return True


def black_screen_material():
    hall = design.material('HallBlack')
    folder = hall.get_path_name().rsplit('/', 1)[0]
    path = f'{folder}/{OFF_MATERIAL}'
    if u.EditorAssetLibrary.does_asset_exist(path):
        return asset(path)
    material = u.AssetToolsHelpers.get_asset_tools().create_asset(OFF_MATERIAL, folder, u.Material, u.MaterialFactoryNew())
    material.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    u.MaterialEditingLibrary.recompile_material(material)
    assert u.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def run():
    _, actors, planet = design.station.context()
    signature = design.station.planet_signature(planet)
    dark = black_screen_material()
    terminal = actors['MC_BM_ControlTerminal']
    changed = settings(terminal, aggregation_terminal=True, mechanical_cradle=True, contactless_activation=False,
                       aggregation_source_flags=list(BADGES), aggregation_source_labels=list(LABELS),
                       aggregation_grant_flag=AUTH, aggregation_off_material=dark,
                       credential_id='None', restarting_flag='None', restarted_flag='None', preheated_flag='None',
                       tracking_label='BM 主控终端', external_power_required_prompt='', online_lights=[])
    changed |= conditions(terminal, [SOLAR])
    changed |= size_screen(terminal.screen_content, (640, 360), 134, 84)
    for bezel, screen, x, yaw in (
            (terminal.left_screen, terminal.left_screen_content, 112, -14),
            (terminal.right_screen, terminal.right_screen_content, -112, 14)):
        position = V(x, 22, 164)
        normal = u.MathLibrary.get_right_vector(u.Rotator(yaw=yaw))
        changed |= mount(bezel, position, yaw)
        changed |= mount(screen, position - normal * 5.65, yaw - 90)
        changed |= size_screen(screen, (360, 300), 81, 68)
    if terminal.screen_mesh.get_material(0) != dark:
        terminal.screen_mesh.set_material(0, dark)
        changed = True

    door = actors['MC_BR_Door']
    changed |= settings(door, require_manual_activation=True, single_sided_reader=True, allow_locked_egress=False,
                        required_carried_item=u.JTSItemId.NONE, required_held_item=u.JTSItemId.PORTABLE_COMMUNICATOR,
                        required_credential_ids=[], required_credential_id=AUTH, unlocked_flag=OPEN,
                        seal_tear_seconds=.35, locked_prompt='BR 未授权 · 需要地表太阳能与汇聚权限',
                        missing_credential_prompt='通讯器未写入 BR 权限')
    changed |= conditions(door, [SOLAR, AUTH])
    seal = door.exterior_seal
    if (seal.get_editor_property('static_mesh') != asset('/Engine/BasicShapes/Cube')
            or seal.get_material(0) != asset(REF + 'M_MP_PowerGold')
            or (seal.get_editor_property('relative_location') - V(*SEAL_POSITION)).length() > .01
            or (seal.get_editor_property('relative_scale3d') - V(*(n / 100 for n in SEAL_SIZE))).length() > .0001
            or not seal.is_visible()):
        shape(seal, SEAL_POSITION, SEAL_SIZE, 'M_MP_PowerGold')
        seal.set_visibility(True)
        changed = True
    assert seal.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION

    sign = actors['MC_R2_Hub_BR_Neon']
    changed |= settings(sign, cleared_flag=AUTH, cleared_flags=[],
                        locked_material=design.material('LockedRed'), cleared_material=design.material('ClearedGreen'))
    assert all(not actors[f'MC_B{i}_ControlTerminal'].get_editor_property('aggregation_terminal') for i in range(1, 4))
    assert design.station.planet_signature(planet) == signature, 'planet_signature changed'
    if changed:
        assert u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
    digest = hashlib.sha256(json.dumps(signature, sort_keys=True).encode()).hexdigest()
    u.log(f'MARS_V3_STEP4_AUTHORED changed={changed} planet_signature={digest}')


if __name__ == '__main__':
    run()
