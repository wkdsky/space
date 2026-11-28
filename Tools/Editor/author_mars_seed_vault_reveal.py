"""Place the one-shot Seed Vault sign camera in L_SpaceWorld and save the level."""

from pathlib import Path
import sys

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rebuild_mars_station_structure as structure
from rebuild_mars_v3_underground import VAULT_SIGN_FLAGS


def main():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    world = editor.get_editor_world()
    if not world or world.get_name() != 'L_SpaceWorld':
        assert levels.load_level('/Game/Space/Maps/L_SpaceWorld')
    sub, actors, planet = structure.context()
    sign = actors['MC_R2_Hub_SeedVault_Neon']
    assert list(map(str, sign.get_editor_property('cleared_flags'))) == VAULT_SIGN_FLAGS

    # In the sign frame +X points into the Hub and +Z is radial up. Keep the
    # eye between the central lift cladding and the Vault corridor opening.
    sign_frame = sign.get_actor_transform()
    eye = u.Vector(548, 52, -143)
    frame = u.Transform(location=sign_frame.transform_location(eye), rotation=sign.get_actor_rotation())
    focus = u.Vector(7, 0, -86) - eye
    reveal = structure.spawn(sub, actors, planet, 'MC_R2_Hub_SeedVault_Reveal', u.JTSFacilityPowerReveal, frame, 'R2')
    reveal.modify()
    reveal.conditions.modify()
    structure.requirements(reveal, VAULT_SIGN_FLAGS)
    cue = u.load_asset('/Game/Space/Environment/MarsSystem/Chapter/Audio/S_Mars_LiftPowerOn')
    assert cue, 'Missing the station power-on cue'
    structure.setp(reveal, source=None, completed_flag='Mars_SeedVault_SignRevealPlayed',
                   camera_start=u.Vector(), camera_end=u.Vector(-53, -14, 12), focus=focus,
                   start_field_of_view=67., end_field_of_view=64., duration=3.2,
                   audience_radius=18000., require_interior=True,
                   notice='中心井种子库 · 四区通行已齐备', notice_vertical_anchor=.76,
                   power_on_sound=cue, sound_volume=.38)
    camera = reveal.get_editor_property('camera')
    camera.modify()
    camera.set_relative_location(u.Vector(), False, False)
    camera.set_relative_rotation(u.MathLibrary.make_rot_from_xz(focus, u.Vector(0, 0, 1)), False, False)
    camera.set_field_of_view(67.)

    assert levels.save_current_level()
    u.log(f'MARS_SEED_VAULT_REVEAL_SAVED {reveal.get_actor_location()}')


if __name__ == '__main__':
    main()
