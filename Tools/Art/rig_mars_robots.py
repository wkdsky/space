"""Build the Mars robot family, using only Blender 5.2 + its bundled NumPy.

blender -b --factory-startup --python-exit-code 1 -P Tools/Art/rig_mars_robots.py

Work in mm, X forward, Z up, -Y on the blade side (FL/BL). Pack GLB in
metres, FBX in centimetres. Only the three corrected source revisions below
are supported. The batch never needs an open Blender or Unreal scene.
"""
from collections import defaultdict
from copy import deepcopy
from hashlib import sha256
from itertools import combinations
from pathlib import Path
import json
import math
import struct
import tempfile

import bpy
import numpy as np
from mathutils import Quaternion, Vector
from mathutils.bvhtree import BVHTree

BASE = Path(__file__).resolve().parents[2] / "SourceArt/MarsSystem/Mars/Tripo/Tripo_2K"
OUT = BASE / "Mars_Robots_Rigged"
MODELS = ("Light_Cyan", "Medium_Amber", "Heavy_Crimson")
LEGS = {"FL": (1, -1), "FR": (1, 1), "BL": (-1, -1), "BR": (-1, 1)}
FLIP = ("J_Outer_slide", "J_Inner_slide", "J_Axle", "J_Pitch")
STAGES = ("J_HammerSleeve1", "J_HammerSleeve2", "J_HammerHead")
X, Y, Z = np.eye(3)
TO_GLTF = np.array([X, -Z, Y])  # row vectors
TYPES = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
norm = np.linalg.norm


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def unit(v):
    return v / norm(v)


def mid(v):
    return (v.min(0) + v.max(0)) * .5


def numbers(v):
    return np.round(v, 6).tolist()


class GLB:
    """Keep the original material objects, image payloads and key samples intact."""

    def __init__(self, path=None):
        if path is None:
            self.data = bytearray()
            self.g = dict(asset=dict(version="2.0", generator="rig_mars_robots"),
                          scene=0, nodes=[], meshes=[], accessors=[], bufferViews=[])
            return
        raw = path.read_bytes()
        magic, version, total, size, tag = struct.unpack_from("<4s4I", raw)
        check((magic, version, total, tag) == (b"glTF", 2, len(raw), 0x4E4F534A), path)
        self.g = json.loads(raw[20:20 + size])
        self.data = raw[28 + size:]

    def view(self, index):
        v = self.g["bufferViews"][index]
        start = v.get("byteOffset", 0)
        check("byteStride" not in v, "Unexpected interleaved source data")
        return self.data[start:start + v["byteLength"]]

    def read(self, index):
        a = self.g["accessors"][index]
        item = self.view(a["bufferView"])
        n, w = a["count"], WIDTH[a["type"]]
        return np.frombuffer(item, TYPES[a["componentType"]], n*w,
                             a.get("byteOffset", 0)).reshape(n, w)

    def blob(self, raw, target=None):
        v = dict(buffer=0, byteOffset=len(self.data), byteLength=len(raw))
        if target:
            v["target"] = target
        self.data.extend(raw)
        self.data.extend(bytes(-len(raw) % 4))
        views = self.g["bufferViews"]
        views.append(v)
        return len(views)-1

    def add(self, array, kind, component=5126, target=None, bounds=False):
        arr = np.asarray(array, dtype=TYPES[component]).reshape(-1, WIDTH[kind])
        a = dict(bufferView=self.blob(arr.tobytes(), target), componentType=component,
                 type=kind, count=len(arr))
        if bounds:
            a.update(min=arr.min(0).tolist(), max=arr.max(0).tolist())
        self.g["accessors"].append(a)
        return len(self.g["accessors"])-1

    def write(self, path):
        self.g["buffers"] = [{"byteLength": len(self.data)}]
        text = json.dumps(self.g, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with path.open("wb") as f:
            f.write(struct.pack("<4s3I4s", b"glTF", 2, 28+len(text)+len(self.data),
                                len(text), b"JSON"))
            f.write(text)
            f.write(struct.pack("<I4s", len(self.data), b"BIN"))
            f.write(self.data)


def islands(tris):
    """Weld positions for connectivity only. Preserve the original UV/normal seams."""
    _, idx = np.unique(tris[:, :, :3].reshape(-1, 3).round(4), axis=0, return_inverse=True)
    idx = idx.reshape(-1, 3)
    labels = np.arange(idx.max()+1)
    while True:
        old = labels.copy()
        np.minimum.at(labels, idx, labels[idx].min(1)[:, None])
        labels = labels[labels]
        if np.array_equal(labels, old):
            break
    ids = labels[idx[:, 0]]
    for i in np.unique(ids):
        yield tris[ids == i]


def surface(tris):
    a, b, c = tris[:, :, :3].transpose(1, 0, 2)
    return norm(np.cross(b-a, c-a), axis=1).sum() / 2


def cut(tris, axis, level):
    """Split triangles at the actual section, interpolating both UVs and normals."""
    d = tris[:, :, :3] @ axis - level
    lo, hi = d.max(1) <= 0, d.min(1) >= 0
    hi &= ~lo
    out = [[tris[lo]], [tris[hi]]]
    for tri, ds in zip(tris[~(lo | hi)], d[~(lo | hi)]):
        sides = [[], []]
        for j in range(3):
            a, b, da, db = tri[j-1], tri[j], ds[j-1], ds[j]
            if da*db < 0:
                p = a+(b-a)*(da/(da-db))
                sides[0].append(p)
                sides[1].append(p)
            if db <= 0:
                sides[0].append(b)
            if db >= 0:
                sides[1].append(b)
        for buf, poly in zip(out, sides):
            buf.extend(np.array([[poly[0], poly[k-1], poly[k]]]) for k in range(2, len(poly)))
    return tuple(np.concatenate(buf) for buf in out)


def metal(vertices, tile=0):
    p = np.asarray(vertices)
    a, b, c = p.transpose(1, 0, 2)
    n = np.cross(b-a, c-a)
    valid = norm(n, axis=1) > 1e-6
    p, n = p[valid], n[valid]
    n /= norm(n, axis=1)[:, None]
    uv = np.array([[.03, .03], [.2, .03], [.1, .2]]) + [.25*tile, 0.]
    return np.concatenate((p, np.broadcast_to(n[:, None, :], p.shape),
                           np.broadcast_to(uv, (*p.shape[:2], 2))), axis=2)


def close_cut(tris, axis, level):
    """Cap each contour separately. Recess the two sides to avoid coplanar lids."""
    pts = tris[:, :, :3]
    mask = abs(pts @ axis - level) < 1e-6
    edges = mask & np.roll(mask, -1, axis=1)
    a, b = pts[edges], np.roll(pts, -1, axis=1)[edges]
    if not len(a):
        return
    for contour in islands(np.stack([a,b,a], axis=1)):
        u, v = contour[:, 0], contour[:, 1]
        if len(u)<3 or norm(u.max(0)-u.min(0)) < .05:
            continue
        c = np.broadcast_to(mid(np.vstack([u, v])), u.shape)
        for sign in (-1, 1):
            fan = np.stack([u, v, c + sign*.25*axis], axis=1)
            if sign < 0:
                fan = fan[:, ::-1]
            yield sign, metal(fan, 2)


def sleeve(center, axis, radius, half_width, tile=0, count=24):
    """Bevel the ends of a closed, rigid trunnion, using the source trim sheet."""
    u = unit(np.cross(axis, Z))
    v = np.cross(axis, u)
    t = np.arange(count)[:, None] * (2*math.pi/count)
    circle = u*np.cos(t) + v*np.sin(t)
    rings = [center + axis*h*half_width + circle*r*radius
             for h, r in [(-1, 0), (-1, .83), (-.86, 1), (.86, 1), (1, .83), (1, 0)]]
    faces = []
    for start, end in zip(rings, rings[1:]):
        for i in range(count):
            faces.extend([[start[i-1], start[i], end[i]], [start[i-1], end[i], end[i-1]]])
    return metal(faces, tile)


def section_center(tris, height, min_radius):
    a = tris[:, :, :3]
    b = np.roll(a, -1, axis=1)
    sel = (a[:, :, 2] < height) & (b[:, :, 2] >= height)
    a, b = a[sel], b[sel]
    points = a + (b-a)*((height-a[:, 2])/(b-a)[:, 2])[:, None]
    return mid(points[norm(points[:, :2], axis=1) > min_radius])


def with_tangents(data):
    """Generate MikkTSpace per corner before merging vertices across UV islands."""
    vert, ids = np.unique(data, axis=0, return_inverse=True)
    mesh = bpy.data.meshes.new("TangentWork")
    try:
        mesh.from_pydata(vert[:, :3].tolist(), [], ids.reshape(-1, 3).tolist(), shade_flat=False)
        mesh.update()
        mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", data[:, 6:].copy().ravel())
        mesh.normals_split_custom_set_from_vertices(vert[:, 3:6].tolist())
        mesh.calc_tangents(uvmap="UVMap")
        tangents = np.empty((len(data), 3), dtype="f")
        signs = np.empty(len(data), dtype="f")
        mesh.loops.foreach_get("tangent", tangents.ravel())
        mesh.loops.foreach_get("bitangent_sign", signs)
        n = data[:, 3:6]
        tangents -= (tangents*n).sum(1)[:, None]*n
        bad = norm(tangents, axis=1)<1e-6
        tangents[bad] = np.cross(n[bad], np.eye(3)[np.argmin(abs(n[bad]),axis=1)])
        tangents /= norm(tangents,axis=1)[:,None]
        return np.unique(np.column_stack([data, tangents, signs]), axis=0, return_inverse=True)
    finally:
        bpy.data.meshes.remove(mesh)


def drum(points, radial, distance, height, window):
    # Estimate both cap centers in a narrow axial window. Outlying shroud corners
    # must not bias the center toward the outside of the knee.
    lateral = np.cross(radial, Z)
    near = points[(abs(points @ radial-distance) < window) &
                  (abs(points[:, 2]-height) < window)]
    ends = []
    for side in [-1, 1]:
        depth = near @ lateral * side
        cap = near[depth >= np.percentile(depth, 84)]
        ends.append(cap.mean(0))
    check(50 < norm(ends[1]-ends[0]) < 85, "Hydraulic cap selection changed")
    return np.mean(ends, axis=0), unit(ends[1]-ends[0])


def measure(i, tris):
    pts = np.unique(tris[:, :, :3].reshape(-1, 3), axis=0)
    tip = mid(pts[pts[:, 2] < 5])
    tip[2] = pts[:, 2].min()
    if i == 2:
        ankle = section_center(tris, 75, 200)
        ankle[2] = 70.5  # center of the fork (45..96)
        radial = unit(ankle * [1, 1, 0])
        hip, h_axis = drum(pts, radial, 132, 474, 26)
        knee, k_axis = drum(pts, radial, 365, 447, 28)
        return hip, knee, tip, ankle, h_axis, k_axis
    hip = section_center(tris, [519, 521][i], [85, 120][i])
    knee = section_center(tris, [455, 445][i], 350)
    # Intersect the post/shin centerlines with the box beam mid-plane.
    hip[2] = knee[2] = [490, 481.8][i]
    axis = unit(np.cross(knee-hip, Z))
    return hip, knee, tip, None, axis, axis


class Robot:
    def __init__(self, i):
        self.i = i
        self.name = "Mars_Robot_" + MODELS[i] + "_2K"
        self.path = BASE / ("Mars_Robots_Flip" if i else "Mars_Robots_Corrected") / (self.name+".glb")
        self.source = GLB(self.path)
        self.center = X*[-134., 61., -48.038084][i]
        self.trim = next(j for j, m in enumerate(self.source.g["materials"]) if m["name"].endswith("_Hardware"))
        self.bones, self.parents, self.legs = {}, {}, {}
        self.parts = defaultdict(list)
        self.meshes = {}
        self.source_area = self.split_area = 0.
        self.jaw_adjustment = 0.
        for node in self.source.g["nodes"]:
            if "mesh" not in node:
                continue
            check(not set(node).intersection(("matrix", "rotation", "translation", "scale")), node)
            prim, = self.source.g["meshes"][node["mesh"]]["primitives"]
            attrs = {k: self.source.read(v) for k, v in prim["attributes"].items()}
            xyz = attrs["POSITION"] @ TO_GLTF.T * 1000 - self.center
            vertex = np.hstack((xyz, attrs["NORMAL"] @ TO_GLTF.T, attrs["TEXCOORD_0"]))
            tris = vertex[self.source.read(prim["indices"]).reshape(-1, 3)]
            self.meshes[node["name"]] = (tris, prim["material"])
            self.source_area += surface(tris)
        self.build()
        check(not self.meshes, f"Unassigned meshes {self.meshes.keys()}")
        check(abs(self.source_area-self.jaw_adjustment-self.split_area) < .001, "Lost source surface during cutting")

    def joint(self, name, parent, pos):
        check(name not in self.bones and (parent is None or parent in self.bones), name)
        self.bones[name] = np.array(pos, dtype=float)
        self.parents[name] = parent

    def part(self, name, bone, tris, material=None):
        check(bone in self.bones and len(tris), (name, bone))
        if material is not None:
            self.split_area += surface(tris)
        self.parts[name, bone, self.trim if material is None else material].append(tris)

    def attach(self, name, bone):
        self.part(name, bone, *self.meshes.pop(name))

    def caps(self, tris, axis, level, low, high):
        for sign, cap in close_cut(tris, axis, level):
            if len(cap):
                bone = low if sign < 0 else high
                self.part(bone+"_Liner", bone, cap)

    def build(self):
        i = self.i
        self.joint("J_Root", None, Z*0)
        self.joint("J_Chassis", "J_Root", Z*[490, 482, 474][i])
        self.joint("J_HoverCore", "J_Chassis", Z*[805.319, 846.256, 849.756][i])
        self.joint("J_BellyPod", "J_Chassis", Z*[450, 431, 436][i])
        self.joint("J_RingRail", "J_Chassis", Z*[621, 628, 611][i])
        self.attach("Hover_core", "J_HoverCore")
        body = ("Scout_chassis", "Patrol_chassis", "Armored_legs")[i]
        tris, mat = self.meshes.pop(body)
        if i == 0:
            tris, ring = cut(tris, Z, 601.4)
            self.part("Scout_ring", "J_RingRail", ring, mat)
            self.caps(ring, Z, 601.4, "J_Chassis", "J_RingRail")
        if i == 1:
            girders, girder_mat = self.meshes.pop("Girders")
        centers = tris[:, :, :3].mean(1)
        for tag, signs in LEGS.items():
            quad = ((centers[:, :2] * signs) > 0).all(1)
            self.leg(tag, tris[quad], mat)
            if i == 1:
                bars = girders[((girders[:, :, :2].mean(1)*signs) > 0).all(1)]
                self.link(tag, bars, girder_mat, "Girders")
        self.weapons()
        # Preserve identical joint indices for the shared 25-bone prefix.
        self.bones = dict(sorted(self.bones.items(), key=lambda p: p[0].endswith(("_Ankle", "_Foot"))))
        for name in list(self.meshes):
            self.attach(name, {
                "Hex_cargo_cage": "J_BellyPod", "Cargo_lattice": "J_BellyPod",
                "Hopper_liner": "J_BellyPod", "Ore_bin_and_grippers": "J_BellyPod",
                "Segmented_halo": "J_HeadHalo", "Spiral_auger": "J_BellyDrill",
                "Prism": "J_CrystalCannon", "Long_rifle": "J_Weapon_FrontGun",
                "Receiver_lights": "J_Chassis", "Patrol_ring": "J_RingRail",
                "Bearing_races": "J_RingRail", "Fixed_laser": "J_FixedLaser",
                "Laser_cap": "J_FixedLaser", "Rail_carriage": self.mount,
                "Spindle_housing": self.mount,
            }[name])

    def leg(self, tag, tris, mat):
        i = self.i
        hip, knee, tip, ankle, h_axis, k_axis = measure(i, tris)
        end = tip if ankle is None else ankle
        pre = f"J_Leg_{tag}_"
        self.joint(pre+"Hip", "J_Chassis", hip)
        self.joint(pre+"Upper", pre+"Hip", (hip+knee)*.5)
        self.joint(pre+"Knee", pre+"Upper", knee)
        self.joint(pre+"Lower", pre+"Knee", (knee+end)*.5)
        self.joint(pre+"Tip", pre+"Lower", tip)
        if i == 2:
            self.joint(pre+"Ankle", pre+"Lower", ankle)
            self.joint(pre+"Foot", pre+"Ankle", (ankle+tip)*.5)
        self.legs[tag] = dict(L1_mm=float(norm(knee-hip)), L2_mm=float(norm(end-knee)),
                              default_foot_mm=numbers(tip), ik_end=pre+("Ankle" if i==2 else "Tip"),
                              hip_axis=numbers(h_axis), knee_axis=numbers(k_axis),
                              pole_direction=numbers(unit((knee-hip)-unit(end-hip)*((knee-hip)@unit(end-hip)))))
        if i == 2:
            # The four foot castings are physically separate from the shin,
            # but overlap it in height. Keep all three claws on the same pad.
            castings, strut = [], []
            for piece in islands(tris):
                (castings if piece[:, :, 2].max() < 100 else strut).append(piece)
            fork, pad = cut(np.concatenate(castings), -Z, -38)
            self.part(tag+"_Fork", pre+"Ankle", fork, mat)
            self.part(tag+"_Claws", pre+"Foot", pad, mat)
            tris = np.concatenate(strut)
        # Keep the pillars, central braces and ring supports stationary.
        level = [510., 511., 509.][i]
        beam, fixed = cut(tris, Z, level)
        post = beam[norm(beam[:, :, :3].mean(1)-hip, axis=1)<70]
        self.caps(post, Z, level, pre+"Hip", "J_Chassis")
        self.part("Chassis", "J_Chassis", fixed, mat)
        self.link(tag, beam, mat, "Beam")
        for suffix, center, axis, radius, width in [
                ("Hip", hip, h_axis, [26, 34, 34][i], [20, 23, 23][i]),
                ("Knee", knee, k_axis, [29, 35, 52][i], [23, 23, 26][i])]:
            self.part(tag+"_Pin_"+suffix, pre+suffix, sleeve(center, axis, radius, width))
            if i < 2:
                self.part(tag+"_Pin_"+suffix, pre+suffix, sleeve(center, axis, radius*.63, width+2, 1))

    def link(self, tag, tris, mat, label):
        pre = f"J_Leg_{tag}_"
        hip, knee = [self.bones[pre+s] for s in ("Hip", "Knee")]
        axis = unit((knee-hip)*[1, 1, 0])
        # Slice across the spar, not through drum end faces or along its long triangles.
        socket = hip @ axis - [21, 25, 33][self.i]
        stub, moving = cut(tris, axis, socket)
        if len(stub):
            self.part("Chassis_"+label, "J_Chassis", stub, mat)
            self.caps(stub, axis, socket, "J_Chassis", pre+"Hip")
        hub, moving = cut(moving, axis, hip @ axis + [25, 34, 38][self.i])
        self.part(tag+"_"+label+"_Hip", pre+"Hip", hub, mat)
        # Isolate the shin first. The back knee armor returns under the spar;
        # a radial cut alone would leave a strip of shin on the upper link.
        shin, moving = cut(moving, Z, knee[2] - [34, 40, 58][self.i])
        seat = knee @ axis - [26, 28, 48][self.i]
        upper, elbow = cut(moving, axis, seat)
        self.caps(upper, axis, seat, pre+"Upper", pre+"Knee")
        self.part(tag+"_"+label+"_Upper", pre+"Upper", upper, mat)
        self.part(tag+"_"+label+"_Knee", pre+"Knee", elbow, mat)
        if len(shin):
            if self.i < 2:
                point, shin = cut(shin, Z, 19.)
                self.part(tag+"_Point", pre+"Tip", point, mat)
            self.part(tag+"_Shin", pre+"Lower", shin, mat)

    def weapons(self):
        i = self.i
        self.mount = "J_RingRail"
        if i == 0:
            self.joint("J_Weapon_FrontGun", "J_Chassis", [46, 0, 552])
            return
        if i == 1:
            self.mount = "J_RingCarriage"
            self.joint(self.mount, "J_RingRail", Z*652)
            self.joint("J_FixedLaser", "J_RingRail", [-3, 280, 736])
            # The underside of the old stationary shoe extends under the
            # four uprights (R=218.37). Shorten only this jaw, leaving the
            # original slide, bearing, spindle and weapon geometry untouched.
            rail, mat = self.meshes.pop("Rail_carriage")
            for piece in islands(rail):
                if piece[:, :, 2].max() < 610:
                    before = surface(piece)
                    y = piece[:, :, 1]
                    y[:] = -255.5 + (y+255.5)*34.5/75.
                    self.jaw_adjustment = before-surface(piece)
                self.part("Rail_carriage", self.mount, piece, mat)
        else:
            self.joint("J_HeadHalo", "J_HoverCore", Z*850)
            self.joint("J_BellyDrill", "J_BellyPod", Z*236)
            self.joint("J_CrystalCannon", "J_RingRail", [0, -260, 675])
            tris, mat = self.meshes.pop("Carrier_and_laser")
            for piece in islands(tris):
                c = piece[:, :, :3].reshape(-1, 3)
                if c[:, 1].mean() < -180 and c[:, 2].max() > 630 and c[:, 1].max() < -185:
                    bone = "J_CrystalCannon"
                elif c[:, 2].max() < 550 or norm(c[:, :2], axis=1).max() < 90:
                    bone = "J_Chassis"
                else:
                    bone = "J_RingRail"
                self.part("Carrier_"+bone, bone, piece, mat)
            tris, mat = self.meshes.pop("Track_and_axle")
            for piece in islands(tris):
                bone = "J_Chassis" if piece[:, :, 2].max() < 550 else "J_RingRail"
                self.part("Track_"+bone, bone, piece, mat)
        src = self.source.g
        skin = [src["nodes"][j] for j in src["skins"][0]["joints"]]
        check([j["name"] for j in skin] == ["J_Root", *FLIP], "Source weapon chain changed")
        pivot, parent = -self.center, self.mount
        for node in skin[1:]:
            pivot = pivot + np.array(node["translation"])*1000
            self.joint(node["name"], parent, pivot)
            parent = node["name"]
        if i == 2:
            # Three telescoping inserts park INSIDE the stock. At zero stroke
            # the original rotor, hammer and flip have identical world motion.
            head, stock = self.meshes.pop("Hammer_and_rotor")
            hammer, rotor = cut(head, X, -196)
            self.part("Hammer_rotor", "J_Pitch", rotor, stock)
            parent = "J_Pitch"
            for j, name in enumerate(STAGES):
                self.joint(name, parent, [-186-j*5, 326, 715])
                self.part(name+"_insert", name, sleeve(np.array([-138., 326., 715.]), X,
                                                       23.-j*3., 58., 1 if j%2 else 0, 12))
                parent = name
            self.part("Hammer_head", parent, hammer, stock)
            self.caps(hammer, X, -196, parent, "J_Pitch")
        for mesh in src["meshes"]:
            p = mesh["primitives"][0]
            ids = np.unique(self.source.read(p["attributes"]["JOINTS_0"])[:, 0])
            check(len(ids) == 1, mesh["name"])
            if ids[0] and mesh["name"] in self.meshes:
                self.attach(mesh["name"], skin[ids[0]]["name"])


    def pack(self, path):
        dst = GLB()
        src, g = self.source.g, dst.g
        for key in ("extensionsUsed", "materials", "textures", "images", "samplers"):
            if key in src:
                g[key] = deepcopy(src[key])
        for item in g["images"]:
            item["bufferView"] = dst.blob(self.source.view(item["bufferView"]))
        ids = {key: j for j, key in enumerate(self.bones)}
        bind = []
        for name, pos in self.bones.items():
            parent = self.parents[name]
            node = dict(name=name)
            if parent:
                node["translation"] = ((pos - self.bones[parent]) / 1000).tolist()
                g["nodes"][ids[parent]].setdefault("children", []).append(ids[name])
            else:
                node["rotation"] = [-math.sqrt(.5), 0, 0, math.sqrt(.5)]
            g["nodes"].append(node)
            inv = np.eye(4)
            inv[:3, :3] = TO_GLTF
            inv[:3, 3] = -pos/1000
            bind.append(inv.T.ravel())
        g["skins"] = [dict(name="MarsRobot", skeleton=0, joints=list(ids.values()),
                           inverseBindMatrices=dst.add(bind, "MAT4"))]
        roots = [0]
        for (label, bone, material), chunks in self.parts.items():
            data = np.concatenate(chunks).reshape(-1, 8).astype("f")
            data[:, 3:6] /= norm(data[:, 3:6], axis=1)[:, None]
            vert, idx = with_tangents(data)
            n = vert[:, 3:6] @ TO_GLTF
            n /= norm(n, axis=1)[:, None]
            joints = np.zeros((len(vert), 4), dtype="u1")
            weights = np.zeros((len(vert), 4), dtype="f")
            joints[:, 0], weights[:, 0] = ids[bone], 1.
            attr = dict(POSITION=dst.add(vert[:, :3] @ TO_GLTF / 1000, "VEC3", target=34962, bounds=True),
                        NORMAL=dst.add(n, "VEC3", target=34962),
                        TANGENT=dst.add(np.column_stack([vert[:,8:11] @ TO_GLTF, vert[:,11]]), "VEC4", target=34962),
                        TEXCOORD_0=dst.add(vert[:, 6:8], "VEC2", target=34962),
                        JOINTS_0=dst.add(joints, "VEC4", 5121, 34962),
                        WEIGHTS_0=dst.add(weights, "VEC4", target=34962))
            prim = dict(attributes=attr, material=material,
                        indices=dst.add(idx, "SCALAR", 5123 if len(vert)<65535 else 5125, 34963))
            roots.append(len(g["nodes"]))
            g["nodes"].append(dict(name=label, skin=0, mesh=len(g["meshes"])))
            g["meshes"].append(dict(name=label, primitives=[prim]))
        g["scenes"] = [dict(name=self.name, nodes=roots)]
        if self.i:
            # Only the outside slide changes parent. Retain even the original
            # constant samplers, timestamps and quaternion signs.
            anim, = deepcopy(src["animations"])
            times = {}
            for ch in anim["channels"]:
                target = ch["target"]
                name = src["nodes"][target["node"]]["name"]
                target["node"] = ids[name]
                s = anim["samplers"][ch["sampler"]]
                data = self.source.read(s["output"]).astype(float)
                if name == FLIP[0] and target["path"] == "translation":
                    data -= (self.center+self.bones[self.mount])/1000
                if s["input"] not in times:
                    times[s["input"]] = dst.add(self.source.read(s["input"]), "SCALAR", bounds=True)
                s["input"] = times[s["input"]]
                s["output"] = dst.add(data, "VEC4" if data.shape[1]==4 else "VEC3")
            g["animations"] = [anim]
        dst.write(path)


def animation(glb):
    tracks = defaultdict(dict)
    for clip in glb.g.get("animations", []):
        for ch in clip["channels"]:
            sampler = clip["samplers"][ch["sampler"]]
            name = glb.g["nodes"][ch["target"]["node"]]["name"]
            tracks[name][ch["target"]["path"]] = glb.read(sampler["output"]).astype(float)
    return tracks


def unpack(robot, glb, report):
    """Audit exported hierarchy, actual vertex influences, IBMs, UVs and motion."""
    g = glb.g
    src = robot.source.g
    nodes = g["nodes"]
    skin, = g["skins"]
    names = [nodes[i]["name"] for i in skin["joints"]]
    parents = {c: n["name"] for n in nodes for c in n.get("children", [])}
    check(names == list(robot.bones) and
          {names[j]: parents.get(k) for j, k in enumerate(skin["joints"])} == robot.parents, "Hierarchy")
    check(g["materials"] == src["materials"] and g["textures"] == src["textures"], "PBR changed")
    for i, item in enumerate(g["images"]):
        check(glb.view(item["bufferView"]) == robot.source.view(src["images"][i]["bufferView"]), item["name"])
    inv = glb.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
    bind = {}
    offsets = {}
    for j, name in enumerate(names):
        m = np.eye(4)
        n = nodes[skin["joints"][j]]
        if j == 0:
            x, y, z, w = n["rotation"]
            m[:3, :3] = np.array(Quaternion((w, x, y, z)).to_matrix())
        else:
            m[:3, 3] = n["translation"]
            offsets[name] = numbers(m[:3, 3]*1000)
            m = bind[robot.parents[name]] @ m
        bind[name] = m
        check(np.max(abs(m @ inv[j] - np.eye(4))) < 1e-6, name+" inverse bind")
        check(norm(m[:3, 3] @ TO_GLTF.T*1000-robot.bones[name]) < .001, name+" pivot")
    parts = []
    count = faces = 0
    for node in nodes:
        if "mesh" not in node:
            continue
        p, = g["meshes"][node["mesh"]]["primitives"]
        attr = {k: glb.read(v) for k, v in p["attributes"].items()}
        tri = glb.read(p["indices"]).reshape(-1, 3).astype(int)
        w, j = attr["WEIGHTS_0"], attr["JOINTS_0"]
        check(all(np.isfinite(v).all() for v in attr.values()), node["name"])
        check(node["skin"] == 0 and np.all(w == [1, 0, 0, 0]) and np.all(j[:, 0] == j[0, 0]), "Mixed weights")
        bone = names[j[0, 0]]
        check((node["name"], bone, p["material"]) in robot.parts, "Unexpected binding")
        v = attr["POSITION"] @ TO_GLTF.T*1000
        if bone.startswith("J_Leg_"):
            tag = bone.split("_")[2]
            check(((v[:, :2]*LEGS[tag]) > 0).all(), "Cross-leg triangles "+node["name"])
        parts.append((node["name"], bone, v, tri, attr["NORMAL"] @ TO_GLTF.T, attr["TEXCOORD_0"], p["material"]))
        count += len(v)
        faces += len(tri)
    report.update(vertices=count, triangles=faces, bones=len(names), normalized_vertices=count,
                  max_weight_error=0, mixed_triangles=0, cross_leg_vertices=0,
                  byte_identical_images=len(g["images"]), rigid_parts=len(parts))
    if robot.i:
        old, new = animation(robot.source), animation(glb)
        max_error = 0.
        for orig, out in zip(src["animations"][0]["samplers"], g["animations"][0]["samplers"]):
            check(np.array_equal(robot.source.read(orig["input"]), glb.read(out["input"])), "Key times")
        for name, track in old.items():
            for prop, values in track.items():
                delta = values-new[name][prop]
                if name == FLIP[0] and prop == "translation":
                    delta -= (robot.center+robot.bones[robot.mount])/1000
                max_error = max(max_error, float(np.max(abs(delta))))
        q = new["J_Pitch"]["rotation"]
        check(max_error < 1e-6 and abs(q[0] @ q[-1]) < 1e-6, "Weapon clip changed")
        report.update(flip_samples=len(q), flip_degrees=180, max_channel_error=max_error)
    return parts, offsets


def texture_materials(glb, folder, report):
    # FBX has scalar slots. Extract the original B/G planes without applying
    # the view transform or gamma to the data maps.
    mats, payloads = [], []
    g = glb.g
    report["images"] = {}
    for m in g["materials"]:
        mat = bpy.data.materials.new(m["name"])
        mat.use_nodes = True
        tree = mat.node_tree
        shader = next(n for n in tree.nodes if n.type == 'BSDF_PRINCIPLED')
        strength = m.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1)
        shader.inputs["Emission Strength"].default_value = strength*m["emissiveFactor"][0]
        shader.inputs["Base Color"].default_value = (1, 1, 1, 1)
        shader.inputs["Emission Color"].default_value = (1, 1, 1, 1)
        pbr = m["pbrMetallicRoughness"]

        def connect(image, slot):
            tex = tree.nodes.new("ShaderNodeTexImage")
            tex.image = image
            socket = tex.outputs["Color"]
            if slot == "Normal":
                normal = tree.nodes.new("ShaderNodeNormalMap")
                normal.inputs["Strength"].default_value = m["normalTexture"].get("scale", 1.)
                tree.links.new(socket, normal.inputs["Color"])
                socket = normal.outputs["Normal"]
            tree.links.new(socket, shader.inputs[slot])
            payloads.append(Path(image.filepath).read_bytes())

        for slot, ref in [("Base Color", pbr["baseColorTexture"]), ("Normal", m["normalTexture"]),
                          ("Emission Color", m["emissiveTexture"]), ("MR", pbr["metallicRoughnessTexture"])]:
            item = g["images"][g["textures"][ref["index"]]["source"]]
            img_path = folder / (item["name"] + (".jpg" if item["mimeType"]=="image/jpeg" else ".png"))
            raw = glb.view(item["bufferView"])
            img_path.write_bytes(raw)
            image = bpy.data.images.load(str(img_path))
            w, h = image.size
            check(w == h == (1024 if "_Trim_" in item["name"] else 2048), item["name"])
            report["images"][item["name"]] = dict(size=[w,h], sha256=sha256(raw).hexdigest())
            if slot in ("Normal", "MR"):
                image.colorspace_settings.name = "Non-Color"
            if slot != "MR":
                connect(image, slot)
                continue
            pixels = np.empty(w*h*4, dtype="f")
            image.pixels.foreach_get(pixels)
            for index, name in [(1, "Roughness"), (2, "Metallic")]:
                dest = folder / (m["name"]+"_"+name+".png")
                layer = bpy.data.images.new(dest.stem, width=w, height=h, alpha=False, is_data=True)
                channel = np.repeat(pixels[index::4], 4).reshape(-1, 4)
                channel[:, 3] = 1
                layer.pixels.foreach_set(channel.ravel())
                layer.filepath_raw = str(dest)
                layer.file_format = "PNG"
                layer.save()
                connect(layer, name)
        mats.append(mat)
    return mats, payloads


def export_fbx(robot, glb, parts, path, folder, report, *, bake_flip=True):
    bake_flip = bake_flip and bool(robot.i)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = .01
    scene.render.fps = 60
    data = bpy.data.armatures.new("MarsRobot")
    rig = bpy.data.objects.new("Armature", data)
    scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for name, pos in robot.bones.items():
        b = data.edit_bones.new(name)
        b.head = pos/10
        # A child along +Y is automatically connected by FBX readers, which
        # locks its translation. Keep slide display axes perpendicular to travel.
        b.tail = b.head + Vector((0, 0, 1) if name in FLIP[:3] else (0, 1, 0))
        if robot.parents[name]:
            b.parent = data.edit_bones[robot.parents[name]]
    bpy.ops.object.mode_set(mode="OBJECT")
    mesh = bpy.data.meshes.new(robot.name)
    obj = bpy.data.objects.new(robot.name, mesh)
    scene.collection.objects.link(obj)
    obj.parent = rig
    obj.modifiers.new("Skin", "ARMATURE").object = rig
    verts, faces, normals, uv, mats, groups = [], [], [], [], [], defaultdict(list)
    start = 0
    for _, bone, v, tri, n, coord, mi in parts:
        verts.append(v/10)
        faces.append(tri+start)
        normals.append(n)
        uv.append(coord)
        mats.extend([mi]*len(tri))
        groups[bone].extend(range(start, start+len(v)))
        start += len(v)
    mesh.from_pydata(np.concatenate(verts).tolist(), [], np.concatenate(faces).tolist(), shade_flat=False)
    mesh.update()
    textures, payloads = texture_materials(glb, folder, report)
    for mat in textures:
        mesh.materials.append(mat)
    mesh.polygons.foreach_set("material_index", np.array(mats, dtype=np.int32))
    coords = np.concatenate(uv)[np.concatenate(faces).ravel()]
    coords[:, 1] = 1-coords[:, 1]
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", coords.ravel())
    mesh.normals_split_custom_set_from_vertices(np.concatenate(normals).tolist())
    for name, ids in groups.items():
        obj.vertex_groups.new(name=name).add(ids, 1., "REPLACE")
    if bake_flip:
        tracks = animation(glb)
        scene.frame_start, scene.frame_end = 1, len(tracks["J_Pitch"]["rotation"])
        for name in FLIP:
            pb = rig.pose.bones[name]
            rest = (robot.bones[name]-robot.bones[robot.parents[name]])/1000
            for frame, loc in enumerate(tracks[name]["translation"], 1):
                pb.location = pb.bone.matrix_local.to_3x3().transposed() @ Vector((loc-rest)*100)
                pb.keyframe_insert(data_path="location", frame=frame, group=name)
                if name == "J_Pitch":
                    x,y,z,w = tracks[name]["rotation"][frame-1]
                    pb.rotation_quaternion = (w,x,y,z)
                    pb.keyframe_insert(data_path="rotation_quaternion", frame=frame, group=name)
        rig.animation_data.action.name = "Ranged_to_melee"
        scene.frame_set(1)
    bpy.ops.export_scene.fbx(filepath=str(path), use_mesh_modifiers=False, add_leaf_bones=False, use_tspace=True,
                             axis_forward="-Z", axis_up="Y", apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_UNITS", path_mode="COPY", embed_textures=True,
                             bake_anim=bake_flip, bake_anim_use_all_actions=False,
                             bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0.)
    data = path.read_bytes()
    check(all(raw in data for raw in payloads), "FBX texture payload lost")
    report["fbx_embedded_maps"] = len(payloads)
    # Read the actual binary back separately, extracting textures only under temp.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.scale_length = .01
    bpy.context.scene.render.fps = 60
    bpy.ops.import_scene.fbx(filepath=str(path), use_image_search=False, anim_offset=0)
    arm, = [o for o in bpy.context.scene.objects if o.type=="ARMATURE"]
    obj, = [o for o in bpy.context.scene.objects if o.type=="MESH"]
    check({b.name:b.parent.name if b.parent else None for b in arm.data.bones} == robot.parents, "FBX hierarchy")
    errors = [norm(np.array(arm.matrix_world @ b.head_local)*10 - robot.bones[b.name]) for b in arm.data.bones]
    check(max(errors) < .01, f"FBX pivot error {max(errors)}")
    check(len(obj.data.vertices)==start and len(obj.data.polygons)==len(mats), "FBX topology")
    for v in obj.data.vertices:
        check(len(v.groups)==1 and v.groups[0].weight==1, "FBX nonrigid vertex")
    check(all(len({obj.data.vertices[i].groups[0].group for i in p.vertices}) == 1
              for p in obj.data.polygons), "FBX mixed triangle")
    report.update(fbx_vertices=start, fbx_max_pivot_error_mm=float(max(errors)))
    if bake_flip:
        check(arm.animation_data and arm.animation_data.action, "Missing FBX flip")
        worst = 0.
        for f, q in enumerate(tracks["J_Pitch"]["rotation"], 1):
            bpy.context.scene.frame_set(f)
            pos = robot.bones[robot.mount] + sum(tracks[k]["translation"][f-1]*1000 for k in FLIP)
            pitch = arm.pose.bones["J_Pitch"]
            err = norm(np.array(arm.matrix_world @ pitch.head)*10-pos)
            worst = max(worst, err)
            check(abs(pitch.matrix.to_quaternion().dot(Quaternion((q[3], *q[:3])))) > .99999, f"FBX pitch frame {f}")
        check(worst < .01, f"FBX slide trajectory {worst}")
        report["fbx_max_flip_error_mm"] = float(worst)


def rotation(axis, degrees):
    u = unit(axis)
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    x, y, z = u
    return np.eye(3)*c + (1-c)*np.outer(u, u) + s*np.array([[0,-z,y],[z,0,-x],[-y,x,0]])


def align(a, b):
    u, v = unit(a), unit(b)
    cross = np.cross(u,v)
    if norm(cross) < 1e-10:
        return np.eye(3)
    return rotation(cross, math.degrees(math.atan2(norm(cross), u @ v)))


def pose(bones, angles, offsets, parents):
    matrices = {}
    for name, center in bones.items():
        t = np.eye(4)
        if name in angles:
            t[:3, :3] = angles[name]
            t[:3, 3] = center - angles[name] @ center
        if name in offsets:
            t[:3, 3] += offsets[name]
        matrices[name] = matrices[parents[name]] @ t if parents[name] else t
    return matrices


def point(matrix, vector):
    return matrix[:3, :3] @ vector + matrix[:3, 3]


def plant(robot, rotations, tag, lift, slope=0):
    """Two rigid links, pole from the original bend. Compensate the ankle in parent space."""
    if lift == 0. and slope == 0.:
        return
    leg = robot.legs[tag]
    pre = "J_Leg_"+tag+"_"
    hip, knee, end = [robot.bones[k] for k in (pre+"Hip", pre+"Knee", leg["ik_end"])]
    a, b = leg["L1_mm"], leg["L2_mm"]
    goal = end + Z*lift
    d, u = norm(goal-hip), unit(goal-hip)
    check(abs(a-b) < d < a+b, "Unreachable foot target")
    pole = np.array(leg["pole_direction"])
    v = unit(pole-u*(u@pole))
    x = (a*a-b*b+d*d)/(2*d)
    kn = hip + x*u + math.sqrt(a*a-x*x)*v
    upper = align(knee-hip, kn-hip)
    lower = align(end-knee, goal-kn)
    rotations[pre+"Hip"] = upper
    rotations[pre+"Knee"] = upper.T @ lower
    if robot.i == 2:
        rotations[pre+"Ankle"] = lower.T @ rotation(Y, slope)


def challenges(robot, glb, parts, settings):
    i, B, P = robot.i, robot.bones, robot.parents
    yield "bind", pose(B, {}, {}, P)
    step = [150, 110, 95][i]
    settings["step_relative_to_chassis_mm"] = step
    for t in np.linspace(.1, 1, 10):
        rot = {}
        for tag in LEGS:
            plant(robot, rot, tag, t*step, (10 if tag[0]=="F" else -10)*t)
        yield "four_leg_stair", pose(B, rot, {}, P)
    # Moving one leg at a time also tests asymmetric bends and planted feet.
    for tag in LEGS:
        rot = {}
        plant(robot, rot, tag, step)
        yield "single_step_"+tag, pose(B, rot, {}, P)
    if i != 1:
        for side in ("FL", "FR"):
            for t in np.linspace(0, 1, 13):
                pre = f"J_Leg_{side}_"
                h, k = B[pre+"Hip"], B[pre+"Knee"]
                hip = rotation(np.cross(k-h, Z), (18 if i==0 else 11)*t)
                lower = rotation(-Y, (55 if i==0 else 48)*t)
                rot = {pre+"Hip": hip, pre+"Knee":hip.T @ lower}
                if i==2:
                    rot[pre+"Ankle"] = lower.T @ rotation(-Y, 16*t)
                yield side+("_poke" if i==0 else "_kick"), pose(B, rot, {}, P)
    for t in np.linspace(0, 1, 13):
        rot = {"J_HoverCore": rotation(Z, 180*t)}
        if i==2:
            rot.update(J_HeadHalo=rotation(Z, -360*t), J_BellyDrill=rotation(Z, 360*t))
        if i==0:
            rot["J_Weapon_FrontGun"] = rotation(Z, 20*(2*t-1)) @ rotation(Y, 15*t-2)
        yield "accessories", pose(B, rot, {"J_HoverCore": Z*8*t}, P)
    if not i:
        return
    tracks = animation(glb)
    for f, q in enumerate(tracks["J_Pitch"]["rotation"]):
        theta = math.degrees(2*math.atan2(q[1], q[3]))
        offset = {k: tracks[k]["translation"][f]*1000 - (B[k]-B[P[k]]) for k in FLIP}
        yield "Ranged_to_melee", pose(B, {"J_Pitch":rotation(Y, theta)}, offset, P)
    if i == 1:
        # A fixed laser physically occupies the opposite arc. The return path
        # must rise before its leading edge and descend after the gun clears.
        ramp = [90, 110, 250, 270]
        release = [80, 90, 270, 280]
        settings.update(planar_sweep_degrees=[140, 150, 160], carriage_bypass_degrees=ramp,
                        carriage_lift_mm=235, carriage_axis="+Z", radial_release_degrees=release,
                        radial_release_mm=32, travel_profile="Rotate Z, translate by rotated -Y release and Z lift. Linear ramps 0/1/1/0.")
        for span in (140, 150, 160, 360):
            for angle in np.linspace(0, span, 1+span//2):
                theta = angle if span==360 else angle-span/2
                height = np.interp(theta, ramp, [0, 235, 235, 0]) if span==360 else 0.
                rot = {"J_Pitch":rotation(Y, 180), robot.mount:rotation(Z, theta)}
                radial = np.interp(theta, release, [0, 32, 32, 0]) if span==360 else 0.
                delta = Z*height - (rot[robot.mount] @ Y)*radial
                yield f"sweep_{span}", pose(B, rot, {robot.mount:delta}, P)
    else:
        # Solve the extra stroke from the actual hammer's lowest transformed
        # vertex. Do not squash the legs, sink the drill, or scale the weapon.
        head = next(v for name, _, v, *_ in parts if name=="Hammer_head")
        drop, impact = 95., 257.
        clear = {k:Y*(140./3) for k in FLIP[:3]}
        zero = pose(B, {"J_Pitch":rotation(Y, impact)}, {**clear, "J_Chassis":-Z*drop}, P)[STAGES[-1]]
        stroke = (head @ zero[2, :3] + zero[2, 3]).min()/zero[2, 0]
        check(0 < stroke < 3*100, "Insufficient telescopic overlap")
        settings.update(slam_degrees=impact, crouch_mm=drop, hammer_stroke_mm=float(stroke),
                        slide_clearance_mm=140, sleeve_axis="-X", sleeve_overlap_mm=float(116-stroke/3))
        for t in np.linspace(0, 1, 10):
            yield "slam_clearance", pose(B, {"J_Pitch":rotation(Y, 180)}, {k:v*t for k,v in clear.items()}, P)
        for t in np.linspace(0, 1, 31):
            rot = {"J_Pitch":rotation(Y, 180+(impact-180)*t)}
            for tag in LEGS:
                plant(robot, rot, tag, t*drop)
            offset = {**clear, "J_Chassis": -Z*drop*t}
            offset.update({name:-X*(stroke/3)*t for name in STAGES})
            yield "slam", pose(B, rot, offset, P)


class Body:
    def __init__(self, name, bone, verts, faces, *_):
        self.name, self.bone, self.v, self.f = name, bone, verts, faces
        self.tris = faces.tolist()
        self.matrix = None
        self.edges = np.roll(faces, -1, axis=1)
        self.lengths = norm(verts[self.edges]-verts[faces], axis=2)

    def apply(self, m):
        if self.matrix is not None and np.array_equal(m, self.matrix):
            return 0.
        self.matrix = m
        self.points = self.v @ m[:3,:3].T + m[:3,3]
        self.low, self.high = self.points.min(0), self.points.max(0)
        self._tree = None
        diff = self.points[self.edges] - self.points[self.f]
        return float(np.max(abs(norm(diff, axis=2)-self.lengths)))

    def tree(self):
        if self._tree is None:
            self._tree = BVHTree.FromPolygons(self.points.tolist(), self.tris, all_triangles=True)
        return self._tree


def interface(a, b, robot, matrices):
    # Only allow designed bearing, rail, nested sliding and socket contacts.
    bones = {a.bone, b.bone}
    if bones <= set(FLIP[:3]) | {robot.mount} and any(n in FLIP[:3] for n in bones):
        if a.name=="Spindle_housing" or b.name=="Spindle_housing" or bones<=set(FLIP[:3]):
            return "slide"
    if bones == {"J_RingRail", "J_RingCarriage"} and "Rail_carriage" in (a.name, b.name):
        return "rail"
    if bones <= set(STAGES) | {"J_Pitch"} and all(
            n in ("Hammer_head","Hammer_rotor") or n.endswith(("_insert", "_Liner")) for n in (a.name,b.name)):
        return "telescoping"
    if bones == {"J_Axle","J_Pitch"} and "Pitch_bearing" in (a.name,b.name):
        return "axle"
    if bones == {"J_BellyPod", "J_BellyDrill"}:
        return "chuck"
    if bones == {"J_Weapon_FrontGun", "J_Chassis"}:
        return robot.bones["J_Weapon_FrontGun"], 40.
    for tag in LEGS:
        pre = "J_Leg_"+tag+"_"
        if not any(k.startswith(pre) for k in bones):
            continue
        for suffix, neighbors, radii in [
                ("Hip", {"Chassis", "Hip", "Upper"}, [48, 58, 63]),
                ("Knee", {"Upper", "Knee", "Lower"}, [48, 58, 90]),
                ("Ankle", {"Lower", "Ankle", "Foot"}, [0, 0, 68])]:
            if bones <= {pre+n if n!="Chassis" else "J_Chassis" for n in neighbors}:
                joint = pre+suffix
                return point(matrices[joint], robot.bones[joint]), radii[robot.i]
    return None


def inside_socket(x, y, center, radius):
    # A long, sloped triangle may span most of a limb. Test the actual
    # edge/face intersection points if its AABB straddles the socket limit.
    lo = np.maximum(x.min(1), y.min(1))
    hi = np.minimum(x.max(1), y.max(1))
    outside = norm(np.maximum(abs(lo-center), abs(hi-center)), axis=1) > radius
    if not outside.any():
        return True
    touched = np.zeros(outside.sum(), bool)
    for s, d in ((x[outside], y[outside]), (y[outside], x[outside])):
        v0, v1, v2 = d.transpose(1, 0, 2)
        n = np.cross(v1-v0, v2-v0)
        dist = ((s-v0[:, None])*n[:, None]).sum(2)
        for j in range(3):
            a, b = dist[:, j-1], dist[:, j]
            ok = (a*b <= 0) & (abs(b-a)>1e-10)
            p = s[:, j-1]+(s[:, j]-s[:, j-1])*(a/np.where(ok, a-b, 1.))[:, None]
            for k in range(3):
                side = np.cross(d[:, k]-d[:, k-1], p-d[:, k-1])
                ok &= (side*n).sum(1) >= -1e-7
            if (norm(p[ok]-center,axis=1)>radius).any():
                return False
            touched |= ok
    return touched.all()


def audit_poses(robot, glb, parts, report):
    bodies = [Body(*values) for values in parts]
    named = {body.name:body for body in bodies}
    coupled = []
    for tag in LEGS:
        coupled.extend([([tag+"_Pin_Knee"], [tag+"_Beam_Upper", "J_Leg_"+tag+"_Upper_Liner"]),
                        ([tag+"_Pin_Hip", tag+"_Beam_Hip"], ["Chassis", "Chassis_Beam", "J_Chassis_Liner"])])
        if robot.i == 2:
            coupled.append(([tag+"_Shin"], [tag+"_Fork"]))
    scenarios, settings = defaultdict(int), {}
    collisions = defaultdict(list)
    worst = 0.
    tested = connected = 0
    foot_error = 0.
    for label, matrices in challenges(robot, glb, parts, settings):
        scenarios[label] += 1
        for body in bodies:
            worst = max(worst, body.apply(matrices[body.bone]))
        if label in ("bind","four_leg_stair","slam") or label.startswith(("single_step_", "FL_", "FR_")):
            for one,two in coupled:
                check(any(named[a].tree().overlap(named[b].tree()) for a in one for b in two),
                      f"{label} detached joint {one}")
                connected += 1
            for tag, leg in robot.legs.items():
                foot = "J_Leg_"+tag+("_Foot" if robot.i==2 else "_Tip")
                pos = np.array(leg["default_foot_mm"])
                if label=="slam" or (label.startswith("single_step_") and not label.endswith(tag)):
                    foot_error = max(foot_error,float(norm(point(matrices[foot],pos)-pos)))
        lows = np.array([a.low for a in bodies])
        highs = np.array([a.high for a in bodies])
        overlap = (highs[:,None,:] >= lows[None,:,:]).all(2)
        for ai, bi in zip(*np.where(np.triu(overlap & overlap.T, 1))):
            a,b = bodies[ai], bodies[bi]
            if np.array_equal(a.matrix,b.matrix):
                continue
            permit = interface(a,b,robot,matrices)
            if isinstance(permit, str):
                continue
            tested += 1
            hits = a.tree().overlap(b.tree())
            if not hits:
                continue
            if permit is not None:
                center, radius = permit
                # Intersection lies in the overlapping triangle bounding boxes.
                ix, iy = np.array(hits).T
                x, y = a.points[a.f[ix]], b.points[b.f[iy]]
                if inside_socket(x,y,center,radius):
                    continue
            collisions[label, a.name, b.name].append(scenarios[label])
        if lows[:, 2].min() < -.01:
            collisions[label, bodies[lows[:,2].argmin()].name, "ground"].append(scenarios[label])
        if label=="slam":
            settings["hammer_ground_gap_mm"] = float(next(a.low[2] for a in bodies if a.name=="Hammer_head"))
            settings["drill_clearance_mm"] = float(next(a.low[2] for a in bodies if a.name=="Spiral_auger"))
    if robot.i == 2:
        check(abs(settings["hammer_ground_gap_mm"]) < .01, "Hammer missed ground")
    for pair, steps in collisions.items():
        print("Contact", pair, len(steps), min(steps), max(steps), flush=True)
    print(robot.name, dict(scenarios), settings, "BVH tests", tested, "max edge delta", worst, flush=True)
    check(not collisions and worst < .0001 and foot_error < .001, "Pose regression")
    report.update(samples_by_pose=dict(scenarios), bvh_pair_tests=tested, unexpected_contacts=0,
                  joint_engagement_tests=connected, detached_joints=0, max_plant_error_mm=foot_error,
                  max_edge_delta_mm=worst, pose_parameters=settings)



def main():
    check(bpy.app.background, "Use a separate background Blender process")
    manifest = dict(
        schema=1, units="mm", glb_units="m", fbx_units="cm", blender=bpy.app.version_string,
        coordinates="Z up, +X forward, -Y blade side (FL/BL). Origin at rail center projected onto floor.",
        solver="Solve Hip / Knee / ik_end. Upper and Lower follow their respective parent. "
               "Heavy Ankle drives foot normal. Tip remains the common rest contact marker.",
        verification="Sampled FK on reloaded GLB and FBX round-trip. Triangle BVH for relative motion, "
                     "excluding designed bearing/socket contacts, sliding fits, chuck and rail channel. "
                     "Pose parameters describe validation, only the source Ranged_to_melee clips are baked.",
        models={})
    outputs = []
    # Keep all intermediate texture extraction, FBX sidecars and failed checks
    # out of the deliverable. Publish only when the whole family passes.
    with tempfile.TemporaryDirectory(prefix="mars_rig_", dir=BASE) as work:
        work = Path(work)
        for i, key in enumerate(MODELS):
            robot = Robot(i)
            common = list(robot.bones)[:25]
            check(common == manifest.setdefault("shared_bones", common), "Family joint order")
            path = work/(robot.name+".glb")
            fbx = path.with_suffix(".fbx")
            robot.pack(path)
            glb = GLB(path)
            report = {}
            parts, offsets = unpack(robot, glb, report)
            export_fbx(robot, glb, parts, fbx, work, report)
            audit_poses(robot, glb, parts, report)
            outputs.extend([path, fbx])
            manifest["models"][key] = dict(
                source=robot.path.relative_to(BASE).as_posix(),
                source_sha256=sha256(robot.path.read_bytes()).hexdigest(),
                files={p.name:sha256(p.read_bytes()).hexdigest() for p in (path,fbx)},
                source_to_rig_translation_mm=numbers(-robot.center), parents=robot.parents,
                pivots_mm={b:numbers(p) for b,p in robot.bones.items()},
                pivot_offsets_from_parent_mm=offsets, legs=robot.legs,
                bindings={name:bone for name,bone,*_ in parts},
                validation=report)
        data = work/"rig_manifest.json"
        data.write_text(json.dumps(manifest, indent=2, ensure_ascii=False, allow_nan=False)+"\n", encoding="utf8")
        OUT.mkdir(exist_ok=True)
        for path in [*outputs, data]:
            path.replace(OUT/path.name)
    print("Verified", OUT, flush=True)


if __name__ == "__main__":
    main()

