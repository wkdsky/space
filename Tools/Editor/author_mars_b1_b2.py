"""Assemble the Mars B1/B2 MVP with the Unreal Editor Python commandlet."""
import hashlib
import json
import os
import sys
from collections import Counter
from math import isclose
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(u.Paths.project_dir()).resolve() / 'Tools/Editor'))
import rebuild_mars_station_structure as structure
from author_mars_underground_flow import MAP, asset, offset, save, setp
from author_mars_v2_core import up_frame

V = u.Vector
REF = '/Game/Space/Mars/RefAssets/'
PREFIX = 'MC_MVP_'
TAG = 'MarsB1B2MVP'
WINGS = ('B1', 'B2')
GATE_FLAG = 'Mars_B2_Restarted'
LOCAL = u.SplineCoordinateSpace.LOCAL
HALF_WIDTH, HALF_LENGTH = 2700, 3600
ZONE_CENTERS = [(x, y) for y in (-2400, 0, 2400) for x in (-1350, 1350)]
COLD_DOOR = (1390, 2500)
PLATFORM_SAC_BLAST_DAMAGE = 4.0




def supply(actor, item):
    actor.initialize_item(item)
    assert actor.get_item_type() == item
    return actor


def material(name, color, emission=0, opacity=None):
    path = REF + 'M_Mars_Bio_' + name
    obj = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else None
    if not obj:
        obj = u.AssetToolsHelpers.get_asset_tools().create_asset(
            path.rsplit('/', 1)[1], REF.rstrip('/'), u.Material, u.MaterialFactoryNew())
    graph = u.MaterialEditingLibrary
    graph.delete_all_material_expressions(obj)
    setp(obj, blend_mode=u.BlendMode.BLEND_OPAQUE if opacity is None else u.BlendMode.BLEND_TRANSLUCENT,
         shading_model=u.MaterialShadingModel.MSM_DEFAULT_LIT if opacity is None else u.MaterialShadingModel.MSM_UNLIT)

    def output(kind, key, value, channel, y):
        node = setp(graph.create_material_expression(obj, kind, -300, y), **{key: value})
        assert graph.connect_material_property(node, '', channel), (name, channel)

    vector = u.MaterialExpressionConstant3Vector
    channels = u.MaterialProperty
    if opacity is None:
        output(vector, 'constant', u.LinearColor(*color, 1), channels.MP_BASE_COLOR, 0)
        output(u.MaterialExpressionConstant, 'r', .64, channels.MP_ROUGHNESS, 130)
    if emission:
        output(vector, 'constant', u.LinearColor(*(c * emission for c in color), 1),
               channels.MP_EMISSIVE_COLOR, 240)
    if opacity is not None:
        output(u.MaterialExpressionConstant, 'r', opacity, channels.MP_OPACITY, 370)
    graph.recompile_material(obj)
    return obj


def mesh_part(component, mesh, mat, position, size, collision=None, rotation=None):
    component.set_relative_location(V(*position), False, False)
    component.set_relative_rotation(rotation or u.Rotator(), False, False)
    component.set_relative_scale3d(V(*(v / 100 for v in size)))
    component.set_static_mesh(mesh)
    component.set_material(0, mat)
    if collision is not None:
        component.set_collision_profile_name('BlockAll' if collision else 'NoCollision')
        if collision:
            component.set_collision_object_type(u.CollisionChannel.ECC_WORLD_STATIC)
    return component


def add_mesh_parts(bp, parts):
    """Reuse named SCS component templates when updating a prototype."""
    system = u.get_engine_subsystem(u.SubobjectDataSubsystem)
    data = u.SubobjectDataBlueprintFunctionLibrary
    handles = system.k2_gather_subobject_data_for_blueprint(bp)
    existing = {str(data.get_variable_name(data.get_data(h))): h for h in handles}
    for name, mesh, mat, pos, size, collision, rotation in parts:
        handle = existing.get(name)
        if handle is None:
            handle, reason = system.add_new_subobject(u.AddNewSubobjectParams(
                parent_handle=handles[0], new_class=u.StaticMeshComponent, blueprint_context=bp,
                skip_mark_blueprint_modified=True))
            assert data.is_handle_valid(handle), (name, str(reason))
            assert system.rename_subobject(handle, name), name
        component = data.get_associated_object(data.get_data(handle))
        assert isinstance(component, u.StaticMeshComponent), name
        component.set_mobility(u.ComponentMobility.MOVABLE)
        mesh_part(component, mesh, mat, pos, size, collision, rotation)


def prototype(name, parent, configure=None, parts=(), source=None, reference_tactics=False):
    path = REF + 'BP_Mars_' + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        bp = asset(path)
    elif source:
        bp = u.EditorAssetLibrary.duplicate_asset(source, path)
    else:
        factory = setp(u.BlueprintFactory(), parent_class=parent)
        bp = u.AssetToolsHelpers.get_asset_tools().create_asset(
            path.rsplit('/', 1)[1], REF.rstrip('/'), u.Blueprint, factory)
    assert bp, path
    if parts:
        add_mesh_parts(bp, parts)
    if reference_tactics:
        cdo = u.get_default_object(bp.generated_class())
        try:
            cdo.get_editor_property('TacticsTemplate')
        except Exception:
            library = u.BlueprintEditorLibrary
            value_type = library.get_object_reference_type(u.JTSCreatureTacticsComponent)
            assert library.add_member_variable(bp, 'TacticsTemplate', value_type), path
            library.compile_blueprint(bp)
    cdo = u.get_default_object(bp.generated_class())
    assert isinstance(cdo, parent), path
    if configure:
        configure(cdo)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    if configure:
        configure(u.get_default_object(bp.generated_class()))
    return bp


def make_assets(meshes):
    palette = {
        'Frame': ((.11, .17, .19), 0, None),
        'Tray': ((.22, .34, .19), 0, None),
        'Brick': ((.38, .25, .13), 0, None),
        'Press': ((.50, .40, .20), 0, None),
        'Barrier': ((.27, .36, .075), 0, None),
        'Sac': ((.38, .43, .08), 0, None),
        'Cloud': ((.32, .43, .30), .12, .16),
        'LowFog': ((.23, .31, .26), .10, .27),
        'Flow': ((.22, .34, .24), .12, .13),
        'GuideAir': ((.25, .48, .36), 0, None),
        'GuideRamp': ((.22, .37, .44), 0, None),
        'Work': ((.48, .31, .055), 0, None),
        'UV': ((.39, .17, 1), 1.8, None),
        'Switch': ((.25, .53, .88), .36, None),
        'Canopy': ((.11, .49, .20), 0, None),
        'Fruit': ((.97, .25, .084), 0, None),
        'ColdRoom': ((.28, .49, .57), 0, None),
        'CanopyFixture': ((.20, .26, .23), 0, None),
    }
    mats = {name: material(name, *values) for name, values in palette.items()}
    cube, sphere, cylinder = (meshes[key] for key in ('Cube', 'Sphere', 'Cylinder'))

    def part(name, mesh, mat, pos, size, collision=False, rotation=None):
        return name, mesh, mats[mat], pos, size, collision, rotation

    def fog_model(obj):
        obj.visual.set_static_mesh(None)

    cloud = prototype('SporeFogCloud', u.JTSSporeFogCloud, fog_model)

    def barrier_model(obj):
        mesh_part(obj.mesh, sphere, mats['Barrier'], (0, 0, 92), (320, 108, 220), True)
        setp(obj, fog_class=cloud.generated_class(), display_name='菌丝壁障', requires_mining_tool=True)
        setp(obj.health, max_health=36)

    def sac_model(obj):
        mesh_part(obj.mesh, sphere, mats['Sac'], (0, 0, 0), (68, 64, 76), False)
        setp(obj, fog_class=cloud.generated_class())

    def worklight_model(obj):
        mesh_part(obj.mesh, cube, mats['Work'], (0, 0, 126), (47, 24, 33))
        obj.light.set_relative_location(V(0, 0, 126), False, False)
        obj.light.set_light_color(u.LinearColor(1, .78, .18, 1))

    tripod = [
        part('LegA', cylinder, 'Frame', (17, 0, 50), (7, 7, 110), rotation=u.Rotator(pitch=18)),
        part('LegB', cylinder, 'Frame', (-9, 15, 50), (7, 7, 110),
             rotation=u.Rotator(pitch=18, yaw=120)),
        part('LegC', cylinder, 'Frame', (-9, -15, 50), (7, 7, 110),
             rotation=u.Rotator(pitch=18, yaw=-120)),
    ]

    def trap_model(obj):
        mesh_part(obj.mesh, cylinder, mats['UV'], (0, 0, 120), (32, 32, 62))
        obj.light.set_relative_location(V(0, 0, 120), False, False)
        obj.light.set_light_color(u.LinearColor(.38, .15, 1, 1))

    trap_parts = [
        part('Pedestal', cylinder, 'Frame', (0, 0, 44), (27, 27, 88)),
        part('Hood', cylinder, 'Frame', (0, 0, 154), (55, 55, 12)),
        part('Collector', cylinder, 'Frame', (0, 0, 85), (54, 54, 13)),
        *(part(f'Cage{index}', cylinder, 'Frame', (x, y, 119), (4, 4, 64))
          for index, (x, y) in enumerate(((21, 0), (0, 21), (-21, 0), (0, -21)))),
    ]

    def rack_parts(length, tiers):
        return [
            *(part(f'Upright{index}', cube, 'Frame', (x, y, 132), (12, 12, 264), True)
              for index, (x, y) in enumerate((x, y) for x in (-94, 94) for y in (-length / 2 + 6, length / 2 - 6))),
            part('KickPlate', cube, 'Frame', (0, 0, 30), (198, length, 50), True),
            *(part(f'Tray{index}', cube, 'Tray', (0, 0, z), (200, length, 18), True)
              for index, z in enumerate(tiers)),
        ]

    def tree_parts():
        return [
            part('Trunk', cylinder, 'Brick', (0, 0, 56), (28, 28, 112), True),
            part('Crown', sphere, 'Canopy', (0, 0, 147), (224, 210, 124)),
            part('CrownTip', sphere, 'Canopy', (-27, 21, 190), (130, 134, 80)),
            *(part(f'Fruit{index}', sphere, 'Fruit', (x, y, z), (25, 25, 27))
              for index, (x, y, z) in enumerate(((66, 66, 136), (-63, 74, 143), (-40, -85, 142),
                                                (64, -68, 148), (5, 100, 152)))),
        ]

    blueprints = {
        'cloud': cloud,
        'barrier': prototype('MyceliumBarrier', u.JTSMyceliumBarrier, barrier_model),
        'sac': prototype('SporeSac', u.JTSSporeSac, sac_model),
        'work': prototype('WorkLight', u.JTSWorkLight, worklight_model, tripod),
        'trap': prototype('InsectTrap', u.JTSInsectTrap, trap_model, trap_parts),
        'guide': prototype('FluorescentGuide', u.JTSFluorescentGuide,
                           parts=[part('Post', cylinder, 'GuideAir', (0, 0, 28), (20, 20, 56))]),
        'rack': prototype('CultivationRack', u.Actor, parts=rack_parts(400, (90, 177))),
        'planter': prototype('GreenhouseRack', u.Actor, parts=rack_parts(580, (73, 152, 232))),
        'tree': prototype('OrchardTree', u.Actor, parts=tree_parts()),
    }
    return mats, blueprints


def hovering_moth_mesh():
    source = asset('/Game/Space/Environment/MarsSystem/Chapter/Refined/SM_MP_Dust_Moth')
    path = REF + 'SM_Mars_GreenhouseMoth'
    mesh = asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else (
        u.EditorAssetLibrary.duplicate_asset(source.get_path_name(), path))
    assert mesh, path
    geometry = u.GeometryScript_AssetUtils
    dynamic, result = geometry.copy_mesh_from_static_mesh(
        source, u.DynamicMesh(), u.GeometryScriptCopyMeshFromAssetOptions(), u.GeometryScriptMeshReadLOD())
    assert result == u.GeometryScriptOutcomePins.SUCCESS, result
    # Native LightFlock instances use 20% of BodySize and keep their gameplay origin on the floor.
    dynamic.translate_mesh(V(0, 0, 1200))
    _, result = geometry.copy_mesh_to_static_mesh(
        dynamic, mesh, u.GeometryScriptCopyMeshToAssetOptions(), u.GeometryScriptMeshWriteLOD())
    assert result == u.GeometryScriptOutcomePins.SUCCESS, result
    return mesh


class Wing:
    def __init__(self, name, sub, actors, planet, meshes, mats):
        self.name = name
        self.sub, self.actors, self.planet = sub, actors, planet
        self.meshes, self.mats = meshes, mats
        self.floor = actors[f'MC_S22_{name}_Floor']
        self.frame = up_frame(self.floor, self.floor.get_actor_scale3d().z * 50)
        self.zone = actors[f'MC_{name}_Zone']
        self.terminal = actors[f'MC_{name}_ControlTerminal']
        self.airlock = self.local(actors[f'MC_S22_{name}_Airlock_Floor'])
        self.ramp = self.local(actors[f'MC_S22_{name}_ControlRamp_0_Floor'])
        assert self.floor in self.zone.get_editor_property('floor_actors')

    def local(self, actor):
        return self.frame.inverse_transform_location(actor.get_actor_location())

    def point(self, xyz):
        return self.frame.transform_location(V(*xyz))

    def spawn(self, label, cls, pos, yaw=0):
        actor = structure.spawn(self.sub, self.actors, self.planet, label, cls,
                                offset(self.frame, pos, yaw), 'BioMVP/' + self.name)
        actor.tags = list(dict.fromkeys([str(tag) for tag in actor.tags] + [TAG]))
        return actor

    def prop(self, label, cls, pos, yaw=0):
        return self.spawn(PREFIX + self.name + '_' + label, cls, pos, yaw)

    def block(self, label, pos, size, mat, collision=True, yaw=0):
        actor = self.prop(label, u.StaticMeshActor, pos, yaw)
        actor.set_actor_scale3d(V(*(dimension / 100 for dimension in size)))
        component = actor.static_mesh_component
        component.set_static_mesh(self.meshes['Cube'])
        component.set_material(0, self.mats[mat])
        component.set_collision_profile_name('BlockAll' if collision else 'NoCollision')
        return actor

    def move(self, label, pos):
        actor = self.actors[label]
        structure.attach(actor, offset(self.frame, pos), self.planet)
        return actor

    def settlement(self, label, cls, pos, count, radius, spacing):
        actor = self.move(label, pos) if label in self.actors else self.spawn(label, u.JTSPlanetEnemySettlement, pos)
        actor.tags = list(dict.fromkeys([str(tag) for tag in actor.tags] + ['Mars']))
        setp(actor, enemy_class=cls, enemy_count=count, spawn_radius=radius,
             minimum_spacing=spacing, maintain_population=False)
        return actor

    def resource(self, pos, radius, density):
        actor = self.move('MC_Resource_' + self.name, pos)
        assert isinstance(actor, u.JTSMoonResourceSpawner)
        setp(actor, coverage_planet=self.planet, radius=radius, override_coverage_radius=True,
             resource_density=density, override_primary_resource=True,
             primary_resource=u.JTSResourceType.ORGANIC if self.name == 'B1' else u.JTSResourceType.FOOD)
        return actor


def remove_retired_workshop_pipes(sub, actors):
    labels = sorted(label for label in actors if label.startswith('MC_R_B1_Pipe_'))
    for label in labels:
        assert sub.destroy_actor(actors[label]), label
        del actors[label]
    return labels


def workshop_platforms(w, sac_class):
    platforms = (
        (-540, -2890, 120), (440, -2020, 145), (-455, -1075, 126),
        (615, 280, 153), (-325, 1160, 134), (485, 2280, 142),
    )
    for index, (x, y, height) in enumerate(platforms, 1):
        w.block(f'Parkour_{index:02}', (x, y, height - 12), (235, 178, 24), 'Tray')
        w.block(f'ParkourTrim_{index:02}_Deck', (x, y, height + 1), (218, 160, 2), 'Press', False)
        for side in (-1, 1):
            w.block(f'ParkourTrim_{index:02}_{side + 1}', (x + 92 * side, y, height / 2 - 12),
                    (22, 152, height - 24), 'Frame')
        if index in (2, 4, 6):
            sac = w.prop(f'PlatformSac_{index:02}', sac_class, (x - 44, y + 27, height + 33))
            setp(sac, proximity_radius=108., blast_radius=245., blast_damage=PLATFORM_SAC_BLAST_DAMAGE)
            base = w.block(f'SacRoot_{index:02}', (x - 44, y + 27, height + 6), (85, 78, 12), 'Sac', False)
            base.set_actor_rotation(sac.get_actor_rotation(), False)


def author_workshop(w, classes):
    remove_retired_workshop_pipes(w.sub, w.actors)
    workshop_platforms(w, classes['sac'])

    racks = [(x, y) for x in (-2240, -1390, 1390, 2240)
             for y in (-2520, -1240, 1200, 2540) if (x, y) != (-1390, 2540)]
    for i, (x, y) in enumerate(racks, 1):
        rack = w.prop(f'Rack_{i:02}', classes['rack'], (x, y, 0))
        sac = w.prop(f'Sac_{i:02}', classes['sac'], (x + (115 if x < 0 else -115), y, 62))
        attach = u.AttachmentRule.KEEP_WORLD
        assert sac.attach_to_actor(rack, '', attach, attach, attach, False), sac.get_actor_label()
        if i == 1:
            sac = w.prop('Sac_16', classes['sac'], (x, y - 219, 58))
            assert sac.attach_to_actor(rack, '', attach, attach, attach, False)

    w.block('PressFloor', (0, 0, 1), (1600, 1600, 2), 'Press', False)
    w.block('BrickPress', (-625, -475, 55), (210, 190, 110), 'Frame')
    w.block('BrickPressPlaten', (-625, -475, 119), (180, 160, 18), 'Press')
    for stack, (x, y) in enumerate(((-640, -690), (-400, -620), (600, 480)), 1):
        for tier in range(3):
            for row in (-1, 1):
                w.block(f'Bricks_{stack}_{tier}_{row + 1}', (x + row * 32, y, 13 + tier * 24),
                        (62, 128, 23), 'Brick', yaw=3 * (tier - 1))

    for i, (x, y) in enumerate(((x, y) for x in (-1680, 1680)
                                 for y in (-3000, -1460, 0, 1460, 3000)), 1):
        w.prop(f'Barrier_{i:02}', classes['barrier'], (x, y, 0))

    for label, points, color in (
        ('Air', [(295, y) for y in (-360, -780, -1210, -1640, -2130)], 'GuideAir'),
        ('Ramp', [(16, 415), (-53, 785), (-190, 1100), (-450, 1320), (-595, 1650)], 'GuideRamp'),
    ):
        for i, (x, y) in enumerate(points, 1):
            guide = w.prop(f'Guide{label}_{i}', classes['guide'], (x, y, 0))
            setp(guide, uncharged_intensity=0)
            guide.get_component_by_class(u.StaticMeshComponent).set_material(0, w.mats[color])
            guide.light.set_relative_location(V(0, 0, 51), False, False)
            guide.light.set_light_color(u.LinearColor(.25, .95, .54, 1) if label == 'Air'
                                        else u.LinearColor(.22, .78, .97, 1))

    for i, (x, y) in enumerate(((-420, -3020), (525, -1390), (-780, 690), (510, 2450)), 1):
        w.prop(f'WorkLight_{i}', classes['work'], (x, y, 0))

    supply(w.prop('WaistLamp', u.JTSWorldPickupActor, (-246, -3990, 24)), u.JTSWorldPickupItemType.WAIST_LAMP)

    for i, points in enumerate((
        [(-1130, -1800), (-1130, -650), (-1110, 720), (-1120, 1810)],
        [(1120, 1810), (1130, 650), (1140, -720), (1100, -1810)],
        [(145, -1870), (175, -650), (180, 610), (-395, 1540)],
    ), 1):
        band = w.prop(f'FogBand_{i}', u.JTSFlowingFogBand, (0, 0, 0))
        band.path.set_spline_points([V(x, y, 96) for x, y in points], LOCAL, False)
        for j in range(len(points)):
            band.path.set_spline_point_type(j, u.SplinePointType.LINEAR, False)
        band.path.update_spline()
        setp(band.path, spline_has_been_edited=True)
        band.band_bounds.set_box_extent(V(230, 195, 94))
        band.visual.set_static_mesh(None)

    fog = w.move('MC_B1_Spores', (0, 0, 97.5))
    fog.bounds.set_box_extent(V(HALF_WIDTH, HALF_LENGTH, 97.5))
    setp(fog, completed_flag='Mars_B1_Restarted', damage_per_second=4.0, max_fog_top_height_cm=195)
    mesh_part(fog.visual, w.meshes['Cube'], w.mats['LowFog'], (0, 0, 0),
              (HALF_WIDTH * 2, HALF_LENGTH * 2, 195), False)
    fog.visual.set_visibility(True, True)
    setp(fog.visual, cast_shadow=False)
    w.settlement('MC_B1_Woodlice', classes['woodlouse'], (1210, -180, 16), 4, 260, 130)
    w.resource((-1070, 240, 16), 240, 28)


def author_cold_room(w):
    # The west wall opens onto the orchard path, with its leaves sliding behind the fixed jambs.
    x1, x2, y1, y2 = COLD_DOOR[0], 2530, 1900, 3370
    mx, my, door_y = (x1 + x2) / 2, (y1 + y2) / 2, COLD_DOOR[1]
    width, height, thick, doorway, head = x2 - x1, 330, 22, 228, 245
    for edge, y in (('South', y1), ('North', y2)):
        w.block('ColdWall' + edge, (mx, y, height / 2), (width + thick, thick, height), 'ColdRoom')
    w.block('ColdWallEast', (x2, my, height / 2), (thick, y2 - y1, height), 'ColdRoom')
    for edge, start, end in (('South', y1, door_y - doorway / 2), ('North', door_y + doorway / 2, y2)):
        w.block('ColdJamb' + edge, (x1, (start + end) / 2, height / 2),
                (thick, end - start, height), 'ColdRoom')
    w.block('ColdRoof', (mx, my, height + 10), (width + thick, y2 - y1 + thick, 20), 'ColdRoom')
    w.block('ColdFloor', (mx, my, -6), (width, y2 - y1, 12), 'Frame', False)

    door = w.prop('ColdDoor', u.JTSAutomaticAccessDoor, (x1 - 15, door_y, 0), 180)
    cube = w.meshes['Cube']
    for side, leaf in ((-1, door.left_leaf), (1, door.right_leaf)):
        mesh_part(leaf, cube, w.mats['ColdRoom'], (0, side * doorway / 4, head / 2),
                  (14, doorway / 2 + 2, head), True)
    mesh_part(door.frame, cube, w.mats['Frame'], (0, 0, (head + height) / 2),
              (45, doorway + 20, height - head), True)
    mesh_part(door.reader, cube, w.mats['Frame'], (40, 115, 116), (22, 32, 40), True)
    mesh_part(door.status_light, cube, w.mats['Work'], (53, 115, 122), (4, 18, 14), False)
    setp(door, display_name='温室冷库', locked_prompt='等待温室重启解锁冷库',
         authorized_prompt='温室已重启 · 靠近开启冷库', require_manual_activation=False,
         detection_center=V(0, 0, head / 2), activation_half_extents=V(220, 118, 135),
         safety_half_extents=V(95, 103, 117), leaf_travel=V(0, doorway / 2 + 7, 0),
         locked_material=w.mats['Work'], authorized_material=w.mats['GuideAir'])
    structure.requirements(door, [GATE_FLAG])
    w.resource((2020, 3020, 18), 205, 46)
    for index, y in enumerate((2340, 2460, 2580), 1):
        for label, x, item in (('Food', 1880, u.JTSWorldPickupItemType.FOOD),
                               ('Water', 2090, u.JTSWorldPickupItemType.WATER)):
            supply(w.prop(f'Supply_{label}_{index}', u.JTSWorldPickupActor, (x, y, 24)), item)


def author_greenhouse(w, classes):
    setp(w.zone, room_wide_lamp_attraction=True)
    for i, (x, y) in enumerate([(x, y) for x in (-2030, 2030) for y in (-2330, -1040, 760)]
                                + [(-2030, 2450)], 1):
        w.prop(f'Rack_{i:02}', classes['planter'], (x, y, 0))
    for i, (x, y) in enumerate(((x, y) for x in (-520, 520) for y in (-760, -215, 330, 870)), 1):
        w.prop(f'Tree_{i:02}', classes['tree'], (x, y, 0), yaw=i * 47 % 360)

    for zone_index, (x, y) in enumerate(ZONE_CENTERS):
        zone = w.prop(f'LightZone_{zone_index}', u.JTSGreenhouseLightZone, (x, y, 600))
        setp(zone, zone_index=zone_index, cycle_in_idle=False)
        zone.bounds.set_box_extent(V(900, 1200, 600))
        zone.light.set_relative_location(V(0, 0, 305), False, False)
        setp(zone.light, attenuation_radius=1620, intensity=55000)
        w.block(f'CeilingPanel_{zone_index}', (x, y, 1169), (1780, 2380, 6), 'CanopyFixture', False)

        side = 1 if x < 0 else -1
        switch_x, switch_y = x + side * 560, y - 560
        w.block(f'SwitchStand_{zone_index}', (switch_x - side * 24, switch_y, 63),
                (30, 38, 126), 'Frame')
        switch = w.prop(f'Switch_{zone_index}', u.JTSLightSwitchBox, (switch_x, switch_y, 121))
        mesh_part(switch.mesh, w.meshes['Cube'], w.mats['Switch'], (0, 0, 0), (22, 42, 36), True)
        setp(switch, zone=zone)

    for i, (x, y) in enumerate(((-2280, -3030), (2280, -3030), (-2280, 3100), (2370, 1490)), 1):
        w.prop(f'InsectTrap_{i}', classes['trap'], (x, y, 0))
    author_cold_room(w)
    w.settlement('MC_B2_Moths', classes['moth'], (63, 230, 370), 3, 245, 145)
    w.settlement('MC_B2_Woodlice', classes['woodlouse'], (-1040, 1530, 15), 2, 195, 130)


def assert_clear(wing, name, points, radius=65):
    for start, end in zip(points, points[1:]):
        hit = structure.trace(wing.planet.get_world(), wing.point(start), wing.point(end), radius=radius)
        assert not hit, (wing.name, name, start, end, hit[9].get_actor_label() if hit and hit[9] else hit)


def verify_access(wing, actors):
    x, y = round(wing.airlock.x), round(wing.airlock.y)
    for side in (-140, 0, 140):
        assert_clear(wing, 'airlock', [(x + side, y - 370, 115), (x + side, -3580, 115)], 45)
    ramp_x, ramp_y = round(wing.ramp.x), round(wing.ramp.y)
    assert_clear(wing, 'central walking route', [(x, -3520, 115), (100, -3470, 115), (100, 2960, 115), (ramp_x, 2960, 115)], 46)
    ramp = actors[f'MC_S22_{wing.name}_ControlRamp_0_Floor']
    top = ramp.get_actor_location() + ramp.get_actor_up_vector() * (50 * ramp.get_actor_scale3d().z)
    q = wing.frame.inverse_transform_location(top)
    desk = wing.local(wing.terminal)
    assert_clear(wing, 'control ramp', [(ramp_x, 2930, 115), (q.x, q.y, q.z + 115),
                 (ramp_x, 3680, desk.z + 115)], 42)
    floor_hit = structure.trace(wing.planet.get_world(), wing.point((50, -1350, 120)), wing.point((50, -1350, -20)))
    assert floor_hit and floor_hit[9] == wing.floor, (wing.name, 'floor collision probe')


def verify_open_spawn_area(wing, label, radius, clearance):
    q = wing.local(wing.actors[label])
    for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1),
                   (.707, .707), (-.707, .707), (.707, -.707), (-.707, -.707)):
        x, y = q.x + dx * radius, q.y + dy * radius
        assert_clear(wing, label, [(x, y, clearance + 12), (x, y, 160)], clearance)


def verify(wings):
    sub, actors, _ = structure.context()
    expected = {
        'B1': {'Rack': 15, 'Sac': 16, 'Barrier': 10, 'GuideAir': 5, 'GuideRamp': 5,
               'WorkLight': 4, 'FogBand': 3, 'Bricks': 18, 'PressFloor': 1, 'BrickPress': 1,
               'BrickPressPlaten': 1, 'Parkour': 6, 'ParkourTrim': 18, 'PlatformSac': 3, 'SacRoot': 3, 'WaistLamp': 1},
        'B2': {'Rack': 7, 'Tree': 8, 'LightZone': 6, 'Switch': 6, 'CeilingPanel': 6,
               'InsectTrap': 4, 'ColdWallSouth': 1, 'ColdWallNorth': 1, 'ColdWallEast': 1,
               'ColdJambSouth': 1, 'ColdJambNorth': 1, 'ColdRoof': 1, 'ColdFloor': 1, 'ColdDoor': 1, 'Supply': 6, 'SwitchStand': 6},
    }
    counts = {name: Counter() for name in WINGS}
    snapshot = {}
    wing_prefixes = tuple(f'{PREFIX}{name}_' for name in WINGS)
    for a in sub.get_all_level_actors():
        label = a.get_actor_label()
        if not label.startswith(wing_prefixes):
            continue
        assert label not in snapshot, ('duplicate label', label)
        assert TAG in map(str, a.tags), label
        name, rest = label[len(PREFIX):].split('_', 1)
        counts[name][rest.split('_')[0]] += 1
        wing = wings[name]
        parent = a.get_attach_parent_actor()
        assert parent, label
        local = wing.local(a)
        assert abs(local.x) < HALF_WIDTH and -4200 < local.y < HALF_LENGTH and -10 <= local.z <= 1200, (label, local)
        if rest.startswith('Parkour_'):
            assert str(a.static_mesh_component.get_collision_profile_name()) == 'BlockAll'
            top = local.z + a.get_actor_scale3d().z * 50
            assert 100 <= top <= 160, (label, top)
        record = [a.get_class().get_path_name(), structure.vec(local),
                  parent.get_actor_label() if parent != wing.planet else 'Mars']
        if isinstance(a, (u.JTSSporeSac, u.JTSMyceliumBarrier)):
            fog_class = a.get_editor_property('fog_class')
            assert fog_class and fog_class.get_path_name().startswith(REF + 'BP_Mars_SporeFogCloud'), (
                label, fog_class, a.get_class().get_path_name(),
                u.get_default_object(a.get_class()).get_editor_property('fog_class'))
            assert a.mesh.static_mesh and a.mesh.get_material(0)
            if rest.startswith('Sac_'):
                assert parent.get_actor_label().startswith(PREFIX + 'B1_Rack_')
                assert a.get_distance_to(parent) < 300
            record.append(fog_class.get_path_name())
        elif isinstance(a, u.JTSFlowingFogBand):
            path = a.path
            assert path.get_number_of_spline_points() == 4 and path.get_spline_length() > 2800
            assert not a.visual.static_mesh and a.band_bounds.get_unscaled_box_extent().y >= 190
            record.append([structure.vec(path.get_location_at_spline_point(i, LOCAL)) for i in range(4)])
        elif isinstance(a, (u.JTSWorkLight, u.JTSInsectTrap, u.JTSFluorescentGuide)):
            assert a.light and all(c.static_mesh for c in a.get_components_by_class(u.StaticMeshComponent))
            assert len(a.get_components_by_class(u.StaticMeshComponent)) == (
                4 if isinstance(a, u.JTSWorkLight) else 8 if isinstance(a, u.JTSInsectTrap) else 1), label
        snapshot[label] = record
    assert counts == expected, (counts, expected)

    greenhouse = wings['B2']
    covered_volume = 0
    for index in range(6):
        zone = actors[f'{PREFIX}B2_LightZone_{index}']
        switch = actors[f'{PREFIX}B2_Switch_{index}']
        assert isinstance(switch, u.JTSLightSwitchBox) and switch.get_editor_property('zone') == zone
        assert isinstance(zone, u.JTSGreenhouseLightZone) and zone.get_editor_property('zone_index') == index
        center, extent = greenhouse.local(zone), zone.bounds.get_unscaled_box_extent()
        assert structure.vec(center) == [*ZONE_CENTERS[index], 600]
        assert structure.vec(extent) == [900, 1200, 600] and not zone.get_editor_property("cycle_in_idle")
        snapshot[zone.get_actor_label()].append([index, structure.vec(extent), switch.get_actor_label()])
        covered_volume += extent.x * extent.y * extent.z * 8
    assert isclose(covered_volume, 6 * 1800 * 2400 * 1200)

    door = actors[PREFIX + 'B2_ColdDoor']
    rules = door.conditions.get_editor_property('requirements')
    assert isinstance(door, u.JTSAutomaticAccessDoor) and not door.get_editor_property('require_manual_activation')
    assert [(r.source, str(r.id)) for r in rules] == [(u.JTSFacilityFact.FLAG, GATE_FLAG)]
    assert str(door.get_editor_property('locked_prompt')) == '等待温室重启解锁冷库'
    closed = structure.trace(greenhouse.planet.get_world(), greenhouse.point((COLD_DOOR[0] - 170, COLD_DOOR[1], 110)),
                             greenhouse.point((COLD_DOOR[0] + 120, COLD_DOOR[1], 110)), radius=20)
    assert closed and closed[9] == door, ('cold door must physically close entrance', closed,
        [(greenhouse.frame.inverse_transform_location(c.get_world_location()).to_tuple(),
          str(c.get_collision_enabled())) for c in (door.left_leaf, door.right_leaf)])
    snapshot[door.get_actor_label()].append(GATE_FLAG)

    fog = actors['MC_B1_Spores']
    fog_center, fog_extent = wings['B1'].local(fog), fog.bounds.get_unscaled_box_extent()
    assert structure.vec(fog_center) == [0, 0, 97.5] and structure.vec(fog_extent) == [2700, 3600, 97.5]
    assert fog.visual.is_visible() and fog.get_editor_property('max_fog_top_height_cm') == 195
    platforms = [wings['B1'].local(actors[f'{PREFIX}B1_Parkour_{i:02}']) for i in range(1, 7)]
    assert all((b - a).length() >= 700 for a, b in zip(platforms, platforms[1:]))
    snapshot['MC_B1_Spores'] = [structure.vec(fog_center), structure.vec(fog_extent)]
    checked_species = set()
    for name, count, tactic in (('MC_B1_Woodlice', 4, u.JTSCreatureTactic.ROLL),
                               ('MC_B2_Moths', 3, u.JTSCreatureTactic.LIGHT_FLOCK),
                               ('MC_B2_Woodlice', 2, u.JTSCreatureTactic.ROLL)):
        assert sum(a.get_actor_label() == name for a in sub.get_all_level_actors()) == 1, name
        a = actors[name]
        species = a.get_editor_property('enemy_class')
        cdo = u.get_default_object(species)
        component = cdo.get_component_by_class(u.JTSCreatureTacticsComponent)
        actual = component.get_editor_property('tactic')
        assert actual == tactic and a.get_editor_property('enemy_count') == count, (name, actual, count)
        assert component.get_editor_property('body_mesh'), name
        if species not in checked_species:
            probe = sub.spawn_actor_from_class(species, a.get_actor_location(), a.get_actor_rotation(), transient=True)
            assert probe, name
            try:
                tactics = probe.get_components_by_class(u.JTSCreatureTacticsComponent)
                assert len(tactics) == 1 and tactics[0].get_editor_property('tactic') == tactic, (name, tactics)
            finally:
                assert sub.destroy_actor(probe), name
            checked_species.add(species)
        wing, radius = wings[name[3:5]], a.get_editor_property('spawn_radius')
        verify_open_spawn_area(wing, name, radius, 38)
        snapshot[name] = [structure.vec(wing.local(a)), radius, count, str(tactic)]

    for name, resource in zip(WINGS, (u.JTSResourceType.ORGANIC, u.JTSResourceType.FOOD)):
        wing, label = wings[name], 'MC_Resource_' + name
        a = actors[label]
        radius = a.get_editor_property('radius')
        density = a.get_editor_property('resource_density')
        assert a.get_editor_property('primary_resource') == resource and density > 0
        verify_open_spawn_area(wing, label, radius, 25)
        verify_access(wing, actors)
        snapshot[label] = [structure.vec(wing.local(a)), radius, density, str(resource)]

    digest = hashlib.sha256(json.dumps(snapshot, sort_keys=True).encode()).hexdigest()
    u.log(f'MARS_B1B2_VERIFIED counts={json.dumps(counts, sort_keys=True)} '
          f'MVP_total={sum(sum(counter.values()) for counter in counts.values())} '
          f'switches=0..5 approaches=B1,B2 cold_gate={GATE_FLAG} digest={digest}')
    return digest


def old_props(actors):
    legacy = {f'MC_R_{wing}_Machine_{side}{i}' for wing in WINGS for side in (-1, 1) for i in range(5)}
    legacy.update(f'MC_R_{wing}_WorkLight{i}' for wing in WINGS for i in range(3))
    legacy.update(f'MC_R_{wing}_{prop}' for wing in WINGS for prop in ('Desk', 'Storage'))
    legacy.update(f'MC_R_B1_Spores_{x}_{y}' for x in (-600, 0, 600) for y in (-850, 0, 850))
    return [a for label, a in actors.items() if label in legacy or label.startswith(
        (PREFIX + 'B1_', PREFIX + 'B2_')) and TAG in map(str, a.tags)]


def protected_state(actor):
    pose = actor.get_actor_transform()
    rotation = pose.rotation
    return (actor.get_path_name(), structure.vec(pose.translation), structure.vec(actor.get_actor_scale3d()),
            tuple(round(v, 9) for v in (rotation.x, rotation.y, rotation.z, rotation.w)))


def author():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_path_name().split('.')[0] != MAP:
        assert levels.load_level(MAP), MAP
    sub, actors, planet = structure.context()
    protected = {k: protected_state(a) for k, a in actors.items()
                 if k.startswith('MC_S22_') or 'Airlock' in k or k in {f'MC_{w}_ControlTerminal' for w in WINGS}}
    planets = {str(a.get_planet_id()): structure.planet_signature(a) for a in actors.values()
               if isinstance(a, u.JTSPlanetAnchor) and str(a.get_planet_id()) in ('Mars', 'MarI', 'MarII')}
    assert set(planets) == {'Mars', 'MarI', 'MarII'}, planets.keys()
    inputs = ('MC_B1_Spores', 'MC_B1_Woodlice', 'MC_B2_Moths', 'MC_Resource_B1', 'MC_Resource_B2')
    for label in inputs:
        assert label in actors, label

    meshes = {name: asset('/Engine/BasicShapes/' + name) for name in ('Cube', 'Sphere', 'Cylinder')}
    previous = None
    if os.environ.get('MARS_B1B2_RECHECK') == '1':
        previous = verify({name: Wing(name, sub, actors, planet, meshes, {}) for name in WINGS})
    removal = old_props(actors)
    u.log(f'MARS_B1B2_CLEANUP owned={sum(a.get_actor_label().startswith(PREFIX) for a in removal)} '
          f'legacy={sum(not a.get_actor_label().startswith(PREFIX) for a in removal)}')
    # Remove the attached sacs before their racks.
    for a in sorted(removal, key=lambda a: not isinstance(a, u.JTSSporeSac)):
        label = a.get_actor_label()
        assert label not in protected and sub.destroy_actor(a), label
        del actors[label]

    mats, bps = make_assets(meshes)
    moth_mesh = hovering_moth_mesh()
    woodlouse_mesh = asset('/Game/Space/Environment/MarsSystem/Chapter/Refined/SM_MP_Woodlouse')
    for key, name, marker, behavior in (('woodlouse', 'Woodlouse', 'MC_B1_Woodlice', u.JTSCreatureTactic.ROLL),
                                        ('moth', 'Moth', 'MC_B2_Moths', u.JTSCreatureTactic.LIGHT_FLOCK)):
        source = '/Game/Space/Blueprints/Planets/Mars/Chapter/BP_Mars_' + name
        assert isinstance(actors[marker], u.JTSPlanetEnemySettlement), marker

        def configure(cdo):
            component = cdo.get_component_by_class(u.JTSCreatureTacticsComponent)
            setp(cdo, TacticsTemplate=component)
            moth = behavior == u.JTSCreatureTactic.LIGHT_FLOCK
            mesh = moth_mesh if moth else woodlouse_mesh
            setp(component, tactic=behavior, passive=False, body_mesh=mesh,
                 body_material=mesh.get_material(0), body_size=V(.75, .75, .75) if moth else V(1, 1, 1),
                 body_offset=V(0, 0, 0), attack_speed=340 if moth else 285, damage=2 if moth else 8,
                 detect_radius=1500 if moth else 1100)

        bps[key] = prototype(name + 'B1B2', u.JTSPlanetSurfaceCreature, configure,
                             source=source, reference_tactics=True)

    # The shared scripts are used only for helpers. Build classes before reacquiring live actor references.
    sub, actors, planet = structure.context()
    classes = {key: bp.generated_class() for key, bp in bps.items()}
    wings = {name: Wing(name, sub, actors, planet, meshes, mats) for name in WINGS}
    author_workshop(wings['B1'], classes)
    author_greenhouse(wings['B2'], classes)
    digest = verify(wings)

    _, saved_actors, _ = structure.context()
    assert set(protected) <= saved_actors.keys()
    changed = [k for k, record in protected.items() if protected_state(saved_actors[k]) != record]
    assert not changed, ('protected actors moved', changed)
    assert planets == {str(a.get_planet_id()): structure.planet_signature(a) for a in saved_actors.values()
                       if isinstance(a, u.JTSPlanetAnchor) and str(a.get_planet_id()) in planets}
    if previous is not None:
        assert previous == digest, (previous, digest)
        u.log(f'MARS_B1B2_IDEMPOTENT reload_and_rebuild={digest}')
    for obj in (*mats.values(), *bps.values(), moth_mesh):
        save(obj)
    assert levels.save_current_level(), MAP
    u.log(f'MARS_B1B2_SAVED map={MAP} assets={len(mats) + len(bps) + 1} protected={len(protected)} planets=3')


if __name__ == '__main__':
    author()
