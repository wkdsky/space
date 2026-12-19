"""Import the BR one-shots, bind presentation defaults and verify the saved assets."""
from pathlib import Path
import wave
import unreal as u

BASE = '/Game/Space/Planets/MarsSystem/Mars'
AUDIO = BASE + '/Creatures/BR_StasisIsopod/Audio'
CHAPTER = BASE + '/Blueprints/Chapter/'
SOURCE = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / 'SourceArt/MarsSystem/Audio/BR'
EA = u.EditorAssetLibrary
A = u.JTSBossAction
PRIMARY = {
    A.BITE: 'Bite', A.CLAW_SWIPE: 'ClawSwipe', A.SCISSOR_SWEEP: 'ScissorSweep',
    A.LIGHTNING_WHIP: 'LightningWhip', A.CRYO_BLAST: 'CryoBlast', A.BROOD_SPAWN: 'BroodSpawn',
    A.CHARGE: 'Charge', A.STAGGER: 'Stagger', A.PHASE2_TRANSFORM: 'Phase2Transform',
    A.CHAIN_VORTEX: 'ChainVortex', A.CROSS_COMBO: 'CrossCombo', A.CRYSTAL_RAIN: 'CrystalRain',
    A.ANCHOR_SLINGSHOT: 'AnchorSlingshot', A.DEATH: 'BodyFall',
}
CONTACTS = {
    'chain_lift': 'ChainLift', 'chain_drop': 'ChainDrop', 'right_sweep': 'RightSweep',
    'deflect': 'Deflect', 'cross_left': 'CrossLeft', 'cross_right': 'CrossRight',
    'sling_land': 'SlingLand', 'sling_break': 'SlingBreak', 'strain': 'Strain',
    'alternate_step': 'AlternateStep', 'cleanse': 'MiteCleanse', 'explosion': 'MiteBurst',
    'unlatch': 'CollarRelease', 'landing': 'CollarLanding',
}
NAMES = sorted(set(PRIMARY.values()) | set(CONTACTS.values()))


def load(path):
    obj = u.load_asset(path)
    assert obj, path
    return obj


def view(bp):
    sub = u.get_engine_subsystem(u.SubobjectDataSubsystem)
    lib = u.SubobjectDataBlueprintFunctionLibrary
    for handle in sub.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_associated_object(lib.get_data(handle))
        if isinstance(obj, u.JTSBossStasisPresentationComponent):
            return obj
    raise RuntimeError(bp.get_name())


def save(bp):
    assert u.BlueprintEditorLibrary.compile_blueprint(bp), bp.get_name()
    assert EA.save_loaded_asset(bp, False), bp.get_name()
    u.log('BRFOLEY compiled and saved ' + bp.get_name())


def sound(name):
    return load(AUDIO + '/S_BR_' + name)


def author():
    tasks = []
    for name in NAMES:
        path = SOURCE / ('S_BR_' + name + '.wav')
        assert path.exists(), path
        task = u.AssetImportTask()
        task.set_editor_properties(dict(filename=str(path), destination_path=AUDIO, destination_name=path.stem,
            automated=True, replace_existing=True, replace_existing_settings=True, save=False, factory=u.SoundFactory()))
        tasks.append(task)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in NAMES:
        cue = sound(name)
        cue.set_sound_asset_compression_type(u.SoundAssetCompressionType.PCM)
        cue.set_editor_properties(dict(looping=False, loading_behavior=u.SoundWaveLoadingBehavior.FORCE_INLINE,
                                       volume=1., pitch=1.))
        assert EA.save_loaded_asset(cue, False)
    save(load(CHAPTER + 'BP_BR_GlowMite'))
    pickup = load(CHAPTER + 'BP_Key_Mars_TrackingCollar')
    u.get_default_object(pickup.generated_class()).set_editor_property('beacon_sound', None)
    save(pickup)
    boss = load(CHAPTER + 'BP_Mars_Tuantuan')
    v = view(boss)
    v.set_editor_property('cues', {key: sound(name) for key, name in PRIMARY.items()})
    v.set_editor_properties({key + '_cue': sound(name) for key, name in CONTACTS.items()})
    save(boss)
    for name in ('MiteChirp', 'PowerDown'):
        path = AUDIO + '/S_BR_' + name
        if EA.does_asset_exist(path):
            refs = EA.find_package_referencers_for_asset(path, True)
            assert not refs, str(refs)
            assert EA.delete_asset(path), path


def check():
    v = view(load(CHAPTER + 'BP_Mars_Tuantuan'))
    primary = v.get_editor_property('cues')
    assert len(primary) == len(PRIMARY)
    for key, name in PRIMARY.items():
        assert primary[key] == sound(name), name
    for key, name in CONTACTS.items():
        assert v.get_editor_property(key + '_cue') == sound(name), name
    pickup = load(CHAPTER + 'BP_Key_Mars_TrackingCollar')
    assert not u.get_default_object(pickup.generated_class()).get_editor_property('beacon_sound')
    load(CHAPTER + 'BP_BR_GlowMite')
    for name in ('MiteChirp', 'PowerDown'):
        assert not EA.does_asset_exist(AUDIO + '/S_BR_' + name)
    for name in NAMES:
        cue = sound(name)
        with wave.open(str(SOURCE / (cue.get_name() + '.wav')), 'rb') as wav:
            duration = wav.getnframes() / wav.getframerate()
            assert wav.getnchannels() == 1 and wav.getframerate() == 48000
        assert abs(cue.get_editor_property('duration') - duration) < .0001, name
        assert not cue.get_editor_property('looping')
        assert cue.get_editor_property('loading_behavior') == u.SoundWaveLoadingBehavior.FORCE_INLINE
        assert cue.get_editor_property('sound_asset_compression_type') == u.SoundAssetCompressionType.PCM
        u.log(f'BRFOLEY {name} {duration:.3f}s PCM inline')
    u.log(f'BRFOLEY verified {len(NAMES)} sounds and three blueprints')


if not u.SystemLibrary.parse_param(u.SystemLibrary.get_command_line(), 'BRFoleyVerify'):
    author()
check()
