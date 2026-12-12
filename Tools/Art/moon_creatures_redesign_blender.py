"""Redesigned stylized low-poly biological Moon V3 creatures (Blender MCP) — v2 Polish.

Features:
- Parallel-transport (Bishop frame) sculpted arthropod limbs: ZERO twist at any angle!
- Clean anatomical part separation: NO jagged mid-surface material seams or coplanar z-fighting.
- Rich, warm/cool balanced lunar-biology palettes with Cycles-baked AO, curvature rim highlights,
  biological dorsal-ventral & front-back gradients, and subtle directional chitin/porcelain texture.
- Preserves exact 24-bone rig hierarchy, +X forward / +Z up, watertight manifold topology,
  grounded feet, and exact UE material slot names & ordering.
"""
import bpy
import bmesh
import json
import math
from pathlib import Path
from mathutils import Vector, Matrix, Euler

ROOT = Path("D:/projects/space")
CREATURE_OUT = ROOT / "SourceArt/EarthSystem/Moon/CreaturesV3"
TEX_OUT = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/Textures"
SCENE = "JTS_MoonCreatures_V3"
KINDS = ("MirrorSkimmer", "Riftlip", "SpireWorker", "SpireSoldier")


def ctx_override(scene, active=None, selected=None):
    win = bpy.context.window_manager.windows[0]
    win.scene = scene
    vl = scene.view_layers[0]
    if selected is not None:
        for o in vl.objects:
            o.select_set(False)
        for o in selected:
            o.hide_set(False)
            o.select_set(True)
    if active is not None:
        active.hide_set(False)
        active.select_set(True)
        vl.objects.active = active
    kw = dict(window=win, scene=scene, view_layer=vl)
    if active is not None:
        kw["active_object"] = active
        kw["object"] = active
    if selected is not None:
        kw["selected_objects"] = list(selected)
        kw["selected_editable_objects"] = list(selected)
    for area in win.screen.areas:
        if area.type == "VIEW_3D":
            kw["area"] = area
            for reg in area.regions:
                if reg.type == "WINDOW":
                    kw["region"] = reg
                    break
            break
    return bpy.context.temp_override(**kw)


def ensure_studio_scene():
    scene = bpy.data.scenes.get(SCENE)
    if scene is None:
        if len(bpy.data.scenes) == 1 and len(bpy.data.scenes[0].objects) == 0:
            scene = bpy.data.scenes[0]
            scene.name = SCENE
        else:
            scene = bpy.data.scenes.new(SCENE)
    if bpy.context.window_manager.windows:
        bpy.context.window_manager.windows[0].scene = scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    scene.render.fps = 30
    scene.frame_start, scene.frame_end = 1, 61
    return scene


def srgb_to_lin(hex_color):
    h = hex_color.lstrip("#")
    vals = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in vals)


# Rich stylized lunar-biology palettes:
# Cohesive lunar-mineral world (ivory, pearl, celadon-slate, sage-ash, kiln-terracotta, cool steel-slate, amber-bone)
# with bold, pleasing value separation & warm/cool lighting response!
SPECIES_PALETTES = {
    "MirrorSkimmer": {
        "Joint": dict(base="#1D2935", dark="#0D141B", rim="#384C5E", rough=0.80, sheen=0.05, bump=0.08, dorsal="#283948", grad=0.14),
        "Shell": dict(base="#6A9EAE", dark="#365A69", rim="#C7E6EB", rough=0.26, sheen=0.48, bump=0.05, dorsal="#A7D1D8", grad=0.36),
        "Crown": dict(base="#F3EEE0", dark="#A6C1C4", rim="#FFFDF5", rough=0.15, sheen=0.65, bump=0.03, dorsal="#FAF7EB", grad=0.22),
        "Wear":  dict(base="#4B6E7D", dark="#263D47", rim="#8BB0BC", rough=0.52, sheen=0.15, bump=0.12, dorsal="#759AA7", grad=0.20),
    },
    "Riftlip": {
        "Shell":  dict(base="#77896C", dark="#3A4837", rim="#B8C8A7", rough=0.42, sheen=0.22, bump=0.10, dorsal="#A3B492", grad=0.38),
        "Wear":   dict(base="#4A5845", dark="#242E23", rim="#7C8E74", rough=0.60, sheen=0.10, bump=0.14, dorsal="#6D7D65", grad=0.22),
        "Seal":   dict(base="#331E2E", dark="#140A13", rim="#603D54", rough=0.82, sheen=0.05, bump=0.10, dorsal="#452A3E", grad=0.10),
        "LipRim": dict(base="#DEAC59", dark="#8B5E22", rim="#F9E3B2", rough=0.38, sheen=0.22, bump=0.08, dorsal="#EFC982", grad=0.30),
        "Joint":  dict(base="#202A2A", dark="#0E1415", rim="#3F4F4E", rough=0.80, sheen=0.05, bump=0.08, dorsal="#2F3D3D", grad=0.12),
    },
    "SpireWorker": {
        "Shell": dict(base="#C4AC85", dark="#755C3E", rim="#EAD9BC", rough=0.46, sheen=0.16, bump=0.11, dorsal="#DFCBA8", grad=0.38),
        "Wear":  dict(base="#7A5B3C", dark="#422E1B", rim="#AE8B65", rough=0.68, sheen=0.06, bump=0.16, dorsal="#997752", grad=0.24),
        "Joint": dict(base="#27231F", dark="#12100E", rim="#484139", rough=0.82, sheen=0.04, bump=0.09, dorsal="#38322C", grad=0.12),
    },
    "SpireSoldier": {
        "Wear":  dict(base="#394856", dark="#1B242E", rim="#687B8C", rough=0.60, sheen=0.12, bump=0.15, dorsal="#546677", grad=0.24),
        "Shell": dict(base="#5A7284", dark="#2B3B49", rim="#9FB6C6", rough=0.40, sheen=0.26, bump=0.10, dorsal="#87A1B3", grad=0.38),
        "Crown": dict(base="#ECE2CA", dark="#9E8E70", rim="#FCF7EC", rough=0.26, sheen=0.32, bump=0.06, dorsal="#F7F0DE", grad=0.26),
        "Joint": dict(base="#1A2129", dark="#0B0F14", rim="#34414F", rough=0.82, sheen=0.05, bump=0.09, dorsal="#27313D", grad=0.12),
    },
}

SLOT_ORDER = {
    "MirrorSkimmer": ("Joint", "Shell", "Crown", "Wear"),
    "Riftlip":       ("Shell", "Wear", "Seal", "LipRim", "Joint"),
    "SpireWorker":   ("Shell", "Wear", "Joint"),
    "SpireSoldier":  ("Wear", "Shell", "Crown", "Joint"),
}


def make_procedural_material(kind, role):
    name = f"M_MC_{kind}_{role}"
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    cfg = SPECIES_PALETTES[kind][role]
    c_base = srgb_to_lin(cfg["base"])
    c_dark = srgb_to_lin(cfg["dark"])
    c_dorsal = srgb_to_lin(cfg["dorsal"])
    c_rim = srgb_to_lin(cfg["rim"])
    rough = cfg["rough"]

    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()

    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = 0.0
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = cfg["sheen"]
        bsdf.inputs["Coat Roughness"].default_value = max(0.10, rough * 0.5)

    texcoord = nodes.new("ShaderNodeTexCoord")
    mapping = nodes.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (5.0, 14.0, 10.0)
    links.new(texcoord.outputs["Object"], mapping.inputs["Vector"])

    # Soft painterly organic mottling + directional chitin striation
    noise_macro = nodes.new("ShaderNodeTexNoise")
    noise_macro.inputs["Scale"].default_value = 3.8
    noise_macro.inputs["Detail"].default_value = 3.0
    noise_macro.inputs["Roughness"].default_value = 0.50
    links.new(mapping.outputs["Vector"], noise_macro.inputs["Vector"])

    noise_fine = nodes.new("ShaderNodeTexNoise")
    noise_fine.inputs["Scale"].default_value = 16.0
    noise_fine.inputs["Detail"].default_value = 2.5
    noise_fine.inputs["Roughness"].default_value = 0.45
    links.new(mapping.outputs["Vector"], noise_fine.inputs["Vector"])

    # Smooth biological top-down color blend using world/object Normal Z + Generated Z
    geom = nodes.new("ShaderNodeNewGeometry")
    sep_n = nodes.new("ShaderNodeSeparateXYZ")
    links.new(geom.outputs["Normal"], sep_n.inputs["Vector"])

    sep_gen = nodes.new("ShaderNodeSeparateXYZ")
    links.new(texcoord.outputs["Generated"], sep_gen.inputs["Vector"])

    # Flank-to-dorsal blend: darker undersides -> mid flanks -> luminous dorsal back
    nz_low = nodes.new("ShaderNodeMapRange")
    nz_low.inputs["From Min"].default_value = -0.35
    nz_low.inputs["From Max"].default_value = 0.55
    nz_low.inputs["To Min"].default_value = 0.0
    nz_low.inputs["To Max"].default_value = 1.0
    nz_low.clamp = True
    links.new(sep_n.outputs["Z"], nz_low.inputs["Value"])

    # Combine Normal Z and Generated Z for smooth volumetric biological shading
    vol_fac = nodes.new("ShaderNodeMix")
    vol_fac.data_type = "FLOAT"
    vol_fac.inputs["Factor"].default_value = 0.45
    links.new(nz_low.outputs["Result"], vol_fac.inputs["A"])
    links.new(sep_gen.outputs["Z"], vol_fac.inputs["B"])

    # Subtle organic mottle modulation
    mottle_fac = nodes.new("ShaderNodeMix")
    mottle_fac.data_type = "FLOAT"
    mottle_fac.inputs["Factor"].default_value = 0.22
    links.new(vol_fac.outputs["Result"], mottle_fac.inputs["A"])
    links.new(noise_macro.outputs["Fac"], mottle_fac.inputs["B"])

    mix_base = nodes.new("ShaderNodeMix")
    mix_base.data_type = "RGBA"
    mix_base.inputs["A"].default_value = (*c_dark, 1.0)
    mix_base.inputs["B"].default_value = (*c_base, 1.0)
    links.new(mottle_fac.outputs["Result"], mix_base.inputs["Factor"])

    # Dorsal warm highlight band on upward-facing carapace backs
    nz_top = nodes.new("ShaderNodeMapRange")
    nz_top.inputs["From Min"].default_value = 0.42
    nz_top.inputs["From Max"].default_value = 0.96
    nz_top.inputs["To Min"].default_value = 0.0
    nz_top.inputs["To Max"].default_value = cfg["grad"] * 2.2
    nz_top.clamp = True
    links.new(sep_n.outputs["Z"], nz_top.inputs["Value"])

    mix_dorsal = nodes.new("ShaderNodeMix")
    mix_dorsal.data_type = "RGBA"
    mix_dorsal.inputs["B"].default_value = (*c_dorsal, 1.0)
    links.new(mix_base.outputs["Result"], mix_dorsal.inputs["A"])
    links.new(nz_top.outputs["Result"], mix_dorsal.inputs["Factor"])

    # Rich Ambient Occlusion in every plate overlap, leg socket, brow fold, and ventral tuck!
    ao = nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = 0.14
    ao_pow = nodes.new("ShaderNodeMath")
    ao_pow.operation = "POWER"
    ao_pow.inputs[1].default_value = 2.2
    links.new(ao.outputs["AO"], ao_pow.inputs[0])

    mix_ao = nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.inputs["A"].default_value = (*(v * 0.28 for v in c_dark), 1.0)
    links.new(mix_dorsal.outputs["Result"], mix_ao.inputs["B"])
    links.new(ao_pow.outputs["Value"], mix_ao.inputs["Factor"])

    # Crisp stylized edge-catch highlight on convex chitin ridges
    pt_ramp = nodes.new("ShaderNodeMapRange")
    pt_ramp.inputs["From Min"].default_value = 0.515
    pt_ramp.inputs["From Max"].default_value = 0.61
    pt_ramp.inputs["To Min"].default_value = 0.0
    pt_ramp.inputs["To Max"].default_value = 0.55
    pt_ramp.clamp = True
    links.new(geom.outputs["Pointiness"], pt_ramp.inputs["Value"])

    mix_rim = nodes.new("ShaderNodeMix")
    mix_rim.data_type = "RGBA"
    mix_rim.inputs["B"].default_value = (*c_rim, 1.0)
    links.new(mix_ao.outputs["Result"], mix_rim.inputs["A"])
    links.new(pt_ramp.outputs["Result"], mix_rim.inputs["Factor"])
    links.new(mix_rim.outputs["Result"], bsdf.inputs["Base Color"])

    # Roughness: slightly glossier on convex crests, matte in AO crevices
    r_map = nodes.new("ShaderNodeMapRange")
    r_map.inputs["From Min"].default_value = 0.2
    r_map.inputs["From Max"].default_value = 0.8
    r_map.inputs["To Min"].default_value = max(0.10, rough - 0.08)
    r_map.inputs["To Max"].default_value = min(0.95, rough + 0.08)
    r_map.clamp = True
    links.new(noise_macro.outputs["Fac"], r_map.inputs["Value"])

    r_ao = nodes.new("ShaderNodeMix")
    r_ao.data_type = "FLOAT"
    r_ao.inputs["A"].default_value = min(0.96, rough + 0.18)
    links.new(r_map.outputs["Result"], r_ao.inputs["B"])
    links.new(ao_pow.outputs["Value"], r_ao.inputs["Factor"])
    links.new(r_ao.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = cfg["bump"]
    bump.inputs["Distance"].default_value = 0.003
    links.new(noise_fine.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    mat.diffuse_color = (*c_base, 1.0)
    return mat


def _set_shading_and_sharp(mesh, sharp_angle_deg=50.0):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        f.smooth = True
    thresh = math.radians(sharp_angle_deg)
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = e.calc_face_angle(0.0) < thresh
        else:
            e.smooth = True
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


class BioBuilder:
    """Organic low-poly arthropod geometry builder with twist-free parallel-transport tubes."""

    def __init__(self, kind):
        self.kind = kind
        self.scene = ensure_studio_scene()
        old = bpy.data.collections.get("CREATURE_" + kind)
        if old:
            for obj in list(old.objects):
                bpy.data.objects.remove(obj, do_unlink=True)
            bpy.data.collections.remove(old)
        self.collection = bpy.data.collections.new("CREATURE_" + kind)
        self.scene.collection.children.link(self.collection)
        self.parts = []
        self.bones = []
        self.slot_names = list(SLOT_ORDER[kind])
        self.mats = [make_procedural_material(kind, r) for r in self.slot_names]
        self.mat_idx = {r: i for i, r in enumerate(self.slot_names)}

    def bone(self, name, head, tail, parent=None):
        self.bones.append((name, tuple(head), tuple(tail), parent))

    def add_part(self, name, verts, faces, bone, mat_role, face_roles=None, sharp_angle=52.0):
        data = bpy.data.meshes.new(f"{self.kind}_{name}")
        data.from_pydata(verts, [], faces)
        data.update()
        _set_shading_and_sharp(data, sharp_angle)
        obj = bpy.data.objects.new(f"{self.kind}_{name}", data)
        self.collection.objects.link(obj)
        for m in self.mats:
            data.materials.append(m)
        base_m = self.mat_idx[mat_role]
        for idx, poly in enumerate(data.polygons):
            if face_roles is not None and idx < len(face_roles):
                poly.material_index = self.mat_idx[face_roles[idx]]
            else:
                poly.material_index = base_m
        group = obj.vertex_groups.new(name=bone)
        group.add(list(range(len(verts))), 1.0, "REPLACE")
        self.parts.append(obj)
        return obj

    def add_sculpt_body(self, name, rings, bone, mat_role, face_role_fn=None, cap_start=None, cap_end=None, sharp_angle=52.0):
        n_rings = len(rings)
        seg = len(rings[0])
        verts = [tuple(p) for r in rings for p in r]
        if cap_start is None:
            cap_start = tuple(sum((Vector(p) for p in rings[0]), Vector()) / seg)
        if cap_end is None:
            cap_end = tuple(sum((Vector(p) for p in rings[-1]), Vector()) / seg)
        start_idx = len(verts); verts.append(tuple(cap_start))
        end_idx = len(verts); verts.append(tuple(cap_end))
        faces = []; roles = []
        for i in range(seg):
            j = (i + 1) % seg
            faces.append((start_idx, j, i))
            roles.append(face_role_fn(-1, i, seg) if face_role_fn else mat_role)
        for r in range(n_rings - 1):
            for i in range(seg):
                j = (i + 1) % seg
                faces.append((r * seg + i, r * seg + j, (r + 1) * seg + j, (r + 1) * seg + i))
                roles.append(face_role_fn(r, i, seg) if face_role_fn else mat_role)
        last = (n_rings - 1) * seg
        for i in range(seg):
            j = (i + 1) % seg
            faces.append((end_idx, last + i, last + j))
            roles.append(face_role_fn(n_rings, i, seg) if face_role_fn else mat_role)
        return self.add_part(name, verts, faces, bone, mat_role, roles, sharp_angle=sharp_angle)

    def add_tube(self, name, spine_pts, bone, mat_role, sides=8, ridge=0.0, sharp_angle=56.0, init_ref=None):
        """Parallel-transport (Bishop frame) curved tube: ZERO twist even on vertical legs!"""
        pts = [Vector(p[0]) for p in spine_pts]
        tangs = []
        for idx in range(len(pts)):
            if idx == 0:
                t = (pts[1] - pts[0]).normalized()
            elif idx == len(pts) - 1:
                t = (pts[-1] - pts[-2]).normalized()
            else:
                t = (pts[idx + 1] - pts[idx - 1]).normalized()
            tangs.append(t)

        # Build initial orthonormal frame at station 0
        t0 = tangs[0]
        if init_ref is not None:
            ref = Vector(init_ref)
        else:
            ref = Vector((1, 0, 0)) if abs(t0.x) < 0.8 else Vector((0, 1, 0))
        side = t0.cross(ref)
        if side.length < 1e-4:
            side = t0.cross(Vector((0, 0, 1)))
        side.normalize()
        up = side.cross(t0).normalized()

        rings = []
        for idx, (pos, rx, rz, roll) in enumerate(spine_pts):
            if idx > 0:
                q = tangs[idx - 1].rotation_difference(tangs[idx])
                side = (q @ side).normalized()
                # Re-orthogonalize cleanly
                side = (side - tangs[idx] * side.dot(tangs[idx])).normalized()
                up = side.cross(tangs[idx]).normalized()
            s_vec, u_vec = side, up
            if abs(roll) > 1e-5:
                c, s = math.cos(roll), math.sin(roll)
                s_vec, u_vec = side * c + up * s, -side * s + up * c
            p = pts[idx]
            ring = []
            for k in range(sides):
                a = k * math.tau / sides
                ca, sa = math.cos(a), math.sin(a)
                r_boost = 1.0 + ridge * (max(0.0, sa) ** 3)
                ring.append(p + s_vec * (rx * ca) + u_vec * (rz * sa * r_boost))
            rings.append(ring)

        cap0 = pts[0] - tangs[0] * (spine_pts[0][1] * 0.55)
        cap1 = pts[-1] + tangs[-1] * (spine_pts[-1][1] * 0.65)
        return self.add_sculpt_body(name, rings, bone, mat_role, cap_start=cap0, cap_end=cap1, sharp_angle=sharp_angle)

    def add_bead(self, name, center, radii, bone, mat_role, rot=(0, 0, 0), seg=10, rings_n=5, sharp_angle=62.0):
        c = Vector(center)
        rx, ry, rz = radii
        rmat = Euler(rot, "XYZ").to_matrix()
        rings = []
        for r in range(1, rings_n):
            phi = -math.pi * 0.5 + math.pi * r / rings_n
            cp, sp = math.cos(phi), math.sin(phi)
            ring = []
            for k in range(seg):
                th = k * math.tau / seg
                local = Vector((rx * cp * math.cos(th), ry * cp * math.sin(th), rz * sp))
                ring.append(c + rmat @ local)
            rings.append(ring)
        cap0 = c + rmat @ Vector((0, 0, -rz))
        cap1 = c + rmat @ Vector((0, 0, rz))
        return self.add_sculpt_body(name, rings, bone, mat_role, cap_start=cap0, cap_end=cap1, sharp_angle=sharp_angle)

    def add_arthropod_leg(self, label, h, k, f, toe, radius, style="skimmer", upper_bone="", lower_bone="", tip_bone=""):
        """Clean twist-free sculpted arthropod leg with natural chitinous silhouette."""
        h, k, f, toe = Vector(h), Vector(k), Vector(f), Vector(toe)
        sign = 1.0 if label.startswith("L") else -1.0
        front = label.endswith("1")

        # 1. Tucked coxa hip socket (nested cleanly into shadow under carapace!)
        coxa_in = h + Vector((0.0, -sign * radius * 0.85, radius * 0.18))
        self.add_tube(f"{label}_coxa", [
            (coxa_in, radius * 0.82, radius * 0.82, 0),
            (h, radius * 1.15, radius * 1.05, 0),
            (h.lerp(k, 0.20), radius * 0.90, radius * 0.88, 0),
        ], upper_bone, "Joint", sides=8, init_ref=(0, 0, 1))

        # 2. Bowed muscular femur (arches gently outward & up like real arthropod!)
        bow_z = radius * (1.25 if style == "soldier" else 0.90 if style in ("rift", "worker") else 0.50)
        fem_m1 = h.lerp(k, 0.34) + Vector((0.004 if front else -0.003, 0, bow_z))
        fem_m2 = h.lerp(k, 0.70) + Vector((0.003 if front else -0.002, 0, bow_z * 0.65))
        r_fem = radius * (1.30 if (front and style in ("worker", "soldier")) else 1.16 if style == "soldier" else 1.04)
        fem_mat = "Wear" if style in ("skimmer", "rift") else "Shell"
        self.add_tube(f"{label}_femur", [
            (h.lerp(k, 0.08), r_fem * 0.72, r_fem * 0.78, 0),
            (fem_m1, r_fem * 1.08, r_fem * 1.24, 0),
            (fem_m2, r_fem * 0.96, r_fem * 1.10, 0),
            (k + Vector((0, sign * radius * 0.06, -radius * 0.04)), r_fem * 0.80, r_fem * 0.86, 0),
        ], upper_bone, fem_mat, sides=8, ridge=0.16, init_ref=(0, 0, 1))

        # 3. Clean tucked knee condyle (nested cleanly inside knee bend, zero gap!)
        self.add_bead(f"{label}_knee", k + Vector((0, -sign * radius * 0.06, -radius * 0.06)),
                      (radius * 0.74, radius * 0.74, radius * 0.72), lower_bone, "Joint", seg=8, rings_n=4)

        # 4. Smooth twist-free arched tibia (init_ref=(1,0,0) keeps frame locked along +X!)
        tib_out = Vector((0.004 if front else -0.005, sign * radius * 0.75, radius * 0.25))
        tib_m1 = k.lerp(f, 0.32) + tib_out
        tib_m2 = k.lerp(f, 0.68) + tib_out * 0.55
        r_tib = radius * (1.08 if (front and style in ("worker", "soldier")) else 0.92)
        tib_mat = "Shell" if style in ("soldier", "worker") else "Wear"
        self.add_tube(f"{label}_tibia", [
            (k + Vector((0, 0, radius * 0.08)), r_tib * 0.92, r_tib * 0.96, 0),
            (tib_m1, r_tib * 1.00, r_tib * 1.06, 0),
            (tib_m2, r_tib * 0.78, r_tib * 0.84, 0),
            (f, r_tib * 0.60, r_tib * 0.64, 0),
        ], lower_bone, tib_mat, sides=8, ridge=0.10, init_ref=(1, 0, 0))

        # 5. Species-specific foot / spade / skate / claw
        fwd = (toe - f).normalized()
        lat = Vector((-fwd.y, fwd.x, 0)).normalized()
        if style == "worker" and front:
            # Signature broad cupped bone-ceramic digging spade (clean whole-part materials, ZERO sawtooth!)
            wrist = f + fwd * 0.004 + Vector((0, 0, 0.005))
            u_steps = [
                (0.00, 0.022, 0.015, 0.006, 0.000),
                (0.26, 0.044, 0.014, 0.004, 0.004),
                (0.60, 0.056, 0.012, 0.002, 0.006),
                (0.88, 0.048, 0.008, 0.000, 0.004),
                (1.00, 0.026, 0.005, -0.002, 0.001),
            ]
            length = 0.116
            rings = []
            seg = 12
            for u, hw, hh, dz, cup in u_steps:
                center = wrist + fwd * (u * length) + lat * (sign * 0.006 * u) + Vector((0, 0, dz))
                ring = []
                for k_i in range(seg):
                    a = k_i * math.tau / seg
                    ca, sa = math.cos(a), math.sin(a)
                    z_off = hh * sa + cup * (ca * ca)
                    ring.append(center + lat * (hw * ca) + Vector((0, 0, z_off)))
                rings.append(ring)
            cap0 = wrist - fwd * 0.010 + Vector((0, 0, 0.005))
            cap1 = wrist + fwd * (length + 0.010) + lat * (sign * 0.006) + Vector((0, 0, -0.002))
            self.add_sculpt_body(f"{label}_spade", rings, tip_bone, "Wear", cap_start=cap0, cap_end=cap1, sharp_angle=46.0)
            # Tapered bone-ceramic dorsal spine-rib seamlessly reinforcing the digging spade!
            self.add_tube(f"{label}_spade_rib", [
                (wrist + Vector((0, 0, 0.013)), 0.018, 0.011, 0),
                (wrist + fwd * 0.038 + Vector((0, 0, 0.014)), 0.022, 0.010, 0),
                (wrist + fwd * 0.076 + Vector((0, 0, 0.011)), 0.012, 0.006, 0),
            ], tip_bone, "Shell", sides=8, init_ref=(0, 0, 1))

        elif style == "soldier" and front:
            # Heavy sculpted armored forearm buckler curving neatly along outer femur
            b_center = h.lerp(k, 0.54) + Vector((0.016, sign * 0.020, 0.016))
            self.add_bead(f"{label}_buckler", b_center, (0.064, 0.038, 0.038),
                          upper_bone, "Shell", rot=(0.15 * sign, -0.18, 0.25 * sign), seg=10, rings_n=5)
            # Heavy bracing curved anchor claw-foot
            self.add_tube(f"{label}_claw", [
                (f + Vector((0, 0, 0.005)), radius * 0.72, radius * 0.54, 0),
                (f + fwd * 0.038 + Vector((0, -sign * 0.004, 0.003)), radius * 0.64, radius * 0.44, 0),
                (f + fwd * 0.074 + Vector((0, -sign * 0.014, -0.001)), radius * 0.24, radius * 0.20, 0),
            ], tip_bone, "Crown", sides=8, init_ref=(0, 0, 1))
            self.add_bead(f"{label}_sole", f + fwd * 0.018 + Vector((0, 0, 0.001)),
                          (0.026, 0.022, 0.009), tip_bone, "Wear", seg=8, rings_n=4)

        elif style == "skimmer":
            self.add_tube(f"{label}_skate", [
                (f - fwd * 0.012 + Vector((0, 0, 0.003)), radius * 0.90, radius * 0.46, 0),
                (f + fwd * 0.016 + Vector((0, 0, 0.002)), radius * 1.42, radius * 0.50, 0),
                (f + fwd * 0.044 + Vector((0, 0, 0.003)), radius * 0.78, radius * 0.34, 0),
            ], tip_bone, "Shell", sides=8, init_ref=(0, 0, 1))

        elif style == "rift":
            if front:
                self.add_tube(f"{label}_digpaw", [
                    (f + Vector((0, 0, 0.004)), radius * 0.85, radius * 0.52, 0),
                    (f + fwd * 0.024 + Vector((0, sign * 0.004, 0.003)), radius * 1.28, radius * 0.46, 0),
                    (f + fwd * 0.052 + Vector((0, -sign * 0.003, 0.000)), radius * 0.60, radius * 0.28, 0),
                ], tip_bone, "LipRim", sides=8, init_ref=(0, 0, 1))
            else:
                self.add_tube(f"{label}_claw", [
                    (f + Vector((0, 0, 0.004)), radius * 0.72, radius * 0.50, 0),
                    (f + fwd * 0.024 + Vector((0, 0, 0.002)), radius * 0.54, radius * 0.38, 0),
                    (f + fwd * 0.050 + Vector((0, -sign * 0.004, 0.000)), radius * 0.22, radius * 0.18, 0),
                ], tip_bone, "Wear", sides=8, init_ref=(0, 0, 1))
        else:
            if style == "soldier":
                self.add_bead(f"{label}_haunch_plate", h.lerp(k, 0.44) + Vector((0, sign * 0.010, 0.016)),
                              (0.036, 0.026, 0.024), upper_bone, "Shell", seg=8, rings_n=4)
            self.add_tube(f"{label}_foot", [
                (f + Vector((0, 0, 0.005)), radius * 0.78, radius * 0.54, 0),
                (f + fwd * 0.026 + Vector((0, 0, 0.003)), radius * 0.84, radius * 0.44, 0),
                (f + fwd * 0.052 + Vector((0, 0, 0.000)), radius * 0.34, radius * 0.24, 0),
            ], tip_bone, "Wear", sides=8, init_ref=(0, 0, 1))

    def finish(self, spec, post_skin_fn=None):
        with ctx_override(self.scene, active=self.parts[0], selected=self.parts):
            bpy.ops.object.join()
        mesh = self.parts[0]
        mesh.name = "SK_" + self.kind
        mesh.data.name = mesh.name + "_Geometry"

        if post_skin_fn:
            post_skin_fn(mesh)

        bm = bmesh.new()
        bm.from_mesh(mesh.data)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(mesh.data)
        bm.free()
        mesh.data.update()

        armdata = bpy.data.armatures.new("SKEL_" + self.kind)
        rig = bpy.data.objects.new("RIG_" + self.kind, armdata)
        self.collection.objects.link(rig)
        with ctx_override(self.scene, active=rig, selected=[rig]):
            bpy.ops.object.mode_set(mode="EDIT")
            for name, h, t, parent in self.bones:
                bone = armdata.edit_bones.new(name)
                bone.head = h
                bone.tail = t
                if parent:
                    bone.parent = armdata.edit_bones[parent]
            bpy.ops.object.mode_set(mode="OBJECT")
        for bone in rig.pose.bones:
            bone.rotation_mode = "QUATERNION"

        mesh.parent = rig
        mod = mesh.modifiers.new("BoundSkeleton", "ARMATURE")
        mod.object = rig
        rig.show_in_front = True
        rig["species"] = self.kind
        rig["design_version"] = "Moon v2 ecology / v3 stylized biological redesign"
        rig["forward_axis"] = "+X"
        rig["surface_normal"] = "+Z (actor aligns to spherical planet surface)"
        rig["motion_spec"] = json.dumps(spec)
        rig["asset_origin"] = "Original stylized biological low-poly geometry authored in Blender via MCP."
        return dict(
            species=self.kind,
            vertices=len(mesh.data.vertices),
            triangles=len(mesh.data.polygons),
            bones=len(armdata.bones),
            materials=[m.name for m in mesh.data.materials],
        )


def add_core_bones(b, body_z, head_x=0.10, head_tail_x=0.20, abd_x=-0.03, abd_tail_x=-0.16):
    b.bone("root", (0, 0, 0), (0, 0, 0.05))
    b.bone("body", (0, 0, body_z), (0.08, 0, body_z), "root")
    b.bone("head", (head_x, 0, body_z), (head_tail_x, 0, body_z), "body")
    b.bone("abdomen", (abd_x, 0, body_z), (abd_tail_x, 0, body_z), "body")


def add_six_legs(b, leg_defs, style):
    spec = []
    for side, sign in (("L", 1), ("R", -1)):
        for i, ld in enumerate(leg_defs):
            label = f"{side}{i + 1}"
            h = Vector((ld["hx"], sign * ld["hy"], ld["hz"]))
            k = Vector((ld["kx"], sign * ld["ky"], ld["kz"]))
            f = Vector((ld["fx"], sign * ld["fy"], ld["fz"]))
            toe = Vector((ld["tx"], sign * ld["ty"], ld["tz"]))
            upper, lower, tip = (f"leg_{label}_{n}" for n in ("upper", "lower", "toe"))
            b.bone(upper, h, k, "body")
            b.bone(lower, k, f, upper)
            b.bone(tip, f, toe, lower)
            b.add_arthropod_leg(label, h, k, f, toe, ld["r"], style=style,
                                upper_bone=upper, lower_bone=lower, tip_bone=tip)
            spec.append(dict(
                label=label, h=list(h), k=list(k), f=list(f), toe=list(toe),
                upper=upper, lower=lower, tip=tip, front=(i == 0),
            ))
    return spec


# ============================================================================
# 1. MIRROR SKIMMER (镜虫) — Sleek low rounded-rectangle pearl-celadon porcelain tortoise-plate
# ============================================================================
def build_mirror_skimmer():
    b = BioBuilder("MirrorSkimmer")
    add_core_bones(b, body_z=0.064, head_x=0.145, head_tail_x=0.235, abd_x=-0.06, abd_tail_x=-0.18)

    # A. Sleek flat-domed rounded-rectangle mantle (lower, wider, super crisp tortoise-beetle/ray skirt!)
    # Pure "Shell" material on entire outer mantle (NO mid-surface jagged stripes!)
    seg = 24
    # (x, half_width, z_bot, z_skirt, z_top, skirt_flare)
    stations = [
        (-0.246, 0.095, 0.056, 0.062, 0.080, 0.010),
        (-0.214, 0.168, 0.053, 0.060, 0.102, 0.015),
        (-0.148, 0.204, 0.051, 0.058, 0.118, 0.018),
        (-0.052, 0.212, 0.050, 0.057, 0.124, 0.018),
        ( 0.050, 0.212, 0.050, 0.057, 0.124, 0.018),
        ( 0.142, 0.200, 0.052, 0.059, 0.116, 0.016),
        ( 0.204, 0.160, 0.056, 0.063, 0.098, 0.013),
        ( 0.238, 0.090, 0.060, 0.066, 0.078, 0.008),
    ]
    rings = []
    for st_i, (x, hw, zb, zs, zt, flare) in enumerate(stations):
        ring = []
        rear_notch = -0.008 if st_i == 0 else (-0.003 if st_i == 1 else 0.0)
        for k in range(seg):
            a = k * math.tau / seg
            ca, sa = math.cos(a), math.sin(a)
            if sa >= 0:
                y_fac = math.copysign(abs(ca) ** 0.72, ca)
                y = hw * y_fac
                if sa < 0.26:
                    u = sa / 0.26
                    z = zs + (zt - zs) * (0.24 * u)
                    y += math.copysign(flare * math.sin(u * math.pi), ca)
                else:
                    u = (sa - 0.26) / 0.74
                    z = zs + (zt - zs) * (0.24 + 0.76 * (1.0 - (1.0 - u) ** 2.3))
                x_local = x + rear_notch * (1.0 - abs(ca))
            else:
                u = -sa
                y = hw * math.copysign(abs(ca) ** 0.88, ca) * (1.0 - 0.18 * u)
                z = zs - (zs - zb) * (u ** 0.75)
                x_local = x + rear_notch * 0.5 * (1.0 - abs(ca))
            ring.append((x_local, y, z))
        rings.append(ring)

    b.add_sculpt_body("porcelain_mantle", rings, "body", "Shell",
                      cap_start=(-0.258, 0, 0.067), cap_end=(0.248, 0, 0.069), sharp_angle=44.0)

    # B. CLEANLY ELEVATED luminous central pearl-porcelain mirror crown (sits cleanly 8-10mm above mantle — ZERO z-fighting!)
    # Sculpted as a smooth rounded-rectangle nacreous lens following the exact mantle curvature!
    c_seg = 24
    c_stations = [
        (-0.184, 0.084, 0.103, 0.118),
        (-0.140, 0.148, 0.114, 0.132),
        (-0.052, 0.164, 0.118, 0.138),
        ( 0.052, 0.164, 0.118, 0.138),
        ( 0.136, 0.146, 0.113, 0.131),
        ( 0.178, 0.078, 0.101, 0.115),
    ]
    c_rings = []
    for x, hw, z0, z1 in c_stations:
        ring = []
        for k in range(c_seg):
            a = k * math.tau / c_seg
            ca, sa = math.cos(a), math.sin(a)
            y = hw * math.copysign(abs(ca) ** 0.72, ca)
            if sa >= 0:
                # Smooth flat-crowned pearl mirror top with graceful beveled rim
                z = z0 + (z1 - z0) * (1.0 - (1.0 - sa) ** 2.8)
            else:
                # Tucks smoothly down into mantle interior (well below mantle surface, zero coplanar clash!)
                z = z0 - 0.016 * (-sa)
                y *= 0.94
            ring.append((x, y, z))
        c_rings.append(ring)
    b.add_sculpt_body("mirror_crown_plate", c_rings, "body", "Crown",
                      cap_start=(-0.184, 0, 0.105), cap_end=(0.178, 0, 0.103), sharp_angle=38.0)

    # C. Tucked dark ventral underbody & rear porcelain tail lobe
    b.add_bead("ventral_chassis", (-0.01, 0.0, 0.050), (0.178, 0.130, 0.024), "body", "Joint", seg=12, rings_n=5)
    b.add_bead("tail_tuck", (-0.182, 0.0, 0.048), (0.052, 0.066, 0.018), "abdomen", "Wear", seg=10, rings_n=4)

    # D. Cute tucked scraper head, glossy dark eyes & soft rounded feelers
    b.add_bead("scraper_head", (0.214, 0.0, 0.050), (0.046, 0.054, 0.022), "head", "Shell", rot=(0, 0.16, 0), seg=12, rings_n=5)
    for side, sign in (("L", 1), ("R", -1)):
        b.add_bead(f"eye_{side}", (0.238, sign * 0.032, 0.058), (0.011, 0.010, 0.009), "head", "Joint", seg=8, rings_n=4)
        b.add_tube(f"feeler_{side}", [
            (Vector((0.238, sign * 0.024, 0.050)), 0.0055, 0.0045, 0),
            (Vector((0.258, sign * 0.042, 0.046)), 0.0040, 0.0035, 0),
            (Vector((0.270, sign * 0.052, 0.040)), 0.0022, 0.0022, 0),
        ], "head", "Wear", sides=6, init_ref=(0, 0, 1))
        mbone = f"mouth_{side}"
        b.bone(mbone, (0.232, sign * 0.015, 0.038), (0.264, sign * 0.013, 0.034), "head")
        b.add_tube(f"scraper_palp_{side}", [
            (Vector((0.228, sign * 0.015, 0.038)), 0.010, 0.008, 0),
            (Vector((0.248, sign * 0.014, 0.034)), 0.011, 0.008, 0),
            (Vector((0.264, sign * 0.009, 0.031)), 0.006, 0.005, 0),
        ], mbone, "Wear", sides=8, init_ref=(0, 0, 1))

    # E. Six short low-profile tucked gliding legs peeking just outside the mantle skirt
    leg_defs = [
        dict(hx= 0.125, hy=0.136, hz=0.048, kx= 0.148, ky=0.194, kz=0.056, fx= 0.172, fy=0.214, fz=0.008, tx= 0.210, ty=0.220, tz=0.006, r=0.0110),
        dict(hx=-0.005, hy=0.142, hz=0.048, kx=-0.012, ky=0.200, kz=0.056, fx=-0.022, fy=0.220, fz=0.008, tx= 0.018, ty=0.225, tz=0.006, r=0.0110),
        dict(hx=-0.130, hy=0.132, hz=0.048, kx=-0.150, ky=0.188, kz=0.055, fx=-0.168, fy=0.208, fz=0.008, tx=-0.130, ty=0.214, tz=0.006, r=0.0110),
    ]
    ls = add_six_legs(b, leg_defs, style="skimmer")

    spec = dict(
        legs=ls, body_z=0.064, length=0.52, height=0.145,
        walk_speed=0.10, run_speed=0.55, stride=0.040, lift=0.012, depth=0.24,
        role="peaceful_surface_grazer",
    )
    return b.finish(spec)


# ============================================================================
# 2. RIFTLIP (裂唇) — Sleek agile sage-slate wedge arthropod with 5 overlapping tergites & amber V-cleft lips
# ============================================================================
def build_riftlip():
    b = BioBuilder("Riftlip")
    add_core_bones(b, body_z=0.076, head_x=0.115, head_tail_x=0.240, abd_x=-0.045, abd_tail_x=-0.220)

    # A. Streamlined dark ventral chassis
    v_seg = 12
    v_stations = [
        (-0.250, 0.020, 0.054, 0.076),
        (-0.155, 0.052, 0.046, 0.090),
        (-0.040, 0.066, 0.044, 0.098),
        ( 0.075, 0.066, 0.045, 0.098),
        ( 0.135, 0.054, 0.048, 0.090),
    ]
    v_rings = [[(x, hw * math.cos(k * math.tau / v_seg), 0.5 * (zb + zt) + 0.5 * (zt - zb) * math.sin(k * math.tau / v_seg))
                for k in range(v_seg)] for x, hw, zb, zt in v_stations]
    b.add_sculpt_body("ventral_core", v_rings, "body", "Joint",
                      cap_start=(-0.275, 0, 0.066), cap_end=(0.152, 0, 0.070), sharp_angle=60.0)

    # B. Five overlapping articulated carapace tergites (whole-plate Shell + clean separate Wear rim collars — ZERO jagged stripes!)
    tergite_defs = [
        ( 0.126,  0.040, 0.080, 0.092, 0.062, 0.126, "body"),
        ( 0.056, -0.034, 0.088, 0.094, 0.060, 0.131, "body"),
        (-0.018, -0.110, 0.086, 0.084, 0.058, 0.128, "body"),
        (-0.094, -0.186, 0.076, 0.066, 0.056, 0.118, "abdomen"),
        (-0.170, -0.270, 0.060, 0.030, 0.054, 0.102, "abdomen"),
    ]
    t_seg = 16
    for idx, (xf, xb, wf, wb, zb, zc, tbone) in enumerate(tergite_defs):
        t_rings = []
        for u in (0.0, 0.28, 0.76, 1.0):
            x = xf + (xb - xf) * u
            flare = 1.0 + 0.08 * math.sin(u * math.pi) + (0.05 if u > 0.7 else 0.0)
            hw = (wf + (wb - wf) * u) * flare
            z_top = zc + (0.006 if u > 0.65 else -0.004 * (1.0 - u))
            ring = []
            for k in range(t_seg):
                a = k * math.tau / t_seg
                ca, sa = math.cos(a), math.sin(a)
                if sa >= 0:
                    keel = 0.008 * (sa ** 4)
                    y = hw * math.copysign(abs(ca) ** 0.80, ca)
                    z = zb + (z_top - zb) * (sa ** 0.72) + keel
                else:
                    y = hw * ca * (1.0 - 0.20 * (-sa))
                    z = zb - 0.012 * (-sa)
                x_curv = x - 0.014 * (1.0 - abs(ca)) * (1.0 if u > 0.5 else 0.35)
                ring.append((x_curv, y, z))
            t_rings.append(ring)
        # Alternate subtly or keep all smooth Shell with rich dark AO seams + small dorsal spine nubs in Wear!
        b.add_sculpt_body(f"tergite_{idx}", t_rings, tbone, "Shell",
                          cap_start=(xf + 0.008, 0, zb + 0.018), cap_end=(xb - 0.014, 0, zb + 0.020), sharp_angle=44.0)
        # Subtle dark slate pleural trim strip along lower flank of each tergite (clean part, zero z-fighting!)
        if idx < 4:
            for side, sign in (("L", 1), ("R", -1)):
                xm = 0.5 * (xf + xb)
                wm = 0.5 * (wf + wb) * 1.01
                b.add_bead(f"terg_flank_{idx}_{side}", (xm, sign * wm, zb + 0.012),
                           (0.036, 0.010, 0.014), tbone, "Wear", rot=(0, 0.08, 0), seg=8, rings_n=4)

    # Dual sleek tail cerci
    for side, sign in (("L", 1), ("R", -1)):
        b.add_tube(f"cercus_{side}", [
            (Vector((-0.246, sign * 0.022, 0.070)), 0.012, 0.009, 0),
            (Vector((-0.295, sign * 0.036, 0.074)), 0.007, 0.0055, 0),
            (Vector((-0.332, sign * 0.044, 0.078)), 0.003, 0.0028, 0),
        ], "abdomen", "Wear", sides=6, init_ref=(0, 0, 1))

    # C. Sculpted Wedge Head Shield + Alert Cheek Eyes + Graceful Curved Swept-Back Antennae
    h_seg = 16
    h_stations = [
        (0.104, 0.078, 0.056, 0.116),
        (0.144, 0.104, 0.048, 0.120),
        (0.184, 0.108, 0.044, 0.110),
        (0.212, 0.080, 0.046, 0.092),
    ]
    h_rings = []
    for x, hw, zb, zt in h_stations:
        ring = []
        for k in range(h_seg):
            a = k * math.tau / h_seg
            ca, sa = math.cos(a), math.sin(a)
            y = hw * math.copysign(abs(ca) ** 0.84, ca)
            z = zb + (zt - zb) * (sa ** 0.78) if sa >= 0 else zb - 0.010 * (-sa)
            ring.append((x, y, z))
        h_rings.append(ring)
    b.add_sculpt_body("wedge_head", h_rings, "head", "Shell",
                      cap_start=(0.094, 0, 0.082), cap_end=(0.220, 0, 0.066), sharp_angle=46.0)

    b.add_bead("oral_seal_cavity", (0.232, 0.0, 0.052), (0.068, 0.038, 0.022), "head", "Seal", seg=10, rings_n=4)
    b.add_bead("inner_scraper_ridge", (0.252, 0.0, 0.050), (0.034, 0.013, 0.008), "head", "LipRim", seg=8, rings_n=4)

    for side, sign in (("L", 1), ("R", -1)):
        b.add_bead(f"eye_{side}", (0.174, sign * 0.088, 0.094), (0.020, 0.014, 0.014),
                   "head", "Joint", rot=(0, 0.14, sign * 0.28), seg=10, rings_n=4)
        b.add_tube(f"brow_{side}", [
            (Vector((0.136, sign * 0.084, 0.104)), 0.009, 0.006, 0),
            (Vector((0.176, sign * 0.094, 0.106)), 0.010, 0.007, 0),
            (Vector((0.206, sign * 0.082, 0.094)), 0.007, 0.005, 0),
        ], "head", "Wear", sides=6, init_ref=(0, 0, 1))
        # Smooth organic arched feelers curving gracefully back over the shoulders (5 smooth points, zero sharp kink!)
        b.add_tube(f"antenna_{side}", [
            (Vector((0.184, sign * 0.066, 0.104)), 0.0065, 0.0055, 0),
            (Vector((0.162, sign * 0.090, 0.122)), 0.0052, 0.0046, 0),
            (Vector((0.122, sign * 0.110, 0.132)), 0.0042, 0.0038, 0),
            (Vector((0.074, sign * 0.120, 0.132)), 0.0032, 0.0028, 0),
            (Vector((0.028, sign * 0.122, 0.122)), 0.0018, 0.0018, 0),
        ], "head", "LipRim", sides=6, init_ref=(0, 0, 1))

    # D. Organic Sculpted Split-Wedge Rift Lips (clean Shell outer cheek + warm golden-amber rolled inner lip cushion!)
    lip_center = 0.176
    for side, sign in (("L", 1), ("R", -1)):
        mbone = f"mouth_{side}"
        b.bone(mbone, (lip_center, sign * 0.036, 0.066), (lip_center + 0.140, sign * 0.036, 0.056), "head")

        l_seg = 14
        l_stations = [
            (-0.010, 0.010, 0.082, 0.048, 0.098),
            ( 0.026, 0.008, 0.108, 0.042, 0.096),
            ( 0.066, 0.011, 0.114, 0.036, 0.088),
            ( 0.104, 0.017, 0.100, 0.030, 0.074),
            ( 0.136, 0.024, 0.070, 0.026, 0.056),
        ]
        l_rings = []
        for dx, yi, yo, zb, zt in l_stations:
            ymid = 0.5 * (yi + yo); hy = 0.5 * (yo - yi)
            zmid = 0.5 * (zb + zt); hz = 0.5 * (zt - zb)
            ring = []
            for k in range(l_seg):
                a = k * math.tau / l_seg
                ring.append((lip_center + dx, sign * (ymid + hy * math.cos(a)), zmid + hz * math.sin(a)))
            if sign < 0:
                ring.reverse()
            l_rings.append(ring)
        b.add_sculpt_body(f"lip_lobe_{side}", l_rings, mbone, "Shell",
                          cap_start=(lip_center - 0.018, sign * 0.045, 0.072),
                          cap_end=(lip_center + 0.150, sign * 0.044, 0.039), sharp_angle=46.0)

        # Warm amber-gold rolled lip rim curving cleanly along the entire inner V-cleft & front grazing edge!
        b.add_tube(f"lip_cushion_{side}", [
            (Vector((lip_center - 0.002, sign * 0.015, 0.084)), 0.008, 0.009, 0),
            (Vector((lip_center + 0.042, sign * 0.015, 0.080)), 0.013, 0.013, 0),
            (Vector((lip_center + 0.086, sign * 0.020, 0.068)), 0.014, 0.013, 0),
            (Vector((lip_center + 0.124, sign * 0.030, 0.050)), 0.012, 0.011, 0),
            (Vector((lip_center + 0.146, sign * 0.045, 0.038)), 0.009, 0.008, 0),
            (Vector((lip_center + 0.148, sign * 0.060, 0.037)), 0.006, 0.006, 0),
        ], mbone, "LipRim", sides=8, init_ref=(0, 0, 1))
        # Dark recessed inner fold tucked right beneath the golden lip cushion
        b.add_tube(f"lip_inner_seal_{side}", [
            (Vector((lip_center + 0.012, sign * 0.009, 0.064)), 0.007, 0.008, 0),
            (Vector((lip_center + 0.068, sign * 0.013, 0.054)), 0.009, 0.009, 0),
            (Vector((lip_center + 0.124, sign * 0.022, 0.038)), 0.007, 0.007, 0),
        ], mbone, "Seal", sides=6, init_ref=(0, 0, 1))

    # E. Six twist-free splayed agile insectoid legs
    leg_defs = [
        dict(hx= 0.095, hy=0.068, hz=0.064, kx= 0.136, ky=0.126, kz=0.086, fx= 0.168, fy=0.146, fz=0.008, tx= 0.214, ty=0.152, tz=0.006, r=0.0135),
        dict(hx=-0.032, hy=0.072, hz=0.062, kx=-0.052, ky=0.138, kz=0.090, fx=-0.082, fy=0.154, fz=0.008, tx=-0.038, ty=0.160, tz=0.006, r=0.0120),
        dict(hx=-0.165, hy=0.060, hz=0.060, kx=-0.205, ky=0.128, kz=0.088, fx=-0.252, fy=0.148, fz=0.008, tx=-0.210, ty=0.154, tz=0.006, r=0.0120),
    ]
    ls = add_six_legs(b, leg_defs, style="rift")

    def post_skin(mesh):
        head_g = mesh.vertex_groups.get("head")
        body_g = mesh.vertex_groups.get("body")
        abd_g = mesh.vertex_groups.get("abdomen")
        mouth_gs = {mesh.vertex_groups["mouth_L"].index: "mouth_L",
                    mesh.vertex_groups["mouth_R"].index: "mouth_R"}
        for v in mesh.data.vertices:
            m_hit = next((mouth_gs[g.group] for g in v.groups if g.group in mouth_gs and g.weight > 0.5), None)
            if m_hit is not None:
                u = max(0.0, min(1.0, (v.co.x - (lip_center - 0.014)) / 0.085))
                w = 0.10 + 0.90 * u * u * (3.0 - 2.0 * u)
                mesh.vertex_groups[m_hit].add([v.index], w, "REPLACE")
                head_g.add([v.index], 1.0 - w, "REPLACE")
            elif v.co.x < -0.04 and any(g.group == body_g.index and g.weight > 0.5 for g in v.groups):
                t = max(0.0, min(1.0, (-v.co.x - 0.04) / 0.15))
                w = t * t * (3.0 - 2.0 * t)
                body_g.add([v.index], 1.0 - w, "REPLACE")
                abd_g.add([v.index], w, "REPLACE")

    spec = dict(
        legs=ls, body_z=0.076, length=0.62, height=0.142,
        walk_speed=0.20, run_speed=0.80, stride=0.066, lift=0.024, depth=0.28,
        role="alert_fissure_scavenger",
        mouth_design="Sculpted V-cleft rolled amber lips, dark recessed seal, blended flexible roots",
    )
    return b.finish(spec, post_skin_fn=post_skin)


# ============================================================================
# 3. SPIRE WORKER (塔工蚁) — Warm bone-ceramic artisan: domed pronotum, 4 sculpted urn-plates, big spades
# ============================================================================
def build_spire_worker():
    b = BioBuilder("SpireWorker")
    add_core_bones(b, body_z=0.106, head_x=0.125, head_tail_x=0.225, abd_x=-0.045, abd_tail_x=-0.215)

    # A. Dark tucked ventral body & abdomen core
    b.add_bead("ventral_body", (0.01, 0.0, 0.086), (0.142, 0.096, 0.044), "body", "Joint", seg=12, rings_n=5)
    b.add_bead("ventral_abdomen", (-0.135, 0.0, 0.086), (0.114, 0.084, 0.042), "abdomen", "Joint", seg=12, rings_n=5)

    # B. Thick Ceramic Pronotum / Thorax Dome (pure clean Shell — smooth rich baked gradient + AO, ZERO jagged seams!)
    th_seg = 18
    th_stations = [
        (-0.068, 0.110, 0.086, 0.210),
        (-0.020, 0.132, 0.080, 0.236),
        ( 0.044, 0.136, 0.076, 0.234),
        ( 0.104, 0.120, 0.078, 0.208),
        ( 0.140, 0.090, 0.086, 0.174),
    ]
    th_rings = []
    for st_i, (x, hw, zb, zt) in enumerate(th_stations):
        ring = []
        for k in range(th_seg):
            a = k * math.tau / th_seg
            ca, sa = math.cos(a), math.sin(a)
            if sa >= 0:
                shoulder = 1.0 + (0.06 * (1.0 - sa) * (ca * ca) if st_i in (1, 2, 3) else 0.0)
                y = hw * math.copysign(abs(ca) ** 0.84, ca) * shoulder
                z = zb + (zt - zb) * (sa ** 0.72)
            else:
                y = hw * ca * (1.0 - 0.18 * (-sa))
                z = zb - 0.016 * (-sa)
            ring.append((x, y, z))
        th_rings.append(ring)
    b.add_sculpt_body("ceramic_thorax", th_rings, "body", "Shell",
                      cap_start=(-0.086, 0, 0.142), cap_end=(0.152, 0, 0.124), sharp_angle=46.0)

    # Flush-contoured terracotta pronotum flank trim hugging the lower shoulder seamlessly
    for side, sign in (("L", 1), ("R", -1)):
        b.add_tube(f"shoulder_arch_{side}", [
            (Vector((0.026, sign * 0.114, 0.136)), 0.016, 0.014, 0),
            (Vector((0.078, sign * 0.116, 0.122)), 0.019, 0.016, 0),
            (Vector((0.116, sign * 0.098, 0.104)), 0.015, 0.014, 0),
        ], "body", "Wear", sides=8, init_ref=(0, 0, 1))

    # C. Compact 4-Segment Interlocking Ceramic-Urn Abdomen (alternating subtle Shell & clean recessed Wear seams!)
    abd_plates = [
        (-0.044, -0.108, 0.112, 0.118, 0.084, 0.200),
        (-0.096, -0.164, 0.114, 0.110, 0.082, 0.192),
        (-0.152, -0.218, 0.102, 0.086, 0.080, 0.172),
        (-0.204, -0.266, 0.080, 0.042, 0.078, 0.142),
    ]
    a_seg = 16
    for idx, (xf, xb, wf, wb, zb, zt) in enumerate(abd_plates):
        a_rings = []
        for u in (0.0, 0.35, 0.78, 1.0):
            x = xf + (xb - xf) * u
            flare = 1.0 + 0.06 * math.sin(u * math.pi)
            hw = (wf + (wb - wf) * u) * flare
            z_top = zt + (0.005 if u > 0.5 else -0.004)
            ring = []
            for k in range(a_seg):
                a = k * math.tau / a_seg
                ca, sa = math.cos(a), math.sin(a)
                y = hw * math.copysign(abs(ca) ** 0.85, ca)
                z = zb + (z_top - zb) * (sa ** 0.74) if sa >= 0 else zb - 0.015 * (-sa)
                ring.append((x, y, z))
            a_rings.append(ring)
        b.add_sculpt_body(f"urn_segment_{idx}", a_rings, "abdomen", "Shell",
                          cap_start=(xf + 0.010, 0, zb + 0.038), cap_end=(xb - 0.012, 0, zb + 0.025), sharp_angle=44.0)
        # Clean narrow terracotta inter-segment collar nestled between urn rings
        if idx < 3:
            b.add_bead(f"urn_seam_{idx}", (xb + 0.004, 0.0, zb + 0.056),
                       (0.018, wb * 0.94, (zt - zb) * 0.45), "abdomen", "Wear", seg=14, rings_n=4)

    # D. Sturdy Downward-Canted Working Head + Terracotta Brow Lip + Cute Dark Eyes + Curved Builder Mandibles
    hd_seg = 16
    hd_stations = [
        (0.118, 0.086, 0.076, 0.170),
        (0.158, 0.094, 0.066, 0.166),
        (0.200, 0.084, 0.058, 0.144),
        (0.232, 0.054, 0.056, 0.112),
    ]
    hd_rings = []
    for x, hw, zb, zt in hd_stations:
        ring = []
        for k in range(hd_seg):
            a = k * math.tau / hd_seg
            ca, sa = math.cos(a), math.sin(a)
            y = hw * math.copysign(abs(ca) ** 0.84, ca)
            z = zb + (zt - zb) * (sa ** 0.78) if sa >= 0 else zb - 0.010 * (-sa)
            ring.append((x, y, z))
        hd_rings.append(ring)
    b.add_sculpt_body("working_head", hd_rings, "head", "Shell",
                      cap_start=(0.106, 0, 0.120), cap_end=(0.244, 0, 0.080), sharp_angle=46.0)
    # Sculpted terracotta clypeus (front working lip above mandibles — clean separate part!)
    b.add_bead("worker_clypeus", (0.228, 0.0, 0.084), (0.028, 0.056, 0.022), "head", "Wear", rot=(0, 0.25, 0), seg=10, rings_n=4)

    for side, sign in (("L", 1), ("R", -1)):
        b.add_bead(f"eye_{side}", (0.194, sign * 0.076, 0.124), (0.014, 0.011, 0.012), "head", "Joint", seg=8, rings_n=4)
        # Smooth curved stout builder feelers
        b.add_tube(f"feeler_{side}", [
            (Vector((0.214, sign * 0.052, 0.116)), 0.0085, 0.0075, 0),
            (Vector((0.238, sign * 0.068, 0.124)), 0.0068, 0.0060, 0),
            (Vector((0.258, sign * 0.070, 0.118)), 0.0052, 0.0048, 0),
            (Vector((0.268, sign * 0.064, 0.108)), 0.0038, 0.0036, 0),
        ], "head", "Wear", sides=6, init_ref=(0, 0, 1))
        mbone = f"mouth_{side}"
        b.bone(mbone, (0.212, sign * 0.036, 0.070), (0.272, sign * 0.022, 0.062), "head")
        b.add_tube(f"worker_jaw_{side}", [
            (Vector((0.210, sign * 0.038, 0.070)), 0.017, 0.014, 0),
            (Vector((0.244, sign * 0.042, 0.065)), 0.016, 0.013, 0),
            (Vector((0.270, sign * 0.024, 0.060)), 0.012, 0.010, 0),
            (Vector((0.280, sign * 0.010, 0.058)), 0.007, 0.007, 0),
        ], mbone, "Wear", sides=8, init_ref=(0, 0, 1))

    # E. Six twist-free sturdy artisan limbs + big cupped bone-ceramic digging spades!
    leg_defs = [
        dict(hx= 0.095, hy=0.096, hz=0.094, kx= 0.136, ky=0.170, kz=0.116, fx= 0.170, fy=0.196, fz=0.012, tx= 0.258, ty=0.208, tz=0.010, r=0.021),
        dict(hx=-0.022, hy=0.096, hz=0.090, kx=-0.036, ky=0.174, kz=0.118, fx=-0.056, fy=0.198, fz=0.012, tx=-0.012, ty=0.206, tz=0.010, r=0.018),
        dict(hx=-0.155, hy=0.088, hz=0.088, kx=-0.184, ky=0.166, kz=0.114, fx=-0.218, fy=0.190, fz=0.012, tx=-0.174, ty=0.198, tz=0.010, r=0.018),
    ]
    ls = add_six_legs(b, leg_defs, style="worker")

    spec = dict(
        legs=ls, body_z=0.106, length=0.56, height=0.238,
        walk_speed=0.14, run_speed=0.34, stride=0.056, lift=0.024, depth=0.34,
        role="colony_builder_and_carrier",
    )
    return b.finish(spec)


# ============================================================================
# 4. SPIRE SOLDIER (塔兵蚁) — Living armored battering ram: stratified wedge shield, vaulted armor, heavy mandibles
# ============================================================================
def build_spire_soldier():
    b = BioBuilder("SpireSoldier")
    add_core_bones(b, body_z=0.118, head_x=0.090, head_tail_x=0.265, abd_x=-0.110, abd_tail_x=-0.275)

    # A. Heavy muscular sealed ventral thorax + narrow armored waist
    b.add_bead("muscular_thorax_core", (-0.015, 0.0, 0.106), (0.145, 0.118, 0.060), "body", "Joint", seg=12, rings_n=5)
    b.add_bead("armored_waist", (-0.152, 0.0, 0.112), (0.044, 0.054, 0.040), "abdomen", "Joint", seg=10, rings_n=4)

    # B. Broad Vaulted Armored Pronotum (pure Shell + cleanly elevated Crown dorsal keel — ZERO jagged seam!)
    p_seg = 18
    p_stations = [
        (-0.125, 0.114, 0.110, 0.224),
        (-0.070, 0.154, 0.104, 0.262),
        (-0.008, 0.164, 0.100, 0.268),
        ( 0.055, 0.152, 0.102, 0.250),
        ( 0.098, 0.122, 0.110, 0.218),
    ]
    p_rings = []
    for x, hw, zb, zt in p_stations:
        ring = []
        for k in range(p_seg):
            a = k * math.tau / p_seg
            ca, sa = math.cos(a), math.sin(a)
            if sa >= 0:
                y = hw * math.copysign(abs(ca) ** 0.78, ca)
                z = zb + (zt - zb) * (sa ** 0.72)
            else:
                y = hw * ca * (1.0 - 0.20 * (-sa))
                z = zb - 0.018 * (-sa)
            ring.append((x, y, z))
        p_rings.append(ring)
    b.add_sculpt_body("armored_pronotum", p_rings, "body", "Shell",
                      cap_start=(-0.142, 0, 0.160), cap_end=(0.114, 0, 0.160), sharp_angle=44.0)

    # Cleanly elevated ivory-bone dorsal spine-keel plate sitting solidly atop pronotum!
    b.add_bead("pronotum_crest", (-0.016, 0.0, 0.266), (0.092, 0.054, 0.020), "body", "Crown", rot=(0, -0.06, 0), seg=12, rings_n=4)

    # C. Compact 3-Plate Armored Short Gaster
    g_plates = [
        (-0.154, -0.214, 0.094, 0.102, 0.096, 0.204),
        (-0.202, -0.262, 0.096, 0.088, 0.094, 0.190),
        (-0.248, -0.304, 0.078, 0.042, 0.092, 0.158),
    ]
    g_seg = 14
    for idx, (xf, xb, wf, wb, zb, zt) in enumerate(g_plates):
        g_rings = []
        for u in (0.0, 0.35, 0.78, 1.0):
            x = xf + (xb - xf) * u
            hw = (wf + (wb - wf) * u) * (1.0 + 0.05 * math.sin(u * math.pi))
            ring = []
            for k in range(g_seg):
                a = k * math.tau / g_seg
                ca, sa = math.cos(a), math.sin(a)
                y = hw * math.copysign(abs(ca) ** 0.82, ca)
                z = zb + (zt - zb) * (sa ** 0.76) if sa >= 0 else zb - 0.012 * (-sa)
                ring.append((x, y, z))
            g_rings.append(ring)
        b.add_sculpt_body(f"gaster_plate_{idx}", g_rings, "abdomen", "Shell",
                          cap_start=(xf + 0.008, 0, zb + 0.036), cap_end=(xb - 0.012, 0, zb + 0.024), sharp_angle=44.0)
        if idx < 2:
            b.add_bead(f"gaster_band_{idx}", (xb + 0.004, 0.0, zb + 0.044),
                       (0.015, wb * 0.94, (zt - zb) * 0.42), "abdomen", "Wear", seg=12, rings_n=4)

    # D. SIGNATURE BATTERING-RAM WEDGE SHIELD HEAD (pure cool-slate Shell + TWO cleanly stepped bone-ivory impact plates!)
    # Sculpted with an angular sloped battering-ram front brow (more plow/wedge, less round ball!)
    hs_seg = 20
    hs_stations = [
        (0.042, 0.120, 0.102, 0.246),
        (0.098, 0.166, 0.092, 0.282),
        (0.168, 0.168, 0.086, 0.270),
        (0.230, 0.140, 0.086, 0.228),
        (0.272, 0.092, 0.090, 0.172),
    ]
    hs_rings = []
    for st_i, (x, hw, zb, zt) in enumerate(hs_stations):
        ring = []
        for k in range(hs_seg):
            a = k * math.tau / hs_seg
            ca, sa = math.cos(a), math.sin(a)
            if sa >= 0:
                x_bow = x + (0.028 * (1.0 - abs(ca)) if st_i >= 2 else 0.010 * (1.0 - abs(ca)))
                y = hw * math.copysign(abs(ca) ** 0.72, ca)
                # Broad wedge-sloped shield roof
                z = zb + (zt - zb) * (sa ** 0.65)
            else:
                x_bow = x
                y = hw * ca * (1.0 - 0.22 * (-sa))
                z = zb - 0.016 * (-sa)
            ring.append((x_bow, y, z))
        hs_rings.append(ring)
    b.add_sculpt_body("battering_shield_head", hs_rings, "head", "Shell",
                      cap_start=(0.028, 0, 0.166), cap_end=(0.292, 0, 0.128), sharp_angle=40.0)

    # Cleanly stepped Stratified Bone-Porcelain Battering Brow Shield (sits cleanly 10-16mm PROUD of skull — ZERO z-fighting!)
    # Layer 1 (upper rear heavy shield plate)
    br1_seg = 16
    br1_stations = [
        (0.082, 0.090, 0.256, 0.296),
        (0.145, 0.114, 0.250, 0.298),
        (0.208, 0.098, 0.226, 0.270),
        (0.252, 0.062, 0.192, 0.222),
    ]
    br1_rings = []
    for x, hw, zb, zt in br1_stations:
        ring = []
        for k in range(br1_seg):
            a = k * math.tau / br1_seg
            ca, sa = math.cos(a), math.sin(a)
            x_bow = x + 0.022 * (1.0 - abs(ca))
            y = hw * math.copysign(abs(ca) ** 0.74, ca)
            z = zb + (zt - zb) * (0.45 + 0.55 * sa) if sa >= 0 else zb + (zt - zb) * 0.45 * (1.0 + 0.45 * sa)
            ring.append((x_bow, y, z))
        br1_rings.append(ring)
    b.add_sculpt_body("ramming_brow_plate_main", br1_rings, "head", "Crown",
                      cap_start=(0.070, 0, 0.270), cap_end=(0.272, 0, 0.200), sharp_angle=38.0)

    # Layer 2 (front plow nose lip cleanly seated into the sloped wedge brow)
    b.add_bead("ramming_plow_lip", (0.256, 0.0, 0.162), (0.042, 0.088, 0.024),
               "head", "Wear", rot=(0, 0.58, 0), seg=12, rings_n=4)

    # Recessed dark pressure seal under the shield brow
    b.add_bead("mouth_pressure_seal", (0.262, 0.0, 0.106), (0.042, 0.074, 0.036), "head", "Joint", seg=10, rings_n=4)

    # Sculpted cheek armor ridges, recessed menacing eye slits & thick locking battle mandibles!
    for side, sign in (("L", 1), ("R", -1)):
        # Swept armored cheek brow ridge
        b.add_tube(f"cheek_ridge_{side}", [
            (Vector((0.068, sign * 0.148, 0.204)), 0.017, 0.013, 0),
            (Vector((0.156, sign * 0.158, 0.212)), 0.019, 0.014, 0),
            (Vector((0.236, sign * 0.130, 0.180)), 0.014, 0.011, 0),
        ], "head", "Crown", sides=8, init_ref=(0, 0, 1))
        b.add_bead(f"eye_slit_{side}", (0.206, sign * 0.134, 0.168), (0.026, 0.013, 0.012),
                   "head", "Joint", rot=(0, 0.25, -sign * 0.35), seg=8, rings_n=4)
        b.add_tube(f"sensory_palp_{side}", [
            (Vector((0.232, sign * 0.108, 0.142)), 0.009, 0.008, 0),
            (Vector((0.266, sign * 0.126, 0.138)), 0.006, 0.0055, 0),
            (Vector((0.284, sign * 0.118, 0.128)), 0.004, 0.004, 0),
        ], "head", "Wear", sides=6, init_ref=(0, 0, 1))

        # Thick curved locking battle mandibles (sculpted continuously with integrated inner bone edge & crushing teeth!)
        mbone = f"mouth_{side}"
        b.bone(mbone, (0.228, sign * 0.078, 0.106), (0.390, sign * 0.028, 0.104), "head")
        b.add_tube(f"battle_mandible_{side}", [
            (Vector((0.222, sign * 0.078, 0.106)), 0.028, 0.027, 0),
            (Vector((0.278, sign * 0.098, 0.104)), 0.030, 0.029, 0),
            (Vector((0.338, sign * 0.080, 0.103)), 0.025, 0.024, 0),
            (Vector((0.386, sign * 0.044, 0.102)), 0.017, 0.017, 0),
            (Vector((0.408, sign * 0.014, 0.102)), 0.008, 0.009, 0),
        ], mbone, "Wear", sides=10, ridge=0.16, init_ref=(0, 0, 1))
        # Integrated burnished ivory inner clamping fangs curving seamlessly out of inner jaw wall!
        b.add_tube(f"mandible_edge_{side}", [
            (Vector((0.268, sign * 0.074, 0.108)), 0.012, 0.012, 0),
            (Vector((0.312, sign * 0.056, 0.106)), 0.016, 0.013, 0),
            (Vector((0.354, sign * 0.044, 0.105)), 0.014, 0.012, 0),
            (Vector((0.398, sign * 0.018, 0.103)), 0.007, 0.008, 0),
        ], mbone, "Crown", sides=8, init_ref=(0, 0, 1))

    # E. Heavy twist-free braced arthropod legs
    leg_defs = [
        dict(hx= 0.090, hy=0.114, hz=0.106, kx= 0.138, ky=0.206, kz=0.140, fx= 0.174, fy=0.238, fz=0.012, tx= 0.246, ty=0.230, tz=0.010, r=0.024),
        dict(hx=-0.036, hy=0.114, hz=0.104, kx=-0.052, ky=0.210, kz=0.142, fx=-0.076, fy=0.244, fz=0.012, tx=-0.024, ty=0.250, tz=0.010, r=0.021),
        dict(hx=-0.175, hy=0.098, hz=0.102, kx=-0.214, ky=0.196, kz=0.136, fx=-0.252, fy=0.228, fz=0.012, tx=-0.202, ty=0.236, tz=0.010, r=0.021),
    ]
    ls = add_six_legs(b, leg_defs, style="soldier")

    spec = dict(
        legs=ls, body_z=0.118, length=0.72, height=0.295,
        walk_speed=0.14, run_speed=0.62, stride=0.072, lift=0.026, depth=0.41,
        role="armoured_colony_biter",
        mouth_design="Stratified battering-ram dome shield with stout curved interlocking mandibles",
    )
    return b.finish(spec)


BUILDERS = {
    "MirrorSkimmer": build_mirror_skimmer,
    "Riftlip": build_riftlip,
    "SpireWorker": build_spire_worker,
    "SpireSoldier": build_spire_soldier,
}


def unwrap_and_bake_textures(kind, tex_size=1024, samples=16):
    scene = ensure_studio_scene()
    for k in KINDS:
        col = bpy.data.collections.get("CREATURE_" + k)
        if col:
            col.hide_viewport = (k != kind)
            col.hide_render = (k != kind)

    obj = bpy.data.objects["SK_" + kind]
    obj.hide_set(False)
    if not obj.data.uv_layers:
        obj.data.uv_layers.new(name="UVMap")
    with ctx_override(scene, active=obj, selected=[obj]):
        if obj.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(58), island_margin=0.018, correct_aspect=True)
        bpy.ops.object.mode_set(mode="OBJECT")

    TEX_OUT.mkdir(parents=True, exist_ok=True)
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.render.bake.margin = 12
    scene.render.bake.use_clear = True

    images = {}
    for suffix, cs in (("BaseColor", "sRGB"), ("Roughness", "Non-Color"), ("Normal", "Non-Color")):
        iname = f"T_{kind}_{suffix}"
        im = bpy.data.images.get(iname)
        if im: bpy.data.images.remove(im)
        im = bpy.data.images.new(iname, width=tex_size, height=tex_size, alpha=False)
        im.colorspace_settings.name = cs
        images[suffix] = im

    targets = []
    for mat in obj.data.materials:
        nodes = mat.node_tree.nodes
        t_node = nodes.new("ShaderNodeTexImage")
        t_node.name = "__BAKE_TARGET__"
        nodes.active = t_node
        targets.append((mat, t_node))

    with ctx_override(scene, active=obj, selected=[obj]):
        scene.render.bake.use_pass_direct = False
        scene.render.bake.use_pass_indirect = False
        scene.render.bake.use_pass_color = True
        for mat, t_node in targets:
            t_node.image = images["BaseColor"]
            mat.node_tree.nodes.active = t_node
        bpy.ops.object.bake(type="DIFFUSE")
        images["BaseColor"].filepath_raw = str(TEX_OUT / f"T_{kind}_BaseColor.png")
        images["BaseColor"].file_format = "PNG"
        images["BaseColor"].save()

        scene.cycles.samples = max(4, samples // 2)
        for mat, t_node in targets:
            t_node.image = images["Roughness"]
            mat.node_tree.nodes.active = t_node
        bpy.ops.object.bake(type="ROUGHNESS")
        images["Roughness"].filepath_raw = str(TEX_OUT / f"T_{kind}_Roughness.png")
        images["Roughness"].file_format = "PNG"
        images["Roughness"].save()

        scene.cycles.samples = 4
        for mat, t_node in targets:
            t_node.image = images["Normal"]
            mat.node_tree.nodes.active = t_node
        bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT")
        images["Normal"].filepath_raw = str(TEX_OUT / f"T_{kind}_Normal.png")
        images["Normal"].file_format = "PNG"
        images["Normal"].save()

    for mat, _ in targets:
        role = mat.name.rsplit("_", 1)[-1]
        cfg = SPECIES_PALETTES[kind][role]
        nodes = mat.node_tree.nodes
        links = mat.node_tree.links
        nodes.clear()
        out = nodes.new("ShaderNodeOutputMaterial")
        bsdf = nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.inputs["Metallic"].default_value = 0.0
        if "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = cfg["sheen"]
            bsdf.inputs["Coat Roughness"].default_value = max(0.12, cfg["rough"] * 0.5)
        tex_bc = nodes.new("ShaderNodeTexImage"); tex_bc.image = images["BaseColor"]
        tex_rg = nodes.new("ShaderNodeTexImage"); tex_rg.image = images["Roughness"]
        tex_nm = nodes.new("ShaderNodeTexImage"); tex_nm.image = images["Normal"]
        nmap = nodes.new("ShaderNodeNormalMap"); nmap.inputs["Strength"].default_value = 0.65
        links.new(tex_bc.outputs["Color"], bsdf.inputs["Base Color"])
        links.new(tex_rg.outputs["Color"], bsdf.inputs["Roughness"])
        links.new(tex_nm.outputs["Color"], nmap.inputs["Color"])
        links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
        links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    return dict(species=kind, textures=[im.filepath_raw for im in images.values()])


def build_and_bake_all(tex_size=1024, samples=16):
    ensure_studio_scene()
    for act in list(bpy.data.actions):
        if any(act.name.startswith(f"A_{k}_") for k in KINDS):
            bpy.data.actions.remove(act)
    built = {}
    for kind in KINDS:
        info = BUILDERS[kind]()
        tex = unwrap_and_bake_textures(kind, tex_size=tex_size, samples=samples)
        info["textures"] = tex["textures"]
        built[kind] = info
    return built


def render_turnaround_sheet(out_dir):
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    scene = ensure_studio_scene()

    col = bpy.data.collections.get("STUDIO_Redesign")
    if col:
        for o in list(col.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(col)
    col = bpy.data.collections.new("STUDIO_Redesign")
    scene.collection.children.link(col)

    world = bpy.data.worlds.get("MoonRedesignWorld") or bpy.data.worlds.new("MoonRedesignWorld")
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = (0.14, 0.17, 0.22, 1.0)
    bg.inputs["Strength"].default_value = 0.62
    scene.world = world

    fm = bpy.data.meshes.new("RedesignFloor")
    fm.from_pydata([(-20, -20, -0.001), (20, -20, -0.001), (20, 20, -0.001), (-20, 20, -0.001)], [], [(0, 1, 2, 3)])
    fobj = bpy.data.objects.new("STUDIO_Floor", fm)
    col.objects.link(fobj)
    fmat = bpy.data.materials.new("M_RedesignFloor")
    fmat.use_nodes = True
    fbsdf = next(n for n in fmat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    fbsdf.inputs["Base Color"].default_value = (0.20, 0.22, 0.26, 1.0)
    fbsdf.inputs["Roughness"].default_value = 0.85
    fm.materials.append(fmat)

    for lname, loc, energy, size, color in (
        ("Key",  (0.65, -0.80, 1.40), 56, 0.95, (1.0, 0.95, 0.86)),
        ("Fill", (-0.90, -0.50, 0.72), 26, 1.25, (0.76, 0.86, 1.0)),
        ("Rim",  (-0.20,  0.95, 0.95), 50, 0.75, (0.90, 0.95, 1.0)),
    ):
        ld = bpy.data.lights.new("RD_" + lname, "AREA")
        ld.energy = energy; ld.shape = "DISK"; ld.size = size; ld.color = color
        lo = bpy.data.objects.new("STUDIO_" + lname, ld)
        col.objects.link(lo); lo.location = loc
        lo.rotation_euler = (Vector((0, 0, 0.10)) - lo.location).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("RedesignCam")
    cam = bpy.data.objects.new("STUDIO_Cam", cd)
    col.objects.link(cam)
    scene.camera = cam
    cd.type = "PERSP"; cd.lens = 50; cd.clip_start = 0.01

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 960
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"

    files = []
    cam_poses = {
        "MirrorSkimmer": ((0.62, -0.74, 0.48), (0.00, 0.0, 0.07)),
        "Riftlip":       ((0.68, -0.78, 0.44), (0.02, 0.0, 0.07)),
        "SpireWorker":   ((0.68, -0.80, 0.48), (0.02, 0.0, 0.11)),
        "SpireSoldier":  ((0.82, -0.92, 0.56), (0.04, 0.0, 0.13)),
    }
    for kind in KINDS:
        for k in KINDS:
            c_col = bpy.data.collections["CREATURE_" + k]
            c_col.hide_viewport = (k != kind)
            c_col.hide_render = (k != kind)
        bpy.data.objects["RIG_" + kind].location = (0, 0, 0)
        bpy.data.objects["RIG_" + kind].rotation_euler = (0, 0, 0)
        loc, tgt = cam_poses[kind]
        cam.location = loc
        cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        path = out_dir / f"redesign_{kind}.png"
        scene.render.filepath = str(path)
        with ctx_override(scene):
            bpy.ops.render.render(write_still=True)
        files.append(str(path))

    # Full 4-creature lineup (uncropped!)
    offsets = [(-0.98, 0.0, 0.0), (-0.33, 0.0, 0.0), (0.31, 0.0, 0.0), (1.00, 0.0, 0.0)]
    for kind, off in zip(KINDS, offsets):
        c_col = bpy.data.collections["CREATURE_" + kind]
        c_col.hide_viewport = False
        c_col.hide_render = False
        rig = bpy.data.objects["RIG_" + kind]
        rig.location = off
        rig.rotation_euler = (0, 0, math.radians(-34))
    cam.location = (0.02, -3.10, 1.20)
    cam.rotation_euler = (Vector((0.02, 0.0, 0.10)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    cd.lens = 48
    scene.render.resolution_x = 1440
    scene.render.resolution_y = 640
    lineup = out_dir / "redesign_lineup.png"
    scene.render.filepath = str(lineup)
    with ctx_override(scene):
        bpy.ops.render.render(write_still=True)
    files.append(str(lineup))

    for kind in KINDS:
        rig = bpy.data.objects["RIG_" + kind]
        rig.location = (0, 0, 0)
        rig.rotation_euler = (0, 0, 0)
    return files


def _action_fcurves(action):
    return [fc for layer in action.layers for strip in layer.strips
            for bag in strip.channelbags for fc in bag.fcurves]


def validate_species(scene, kind):
    for k in KINDS:
        col = bpy.data.collections["CREATURE_" + k]
        col.hide_viewport = (k != kind)
        col.hide_render = (k != kind)
    rig = bpy.data.objects["RIG_" + kind]
    rig.location = (0, 0, 0)
    rig.rotation_euler = (0, 0, 0)
    mesh = bpy.data.objects["SK_" + kind]
    bones = set(rig.data.bones.keys())
    errors = []
    unweighted = 0
    bad_weights = 0
    for vertex in mesh.data.vertices:
        groups = [g for g in vertex.groups if mesh.vertex_groups[g.group].name in bones]
        if not groups:
            unweighted += 1
        if abs(sum(g.weight for g in groups) - 1.0) > 1e-5:
            bad_weights += 1
    if unweighted or bad_weights:
        errors.append(f"Invalid weights: unweighted={unweighted} bad={bad_weights}")
    bm = bmesh.new()
    bm.from_mesh(mesh.data)
    topology = dict(
        boundary_edges=sum(e.is_boundary for e in bm.edges),
        nonmanifold_edges=sum(not e.is_manifold for e in bm.edges),
        degenerate_faces=sum(f.calc_area() < 1e-10 for f in bm.faces),
        signed_volume=round(bm.calc_volume(signed=True), 6),
    )
    bm.free()
    if any(topology[k] for k in ("boundary_edges", "nonmanifold_edges", "degenerate_faces")):
        errors.append("Mesh topology is not closed and nondegenerate: " + str(topology))
    clips = json.loads(rig["clips"])
    loop_errors = []
    with ctx_override(scene, active=rig, selected=[rig, mesh]):
        dg = bpy.context.evaluated_depsgraph_get()
        for clip in clips:
            action = bpy.data.actions[clip["action"]]
            rig.animation_data.action = action
            rig.animation_data.action_slot = action.slots[0]
            fcs = _action_fcurves(action)
            if not fcs:
                errors.append("Empty action " + action.name)
            if clip["loop"]:
                diff = max((abs(fc.evaluate(1) - fc.evaluate(clip["frames"])) for fc in fcs), default=0.0)
                if diff > 1e-5:
                    loop_errors.append(dict(clip=clip["name"], difference=diff))
            for frame in sorted(set(round(1 + (clip["frames"] - 1) * i / 6) for i in range(7))):
                scene.frame_set(frame)
                evaluated = mesh.evaluated_get(dg)
                data = evaluated.to_mesh()
                coords = [v.co for v in data.vertices]
                low = [min(v[i] for v in coords) for i in range(3)]
                high = [max(v[i] for v in coords) for i in range(3)]
                evaluated.to_mesh_clear()
                if not all(math.isfinite(x) for x in low + high):
                    errors.append("Nonfinite pose " + action.name)
                if max(high[i] - low[i] for i in range(3)) > 1.25:
                    errors.append("Exploded pose " + action.name)
    if loop_errors:
        errors.append("Loop discontinuity")
    idle = bpy.data.actions["A_" + kind + "_Idle"]
    rig.animation_data.action = idle
    rig.animation_data.action_slot = idle.slots[0]
    scene.frame_set(1)
    result = dict(
        species=kind, vertices=len(mesh.data.vertices), triangles=len(mesh.data.polygons),
        bones=len(bones), unweighted_vertices=unweighted, invalid_weight_sums=bad_weights,
        topology=topology, clip_count=len(clips), loop_errors=loop_errors,
        max_ik_reach_correction_m=max(c["max_ik_reach_correction_m"] for c in clips),
        errors=errors, passed=not errors,
    )
    qa_dir = ROOT / "Saved/MoonCreaturesV3"
    qa_dir.mkdir(parents=True, exist_ok=True)
    (qa_dir / f"{kind}_validation.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    return result


def export_species_fbx_and_glb(scene, kind):
    for k in KINDS:
        col = bpy.data.collections["CREATURE_" + k]
        col.hide_viewport = (k != kind)
        col.hide_render = (k != kind)
    source_rig = bpy.data.objects["RIG_" + kind]
    source_rig.location = (0, 0, 0)
    source_rig.rotation_euler = (0, 0, 0)
    source_mesh = bpy.data.objects["SK_" + kind]

    rig = source_rig.copy()
    rig.data = source_rig.data.copy()
    rig.animation_data_clear()
    mesh = source_mesh.copy()
    mesh.data = source_mesh.data.copy()
    scene.collection.objects.link(rig)
    scene.collection.objects.link(mesh)

    original_units = scene.unit_settings.scale_length
    copies = []
    out = CREATURE_OUT / kind
    out.mkdir(parents=True, exist_ok=True)
    try:
        old_arm = bpy.data.objects.get("Armature")
        if old_arm:
            bpy.data.objects.remove(old_arm, do_unlink=True)
        rig.name = "Armature"
        rig.data.transform(Matrix.Scale(100.0, 4))
        mesh.data.transform(Matrix.Scale(100.0, 4))
        if mesh.parent == source_rig:
            mesh.parent = rig
        for modifier in mesh.modifiers:
            if modifier.type == "ARMATURE":
                modifier.object = rig
        for bone in rig.pose.bones:
            bone.location = (0, 0, 0)
            bone.rotation_quaternion = (1, 0, 0, 0)
            bone.scale = (1, 1, 1)
        scene.unit_settings.scale_length = 0.01

        base = dict(
            use_selection=True, add_leaf_bones=False, use_armature_deform_only=True,
            axis_forward="-Y", axis_up="Z", global_scale=1.0, apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_UNITS", use_mesh_modifiers=True,
            mesh_smooth_type="EDGE", path_mode="AUTO",
        )
        with ctx_override(scene, active=rig, selected=[rig, mesh]):
            bpy.ops.export_scene.fbx(
                filepath=str(out / (source_mesh.name + ".fbx")),
                bake_anim=False, object_types={"MESH", "ARMATURE"}, **base
            )
            clips = json.loads(source_rig["clips"])
            for clip in clips:
                source = bpy.data.actions[clip["action"]]
                action = source.copy()
                copies.append(action)
                for layer in action.layers:
                    for strip in layer.strips:
                        bag = strip.channelbag(action.slots[0])
                        if not bag:
                            continue
                        for curve in bag.fcurves:
                            if not curve.data_path.endswith(".location"):
                                continue
                            for key in curve.keyframe_points:
                                key.co.y *= 100.0
                                key.handle_left.y *= 100.0
                                key.handle_right.y *= 100.0
                rig.animation_data_create()
                rig.animation_data.action = action
                rig.animation_data.action_slot = action.slots[0]
                scene.frame_start = 1
                scene.frame_end = clip["frames"]
                scene.frame_set(1)
                bpy.ops.export_scene.fbx(
                    filepath=str(out / (source.name + ".fbx")),
                    object_types={"ARMATURE"},
                    bake_anim=True, bake_anim_use_all_bones=True,
                    bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
                    bake_anim_force_startend_keying=True, bake_anim_step=1,
                    bake_anim_simplify_factor=0, **base
                )
    finally:
        scene.unit_settings.scale_length = original_units
        md = mesh.data
        rd = rig.data
        bpy.data.objects.remove(mesh, do_unlink=True)
        bpy.data.objects.remove(rig, do_unlink=True)
        bpy.data.meshes.remove(md)
        bpy.data.armatures.remove(rd)
        for a in copies:
            bpy.data.actions.remove(a)

    # Portable GLB with all animations
    idle = bpy.data.actions["A_" + kind + "_Idle"]
    source_rig.animation_data.action = idle
    source_rig.animation_data.action_slot = idle.slots[0]
    scene.frame_set(1)
    with ctx_override(scene, active=source_rig, selected=[source_rig, source_mesh]):
        bpy.ops.export_scene.gltf(
            filepath=str(out / (kind + ".glb")), export_format="GLB", use_selection=True,
            export_animations=True, export_animation_mode="ACTIONS", export_skins=True,
            export_anim_single_armature=False, export_force_sampling=True,
            export_frame_range=False, export_yup=True, export_def_bones=True,
            export_optimize_animation_size=False,
        )
    return dict(species=kind, fbx_files=1 + len(json.loads(source_rig["clips"])), glb=str(out / (kind + ".glb")))


def bake_validate_export_all(preview_dir=None, tex_size=1024, samples=16):
    import sys
    if str(ROOT / "Tools/Art") not in sys.path:
        sys.path.insert(0, str(ROOT / "Tools/Art"))
    import moon_creatures_motion as motion

    built = build_and_bake_all(tex_size=tex_size, samples=samples)
    scene = ensure_studio_scene()
    baked_motion = {}
    validations = {}
    exports = {}
    for kind in KINDS:
        with ctx_override(scene):
            baked_motion[kind] = motion.bake(kind)
        validations[kind] = validate_species(scene, kind)
        assert validations[kind]["passed"], f"Validation failed for {kind}: {validations[kind]}"
        exports[kind] = export_species_fbx_and_glb(scene, kind)

    # Update manifest.json & materials.json
    manifest_data = dict(
        version=3,
        coordinate_system="Blender metres; +X forward; +Z surface normal",
        fps=30,
        provenance="Redesigned stylized low-poly biological geometry, rig, textures and animation authored in Blender through MCP.",
        creatures=[],
    )
    materials_data = {}
    for kind in KINDS:
        rig = bpy.data.objects["RIG_" + kind]
        mesh = bpy.data.objects["SK_" + kind]
        manifest_data["creatures"].append(dict(
            species=kind, mesh=mesh.name, bones=len(rig.data.bones),
            triangles=len(mesh.data.polygons), clips=json.loads(rig["clips"]),
            mesh_fbx=kind + "/" + mesh.name + ".fbx",
            blend="MoonCreaturesV3.blend", glb=kind + "/" + kind + ".glb",
        ))
        materials_data[kind] = [
            dict(name=f"M_MC_{kind}_{role}",
                 color=list(srgb_to_lin(SPECIES_PALETTES[kind][role]["base"])),
                 roughness=SPECIES_PALETTES[kind][role]["rough"])
            for role in SLOT_ORDER[kind]
        ]
    CREATURE_OUT.mkdir(parents=True, exist_ok=True)
    (CREATURE_OUT / "manifest.json").write_text(json.dumps(manifest_data, indent=2), encoding="utf-8")
    (CREATURE_OUT / "materials.json").write_text(json.dumps(materials_data, indent=2), encoding="utf-8")

    # Save renders to Previews & optional scratch preview_dir
    previews = render_turnaround_sheet(CREATURE_OUT / "Previews")
    if preview_dir:
        import shutil
        pdir = Path(preview_dir)
        pdir.mkdir(parents=True, exist_ok=True)
        for p in previews:
            shutil.copy2(p, pdir / Path(p).name)

    # Save editable .blend source
    for k in KINDS:
        col = bpy.data.collections["CREATURE_" + k]
        col.hide_viewport = False
        col.hide_render = False
    scene["motion_notes"] = "30 fps baked Actions. Walk/Run are in place. Burrow/Emerge contain vertical root displacement."
    scene["gameplay_notes"] = "Animation contacts do not apply damage; server gameplay remains authoritative."
    target = CREATURE_OUT / "MoonCreaturesV3.blend"
    with ctx_override(scene):
        bpy.ops.wm.save_as_mainfile(filepath=str(target), compress=True)

    return dict(built=built, motion=baked_motion, validations=validations, exports=exports, previews=previews, blend=str(target))
