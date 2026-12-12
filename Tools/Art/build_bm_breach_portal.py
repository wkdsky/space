"""Build seamless asymmetrical fractured wall concrete + dark shotcrete + angular Mars basalt strata + bent rebar portal (in metres)."""
from pathlib import Path
import bpy
import bmesh
import math
import random
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "SourceArt/MarsSystem/Mars/Underground/Tunnels"
OUT.mkdir(parents=True, exist_ok=True)
FBX_PATH = OUT / "SM_BM_BreachPortalSurround.fbx"

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 1.0

rng = random.Random(20261211)

SWATCHES = {
    "WallShell": (0.22, 0.21, 0.19, 1.0),
    "Shotcrete": (0.14, 0.14, 0.15, 1.0),
    "BasaltRock": (0.19, 0.13, 0.10, 1.0),
    "RebarSteel": (0.20, 0.10, 0.07, 1.0),
}
VCOL_RANGES = {
    "WallShell": ((0.18, 0.17, 0.16), (0.24, 0.23, 0.21)),
    "Shotcrete": ((0.10, 0.10, 0.11), (0.16, 0.16, 0.17)),
    "BasaltRock": ((0.11, 0.08, 0.06), (0.22, 0.15, 0.11)),
    "RebarSteel": ((0.14, 0.07, 0.05), (0.24, 0.12, 0.08)),
}

mats = {}
for name, rgba in SWATCHES.items():
    m = bpy.data.materials.new(name)
    m.diffuse_color = rgba
    m.use_nodes = True
    bs = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bs.inputs["Base Color"].default_value = rgba
    bs.inputs["Roughness"].default_value = 0.65 if name == "RebarSteel" else 0.92
    mats[name] = m

verts = []
faces = []
face_mats = []
face_cols = []


def sample_vcol(mat_name, darken=1.0):
    lo, hi = VCOL_RANGES[mat_name]
    t = rng.random()
    r = (lo[0] + (hi[0] - lo[0]) * t + rng.uniform(-0.01, 0.01)) * darken
    g = (lo[1] + (hi[1] - lo[1]) * t + rng.uniform(-0.008, 0.008)) * darken
    b = (lo[2] + (hi[2] - lo[2]) * t + rng.uniform(-0.007, 0.007)) * darken
    return (max(0.02, min(1.0, r)), max(0.02, min(1.0, g)), max(0.02, min(1.0, b)), 1.0)


def add_mesh(pts, polys, mat_name, darken=1.0):
    start = len(verts)
    verts.extend(Vector(p) for p in pts)
    col = sample_vcol(mat_name, darken)
    for f in polys:
        faces.append(tuple(start + i for i in f))
        face_mats.append(mat_name)
        face_cols.append(col)


def add_strip_grid(rings_pts, mat_name, closed_u=False, cap_ends=False, darken=1.0):
    m = len(rings_pts)
    n = len(rings_pts[0])
    polys = []
    if cap_ends and not closed_u:
        polys.append(tuple(reversed(range(n))))
        polys.append(tuple(range((m - 1) * n, m * n)))
    u_count = m if closed_u else (m - 1)
    for k in range(u_count):
        k_next = (k + 1) % m
        for i in range(n):
            i_next = (i + 1) % n
            polys.append((k * n + i, k * n + i_next, k_next * n + i_next, k_next * n + i))
    add_mesh([p for ring in rings_pts for p in ring], polys, mat_name, darken=darken)


def add_strata_crag(center, size, rot_euler, mat_name="BasaltRock", segs=6, shear=(0.18, -0.14), taper=0.68, jag=0.26, darken=1.0):
    """Sharp-planed angular basalt strata block (cleavage planes + asymmetrical wedge taper, never round pebbles)."""
    hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
    R = Matrix.Rotation(rot_euler[2], 3, "Z") @ Matrix.Rotation(rot_euler[1], 3, "Y") @ Matrix.Rotation(rot_euler[0], 3, "X")
    c = Vector(center)
    profile = []
    for i in range(segs):
        ang = math.tau * i / segs + rng.uniform(-0.26, 0.26)
        rscale = rng.uniform(1.0 - jag, 1.0 + jag)
        # Flatten alternate vertices subtly for planar volcanic fracture facets
        if i % 2 == 0:
            rscale *= 1.12
        else:
            rscale *= 0.84
        profile.append((math.cos(ang) * hy * rscale, math.sin(ang) * hz * rscale))

    rings = []
    for frac, sw in ((-1.0, taper), (-0.15, 1.08), (0.35, 0.96), (1.0, taper * 0.78)):
        row = []
        for py, pz in profile:
            dx = frac * hx + rng.uniform(-0.12, 0.12) * hx
            dy = py * sw + frac * shear[0] * hy + rng.uniform(-0.14, 0.14) * hy
            dz = pz * sw + frac * shear[1] * hz + rng.uniform(-0.14, 0.14) * hz
            row.append(c + R @ Vector((dx, dy, dz)))
        rings.append(row)
    add_strip_grid(rings, mat_name, closed_u=False, cap_ends=True, darken=darken)


def add_bent_rod(start, mid, end, radius, mat_name, sides=6):
    pts_path = [Vector(start), Vector(mid), Vector(end)]
    rads = [radius, radius * 0.88, radius * 0.62]
    rings = []
    prev_t = Vector((1, 0, 0))
    for idx, p in enumerate(pts_path):
        if idx == 0:
            t = (pts_path[1] - pts_path[0]).normalized()
        elif idx == len(pts_path) - 1:
            t = (pts_path[-1] - pts_path[-2]).normalized()
        else:
            t = (pts_path[idx + 1] - pts_path[idx - 1]).normalized()
        if t.length < 1e-4:
            t = prev_t
        prev_t = t
        up = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        bx = up.cross(t).normalized()
        by = t.cross(bx).normalized()
        rr = rads[idx]
        rings.append([p + (bx * math.cos(k * math.tau / sides) + by * math.sin(k * math.tau / sides)) * rr for k in range(sides)])
    add_strip_grid(rings, mat_name, closed_u=False, cap_ends=True)


# Coordinate space (metres, relative to MC_V3_BM_BreachPortalFrame at bm=(2720, 1800, 20)):
#   BM intact wall rectangular hole: Y in [-3.00, +3.00], Z in [0.00, 5.00], front wall X = -0.20, outer X = +0.50.
#   Strict clearance center zone: |Y| <= 1.98m, Z <= 3.55m completely open.

def arch_point(u):
    """Smooth C-infinity asymmetric cavern arch covering full [-3.08..+3.08] x [0..5.12+] rectangular wall hole."""
    theta = math.pi * (1.0 - u)
    ct, st = math.cos(theta), math.sin(theta)
    st = max(0.0, st)

    # Outer superellipse (p=10 -> 2^(-1/10)=0.933 at corners -> >= +-3.08m x 5.12m) buried seamlessly inside intact wall
    p_out = 10.0
    s_out = (abs(ct) ** p_out + abs(st) ** p_out) ** (-1.0 / p_out)
    yo = 3.30 * ct * s_out
    zo = -0.06 + 5.55 * st * s_out

    # Inner organic arch (p=3 -> clean walkable sides & high arched center) with subtle left/right asymmetry
    p_in = 3.0
    s_in = (abs(ct) ** p_in + abs(st) ** p_in) ** (-1.0 / p_in)
    asym_z = -0.14 * ct * st
    yi = 2.48 * ct * s_in
    zi = -0.04 + 4.62 * st * s_in + asym_z

    dy, dz = yo - yi, zo - zi
    ln = math.hypot(dy, dz) or 1.0
    # Inward normal points from outer rectangle toward cavern center
    return (yo, zo), (yi, zi), (-dy / ln, -dz / ln)


# 1. Continuous Fractured Concrete Wall Rim (embedded at outer X=-0.186 behind intact wall; jagged inward tear!)
wall_stations = []
N_ARCH = 48
for i in range(N_ARCH + 1):
    u = i / N_ARCH
    (yo, zo), (yi, zi), (ny, nz) = arch_point(u)
    jag = 0.16 * math.sin(u * 23.0 + 0.7) + 0.10 * math.cos(u * 39.0 - 1.1) + rng.uniform(-0.04, 0.04)
    jag_scale = math.sin(math.pi * u) ** 0.7
    y_edge = max(-2.96, min(2.96, yi + ny * jag * jag_scale))
    z_edge = max(-0.05, min(4.94, zi + nz * jag * jag_scale))
    if i == 0 or i == N_ARCH:
        z_edge = -0.05
        zo = -0.06

    # Smooth non-folding bevel from X=-0.186 (buried behind intact wall face X=-0.20) inward into cavern throat
    p0 = (-0.186, yo, zo)
    p1 = (-0.202, yo * 0.90 + y_edge * 0.10, zo * 0.90 + z_edge * 0.10)
    p2 = (-0.172 + 0.04 * math.sin(u * 31.0), y_edge, z_edge)
    p3 = (0.18, y_edge + ny * 0.09, z_edge + nz * 0.09)
    p4 = (0.58, yo * 0.98 + y_edge * 0.02, zo * 0.98 + z_edge * 0.02)
    wall_stations.append([p0, p1, p2, p3, p4])

add_strip_grid(wall_stations, "WallShell", closed_u=False, cap_ends=True, darken=1.0)


# 2. Continuous Dark Shotcrete Cavern Liner behind WallShell & rocks (X=+0.05..+1.70, seals all upper/side perimeter!)
throat_rings = []
N_THROAT = 40
for i in range(N_THROAT + 1):
    u = i / N_THROAT
    (yo, zo), (yi, zi), (ny, nz) = arch_point(u)
    ring = []
    depths = ((0.04, 0.06), (0.48, 0.04), (1.02, 0.01), (1.68, -0.04))
    for depth, flare in depths:
        noise = 0.12 * math.sin(u * 25.0 + depth * 3.9) + 0.07 * math.cos(u * 39.0 - depth * 2.7)
        end_fade = math.sin(math.pi * u) ** 0.5
        y_in = yi + ny * (flare + noise) * end_fade
        z_in = -0.08 if (i == 0 or i == N_THROAT) else (zi - 0.10 + nz * (flare + noise * 0.65) * end_fade)
        ring.append((depth, y_in, z_in))
    for depth, _ in reversed(depths):
        ring.append((depth, yo + (-0.35 if yo < 0 else 0.35), zo + (0.35 if zo > 3.0 else 0.0)))
    throat_rings.append(ring)

add_strip_grid(throat_rings, "Shotcrete", closed_u=False, cap_ends=True, darken=0.95)


# 3. Sharp Asymmetrical Mars Basalt Strata Crags recessed inside the breach throat (X=+0.04..+1.35)
# Varied elongated cliff buttresses, tilted ledges, and broken rock ribs — zero uniform ball necklace!
# Strict center opening clearance: |Y| >= 2.02m below Z=2.7, Z >= 3.65m overhead center.
strata_blocks = [
    # Left massive stepped cliff buttress (grounded into floor at Z=-0.06)
    ((0.18, -2.56, 0.58), (1.10, 0.96, 1.48), (0.06, -0.10, 0.22), 5, (0.28, -0.15), 0.72, 1.02),
    ((0.68, -2.58, 1.04), (1.28, 1.10, 1.85), (-0.08, 0.08, -0.18), 6, (-0.22, 0.10), 0.65, 0.88),
    ((0.26, -2.48, 1.82), (0.98, 0.92, 1.56), (-0.18, 0.14, 0.15), 5, (0.20, -0.18), 0.60, 1.06),
    ((0.76, -2.48, 2.38), (1.22, 1.06, 1.72), (0.14, -0.12, -0.22), 6, (-0.18, 0.20), 0.68, 0.90),
    ((0.22, -2.38, 2.98), (1.02, 0.98, 1.42), (0.32, -0.10, 0.28), 5, (0.24, -0.14), 0.64, 0.96),
    # Left-top overhanging angled basalt ledge (creates natural diagonal cave skyline)
    ((0.36, -1.86, 3.92), (1.26, 1.82, 1.18), (0.64, -0.16, 0.20), 6, (0.16, -0.24), 0.62, 0.94),
    ((0.88, -1.28, 4.24), (1.38, 1.95, 1.24), (0.38, 0.12, -0.15), 6, (-0.20, 0.12), 0.70, 0.86),
    # Upper-center irregular fractured keystone roof slabs (higher open headroom >= 3.68m!)
    ((0.30, -0.46, 4.38), (1.18, 1.65, 1.02), (0.18, -0.12, 0.10), 5, (0.22, 0.16), 0.66, 1.00),
    ((0.84, 0.34, 4.46), (1.34, 1.88, 1.16), (-0.14, 0.14, -0.16), 6, (-0.18, -0.14), 0.64, 0.88),
    ((0.32, 0.96, 4.34), (1.20, 1.72, 1.06), (-0.34, 0.10, 0.18), 5, (0.24, -0.16), 0.68, 0.98),
    # Right-top jagged notch + slender cliff column (asymmetrical vs left!)
    ((0.78, 1.84, 3.98), (1.32, 1.56, 1.28), (-0.56, 0.14, -0.22), 6, (-0.22, 0.18), 0.66, 0.88),
    ((0.26, 2.16, 3.64), (1.04, 1.18, 1.26), (-0.52, -0.10, 0.16), 5, (0.18, -0.20), 0.60, 1.02),
    ((0.72, 2.46, 2.74), (1.26, 1.04, 1.68), (-0.24, 0.10, -0.20), 6, (-0.16, 0.16), 0.70, 0.90),
    ((0.22, 2.46, 2.38), (1.02, 0.94, 1.44), (0.16, -0.14, 0.24), 5, (0.26, -0.12), 0.62, 0.96),
    ((0.68, 2.52, 1.38), (1.24, 1.06, 1.74), (0.10, 0.10, -0.16), 6, (-0.20, 0.14), 0.68, 0.88),
    ((0.20, 2.54, 0.92), (1.04, 0.98, 1.52), (-0.12, 0.12, -0.22), 5, (0.22, -0.18), 0.64, 1.04),
    ((0.32, 2.56, 0.18), (1.12, 1.08, 0.82), (0.06, -0.08, 0.34), 5, (-0.15, 0.12), 0.76, 0.92),
    ((0.30, -2.56, 0.16), (1.12, 1.08, 0.78), (-0.06, 0.08, -0.32), 5, (0.15, -0.12), 0.76, 0.92),
]
for pos, sz, rot, segs, sh, tap, dk in strata_blocks:
    add_strata_crag(pos, sz, rot, "BasaltRock", segs=segs, shear=sh, taper=tap, jag=0.25, darken=dk)

# Subtle low rubble apron at outer jamb bases (embedded into Z=-0.03 so zero hover gap)
floor_talus = [
    ((0.02, -2.44, 0.14), (0.64, 0.72, 0.42), (0.12, -0.08, 0.42), "BasaltRock", 0.92),
    ((0.02, 2.44, 0.15), (0.66, 0.70, 0.44), (-0.10, 0.10, -0.46), "BasaltRock", 0.92),
    ((-0.18, -2.68, 0.06), (0.44, 0.50, 0.22), (0.08, 0.04, 0.58), "Shotcrete", 0.90),
    ((-0.18, 2.66, 0.06), (0.42, 0.48, 0.22), (-0.08, -0.04, -0.52), "Shotcrete", 0.90),
]
for pos, sz, rot, mname, dk in floor_talus:
    add_strata_crag(pos, sz, rot, mname, segs=5, shear=(0.12, -0.10), taper=0.72, jag=0.24, darken=dk)


# 4. Subtle Exposed Oxidized Rebar Ribs peeking naturally from the jagged concrete lip
rebars = [
    ((-0.16, -2.46, 1.38), (-0.28, -2.22, 1.34), (-0.20, -2.08, 1.24), 0.026),
    ((-0.16, -2.36, 2.74), (-0.28, -2.14, 2.66), (-0.16, -2.04, 2.54), 0.028),
    ((-0.15, -2.14, 3.68), (-0.26, -1.96, 3.56), (-0.14, -1.88, 3.42), 0.024),
    ((-0.15, -1.24, 4.16), (-0.26, -1.16, 3.96), (-0.14, -1.08, 3.82), 0.026),
    ((-0.15, 0.88, 4.24), (-0.26, 0.80, 4.04), (-0.14, 0.74, 3.88), 0.026),
    ((-0.15, 2.18, 3.58), (-0.26, 2.00, 3.46), (-0.14, 1.92, 3.34), 0.024),
    ((-0.16, 2.40, 2.34), (-0.28, 2.16, 2.40), (-0.16, 2.05, 2.28), 0.028),
    ((-0.16, 2.46, 1.14), (-0.28, 2.22, 1.18), (-0.18, 2.08, 1.08), 0.026),
]
for a, b, c, r in rebars:
    add_bent_rod(a, b, c, r, "RebarSteel", sides=6)


mesh = bpy.data.meshes.new("SM_BM_BreachPortalSurround")
mesh.from_pydata([(p.x, -p.y, p.z) for p in verts], [], [f[::-1] for f in faces])
slot_names = list(dict.fromkeys(face_mats))
for s in slot_names:
    mesh.materials.append(mats[s])
for poly, mname in zip(mesh.polygons, face_mats):
    poly.material_index = slot_names.index(mname)
mesh.update()

bm = bmesh.new()
bm.from_mesh(mesh)
bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
bm.to_mesh(mesh)
bm.free()

uv = mesh.uv_layers.new(name="UVMap")
for poly in mesh.polygons:
    n = poly.normal
    axes = sorted(range(3), key=lambda k: abs(n[k]))[:2]
    for loop_idx in poly.loop_indices:
        co = mesh.vertices[mesh.loops[loop_idx].vertex_index].co
        uv.data[loop_idx].uv = (co[axes[0]] * 0.5, co[axes[1]] * 0.5)

vcol_layer = mesh.color_attributes.new(name="Finish", type="BYTE_COLOR", domain="CORNER")
for poly, col in zip(mesh.polygons, face_cols):
    for loop_idx in poly.loop_indices:
        vcol_layer.data[loop_idx].color = col

obj = bpy.data.objects.new("SM_BM_BreachPortalSurround", mesh)
scene.collection.objects.link(obj)
bpy.ops.object.select_all(action="DESELECT")
obj.select_set(True)
bpy.context.view_layer.objects.active = obj

mesh.calc_loop_triangles()
print(f"Strata SM_BM_BreachPortalSurround: verts={len(mesh.vertices)}, tris={len(mesh.loop_triangles)}, slots={slot_names}")

bpy.ops.export_scene.fbx(
    filepath=str(FBX_PATH),
    use_selection=True,
    axis_forward="-Y",
    axis_up="Z",
    mesh_smooth_type="FACE",
    colors_type="SRGB",
)
print(f"Exported FBX: {FBX_PATH}")
