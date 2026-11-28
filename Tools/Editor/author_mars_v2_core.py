"""Wire Mars v2 core mechanics in L_SpaceWorld. Run with the editor Python console."""
from pathlib import Path
import sys

import unreal as u

sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / 'Tools/Editor'))
import rebuild_mars_station_structure as structure
from author_mars_underground_flow import MAP, BP, REF, LOGS, WINGS, BADGES, asset, offset, save, setp, shape

V = u.Vector
RECOVERY_TAG = 'RecoverDroppedCommunicator'
COLLAR_NOTICE = '追踪项圈简报 · 全站失联前，老太太曾离开生态站 9 天。最后记录位于水手谷西端深处，夜之迷宫坐标已点亮。'


def flow_material():
    name = 'M_MP_MainCableFlow'
    path = REF + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        return asset(path)
    material = u.AssetToolsHelpers.get_asset_tools().create_asset(name, REF.rstrip('/'), u.Material, u.MaterialFactoryNew())
    setp(material, shading_model=u.MaterialShadingModel.MSM_UNLIT, used_with_instanced_static_meshes=True)
    library = u.MaterialEditingLibrary

    def node(kind, x, y, **properties):
        return setp(library.create_material_expression(material, kind, x, y), **properties)

    def link(source, target, pin):
        assert library.connect_material_expressions(source, '', target, pin), pin

    distance = node(u.MaterialExpressionPerInstanceCustomData, -1000, 0, data_index=0)
    time = node(u.MaterialExpressionTime, -1000, 150)
    phase = node(u.MaterialExpressionSubtract, -780, 0)
    link(distance, phase, 'A')
    link(time, phase, 'B')
    sine = node(u.MaterialExpressionSine, -600, 0, period=2.8)
    link(phase, sine, '')
    clamp = node(u.MaterialExpressionSaturate, -440, 0)
    link(sine, clamp, '')
    peak = node(u.MaterialExpressionPower, -280, 0, const_exponent=6)
    link(clamp, peak, 'Base')
    brightness = node(u.MaterialExpressionAdd, -110, 0, const_b=.18)
    link(peak, brightness, 'A')
    color = node(u.MaterialExpressionConstant3Vector, -90, 140, constant=u.LinearColor(8, 2.4, .48, 1))
    emissive = node(u.MaterialExpressionMultiply, 110, 0)
    link(brightness, emissive, 'A')
    link(color, emissive, 'B')
    assert library.connect_material_property(emissive, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    library.recompile_material(material)
    save(material)
    return material


def main_cable_runs(cables, station):
    """Read the current leads from the level's cable segments, including local layout adjustments."""
    runs = []
    current = []
    previous_end = None
    for i in range(cables.get_instance_count()):
        segment = cables.get_instance_transform(i, world_space=True)
        if abs(segment.scale3d.x - .08) > .008:
            if current:
                runs.append(current)
                current = []
            previous_end = None
            continue
        half = segment.rotation.get_axis_z() * (segment.scale3d.z * 50)
        start, end = segment.translation - half, segment.translation + half
        if previous_end is not None and (start - previous_end).length() > 22:
            runs.append(current)
            current = []
        current.append(segment)
        previous_end = end
    if current:
        runs.append(current)
    return [run for run in runs
            if len(run) > 15 and (run[-1].translation - station).length() < 3600
            and (run[0].translation - station).length() > (run[-1].translation - station).length()]


def wire_cables(sub, actors, planet, material):
    from editor_toolset.toolsets.actor import ActorTools
    source = actors['MC_S25_PowerCables']
    frame = source.get_actor_transform()
    cables = source.get_component_by_class(u.InstancedStaticMeshComponent)
    runs = main_cable_runs(cables, frame.translation)
    assert len(runs) >= 6, f'Expected six main cable leads, found {len(runs)}'
    overlays = []
    for sector in 'ABC':
        facility = actors['MC_Sector_' + sector]
        origin = facility.get_actor_location()
        runs.sort(key=lambda run: (run[0].translation - origin).length())
        leads, runs = runs[:2], runs[2:]
        assert len(leads) == 2 and all((lead[0].translation - origin).length() < 1200 for lead in leads), sector
        overlay = structure.spawn(sub, actors, planet, 'MC_V2_MainCableFlow_' + sector, u.StaticMeshActor, frame, 'Solar')
        overlays.append(overlay)
        component = overlay.get_component_by_class(u.InstancedStaticMeshComponent)
        if not component:
            component = ActorTools.add_component(overlay, u.InstancedStaticMeshComponent.static_class(), 'MainCableFlow')
        component.clear_instances()
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(cables.static_mesh)
        component.set_material(0, material)
        component.set_collision_profile_name('NoCollision')
        component.set_num_custom_data_floats(1)
        setp(component, component_tags=['FacilityPowerVisual'],
             affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False)
        for lead in leads:
            traveled = 0.
            for original in lead:
                up = planet.get_radial_up_vector(original.translation)
                # The warm tracer sits on top of the black cable and keeps its surface alignment.
                pose = u.Transform(location=original.translation + up * 3.5, rotation=original.rotation.rotator(),
                                   scale=V(.027, .027, original.scale3d.z))
                index = component.add_instance(pose, world_space=True)
                assert component.set_custom_data_value(index, 0, traveled / 900, True)
                traveled += original.scale3d.z * 100
        assert component.get_instance_count() == sum(map(len, leads))
        component.set_visibility(False)
        powered = list(facility.get_editor_property('powered_actors'))
        if overlay not in powered:
            setp(facility, powered_actors=powered + [overlay])
    return overlays


def up_frame(actor, lift=0):
    return u.Transform(location=actor.get_actor_location() + actor.get_actor_up_vector() * lift,
                       rotation=actor.get_actor_rotation(), scale=V(1, 1, 1))


def log_asset(name, title, body):
    path = LOGS + 'DA_Log_' + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        data = asset(path)
    else:
        factory = setp(u.DataAssetFactory(), data_asset_class=u.JTSReadableDocumentData)
        data = u.AssetToolsHelpers.get_asset_tools().create_asset('DA_Log_' + name, LOGS.rstrip('/'),
                                                                u.JTSReadableDocumentData, factory)
    setp(data, document_id=name, title=title, body=body)
    save(data)
    return data


def author():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    if editor.get_editor_world().get_path_name().split('.')[0] != MAP:
        assert levels.load_level(MAP)
    sub, actors, planet = structure.context()
    signature = structure.planet_signature(planet)
    item = asset('/Game/Space/Data/Items/DA_Item_CombinerCoreModule')
    setp(item, max_stack_size=1)
    save(item)

    gold = asset(REF + 'M_MP_PowerGold')
    yellow = asset(REF + 'M_MP_PowerYellow')
    amber = asset(REF + 'M_MP_Amber')
    blue = asset(REF + 'M_MP_ReaderReading')
    green = asset(REF + 'M_MP_PowerGreen')
    red = asset(REF + 'M_MP_ReaderDenied')
    hum = asset('/Game/Space/Environment/MarsSystem/Chapter/Audio/S_Mars_UndergroundHum')
    for index, sector in enumerate('ABC'):
        box = actors['MC_Sector_' + sector]
        colony = actors[f'MC_Solar_Woodlice_{index}']
        assert isinstance(box, u.JTSFacilityController) and isinstance(colony, u.JTSPlanetEnemySettlement)
        setp(box, syncing_seconds=10., syncing_flag=f'Mars_Sector_{sector}_Syncing', syncing_colony=colony,
             syncing_material=yellow, syncing_sound=hum, completed_prompt='已并网修复')
    overlays = wire_cables(sub, actors, planet, flow_material())

    wing_flags = []
    for wing in WINGS:
        terminal = actors[f'MC_{wing}_ControlTerminal']
        prefix = 'Mars_' + wing
        setp(terminal, preheated_flag=prefix + '_Preheated', preheated_material=yellow, paused_material=red,
             tracking_label=wing + ' 主控终端')
        wing_flags.append(setp(u.JTSHubWingFlags(), preheated_flag=prefix + '_Preheated',
                               restarting_flag=prefix + '_Restarting', restarted_flag=prefix + '_Restarted'))

    hub = up_frame(actors['MC_S22_Hub_Floor'], 20)
    # The previous elevator landing marker occupied the center of the hall.
    structure.attach(actors['MC_Hub_Arrival'], offset(hub, (0, -290, 110)), planet)
    door = actors['MC_SeedVault_Door']
    up = hub.rotation.get_axis_z()
    facing = door.get_actor_location() - hub.translation
    heading = u.MathLibrary.make_rot_from_zx(up, facing)
    pose = u.Transform(location=hub.translation, rotation=heading, scale=V(1, 1, 1))
    pillar = structure.spawn(sub, actors, planet, 'MC_Hub_StatusPillar', u.JTSHubStatusPillar, pose, 'V2Core')
    shape(pillar.body, (0, 0, 129), (76, 76, 258), 'M_MP_PowerDark')
    face_angles = [0, 90, 180, 270]
    # Choose each face once and retain the actual room order around the hub.
    for i, wing in enumerate(WINGS):
        towards = actors[f'MC_{wing}_Zone'].get_actor_location() - pose.translation
        def alignment(angle):
            return (pose.rotation * u.Rotator(yaw=angle).quaternion()).get_axis_x().dot(towards)
        angle = max(face_angles, key=alignment)
        face_angles.remove(angle)
        yaw = u.Rotator(yaw=angle)
        normal = u.MathLibrary.get_forward_vector(yaw)
        shape(pillar.wing_lamps[i], (normal.x * 40, normal.y * 40, 154), (5, 57, 37), 'M_MP_Amber', angle)
        label = structure.spawn(sub, actors, planet, f'MC_Hub_StatusPillar_{wing}',
                                u.TextRenderActor, offset(pose, (normal.x * 44, normal.y * 44, 184), angle), 'V2Core')
        text = label.get_component_by_class(u.TextRenderComponent)
        text.set_text(wing)
        text.set_world_size(24)
        text.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
    for i, lamp in enumerate(pillar.permit_lamps):
        shape(lamp, (40, (i - 1) * 21, 118), (5, 15, 13), 'M_MP_ReaderDenied')
    setp(pillar, wing_flags=wing_flags, credential_ids=BADGES, idle_material=amber, preheated_material=yellow,
         restarting_material=blue, ready_material=green, missing_permit_material=red)

    pool = actors['MC_S22_B3_PoolBottom']
    recovery = structure.spawn(sub, actors, planet, 'MC_V2_B3_CommunicatorRecovery', u.TriggerBox,
                               up_frame(pool, 52), 'V2Core')
    bounds = recovery.get_component_by_class(u.BoxComponent)
    bounds.set_box_extent(V(1795, 1795, 51))
    bounds.set_collision_profile_name('NoCollision')
    if RECOVERY_TAG not in map(str, recovery.tags):
        recovery.tags = list(recovery.tags) + [RECOVERY_TAG]

    director = log_asset('HubDirector', '站长日志',
                         '菌丝工坊、授粉温室、鱼菜共生池与土壤工厂都已进入保护停机。各区工艺设备须由主管重新登录才能重启。'
                         '种子库门禁须核验 B1 至 B4 四区权限。\n火卫一中转港说，要用漫游车在斯蒂克尼陨坑旁压出一个从轨道就能看见的巨大嫩芽徽记，'
                         '拍十周年纪念照。昨晚起就一直联络不上他们。')
    note = log_asset('VaultCollarNote', '种子库门旁便签',
                     '给下一班：我们给那只温顺的大鼠妇“老太太”戴上了追踪项圈。它总往管沟深处钻，找不到时就查接收器。'
                     '别再把项圈放回储物柜了。')
    logs = (
        ('MC_Hub_DirectorLog', director, offset(pose, (42, 0, 86))),
        ('MC_SeedVault_CollarNote', note, offset(up_frame(door), (68, -236, 140))),
    )
    for label, data, frame in logs:
        document = structure.spawn(sub, actors, planet, label, u.JTSReadableDocument, frame, 'V2Core')
        shape(document.get_component_by_class(u.StaticMeshComponent), (0, 0, 0), (6, 38, 28), 'M_MP_PowerGold')
        setp(document, document=data, display_name=data.get_editor_property('title'))

    collar = asset(BP + 'BP_Key_Mars_TrackingCollar')
    default = u.get_default_object(collar.generated_class())
    assert str(default.get_editor_property('important_item_id')) == 'Mars_TrackingCollar'
    setp(default, pickup_notice=COLLAR_NOTICE)
    save(collar)
    assert actors['MC_Encounter_Tuantuan'].get_editor_property('reward_class') == collar.generated_class()
    assert str(actors['MC_Noctis_Waypoint'].get_editor_property('coordinate_id')) == 'Mars_Noctis'

    all_actors = sub.get_all_level_actors()
    for label in ['MC_Hub_StatusPillar', 'MC_V2_B3_CommunicatorRecovery', *(row[0] for row in logs),
                  *(actor.get_actor_label() for actor in overlays)]:
        assert sum(actor.get_actor_label() == label for actor in all_actors) == 1, label
    assert structure.planet_signature(planet) == signature
    assert levels.save_current_level()
    u.log('MARS_V2_CORE_SAVED sectors=3 terminals=4 cables=3 pillars=1 notes=2 collar_reward=verified noctis_waypoint=verified')


if __name__ == '__main__':
    author()
