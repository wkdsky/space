"""Rebuild both BM PBR atlases from deterministic detail fields (NumPy and Pillow)."""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parents[3] / 'SourceArt/MarsSystem/Mars/EcoBase/R4A_2_Worm/Textures'
SIZE = 2048
F = np.float32


def unit(x):
    return np.clip(x, 0, 1)


def ramp(x):
    t = unit(x)
    return t * t * (3 - 2 * t)


def grain(rng, h, w, sx, sy=None):
    """Bicubic random field at a specified grain size in texels."""
    sy = sy or sx
    source = rng.standard_normal((max(2, round(h/sy)), max(2, round(w/sx))), dtype=F)
    return np.asarray(Image.fromarray(source).resize((w, h), Image.Resampling.BICUBIC))


def albedo(mean, offset):
    return np.asarray(mean, F) + offset[..., None]


def cracks(rng, h, w, young):
    """Split tapered hairlines at oblique faults, with subpixel antialiasing."""
    k = 3
    mask = Image.new('L', (k*w, k*h))
    brush = ImageDraw.Draw(mask)

    def fault(x, y, theta, length, thickness, depth):
        count = max(3, int(length / 12))
        step = length / count
        strength = rng.uniform(0.65, 1.0)
        for i in range(count):
            angle = theta + rng.normal(0, 0.36)
            dx, dy = step * np.cos(angle), step * np.sin(angle)
            r = thickness * (1 - 0.88*i/count)
            brush.line((x*k, y*k, (x+dx)*k, (y+dy)*k),
                       int(255*strength*rng.uniform(.78, 1)), max(1, round(k*r)))
            x, y = x+dx, y+dy
            if depth and rng.random() < .19:
                fault(x, y, angle + rng.choice((-1, 1))*rng.uniform(.65, 1.28),
                      rng.uniform(.19, .48)*length, .69*r, depth-1)
            theta += rng.normal(0, .14)

    for _ in range(11 if young else 35):
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        theta = rng.uniform(0, 2*np.pi)
        width = rng.uniform(1.6, 3.7)
        for direction in (0, np.pi):
            fault(x, y, theta + direction, rng.uniform(55, 179), width, 2)
    fine = mask.resize((w, h), Image.Resampling.LANCZOS)
    return np.asarray(fine, F)/255, np.asarray(fine.filter(ImageFilter.GaussianBlur(2)), F)/255


def armor(rng, young):
    h, w = SIZE//2, SIZE
    def n(sx, sy=None):
        return grain(rng, h, w, sx, sy)

    field = n(128)*.6 + n(48)*.45 + n(21)*.3 + n(7)*.15
    dark = ramp((-n(32, 17) + .45*field - 1.1)*.85)
    grainy = n(2)*.7 + n(1)*.4
    # Vesicles cluster in cooler flow bands. The fine rim catches grazing light.
    pore_seed = .9*n(3) + .23*n(1) - field*.14 + dark*.18
    pores = ramp((pore_seed-1.48)*1.55)
    rim = 4*pores*(1-pores)
    crystal = ramp((n(4, 2) + .36*n(1) - 1.71)*1.9)
    veins = np.exp(-np.abs(n(89, 55)+.4*n(18)+.09*n(4))*18)*ramp(field+.39)
    split, fringe = cracks(rng, h, w, young)
    wear = .33 if young else 1.
    shade = (field*11 + 4*grainy - dark*8 - 42*pores + rim*9 + 17*veins
             + 50*crystal - 33*split - 40*fringe)
    base = albedo((49, 91, 130) if young else (50, 76, 104), wear*shade)
    base += (dark + crystal)[..., None]*np.array((8., 2., -6.), F)
    relief = wear*(.64*field + .061*grainy - .64*pores + .059*rim + .18*crystal
                   + .056*veins - .40*split - .46*fringe)
    rough = (.30 if young else .47) + wear*(grainy*.036 + dark*.077 + pores*.16
                                           - crystal*.47 - veins*.16 + fringe*.2)
    metal = .025 + .62*crystal + .12*veins
    return base, relief, rough, metal, (.18 if young else 1.)*unit(split+.16*fringe)


def hide(rng, young):
    h, w = SIZE//4, SIZE
    def n(sx, sy=None):
        return grain(rng, h, w, sx, sy)

    y = np.arange(h, dtype=F)[:, None]
    tone = .69*n(77) + .3*n(30) + .2*n(9)
    fold = y/26 + .61*n(92, 46) + .12*n(39, 22) + .016*n(8)
    wrinkles = np.exp(-np.abs(np.sin(fold*np.pi))*6) * ramp(.51 + n(105, 34))
    pores = ramp((n(2) - 1.37)*1.6)
    fleck = ramp((n(6) - 1.69)*1.1)
    grainy = n(1)
    wear = .65 if young else 1.
    base = albedo((39, 70, 100) if young else (33, 53, 78),
                  wear*(6*tone - 12*wrinkles - 9*pores - 9*fleck + 2*grainy))
    base[..., 0] += 4*n(64)
    relief = wear*(.20*tone - .21*wrinkles - .095*pores + .016*grainy + .027*n(3))
    return base, relief, .57 + .03*tone + .06*wrinkles, 0, 0


def tissue(rng, young):
    w = SIZE//4
    def n(sx, sy=None):
        return grain(rng, w, w, sx, sy)

    y, x = np.indices((w, w), dtype=F)
    cord = y*.21 + 1.5*n(72, 41) + .38*n(24) + .11*n(6)
    fibres = .42*np.sin(cord) + .22*np.sin(cord*3) + .29*n(38, 5) + .22*n(55)
    wet = ramp(fibres + .39)
    muscle = albedo((156, 43, 36) if young else (136, 31, 29), 30*fibres)
    yield muscle, .43*fibres + .014*n(1), .31 - .16*wet, 0, .49 + .23*wet

    striae = n(117, 2)
    fade = ramp((x/w + .018*striae + .01*n(12))/.82)
    enamel = np.array((123, 68, 38), F) + fade[..., None]*np.array((125, 162, 157), F)
    enamel += (3*striae + 3*n(14))[..., None]
    yield enamel, .035*striae + .012*n(1), .34 - fade*.13 + .022*striae, 0, 0

    flux = ramp(.5 + .29*n(55, 26) + .14*n(14) + .08*n(4))
    yield (albedo((14, 116, 161), 36*flux), .14*flux + .015*n(2), .38-.07*flux,
           0, .79 + .21*flux)
    glass = n(67)
    yield albedo((9, 10, 16), 1.7*glass), 0*glass, .076 + .009*glass, 0, 0


def build(young):
    rng = np.random.default_rng(82617 + young)
    age = 'Juvenile' if young else 'Adult'
    tiles = [(0, 0, armor(rng, young)), (1024, 0, hide(rng, young))]
    tiles.extend((1536, j*512, tile) for j, tile in enumerate(tissue(rng, young)))
    arrays = {k: np.empty((SIZE, SIZE, 3) if k in ('BaseColor', 'Normal')
                          else (SIZE, SIZE), dtype=np.uint8)
              for k in ('BaseColor', 'Normal', 'Roughness', 'Metallic', 'HeatMask')}
    for y, x, (base, height, rough, metal, heat) in tiles:
        h, w = height.shape
        area = np.s_[y:y+h, x:x+w]
        arrays['BaseColor'][area] = np.rint(base).clip(0, 255)
        # Texture V points up. PNG rows point down. Keep the normal in OpenGL space.
        dy, dx = np.gradient(height)
        normal = np.stack((-dx, dy, np.ones_like(height)), axis=2)
        normal /= np.linalg.norm(normal, axis=2, keepdims=True)
        arrays['Normal'][area] = np.rint((normal+1)*127.5)
        for key, field in zip(('Roughness', 'Metallic', 'HeatMask'), (rough, metal, heat)):
            arrays[key][area] = np.rint(255*unit(field))

    cool=arrays.pop("BaseColor")
    hot=cool.copy()
    for region, source, dest in [
        (np.s_[:1024], (49,91,130) if young else (50,76,104), (154,43,34) if young else (139,33,24)),
        (np.s_[1024:1536],(39,70,100) if young else (33,53,78),(95,17,19)),
        (np.s_[1536:,1024:1536],(14,116,161),(235,49,8))]:
        hot[region]=np.clip(cool[region].astype('f')-source+np.array(dest),0,255)
    cool[1536:,:512]=np.clip(cool[1536:,:512].astype('f')*[.27,.71,1.6],0,255)
    arrays['BaseColor_Hot']=hot
    arrays['BaseColor_Cool']=cool
    eye=arrays['EyeMask']=np.zeros((SIZE,SIZE),'uint8')
    seam=arrays['SeamMask']=np.zeros_like(eye)
    seam[1536:,1024:1536]=255
    eye[1536:,1536:]=255
    for key, values in arrays.items():
        path = OUT / f'T_{age}_{key}.png'
        with Image.fromarray(values) as image:
            image.save(path, compress_level=5)
        with Image.open(path) as image:
            assert image.size == (SIZE, SIZE)
            assert np.array_equal(np.asarray(image), values)
    print(age, 'basalt mean', cool[:1024].mean((0, 1)).round(1),
          'crack coverage', np.mean(arrays['HeatMask'][:1024] > 42),
          'minimum normal Z', arrays['Normal'][..., 2].min())


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    build(False)
    build(True)
