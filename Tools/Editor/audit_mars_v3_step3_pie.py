"""Capture BM gameplay from both real L_SpaceWorld Listen Server PIE viewports."""
import sys
import time
import traceback
import uuid
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_mars_v3_step1_pie import EDITOR, LEVEL, frame_camera, spawn
from author_mars_v3_step3 import DECK_TOP, design, ISLAND, MVP, PREFIX

V = u.Vector
OUT = Path(u.Paths.project_saved_dir()).resolve() / 'Screenshots/MarsV3_Step3'
NAMES = (
    '01_BM_Bidirectional_Turner_DualHandles_Dark.png',
    '02_BM_AutoIntakeHoppers_NoCables_Floating3DText.png',
    '03_BM_ControlIsland_RedYellowGreen_And_BrotatoChoices.png',
    '04_BM_ControlIsland_Powered_FullHallLit.png',
    '05_BM_Multiplayer_ClientView_SyncedState.png',
)


def actors(world, cls=u.Actor):
    return u.GameplayStatics.get_all_actors_of_class(world, cls)


def command(world, text, pc=None):
    u.SystemLibrary.execute_console_command(world, text, pc)


def capture(server, client, host_pc, peer_pc, local_client_pc, expedition):
    a = {x.get_actor_label(): x for x in actors(server)}
    replica = {x.get_actor_label(): x for x in actors(client)}
    room = design.room_frame(a, 'BM')
    planet = next(x for x in a.values() if isinstance(x, u.JTSPlanetAnchor) and str(x.get_planet_id()) == 'Mars')
    ship = u.GameplayStatics.get_game_state(server).get_active_spacecraft()
    for pc in (host_pc, peer_pc):
        pawn = pc.get_controlled_pawn()
        if pawn.is_boarded():
            assert ship.try_disembark_player(pawn)
        pawn.set_gameplay_planet(planet)
        pawn.initialize_planet_frame()
        pawn.get_component_by_class(u.CharacterMovementComponent).disable_movement()
    host, peer = (pc.get_controlled_pawn() for pc in (host_pc, peer_pc))
    command(server, 'JTS.Mars.BM.AuditClearLoadouts', host_pc)
    inventory, other_inventory = (pawn.get_component_by_class(u.JTSInventoryComponent) for pawn in (host, peer))
    item = u.JTSItemId.VERMICAKE
    island, client_island = a[ISLAND], replica[ISLAND]
    for group, console in ((a, island), (replica, client_island)):
        for screen, side in ((console.upgrade_screen, 1), (console.stats_screen, -1)):
            assert abs(screen.get_editor_property('relative_location').y - 122 * side) < .01
        buttons = [button for label, button in group.items() if label.startswith((PREFIX + 'PowerButton_', PREFIX + 'UpgradeButton_'))]
        assert len(buttons) == 7
        for button in buttons:
            assert abs(button.mesh.get_editor_property('relative_location').z - 14.) < .01
            assert abs(console.get_actor_transform().inverse_transform_location(button.get_actor_location()).z - DECK_TOP) < .01
    server_camera, client_camera = (spawn(w, u.CameraActor, u.Transform()) for w in (server, client))
    mains = [[x.get_component_by_class(u.LightComponent) for x in group.values() if design.MAIN_LIGHT_TAG in map(str, x.tags)]
             for group in (a, replica)]
    assert [len(group) for group in mains] == [48, 48]

    def place(pawn, frame, xyz):
        pawn.set_actor_location_and_rotation(frame.transform_location(V(*xyz)), frame.rotation.rotator(), False, True)

    def save_shot(index, world=server, pc=host_pc):
        path = OUT / NAMES[index]
        path.unlink(missing_ok=True)
        command(world, f'JTS.Mars.BM.AuditScreenshot "{path.as_posix()}"', pc)
        for _ in range(16):
            if path.is_file() and path.stat().st_size > 10000:
                break
            yield .1
        assert path.is_file() and path.stat().st_size > 10000, path
        u.log('MARS_V3_STEP3_SCREENSHOT ' + path.name)

    for world, pc in ((server, host_pc), (client, local_client_pc)):
        command(world, 'r.MotionBlurQuality 0', pc)
        command(world, 'ShowHUD', pc)
    peer.set_actor_hidden_in_game(True)
    host.set_actor_hidden_in_game(True)
    place(peer, room, (55, -900, 112))
    expedition.set_facility_flag('Mars_Power')
    assert all(not x.is_visible() for x in mains[0])
    turner = a[MVP + 'Turner_03']
    assert 'V3BMHeadlightBeam' in turner.headlight_beam.get_material(0).get_name()
    track = turner.get_actor_transform()
    place(host, track, (-160, 0, 33))
    assert turner.can_execute_interaction(host), turner.get_interaction_prompt(host)
    turner.interact(host)
    move = host.get_component_by_class(u.CharacterMovementComponent)
    before = {p.get_path_name() for p in actors(server, u.JTSWorldPickupActor)}
    frame_camera(host_pc, server_camera, track, (155, -373, 128), (167, 2, 20), 71, 2.25)
    for _ in range(25):
        place(host, turner.get_actor_transform(), (-122, 0, 33))
        move.set_editor_property('velocity', track.rotation.get_axis_x() * 170)
        yield .09
        pickups = [p for p in actors(server, u.JTSWorldPickupActor) if p.get_path_name() not in before
                   and p.get_item_instance().item_id == item]
        if pickups:
            break
    assert pickups and turner.headlight.is_visible(), 'Turner failed to excavate Vermicake under solar power'
    pickup = pickups[0]
    excavation = turner.get_actor_location()
    for _ in range(32):
        if pickup.can_interact(host) and (turner.get_actor_location() - excavation).length() >= 220.:
            break
        place(host, turner.get_actor_transform(), (-122, 0, 33))
        move.set_editor_property('velocity', track.rotation.get_axis_x() * 170)
        yield .09
    track = turner.get_actor_transform()
    drop = track.inverse_transform_location(pickup.get_actor_location())
    side = 1 if drop.y > 0 else -1
    assert pickup.can_interact(host) and turner.headlight.is_visible() and turner.headlight_beam.is_visible(), (
        'Excavation pickup did not land with the bed light active')
    assert abs(turner.headlight.get_editor_property('relative_rotation').pitch + 18.) < .01
    assert turner.running and (turner.get_actor_location() - excavation).length() >= 220.
    assert not island.get_battery().powered
    host.set_actor_hidden_in_game(False)
    frame_camera(host_pc, server_camera, track, (-75, side * 590, 188), (140, .35 * drop.y, 25), 71, -2.9)
    u.log(f'MARS_V3_STEP3_TURNER drop={drop} spotlight=on volumetric_beam=on main_lights=off')
    yield .22
    yield from save_shot(0)

    left, right = (a[PREFIX + f'Intake_{i:02}'] for i in (1, 2))
    hosts = ((host, inventory, left), (peer, other_inventory, right))
    frame_camera(host_pc, server_camera, room, (-1380, -1840, 260), (-2490, -1850, 158), 89, .65)
    host.set_actor_hidden_in_game(False)
    for attempt in range(60):
        # Repeated, one-item auto-intakes on a clean test slot until both real cues occur together.
        expedition.begin_new_expedition_in_slot(4, 'Mars BM PIE capture')
        expedition.set_facility_flag('Mars_Power')
        old_popups = {x.get_path_name() for x in actors(server, u.JTSFloatingDamageActor)}
        for pawn, inv, hopper in hosts:
            place(pawn, hopper.get_actor_transform(), (175, 0, 88))
            assert inv.try_add_item_by_id(item, 1)
        for _ in range(12):
            if all(inv.get_item_count(item) == 0 for _, inv, _ in hosts):
                break
            yield .12
        fresh = [x for x in actors(server, u.JTSFloatingDamageActor) if x.get_path_name() not in old_popups]
        cues = {(x.intake_cue.multiplier, round(x.intake_cue.granted_seconds)) for x in fresh}
        remaining = []
        for pawn, inv, hopper in hosts:
            if inv.get_item_count(item):
                point = hopper.get_actor_transform().transform_location(V(0, 0, 88))
                hit = u.SystemLibrary.line_trace_single(server, pawn.get_actor_location(), point,
                    u.TraceTypeQuery.ECC_VISIBILITY, True, [pawn], u.DrawDebugTrace.NONE, True)
                blocker = hit.to_tuple()[9] if hit else None
                remaining.append((hopper.get_actor_label(), (pawn.get_actor_location() - point).length(),
                                  str(hopper.get_interaction_prompt(pawn)),
                                  pawn.is_boarded(), blocker.get_actor_label() if blocker else None))
        u.log(f'MARS_V3_STEP3_INTAKE attempt={attempt} cues={cues} remaining={remaining}')
        assert not remaining, f'Auto-intake did not clear inventory {remaining}'
        if cues == {(1, 15), (2, 30)}:
            yield .28
            yield from save_shot(1)
            break
        yield 2.25
    else:
        raise AssertionError('Could not capture a normal and a critical deposit together')

    assert inventory.try_add_item_by_id(item, 14)
    for _ in range(12):
        if inventory.get_item_count(item) == 0:
            break
        yield .12
    assert island.get_battery().pending_offers and island.get_reserve_ratio() >= .35
    choice = a[PREFIX + 'UpgradeButton_2']
    place(host, choice.get_actor_transform(), (120, 0, -15))
    assert choice.can_execute_interaction(host)
    selected = island.get_battery().pending_offers[0].choices[1]
    choice.interact(host)
    reserve = island.get_battery()
    assert len(reserve.pending_offers[0].choices) == 3 and sum(reserve.upgrade_stacks) > 0
    host.set_actor_hidden_in_game(True)
    frame_camera(host_pc, server_camera, room, (4, -595, 220), (0, 0, 157), 45, .85)
    yield 1.0
    yield from save_shot(2)

    power = a[PREFIX + 'PowerButton_1']
    place(host, power.get_actor_transform(), (120, 0, -14))
    assert power.can_execute_interaction(host)
    power.interact(host)
    assert island.get_battery().powered and all(x.is_visible() for x in mains[0])
    frame_camera(host_pc, server_camera, room, (-555, -870, 335), (285, 730, 128), 89, .35)
    yield 1.15
    yield from save_shot(3)

    frame_camera(local_client_pc, client_camera, room, (15, -625, 235), (0, 0, 155), 44, .5)
    yield 1.15
    assert client_island.get_battery().powered and all(x.is_visible() for x in mains[1])
    assert client_island.get_battery().upgrade_stacks == island.get_battery().upgrade_stacks, selected
    server_time, client_time = (screen.get_countdown_seconds() for screen in (island, client_island))
    assert abs(client_time - server_time) < 1.25, (server_time, client_time)
    yield from save_shot(4, client, local_client_pc)
    u.log(f'MARS_V3_STEP3_PIE_DONE screenshots=5 server={server_time:.2f}s client={client_time:.2f}s '
          f'stacks={list(reserve.upgrade_stacks)} main_lights=[48,48]')


def start():
    assert not EDITOR.get_game_world(), 'Stop PIE before the audit'
    OUT.mkdir(parents=True, exist_ok=True)
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    defaults = u.get_default_object(u.JTSExpeditionSubsystem)
    prefix = 'MarsV3BMCapture_' + uuid.uuid4().hex[:10]
    settings = [(defaults, 'save_slot_prefix', prefix), (defaults, 'save_slot_name', prefix)]
    previous = [(obj, key, obj.get_editor_property(key)) for obj, key, _ in settings]
    for obj, key, val in settings:
        obj.set_editor_property(key, val)
    state = {'started': False, 'requested': False, 'job': None, 'next': 0., 'end': time.monotonic() + 275.}
    editor_world = EDITOR.get_editor_world()

    def finish():
        u.unregister_slate_post_tick_callback(handle)
        command(editor_world, 'JTS.Mars.BM.AuditAdmission 0')
        if EDITOR.get_game_world():
            LEVEL.editor_request_end_play()
        for obj, key, val in previous:
            obj.set_editor_property(key, val)
        for path in (OUT.parents[1] / 'SaveGames').glob(prefix + '*.sav'):
            path.unlink()

    def tick(_):
        try:
            now = time.monotonic()
            assert now < state['end'], 'BM PIE capture timed out'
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
                host_pc = u.GameplayStatics.get_player_controller(server, 0)
                peer_pc = u.GameplayStatics.get_player_controller(server, 1)
                local_client_pc = u.GameplayStatics.get_player_controller(client, 0)
                if not all((host_pc, peer_pc, local_client_pc)):
                    return
                if not state['requested']:
                    command(server, 'JTS.Mars.BM.AuditAdmission 0', host_pc)
                    game_state = u.GameplayStatics.get_game_state(server)
                    if str(game_state.get_current_planet_id()) != 'Mars':
                        host_pc.call_method('ServerRequestDebugPlanet', ('Mars', False))
                    state['requested'] = True
                    state['next'] = now + 1.25
                    return
                ship = u.GameplayStatics.get_game_state(server).get_active_spacecraft()
                if ship and host_pc.get_controlled_pawn() == ship and ship.get_boarded_player():
                    ship.try_disembark_player(ship.get_boarded_player())
                if not all(isinstance(pc.get_controlled_pawn(), u.JTSCharacter) for pc in (host_pc, peer_pc, local_client_pc)):
                    return
                instance = u.GameplayStatics.get_game_instance(server)
                expedition = next(x for x in u.ObjectIterator(u.JTSExpeditionSubsystem) if x.get_outer() == instance)
                u.log('MARS_V3_STEP3_PIE_CONNECTED dedicated=False worlds=2')
                state['job'] = capture(server, client, host_pc, peer_pc, local_client_pc, expedition)
            delay = next(state['job'])
            state['next'] = time.monotonic() + delay
        except StopIteration:
            finish()
        except Exception:
            u.log_error(traceback.format_exc())
            finish()

    handle = u.register_slate_post_tick_callback(tick)


if __name__ == '__main__':
    start()
