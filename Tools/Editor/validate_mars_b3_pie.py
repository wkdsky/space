"""Check the B3 rank-zero jump and underwater escape routes in isolated SpaceWorld PIE."""

import json
from pathlib import Path
import time
import traceback

import unreal as u


editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
world = editor.get_game_world()
assert world, 'Start an isolated L_SpaceWorld PIE before running the B3 traversal check.'
game = u.GameplayStatics
math = u.MathLibrary
assert u.SystemLibrary.is_server(world), 'Run traversal on the authority PIE world.'
player = game.get_player_pawn(world, 0)
assert isinstance(player, u.JTSCharacter)
player_state = game.get_player_state(world, 0)
assert player_state.get_ability_rank(u.JTSPlayerAbility.RUN_SPEED) == 0, 'Use the standard, rank-zero loadout.'
pool = next(actor for actor in game.get_all_actors_of_class(world, u.JTSIcePoolGrid)
            if actor.get_actor_label() == 'MC_MVP_B3_IcePoolGrid')
ladder_by_name = {actor.get_actor_label(): actor for actor in game.get_all_actors_of_class(world, u.JTSPoolLadder)}
frame = pool.get_actor_transform()
up = pool.get_actor_up_vector()
north_to_south = pool.get_actor_right_vector()
movement = player.get_movement_component()
capsule_half_height = player.get_component_by_class(u.CapsuleComponent).get_scaled_capsule_half_height()
time_dilation = game.get_global_time_dilation(world)

root = Path(__file__).resolve().parents[2]
result_path = root / 'Saved/B3Review/PIE_review.json'
result_path.parent.mkdir(exist_ok=True)
result = json.loads(result_path.read_text(encoding='utf-8')) if result_path.exists() else {}
result.pop('traversal_automation_error', None)
result['traversal_automation'] = {'run_speed_rank': 0, 'wells': {}}
checks = result['traversal_automation']
state = 'settle'
next_step = game.get_time_seconds(world) + .35
deadline = time.monotonic() + 55
well = 0


def local(position):
    return math.inverse_transform_location(frame, position)


def place(x, y, z):
    movement.stop_movement_immediately()
    player.set_actor_location_and_rotation(math.transform_location(frame, u.Vector(x, y, z)),
        math.make_rot_from_xz(north_to_south, up), False, True)
    movement.set_movement_mode(u.MovementMode.MOVE_FALLING)


def advance(new_state, seconds=0.):
    global state, next_step
    state = new_state
    next_step = game.get_time_seconds(world) + seconds


def finish():
    u.unregister_slate_post_tick_callback(pump)
    player.call_method('ServerSetSprintIntent', (False,))
    game.set_global_time_dilation(world, time_dilation)
    result_path.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')


def step(_dt):
    global well
    try:
        if game.get_time_seconds(world) < next_step:
            return
        assert time.monotonic() < deadline, state
        feet = local(player.get_actor_location())
        feet.z -= capsule_half_height
        if state == 'settle':
            assert movement.is_moving_on_ground(), feet
            player.call_method('ServerSetSprintIntent', (True,))
            # Keep the input sampling interval short even when PIE shares the editor's frame budget.
            game.set_global_time_dilation(world, time_dilation * .25)
            advance('run')
        elif state == 'run':
            player.add_movement_input(north_to_south, 1, True)
            if feet.y < -642:
                return
            assert movement.is_moving_on_ground() and feet.z > -5, feet
            velocity = local(player.get_actor_location() + player.get_velocity()).y - feet.y
            assert velocity >= 550., velocity
            checks['takeoff_speed_cm_s'] = round(velocity, 2)
            checks['takeoff_y_cm'] = round(feet.y, 2)
            checks['peak_feet_cm'] = round(feet.z, 2)
            player.jump()
            advance('land')
        elif state == 'land':
            player.add_movement_input(north_to_south, 1, True)
            checks['peak_feet_cm'] = max(checks['peak_feet_cm'], round(feet.z, 2))
            assert feet.z > -35, feet
            if not movement.is_moving_on_ground() or feet.y <= -360:
                return
            assert feet.z >= 87, feet
            checks['island_landing_cm'] = [round(feet.y, 2), round(feet.z, 2)]
            player.stop_jumping()
            player.call_method('ServerSetSprintIntent', (False,))
            game.set_global_time_dilation(world, time_dilation)
            advance('start_well')
        elif state == 'start_well':
            place((-1100, 1100)[well], 1675, -122)
            advance('swim')
        elif state == 'swim':
            player.add_movement_input(north_to_south, 1, True)
            if feet.y >= 2015:
                assert not movement.is_moving_on_ground() and feet.z < -90, feet
                movement.stop_movement_immediately()
                name = ('EntryWest', 'EntryEast')[well]
                checks['wells'][name] = {'underwater_approach_y_cm': round(feet.y, 2)}
                ladder_by_name['MC_B3MVP_Ladder_' + name].call_method('SetInteractionHeld', (player, True))
                advance('climb', .40)
        elif state == 'climb':
            name = ('EntryWest', 'EntryEast')[well]
            ladder = ladder_by_name['MC_B3MVP_Ladder_' + name]
            ladder.call_method('Interact', (player,))
            ladder.call_method('SetInteractionHeld', (player, False))
            advance('climbing', .35)
        elif state == 'climbing':
            assert movement.get_editor_property('movement_mode') == u.MovementMode.MOVE_CUSTOM
            assert movement.get_editor_property('custom_movement_mode') == 3, feet
            checks['wells'][('EntryWest', 'EntryEast')[well]]['climbing_feet_z_cm'] = round(feet.z, 2)
            advance('exit')
        elif state == 'exit':
            if not movement.is_moving_on_ground():
                return
            assert feet.y > 2170 and feet.z >= 87, feet
            checks['wells'][('EntryWest', 'EntryEast')[well]]['dry_exit_cm'] = [round(feet.y, 2), round(feet.z, 2)]
            well += 1
            if well == 2:
                finish()
                u.log('B3 traversal passed: rank-zero jump and both submerged escapes.')
            else:
                advance('start_well')
    except Exception:
        result['traversal_automation_error'] = traceback.format_exc()
        finish()
        u.log_error(result['traversal_automation_error'])


place(0, -990, capsule_half_height + 4)
pump = u.register_slate_post_tick_callback(step)
