"""Capture the Mars v3 chapter in PIE. Run with py in the L_SpaceWorld editor console.

Assemble the panoramic Hub, BR and post-kill views afterward
with Python and Pillow: python Tools/Editor/audit_mars_v3_step6_pie.py --compose
"""
import hashlib
import json
import math
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / 'Saved/Screenshots/MarsV3_Step6'
FRAMES = OUT.parents[1] / 'MarsV3Step6CaptureFrames'
NAMES = (
    '01_MarsV3_Unpowered_Hub_72deg_RedAlerts_BMGreen.png',
    '02_MarsV3_BM_Loop_Lit_Island_And_Turners.png',
    '03_MarsV3_BR_Unlocked_GreenSign_TornSeal_IntoArena.png',
    '04_MarsV3_PostKill_CollarSilentNoctis_BreachOpen_GridBUGs.png',
)
PLANET_SIGNATURE = '4fc15e098d49215fdeb8877fac7ac38818f4d740fd2708a06bce62e6b6508251'


def compose():
    from PIL import Image

    # The central lift occludes a single viewpoint. Keep the five 72-degree bearings
    # in order and use actual outward-facing views from immediately outside the lift.
    width, height, gap = 650, 650, 4
    panorama = Image.new('RGB', (5 * width + 4 * gap, height), '#101318')
    for index in range(5):
        with Image.open(FRAMES / f'hub_{index}.png') as source:
            left = (source.width - source.height) // 2
            panel = source.crop((left, 0, left + source.height, source.height))
            panorama.paste(panel.resize((width, height), Image.Resampling.LANCZOS), (index * (width + gap), 0))
    # B2 descends below the Hub sightline. Include its actual door below its sign.
    with Image.open(FRAMES / 'b2_door.png') as source:
        panorama.paste(source.resize((320, 180), Image.Resampling.LANCZOS), (2 * (width + gap) + 165, 462))
    panorama.save(OUT / NAMES[0])

    for output, names in ((2, ('br_hub', 'br_arena')), (3, ('collar', 'breach', 'guidance'))):
        spread = Image.new('RGB', (len(names) * 1200 + (len(names) - 1) * gap, 675), '#101318')
        for index, name in enumerate(names):
            with Image.open(FRAMES / f'{name}.png') as photo:
                spread.paste(photo.resize((1200, 675), Image.Resampling.LANCZOS), ((1200 + gap) * index, 0))
        spread.save(OUT / NAMES[output])


if __name__ == '__main__' and '--compose' in sys.argv:
    compose()
    raise SystemExit

import time
import traceback
import uuid

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_mars_v3_step1_pie import EDITOR, LEVEL, frame_camera, spawn
from audit_mars_v3_step5_pie import command, wait_for
import author_mars_v3_step1 as design
from author_mars_v3_step4 import AUTH, OPEN
from author_mars_v3_step5 import COLLAR, DIRECTOR, NOCTIS, WALL

V = u.Vector
SOLAR = 'Mars_Power'


def labels(world):
    return {a.get_actor_label(): a for a in u.GameplayStatics.get_all_actors_of_class(world, u.Actor)}


def verify_planet():
    _, _, planet = design.station.context()
    signature = design.station.planet_signature(planet)
    fingerprint = hashlib.sha256(json.dumps(signature, sort_keys=True).encode()).hexdigest()
    assert fingerprint == PLANET_SIGNATURE, (fingerprint, signature)
    return fingerprint


def capture(server, client, host_pc, peer_pc, expedition):
    actors = labels(server)
    hub, rooms, halls = design.current_layout(actors)
    bm, br = rooms['BM'], rooms['BR']
    wall, director, encounter = (actors[key] for key in (WALL, DIRECTOR, 'MC_Encounter_Tuantuan'))
    island, power, hopper = (actors['MC_V3_BM_' + name] for name in ('ControlIsland', 'PowerButton_1', 'Intake_01'))
    terminal, door = (actors[key] for key in ('MC_BM_ControlTerminal', 'MC_BR_Door'))
    client_door = labels(client)['MC_BR_Door']
    state, client_state = (u.GameplayStatics.get_game_state(world) for world in (server, client))
    host, peer = host_pc.get_controlled_pawn(), peer_pc.get_controlled_pawn()
    inventory = host.get_component_by_class(u.JTSInventoryComponent)
    interaction = host.get_component_by_class(u.InteractionComponent)
    camera = spawn(server, u.CameraActor, u.Transform())
    planet = director.get_editor_property('planet')
    for pawn in (host, peer):
        pawn.set_gameplay_planet(planet)
        pawn.initialize_planet_frame()
        pawn.get_component_by_class(u.CharacterMovementComponent).disable_movement()
        pawn.get_health_component().set_invulnerable(True)
        pawn.set_actor_hidden_in_game(True)

    def place(pawn, frame, offset):
        pawn.set_actor_location_and_rotation(frame.transform_location(V(*offset)), frame.rotation.rotator(), False, True)

    def view(frame, eye, target, fov, exposure):
        frame_camera(host_pc, camera, frame, eye, target, fov, exposure)

    def shot(path):
        path.unlink(missing_ok=True)
        command(server, f'JTS.Mars.BM.AuditScreenshot "{path.as_posix()}"', host_pc)
        yield from wait_for(lambda: path.is_file() and path.stat().st_size > 10000, path.name, 24, .06)

    def select_communicator():
        for slot in range(8):
            if inventory.get_item_at_slot(slot).item_id == u.JTSItemId.PORTABLE_COMMUNICATOR:
                assert inventory.select_quickbar_slot(slot)
                return
        raise AssertionError('PortableCommunicator is missing')

    def light_waist_lamp(slot):
        assert inventory.select_quickbar_slot(slot), 'Select WaistLamp'
        if not inventory.is_waist_lamp_equipped():
            inventory.request_toggle_waist_lamp()
        assert inventory.is_waist_lamp_equipped(), 'WaistLamp before aggregation'

    def press(device, key):
        interaction.refresh_interactable()
        assert interaction.get_current_interactable() == device, device.get_actor_label()
        command(server, 'JTS.Mars.Step4.Key ' + key, host_pc)

    command(server, 'r.MotionBlurQuality 0', host_pc)
    command(server, 'r.BloomQuality 3', host_pc)
    command(server, 'JTS.Mars.BM.AuditClearLoadouts', host_pc)
    assert expedition.begin_new_expedition_in_slot(4, 'Mars v3 Step 6 showcase')
    expedition.set_facility_flag(SOLAR)
    place(peer, rooms['B3'], (330, -560, 100))
    mains = [a.get_component_by_class(u.LightComponent) for a in actors.values()
             if design.MAIN_LIGHT_TAG in map(str, a.tags)]
    assert len(mains) == 48 and not any(c.is_visible() for c in mains)
    assert not wall.active and wall.mesh.get_collision_profile_name() == 'BlockAll'
    for index, wing in enumerate(design.WINGS):
        sign = actors[f'MC_R2_Hub_{wing}_Neon']
        assert sign.neon.get_material(0).get_name().endswith('ClearedGreen' if wing == 'BM' else 'LockedRed')
        yaw = math.radians(index * 72)
        forward = (math.cos(yaw), math.sin(yaw))
        view(hub, (405 * forward[0], 405 * forward[1], 248),
             (1000 * forward[0], 1000 * forward[1], 340), 97, -1.25)
        yield .5
        yield from shot(FRAMES / f'hub_{index}.png')

    approach, _, up = halls['B2'][-3]
    b2_door = actors['MC_B2_LabAccess']
    view(rooms['B2'], rooms['B2'].inverse_transform_location(approach + up * 162).to_tuple(),
         rooms['B2'].inverse_transform_location(b2_door.get_actor_location() + up * 165).to_tuple(), 73, -.45)
    yield .4
    yield from shot(FRAMES / 'b2_door.png')

    place(host, hopper.get_actor_transform(), (175, 0, 88))
    assert inventory.try_add_item_by_id(u.JTSItemId.VERMICAKE, 12)
    yield from wait_for(lambda: inventory.get_item_count(u.JTSItemId.VERMICAKE) == 0, 'Hopper intake')
    place(host, power.get_actor_transform(), (120, 0, -14))
    assert power.can_execute_interaction(host)
    power.interact(host)
    assert island.get_battery().powered and all(c.is_visible() for c in mains)
    assert wall.mesh.is_visible() and not wall.active
    fill = actors['MC_V3_Main_Hub'].get_component_by_class(u.LightComponent)
    assert not fill.get_editor_property('cast_shadows'), 'Saved Hub fill polish is missing'
    view(bm, (-555, -870, 335), (950, 1020, 163), 94, .55)
    yield 1.0
    yield from shot(OUT / NAMES[1])

    assert inventory.try_add_item_by_id(u.JTSItemId.PORTABLE_COMMUNICATOR, 1)
    assert inventory.try_add_item_by_id(u.JTSItemId.WAIST_LAMP, 1)
    lamp_slot = next(slot for slot in range(8) if inventory.get_item_at_slot(slot).item_id == u.JTSItemId.WAIST_LAMP)
    light_waist_lamp(lamp_slot)
    select_communicator()
    for index in range(1, 4):
        source = actors[f'MC_B{index}_ControlTerminal']
        place(host, source.get_actor_transform(), (0, -230, 105))
        source.set_editor_property('read_seconds', .8)
        source.set_external_speed_multiplier(1.)
        assert source.can_execute_interaction(host), source.get_actor_label()
        source.interact(host)
        yield from wait_for(source.is_online, f'B{index} credential')
        if source.get_docked_item().item_id != u.JTSItemId.NONE:
            yield from wait_for(lambda: source.can_execute_interaction(host), f'B{index} cradle release')
            source.interact(host)
        select_communicator()

    frame = terminal.get_actor_transform()
    place(host, frame, (0, -230, 105))
    view(frame, (0, -230, 159), (0, 26, 143), 65, .2)
    yield .3
    press(terminal, 'E')
    yield from wait_for(lambda: terminal.get_aggregation_source_count() == 3 and terminal.is_aggregation_screen_on(),
                        'BM schematic')
    yield .5
    light_waist_lamp(lamp_slot)
    press(terminal, 'F')
    yield from wait_for(terminal.is_aggregation_authorized, 'F activation')
    assert inventory.is_waist_lamp_equipped()
    press(terminal, 'E')
    yield from wait_for(lambda: inventory.get_item_count(u.JTSItemId.PORTABLE_COMMUNICATOR) == 1, 'Retrieve communicator')
    select_communicator()

    frame = door.get_actor_transform()
    reader = frame.inverse_transform_location(u.SystemLibrary.get_component_bounds(door.reader)[0])
    eye = (reader.x + 112, reader.y, reader.z + 24)
    place(host, frame, (eye[0], eye[1], eye[2] - 54))
    view(frame, eye, reader.to_tuple(), 62, 1.)
    host.set_actor_rotation(camera.get_actor_rotation(), True)
    yield .3
    seal = V(*door.exterior_seal.get_editor_property('relative_location').to_tuple())
    closed_leaf = V(*door.left_leaf.get_editor_property('relative_location').to_tuple())
    press(door, 'E')
    yield from wait_for(lambda: door.open and client_door.open and not client_door.exterior_seal.is_visible(), 'BR reader and seal')
    assert (door.exterior_seal.get_editor_property('relative_location') - seal).length() > 1.
    assert OPEN in map(str, client_state.facility_flag_ids)
    assert actors['MC_R2_Hub_BR_Neon'].neon.get_material(0).get_name().endswith('ClearedGreen')
    # Keep the door's presence sensor occupied while the camera switches to the arena.
    place(peer, frame, (0, 0, 110))
    open_leaf = closed_leaf - door.get_editor_property('leaf_travel')
    yield from wait_for(lambda: (door.left_leaf.get_editor_property('relative_location') - open_leaf).length() < 1.,
                        'BR door leaves fully open')
    view(hub, (430, 0, 265), (1180, 0, 580), 94, .27)
    yield .65
    yield from shot(FRAMES / 'br_hub.png')

    place(host, br, (-340, -340, 100))
    yield from wait_for(lambda: encounter.active_boss is not None, 'Tuantuan did not wake')
    boss = encounter.active_boss
    target = br.inverse_transform_location(boss.get_actor_location())
    view(br, (-120, -1710, 205), (target.x, target.y, target.z + 40), 70, .75)
    yield .65
    yield from shot(FRAMES / 'br_arena.png')
    place(peer, rooms['B3'], (330, -560, 100))

    # Exercise the encounter's death callback and contact pickup before capturing the breach.
    boss.health.set_invulnerable(False)
    boss.health.apply_damage(100000., host_pc, host, True)
    collar = next(c for c in u.GameplayStatics.get_all_actors_of_class(server, u.JTSExpeditionKeyPickup)
                  if str(c.important_item_id) == COLLAR)
    assert boss.health.is_dead and not str(collar.get_editor_property('pickup_notice'))
    assert NOCTIS not in map(str, state.loaded_coordinate_ids)
    assert wall.active and not wall.mesh.is_visible() and wall.mesh.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION

    drop = br.inverse_transform_location(collar.get_actor_location())
    body = br.inverse_transform_location(boss.get_actor_location())
    away = V(drop.x - body.x, drop.y - body.y, 0).normal()
    view(br, (drop.x + away.x * 400 + away.y * 320, drop.y + away.y * 400 - away.x * 320, drop.z + 205),
         (drop.x - away.x * 45, drop.y - away.y * 45, drop.z + 35), 67, .55)
    yield .3
    yield from wait_for(lambda: math.cos(u.GameplayStatics.get_time_seconds(server) * 4. * math.pi) > .72,
                        'Collar bright pulse', 15, .045)
    yield from shot(FRAMES / 'collar.png')

    view(bm, (1810, 1220, 235), (2865, 1800, 178), 76, .94)
    host.set_actor_location(collar.get_actor_location() + collar.get_actor_up_vector() * 58, False, True)
    yield from wait_for(lambda: NOCTIS in map(str, client_state.loaded_coordinate_ids), 'Silent Noctis replication', 24, .06)
    assert state.has_important_item(COLLAR)
    for world in (server, client):
        notices = u.WidgetLibrary.get_all_widgets_of_class(world, u.JTSExpeditionNoticeWidget, True)
        assert not notices, 'Unexpected story notice'
    place(host, rooms['B3'], (-340, -560, 100))
    yield from wait_for(lambda: len(director.get_wave_drones()) >= 4, 'First drones cross the breach', 26, .1)
    yield from shot(FRAMES / 'breach.png')

    yaw = math.radians(-63)
    view(hub, (1015, -125, 219), (800 * math.cos(yaw), 800 * math.sin(yaw), 221), 87, 1.04)
    yield from wait_for(lambda: len(director.get_wave_drones()) == 7 and
                        all(d.get_component_by_class(u.JTSCreatureTacticsComponent).call_method('IsAtGridBUGStation', ())
                            for d in director.get_wave_drones()), 'Seven drones spread to their assigned stations', 190, .2)
    yield .35
    yield from shot(FRAMES / 'guidance.png')
    u.log('MARS_V3_STEP6_SHOWCASE_DONE scopes=solar,BM,BR,Noctis drones=7')


def start():
    signature = verify_planet()
    u.log(f'MARS_V3_STEP6_PLANET_BASELINE {signature}')
    OUT.mkdir(parents=True, exist_ok=True)
    FRAMES.mkdir(parents=True, exist_ok=True)
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    defaults = u.get_default_object(u.JTSExpeditionSubsystem)
    keys = ('save_slot_prefix', 'save_slot_name')
    prior = {key: defaults.get_editor_property(key) for key in keys}
    prefix = 'MarsV3Step6Capture_' + uuid.uuid4().hex[:10]
    for key in keys:
        defaults.set_editor_property(key, prefix)
    editor = EDITOR.get_editor_world()
    deadline = time.monotonic() + 170.
    job = None
    started = requested_mars = False
    next_tick = 0.

    def finish():
        u.unregister_slate_post_tick_callback(handle)
        command(editor, 'JTS.Mars.BM.AuditAdmission 0')
        LEVEL.editor_request_end_play()
        for key, value in prior.items():
            defaults.set_editor_property(key, value)
        for path in (OUT.parents[1] / 'SaveGames').glob(prefix + '*.sav'):
            path.unlink()

    def tick(_):
        nonlocal job, started, requested_mars, next_tick
        try:
            now = time.monotonic()
            assert now < deadline, 'Mars v3 Step 6 showcase timed out'
            if now < next_tick:
                return
            if not started:
                command(editor, 'JTS.Mars.BM.AuditAdmission 1')
                started = True
                return
            if job is None:
                worlds = u.EditorLevelLibrary.get_pie_worlds(True)
                server = next((w for w in worlds if u.GameplayStatics.get_game_mode(w)), None)
                client = next((w for w in worlds if w != server and u.GameplayStatics.get_game_state(w)), None)
                if not (server and client and u.GameplayStatics.get_player_controller(client, 0)):
                    return
                host, peer = (u.GameplayStatics.get_player_controller(server, index) for index in (0, 1))
                if not (host and peer):
                    return
                gs = u.GameplayStatics.get_game_state(server)
                if not requested_mars:
                    command(server, 'JTS.Mars.BM.AuditAdmission 0', host)
                    host.call_method('ServerRequestDebugPlanet', ('Mars', False))
                    requested_mars = True
                    next_tick = now + 1.
                    return
                ship = gs.get_active_spacecraft()
                for pc in (host, peer):
                    pawn = pc.get_controlled_pawn()
                    if ship and pawn == ship and ship.get_boarded_player():
                        ship.try_disembark_player(ship.get_boarded_player())
                    if ship and isinstance(pawn, u.JTSCharacter) and pawn.is_boarded():
                        ship.try_disembark_player(pawn)
                if not all(isinstance(pc.get_controlled_pawn(), u.JTSCharacter)
                           and not pc.get_controlled_pawn().is_boarded() for pc in (host, peer)):
                    return
                game = u.GameplayStatics.get_game_instance(server)
                expedition = next(x for x in u.ObjectIterator(u.JTSExpeditionSubsystem) if x.get_outer() == game)
                job = capture(server, client, host, peer, expedition)
            next_tick = time.monotonic() + next(job)
        except StopIteration:
            finish()
        except Exception:
            u.log_error(traceback.format_exc())
            finish()

    handle = u.register_slate_post_tick_callback(tick)


if __name__ == '__main__':
    start()
