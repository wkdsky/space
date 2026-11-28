"""Exercise the saved Step 2 power states and capture them from the PIE viewport."""
import sys
import time
import traceback
import uuid
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_mars_v3_step1_pie import EDITOR, LEVEL, design, frame_camera, screenshot, spawn
from author_mars_v3_step2 import BM_POWER

V = u.Vector
OUT = Path(u.Paths.project_dir()).resolve() / 'Saved/Screenshots/MarsV3_Step2'


def capture(world, pc, pawn):
    actors = {a.get_actor_label(): a for a in u.GameplayStatics.get_all_actors_of_class(world, u.Actor)}
    hub, rooms, _ = design.current_layout(actors)
    planet = next(a for a in actors.values() if isinstance(a, u.JTSPlanetAnchor) and str(a.get_planet_id()) == 'Mars')
    instance = u.GameplayStatics.get_game_instance(world)
    expedition = next(a for a in u.ObjectIterator(u.JTSExpeditionSubsystem) if a.get_outer() == instance)
    camera = spawn(world, u.CameraActor, u.Transform())
    pawn.set_gameplay_planet(planet)
    pawn.set_actor_location(hub.transform_location(V(530, 145, 122)), False, True)
    pawn.initialize_planet_frame()
    pawn.get_component_by_class(u.CharacterMovementComponent).disable_movement()
    pawn.set_actor_hidden_in_game(True)
    u.SystemLibrary.execute_console_command(world, 'r.MotionBlurQuality 0')

    mains = [a.get_component_by_class(u.LightComponent) for a in actors.values()
             if design.MAIN_LIGHT_TAG in map(str, a.tags)]
    emergency = [a.point_light_component for k, a in actors.items()
                 if k.startswith(('MC_V3_Warning_', 'MC_V3_BR_Combat_'))]
    flashes = [a.flash_light for a in actors.values() if isinstance(a, u.JTSFaultyFlickerLight)]
    zones = [a.light for a in actors.values() if isinstance(a, u.JTSGreenhouseLightZone)]
    traps = [a.light for a in actors.values() if isinstance(a, u.JTSInsectTrap)]
    fog = actors['MC_B1_Spores']
    cold_light = actors['MC_V3_B2_ColdStorageLight'].point_light_component
    assert (len(mains), len(emergency), len(flashes), len(zones), len(traps)) == (48, 46, 5, 6, 4)
    frame_camera(pc, camera, hub, (360, -55, 172), (865, -560, 525), 110, 1.4)

    def shot(filename, frame, eye, target, fov, exposure):
        frame_camera(pc, camera, frame, eye, target, fov, exposure)
        yield 1.4
        path = OUT / filename
        path.unlink(missing_ok=True)
        screenshot(world, path)
        for _ in range(20):
            yield .2
            if path.is_file() and path.stat().st_size > 10000:
                break
        assert path.is_file() and path.stat().st_size > 10000, path
        u.log('MARS_V3_STEP2_SCREENSHOT ' + path.name)

    expedition.set_facility_flag('Mars_Power')
    yield .4
    assert all(x.is_visible() for x in emergency)
    assert not any(x.is_visible() for x in mains + zones + traps + [cold_light])
    assert not fog.get_editor_property('fog_cleared')
    yield from shot('01a_Unpowered_Hub.png', hub, (360, -55, 172), (865, -560, 525), 110, 1.4)

    terminal = actors['MC_B1_ControlTerminal']
    basis = terminal.get_actor_transform()
    pawn.set_actor_location(basis.transform_location(V(0, -195, 108)), False, True)
    assert terminal.can_execute_interaction(pawn)
    assert terminal.get_interaction_hold_duration(pawn) == 5.
    terminal.interact(pawn)
    inventory = pawn.get_component_by_class(u.JTSInventoryComponent)
    if not inventory.has_available_slot():
        item = inventory.get_item_at_slot(0)
        inventory.call_method('ServerDropInventorySlot', (0, item.instance_id))
    assert inventory.try_add_item_by_id(u.JTSItemId.PORTABLE_COMMUNICATOR, 1)
    assert terminal.can_execute_interaction(pawn)
    terminal.interact(pawn)
    assert terminal.is_activating()
    yield 3.
    assert terminal.elapsed_seconds > 0 and not any(x.is_visible() for x in mains)
    yield from shot('01_Unpowered_Hub_And_B1TerminalUsable.png', basis, (165, -300, 208), (0, 5, 144), 62, 2.3)

    yield from shot('02_Unpowered_B2_Dark_ZonesAndTrapsOff.png', rooms['B2'],
                    (2240, -3040, 297), (-1450, -1550, 145), 83, 3.)
    yield from shot('03_Unpowered_B3_DarkPool.png', rooms['B3'],
                    (2300, -3210, 365), (-490, 580, -45), 83, 2.9)
    for _ in range(90):
        if terminal.is_online():
            break
        yield .3
    assert terminal.is_online() and not fog.get_editor_property('fog_cleared')
    yield 1.15
    assert terminal.can_execute_interaction(pawn)
    terminal.interact(pawn)
    expedition.set_facility_flag('Mars_B2_Restarted')
    expedition.set_facility_flag('Mars_B3_Restarted')
    yield .4
    assert not any(x.is_visible() for x in mains + zones + traps + [cold_light])
    expedition.set_facility_flag(BM_POWER)
    yield .65
    assert all(x.is_visible() for x in mains + traps + emergency + [cold_light])
    assert sum(x.is_visible() for x in zones) == 1 and fog.get_editor_property('fog_cleared')

    yield from shot('04_Powered_Hub_Corridors_Lit.png', hub, (360, -55, 172), (865, -560, 525), 110, 1.4)
    yield from shot('05_Powered_B1_Lit_FogCleared.png', rooms['B1'],
                    (2200, -3270, 370), (-420, 965, 275), 89, .6)
    yield from shot('06_Powered_B2_ZonesAndTrapsOn.png', rooms['B2'],
                    (2240, -3040, 297), (-1450, -1550, 145), 83, 1.0)
    yield from shot('07_Powered_B3_PoolLit_And_BR_LabLight.png', rooms['B3'],
                    (2300, -3210, 365), (-490, 580, -45), 83, 1.1)
    yield from shot('07a_Powered_BR_LabLight.png', rooms['BR'],
                    (90, -1040, 495), (325, 650, 530), 94, .7)
    expedition.clear_facility_flag(BM_POWER)
    assert not any(x.is_visible() for x in mains + [cold_light])
    yield .6
    assert not any(x.is_visible() for x in zones + traps)
    assert not fog.get_editor_property('fog_cleared') and all(x.is_visible() for x in emergency)
    u.log('MARS_V3_STEP2_PIE_DONE')


def start():
    assert not EDITOR.get_game_world()
    OUT.mkdir(parents=True, exist_ok=True)
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    play = u.get_default_object(u.load_class(None, '/Script/UnrealEd.LevelEditorPlaySettings'))
    expedition = u.get_default_object(u.JTSExpeditionSubsystem)
    prefix = 'JTS_MarsV3Step2Capture_' + uuid.uuid4().hex[:10]
    settings = [(expedition, 'save_slot_prefix', prefix), (expedition, 'save_slot_name', prefix),
                (play, 'PlayNumberOfClients', 1), (play, 'RunUnderOneProcess', True),
                (play, 'NewWindowWidth', 1600), (play, 'NewWindowHeight', 900)]
    previous = [(o, k, o.get_editor_property(k)) for o, k, _ in settings]
    for o, k, v in settings:
        o.set_editor_property(k, v)
    state = {'capture': None, 'next': time.monotonic(), 'deadline': time.monotonic() + 120,
             'started': False, 'requested_mars': False}

    def finish():
        u.unregister_slate_post_tick_callback(handle)
        if EDITOR.get_game_world():
            LEVEL.editor_request_end_play()
        for o, k, value in previous:
            o.set_editor_property(k, value)
        saves = Path(u.Paths.project_saved_dir()) / 'SaveGames'
        for path in saves.glob(prefix + '*.sav'):
            path.unlink()

    def tick(_):
        try:
            now = time.monotonic()
            assert now < state['deadline'], 'PIE capture timed out'
            if now < state['next']:
                return
            if not state['started']:
                LEVEL.editor_request_begin_play()
                state['started'] = True
                return
            world = EDITOR.get_game_world()
            pc = u.GameplayStatics.get_player_controller(world, 0) if world else None
            pawn = pc.get_controlled_pawn() if pc else None
            if not isinstance(pawn, u.JTSCharacter):
                if pc and not state['requested_mars']:
                    pc.call_method('ServerRequestDebugPlanet', ('Mars', False))
                    state['requested_mars'] = True
                return
            if state['capture'] is None:
                state['capture'] = capture(world, pc, pawn)
            state['next'] = now + next(state['capture'])
        except StopIteration:
            finish()
        except Exception:
            u.log_error(traceback.format_exc())
            finish()

    handle = u.register_slate_post_tick_callback(tick)


if __name__ == '__main__':
    start()
