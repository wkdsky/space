"""Apply the Step 2 power circuits to the saved Mars v3 level."""
import itertools
import sys
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_mars_v3_step1 as station_v3

BM_POWER = 'Mars_BM_Powered'
B2_RESTARTED = 'Mars_B2_Restarted'
V = u.Vector
setp = station_v3.setp


def run():
    station = station_v3.station
    sub, actors, planet = station.context()
    hub, rooms, _ = station_v3.current_layout(actors)
    signature = station.planet_signature(planet)
    mains = [a for a in actors.values() if station_v3.MAIN_LIGHT_TAG in map(str, a.tags)]
    assert len(mains) == 48 and all(isinstance(a, u.Light) for a in mains), len(mains)
    actors['MC_V3_Main_Hub'].get_component_by_class(u.LightComponent).set_cast_shadows(False)

    def place(label, cls, frame, position, scale=None):
        pose = station_v3.pose(frame, position, scale=scale or V(1, 1, 1))
        return station.spawn(sub, actors, planet, 'MC_V3_' + label, cls, pose, 'V3/Power')

    def circuit(label, frame, lights, flags):
        group = place(label, u.JTSFacilityLightingGroup, frame, (0, 0, 0))
        station.requirements(group, flags)
        setp(group, lights=lights)
        for light in lights:
            light.get_component_by_class(u.LightComponent).set_visibility(False)

    circuit('BM_MainLightingCircuit', hub, mains, [BM_POWER])
    cold = actors['MC_MVP_B2_ColdDoor']
    station.requirements(cold, [BM_POWER, B2_RESTARTED])
    setp(cold, allow_locked_egress=True, locked_prompt='冷库需要 BM 供电并完成温室重启',
         authorized_prompt='冷库已解锁 · 靠近开启')
    cold_lamp = place('B2_ColdStorageLight', u.PointLight, rooms['B2'], (1970, 2635, 292))
    light = cold_lamp.point_light_component
    light.set_mobility(u.ComponentMobility.MOVABLE)
    light.set_light_color(u.LinearColor(.68, .84, 1, 1))
    light.set_intensity(360)
    light.set_attenuation_radius(790)
    light.set_indirect_lighting_intensity(0)
    circuit('B2_ColdStorageLightingCircuit', rooms['B2'], [cold_lamp], [BM_POWER, B2_RESTARTED])

    zones = [a for a in actors.values() if isinstance(a, u.JTSGreenhouseLightZone)]
    assert len(zones) == 6
    for zone in zones:
        setp(zone, cycle_in_idle=True)
        zone.light.set_visibility(False)

    ambient = actors['MC_B1_Spores']
    volumes = []
    for x, y in itertools.product((-1520, 0, 1520), (-2450, -825, 825, 2450)):
        volume = place(f'B1_AmbientSpore_{x}_{y}', u.LocalFogVolume, rooms['B1'],
                       (x, y, -1360), V(3.22, 3.22, 3.22))
        component = volume.get_component_by_class(u.LocalFogVolumeComponent)
        component.set_radial_fog_extinction(.82)
        component.set_height_fog_extinction(0)
        component.set_fog_albedo(u.LinearColor(.62, .69, .39, 1))
        component.set_fog_emissive(u.LinearColor(.012, .015, .005, 1))
        volumes.append(volume)
    setp(ambient, fog_clear_power_flag=BM_POWER, spore_fog_volumes=volumes)

    terminals = [actors[f'MC_{wing}_ControlTerminal'] for wing in ('B1', 'B2', 'B3', 'BM')]
    for terminal in terminals:
        station.requirements(terminal, ['Mars_Power'])
        setp(terminal, external_power_required_prompt='', online_lights=[])
    for actor in actors.values():
        if isinstance(actor, (u.JTSBioFuelCell, u.JTSWindrowTurner)):
            if actor.get_editor_property('terminal') in terminals:
                setp(actor, terminal=None)

    assert station.planet_signature(planet) == signature
    assert u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
    u.log('MARS_V3_STEP2_SAVED main_lights=48 greenhouse_zones=6 cold_storage=1 ambient_fog_volumes=12 terminals=4')


if __name__ == '__main__':
    run()
