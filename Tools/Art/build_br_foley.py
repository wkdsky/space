"""Render BR mono one-shots from field recordings. Requires numpy, scipy and ffmpeg."""
from functools import lru_cache
from hashlib import sha256
from pathlib import Path
import subprocess

import numpy as np
from scipy import ndimage, signal
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
CACHE = ROOT / 'Saved/BRBossAudit/Foley/sources'
OUTPUT = ROOT / 'SourceArt/MarsSystem/Audio/BR'
RATE = 48000

# Freesound CC0, https://creativecommons.org/publicdomain/zero/1.0/
# Permalink for each take: https://freesound.org/people/{author}/sounds/{id}/
# Pin the actual preview used for edit points. Never silently substitute a different take.
TAKES = {
    'chain': ('genel', '611673_1032573', '659c4b5c5b68e403'),
    'links': ('SecureSubset', '797655_16752880', 'a4c14f0f0a2782bc'),
    'slab': ('Elements-Library', '683774_14876768', '6c3dbce48a9915b3'),
    'weight': ('7of9Designs', '640204_12131847', 'fa19f1983c27e5f6'),
    'steel': ('BennettFilmTeacher', '585575_7254895', '73fc9f5333396377'),
    'gate': ('qubodup', '184935_71257', 'c75c6142daabe16a'),
    'wire': ('qubodup', '861827_71257', '13389e771f78d73c'),
    'swish': ('qubodup', '60006_71257', 'fcbb846cf55422c3'),
    'cut': ('qubodup', '60007_71257', '18bab6ab4fa3c399'),
    'gravel': ('iwanPlays', '567249_7108319', '6fdc4ecbc4c1140d'),
    'rubble': ('iwanPlays', '567250_7108319', '5f6314d83aec5e4d'),
    'panel': ('LukaCafuka', '758207_16236894', 'fa12b368ec728887'),
    'jar': ('21100375', '593135_13371625', '97ed0f8900325b2c'),
    'snap': ('ericnorcross81', '574752_6970469', '8c5c652b89f32907'),
    'lock': ('Sheyvan', '475195_3248005', 'c25b7f99c975649b'),
    'catch': ('mm4wood', '760626_13862037', 'efd0f95e6ac1bcac'),
    'air': ('unfa', '211096_1038806', '52a44ebb1f814b5c'),
}


@lru_cache(None)
def source(key):
    if key in TAKES:
        author, name, digest = TAKES[key]
        number = name.split('_')[0]
        path = CACHE / (number + '.mp3')
        if not path.exists():
            CACHE.mkdir(parents=True, exist_ok=True)
            url = f'https://cdn.freesound.org/previews/{int(number)//1000}/{name}-hq.mp3'
            subprocess.run(['curl', '-fsSL', '--max-time', '90', url, '-o', str(path)], check=True)
        if not sha256(path.read_bytes()).hexdigest().startswith(digest):
            raise ValueError(f'Check take https://freesound.org/people/{author}/sounds/{number}/')
    else:
        path = ROOT / 'SourceAssets/Mining' / f'S_{key}.wav'
    raw = subprocess.check_output(['ffmpeg', '-v', 'error', '-i', str(path), '-ac', '1',
                                   '-ar', str(RATE), '-f', 'f32le', '-'])
    return np.frombuffer(raw, '<f4').astype(float)


def band(x, low, high):
    return signal.sosfilt(signal.butter(4, [low, high], 'bandpass', fs=RATE, output='sos'), x)


def layer(key, start, length, speed, gain, at=0, low=34, high=9500, attack=.002):
    """Source in-point in seconds, output length, fixed varispeed and gain in dB."""
    n = round(length * RATE)
    i = round(start * RATE)
    clip = source(key)[i:i + round(n * speed)]
    if len(clip) < .98 * n * speed:
        raise ValueError((key, start, length))
    # Filter repository grit before slowing it down. Only retain the broadband friction.
    if key.startswith(('Soil', 'Rock', 'Stone')):
        clip = signal.sosfilt(signal.butter(10, 3500, 'highpass', fs=RATE, output='sos'), clip)
    x = signal.resample_poly(clip, 100, round(100 * speed))[:n]
    x = band(x, low, high)
    t = np.arange(len(x)) / RATE
    x *= np.minimum(t / attack, 1) * np.minimum((length - t) / min(.068, length * .36), 1)**2
    return round(at * RATE), x * (10**(gain / 20) / np.max(np.abs(x)))


def render(name, seconds, peak, *layers, compression=0):
    x = np.zeros(round(seconds * RATE))
    for start, audio in layers:
        n = min(len(x) - start, len(audio))
        x[start:start+n] += audio[:n]
    # Broad midrange dip for guitar, horns and strings. Keep material definition above it.
    x -= .38 * signal.sosfiltfilt(signal.butter(2, [370, 2350], 'bandpass', fs=RATE, output='sos'), x)
    t = np.arange(len(x)) / RATE
    x *= np.interp(t, [0, .012, .076, seconds], [1., 1.12, .94, .74])
    # Two quiet, damped early reflections from the deck and enclosure.
    wall = band(x, 130, 3850)
    x[541:] += .081 * wall[:-541]
    x[1177:] += .047 * wall[:-1177]
    x = band(x, 32, 11900)
    if compression:
        # Keep the metal/stone body audible behind the first sharp contact, without lifting the room tail.
        envelope = ndimage.gaussian_filter1d(ndimage.maximum_filter1d(np.abs(x), 840), 100)
        lift = np.maximum(.25, envelope / envelope.max())**(-compression)
        x *= 1 + (lift - 1) * np.interp(t, [0, .22, .40], [1, 1, 0])
    x *= np.minimum(t / .0015, 1) * np.minimum(t[::-1] / .021, 1)**2
    tp = np.max(np.abs(signal.resample_poly(x, 4, 1)))
    x *= 10**(peak / 20) / tp
    assert np.isfinite(x).all() and np.max(np.abs(x)) < .35
    wavfile.write(OUTPUT / f'S_BR_{name}.wav', RATE, np.rint(x * 32767).astype('<i2'))


def phase_one():
    render('Bite', .25, -10.8,
           layer('snap', 3.907, .17, .65, 0, low=145),
           layer('slab', 8.155, .19, 1.73, -1, .004),
           layer('snap', .358, .114, .88, -5, .037, 380, 6300),
           layer('cut', .023, .21, .42, -6, high=610),
           layer('StoneChip_B', 0, .09, .86, -17, .017))
    render('ClawSwipe', .28, -11.2,
           layer('cut', .028, .23, .36, 0),
           layer('PickaxeWhoosh', .009, .25, .57, -7, high=3800),
           layer('rubble', 1.23, .17, .78, -4, .082, 120, 5100),
           layer('SoilStrike_A', 0, .103, .74, -12, .113))
    render('ChainLift', .16, -14.5,
           layer('chain', 34.327, .16, .84, 0),
           layer('links', .112, .13, .7, -7, .013))
    render('ScissorSweep', .45, -10.7,
           layer('chain', 3.852, .37, .74, 0),
           layer('swish', .035, .32, .32, -1),
           layer('links', 4.295, .23, .62, -5, .054),
           layer('gravel', .183, .25, .58, -4, .161, 90, 4650))
    render('LightningWhip', .46, -9.6,
           layer('slab', 1.173, .39, 1.24, 0),
           layer('chain', 11.158, .435, .64, -1),
           layer('gate', 4.218, .22, .74, -4, .006),
           layer('rubble', .004, .38, .92, -3, .023),
           layer('RockBreak', .008, .2, .85, -12, .057), compression=.32)
    render('CryoBlast', .55, -15.1,
           layer('lock', 10.015, .12, .58, -1),
           layer('air', .16, .49, .36, -3, .011, 175, 5500, .014),
           layer('PickaxeWhoosh', .018, .44, .33, -6, .008, 75, 1800),
           layer('panel', .035, .25, 1.24, -8, .05),
           layer('jar', 3.663, .18, 1.1, -11, .296))
    render('BroodSpawn', .32, -10.2,
           layer('slab', 11.373, .31, 1.21, 0),
           layer('weight', .178, .28, .93, -4, .009, 48, 650),
           layer('gravel', .478, .18, .67, -5, .016),
           layer('SoilStrike_B', 0, .102, .62, -15, .041))
    render('MiteBurst', .18, -15,
           layer('slab', 4.769, .17, 2.24, 0),
           layer('snap', 4.655, .12, .72, -4, .006, 206, 3550))
    render('MiteCleanse', .115, -19,
           layer('jar', 3.665, .1, 1.34, -2, low=800),
           layer('snap', .357, .08, 1.15, 0, high=6300))
    for name, foot, drag, rate in [('Charge', 4.77, 9.398, 1.51), ('AlternateStep', 8.154, 7.799, 1.39)]:
        render(name, .188, -13,
               layer('slab', foot, .175, rate, 0),
               layer('chain', drag, .16, .72, -6, .018, 56, 1600),
               layer('rubble', 1.647, .1, rate, -10, .016, 80, 3100))
    render('Stagger', .645, -9.4,
           layer('slab', 4.772, .56, 1.08, 0),
           layer('weight', .18, .42, .82, -3, .007),
           layer('gate', 4.218, .4, .48, -1),
           layer('steel', .098, .46, .69, -4, .013),
           layer('chain', 9.397, .45, .7, -3, .11),
           layer('links', .118, .28, .83, -7, .325), compression=.38)


def phase_two():
    render('Strain', .89, -17.5,
           layer('wire', .26, .78, .69, 0, low=95, high=4300, attack=.045),
           layer('chain', 42.418, .24, .49, -4, .32),
           layer('air', .63, .46, .31, -8, .39, 190, 5200, .068))
    render('Phase2Transform', .884, -9.4,
           layer('slab', 1.173, .52, 1.32, 0),
           layer('weight', .18, .56, .64, -2, .013),
           layer('panel', .032, .84, .69, -1),
           layer('gate', 4.217, .34, .89, -2, .019),
           layer('chain', 35.888, .39, .79, -3, .043),
           layer('jar', 3.663, .46, .94, -6, .097),
           layer('gravel', 1.125, .49, .82, -8, .237), compression=.48)
    render('ChainVortex', .39, -10.8,
           layer('swish', .043, .356, .32, 0),
           layer('chain', 41.405, .33, .62, -1, .01),
           layer('links', .115, .26, .77, -5, .068),
           layer('PickaxeWhoosh', .025, .27, .49, -7, high=3400))
    render('RightSweep', .375, -10.8,
           layer('cut', .032, .344, .33, 0),
           layer('chain', 37.366, .31, .71, -1, .014),
           layer('links', 4.28, .25, .76, -6, .083),
           layer('PickaxeWhoosh', .017, .28, .53, -7, high=3600))
    render('Deflect', .234, -12.4,
           layer('gate', 4.22, .222, 1.06, -1),
           layer('chain', 35.889, .21, 1.07, 0),
           layer('steel', .102, .19, 1.17, -3, .005),
           layer('catch', .382, .11, .66, -5, .008))
    render('ChainDrop', .385, -10.4,
           layer('chain', 7.798, .38, .7, 0),
           layer('chain', 11.158, .31, .87, -2, .041),
           layer('slab', 8.153, .3, 1.58, -1),
           layer('rubble', .56, .21, .92, -6, .12))
    render('CrossLeft', .234, -11.6,
           layer('cut', .024, .204, .5, 0),
           layer('chain', 25.407, .166, .76, -3, .027),
           layer('PickaxeWhoosh', .026, .21, .65, -6))
    render('CrossRight', .249, -11.4,
           layer('swish', .04, .232, .43, 0),
           layer('chain', 22.273, .21, .79, -3, .018),
           layer('links', .132, .145, .77, -7, .076))
    render('CrossCombo', .54, -9.7,
           layer('slab', 11.376, .46, 1.13, 0),
           layer('weight', .183, .36, 1.13, -3),
           layer('chain', 9.397, .4, .83, -2, .011),
           layer('chain', 34.33, .35, .77, -3, .037),
           layer('gravel', .698, .373, .89, -3, .047),
           layer('rubble', 1.649, .31, .72, -6, .2), compression=.32)
    render('CrystalRain', .204, -15.1,
           layer('jar', 3.664, .182, 1.19, 0),
           layer('panel', .56, .15, 1.32, -3, .029),
           layer('StoneChip_A', 0, .072, .73, -10))
    render('AnchorSlingshot', .255, -11.4,
           layer('gate', 4.217, .238, .85, 0),
           layer('chain', 34.331, .208, .81, -1, .006),
           layer('lock', 3.023, .097, .69, 0, .062),
           layer('catch', 41.037, .072, .76, -4, .09))
    render('SlingLand', .365, -10.1,
           layer('slab', 4.77, .351, 1.19, 0),
           layer('weight', .178, .3, 1.08, -4),
           layer('chain', 22.273, .28, .68, -3, .039),
           layer('rubble', 1.645, .21, 1.08, -5, .012))
    render('SlingBreak', .246, -11.3,
           layer('chain', 37.369, .231, .93, 0),
           layer('snap', .358, .104, 1.24, -1),
           layer('wire', 1.79, .161, .92, -3, .017),
           layer('catch', 33.912, .11, .55, -6, .046))


def finish():
    render('BodyFall', .728, -9.5,
           layer('slab', 8.153, .52, 1.05, 0),
           layer('weight', .176, .536, .69, -2, .016),
           layer('gravel', .179, .43, .51, -4, .028, 67, 1850),
           layer('chain', 7.799, .52, .54, -3, .088),
           layer('chain', 25.407, .4, .64, -4, .152),
           layer('links', .112, .365, .56, -9, .31), compression=.30)
    render('CollarRelease', .185, -12.4,
           layer('catch', .382, .091, .59, -2),
           layer('lock', 12.034, .11, .83, 0, .029),
           layer('lock', 15.016, .082, .94, -6, .087),
           layer('chain', 25.407, .126, 1.25, -6, .042))
    # Rim contacts at 0, 68% and 100% of the .32 s rebound.
    render('CollarLanding', .467, -11.8,
           layer('steel', .1, .31, .97, 0),
           layer('gate', 4.219, .194, 1.19, -2),
           layer('chain', 35.889, .147, 1.04, -5, .013),
           layer('steel', .1, .15, 1.12, -6, .217),
           layer('lock', 3.024, .086, .8, -9, .22),
           layer('steel', .1, .125, 1.24, -11, .32),
           layer('links', 4.29, .201, .54, -16, .251, 135, 3600))


if __name__ == '__main__':
    OUTPUT.mkdir(parents=True, exist_ok=True)
    phase_one()
    phase_two()
    finish()
