"""Redesigned stylized low-poly Moon V3 nests (Blender MCP).

Rebuilds all three live Moon nest families with cohesive organic low-poly forms,
clean silhouette readability, and Cycles-baked stylized BaseColor/Roughness/Normal maps:
  1. Spire Colony Towers: SM_SpireColony_0..2 (SpireWorker & SpireSoldier)
  2. MirrorSkimmer Burrows & Collapsed Rubble: SM_MS3_SafeSlopingRefuge_0..3 & SM_MS3_EntranceRubble_0..3
  3. Riftlip Fissure Nests: SM_MS3_RiftRim_0..3

Preserves every UE gameplay coordinate contract:
  - SpireColony heights ~3.8-4.4m & 3 foot entrances at 15, 105, 225 deg (radius ~0.91m)
  - SafeSlopingRefuge / EntranceRubble entrance facing -X (interact -55,0,23; emerge -48,0,0; exit -155,0,0 cm)
  - RiftRim walkable cleft (~2.6-3.2m along X, height < 9cm) compatible with bConformToSurface
"""
import bpy
import bmesh
import json
import math
import random
from pathlib import Path
from mathutils import Vector, Matrix, Euler

ROOT = Path("D:/projects/space")
SPIRE_OUT = ROOT / "SourceArt/EarthSystem/Moon/SpireColony"
EARTHEN_OUT = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/EarthenEntrances"
SURFACE_FBX = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/FBX"
TEX_OUT = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/Textures"
SCENE = "JTS_MoonNests_Redesign"


def srgb_to_lin(hex_color):
    h = hex_color.lstrip("#")
    vals = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in vals)


def ctx_override(scene, active=None, selected=None):
    win = bpy.context.window_manager.windows[0]
    win.scene = scene
    vl = scene.view_layers[0]
    if selected is not None:
        vl.update()
        for o in vl.objects:
            if o is not None:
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


def ensure_scene():
    sc = bpy.data.scenes.get(SCENE)
    if sc is None:
        if len(bpy.data.scenes) == 1 and len(bpy.data.scenes[0].objects) == 0:
            sc = bpy.data.scenes[0]
            sc.name = SCENE
        else:
            sc = bpy.data.scenes.new(SCENE)
    if bpy.context.window_manager.windows:
        bpy.context.window_manager.windows[0].scene = sc
    sc.unit_settings.system = "METRIC"
    sc.unit_settings.scale_length = 1.0
    return sc


def make_stylized_mat(name, base_hex, dark_hex, rim_hex, rough=0.78, bump=0.14, strata=0.0, ao_dist=0.55):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    c_base = srgb_to_lin(base_hex)
    c_dark = srgb_to_lin(dark_hex)
    c_rim = srgb_to_lin(rim_hex)
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()

    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = 0.0

    texcoord = nodes.new("ShaderNodeTexCoord")
    sep_obj = nodes.new("ShaderNodeSeparateXYZ")
    links.new(texcoord.outputs["Object"], sep_obj.inputs["Vector"])

    # Soft organic noise + optional horizontal ceramic daubing strata
    mapping = nodes.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (1.6, 1.6, 3.2 if strata > 0 else 1.8)
    links.new(texcoord.outputs["Object"], mapping.inputs["Vector"])

    n_macro = nodes.new("ShaderNodeTexNoise")
    n_macro.inputs["Scale"].default_value = 1.8
    n_macro.inputs["Detail"].default_value = 3.0
    n_macro.inputs["Roughness"].default_value = 0.55
    links.new(mapping.outputs["Vector"], n_macro.inputs["Vector"])

    n_fine = nodes.new("ShaderNodeTexNoise")
    n_fine.inputs["Scale"].default_value = 7.5
    n_fine.inputs["Detail"].default_value = 3.0
    n_fine.inputs["Roughness"].default_value = 0.50
    links.new(mapping.outputs["Vector"], n_fine.inputs["Vector"])

    if strata > 0.0:
        wave = nodes.new("ShaderNodeTexWave")
        wave.wave_type = "BANDS"
        wave.bands_direction = "Z"
        wave.wave_profile = "SIN"
        wave.inputs["Scale"].default_value = 1.6
        wave.inputs["Distortion"].default_value = 2.6
        wave.inputs["Detail"].default_value = 2.0
        links.new(texcoord.outputs["Object"], wave.inputs["Vector"])
        f_mix = nodes.new("ShaderNodeMix")
        f_mix.data_type = "FLOAT"
        f_mix.inputs["Factor"].default_value = strata
        links.new(n_macro.outputs["Fac"], f_mix.inputs["A"])
        links.new(wave.outputs["Fac"], f_mix.inputs["B"])
        pattern_out = f_mix.outputs["Result"]
    else:
        pattern_out = n_macro.outputs["Fac"]

    # Height gradient (darker grounded foot -> warmer lighter upper body)
    z_map = nodes.new("ShaderNodeMapRange")
    z_map.inputs["From Min"].default_value = -0.05
    z_map.inputs["From Max"].default_value = 2.6 if strata > 0 else 0.55
    z_map.inputs["To Min"].default_value = 0.15
    z_map.inputs["To Max"].default_value = 0.95
    z_map.clamp = True
    links.new(sep_obj.outputs["Z"], z_map.inputs["Value"])

    # Combine pattern + height into base/dark mix
    comb = nodes.new("ShaderNodeMix")
    comb.data_type = "FLOAT"
    comb.inputs["Factor"].default_value = 0.45
    links.new(z_map.outputs["Result"], comb.inputs["A"])
    links.new(pattern_out, comb.inputs["B"])

    mix_col = nodes.new("ShaderNodeMix")
    mix_col.data_type = "RGBA"
    mix_col.inputs["A"].default_value = (*c_dark, 1.0)
    mix_col.inputs["B"].default_value = (*c_base, 1.0)
    links.new(comb.outputs["Result"], mix_col.inputs["Factor"])

    # Ambient occlusion crevices
    ao = nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = ao_dist
    ao_pow = nodes.new("ShaderNodeMath")
    ao_pow.operation = "POWER"
    ao_pow.inputs[1].default_value = 1.7
    links.new(ao.outputs["AO"], ao_pow.inputs[0])

    mix_ao = nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.inputs["A"].default_value = (*(v * 0.36 for v in c_dark), 1.0)
    links.new(mix_col.outputs["Result"], mix_ao.inputs["B"])
    links.new(ao_pow.outputs["Value"], mix_ao.inputs["Factor"])

    # Stylized convex ridge highlights
    geom = nodes.new("ShaderNodeNewGeometry")
    pt = nodes.new("ShaderNodeMapRange")
    pt.inputs["From Min"].default_value = 0.515
    pt.inputs["From Max"].default_value = 0.61
    pt.inputs["To Min"].default_value = 0.0
    pt.inputs["To Max"].default_value = 0.52
    pt.clamp = True
    links.new(geom.outputs["Pointiness"], pt.inputs["Value"])

    mix_rim = nodes.new("ShaderNodeMix")
    mix_rim.data_type = "RGBA"
    mix_rim.inputs["B"].default_value = (*c_rim, 1.0)
    links.new(mix_ao.outputs["Result"], mix_rim.inputs["A"])
    links.new(pt.outputs["Result"], mix_rim.inputs["Factor"])
    links.new(mix_rim.outputs["Result"], bsdf.inputs["Base Color"])

    # Roughness
    r_map = nodes.new("ShaderNodeMapRange")
    r_map.inputs["From Min"].default_value = 0.2
    r_map.inputs["From Max"].default_value = 0.8
    r_map.inputs["To Min"].default_value = max(0.30, rough - 0.10)
    r_map.inputs["To Max"].default_value = min(0.98, rough + 0.09)
    r_map.clamp = True
    links.new(pattern_out, r_map.inputs["Value"])
    links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])

    # Subtle stylized bump
    if bump > 0.001:
        bnode = nodes.new("ShaderNodeBump")
        bnode.inputs["Strength"].default_value = bump
        bnode.inputs["Distance"].default_value = 0.025
        links.new(n_fine.outputs["Fac"], bnode.inputs["Height"])
        links.new(bnode.outputs["Normal"], bsdf.inputs["Normal"])

    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    mat.diffuse_color = (*c_base, 1.0)
    return mat


def make_void_mat(name, color=(0.008, 0.010, 0.014)):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.98
    bsdf.inputs["Specular IOR Level"].default_value = 0.05
    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    mat.diffuse_color = (*color, 1.0)
    return mat


def shade_stylized(mesh, sharp_deg=44.0):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        f.smooth = True
    thresh = math.radians(sharp_deg)
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = e.calc_face_angle(0.0) < thresh
        else:
            e.smooth = True
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def loft_closed(name, rings, scene, mats, mat_fn, cap0=None, cap1=None, sharp_deg=45.0):
    seg = len(rings[0])
    n_r = len(rings)
    verts = [tuple(p) for r in rings for p in r]
    if cap0 is None:
        cap0 = tuple(sum((Vector(p) for p in rings[0]), Vector()) / seg)
    if cap1 is None:
        cap1 = tuple(sum((Vector(p) for p in rings[-1]), Vector()) / seg)
    i0 = len(verts); verts.append(tuple(cap0))
    i1 = len(verts); verts.append(tuple(cap1))
    faces = []; mids = []
    for i in range(seg):
        j = (i + 1) % seg
        faces.append((i0, j, i)); mids.append(mat_fn(-1, i, seg))
    for r in range(n_r - 1):
        for i in range(seg):
            j = (i + 1) % seg
            faces.append((r * seg + i, r * seg + j, (r + 1) * seg + j, (r + 1) * seg + i))
            mids.append(mat_fn(r, i, seg))
    last = (n_r - 1) * seg
    for i in range(seg):
        j = (i + 1) % seg
        faces.append((i1, last + i, last + j)); mids.append(mat_fn(n_r, i, seg))
    m = bpy.data.meshes.new(name)
    m.from_pydata(verts, [], faces); m.update()
    for mt in mats: m.materials.append(mt)
    for poly, mi in zip(m.polygons, mids): poly.material_index = mi
    shade_stylized(m, sharp_deg)
    obj = bpy.data.objects.new(name, m)
    scene.collection.objects.link(obj)
    return obj


def make_rock_clump(name, center, radii, rot, seed, scene, mats, mat_idx=0, sharp_deg=34.0):
    """Stylized low-poly faceted-organic lunar mineral/ceramic block."""
    rng = random.Random(seed)
    c = Vector(center)
    rx, ry, rz = radii
    rmat = Euler(rot, "XYZ").to_matrix()
    seg = 7
    rings = []
    for r_i, (zf, sf) in enumerate(((-0.85, 0.55), (-0.25, 1.0), (0.45, 0.88), (0.85, 0.45))):
        ring = []
        for k in range(seg):
            a = k * math.tau / seg + r_i * 0.18
            w = rng.uniform(0.84, 1.16)
            local = Vector((rx * sf * w * math.cos(a), ry * sf * w * math.sin(a), rz * zf))
            ring.append(c + rmat @ local)
        rings.append(ring)
    cap0 = c + rmat @ Vector((0, 0, -rz))
    cap1 = c + rmat @ Vector((0, 0, rz * 1.02))
    return loft_closed(name, rings, scene, mats, lambda r, i, n: mat_idx, cap0, cap1, sharp_deg=sharp_deg)


def join_triangulate_uv(scene, parts, final_name, uv_margin=0.015):
    with ctx_override(scene, active=parts[0], selected=parts):
        bpy.ops.object.join()
    obj = parts[0]
    obj.name = final_name
    obj.data.name = final_name + "_Mesh"
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()
    if not obj.data.uv_layers:
        obj.data.uv_layers.new(name="UVMap")
    with ctx_override(scene, active=obj, selected=[obj]):
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(56), island_margin=uv_margin, correct_aspect=True)
        bpy.ops.object.mode_set(mode="OBJECT")
    return obj


def bake_obj_textures(scene, obj, tex_prefix, tex_size=1024, samples=16):
    """Cycles-bake stylized BaseColor, Roughness, and Normal maps for one nest mesh (or template)."""
    TEX_OUT.mkdir(parents=True, exist_ok=True)
    # Hide all other meshes during bake so AO only self-occludes!
    hidden = []
    for o in scene.objects:
        if o != obj and o.type == "MESH" and not o.hide_render:
            o.hide_render = True
            hidden.append(o)
    obj.hide_render = False

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.render.bake.margin = 10
    scene.render.bake.use_clear = True

    images = {}
    for suffix, cs in (("BaseColor", "sRGB"), ("Roughness", "Non-Color"), ("Normal", "Non-Color")):
        iname = f"{tex_prefix}_{suffix}"
        im = bpy.data.images.get(iname)
        if im: bpy.data.images.remove(im)
        im = bpy.data.images.new(iname, width=tex_size, height=tex_size, alpha=False)
        im.colorspace_settings.name = cs
        images[suffix] = im

    targets = []
    for mat in obj.data.materials:
        nodes = mat.node_tree.nodes
        t = nodes.new("ShaderNodeTexImage")
        t.name = "__BAKE__"
        nodes.active = t
        targets.append((mat, t))

    with ctx_override(scene, active=obj, selected=[obj]):
        scene.render.bake.use_pass_direct = False
        scene.render.bake.use_pass_indirect = False
        scene.render.bake.use_pass_color = True
        for mat, t in targets:
            t.image = images["BaseColor"]; mat.node_tree.nodes.active = t
        bpy.ops.object.bake(type="DIFFUSE")
        images["BaseColor"].filepath_raw = str(TEX_OUT / f"{tex_prefix}_BaseColor.png")
        images["BaseColor"].file_format = "PNG"; images["BaseColor"].save()

        scene.cycles.samples = max(4, samples // 2)
        for mat, t in targets:
            t.image = images["Roughness"]; mat.node_tree.nodes.active = t
        bpy.ops.object.bake(type="ROUGHNESS")
        images["Roughness"].filepath_raw = str(TEX_OUT / f"{tex_prefix}_Roughness.png")
        images["Roughness"].file_format = "PNG"; images["Roughness"].save()

        scene.cycles.samples = 4
        for mat, t in targets:
            t.image = images["Normal"]; mat.node_tree.nodes.active = t
        bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT")
        images["Normal"].filepath_raw = str(TEX_OUT / f"{tex_prefix}_Normal.png")
        images["Normal"].file_format = "PNG"; images["Normal"].save()

    # Clean up temporary bake nodes
    for mat, t in targets:
        mat.node_tree.nodes.remove(t)
    for o in hidden:
        o.hide_render = False
    return {k: im.filepath_raw for k, im in images.items()}


def apply_baked_preview_mats(obj, tex_prefix):
    """Point object materials to its baked maps for faithful Blender preview & FBX consistency."""
    bc = bpy.data.images.get(f"{tex_prefix}_BaseColor")
    rg = bpy.data.images.get(f"{tex_prefix}_Roughness")
    nm = bpy.data.images.get(f"{tex_prefix}_Normal")
    for idx, mat in enumerate(list(obj.data.materials)):
        if any(k in mat.name for k in ("Interior", "Shadow", "Void")):
            continue
        nodes = mat.node_tree.nodes; links = mat.node_tree.links
        nodes.clear()
        out = nodes.new("ShaderNodeOutputMaterial")
        bsdf = nodes.new("ShaderNodeBsdfPrincipled")
        t_bc = nodes.new("ShaderNodeTexImage"); t_bc.image = bc
        t_rg = nodes.new("ShaderNodeTexImage"); t_rg.image = rg
        t_nm = nodes.new("ShaderNodeTexImage"); t_nm.image = nm
        nmap = nodes.new("ShaderNodeNormalMap"); nmap.inputs["Strength"].default_value = 0.65
        links.new(t_bc.outputs["Color"], bsdf.inputs["Base Color"])
        links.new(t_rg.outputs["Color"], bsdf.inputs["Roughness"])
        links.new(t_nm.outputs["Color"], nmap.inputs["Color"])
        links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
        links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])


# ============================================================================
# 1. SPIRE COLONY TOWERS (SM_SpireColony_0..2)
# Sculpted organic bio-ceramic termite-hearth spires with flowing buttress fins,
# proud scalloped troweled rain-cap shelves, sealed bulbous crowns, and bold
# hooded foot portals at exact 15/105/225 deg angles!
# ============================================================================
def build_spire_colony_variant(scene, variant):
    rng = random.Random(2700 + variant * 13)
    name = f"SM_SpireColony_{variant}"

    # Rich warm kiln-ceramic & bone-ivory palette echoing SpireWorker & SpireSoldier!
    m_shell = make_stylized_mat(f"M_SpireColony_{variant}_Shell", "#B89E7A", "#5F4C36", "#E3D2B6", rough=0.76, bump=0.16, strata=0.62, ao_dist=1.05)
    m_ridge = make_stylized_mat(f"M_SpireColony_{variant}_Ridge", "#DFD2BA", "#87745B", "#F8F0E0", rough=0.62, bump=0.11, strata=0.35, ao_dist=0.85)
    m_void  = make_void_mat(f"M_SpireColony_{variant}_Interior", (0.004, 0.005, 0.008))
    mats = [m_shell, m_ridge, m_void]

    parts = []

    # A. Organic sculpted buttressed foundation apron uniting main & satellite towers seamlessly into Moon terrain
    apron_seg = 24
    apron_rings = []
    for rz_i, (r_scale, z_val) in enumerate(((1.92, -0.22), (1.72, -0.02), (1.36, 0.16), (0.90, 0.32))):
        ring = []
        for k in range(apron_seg):
            a = k * math.tau / apron_seg
            lobe = 1.0 + 0.18 * math.cos(3 * a + variant * 0.9) + 0.09 * math.sin(5 * a - variant)
            r = r_scale * lobe
            ring.append((r * math.cos(a), r * math.sin(a), z_val + 0.03 * math.sin(4 * a + rz_i)))
        apron_rings.append(ring)
    parts.append(loft_closed(f"{name}_apron", apron_rings, scene, mats,
                             lambda r, i, n: 0, cap0=(0, 0, -0.24), cap1=(0, 0, 0.34), sharp_deg=44.0))

    # B. Main sealed ceramic spire + 3 asymmetric organic satellite spires
    main_h = (4.00, 4.24, 3.84)[variant]
    spires = [
        ( 0.00,  0.00, main_h, 0.78, 20, 6, True),
        (-1.24 + rng.uniform(-0.06, 0.06),  0.44 + rng.uniform(-0.06, 0.06), 1.98 * rng.uniform(0.94, 1.06), 0.43, 14, 4, False),
        ( 0.96 + rng.uniform(-0.06, 0.06),  1.06 + rng.uniform(-0.06, 0.06), 2.52 * rng.uniform(0.94, 1.06), 0.46, 14, 5, False),
        ( 0.64 + rng.uniform(-0.06, 0.06), -1.16 + rng.uniform(-0.06, 0.06), 1.38 * rng.uniform(0.94, 1.06), 0.36, 12, 4, False),
    ]

    for s_idx, (cx, cy, h, rad, seg, n_ribs, is_main) in enumerate(spires):
        lean = Vector((rng.uniform(-0.05, 0.05), rng.uniform(-0.05, 0.05), 0))
        if not is_main:
            dir_out = Vector((cx, cy, 0)).normalized()
            lean = dir_out * rng.uniform(-0.06, 0.08) + Vector((-dir_out.y, dir_out.x, 0)) * rng.uniform(-0.04, 0.04)
        phase = variant * 1.1 + s_idx * 1.7
        # Organic hourglass/hearth-dome profile with strong fluted buttress ribs!
        levels = [
            (-0.18, 1.18, 0.24),
            ( 0.02, 1.08, 0.26),
            ( 0.14, 0.96, 0.24),
            ( 0.28, 0.88, 0.21),
            ( 0.44, 0.80, 0.18),
            ( 0.58, 0.78, 0.17),
            ( 0.72, 0.70, 0.15),
            ( 0.84, 0.58, 0.12),
            ( 0.92, 0.44, 0.08),
            ( 0.97, 0.28, 0.04),
            ( 1.00, 0.14, 0.02),
        ]
        rings = []
        for lv_i, (u, r_fac, rib_amp) in enumerate(levels):
            z = u * h if u >= 0 else u
            terrace = 1.0 + (0.055 * math.sin(lv_i * 2.1 + s_idx) if 1 <= lv_i <= 8 else 0.0)
            u_pos = max(0.0, u)
            sway_x = lean.x * (u_pos ** 1.35) * h + 0.045 * math.sin(u_pos * math.pi * 1.5 + phase) * rad
            sway_y = lean.y * (u_pos ** 1.35) * h + 0.045 * math.cos(u_pos * math.pi * 1.3 + phase) * rad
            ring = []
            for k in range(seg):
                a = k * math.tau / seg
                rib_a = a * n_ribs + u_pos * 1.15 + phase
                rib = 1.0 + rib_amp * (0.5 + 0.5 * math.cos(rib_a)) ** 2.4
                asym = 1.0 + 0.07 * math.cos(2 * a + phase)
                rr = rad * r_fac * terrace * rib * asym
                ring.append((cx + sway_x + rr * math.cos(a), cy + sway_y + rr * math.sin(a), z))
            rings.append(ring)

        top_center = (cx + lean.x * h, cy + lean.y * h, h * 1.018)
        bot_center = (cx, cy, -0.20)
        parts.append(loft_closed(f"{name}_spire_{s_idx}", rings, scene, mats,
                                 lambda r_i, s_i, s_n: 1 if r_i >= 7 else 0,
                                 cap0=bot_center, cap1=top_center, sharp_deg=38.0))

        # Thick, sloping organic bio-ceramic shoulder-cuffs & fluted buttress ribs (termite-hearth cathedral, NOT thin discs!)
        if is_main:
            for c_i, (u_c, r_outer, th_c) in enumerate(((0.26, 0.90, 0.42), (0.54, 0.78, 0.36), (0.76, 0.63, 0.28))):
                zc = u_c * h
                sx = lean.x * (u_c ** 1.35) * h + 0.045 * math.sin(u_c * math.pi * 1.5 + phase) * rad
                sy = lean.y * (u_c ** 1.35) * h + 0.045 * math.cos(u_c * math.pi * 1.3 + phase) * rad
                c_seg = 16
                c_rings = []
                # Sloping tear-drop / mud-daubing bolster profile: tucked at top, thick rounded overhang at bottom-mid!
                for du, rf in ((-0.55, 0.76), (-0.18, 1.00), (0.14, 0.96), (0.58, 0.70)):
                    ring = []
                    for k in range(c_seg):
                        a = k * math.tau / c_seg + c_i * 0.52
                        scallop = 1.0 + 0.14 * (0.5 + 0.5 * math.cos(6 * a + c_i)) ** 1.8 + 0.05 * math.sin(3 * a + variant)
                        rr = r_outer * rf * scallop
                        dz = th_c * du + 0.07 * math.sin(3 * a + variant + c_i)
                        ring.append((cx + sx + rr * math.cos(a), cy + sy + rr * math.sin(a), zc + dz))
                    c_rings.append(ring)
                parts.append(loft_closed(f"{name}_collar_{c_i}", c_rings, scene, mats,
                                         lambda r, i, n: 1 if r >= 1 else 0, sharp_deg=44.0))

            # 4 sweeping vertical organic clay buttress fins rooting the main spire into the lunar ground!
            for f_i in range(4):
                fa = math.radians(52 + f_i * 92 + variant * 15)
                f_dir = Vector((math.cos(fa), math.sin(fa), 0))
                f_side = Vector((-f_dir.y, f_dir.x, 0))
                f_rings = []
                for fu, f_reach, f_w in ((0.0, 1.24, 0.20), (0.14, 1.06, 0.18), (0.34, 0.84, 0.14), (0.58, 0.62, 0.10), (0.76, 0.44, 0.06)):
                    fz = -0.10 + fu * h * 0.82
                    ring = []
                    for k in range(8):
                        a = k * math.tau / 8
                        ca, sa = math.cos(a), math.sin(a)
                        rad_r = f_reach * (0.45 + 0.55 * max(0.0, ca))
                        ring.append(f_dir * rad_r + f_side * (f_w * sa) + Vector((0, 0, fz)))
                    f_rings.append(ring)
                parts.append(loft_closed(f"{name}_buttress_{f_i}", f_rings, scene, mats,
                                         lambda r, i, n: 0, sharp_deg=42.0))

    # C. THREE BOLD SCULPTED HOODED FOOT PORTALS at exact gameplay angles (15, 105, 225 deg)!
    # Protruding cleanly BEYOND the flared tower base (d=0.68 -> 1.24m) with crisp bone-ivory eyebrow arches
    # and unmistakably deep recessed shadow openings!
    pores = []
    for p_idx, deg in enumerate((15, 105, 225)):
        ang = math.radians(deg)
        out_dir = Vector((math.cos(ang), math.sin(ang), 0))
        side_dir = Vector((-out_dir.y, out_dir.x, 0))
        # Exact gameplay emergence offset (FBX reflects Y when importing to UE!)
        pores.append([out_dir.x * 91.0, -out_dir.y * 91.0, 0.0])

        # Thick C-arch vestibule hood curving over the portal mouth (built as a true hollow archway loft!)
        arch_steps = 11  # along arch angle 0..pi
        sec_pts = [
            # (d_offset, r_thick_offset, z_offset) forming closed tube cross-section of the arch ring
            (0.68,  0.14,  0.00),
            (0.98,  0.18,  0.02),
            (1.22,  0.13,  0.00),
            (1.25,  0.00, -0.02),
            (1.12, -0.04, -0.02),
            (0.72, -0.02,  0.00),
        ]
        # Build archway ribs sweeping from right ground foot (0) -> over brow peak (pi/2) -> left ground foot (pi)
        arch_w = 0.34
        arch_h = 0.42
        a_rings = []
        for s_i in range(arch_steps):
            u = s_i / (arch_steps - 1)
            th = -0.10 + (math.pi + 0.20) * u
            ct, st = math.cos(th), math.sin(th)
            # Local arch centerline point & outward radial normal in (side_dir, +Z) plane
            rad_dir = side_dir * ct + Vector((0, 0, st))
            base_pt = side_dir * (arch_w * ct) + Vector((0, 0, max(-0.08, arch_h * st)))
            brow_fwd = 0.10 * max(0.0, st) ** 1.3
            ring = []
            for dd, ro, zo in sec_pts:
                pt = out_dir * (dd + brow_fwd) + base_pt + rad_dir * ro + Vector((0, 0, zo))
                ring.append(pt)
            a_rings.append(ring)
        parts.append(loft_closed(f"{name}_hood_{p_idx}", a_rings, scene, mats,
                                 lambda r, i, n: 1, sharp_deg=38.0))

        # Deep recessed dark shadow portal cleanly filling the inner opening of the arch (d=0.72 -> 1.12m)
        in_rings = []
        for d, hw, hh in ((0.70, 0.28, 0.34), (1.06, 0.27, 0.32), (1.13, 0.23, 0.26)):
            ring = []
            for k in range(12):
                a = k * math.tau / 12
                ca, sa = math.cos(a), math.sin(a)
                z = max(-0.04, hh * sa) if sa >= 0 else -0.04
                pt = out_dir * d + side_dir * (hw * ca) + Vector((0, 0, z))
                ring.append(pt)
            in_rings.append(ring)
        parts.append(loft_closed(f"{name}_portal_{p_idx}", in_rings, scene, mats,
                                 lambda r, i, n: 2, sharp_deg=60.0))

    # D. 5 crisp organic sculpted hive-ceramic nodules & mini-buttress mounds clustered around tower base
    for n_i in range(5):
        na = math.radians(58 + n_i * 72 + variant * 23)
        nr = rng.uniform(1.24, 1.62)
        parts.append(make_rock_clump(
            f"{name}_nodule_{n_i}",
            (nr * math.cos(na), nr * math.sin(na), 0.13),
            (rng.uniform(0.22, 0.36), rng.uniform(0.18, 0.30), rng.uniform(0.16, 0.26)),
            (rng.uniform(-0.18, 0.18), rng.uniform(-0.18, 0.18), na),
            3300 + variant * 17 + n_i, scene, mats, mat_idx=n_i % 2, sharp_deg=36.0
        ))

    obj = join_triangulate_uv(scene, parts, name, uv_margin=0.014)
    tex = bake_obj_textures(scene, obj, f"T_SpireColony_{variant}", tex_size=1024, samples=16)
    apply_baked_preview_mats(obj, f"T_SpireColony_{variant}")

    SPIRE_OUT.mkdir(parents=True, exist_ok=True)
    fbx_path = SPIRE_OUT / f"{name}.fbx"
    with ctx_override(scene, active=obj, selected=[obj]):
        bpy.ops.export_scene.fbx(
            filepath=str(fbx_path), use_selection=True, object_types={"MESH"},
            axis_forward="-Y", axis_up="Z", global_scale=1.0,
            apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
            use_mesh_modifiers=True, mesh_smooth_type="EDGE", bake_anim=False,
        )
    return dict(
        name=name, triangles=len(obj.data.polygons),
        height_cm=round(max(v.co.z for v in obj.data.vertices) * 100.0, 2),
        entrances_cm=pores, fbx=str(fbx_path), textures=tex,
    )


# ============================================================================
# 2. MIRROR SKIMMER BURROWS (SM_MS3_SafeSlopingRefuge_0..3 & SM_MS3_EntranceRubble_0..3)
# Organic low-poly lunar-slate mound (NO square slab, ZERO jagged material seams!) with
# a graceful sculpted pearl-celadon horseshoe arch hood + burnished gliding apron plate,
# and an unmistakable boulder-sealed collapsed rubble state!
# ============================================================================
def build_mirror_burrow_variant(scene, variant, collapsed=False):
    rng = random.Random(5100 + variant * 31)
    prefix = "SM_MS3_EntranceRubble_" if collapsed else "SM_MS3_SafeSlopingRefuge_"
    name = prefix + str(variant)

    # Cohesive lunar blue-slate regolith + pale pearl-celadon mineral hood (echoing MirrorSkimmer!) + deep shadow
    tag = f"{'Rubble' if collapsed else 'Open'}_{variant}"
    m_soil = make_stylized_mat(f"M_MoonBurrow_{tag}_Regolith", "#8F97A5", "#515866", "#BCC3CF", rough=0.88, bump=0.14, strata=0.18, ao_dist=0.55)
    m_rim  = make_stylized_mat(f"M_MoonBurrow_{tag}_PearlLip", "#C8D7D8", "#6C838B", "#ECF5F5", rough=0.40, bump=0.06, strata=0.0, ao_dist=0.42)
    m_void = make_void_mat(f"M_MoonBurrow_{tag}_Shadow", (0.004, 0.006, 0.010))
    mats = [m_soil, m_rim, m_void]

    parts = []
    sx = (1.16, 1.24, 1.12, 1.22)[variant]
    sy = (0.98, 0.94, 1.06, 1.00)[variant]
    mh = (0.64, 0.60, 0.68, 0.62)[variant] * (0.76 if collapsed else 1.0)
    yaw_wobble = (0.06, -0.07, 0.08, -0.05)[variant]

    # A. Clean organic lunar-slate mound (pure Regolith material on entire dome — ZERO jagged mid-surface patches!)
    seg = 24
    r_steps = (0.14, 0.36, 0.62, 0.86, 1.06, 1.22)
    m_rings = []
    for r_i, rf in enumerate(r_steps):
        ring = []
        for k in range(seg):
            a = k * math.tau / seg
            ca, sa = math.cos(a), math.sin(a)
            wob = 1.0 + 0.09 * math.sin(3 * a + variant * 1.4) + 0.05 * math.cos(5 * a - variant)
            x = 0.24 + sx * rf * ca * wob
            y = yaw_wobble * rf + sy * rf * sa * wob

            t = max(0.0, 1.0 - (rf / 1.15) ** 1.75)
            z = -0.09 + (mh + 0.09) * (t ** 1.18)
            z += 0.025 * math.sin(4 * a + r_i * 0.9 + variant) * t

            # Carve open front gliding chute toward -X when NOT collapsed
            if not collapsed and x < -0.18:
                chute_w = 0.48 + max(0.0, (-x - 0.35) * 0.32)
                in_chute = math.exp(-((abs(y) / chute_w) ** 2.4))
                front_blend = max(0.0, min(1.0, (-x - 0.16) / 0.44))
                z = z * (1.0 - 0.94 * in_chute * front_blend) + 0.008 * in_chute * front_blend
            if r_i == len(r_steps) - 1:
                z = -0.10
            elif r_i == len(r_steps) - 2:
                z = min(z, 0.025)
            ring.append((x, y, z))
        m_rings.append(ring)

    cap_top = (0.26, yaw_wobble * 0.2, mh + 0.02)
    cap_bot = (0.20, 0.0, -0.12)
    m_rings_rev = list(reversed(m_rings))
    parts.append(loft_closed(f"{name}_mound", m_rings_rev, scene, mats,
                             lambda r, i, n: 0, cap0=cap_bot, cap1=cap_top, sharp_deg=44.0))

    if not collapsed:
        # B. Graceful sculpted curved horseshoe pearl-celadon arch hood (true smooth curved archway loft!)
        # Sweeps from right cheek -> overarching brow lip -> left cheek, framing the -X burrow mouth cleanly!
        arch_steps = 13
        sec_pts = [
            # (x_local, rad_offset, z_extra)
            (-0.74,  0.00,  0.00),
            (-0.68,  0.11,  0.02),
            (-0.44,  0.15,  0.03),
            (-0.14,  0.12,  0.00),
            (-0.08, -0.02, -0.02),
            (-0.56, -0.03, -0.01),
        ]
        arch_w = 0.44
        arch_h = 0.38
        h_rings = []
        for s_i in range(arch_steps):
            u = s_i / (arch_steps - 1)
            th = -0.08 + (math.pi + 0.16) * u
            ct, st = math.cos(th), math.sin(th)
            rad_dir = Vector((0.0, ct, st))
            base_pt = Vector((0.0, arch_w * ct, max(-0.06, arch_h * st)))
            # Smooth overhanging visor projecting slightly forward toward -X at the crown!
            visor_x = -0.10 * max(0.0, st) ** 1.2
            ring = []
            for lx, ro, zo in sec_pts:
                pt = Vector((lx + visor_x, 0.0, 0.0)) + base_pt + rad_dir * ro + Vector((0.0, 0.0, zo))
                ring.append(pt)
            h_rings.append(ring)
        parts.append(loft_closed(f"{name}_pearl_hood", h_rings, scene, mats,
                                 lambda r, i, n: 1, sharp_deg=42.0))

        # Secondary outer lunar-rock eyebrow collar hugging behind the pearl hood for layered organic depth!
        c_rings = []
        for s_i in range(arch_steps):
            u = s_i / (arch_steps - 1)
            th = -0.06 + (math.pi + 0.12) * u
            ct, st = math.cos(th), math.sin(th)
            rad_dir = Vector((0.0, ct, st))
            base_pt = Vector((0.0, (arch_w + 0.10) * ct, max(-0.06, (arch_h + 0.08) * st)))
            ring = []
            for lx, ro in ((-0.46, 0.00), (-0.42, 0.12), (-0.16, 0.14), (0.12, 0.08), (0.06, -0.03), (-0.36, -0.03)):
                ring.append(Vector((lx, 0.0, 0.0)) + base_pt + rad_dir * ro)
            c_rings.append(ring)
        parts.append(loft_closed(f"{name}_rock_brow", c_rings, scene, mats,
                                 lambda r, i, n: 0, sharp_deg=42.0))

        # C. Deep recessed dark arched burrow tunnel mouth (unmistakably readable from gameplay camera!)
        tun_seg = 14
        tun_stations = [
            (-0.62, 0.00, 0.01, 0.41, 0.34),
            (-0.24, 0.02, 0.01, 0.38, 0.30),
            ( 0.18, 0.06, 0.00, 0.30, 0.22),
            ( 0.50, 0.10, 0.00, 0.16, 0.12),
        ]
        t_rings = []
        for tx, ty, tz, ry, rz in tun_stations:
            ring = []
            for k in range(tun_seg):
                a = k * math.tau / tun_seg
                ca, sa = math.cos(a), math.sin(a)
                z = tz + (rz * sa if sa >= 0 else 0.02 * sa)
                ring.append((tx, ty + ry * ca, max(-0.03, z)))
            t_rings.append(ring)
        parts.append(loft_closed(f"{name}_void", t_rings, scene, mats,
                                 lambda r, i, n: 2, cap0=(-0.64, 0, 0.10), cap1=(0.58, 0.11, 0.05), sharp_deg=60.0))

        # D. Separate smooth burnished pearl-mineral gliding threshold pad flush at the mouth (-X)
        pad_seg = 14
        pad_rings = []
        for pr, pz in ((0.44, -0.02), (0.40, 0.016), (0.20, 0.024)):
            ring = []
            for k in range(pad_seg):
                a = k * math.tau / pad_seg
                ring.append((-0.78 + pr * 0.85 * math.cos(a), pr * 1.15 * math.sin(a), pz))
            pad_rings.append(ring)
        parts.append(loft_closed(f"{name}_glide_pad", pad_rings, scene, mats,
                                 lambda r, i, n: 1, cap0=(-0.78, 0, -0.03), cap1=(-0.78, 0, 0.026), sharp_deg=44.0))

        # E. Crisp flanking lunar-crust stones & pale mineral pebbles (leaving the -X gliding path wide open!)
        for s_i, (px, py, rx, ry, rz, mi) in enumerate((
            (-0.78,  0.58, 0.20, 0.15, 0.11, 0),
            (-0.72, -0.60, 0.22, 0.16, 0.13, 0),
            (-1.08,  0.46, 0.13, 0.10, 0.07, 1),
            (-1.02, -0.48, 0.15, 0.11, 0.08, 1),
            (-0.34,  0.78, 0.24, 0.17, 0.14, 0),
        )):
            parts.append(make_rock_clump(
                f"{name}_stone_{s_i}",
                (px + rng.uniform(-0.05, 0.05), py + rng.uniform(-0.05, 0.05), rz * 0.42),
                (rx, ry, rz),
                (rng.uniform(-0.2, 0.2), rng.uniform(-0.2, 0.2), rng.uniform(0, math.tau)),
                5400 + variant * 19 + s_i, scene, mats, mat_idx=mi, sharp_deg=34.0
            ))
    else:
        # COLLAPSED RUBBLE STATE: bold interlocked fractured lunar boulders & shattered pearl-arch slabs sealing the mouth!
        boulder_specs = [
            (-0.46,  0.02, 0.38, 0.40, 0.32, 1),
            (-0.64,  0.28, 0.28, 0.24, 0.22, 0),
            (-0.62, -0.27, 0.30, 0.26, 0.24, 0),
            (-0.24,  0.20, 0.26, 0.24, 0.28, 1),
            (-0.26, -0.22, 0.28, 0.22, 0.25, 0),
            (-0.88,  0.04, 0.24, 0.30, 0.16, 1),
            (-1.00, -0.34, 0.17, 0.15, 0.11, 0),
            (-0.96,  0.36, 0.16, 0.14, 0.10, 0),
        ]
        for b_i, (px, py, rx, ry, rz, mi) in enumerate(boulder_specs):
            parts.append(make_rock_clump(
                f"{name}_rubble_{b_i}",
                (px + rng.uniform(-0.04, 0.04), py + rng.uniform(-0.04, 0.04), rz * 0.54),
                (rx, ry, rz),
                (rng.uniform(-0.35, 0.35), rng.uniform(-0.35, 0.35), rng.uniform(0, math.tau)),
                5800 + variant * 29 + b_i, scene, mats, mat_idx=mi, sharp_deg=30.0
            ))

    obj = join_triangulate_uv(scene, parts, name, uv_margin=0.015)
    tex_tag = f"T_MoonBurrow_{'Rubble' if collapsed else 'Open'}_{variant}"
    tex = bake_obj_textures(scene, obj, tex_tag, tex_size=1024, samples=16)
    apply_baked_preview_mats(obj, tex_tag)

    EARTHEN_OUT.mkdir(parents=True, exist_ok=True)
    fbx_path = EARTHEN_OUT / f"{name}.fbx"
    with ctx_override(scene, active=obj, selected=[obj]):
        bpy.ops.export_scene.fbx(
            filepath=str(fbx_path), use_selection=True, object_types={"MESH"},
            axis_forward="-Y", axis_up="Z", global_scale=1.0,
            apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
            use_mesh_modifiers=True, mesh_smooth_type="EDGE", bake_anim=False,
        )
    return dict(
        name=name, triangles=len(obj.data.polygons),
        dims=[round(d, 3) for d in obj.dimensions], fbx=str(fbx_path), textures=tex,
    )


# ============================================================================
# 3. RIFTLIP FISSURE NESTS (SM_MS3_RiftRim_0..3)
# Organic zigzag terraced lunar rock fault with continuous warm amber-salt mineral
# crust lining the inner grazing lips (echoing Riftlip's amber LipRim!), crisp
# overlapping low fracture ledges, and flush walkable skirt (<= 8.5cm)!
# ============================================================================
def build_rift_fissure_variant(scene, variant):
    rng = random.Random(7200 + variant * 41)
    name = f"SM_MS3_RiftRim_{variant}"

    # Cohesive lunar slate-ash rock + warm Riftlip amber-ochre mineral grazing vein + deep plum-black void
    m_rock  = make_stylized_mat(f"M_MoonRift_{variant}_Regolith", "#818995", "#484F5B", "#B0B7C2", rough=0.86, bump=0.14, strata=0.15, ao_dist=0.35)
    m_crust = make_stylized_mat(f"M_MoonRift_{variant}_MineralCrust", "#CFA660", "#7D5B26", "#F2D79A", rough=0.52, bump=0.11, strata=0.0, ao_dist=0.30)
    m_void  = make_void_mat(f"M_MoonRift_{variant}_DeepVoid", (0.006, 0.004, 0.010))
    mats = [m_rock, m_crust, m_void]

    parts = []
    length = 2.65 + variant * 0.18
    n_pts = 17

    # Sharp-organic zigzag lunar fault centerline (geological fracture kinks, NOT uniform sine canoe!)
    xs = [(-0.5 + i / (n_pts - 1)) * length for i in range(n_pts)]
    cys = []
    for i in range(n_pts):
        t = i / (n_pts - 1)
        cy = (0.16 * math.sin(t * math.pi * 2.2 + variant * 1.4)
              + 0.08 * math.sin(t * math.pi * 5.2 - variant * 0.8)
              + rng.uniform(-0.025, 0.025) * math.sin(math.pi * t))
        cys.append(cy)

    verts = []
    faces = []
    mids = []
    sections = []
    for i in range(n_pts):
        t = i / (n_pts - 1)
        env = max(0.0, math.sin(math.pi * t)) ** 0.58
        # Natural pinch-and-pocket chasm width along the fault!
        pocket = 0.72 + 0.52 * (0.5 + 0.5 * math.sin(t * math.pi * 3.0 + variant * 1.1))
        gap_l = (0.12 * pocket + rng.uniform(-0.015, 0.025)) * env + 0.008
        gap_r = (0.13 * pocket + rng.uniform(-0.015, 0.025)) * env + 0.008
        sh_l = gap_l + (0.15 + 0.08 * rng.random()) * env + 0.04
        sh_r = gap_r + (0.16 + 0.08 * rng.random()) * env + 0.04
        sk_l = sh_l + (0.26 + 0.10 * rng.random()) * env + 0.08
        sk_r = sh_r + (0.26 + 0.10 * rng.random()) * env + 0.08
        h_l = 0.008 + (0.058 + 0.020 * rng.uniform(-0.7, 1.0)) * env
        h_r = 0.008 + (0.062 + 0.020 * rng.uniform(-0.7, 1.0)) * env
        lip_h_l = h_l * 0.78
        lip_h_r = h_r * 0.78

        profile = [
            (-sk_l, -0.018),
            (-sh_l,  h_l * 0.52),
            (-gap_l - 0.055 * env, h_l),
            (-gap_l, lip_h_l),
            (-gap_l * 0.76, 0.004),
            ( gap_r * 0.76, 0.004),
            ( gap_r, lip_h_r),
            ( gap_r + 0.055 * env, h_r),
            ( sh_r,  h_r * 0.52),
            ( sk_r, -0.018),
        ]
        row = []
        for py, pz in profile:
            row.append(len(verts))
            verts.append((xs[i], cys[i] + py, pz))
        sections.append(row)

    # Clean continuous material zones (ZERO blocky quad-by-quad material checkerboarding!)
    strip_mats = (0, 0, 1, 2, 2, 2, 1, 0, 0)
    for i in range(n_pts - 1):
        for j in range(9):
            a, b = sections[i][j], sections[i + 1][j]
            c, d = sections[i + 1][j + 1], sections[i][j + 1]
            faces.append((a, b, c, d))
            mids.append(strip_mats[j])

    for end_row, flip in ((sections[0], True), (sections[-1], False)):
        cx = xs[0] - 0.10 if flip else xs[-1] + 0.10
        cy_end = cys[0] if flip else cys[-1]
        tip = len(verts)
        verts.append((cx, cy_end, -0.018))
        for j in range(9):
            a, b = end_row[j], end_row[j + 1]
            faces.append((tip, b, a) if flip else (tip, a, b))
            mids.append(0)

    mesh = bpy.data.meshes.new(name + "_base")
    mesh.from_pydata(verts, [], faces); mesh.update()
    for mt in mats: mesh.materials.append(mt)
    for poly, mi in zip(mesh.polygons, mids): poly.material_index = mi
    shade_stylized(mesh, sharp_deg=34.0)
    base_obj = bpy.data.objects.new(name + "_base", mesh)
    scene.collection.objects.link(base_obj)
    parts.append(base_obj)

    # Crisp low overlapping fractured rock & warm amber mineral ledge slabs hugging BOTH fissure shoulders!
    # Gives dramatic stepped low-poly geological silhouette while staying strictly walkable (<= 8.5cm)!
    for c_i in range(12):
        idx = 2 + (c_i * (n_pts - 4)) // 12
        t = idx / (n_pts - 1)
        env = max(0.0, math.sin(math.pi * t)) ** 0.58
        side = 1 if (c_i + variant) % 2 == 0 else -1
        px = xs[idx] + rng.uniform(-0.08, 0.08)
        is_mineral = (c_i % 3 == 0)
        py = cys[idx] + side * ((0.16 if is_mineral else 0.24) * env + rng.uniform(0.03, 0.12))
        rz = rng.uniform(0.034, 0.062)
        parts.append(make_rock_clump(
            f"{name}_slab_{c_i}",
            (px, py, rz * 0.30),
            (rng.uniform(0.14, 0.26), rng.uniform(0.08, 0.14), rz),
            (rng.uniform(-0.14, 0.14), rng.uniform(-0.14, 0.14), rng.uniform(-0.45, 0.45)),
            7600 + variant * 23 + c_i, scene, mats, mat_idx=1 if is_mineral else 0, sharp_deg=30.0
        ))

    obj = join_triangulate_uv(scene, parts, name, uv_margin=0.015)
    tex_tag = f"T_MoonRift_{variant}"
    tex = bake_obj_textures(scene, obj, tex_tag, tex_size=1024, samples=16)
    apply_baked_preview_mats(obj, tex_tag)

    SURFACE_FBX.mkdir(parents=True, exist_ok=True)
    fbx_path = SURFACE_FBX / f"{name}.fbx"
    with ctx_override(scene, active=obj, selected=[obj]):
        bpy.ops.export_scene.fbx(
            filepath=str(fbx_path), use_selection=True, object_types={"MESH"},
            axis_forward="-Y", axis_up="Z", global_scale=1.0,
            apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
            use_mesh_modifiers=True, mesh_smooth_type="EDGE", bake_anim=False,
        )
    return dict(
        name=name, triangles=len(obj.data.polygons),
        dims=[round(d, 3) for d in obj.dimensions], fbx=str(fbx_path), textures=tex,
    )


def build_all_nests(preview_dir=None):
    scene = ensure_scene()
    for o in list(scene.objects):
        bpy.data.objects.remove(o, do_unlink=True)

    spires = [build_spire_colony_variant(scene, i) for i in range(3)]
    (SPIRE_OUT / "colony_layout.json").write_text(json.dumps(spires, indent=2), encoding="utf-8")

    burrows_open = [build_mirror_burrow_variant(scene, i, collapsed=False) for i in range(4)]
    burrows_rubble = [build_mirror_burrow_variant(scene, i, collapsed=True) for i in range(4)]
    rifts = [build_rift_fissure_variant(scene, i) for i in range(4)]

    # Save clean editable Blender source files
    bpy.ops.wm.save_as_mainfile(filepath=str(ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/MoonNestsRedesign.blend"), compress=True)

    previews = []
    if preview_dir:
        previews = render_nest_previews(scene, Path(preview_dir))

    return dict(spires=spires, burrows_open=burrows_open, burrows_rubble=burrows_rubble, rifts=rifts, previews=previews)


def render_nest_previews(scene, out_dir):
    out_dir.mkdir(parents=True, exist_ok=True)
    world = bpy.data.worlds.get("MoonNestPreviewWorld") or bpy.data.worlds.new("MoonNestPreviewWorld")
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = (0.14, 0.16, 0.21, 1.0)
    bg.inputs["Strength"].default_value = 0.6
    scene.world = world

    # Lunar grey preview ground
    fm = bpy.data.meshes.new("NestPreviewGround")
    fm.from_pydata([(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [], [(0, 1, 2, 3)])
    fobj = bpy.data.objects.new("STUDIO_NestGround", fm)
    scene.collection.objects.link(fobj)
    fmat = bpy.data.materials.new("M_NestPreviewGround")
    fmat.use_nodes = True
    bsdf = next(n for n in fmat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*srgb_to_lin("#B5B8BE"), 1.0)
    bsdf.inputs["Roughness"].default_value = 0.90
    fm.materials.append(fmat)

    for lname, loc, energy, size, color in (
        ("Key",  (-4.5, -5.5, 7.5), 1600, 3.5, (1.0, 0.96, 0.90)),
        ("Fill", ( 5.5, -3.5, 4.0),  550, 4.0, (0.76, 0.84, 1.0)),
        ("Rim",  ( 2.0,  6.0, 5.5),  850, 3.0, (0.88, 0.93, 1.0)),
    ):
        ld = bpy.data.lights.new("NP_" + lname, "AREA")
        ld.energy = energy; ld.shape = "DISK"; ld.size = size; ld.color = color
        lo = bpy.data.objects.new("STUDIO_NP_" + lname, ld)
        scene.collection.objects.link(lo); lo.location = loc
        lo.rotation_euler = (Vector((0, 0, 1.0)) - lo.location).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("NestCam")
    cam = bpy.data.objects.new("STUDIO_NestCam", cd)
    scene.collection.objects.link(cam); scene.camera = cam
    cd.lens = 45; cd.clip_end = 500
    scene.render.engine = "CYCLES"; scene.cycles.device = "CPU"; scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1100; scene.render.resolution_y = 760
    scene.render.image_settings.file_format = "PNG"

    shots = [
        ("redesign_nest_spire.png",  ["SM_SpireColony_0"], [(0, 0, 0)], (6.4, -3.2, 3.0), (0.0, 0.0, 1.80)),
        ("redesign_nest_burrow.png", ["SM_MS3_SafeSlopingRefuge_0", "SM_MS3_EntranceRubble_0"], [(0, -1.55, 0), (0, 1.55, 0)], (-4.2, -2.5, 2.0), (0.0, 0.0, 0.24)),
        ("redesign_nest_rift.png",   ["SM_MS3_RiftRim_0", "SM_MS3_RiftRim_1"], [(0, -0.85, 0), (0, 0.85, 0)], (0.2, -2.6, 2.2), (0.0, 0.0, 0.02)),
    ]
    files = []
    for fname, visible_names, locs, cloc, ctgt in shots:
        for o in scene.objects:
            if o.type == "MESH" and o != fobj:
                o.hide_render = o.name not in visible_names
                if o.name in visible_names:
                    o.location = locs[visible_names.index(o.name)]
        cam.location = cloc
        cam.rotation_euler = (Vector(ctgt) - Vector(cloc)).to_track_quat("-Z", "Y").to_euler()
        path = out_dir / fname
        scene.render.filepath = str(path)
        with ctx_override(scene):
            bpy.ops.render.render(write_still=True)
        files.append(str(path))
        for n in visible_names:
            bpy.data.objects[n].location = (0, 0, 0)
    return files
