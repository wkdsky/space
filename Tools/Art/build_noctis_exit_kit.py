from pathlib import Path
import bpy, bmesh, json, math, random
from math import pi, tau, cos, sin
from mathutils import Vector as V, Matrix

base = Path(__file__).resolve().parents[2]
out = base / "SourceArt/MarsSystem/Mars/Underground/NoctisExits"
out.mkdir(exist_ok=True, parents=True)
work = base / "Saved/Round06Work"
work.mkdir(parents=True, exist_ok=True)
(base / "Saved/CodexReview/Round_06").mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
bpy.context.preferences.filepaths.save_version = 0
sc.unit_settings.system = "METRIC"
sc.unit_settings.scale_length = 1
names = "charcoal steel orange ceramic rubber solar molten copper frost teal hazard gunmetal clay red ivory led".split()
finish = bpy.data.materials.new("NoctisFinish")
finish.use_nodes = True
bs = finish.node_tree.nodes.get("Principled BSDF")
im = finish.node_tree.nodes.new("ShaderNodeTexImage")
im.image = bpy.data.images.load(
    str(base / "SourceArt/MarsSystem/Mars/Bosses/Noctis/T_Noctis_Finish.png")
)
finish.node_tree.links.new(im.outputs["Color"], bs.inputs["Base Color"])
bs.inputs["Roughness"].default_value = 0.77
Z = V((0, 0, 1))
X = V((1, 0, 0))
Y = V((0, 1, 0))


def frame(axis):
    z = V(axis).normalized()
    x = Y.cross(z)
    if x.length < 0.01:
        x = X.cross(z)
    x.normalize()
    return x, z.cross(x), z


class Geometry:
    def __init__(self):
        self.v = []
        self.faces = []
        self.fi = []

    def piece(self, verts, faces, colors):
        i = len(self.v)
        self.v.extend(V(p) for p in verts)
        for j, f in enumerate(faces):
            self.faces.append(tuple(i + k for k in f))
            self.fi.append(colors if isinstance(colors, str) else colors[j])

    def object(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.v, [], self.faces)
        mesh.update()
        o = bpy.data.objects.new(name, mesh)
        sc.collection.objects.link(o)
        mesh.materials.append(finish)
        uv = mesh.uv_layers.new(name="FinishUV")
        for p, m in zip(mesh.polygons, self.fi):
            idx = names.index(m)
            n = p.normal
            axis = max(range(3), key=lambda d: abs(n[d]))
            i, j = ((1, 2), (0, 2), (0, 1))[axis]
            pts = [self.v[k] for k in p.vertices]
            mi = [min(a[d] for a in pts) for d in (i, j)]
            span = max(
                0.36, max(a[i] for a in pts) - mi[0], max(a[j] for a in pts) - mi[1]
            )
            for l, v in zip(p.loop_indices, pts):
                u = (v[i] - mi[0]) / span
                vv = (v[j] - mi[1]) / span
                uv.data[l].uv = (
                    (idx % 4 + 0.015 + 0.97 * u) / 4,
                    (3 - idx // 4 + 0.015 + 0.97 * vv) / 4,
                )
        return o


def prism(c, poly, axis, depth, m, edge=None):
    c = V(c)
    a = V(axis).normalized() * depth / 2
    poly = [V(p) for p in poly]
    n = len(poly)
    g.piece(
        [c + p + k * a for k in (-1, 1) for p in poly],
        [tuple(reversed(range(n))), tuple(range(n, 2 * n))]
        + [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)],
        [m, m] + [edge or m] * n,
    )


def box(c, size, m, ang=0, bevel=0.12, rot=None, edge=None):
    x, y, z = [k / 2 for k in size]
    b = min(x, y) * bevel
    R = rot if rot is not None else Matrix.Rotation(ang, 3, "Z")
    poly = (
        [
            (-x + b, -y),
            (x - b, -y),
            (x, -y + b),
            (x, y - b),
            (x - b, y),
            (-x + b, y),
            (-x, y - b),
            (-x, -y + b),
        ]
        if b
        else [(-x, -y), (x, -y), (x, y), (-x, y)]
    )
    prism(c, [R @ V((i, j, 0)) for i, j in poly], R @ Z, z * 2, m, edge)


def tube(a, b, r, m, n=10, r2=None):
    a, b = V(a), V(b)
    x, y, z = frame(b - a)
    v = [
        p + rr * (cos(i * tau / n) * x + sin(i * tau / n) * y)
        for p, rr in ((a, r), (b, r if r2 is None else r2))
        for i in range(n)
    ]
    g.piece(
        v,
        [tuple(reversed(range(n))), tuple(range(n, n * 2))]
        + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)],
        m,
    )


def col(c, r, h, m, n=12, axis=Z, r2=None):
    c = V(c)
    d = V(axis).normalized() * h / 2
    tube(c - d, c + d, r, m, n, r2)


def bar(a, b, w, h, c):
    a, b = V(a), V(b)
    x, y, z = frame(b - a)
    box(
        (a + b) / 2,
        (w, h, (b - a).length),
        c,
        rot=Matrix((x, y, z)).transposed(),
        bevel=0,
    )


def loop(points, r, col, n=6, closed=True, fleck=False):
    pts = list(map(V, points))
    rows = []
    for i, p in enumerate(pts):
        t = (
            (pts[(i + 1) % len(pts)] - pts[i - 1])
            if closed or 0 < i < len(pts) - 1
            else (pts[1] - pts[0] if i == 0 else pts[-1] - pts[-2])
        )
        axis = t.normalized()
        v = Y if abs(axis.y) < 0.85 else X
        e = axis.cross(v).normalized()
        f = axis.cross(e)
        rows.append(
            [p + r * (e * cos(j * tau / n) + f * sin(j * tau / n)) for j in range(n)]
        )
    faces = []
    colors = []
    for i in range(len(rows) if closed else len(rows) - 1):
        for j in range(n):
            k = (i + 1) % len(rows)
            l = (j + 1) % n
            faces.append((i * n + j, i * n + l, k * n + l, k * n + j))
            colors.append("ivory" if fleck and (i * 2 + j) % 13 == 0 else col)
    if not closed:
        faces.extend(
            [
                tuple(reversed(range(n))),
                tuple(range((len(rows) - 1) * n, len(rows) * n)),
            ]
        )
        colors.extend([col, col])
    g.piece(sum(rows, []), faces, colors)


def wedge(rows, col):
    n = len(rows[0])
    g.piece(
        sum(rows, []),
        [tuple(reversed(range(n))), tuple(range(n, 2 * n))]
        + [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)],
        col,
    )


def sector(t0, t1, profile, c):
    wedge([[V((r * cos(t), r * sin(t), z)) for r, z in profile] for t in (t0, t1)], c)


def disc(z, r, h, c, n=16):
    col((0, 0, z), r, h, c, n)


models = {}
stats = {}
g = Geometry()


def done(name, maxtri=10000):
    global g
    o = g.object("SM_" + name)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(o.data)
    bm.free()
    o.data.calc_loop_triangles()
    n = len(o.data.loop_triangles)
    assert n <= maxtri, (name, n, maxtri)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    assert all(e.is_manifold for e in bm.edges), name
    bm.free()
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.fbx(
        filepath=str(out / (o.name + ".fbx")),
        use_selection=True,
        axis_forward="-Y",
        axis_up="Z",
        apply_unit_scale=True,
        mesh_smooth_type="FACE",
    )
    models[name] = o
    stats[name] = n
    g = Geometry()


for k in range(4):
    loop(
        [
            (0.147 * cos(i * tau / 14), k * 0.018, 0.185 * sin(i * tau / 14))
            for i in range(14)
        ],
        0.012,
        "orange",
        5,
        fleck=True,
    )
for j in (-1, 1):
    tube(
        (j * 0.069, -0.024, 0.12), (j * 0.04, -0.024, -0.154), 0.011, "steel", 5, 0.002
    )
    box((j * 0.069, -0.024, 0.123), (0.036, 0.031, 0.019), "gunmetal", bevel=0)
loop(
    [
        (0.10 + 0.035 * cos(i * tau / 10), -0.01, 0.134 + 0.053 * sin(i * tau / 10))
        for i in range(10)
    ],
    0.006,
    "steel",
    5,
)
box((0, 0.027, 0.18), (0.057, 0.107, 0.038), "rubber")
done("I5_ClimbingRope", 1000)
rng = random.Random(602)
# Ring wedges share the radial skirt, broken stones sit over a continuous concrete liner.
for i in range(24):
    t = i * tau / 24
    b = (i + 1) * tau / 24
    sector(
        t,
        b,
        [
            (6.45, -12.8),
            (6.45, 0.35),
            (7.05, 0.52),
            (8.18, 0.18),
            (10.1, -0.32),
            (10.1, -12.8),
        ],
        "charcoal",
    )
    z = rng.uniform(0.42, 0.91)
    sector(
        t + 0.009,
        b - 0.009,
        [
            (6.7, 0.16),
            (6.61, z - 0.18),
            (7.13, z),
            (8.2, z - 0.08),
            (8.83, 0.11),
            (8.7, -0.18),
        ],
        "clay" if i % 4 else "gunmetal",
    )
    if i % 3 != 1:
        sector(
            t + 0.025,
            b - 0.035,
            [
                (8.0, 0.16),
                (8.24, 0.52),
                (9.1, 0.70),
                (9.82, 0.32),
                (10.24, -0.3),
                (9.22, -0.15),
            ],
            "clay",
        )
    if i % 4 == 0:
        sector(
            t + 0.03,
            b - 0.05,
            [(6.44, -9.5), (6.43, -9.39), (6.50, -9.39), (6.50, -9.5)],
            "molten",
        )
disc(-12.65, 6.54, 0.45, "rubber", 24)
done("Noctis_SkylightCollarRing", 3400)


def leg(s, j, z):
    return V((s * (2.8 - 0.14 * z) + 0.07 * z, j * (2.4 - 0.13 * z), z))


for s, j in [(-1, -1), (-1, 1), (1, -1), (1, 1)]:
    p = leg(s, j, 0)
    box(p, (1.12, 1.06, 0.36), "gunmetal")
    if (s, j) == (1, -1):
        knee = leg(s, j, 3) + V((0.9, -0.3, 0.32))
        bar(p, knee, 0.31, 0.37, "copper")
        bar(knee + V((-0.32, 0.12, 0.56)), leg(s, j, 11.5), 0.34, 0.39, "copper")
    else:
        bar(p, leg(s, j, 11.5), 0.34, 0.39, "copper")
    for h in (1.1, 4.4, 7.7, 10.8):
        a = leg(s, j, h)
        b = leg(-s, j, h)
        c = leg(-s, j, min(11.5, h + 3.25))
        bar(a, b, 0.18, 0.18, "gunmetal")
        bar(a, c, 0.13, 0.15, "steel")
        bar(a, leg(s, -j, min(11.5, h + 3.2)), 0.12, 0.15, "copper")
box((0.8, 0, 11.55), (3.5, 2.7, 0.35), "gunmetal")
for y in (-0.36, 0.36):
    loop(
        [
            (
                0.82 + 1.16 * cos(i * tau / 18),
                y + 0.14 * cos(i * tau / 18),
                12.01 + 1.16 * sin(i * tau / 18),
            )
            for i in range(18)
        ],
        0.13,
        "copper",
        6,
    )
    for i in range(6):
        bar(
            (0.82, y, 12.01),
            (0.82 + 1.12 * cos(i * tau / 6), y, 12.01 + 1.12 * sin(i * tau / 6)),
            0.11,
            0.12,
            "gunmetal",
        )
tube((0.82, -0.8, 12.01), (0.82, 0.8, 12.01), 0.23, "steel")
for j in (-1, 1):
    loop(
        [
            (1.8, j * 0.32, 12.55),
            (1.99, j * 0.32, 11.8),
            (1.91, j * 0.37, 10),
            (2.18, j * 0.38, 8 - j * 0.4),
            (2.27, j * 0.39, 7.8 - j * 0.4),
        ],
        0.035,
        "rubber",
        5,
        False,
    )
bar((-2, 1, 2.3), (-4, 0.8, 1.4), 0.13, 0.19, "steel")
done("Noctis_CollapsedHeadframe", 3500)
box((0, 0, 0.14), (4.5, 3.1, 0.36), "clay")
box((0, 0, 1.39), (4.28, 2.89, 2.43), "gunmetal")
for j in range(16):
    x = -2 + j * 0.267
    for y in (-1.45, 1.45):
        box((x, y, 1.36), (0.10, 0.13, 2.34), "copper", bevel=0)
box((0, 0, 2.72), (4.73, 3.24, 0.19), "charcoal")
box((0.12, -1.53, 1.69), (2.15, 0.11, 0.87), "rubber")
for j in (-1, 0, 1):
    box((0.12 + j * 0.73, -1.6, 1.69), (0.055, 0.07, 0.92), "steel", bevel=0)
box((0.12, -1.76, 1.05), (2.42, 0.63, 0.13), "hazard")
done("Noctis_WinchHut", 1600)
disc(0.18, 0.46, 0.5, "charcoal", 8)
for x in [-0.24, 0.24]:
    tube((x, 0, 0.18), (x * 0.7, 0, 0.73), 0.112, "steel", 8)
tube((-0.25, 0, 0.70), (0.25, 0, 0.70), 0.14, "hazard", 10)
for x in [-0.22, 0.22]:
    col((x, 0, 0.70), 0.23, 0.065, "gunmetal", 10, X)
done("Noctis_RopeAnchorStake", 900)
for j in (0, 1):
    loop(
        [
            (
                0.023 * cos(i * 0.66 + j * pi),
                0.023 * sin(i * 0.66 + j * pi),
                -4 * i / 24,
            )
            for i in range(25)
        ],
        0.028,
        "orange" if j == 0 else "hazard",
        5,
        False,
        True,
    )
for k in range(4):
    col((0, 0, -k - 0.54), 0.079, 0.126, "copper", 6)
done("Noctis_HangingRopeSpline", 700)
for j in range(8):
    sector(
        j * tau / 8,
        (j + 1) * tau / 8,
        [
            (1.96, -1.8),
            (1.96, 0.94),
            (2.14, 1.2),
            (2.83, 1.2),
            (3.13, 0.77),
            (3.13, -1.8),
        ],
        "gunmetal" if j % 2 else "ivory",
    )
    sector(
        j * tau / 8 + 0.03,
        (j + 1) * tau / 8 - 0.03,
        [(2.39, 1.21), (2.39, 1.26), (2.69, 1.26), (2.69, 1.21)],
        "hazard",
    )
disc(0.17, 2.08, 0.26, "rubber", 16)
box((2.54, 0, 1.43), (0.7, 0.72, 0.44), "charcoal")
for z, h, r, c in [
    (2.05, 1.16, 0.11, "hazard"),
    (3.0, 0.94, 0.083, "steel"),
    (3.56, 0.23, 0.21, "charcoal"),
]:
    col((2.54, 0, z), r, h, c, 8)
tube((2.54, 0.24, 1.5), (2.54, 0, 2.57), 0.059, "gunmetal", 6)
done("N9_ExitShaftCollar", 2800)
box((0, 0, 0), (2.02, 3.90, 0.22), "charcoal")
for i in range(6):
    y = (i - 2.5) * 0.60
    box((0, y, 0.14), (1.93, 0.53, 0.09), "gunmetal")
    box((0.69, y, 0.193), (0.33, 0.49, 0.026), "hazard", ang=0.27, bevel=0)
for y in [-1.55, 1.55]:
    bar((-0.94, y, 0.26), (0.82, y, 0.26), 0.13, 0.17, "steel")
done("N9_FreightLeaf")
for i in range(3):
    x, y = cos(i * tau / 3), sin(i * tau / 3)
    bar((x * 0.95, y * 0.95, 0), (0, 0, 2.09), 0.11, 0.13, "hazard")
    box((x * 0.95, y * 0.95, 0.03), (0.39, 0.32, 0.1), "gunmetal")
col((0, 0, 2.15), 0.19, 0.52, "gunmetal")
box((0, 0, 2.54), (2.0, 1.1, 0.14), "steel", rot=Matrix.Rotation(0.36, 3, "Y"))
for i in range(4):
    x = (i - 1.5) * 0.47
    box(
        (x * cos(0.36) + 0.04, 0, 2.66 - x * sin(0.36)),
        (0.445, 1, 0.062),
        "solar",
        rot=Matrix.Rotation(0.36, 3, "Y"),
    )
col((0, 0.53, 2.75), 0.08, 0.39, "molten", 6)
done("Noctis_SurveyBeacon")
for j in [-1, 1]:
    y = j * 1.65
    bar((0, y, -0.37), (10.50 + j * 0.44, y, -0.37), 0.24, 0.31, "gunmetal")
    bar((0, y, 1.53), (9.25 - j * 0.32, y, 1.33), 0.16, 0.22, "copper")
    for i in range(5):
        a = i * 1.92
        bar((a, y, -0.30), (a + 0.94, y, 1.47 - i * 0.03), 0.15, 0.14, "copper")
        bar((a + 0.94, y, 1.47 - i * 0.03), (a + 1.9, y, -0.30), 0.15, 0.14, "steel")
for i in range(12):
    x = i * 0.73
    box((x, 0, -0.05), (0.65, 3.64, 0.19), "gunmetal" if i % 3 else "ivory", bevel=0)
for i in range(3):
    box(
        (9.1 + 0.21 * i, -1.15 + i * 0.79, -0.13),
        (0.88 + i * 0.38, 0.61, 0.15),
        "copper",
        ang=i * 0.12,
    )
done("Noctis_BrokenBridge")
# A continuous octagonal island with paint inlays and low solar approach markers.
disc(-0.32, 6, 0.75, "charcoal", 8)
disc(-0.075, 5.86, 0.33, "gunmetal", 8)
for i in range(8):
    t = i * tau / 8
    p = V((cos(t), sin(t), 0))
    box(p * 5.31 + Z * 0.104, (0.28, 1.76, 0.026), "ivory", t)
    box(p * 5.62 + Z * 0.15, (0.40, 0.49, 0.11), "rubber", t)
    box(p * 5.62 + Z * 0.224, (0.28, 0.36, 0.055), "molten", t)
for y in [-1.1, 1.1]:
    box((0, y, 0.101), (3.0, 0.25, 0.020), "ivory", bevel=0)
box((0, 0, 0.103), (0.25, 2.03, 0.023), "ivory", bevel=0)
done("Noctis_LandingPad")
# Platform extends from its open edge at y=0 toward positive Blender Y.
for x in [-2.38, 0, 2.38]:
    bar((x, 0.03, -0.26), (x, 5.63, -0.26), 0.14, 0.35, "gunmetal")
for i in range(29):
    box((0, i * 0.2 + 0.07, -0.055), (5.04, 0.134, 0.11), "steel", bevel=0)
for x in [-2.5, 2.5]:
    box((x, 2.82, 0.06), (0.13, 5.69, 0.22), "hazard", bevel=0)
    for y in [0.1, 2.8, 5.55]:
        bar((x, y, 0), (x, y, 1.04), 0.08, 0.09, "gunmetal")
    for z in [0.48, 1.03]:
        bar((x, 0.03, z), (x, 5.6, z), 0.075, 0.08, "hazard")
    bar((x, 0.2, -0.3), (x, 5.4, -2.6), 0.21, 0.20, "gunmetal")
for z in [0.5, 1.04]:
    bar((-2.5, 5.55, z), (2.5, 5.55, z), 0.09, 0.09, "hazard")
done("Noctis_GratePlatform")
# Tessellated sector in local axes about the arc centre; identical end profiles permit instancing.
R = 18.0
sweep = pi / 12
grade = math.tan(math.radians(10))


def arc(t, r, z):
    return V((r * cos(t), r * sin(t), -R * t * grade + z))


def sweep_profile(profile, c):
    for i in range(3):
        wedge(
            [
                [arc(t, r, z) for r, z in profile]
                for t in (i * sweep / 3, (i + 1) * sweep / 3)
            ],
            c,
        )


sweep_profile(
    [(R - 2.52, -0.38), (R + 2.52, -0.38), (R + 2.52, 0), (R - 2.52, 0)], "clay"
)
for side in (-1, 1):
    r = R + side * 2.47
    for h in (0.49, 1.01):
        bar(
            arc(0, r, h),
            arc(sweep, r, h),
            0.081,
            0.081,
            "hazard" if h > 1 else "gunmetal",
        )
    for t in (sweep * 0.04, sweep * 0.52):
        bar(arc(t, r, 0), arc(t, r, 1.04), 0.082, 0.082, "steel")
        col(arc(t, r, 0.037), 0.13, 0.075, "gunmetal", 6)
    # Irregular angular wall soffit, continuous sealed shell.
    a = R + side * 2.62
    b = R + side * 3.07
    sweep_profile(
        [
            (a, -0.52),
            (b, -0.52),
            (b, 3.22),
            (a, 3.22),
            (a - side * 0.06, 2.52),
            (a + side * 0.11, 1.32),
        ],
        "charcoal" if side == 1 else "clay",
    )
sweep_profile(
    [(R - 3.07, 3.12), (R + 3.07, 3.12), (R + 3.07, 3.30), (R - 3.07, 3.30)], "charcoal"
)
done("Noctis_SpiralRampSeg")
box((0, 0, 0), (0.63, 0.35, 0.12), "gunmetal")
box((0, 0, -0.10), (0.46, 0.24, 0.14), "molten")
for x in (-0.18, 0, 0.18):
    box((x, 0, -0.145), (0.032, 0.29, 0.12), "steel", bevel=0)
done("Noctis_ExplosionLamp")
# Octagon chamber with a 5.2 m portal cut from its near wall. Floor lies below the cantilever.
rad = 6.95
for j in range(8):
    t = (j + 0.5) * tau / 8
    b = t + tau / 8
    a = V((rad * cos(t), rad * sin(t), 0))
    p = V((rad * cos(b), rad * sin(b), 0))
    h = 7.65 if j != 5 else 0.36
    side = (p - a).normalized()
    Rz = math.atan2(side.y, side.x)
    box(
        (a + p) / 2 + Z * (3.12 - h * 0.5),
        ((p - a).length + 0.18, 0.42, h),
        "clay" if j % 3 == 0 else "charcoal",
        Rz,
        bevel=0,
    )
    if j == 5:
        box(
            (a + p) / 2 - Z * 2.58,
            ((p - a).length + 0.18, 0.43, 3.85),
            "clay",
            Rz,
            bevel=0,
        )
disc(3.10, 7.80, 0.27, "charcoal", 8)
disc(-4.48, 7.80, 0.28, "clay", 8)
for r, z, c in [(1.32, 2.89, "rubber"), (0.91, 2.80, "steel"), (0.53, 2.75, "led")]:
    disc(z, r, 0.11, c, 12)
done("Noctis_SkyShaftCap")
(work / "tris.json").write_text(json.dumps(stats, indent=1))
assert (
    sum(
        stats["Noctis_" + s]
        for s in ("GratePlatform", "ExplosionLamp", "SkyShaftCap", "SpiralRampSeg")
    )
    <= 3200
)
assert stats["Noctis_SurveyBeacon"] + stats["Noctis_BrokenBridge"] <= 1800
# Arrange normalized kit models for a lit orthographic inspection render.
order = [
    "Noctis_CollapsedHeadframe",
    "Noctis_SkylightCollarRing",
    "I5_ClimbingRope",
    "N9_ExitShaftCollar",
    "Noctis_WinchHut",
    "Noctis_RopeAnchorStake",
    "Noctis_BrokenBridge",
    "Noctis_SurveyBeacon",
    "Noctis_GratePlatform",
    "Noctis_SpiralRampSeg",
    "Noctis_SkyShaftCap",
    "Noctis_ExplosionLamp",
]
camdir = V((8, -14, 9)).normalized()
right = V((-camdir.y, camdir.x, 0)).normalized()
up = camdir.cross(right)
for n, o in models.items():
    if n not in order:
        o.hide_render = True
        continue
    i = order.index(n)
    pts = [V(v) for v in o.bound_box]
    center = sum(pts, V()) / 8
    dim = max(
        max(p.dot(a) for p in pts) - min(p.dot(a) for p in pts) for a in (right, up)
    )
    o.scale = (4.7 / dim,) * 3
    o.location = (
        right * ((i % 4 - 1.5) * 5.55) + up * ((1 - i // 4) * 4.8) - center * o.scale.x
    )
bpy.ops.object.camera_add(location=camdir * 40)
cam = bpy.context.object
cam.rotation_euler = (-camdir).to_track_quat("-Z", "Y").to_euler()
cam.data.type = "ORTHO"
cam.data.ortho_scale = 23
sc.camera = cam
sc.world = bpy.data.worlds.new("Slate")
sc.world.color = (0.15, 0.18, 0.22)
for p, power, size in [
    ((3, -6, 18), 4800, 12),
    ((-7, 3, 10), 3300, 10),
    ((6, 9, 3), 2500, 9),
]:
    bpy.ops.object.light_add(type="AREA", location=p)
    l = bpy.context.object
    l.data.energy = power
    l.data.shape = "DISK"
    l.data.size = size
    l.rotation_euler = (-l.location).to_track_quat("-Z", "Y").to_euler()
sc.render.engine = "CYCLES"
sc.cycles.samples = 12
sc.cycles.use_denoising = True
sc.render.resolution_x = 2400
sc.render.resolution_y = 1510
sc.render.resolution_percentage = 100
sc.render.filepath = str(
    base / "Saved/CodexReview/Round_06/01_Blender_Surface_And_Rope_Kits.png"
)
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=str(out / "Noctis_Exit_Kits.blend"))
bpy.ops.render.render(write_still=True)
