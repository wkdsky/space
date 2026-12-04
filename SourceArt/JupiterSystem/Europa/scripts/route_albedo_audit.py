"""Sample both packaged sRGB textures on identical physical routes, independent of a camera.

Usage: python route_albedo_audit.py V1.glb V2.glb route_csv_directory output_json
"""
from pathlib import Path
import csv
import hashlib
import io
import json
import struct
import sys

import numpy as np
from PIL import Image

from glb_io import read_glb


def read_asset(path):
    data = Path(path).read_bytes()
    positions, faces, _, uv, doc = read_glb(path)
    json_size = struct.unpack_from('<I', data, 12)[0]
    bin_start = 28 + json_size
    image = doc['images'][0]
    view = doc['bufferViews'][image['bufferView']]
    start = bin_start + view.get('byteOffset', 0)
    png = data[start:start + view['byteLength']]
    albedo = np.array(Image.open(io.BytesIO(png)).convert('RGB'), np.float64)
    return positions[faces], uv[faces], albedo, hashlib.sha256(data).hexdigest()


def route_samples(path, interval):
    with path.open() as handle:
        rows = list(csv.DictReader(handle))
    ends = np.array([float(row['arc_end_m']) for row in rows])
    stations = np.arange(interval/2, ends[-1], interval)
    locations = np.searchsorted(ends, stations)
    face_ids = []
    positions = []
    for loc, s in zip(locations, stations):
        row = rows[loc]
        a, b = [float(row['arc_' + key + '_m']) for key in ['start', 'end']]
        start = np.array([float(row['start_' + axis]) for axis in 'xyz'])
        end = np.array([float(row['end_' + axis]) for axis in 'xyz'])
        positions.append(start + (end - start) * ((s - a) / (b - a)))
        face_ids.append(int(row['face_index']))
    return np.array(positions), np.array(face_ids)


def sample_albedo(asset, p, faces):
    triangles, all_uv, pixels, _ = asset
    a, b, c = triangles[faces].transpose(1, 0, 2)
    u = b-a
    v = c-a
    dp = p-a
    def dot(x, y):
        return (x*y).sum(1)
    uu, vv, uv = dot(u, u), dot(v, v), dot(u, v)
    pu, pv = dot(dp, u), dot(dp, v)
    denom = uu*vv - uv*uv
    wu, wv = (vv*pu-uv*pv)/denom, (uu*pv-uv*pu)/denom
    weights = np.stack([1-wu-wv, wu, wv], axis=1)
    tex = np.einsum('nt,ntd->nd', weights, all_uv[faces])
    xy = tex*np.array(pixels.shape[:2][::-1])-.5
    corner = np.floor(xy).astype(int)
    frac = xy-corner
    xy0 = np.clip(corner, 0, np.array(pixels.shape[:2][::-1])-1)
    xy1 = np.clip(corner+1, 0, np.array(pixels.shape[:2][::-1])-1)
    x0,y0 = xy0.T
    x1,y1 = xy1.T
    fx,fy = frac.T
    top = pixels[y0,x0]*(1-fx[:,None])+pixels[y0,x1]*fx[:,None]
    bottom = pixels[y1,x0]*(1-fx[:,None])+pixels[y1,x1]*fx[:,None]
    return top*(1-fy[:,None])+bottom*fy[:,None]


def measure(rgb):
    # Deviation from the two-neighbor midpoint, in 0..255 sRGB channel units.
    second = abs(rgb[1:-1] - (rgb[:-2]+rgb[2:])/2).mean(axis=1)
    return dict(mean=float(second.mean()), median=float(np.median(second)),
                p90=float(np.quantile(second,.90)), p95=float(np.quantile(second,.95)),
                maximum=float(second.max()))


def main():
    old_path,new_path,route_dir,output = sys.argv[1:]
    old,new = read_asset(old_path),read_asset(new_path)
    interval = .5
    result = dict(
        source_v1_sha256=old[-1], source_v2_sha256=new[-1],
        interval_m=interval, units='mean absolute sRGB channel difference, 0..255',
        method='At 0.5 m intervals on each path, compare the bilinear base colour of the actual exported triangle and UV against the linear mean of the preceding and following sample. Use glTF image-space UVs; no camera, light, shading normal, mipmap or height program. Statistics include authentic material boundaries. They describe this path sample only.',
        routes={})
    for path in sorted(Path(route_dir).glob('route_*.csv')):
        p,faces=route_samples(path,interval)
        result['routes'][path.stem[6:]]=dict(samples=len(p),
            V1=measure(sample_albedo(old,p,faces)),V2=measure(sample_albedo(new,p,faces)))
    assert len(result['routes'])==6
    Path(output).write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    main()
