"""Titan (SaturnSystem) planet body: procedural low-poly sphere, baked BaseColor, FBX/GLB/blend, landmarks.

Run (headless):  blender -b --factory-startup --python Tools/Art/build_titan_body.py
Env SKIP_TEX=1 skips the 2K texture paint (geometry iteration only).
Outputs go to SourceArt/SaturnSystem/Titan. Body only: no buildings, plants or creatures.
Frame: origin = planet centre, +Z north pole, +X = lat 0 / lon 0, lon grows towards +Y.
"""
import bpy, bmesh, numpy as np, math, json, os, time, zlib, struct
from pathlib import Path
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

T0 = time.time()
PID, SYSTEM = 'Titan', 'SaturnSystem'
OUT = Path('D:/projects/space/SourceArt') / SYSTEM / PID
PREV = OUT / 'Previews'
R0, R_SEA = 450.0, 446.0
MPD = R0 * math.pi / 180.0          # metres per degree on the reference sphere
TRI_TARGET = 10500
MAX_EDGE = float(os.environ.get('MAX_EDGE', '34'))
TEX = 2048
SKIP_TEX = os.environ.get('SKIP_TEX') == '1'


def log(*a):
    print('[Titan %5.0fs]' % (time.time() - T0), *a, flush=True)


# ---------------------------------------------------------------- math helpers
def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    t = np.asarray(t)[..., None] if np.ndim(t) else t
    return a * (1.0 - t) + b * t


def ldir(lat, lon):
    la, lo = math.radians(lat), math.radians(lon)
    return np.array([math.cos(la) * math.cos(lo), math.cos(la) * math.sin(lo), math.sin(la)])


def frame(lat, lon):
    up = ldir(lat, lon)
    lo = math.radians(lon)
    east = np.array([-math.sin(lo), math.cos(lo), 0.0])
    return up, east, np.cross(up, east)


def arc(D, c):
    return R0 * np.arccos(np.clip(D @ c, -1.0, 1.0))


def hexc(s):
    return np.array([int(s[i:i + 2], 16) for i in (1, 3, 5)]) / 255.0


class Noise:
    """Smooth, seedable 3D noise (sum of random plane waves), ~[-1,1]."""

    def __init__(self, seed, n=7):
        r = np.random.default_rng(seed)
        v = r.normal(size=(n, 3))
        self.v = v / np.linalg.norm(v, axis=1, keepdims=True)
        self.ph = r.uniform(0, 2 * np.pi, n)
        self.a = r.uniform(0.6, 1.0, n)
        self.norm = math.sqrt((self.a ** 2).sum() / 2.0)

    def __call__(self, P, wl):
        k = self.v * (2 * np.pi / wl)
        return np.clip((np.sin(P @ k.T + self.ph) * self.a).sum(1) / self.norm / 2.0, -1, 1)


NZ = [Noise(1000 + i) for i in range(20)]


def smooth_table(pts, width, step=0.5, xmax=300.0):
    xs, ys = zip(*pts)
    rr = np.arange(0, xmax, step)
    hh = np.interp(rr, xs, ys)
    k = int(width / step) | 1
    pad = np.pad(hh, (k // 2, k // 2), mode='edge')
    return rr, np.convolve(pad, np.ones(k) / k, mode='valid')


# ---------------------------------------------------------------- Titan layout
C_STATION = ldir(32, -35)
C_BOWL = ldir(62, 0)
_, E_BOWL, N_BOWL = frame(62, 0)
C_VOLC = ldir(34, 8)
_, E_VOLC, N_VOLC = frame(34, 8)
C_LAKE = ldir(-28, -25)
C_THEATER = ldir(-42, 15)

# Echo Bowl radial profile (arc metres from bowl centre -> absolute R)
BOWL_PTS = [(0, 437.6), (12, 438.0), (13.5, 438.6), (17, 446.3), (25, 448.4), (26.6, 450.0),
            (33, 452.2), (41, 462.0), (43.2, 462.3), (59, 436.0), (80, 436.0)]
BR, BH = smooth_table(BOWL_PTS, 3.0)
# Sotera cryovolcano radial profile (arc metres from summit -> height above local base)
VOLC_PTS = [(0, 38.8), (9, 38.8), (18, 42.4), (82, 17.0), (122, 15.0), (172, 0), (300, 0)]
VR, VH = smooth_table(VOLC_PTS, 9.0)

PADS = [  # id, lat, lon, flat radius, blend width, target R (None = local, ('d',x) = local+x)
    dict(id='warm_island_station', lat=32, lon=-35, flat=56, blend=40, tgt=450.0),
    dict(id='sotera_volcano_pad', lat=21.0, lon=8, flat=30, blend=20, tgt=None),
    dict(id='albatross_sandsea_pad', lat=5, lon=30, flat=36, blend=24, tgt=450.0),
    dict(id='warm_bear_basin', lat=-8, lon=-45, flat=36, blend=24, tgt=449.0),
    dict(id='silkwood_highland_pad', lat=-26, lon=25, flat=31, blend=20, tgt=None),
    dict(id='flower_theater', lat=-42, lon=15, flat=33, blend=14, tgt=('d', -1.5)),
]
for p in PADS:
    p['c'] = ldir(p['lat'], p['lon'])

RIVER_DEF = [dict(a=(-2, -82), b=(40.5, -76), amp=3.2, ph=0.4, fq=2.3),
             dict(a=(0, 52), b=(41, 62), amp=3.0, ph=1.7, fq=2.0),
             dict(a=(-4, 118), b=(41, 106), amp=3.4, ph=2.9, fq=2.6)]
RIV = []
for i, rd in enumerate(RIVER_DEF):
    t = np.linspace(0, 1, 300)
    lat = rd['a'][0] + (rd['b'][0] - rd['a'][0]) * t
    lon = rd['a'][1] + (rd['b'][1] - rd['a'][1]) * t + rd['amp'] * np.sin(2 * np.pi * rd['fq'] * t + rd['ph']) * np.sin(np.pi * t)
    la, lo = np.radians(lat), np.radians(lon)
    pts = np.stack([np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)], 1)
    RIV.append(dict(pts=pts, lat=lat, lon=lon,
                    W=19 + 3 * np.sin(2 * np.pi * 3 * t + rd['ph']),
                    dep=5.0 + 0.9 * np.sin(2 * np.pi * 2.2 * t + rd['ph'] * 1.3),
                    st=smooth(t / 0.07)))


def river_fields(D, lat):
    n = len(D)
    cut = np.zeros(n)
    geo = np.zeros(n)
    idx = np.where((lat > -9) & (lat < 49))[0]
    if idx.size:
        Dm = D[idx]
        ar = np.arange(idx.size)
        for R in RIV:
            dots = Dm @ R['pts'].T
            j = dots.argmax(1)
            dist = R0 * np.arccos(np.clip(dots[ar, j], -1, 1))
            prof = 1 - smooth((dist - R['W'][j] / 2) / 18.0)
            cut[idx] = np.maximum(cut[idx], R['dep'][j] * R['st'][j] * prof)
            geo[idx] = np.maximum(geo[idx], prof * R['st'][j])
    return cut, geo


def notch_weight(az):
    da = np.abs((az - math.pi + math.pi) % (2 * math.pi) - math.pi)   # |az - 180deg|, wrapped
    da = np.abs(((az % (2 * math.pi)) - math.pi))
    return 1 - smooth((da - 0.24) / 0.18)


def field(D, pads=True):
    """Terrain radius + helper masks for unit directions D (N,3)."""
    P = D * R0
    z = np.clip(D[:, 2], -1, 1)
    lat = np.degrees(np.arcsin(z))
    lon = np.degrees(np.arctan2(D[:, 1], D[:, 0]))
    F = dict(lat=lat, lon=lon)

    # volcano footprint
    rV = arc(D, C_VOLC) * (1 + 0.03 * NZ[7](P, 260))
    azV = np.arctan2(D @ E_VOLC, D @ N_VOLC)
    cone = np.interp(rV, VR, VH)
    wV = 1 - smooth((rV - 115) / 60)

    # base land / north methane basin (coast pushed north around the station headland)
    head = 4.0 * np.exp(-(arc(D, C_STATION) / 150.0) ** 2)
    coast = 33.0 + 1.6 * NZ[0](P, 600) + head
    t1 = smooth((lat - (coast - 5)) / 8)
    t2 = smooth((lat - (coast + 3)) / 6)
    base = 450.0 - 5.0 * t1 - 9.0 * t2
    h = base + (0.9 * NZ[1](P, 160)) * (1 - 0.5 * t2)

    # silkwood highland plateau
    cl = np.sqrt(np.maximum(1 - z * z, 0))
    dN = (-20 - lat) * MPD
    dS = (lat + 52) * MPD
    dE = (60 - np.abs(lon)) * MPD * cl
    wH = smooth(dN / 12.0) * smooth(dS / 70.0) * smooth(dE / 70.0)
    h = h + wH * (17.0 + 1.6 * NZ[3](P, 150) + 0.8 * NZ[4](P, 60))
    rL = arc(D, C_LAKE)
    lake = (1 - smooth((rL - 8) / 18)) * wH
    h = h - 3.0 * lake

    # dry river channels (geometry mask first, cut applied after dunes)
    rcut, rgeo = river_fields(D, lat)

    # shangri-la dunes
    env = smooth((lat + 15) / 4) * (1 - smooth((lat - 22) / 4))
    y = lat * MPD + 14 * NZ[5](P, 180) + 6 * NZ[6](P, 70)
    x = np.mod(y / 116.0, 1.0) * 116.0
    prof = smooth((x - 36) / 40) - smooth((x - 76) / 40)
    A = 7.5 + 4.0 * (0.5 + 0.5 * NZ[8](P, 200))
    dw = env * (1 - wV) * (1 - wH) * (1 - rgeo)
    dune = dw * A * prof
    h = h + dune

    # sotera volcano
    h = h + cone

    # echo bowl (absolute profile blended over the seabed)
    rBraw = arc(D, C_BOWL)
    rB = rBraw * (1 + 0.03 * NZ[9](P, 150))
    azB = np.arctan2(D @ E_BOWL, D @ N_BOWL)
    bowlR = np.interp(rB, BR, BH)
    win = np.clip(1 - np.abs(rB - 42) / 10, 0, 1)
    bowlR = bowlR - 8.0 * notch_weight(azB) * smooth(win) + 1.0 * NZ[10](P, 60) * np.clip(1 - np.abs(rB - 42) / 6, 0, 1)
    wB = 1 - smooth((rB - 57) / 9)
    h = h * (1 - wB) + bowlR * wB

    # river cut (fades out where the ground meets the sea)
    h = h - rcut * np.clip((h - 440.5) / 4.0, 0, 1)

    detail = np.maximum.reduce([wB, 0.8 * (rV < 180), 0.9 * rgeo,
                                np.clip(0.8 * 4 * wH * (1 - wH), 0, 0.8),
                                0.55 * env * (1 - wH) * (1 - wV), np.full(len(D), 0.12)])
    theater = arc(D, C_THEATER)
    if pads:
        for p in PADS:
            r = arc(D, p['c'])
            w = 1 - smooth((r - p['flat']) / p['blend'])
            h = h * (1 - w) + p['tgt_r'] * w
            detail = np.maximum(detail, ((r < p['flat'] + p['blend'] + 8) * 1.0))
    F.update(h=h, wH=wH, wV=wV, wB=wB, rB=rB, azB=azB, rV=rV, azV=azV, rL=rL, lake=lake,
             rT=theater, geo=rgeo, dune=dune, dw=dw, A=A, detail=detail)
    return F


def init_pads():
    for p in PADS:
        p['tgt_r'] = 0.0
    for p in PADS:
        if p['tgt'] is None:
            p['tgt_r'] = float(field(p['c'][None], pads=False)['h'][0])
        elif isinstance(p['tgt'], tuple):
            p['tgt_r'] = float(field(p['c'][None], pads=False)['h'][0]) + p['tgt'][1]
        else:
            p['tgt_r'] = float(p['tgt'])
        log('pad', p['id'], 'target R = %.2f' % p['tgt_r'])


# ---------------------------------------------------------------- colours
CL = {k: hexc(v) for k, v in dict(
    land_a='#5E4733', land_b='#6A5039', wet='#4B3E33', seabed='#342F2C',
    dune_v='#543B26', dune_c='#6E4E32', amber='#C89D66', cream='#D9D2C5', cliff='#A7804F',
    lake='#7A8A8C', theater='#E2D8C2', ice='#A8BFC6', ice_dark='#86A3AD', ice_light='#C9DCE0',
    summit='#C6D1D6', crater='#7F97A0', river='#4B3E33').items()}
BOWL_COL = [(0, '#5F7482'), (13, '#5F7482'), (17, '#8EA0AA'), (25, '#B4C4CC'), (26.6, '#8EA0AA'),
            (33, '#A9BAC3'), (38, '#8EA0AA'), (41, '#C6D1D6'), (43.2, '#C6D1D6'), (50, '#A3B3BC'),
            (59, '#8EA0AA'), (80, '#8EA0AA')]
BCX = np.array([b[0] for b in BOWL_COL])
BCC = np.stack([hexc(b[1]) for b in BOWL_COL])


def colors(F, D):
    P = D * R0
    h = F['h']
    c = mix(CL['land_a'], CL['land_b'], 0.5 + 0.5 * NZ[11](P, 160))
    c = mix(c, CL['wet'], smooth((449.0 - h) / 3.5))
    c = mix(c, CL['seabed'], smooth((443.0 - h) / 6.0))
    dt = np.clip(F['dune'] / np.maximum(F['A'], 1e-3), 0, 1)
    c = mix(c, mix(CL['dune_v'], CL['dune_c'], dt), np.clip(F['dw'] * 1.6, 0, 1))
    wH = F['wH']
    m = 0.5 + 0.5 * np.clip(NZ[12](P, 100) + 0.4 * NZ[13](P, 42), -1, 1)
    hc = mix(CL['amber'], CL['cream'], smooth((m - 0.52) / 0.10))
    c = mix(c, hc, smooth((wH - 0.12) / 0.25))
    c = mix(c, CL['cliff'], np.clip(4 * wH * (1 - wH), 0, 1) * 0.7)
    c = mix(c, CL['lake'], smooth(F['lake'] * 1.5))
    c = mix(c, CL['theater'], 0.85 * (1 - smooth((F['rT'] - 33) / 10)))
    # volcano
    rV, azV = F['rV'], F['azV']
    s = np.sin(azV * 9 + 1.2 * NZ[14](P, 220))
    v = mix(CL['ice'], CL['ice_dark'], 0.85 * smooth((s - 0.35) / 0.25) * smooth((rV - 22) / 8))
    v = mix(v, CL['ice_light'], 0.8 * smooth((-s - 0.5) / 0.2) * smooth((rV - 22) / 8))
    v = mix(v, CL['summit'], 1 - smooth((rV - 12) / 5))
    v = mix(v, CL['crater'], 1 - smooth((rV - 6) / 3))
    c = mix(c, v, 1 - smooth((rV - 140) / 26))
    # rivers
    c = mix(c, CL['river'], smooth(F['geo'] * 1.4))
    # bowl
    rB = F['rB']
    bc = np.stack([np.interp(rB, BCX, BCC[:, i]) for i in range(3)], 1)
    c = mix(c, bc, F['wB'])
    c = c * (1.0 + 0.05 * NZ[15](P, 90))[:, None]
    return np.clip(c, 0, 1)


# ---------------------------------------------------------------- IO helpers
def write_png(path, arr):
    h, w, _ = arr.shape
    raw = np.concatenate([np.zeros((h, 1), np.uint8), arr.reshape(h, w * 3)], axis=1).tobytes()

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    data = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
    Path(path).write_bytes(data)


def chunked(fn, D, size=16384):
    outs = []
    for i in range(0, len(D), size):
        outs.append(fn(D[i:i + size]))
    return outs


# ---------------------------------------------------------------- build
def build_mesh():
    bm = bmesh.new()
    try:
        bmesh.ops.create_icosphere(bm, subdivisions=8, radius=1.0, calc_uvs=False)
    except TypeError:
        bmesh.ops.create_icosphere(bm, subdivisions=8, diameter=1.0, calc_uvs=False)
    me = bpy.data.meshes.new('SM_' + PID)
    bm.to_mesh(me)
    bm.free()
    n = len(me.vertices)
    co = np.empty(n * 3)
    me.vertices.foreach_get('co', co)
    D = co.reshape(-1, 3)
    D = D / np.linalg.norm(D, axis=1, keepdims=True)
    parts = chunked(lambda d: (lambda f: (f['h'], f['detail']))(field(d)), D)
    h = np.concatenate([p[0] for p in parts])
    detail = np.concatenate([p[1] for p in parts])
    me.vertices.foreach_set('co', (D * h[:, None]).ravel())
    me.update()
    obj = bpy.data.objects.new('SM_' + PID, me)
    bpy.context.scene.collection.objects.link(obj)
    vg = obj.vertex_groups.new(name='detail')
    q = np.round(detail * 20) / 20
    for w in np.unique(q):
        vg.add([int(i) for i in np.where(q == w)[0]], float(w), 'REPLACE')
    log('fine mesh', n, 'verts, R range %.1f-%.1f' % (h.min(), h.max()))
    return obj


def decimate(obj):
    nfaces = len(obj.data.polygons)
    mod = obj.modifiers.new('Decimate', 'DECIMATE')
    mod.decimate_type = 'COLLAPSE'
    mod.ratio = TRI_TARGET / nfaces
    mod.vertex_group = 'detail'
    mod.vertex_group_factor = float(os.environ.get('VGF', '1.0'))
    mod.use_collapse_triangulate = True
    dg = bpy.context.evaluated_depsgraph_get()
    new = bpy.data.meshes.new_from_object(obj.evaluated_get(dg))
    old = obj.data
    obj.modifiers.clear()
    obj.vertex_groups.clear()
    obj.data = new
    new.name = 'SM_' + PID
    bpy.data.meshes.remove(old)
    log('decimated to', len(new.polygons), 'tris')


def refine_pads(bm):
    """Split long edges around landing pads so flat areas keep real flat triangles."""
    for it in range(8):
        edges = []
        for e in bm.edges:
            a, b = e.verts[0].co, e.verts[1].co
            L = (a - b).length
            if L < 7.0:
                continue
            if L > MAX_EDGE:
                edges.append(e)
                continue
            mid = ((a + b) * 0.5).normalized()
            m = np.array(mid[:])
            for p in PADS:
                if R0 * math.acos(max(-1.0, min(1.0, float(m @ p['c'])))) < p['flat'] + p['blend'] and L > p['flat'] / 3.5:
                    edges.append(e)
                    break
        if not edges:
            break
        bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=False)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        bm.verts.ensure_lookup_table()
        snap(bm)
        log('refine pass', it, 'split', len(edges), 'edges ->', len(bm.faces), 'tris')


def snap(bm):
    co = np.array([v.co[:] for v in bm.verts])
    D = co / np.linalg.norm(co, axis=1, keepdims=True)
    h = np.concatenate(chunked(lambda d: field(d)['h'], D))
    for v, d, r in zip(bm.verts, D, h):
        v.co = Vector(d * r)


def finalize_geometry(obj):
    me = obj.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    bvh = BVHTree.FromBMesh(bm)
    poles = []
    for s in (1, -1):
        loc, nor, idx, dist = bvh.ray_cast(Vector((0, 0, 1500.0 * s)), Vector((0, 0, -s)))
        poles.append((s, loc, idx))
    for s, loc, idx in poles:
        bm.faces.ensure_lookup_table()
        res = bmesh.ops.poke(bm, faces=[bm.faces[idx]], offset=0.0, use_relative_offset=False, center_mode='MEAN')
        res['verts'][0].co = loc
        bm.faces.ensure_lookup_table()
        bvh = BVHTree.FromBMesh(bm)
    # re-snap every vertex onto the analytic terrain so pads and profiles are exact
    snap(bm)
    refine_pads(bm)
    bmesh.ops.dissolve_degenerate(bm, dist=0.05, edges=bm.edges)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    snap(bm)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.shade_flat()
    me.update()
    # QA
    bm = bmesh.new()
    bm.from_mesh(me)
    qa = dict(triangles=len(bm.faces), vertices=len(bm.verts),
              non_manifold_edges=sum(1 for e in bm.edges if not e.is_manifold),
              loose_vertices=sum(1 for v in bm.verts if not v.link_edges),
              degenerate_faces=sum(1 for f in bm.faces if f.calc_area() < 1e-4),
              all_triangles=all(len(f.verts) == 3 for f in bm.faces),
              contiguous=all(e.is_contiguous for e in bm.edges))
    bm.free()
    log('QA', qa)
    return qa


def mesh_arrays(me):
    n = len(me.vertices)
    co = np.empty(n * 3)
    me.vertices.foreach_get('co', co)
    V = co.reshape(-1, 3)
    li = np.empty(len(me.loops), dtype=np.int32)
    me.loops.foreach_get('vertex_index', li)
    T = li.reshape(-1, 3)
    return V, T


def build_uv(me):
    V, T = mesh_arrays(me)
    Dn = V / np.linalg.norm(V, axis=1, keepdims=True)
    lon = np.degrees(np.arctan2(Dn[:, 1], Dn[:, 0]))
    lat = np.degrees(np.arcsin(np.clip(Dn[:, 2], -1, 1)))
    u = lon / 360.0 + 0.5
    v = lat / 180.0 + 0.5
    pole = np.abs(lat) > 89.999
    U = u[T].copy()
    Vv = v[T].copy()
    isp = pole[T]
    U[isp] = np.nan
    lo = np.nanmin(U, axis=1)
    hi = np.nanmax(U, axis=1)
    seam = (hi - lo) > 0.5
    fix = seam[:, None] & (U < 0.5)
    U[fix] += 1.0
    pm = np.nanmean(U, axis=1)
    U = np.where(np.isnan(U), pm[:, None], U)
    uvl = me.uv_layers.new(name='UVMap')
    assert all(p.loop_start == 3 * i for i, p in enumerate(me.polygons))
    uvl.data.foreach_set('uv', np.stack([U.ravel(), Vv.ravel()], 1).ravel())
    log('UV done, seam faces', int(seam.sum()), 'pole corners', int(isp.sum()))


def paint_texture(path):
    W = H = TEX
    img = np.zeros((H, W, 3), np.uint8)
    lons = np.radians((np.arange(W) + 0.5) / W * 360.0 - 180.0)
    rows_per = 16
    for j0 in range(0, H, rows_per):
        lats = np.radians((np.arange(j0, j0 + rows_per) + 0.5) / H * 180.0 - 90.0)
        la, lo = np.meshgrid(lats, lons, indexing='ij')
        D = np.stack([np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)], -1).reshape(-1, 3)
        F = field(D)
        img[j0:j0 + rows_per] = (colors(F, D) * 255 + 0.5).astype(np.uint8).reshape(rows_per, W, 3)
        if (j0 // rows_per) % 32 == 0:
            log('texture rows', j0)
    write_png(path, img[::-1])


def make_material(obj, png):
    mat = bpy.data.materials.new('M_%s_Surface' % PID)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes['Principled BSDF']
    tex = nt.nodes.new('ShaderNodeTexImage')
    tex.image = bpy.data.images.load(str(png))
    tex.image.colorspace_settings.name = 'sRGB'
    nt.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])
    bsdf.inputs['Metallic'].default_value = 0.0
    bsdf.inputs['Roughness'].default_value = 0.85
    nt.nodes.active = tex
    obj.data.materials.clear()
    obj.data.materials.append(mat)


def raycast(bvh, d):
    loc, nor, idx, dist = bvh.ray_cast(Vector(d * 1500.0), Vector(-d))
    return loc.length if loc is not None else None


def landmarks(obj, qa):
    me = obj.data
    V, T = mesh_arrays(me)
    a, b, c = V[T[:, 0]], V[T[:, 1]], V[T[:, 2]]
    nrm = np.cross(b - a, c - a)
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True)
    cen = (a + b + c) / 3
    slope = np.degrees(np.arccos(np.clip((nrm * cen).sum(1) / np.linalg.norm(cen, axis=1), -1, 1)))
    Dv = V / np.linalg.norm(V, axis=1, keepdims=True)
    bvh = BVHTree.FromObject(obj, bpy.context.evaluated_depsgraph_get())

    def stat(c, flat):
        m = arc(Dv, c)[T].max(1) <= flat
        return None if m.sum() == 0 else dict(max=float(slope[m].max()))

    items = []

    def add(id, typ, lat, lon, flat=0.0, notes=''):
        d = ldir(lat, lon)
        s = stat(d, flat) if flat > 0 else None
        items.append(dict(id=id, type=typ, unit_dir=[round(float(x), 6) for x in d],
                          lat_lon_deg=[lat, lon], surface_radius_m=round(raycast(bvh, d), 3),
                          flat_radius_m=flat, max_measured_slope_deg=round(s['max'], 2) if s else None,
                          notes=notes))

    for p in PADS:
        typ = 'landing_site' if p['id'] in ('warm_island_station', 'sotera_volcano_pad', 'albatross_sandsea_pad',
                                            'silkwood_highland_pad') else 'poi'
        note = dict(warm_island_station='暖岛站海岸台地：3座温室穹顶/精炼塔/小码头/主停机坪',
                    sotera_volcano_pad='索特拉冰火山山腰南侧着陆坪',
                    albatross_sandsea_pad='香格里拉沙海丘间平地：坠毁信天翁号 + 沙海着陆区',
                    warm_bear_basin='沙海丘间盆地：暖团母兽领地（略低于周边，R=449）',
                    silkwood_highland_pad='丝帘林高地着陆坪',
                    flower_theater='花之剧场圆形凹台（比高地低1.5m）：可选Boss兰后').get(p['id'], '')
        add(p['id'], typ, p['lat'], p['lon'], float(p['flat']), note)
    # echo bowl
    add('echo_bowl_center', 'poi', 62, 0, 0.0, '回声碗中心（深池 R≈438，直径30m；歌后盘踞）')
    add('echo_bowl_battle_terrace', 'poi', 62 - 21 / MPD, 0, 0.0, '深池外围双层战斗冰台（半径≈17–32m），坡度≈17–19°')
    add('echo_bowl_glide_notch', 'poi', 62 - 42 / MPD, 0, 0.0, '碗沿朝南（冰火山方向）的滑翔切口，R≈454')
    add('sotera_volcano_summit', 'poi', 34, 8, 0.0, '索特拉冰火山顶（滑翔起飞点）；顶部小火山口')
    add('sotera_volcano_flank_south', 'poi', 34 - 50 / MPD, 8, 0.0, '冰火山南坡，滑翔路线沿此向北切入回声碗')
    add('lake_silkwood_mist_heron', 'poi', -28, -25, 22.0, '丝帘林边缘浅湖凹槽（雾裙鹭），直径45m深3m')
    for i, r in enumerate(RIV):
        add('dry_river_%d_source' % (i + 1), 'poi', round(float(r['lat'][0]), 3), round(float(r['lon'][0]), 3), 0.0,
            '干河道%d起点（沙海北缘）' % (i + 1))
        add('dry_river_%d_mouth' % (i + 1), 'hazard', round(float(r['lat'][-1]), 3), round(float(r['lon'][-1]), 3), 0.0,
            '干河道%d入海口：UE甲烷雨季充水，开放鲸仔航道' % (i + 1))
    items.append(dict(id='methane_sea_level', type='ring', unit_dir=None, lat_lon_deg=None,
                      surface_radius_m=R_SEA, flat_radius_m=0.0, max_measured_slope_deg=None,
                      notes='UE叠加的液态甲烷海球壳半径 R_sea=446m'))

    # region slope stats
    cbowl = C_BOWL
    cen_d = cen / np.linalg.norm(cen, axis=1, keepdims=True)
    rbc = arc(cen_d, cbowl)

    def band(lo, hi, c=cbowl, extra=None):
        r = arc(cen_d, c)
        m = (r >= lo) & (r <= hi)
        if extra is not None:
            m &= extra
        return None if m.sum() == 0 else dict(n=int(m.sum()), p50=round(float(np.percentile(slope[m], 50)), 1),
                                              p95=round(float(np.percentile(slope[m], 95)), 1),
                                              max=round(float(slope[m].max()), 1))
    lat_c = np.degrees(np.arcsin(np.clip(cen_d[:, 2], -1, 1)))
    lon_c = np.degrees(np.arctan2(cen_d[:, 1], cen_d[:, 0]))

    def band_lat(la0, la1, lo0, lo1):
        m = (lat_c > la0) & (lat_c < la1) & (lon_c > lo0) & (lon_c < lo1) & (arc(cen_d, C_VOLC) > 150) & (arc(cen_d, C_BOWL) > 70)
        return dict(n=int(m.sum()), p50=round(float(np.nanpercentile(slope[m], 50)), 1), p95=round(float(np.nanpercentile(slope[m], 95)), 1))
    rc = np.linalg.norm(cen, axis=1)
    stats = dict(
        bowl_inner_wall_33_41=band(33, 41), bowl_outer_wall_44_58=band(44.5, 58),
        bowl_terraces_17_32=band(17, 32), bowl_pool_0_13=band(0, 13),
        volcano_flank_18_82=band(18, 82, C_VOLC), volcano_bench_82_122=band(82, 122, C_VOLC),
        tidal_shoal=band_lat(28, 42, -65, -12),
        sand_sea_p95=round(float(np.percentile(slope[(lat_c > -12) & (lat_c < 19)], 95)), 1),
        sand_sea_p50=round(float(np.percentile(slope[(lat_c > -12) & (lat_c < 19)], 50)), 1),
        whole_planet_p95=round(float(np.nanpercentile(slope, 95)), 1))
    doc = dict(planet_id=PID, system=SYSTEM, mean_radius_m=R0, methane_sea_radius_m=R_SEA,
               axes='origin=planet centre, +Z north pole, +X = lat0/lon0, lon increases towards +Y (Blender frame)',
               triangles=qa['triangles'], geometry_qa=qa, slope_stats_deg=stats,
               radius_range_m=[round(float(rc.min()), 2), round(float(rc.max()), 2)],
               landmarks=items)
    (OUT / (PID + '_landmarks.json')).write_text(json.dumps(doc, ensure_ascii=False, indent=2), encoding='utf8')
    log('landmarks written')
    for it in items:
        if it['max_measured_slope_deg'] is not None:
            log('  %-26s R=%.2f flat=%.0f maxslope=%.2f' % (it['id'], it['surface_radius_m'], it['flat_radius_m'],
                                                             it['max_measured_slope_deg']))
    log('slope stats', json.dumps(stats))
    log('R range', doc['radius_range_m'])
    return doc


def render_views(obj, tris):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = sc.render.resolution_y = 1024
    sc.render.image_settings.file_format = 'PNG'
    sh = sc.display.shading
    sh.light = 'FLAT'
    sh.color_type = 'TEXTURE'
    sh.show_object_outline = False
    sc.view_settings.view_transform = 'Standard'
    world = bpy.data.worlds.new('W')
    world.color = (0.02, 0.022, 0.03)
    sc.world = world
    cd = bpy.data.cameras.new('C')
    cd.type = 'ORTHO'
    cd.ortho_scale = 1120
    cd.clip_start, cd.clip_end = 1, 6000
    cam = bpy.data.objects.new('C', cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    tdata = bpy.data.curves.new('t', 'FONT')
    tdata.size = 34
    tobj = bpy.data.objects.new('t', tdata)
    sc.collection.objects.link(tobj)
    tobj.parent = cam
    tobj.location = (-540, 505, -200)
    views = [('+X front', (1, 0, 0), (0, 0, 1)), ('-X back', (-1, 0, 0), (0, 0, 1)),
             ('+Z north', (0, 0, 1), (1, 0, 0)), ('-Z south', (0, 0, -1), (1, 0, 0))]
    PREV.mkdir(parents=True, exist_ok=True)
    tiles = []
    for name, d, up in views:
        d = Vector(d)
        f = -d
        r = f.cross(Vector(up)).normalized()
        u = r.cross(f)
        m = Matrix(((r.x, u.x, -f.x), (r.y, u.y, -f.y), (r.z, u.z, -f.z)))
        cam.matrix_world = Matrix.Translation(d * 2500) @ m.to_4x4()
        tdata.body = '%s  %s  tris %d  R %.0fm' % (PID, name, tris, R0)
        fp = PREV / ('_tmp_%s.png' % name.split()[0])
        sc.render.filepath = str(fp)
        bpy.ops.render.render(write_still=True)
        im = bpy.data.images.load(str(fp))
        im.colorspace_settings.name = 'Non-Color'
        px = np.empty(1024 * 1024 * 4, dtype=np.float32)
        im.pixels.foreach_get(px)
        tiles.append(px.reshape(1024, 1024, 4)[:, :, :3])
        bpy.data.images.remove(im)
        fp.unlink()
    top = np.concatenate(tiles[:2], axis=1)
    bot = np.concatenate(tiles[2:], axis=1)
    full = np.concatenate([bot, top], axis=0)          # bottom-first rows
    out = (np.clip(full, 0, 1) * 255 + 0.5).astype(np.uint8)
    write_png(PREV / (PID + '_orthoviews.png'), out[::-1])
    bpy.data.objects.remove(tobj)
    bpy.data.objects.remove(cam)


def export_all(obj):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=str(OUT / ('SM_%s.fbx' % PID)), use_selection=True, object_types={'MESH'},
                             apply_unit_scale=True, axis_forward='-Y', axis_up='Z', add_leaf_bones=False,
                             bake_anim=False, mesh_smooth_type='FACE')
    bpy.ops.export_scene.gltf(filepath=str(OUT / ('SM_%s.glb' % PID)), export_format='GLB', use_selection=True)
    log('exported fbx/glb')


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    PREV.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = 'METRIC'
    sc.unit_settings.scale_length = 1.0
    init_pads()
    obj = build_mesh()
    decimate(obj)
    qa = finalize_geometry(obj)
    build_uv(obj.data)
    png = OUT / ('T_%s_BaseColor.png' % PID)
    if SKIP_TEX:
        write_png(png, np.full((64, 64, 3), 120, np.uint8))
    else:
        paint_texture(png)
    make_material(obj, png)
    doc = landmarks(obj, qa)
    export_all(obj)
    render_views(obj, qa['triangles'])
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / (PID + '.blend')), relative_remap=True)
    log('done')


if not os.environ.get('NO_MAIN'):
    main()

