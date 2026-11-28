"""Capture the authored Tuantuan breach and replicated GridBUG route in real PIE."""
import math
import sys
import time
import traceback
import uuid
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_mars_v3_step1_pie import EDITOR, LEVEL, frame_camera, spawn
from author_mars_v3_step4 import AUTH, OPEN
from author_mars_v3_step5 import COLLAR, DIRECTOR, NOCTIS, WALL
import author_mars_v3_step1 as design

V = u.Vector
OUT = Path(u.Paths.project_saved_dir()).resolve() / 'Screenshots/MarsV3_Step5'
NAMES = (
    '01_GridBUG_Asset_CloseUp_Scale_And_CrimsonLines.png',
    '02_BR_Tuantuan_Defeated_RedCollarFlash_ZeroPopup.png',
    '03_Hub_BR_Exit_GridBUG_Guidance_To_BM.png',
    '04_BM_BreachWall_BrokenOpen_GridBUG_Wave.png',
    '05_GridBUG_StationSpread_HubToLift_ClientSync.png',
)


def command(world, name, pc=None):
    u.SystemLibrary.execute_console_command(world, name, pc)


def wait_for(condition, message, attempts=120, interval=.15):
    for _ in range(attempts):
        if condition():
            return
        yield interval
    assert condition(), message


def capture(server, client, host_pc, peer_pc, expedition):
    actors = {actor.get_actor_label(): actor for actor in
              u.GameplayStatics.get_all_actors_of_class(server, u.Actor)}
    director, wall, encounter = (actors[name] for name in (DIRECTOR, WALL, 'MC_Encounter_Tuantuan'))
    hub, rooms, halls = design.current_layout(actors)
    bm, br = rooms['BM'], rooms['BR']
    client_wall = next(a for a in u.GameplayStatics.get_all_actors_of_class(client, u.JTSFacilityController)
                       if a.get_actor_label() == WALL)
    planet = director.get_editor_property('planet')
    host, peer = host_pc.get_controlled_pawn(), peer_pc.get_controlled_pawn()
    client_pc = u.GameplayStatics.get_player_controller(client, 0)
    cameras = {world: spawn(world, u.CameraActor, u.Transform()) for world in (server, client)}
    players = {server: host_pc, client: client_pc}
    state = u.GameplayStatics.get_game_state(server)
    client_state = u.GameplayStatics.get_game_state(client)
    routes = director.get_editor_property('routes')
    for pawn in (host, peer):
        pawn.set_gameplay_planet(planet)
        pawn.initialize_planet_frame()
        pawn.get_component_by_class(u.CharacterMovementComponent).disable_movement()
        pawn.get_health_component().set_invulnerable(True)

    def place(pawn, world_point):
        pawn.set_actor_location(world_point, False, True)

    def view(frame, eye, aim, fov, bias, world=server):
        frame_camera(players[world], cameras[world], frame, eye, aim, fov, bias)

    def shot(index, world=server, hud=False):
        path = OUT / NAMES[index]
        path.unlink(missing_ok=True)
        capture_command = 'JTS.Mars.Step4.AuditScreenshotWithHUD' if hud else 'JTS.Mars.BM.AuditScreenshot'
        command(world, f'{capture_command} "{path.as_posix()}"', players[world])
        yield from wait_for(lambda: path.is_file() and path.stat().st_size > 10000, str(path), 24, .06)
        u.log(f'MARS_V3_STEP5_SCREENSHOT {path.name} world={world.get_path_name()}')

    def world_drones(world):
        return [a for a in u.GameplayStatics.get_all_actors_of_class(world, u.JTSPlanetSurfaceCreature)
                if str(a.get_editor_property('specimen_id')) == 'Mars_GridBUG']

    def on_station(drone):
        return drone.get_component_by_class(u.JTSCreatureTacticsComponent).call_method('IsAtGridBUGStation', ())

    def describe_stations(world):
        inverse = director.get_actor_transform().inverse_transform_location
        return [tuple(round(k, 1) for k in p.to_tuple())
                for p in (inverse(d.get_actor_location()) for d in world_drones(world))]

    def verify_models(world):
        for drone in world_drones(world):
            mesh = drone.mesh
            asset = mesh.get_skeletal_mesh_asset()
            bounds = u.SystemLibrary.get_component_bounds(mesh)
            core_height = (mesh.get_socket_location('beveled_cuboid') - mesh.get_socket_location('Root')).length()
            assert asset and mesh.is_visible() and bounds[1].length() > 100. and core_height > 50., (
                drone, asset, bounds, core_height)

    def drop():
        return next((k for k in u.GameplayStatics.get_all_actors_of_class(server, u.JTSExpeditionKeyPickup)
                     if str(k.important_item_id) == COLLAR), None)

    def polar(degrees, radius, height):
        return hub.translation + design.direction(hub, degrees) * radius + design.axes(hub)[2] * height

    command(server, 'r.MotionBlurQuality 0', host_pc)
    command(server, 'r.BloomQuality 3', host_pc)
    command(server, 'JTS.Mars.BM.AuditClearLoadouts', host_pc)
    assert expedition.begin_new_expedition_in_slot(4, 'Mars Step 5 PIE capture')
    assert (not wall.active and str(wall.mesh.get_collision_profile_name()) == 'BlockAll'
            and not client_wall.active and client_wall.mesh.get_collision_enabled() != u.CollisionEnabled.NO_COLLISION
            and not world_drones(server))
    command(server, 'JTS.Mars.Step5.AuditPower', host_pc)
    expedition.set_facility_flag(AUTH)
    expedition.set_facility_flag(OPEN)
    place(host, br.transform_location(V(-340, -340, 100)))
    place(peer, br.transform_location(V(330, -560, 100)))
    view(bm, (1810, 1220, 235), (2865, 1800, 178), 76, .94)
    yield from wait_for(lambda: encounter.active_boss is not None, 'BR boss did not wake', 60, .18)
    boss = encounter.active_boss
    boss.health.set_invulnerable(False)
    boss.health.apply_damage(100000., host_pc, host, True)
    assert boss.health.is_dead and wall.active and not wall.mesh.is_visible() and drop()
    assert design.BREACH in map(str, state.facility_flag_ids) and NOCTIS not in map(str, state.loaded_coordinate_ids)
    yield 1.7
    assert len(world_drones(server)) >= 2
    assert client_wall.active and client_wall.mesh.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION
    u.log(f'MARS_V3_STEP5_SURGE positions={describe_stations(server)}')
    verify_models(server)
    yield from shot(3)

    collar = drop()
    assert collar and not str(collar.get_editor_property('pickup_notice'))
    position = collar.get_actor_location()
    local = br.inverse_transform_location(position)
    body = br.inverse_transform_location(boss.get_actor_location())
    away = V(local.x - body.x, local.y - body.y, 0).normal()
    eye = (local.x + away.x * 470 + away.y * 380,
           local.y + away.y * 470 - away.x * 380, local.z + 238)
    u.log(f'MARS_V3_STEP5_DROP collar={local} boss={body} camera={eye}')
    view(br, eye, (local.x - away.x * 100, local.y - away.y * 100, local.z + 45), 75, .55)
    yield .34
    place(host, position + collar.get_actor_up_vector() * 58)
    yield from wait_for(lambda: NOCTIS in map(str, state.loaded_coordinate_ids), 'Contact did not grant Mars_Noctis', 12, .06)
    assert state.has_important_item(COLLAR)
    command(server, 'JTS.Mars.Step5.AuditCoordinate 1', host_pc)
    place(host, position + br.transform_location(V(-away.y * 170, away.x * 170, 0)) - br.translation
          + collar.get_actor_up_vector() * 71)
    yield .17
    yield from wait_for(lambda: math.cos(u.GameplayStatics.get_time_seconds(server) * 4. * math.pi) > .72,
                        'No bright phase in the collar pulse', 15, .045)
    yield from shot(1, hud=True)
    command(server, 'JTS.Mars.Step5.AuditCoordinate 0', host_pc)
    place(host, rooms['B3'].transform_location(V(-340, -340, 100)))
    place(peer, rooms['B3'].transform_location(V(330, -560, 100)))
    yield from wait_for(lambda: NOCTIS in map(str, client_state.loaded_coordinate_ids), 'Missing replicated coordinate')

    view(hub, (1015, -125, 219), hub.inverse_transform_location(polar(-63, 800, 221)).to_tuple(), 87, 1.04)
    yield from wait_for(lambda: len(world_drones(server)) == 7, 'Authority did not spawn seven drones', 45, .16)
    yield from wait_for(lambda: len(world_drones(client)) == 7, 'Client did not receive seven drones', 60, .16)
    verify_models(client)
    for _ in range(225):
        if all(on_station(drone) for drone in world_drones(server)):
            break
        yield .20
    u.log(f'MARS_V3_STEP5_STATIONS actual={describe_stations(server)} '
          f'expected={[r.get_editor_property("waypoints")[-1].to_tuple() for r in routes]}')
    assert all(on_station(drone) for drone in world_drones(server)), 'Some drones did not reach their stations'
    def client_stations_ready():
        drones = world_drones(client)
        return len(drones) == 7 and all(on_station(drone) for drone in drones)

    yield from wait_for(client_stations_ready, 'Client station state out of sync', 30, .12)
    yield .5
    yield from shot(2)

    route_end = hub.inverse_transform_location(halls['BM'][0][0])
    aim = (route_end.x * .68, route_end.y * .68, 167)
    view(hub, (740, 185, 236), aim, 90, 1.1, world=client)
    yield .65
    yield from shot(4, world=client)

    drone = director.get_wave_drones()[-1]
    origin = bm.inverse_transform_location(drone.get_actor_location())
    view(bm, (1720, 1475, 312), (origin.x - 50, origin.y + 65, origin.z + 90), 64, .96)
    u.GameplayStatics.set_global_time_dilation(server, .03)
    try:
        place(peer, bm.transform_location(V(origin.x - 145, origin.y + 220, 99)))
        yield .6
        assert drone.mesh.was_recently_rendered(.1), 'The full-sized drone is outside the close-up view'
        yield from shot(0)
    finally:
        u.GameplayStatics.set_global_time_dilation(server, 1.)
    u.log('MARS_V3_STEP5_PIE_DONE screenshots=5 worlds=2 gridbugs=7 coordinates=granted breach=open')


def start():
    assert EDITOR.get_editor_world().get_name() == 'L_SpaceWorld' and not EDITOR.get_game_world()
    OUT.mkdir(parents=True, exist_ok=True)
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    defaults = u.get_default_object(u.JTSExpeditionSubsystem)
    keys = ('save_slot_prefix', 'save_slot_name')
    prior = {key: defaults.get_editor_property(key) for key in keys}
    prefix = 'MarsV3Step5Capture_' + uuid.uuid4().hex[:10]
    for key in keys:
        defaults.set_editor_property(key, prefix)
    editor = EDITOR.get_editor_world()
    state = {'job': None, 'started': False, 'mars': False, 'next': 0., 'deadline': time.monotonic() + 200.}

    def finish():
        u.unregister_slate_post_tick_callback(handle)
        command(editor, 'JTS.Mars.BM.AuditAdmission 0')
        LEVEL.editor_request_end_play()
        for key, value in prior.items():
            defaults.set_editor_property(key, value)
        for path in (OUT.parents[1] / 'SaveGames').glob(prefix + '*.sav'):
            path.unlink()

    def tick(_):
        try:
            now = time.monotonic()
            assert now < state['deadline'], 'Step 5 PIE audit timed out'
            if now < state['next']:
                return
            if not state['started']:
                command(editor, 'JTS.Mars.BM.AuditAdmission 1')
                state['started'] = True
                return
            if state['job'] is None:
                worlds = u.EditorLevelLibrary.get_pie_worlds(True)
                server = next((w for w in worlds if u.GameplayStatics.get_game_mode(w)), None)
                client = next((w for w in worlds if w != server and u.GameplayStatics.get_game_state(w)), None)
                if not server or not client:
                    return
                host, peer = (u.GameplayStatics.get_player_controller(server, i) for i in (0, 1))
                if not (host and peer and u.GameplayStatics.get_player_controller(client, 0)):
                    return
                gs = u.GameplayStatics.get_game_state(server)
                if not state['mars']:
                    command(server, 'JTS.Mars.BM.AuditAdmission 0', host)
                    if str(gs.get_current_planet_id()) != 'Mars':
                        host.call_method('ServerRequestDebugPlanet', ('Mars', False))
                    state['mars'] = True
                    state['next'] = now + 1.1
                    return
                ship = gs.get_active_spacecraft()
                for pc in (host, peer):
                    pawn = pc.get_controlled_pawn()
                    if ship and pawn == ship and ship.get_boarded_player():
                        ship.try_disembark_player(ship.get_boarded_player())
                    if ship and isinstance(pawn, u.JTSCharacter) and pawn.is_boarded():
                        ship.try_disembark_player(pawn)
                if not all(isinstance(pc.get_controlled_pawn(), u.JTSCharacter) for pc in (host, peer)):
                    return
                if not all(not pc.get_controlled_pawn().is_boarded() for pc in (host, peer)):
                    return
                game = u.GameplayStatics.get_game_instance(server)
                expedition = next(x for x in u.ObjectIterator(u.JTSExpeditionSubsystem) if x.get_outer() == game)
                state['job'] = capture(server, client, host, peer, expedition)
            state['next'] = time.monotonic() + next(state['job'])
        except StopIteration:
            finish()
        except Exception:
            u.log_error(traceback.format_exc())
            finish()

    handle = u.register_slate_post_tick_callback(tick)


if __name__ == '__main__':
    start()
