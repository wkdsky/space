"""R5.2 atlas pass. Run with CPython and the two sets of texture output leases."""
from pathlib import Path
import sys
sys.dont_write_bytecode = True
import numpy as np
import textures as atlas

atlas.OUT = atlas.OUT.parent.parent / "R5_2_Worm/Textures"
old_tissue = atlas.tissue
old_armor = atlas.armor


def carapace(rng, young):
    base, relief, rough, metal, heat = old_armor(rng, young)
    height, width = relief.shape
    def noise(x, y=None):
        return atlas.grain(rng, height, width, x, y)

    # Broad calcified patches and a warped growth front stay visible at tank distance.
    y, x = np.indices(relief.shape, dtype="f")
    strata = .55*noise(147, 76) + .42*noise(45, 26) + .28*noise(21, 10)
    phase = x/9 + 3.4*np.sin(.009*y) + 2.8*noise(157, 119) + .51*noise(32, 17) + .08*noise(5)
    layer = .44*np.cos(phase) + .22*np.sin(phase*3) + .23*np.sin(phase*6)
    scutes = atlas.ramp(.4 + noise(22, 15) + .25*noise(11, 6) + .12*noise(2))
    joint = 4*scutes*(1-scutes)
    vesicles = atlas.ramp((noise(8) + .33*noise(3) + .13*noise(1) - 1.05)*1.62)
    pit = atlas.ramp((noise(2) + .22*noise(1) - 1.24)*1.71)
    rim = 4*vesicles*(1-vesicles)
    flakes = atlas.ramp((noise(4, 2) + noise(12)*.25 - 1.37)*1.7)
    # The old juvenile had one third the relief, which disappeared in the first mip.
    shade = (19*strata + 11*layer + 11*scutes - 20*joint - 58*vesicles +
             13*rim - 33*pit + 17*flakes + 4*noise(1))
    base = base + shade[..., None] + np.array([9, -3, -13], dtype="f")
    relief = (relief + .84*strata + .52*layer + .95*scutes - .57*joint
              - 1.85*vesicles + .29*rim - .54*pit + .26*flakes + .084*noise(1))
    rough = np.clip(.602 + .077*noise(3) + .043*noise(14, 9) + .037*strata +
                    .029*layer + .13*vesicles + .09*pit - .13*rim - .09*flakes, .42, .78)
    return base, relief, rough, metal*.23, heat*.43


def tissue(rng, young):
    muscle, enamel, seam, glass = old_tissue(rng, young)
    yield muscle
    yield enamel
    n = atlas.SIZE//4
    noise = lambda x, y=None: atlas.grain(rng, n, n, x, y)
    filament = atlas.ramp(.52 + .45*noise(49, 11) + .17*noise(7) + .06*noise(2))
    yield (seam[0]*.3, seam[1] + .17*filament, .42 - .1*filament, 0, .22 + .78*filament)
    # U follows the corneal meridian, V follows the angle around the optic axis.
    fib = atlas.ramp(.55 + .35*noise(70, 2) + .18*noise(11, 1) + .1*noise(5))
    yield (atlas.albedo((10, 16, 24), 23*fib), .02*fib, .108 + .035*noise(41), 0, .12 + .88*fib)


if __name__ == "__main__":
    atlas.armor = carapace
    atlas.tissue = tissue
    atlas.OUT.mkdir(exist_ok=True, parents=True)
    for young in (False, True):
        atlas.build(young)
        prefix = "T_Juvenile_" if young else "T_Adult_"
        for key in ("Roughness", "Normal", "BaseColor_Cool"):
            with atlas.Image.open(atlas.OUT / (prefix+key+".png")) as im:
                a = np.asarray(im)[:1024].astype("f")/255
                print(prefix, key, a.min(), a.mean(), a.max(), a.std())
                if key == "Roughness":
                    assert a.min() >= .418 and a.max() <= .782 and a.std() > .07
