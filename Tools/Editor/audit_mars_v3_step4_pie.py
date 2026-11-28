"""Capture five real L_SpaceWorld PIE views of the BM to BR progression."""
import sys
import time
import traceback
import uuid
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_mars_v3_step1_pie import EDITOR, LEVEL, frame_camera, spawn
from author_mars_v3_step4 import AUTH, BADGES, OFF_MATERIAL, OPEN
import author_mars_v3_step1 as station

V = u.Vector
OUT = Path(u.Paths.project_saved_dir()).resolve() / 'Screenshots/MarsV3_Step4'
NAMES = (
    '01_BM_Terminal_Undocked_BlackCenter_LiveLR.png',
    '02_BM_Terminal_Docked_PartialWiring_2of3.png',
    '03_BM_Terminal_All3Lit_FKeyReady.png',
    '04_Hub_BR_SignGreen_And_DoorSealIntact.png',
    '05_BR_Door_Open_SealTorn_CombatLightInside.png',
)
BM = 'Mars_BM_Powered'


def command(world, text, pc=None):
    u.SystemLibrary.execute_console_command(world, text, pc)


def capture(server, client, host_pc, peer_pc, expedition):
    by_label = lambda world: {a.get_actor_label(): a for a in u.GameplayStatics.get_all_actors_of_class(world, u.Actor)}
    actors, replicas = by_label(server), by_label(client)
    terminal, remote_terminal = (group['MC_BM_ControlTerminal'] for group in (actors, replicas))
    door, remote_door = (group['MC_BR_Door'] for group in (actors, replicas))
    sign, remote_sign = (group['MC_R2_Hub_BR_Neon'] for group in (actors, replicas))
    island = actors['MC_V3_BM_ControlIsland']
    planet = next(a for a in actors.values() if isinstance(a, u.JTSPlanetAnchor) and str(a.get_planet_id()) == 'Mars')
    host, peer = host_pc.get_controlled_pawn(), peer_pc.get_controlled_pawn()
    for pawn in (host, peer):
        pawn.set_gameplay_planet(planet)
        pawn.initialize_planet_frame()
        pawn.get_component_by_class(u.CharacterMovementComponent).disable_movement()
    host.set_actor_hidden_in_game(True)
    peer.set_actor_hidden_in_game(True)
    combat = [a.point_light_component for name, a in actors.items() if name.startswith('MC_V3_BR_Combat_')]
    assert len(combat) == 4 and all(light.is_visible() for light in combat)

    camera = spawn(server, u.CameraActor, u.Transform())
    interaction = host.get_component_by_class(u.InteractionComponent)
    inventory = host.get_component_by_class(u.JTSInventoryComponent)
    command(server, 'r.MotionBlurQuality 0', host_pc)

    def place(frame, offset, facing=None):
        host.set_actor_location_and_rotation(frame.transform_location(V(*offset)), facing or frame.rotation.rotator(), False, True)

    def view(frame, eye, aim, fov, bias):
        frame_camera(host_pc, camera, frame, eye, aim, fov, bias)

    def wait_for(test, message, frames=36):
        for _ in range(frames):
            if test():
                return
            yield .10
        assert test(), message

    def shot(index):
        path = OUT / NAMES[index]
        path.unlink(missing_ok=True)
        capture_command = 'JTS.Mars.Step4.AuditScreenshotWithHUD' if index == 2 else 'JTS.Mars.BM.AuditScreenshot'
        command(server, f'{capture_command} "{path.as_posix()}"', host_pc)
        yield from wait_for(lambda: path.is_file() and path.stat().st_size > 10000, str(path))
        u.log('MARS_V3_STEP4_SCREENSHOT ' + path.name)

    panel_frame = terminal.get_actor_transform()
    place(panel_frame, (0, -260, 108))
    view(panel_frame, (0, -309, 253), (0, 31, 158), 65, -.6)
    yield .85
    command(server, 'JTS.Mars.BM.AuditClearLoadouts', host_pc)
    assert expedition.begin_new_expedition_in_slot(4, 'Mars Step 4 PIE capture')
    command(server, 'JTS.Mars.Step4.Seed', host_pc)
    assert inventory.is_waist_lamp_equipped() and inventory.get_item_count(u.JTSItemId.PORTABLE_COMMUNICATOR) == 1
    yield from wait_for(lambda: island.get_battery().powered and island.get_countdown_seconds() > 0, 'BM reserve not live')
    yield .35
    assert inventory.is_waist_lamp_equipped()
    assert terminal.left_screen_content.is_visible() and terminal.right_screen_content.is_visible()
    assert not terminal.is_aggregation_screen_on() and not terminal.screen_content.is_visible()
    assert terminal.screen_mesh.get_material(0).get_name() == OFF_MATERIAL
    yield from shot(0)

    interaction.refresh_interactable()
    assert interaction.get_current_interactable() == terminal, 'Camera does not select BM terminal'
    command(server, 'JTS.Mars.Step4.Key E', host_pc)
    yield from wait_for(lambda: remote_terminal.get_aggregation_source_count() == 2, 'Client did not receive partial diagram')
    assert terminal.is_aggregation_screen_on() and terminal.cradle_device_mesh.is_visible()
    assert [terminal.has_aggregation_source(i) for i in range(3)] == [True, True, False]
    assert not terminal.is_aggregation_authorized()
    yield .5
    yield from shot(1)

    expedition.set_facility_flag(BADGES[2])
    yield from wait_for(lambda: remote_terminal.get_aggregation_source_count() == 3, 'Client did not get third branch')
    assert '[F] 激活 BR 权限 · [E] 取回通讯器' in str(interaction.get_current_interaction_prompt())
    yield .35
    yield from shot(2)
    command(server, 'JTS.Mars.Step4.Key F', host_pc)
    yield from wait_for(lambda: remote_terminal.is_aggregation_authorized(), 'Actual F binding failed to authorize BR')
    assert AUTH in map(str, terminal.get_docked_item().credential_ids)
    assert inventory.is_waist_lamp_equipped(), 'F toggled the equipped WaistLamp'
    assert sign.neon.get_material(0).get_name().endswith('ClearedGreen')
    assert remote_sign.neon.get_material(0).get_name().endswith('ClearedGreen')

    expedition.clear_facility_flag(BM)
    yield from wait_for(lambda: not island.get_battery().powered, 'BM battery did not drain')
    hub, room = station.hub_frame(actors), station.room_frame(actors, 'BR')
    door_frame = door.get_actor_transform()
    view(hub, (405, 0, 185), (970, 0, 455), 90, .6)
    yield .55
    assert not door.open and door.exterior_seal.is_visible() and remote_door.exterior_seal.is_visible()
    yield from shot(3)

    place(panel_frame, (0, -260, 108))
    view(panel_frame, (0, -309, 253), (0, 31, 158), 65, -.6)
    yield .25
    command(server, 'JTS.Mars.Step4.Key E', host_pc)
    yield from wait_for(lambda: not terminal.is_aggregation_screen_on(), 'Failed to retrieve communicator')
    count = inventory.get_item_count(u.JTSItemId.PORTABLE_COMMUNICATOR)
    assert count == 1, count
    for index in range(8):
        item = inventory.get_item_at_slot(index)
        if item.item_id == u.JTSItemId.PORTABLE_COMMUNICATOR:
            assert AUTH in map(str, item.credential_ids), 'Retrieved communicator lacks BR authorization'
            assert inventory.select_quickbar_slot(index)
            break
    assert inventory.get_active_item_id() == u.JTSItemId.PORTABLE_COMMUNICATOR
    reader_world = u.SystemLibrary.get_component_bounds(door.reader)[0]
    reader = door_frame.inverse_transform_location(reader_world)
    eye = (reader.x + 112, reader.y, reader.z + 24)
    view(door_frame, eye, (reader.x, reader.y, reader.z), 62, 1.)
    place(door_frame, (eye[0], eye[1], eye[2] - 54), camera.get_actor_rotation())
    yield .25
    interaction.refresh_interactable()
    assert interaction.get_current_interactable() == door, 'Camera does not select BR swipe reader'
    assert door.can_execute_interaction(host), str(door.get_interaction_prompt(host))
    initial_position = door.exterior_seal.get_editor_property('relative_location')
    intact = V(initial_position.x, initial_position.y, initial_position.z)
    command(server, 'JTS.Mars.Step4.Key E', host_pc)
    yield from wait_for(lambda: door.reader_state == u.JTSAccessReaderState.READING, 'E did not engage the BR reader')
    yield from wait_for(lambda: door.open, 'Stamped communicator did not open the door')
    view(room, (-120, -1710, 205), (0, -620, 215), 70, 1.4)
    yield from wait_for(lambda: remote_door.open and not remote_door.exterior_seal.is_visible(), 'Client did not replicate torn seal')
    yield .65
    assert door.open and not door.exterior_seal.is_visible() and all(light.is_visible() for light in combat)
    assert (door.exterior_seal.get_editor_property('relative_location') - intact).length() > 1., 'Seal never moved'
    assert OPEN in map(str, u.GameplayStatics.get_game_state(client).facility_flag_ids)
    yield from shot(4)
    u.log(f'MARS_V3_STEP4_PIE_DONE screenshots={len(NAMES)} worlds=2 BM=drained BR=opened seal=torn')


def start():
    assert EDITOR.get_editor_world().get_name() == 'L_SpaceWorld'
    assert not EDITOR.get_game_world(), 'Stop PIE before the audit'
    OUT.mkdir(parents=True, exist_ok=True)
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    defaults = u.get_default_object(u.JTSExpeditionSubsystem)
    prefix = 'MarsV3Step4Capture_' + uuid.uuid4().hex[:10]
    keys = ('save_slot_prefix', 'save_slot_name')
    previous = {key: defaults.get_editor_property(key) for key in keys}
    for key in keys:
        defaults.set_editor_property(key, prefix)
    state = {'job': None, 'requested_mars': False, 'next': 0., 'deadline': time.monotonic() + 160., 'started': False}
    editor_world = EDITOR.get_editor_world()

    def finish():
        u.unregister_slate_post_tick_callback(handle)
        command(editor_world, 'JTS.Mars.BM.AuditAdmission 0')
        LEVEL.editor_request_end_play()
        for key, value in previous.items():
            defaults.set_editor_property(key, value)
        for path in (OUT.parents[1] / 'SaveGames').glob(prefix + '*.sav'):
            path.unlink()

    def tick(_):
        try:
            now = time.monotonic()
            assert now < state['deadline'], 'Step 4 PIE capture timed out'
            if now < state['next']:
                return
            if not state['started']:
                command(editor_world, 'JTS.Mars.BM.AuditAdmission 1')
                state['started'] = True
                return
            if state['job'] is None:
                worlds = u.EditorLevelLibrary.get_pie_worlds(True)
                server = next((w for w in worlds if u.GameplayStatics.get_game_mode(w)), None)
                client = next((w for w in worlds if w != server and u.GameplayStatics.get_game_state(w)), None)
                if not server or not client:
                    return
                host_pc, peer_pc = (u.GameplayStatics.get_player_controller(server, i) for i in (0, 1))
                if not (host_pc and peer_pc and u.GameplayStatics.get_player_controller(client, 0)):
                    return
                gs = u.GameplayStatics.get_game_state(server)
                if not state['requested_mars']:
                    command(server, 'JTS.Mars.BM.AuditAdmission 0', host_pc)
                    if str(gs.get_current_planet_id()) != 'Mars':
                        host_pc.call_method('ServerRequestDebugPlanet', ('Mars', False))
                    state['requested_mars'] = True
                    state['next'] = now + 1.1
                    return
                ship = gs.get_active_spacecraft()
                for pc in (host_pc, peer_pc):
                    pawn = pc.get_controlled_pawn()
                    if ship and pawn == ship and ship.get_boarded_player():
                        ship.try_disembark_player(ship.get_boarded_player())
                    if isinstance(pawn, u.JTSCharacter) and pawn.is_boarded():
                        ship.try_disembark_player(pawn)
                if not all(isinstance(pc.get_controlled_pawn(), u.JTSCharacter) for pc in (host_pc, peer_pc)):
                    return
                instance = u.GameplayStatics.get_game_instance(server)
                expedition = next(x for x in u.ObjectIterator(u.JTSExpeditionSubsystem) if x.get_outer() == instance)
                state['job'] = capture(server, client, host_pc, peer_pc, expedition)
            state['next'] = time.monotonic() + next(state['job'])
        except StopIteration:
            finish()
        except Exception:
            u.log_error(traceback.format_exc())
            finish()

    handle = u.register_slate_post_tick_callback(tick)


if __name__ == '__main__':
    start()
