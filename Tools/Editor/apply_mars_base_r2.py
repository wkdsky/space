"""Apply the Mars observation shaft and the B1/B2 gameplay configuration to L_SpaceWorld."""
from pathlib import Path
import sys

import unreal as u

ROOT = Path(u.Paths.project_dir()).resolve()
sys.path.insert(0, str(ROOT / 'Tools/Editor'))
import apply_mars_design_review as review
import author_mars_b1_b2 as bio
import rebuild_mars_surface_lift as lift

BOARD_TEXT = {
    'Logs/DA_Log_B1': '第 414 日：工牌留在工作台旁。雾已经淹到架子下层，走高处，尽快重启排风。',
    'DA_Guide_B1Safety': '孢子警报：低处的雾会持续伤害。跳上箱子、工作台和高架，沿荧光线找主管工牌。重启排风可清除地面孢子雾。',
    'DA_Guide_HubMap': ('B1 西：菌丝工坊。跳上高台躲避低处孢子雾。\n'
                         'B2 东：授粉温室。绒蛾会被灯光吸引。\n'
                         'B3 北：鱼菜共生池。薄冰仅承载两人。\n'
                         'B4 南：土壤工厂。注意地面起尘，塌方通道可回地表。\n'
                         '种子库门楣从左到右显示 B1 至 B4 的重启状态。四灯全绿后，手持写有四区权限的移动通讯器刷卡。'),
}


def configure_level(actors, sub):
    for label, actor in list(actors.items()):
        if label.startswith('MC_R_Hub_Bench'):
            assert sub.destroy_actor(actor), label
        elif isinstance(actor, u.PostProcessVolume):
            settings = actor.get_editor_property('settings')
            values = {name: settings.get_editor_property(name) for name in (
                'override_auto_exposure_method', 'override_local_exposure_highlight_contrast_scale',
                'override_local_exposure_shadow_contrast_scale', 'override_bloom_intensity',
                'override_scene_fringe_intensity', 'override_lens_flare_intensity')}
            u.log(f'MARS_R2_POST_PROCESS {label} {values}')
    for path, body in BOARD_TEXT.items():
        document = lift.asset('/Game/Space/Data/Planets/Mars/' + path)
        lift.setp(document, body=body)
        lift.save(document)
    fog = actors['MC_B1_Spores']
    lift.setp(fog, damage_per_second=4., max_fog_top_height_cm=195.)
    fog.visual.set_relative_location(u.Vector(), False, False)
    scale = fog.visual.get_editor_property('relative_scale3d')
    fog.visual.set_relative_scale3d(u.Vector(scale.x, scale.y, 1.95))
    lift.setp(actors['MC_B2_Zone'], room_wide_lamp_attraction=True)


def configure_creatures():
    for name, speed, radius, damage in (('WoodlouseB1B2', 285., 1100., 8.), ('MothB1B2', 340., 1500., 2.)):
        def configure(cdo):
            tactic = cdo.get_component_by_class(u.JTSCreatureTacticsComponent)
            lift.setp(tactic, attack_speed=speed, detect_radius=radius, damage=damage)
        lift.save(bio.prototype(name, u.JTSPlanetSurfaceCreature, configure, reference_tactics=True))


def apply():
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    assert level.load_level(lift.MAP)
    _, sub, actors, _ = lift.context()
    configure_level(actors, sub)
    configure_creatures()
    review.fix_vitals_glow()
    lift.import_meshes(lift.SHAFT_VIEW_MESHES, ROOT / 'Saved/MarsBaseR2Meshes')
    lift.finish_shaft()
    u.log('MARS_BASE_R2_ASSETS_SAVED')


if __name__ == '__main__':
    apply()
