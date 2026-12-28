"""Bake the two supplied 2960x1280 front-end marks, preserving their shared origin."""
from pathlib import Path
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
from shapely import linestrings, line_merge, multilinestrings

base = Path(__file__).resolve().parent
palette = ('F3F7FB', 'FF6D26', '3CE2F2')


def outline(mask):
    # Trace the pixel-cell boundaries, including interior counters.
    edges = []
    for axis in (0, 1):
        y, x = np.nonzero(np.diff(mask, axis=axis, prepend=False, append=False))
        start = np.column_stack((x, y))
        edges.append(np.stack((start, start + (1-axis, axis)), axis=1))
    rings = line_merge(multilinestrings(linestrings(np.vstack(edges))))
    paths = []
    for ring in getattr(rings, 'geoms', [rings]):
        coords = ring.simplify(.85).coords
        paths.append('M' + ' '.join(f'{int(x)},{int(y)}' for x, y in coords) + 'Z')
    return ''.join(paths)


def straighten_bars(mask):
    # Fit the long horizontal and vertical runs of the shared barcode.
    # Only move near-axis edges, leaving the broken ends and flying pieces intact.
    bars = mask[:, :750]
    for plane, threshold in [(bars, 100), (bars.T, 200)]:
        edges = np.diff(plane, axis=1, prepend=False)
        counts = edges.sum(axis=0)
        for x in np.flatnonzero((counts >= threshold) & (counts == ndi.maximum_filter1d(counts, 7))):
            if x < 4 or x + 4 >= plane.shape[1]:
                continue
            left, right = plane[:, x-4], plane[:, x+3]
            stable = ndi.minimum_filter1d(left != right, 9)
            plane[stable, x-3:x] = left[stable, None]
            plane[stable, x:x+3] = right[stable, None]


def bake(lang):
    name = base / f'T_Logo_{lang}'
    pixels = np.asarray(Image.open(name.with_suffix('.png')).convert('RGBA'), dtype=np.int16)
    assert pixels.shape == (1280, 2960, 4)
    r, g, b, a = pixels.transpose(2, 0, 1)
    ink = (np.maximum(r, b) * a.astype(np.int32) >= 31000)
    layers = np.where(r-b > 80, 1, np.where(b-r > 70, 2, 0))
    svg = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 2960 1280" width="2960" height="1280">']
    sdf = np.empty(pixels.shape[:2] + (3,), dtype=np.uint8)
    for index, color in enumerate(palette):
        mask = ink & (layers == index)
        # Discard isolated specks from the emblem source, keeping fine strokes.
        labels, _ = ndi.label(mask)
        mask &= (np.bincount(labels.ravel())[labels] >= 14)
        if index == 0:
            straighten_bars(mask)
        svg.append(f'<path fill="#{color}" fill-rule="evenodd" d="{outline(mask)}"/>')
        distance = ndi.distance_transform_edt(mask) - ndi.distance_transform_edt(~mask)
        distance -= .5 * np.sign(distance)
        # Filter sub-texel quantization along diagonal contours before encoding.
        distance = ndi.gaussian_filter(distance, .68)
        sdf[:, :, index] = np.rint(np.clip(.5 + distance / 48, 0, 1) * 255)
        print(lang, color, int(mask.sum()))
    name.with_suffix('.svg').write_text('\n'.join(svg + ['</svg>']), encoding='utf8')
    Image.fromarray(sdf).save(str(name) + '_SDF.png')
    return sdf


if __name__ == '__main__':
    zh = bake('ZH')
    en = bake('EN')
    assert np.array_equal(zh[:, :1300], en[:, :1300])
