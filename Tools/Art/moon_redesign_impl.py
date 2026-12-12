"""Reloadable Unreal Engine implementation for importing and wiring redesigned Moon V3 creatures and nests."""
import hashlib
import json
from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
CREATURE_SRC = ROOT / "SourceArt/EarthSystem/Moon/CreaturesV3"
SPIRE_SRC = ROOT / "SourceArt/EarthSystem/Moon/SpireColony"
EARTHEN_SRC = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/EarthenEntrances"
RIFT_SRC = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/FBX"
TEX_SRC = ROOT / "SourceArt/EarthSystem/Moon/SurfaceV3/Textures"

SPECIES_ROOT = "/Game/Space/Planets/EarthSystem/Moon/Creatures/MoonV3"
SPIRE_FOLDER = "/Game/Space/Planets/EarthSystem/Moon/Environment/MoonV3/SpireColony"
MESH_FOLDER = "/Game/Space/Planets/EarthSystem/Moon/Environment/MoonV3/Meshes"
MAT_FOLDER = "/Game/Space/Planets/EarthSystem/Moon/Environment/MoonV3/Materials"
TEX_FOLDER = "/Game/Space/Planets/EarthSystem/Moon/Environment/MoonV3/Textures"
BP_FOLDER = "/Game/Space/Planets/EarthSystem/Moon/Blueprints/EcologyV3"

LIB = unreal.MaterialEditingLibrary
EA = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

SPECIES = ("MirrorSkimmer", "Riftlip", "SpireWorker", "SpireSoldier")


def _editor_world():
    ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    assert not ed.get_game_world(), "Stop PIE before authoring assets"
    world = ed.get_editor_world()
    assert world and "L_SpaceWorld" in world.get_path_name(), f"Expected L_SpaceWorld, got {world}"
    return world


def _save(asset):
    assert asset is not None, "Cannot save None asset"
    assert EA.save_loaded_asset(asset, only_if_is_dirty=False), f"Failed to save {asset.get_path_name()}"


def _protected_snapshot():
    ed_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    by_label = {a.get_actor_label(): a for a in ed_actors}
    labels = sorted(n for n in by_label if n.startswith("Moon_Nest_") or n in ("MoonPlanet", "Moon_Corpse_SkeletonAstronaut"))
    planet_file = ROOT / "Content/ThirdParty/Environment/UltimateSpace/Meshes/Planet_3.uasset"
    return dict(
        transforms={n: str(by_label[n].get_actor_transform()).split("{rotation:", 1)[-1] for n in labels},
        moon_sha256=hashlib.sha256(planet_file.read_bytes()).hexdigest(),
    )


def _import_tasks(tasks):
    world = _editor_world()
    prev = unreal.SystemLibrary.get_console_variable_int_value("Interchange.FeatureFlags.Import.FBX")
    unreal.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        AT.import_asset_tasks(tasks)
    finally:
        unreal.SystemLibrary.execute_console_command(world, f"Interchange.FeatureFlags.Import.FBX {prev}")
    for t in tasks:
        assert t.imported_object_paths, f"Import produced no assets for {t.filename}"


def _import_texture_triplet(prefix):
    """Import <prefix>_{BaseColor,Roughness,Normal}.png with proper sRGB, compression & DX normal flip."""
    tasks = []
    for suffix in ("BaseColor", "Roughness", "Normal"):
        src = TEX_SRC / f"{prefix}_{suffix}.png"
        assert src.exists(), f"Missing texture: {src}"
        task = unreal.AssetImportTask()
        task.filename = str(src)
        task.destination_path = TEX_FOLDER
        task.destination_name = f"{prefix}_{suffix}"
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = True
        task.save = False
        tasks.append(task)
    AT.import_asset_tasks(tasks)

    bc = unreal.load_asset(f"{TEX_FOLDER}/{prefix}_BaseColor")
    rg = unreal.load_asset(f"{TEX_FOLDER}/{prefix}_Roughness")
    nm = unreal.load_asset(f"{TEX_FOLDER}/{prefix}_Normal")
    assert bc and rg and nm, f"Failed loading imported textures for {prefix}"

    bc.set_editor_property("srgb", True)
    bc.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    _save(bc)

    rg.set_editor_property("srgb", False)
    rg.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    _save(rg)

    nm.set_editor_property("srgb", False)
    nm.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    nm.set_editor_property("flip_green_channel", True)
    _save(nm)
    return bc, rg, nm


def _get_or_create_material(name):
    path = f"{MAT_FOLDER}/{name}"
    mat = unreal.load_asset(path)
    if not mat:
        mat = AT.create_asset(name, MAT_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    assert mat, f"Failed creating material {name}"
    LIB.delete_all_material_expressions(mat)
    mat.set_editor_property("two_sided", False)
    return mat


def _build_pbr_material(name, bc, rg, nm, specular=0.38, metallic=0.0, mirror_params=None, skeletal=False, instanced=False):
    """Build stylized PBR material wired to baked BaseColor/Roughness/Normal + optional MirrorSkimmer reflection."""
    mat = _get_or_create_material(name)
    if skeletal:
        mat.set_editor_property("used_with_skeletal_mesh", True)
    if instanced:
        mat.set_editor_property("used_with_instanced_static_meshes", True)

    s_bc = LIB.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, -240)
    s_bc.set_editor_property("texture", bc)
    s_bc.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    LIB.connect_material_property(s_bc, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)

    s_rg = LIB.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, 40)
    s_rg.set_editor_property("texture", rg)
    s_rg.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    LIB.connect_material_property(s_rg, "R", unreal.MaterialProperty.MP_ROUGHNESS)

    s_nm = LIB.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, 300)
    s_nm.set_editor_property("texture", nm)
    s_nm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    LIB.connect_material_property(s_nm, "RGB", unreal.MaterialProperty.MP_NORMAL)

    c_spec = LIB.create_material_expression(mat, unreal.MaterialExpressionConstant, -180, -40)
    c_spec.set_editor_property("r", specular)
    LIB.connect_material_property(c_spec, "", unreal.MaterialProperty.MP_SPECULAR)

    if mirror_params is not None:
        # Preserve exact MirrorDefenseComponent dynamic parameters (Metallic, NearbyReflection, ReflectionBlurMip, NearbyReflectionWeight)
        p_met = LIB.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -180, -140)
        p_met.set_editor_property("parameter_name", "Metallic")
        p_met.set_editor_property("default_value", mirror_params["metallic"])
        LIB.connect_material_property(p_met, "", unreal.MaterialProperty.MP_METALLIC)

        refl_cube = LIB.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameterCube, -420, 580)
        refl_cube.set_editor_property("parameter_name", "NearbyReflection")
        refl_cube.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/GrayTextureCube"))
        refl_cube.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)

        refl_vec = LIB.create_material_expression(mat, unreal.MaterialExpressionReflectionVectorWS, -680, 560)
        p_mip = LIB.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -680, 680)
        p_mip.set_editor_property("parameter_name", "ReflectionBlurMip")
        p_mip.set_editor_property("default_value", 2.3)

        assert LIB.connect_material_expressions(refl_vec, "", refl_cube, "UVs")
        assert LIB.connect_material_expressions(p_mip, "", refl_cube, "Level")

        p_w = LIB.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -420, 820)
        p_w.set_editor_property("parameter_name", "NearbyReflectionWeight")
        p_w.set_editor_property("default_value", 0.0)

        w_mul = LIB.create_material_expression(mat, unreal.MaterialExpressionMultiply, -220, 780)
        w_mul.set_editor_property("const_b", 0.65)
        assert LIB.connect_material_expressions(p_w, "", w_mul, "A")

        col_mul = LIB.create_material_expression(mat, unreal.MaterialExpressionMultiply, -60, 640)
        assert LIB.connect_material_expressions(refl_cube, "RGB", col_mul, "A")
        assert LIB.connect_material_expressions(w_mul, "", col_mul, "B")
        LIB.connect_material_property(col_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        c_met = LIB.create_material_expression(mat, unreal.MaterialExpressionConstant, -180, -140)
        c_met.set_editor_property("r", metallic)
        LIB.connect_material_property(c_met, "", unreal.MaterialProperty.MP_METALLIC)

    LIB.recompile_material(mat)
    _save(mat)
    return mat


def _build_void_material(name="M_MoonNest_Void"):
    mat = _get_or_create_material(name)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    c_col = LIB.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -240, -100)
    c_col.set_editor_property("constant", unreal.LinearColor(0.003, 0.004, 0.006, 1.0))
    LIB.connect_material_property(c_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    c_r = LIB.create_material_expression(mat, unreal.MaterialExpressionConstant, -240, 80)
    c_r.set_editor_property("r", 0.98)
    LIB.connect_material_property(c_r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    c_s = LIB.create_material_expression(mat, unreal.MaterialExpressionConstant, -240, 180)
    c_s.set_editor_property("r", 0.03)
    LIB.connect_material_property(c_s, "", unreal.MaterialProperty.MP_SPECULAR)
    LIB.recompile_material(mat)
    _save(mat)
    return mat


def _fbx_task(source, folder, name, skeletal=False, animation=False, skeleton=None):
    existing = unreal.load_asset(f"{folder}/{name}")
    if existing is not None:
        try:
            data = existing.get_editor_property("asset_import_data")
        except Exception:
            data = None
        if data is not None and isinstance(data, unreal.FbxAssetImportData):
            data.set_editor_property("convert_scene_unit", True)
            data.set_editor_property("import_uniform_scale", 1.0)
            if skeletal and not animation and isinstance(data, unreal.FbxSkeletalMeshImportData):
                data.set_editor_property("update_skeleton_reference_pose", True)
                data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            elif not skeletal and isinstance(data, unreal.FbxStaticMeshImportData):
                data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)

    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.import_as_skeletal = skeletal
    options.import_mesh = not animation
    options.import_animations = animation
    options.import_materials = False
    options.import_textures = False
    options.create_physics_asset = False
    options.mesh_type_to_import = (
        unreal.FBXImportType.FBXIT_ANIMATION if animation
        else (unreal.FBXImportType.FBXIT_SKELETAL_MESH if skeletal else unreal.FBXImportType.FBXIT_STATIC_MESH)
    )
    if skeleton is not None:
        options.skeleton = skeleton
    if not skeletal:
        options.static_mesh_import_data.convert_scene_unit = True
        options.static_mesh_import_data.combine_meshes = True
        options.static_mesh_import_data.auto_generate_collision = False
        options.static_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    else:
        options.skeletal_mesh_import_data.convert_scene_unit = True
        options.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", True)
        options.skeletal_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
        options.anim_sequence_import_data.convert_scene_unit = True

    task = unreal.AssetImportTask()
    task.filename = str(source)
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = False
    task.options = options
    return task


def _sm_tris(sm_sub, mesh):
    for fn in ("get_number_triangles", "get_number_verts"):
        if hasattr(sm_sub, fn):
            try:
                return getattr(sm_sub, fn)(mesh, 0)
            except Exception:
                pass
    return -1


def apply_creatures():
    _editor_world()
    manifest = json.loads((CREATURE_SRC / "manifest.json").read_text(encoding="utf-8"))
    by_species = {row["species"]: row for row in manifest["creatures"]}
    report = {}

    for sp in SPECIES:
        bc, rg, nm = _import_texture_triplet(f"T_{sp}")
        sf = f"{SPECIES_ROOT}/{sp}"
        sk_name = f"SK_{sp}"

        existing_sk = unreal.load_asset(f"{sf}/{sk_name}")
        existing_skel = existing_sk.skeleton if existing_sk else None

        _import_tasks([_fbx_task(CREATURE_SRC / sp / f"{sk_name}.fbx", sf, sk_name, skeletal=True, animation=False, skeleton=existing_skel)])
        sk = unreal.load_asset(f"{sf}/{sk_name}")
        assert sk and sk.skeleton, f"Failed importing {sk_name}"
        skeleton = sk.skeleton

        slots = list(sk.materials)
        assigned = []
        for slot in slots:
            sname = str(slot.material_slot_name)
            mat_name = sname.replace("M_MC_SpireSoldier_", "M_SpireSoldier_") if sp == "SpireSoldier" else sname
            role = sname.rsplit("_", 1)[-1]
            spec_val = 0.46 if role in ("Shell", "Crown", "LipRim") else 0.24
            mirror_cfg = None
            if sp == "MirrorSkimmer" and role in ("Shell", "Crown"):
                mirror_cfg = dict(metallic=0.48 if role == "Shell" else 0.68)
            mat = _build_pbr_material(mat_name, bc, rg, nm, specular=spec_val, metallic=0.0, mirror_params=mirror_cfg, skeletal=True)
            slot.material_interface = mat
            assigned.append(mat.get_name())
        sk.set_editor_property("materials", slots)

        clips = by_species[sp]["clips"]
        anim_tasks = [
            _fbx_task(CREATURE_SRC / sp / f"{c['action']}.fbx", f"{sf}/Animations", c["action"],
                      skeletal=True, animation=True, skeleton=skeleton)
            for c in clips
        ]
        _import_tasks(anim_tasks)

        _save(sk)
        _save(skeleton)
        for c in clips:
            anim = unreal.load_asset(f"{sf}/Animations/{c['action']}")
            assert anim, f"Missing imported anim {c['action']}"
            _save(anim)

        bp = unreal.load_asset(f"{BP_FOLDER}/BP_{sp}")
        assert bp, f"Missing BP_{sp}"
        cdo = unreal.get_default_object(bp.generated_class())
        mesh_comp = cdo.get_editor_property("mesh")
        mesh_comp.set_skeletal_mesh_asset(sk)
        if sp == "MirrorSkimmer":
            defense = cdo.get_editor_property("mirror_defense")
            mirror_slots = [
                i for i, slot in enumerate(sk.materials)
                if slot.material_interface and any(r in slot.material_interface.get_name() for r in ("MirrorSkimmer_Shell", "MirrorSkimmer_Crown"))
            ]
            assert mirror_slots == [1, 2], f"Unexpected MirrorSkimmer reflective slots: {mirror_slots}"
            defense.set_editor_property("reflective_material_slots", mirror_slots)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        _save(bp)

        bb = sk.get_bounds()
        report[sp] = dict(
            mesh=sk.get_path_name(),
            clips=len(clips),
            materials=assigned,
            bounds_extent=[round(bb.box_extent.x, 2), round(bb.box_extent.y, 2), round(bb.box_extent.z, 2)],
        )

    return report


def _import_or_copy_static_mesh(fbx_path, folder, name):
    """Safely update an existing StaticMesh from FBX without ever triggering a modal dialog.

    Assets originally created via GeometryScript lack FbxStaticMeshImportData, causing
    legacy FbxFactory to pop a blocking overwrite dialog. For those, import the FBX to
    a fresh temp asset, transfer its mesh/UVs/normals/material-IDs into the existing
    StaticMesh via GeometryScript (preserving all external references), and delete the temp.
    """
    existing = unreal.load_asset(f"{folder}/{name}")
    has_fbx_data = False
    if existing is not None:
        try:
            imp_data = existing.get_editor_property("asset_import_data")
            has_fbx_data = isinstance(imp_data, unreal.FbxStaticMeshImportData)
        except Exception:
            has_fbx_data = False

    if existing is None or has_fbx_data:
        _import_tasks([_fbx_task(fbx_path, folder, name, skeletal=False)])
        mesh = unreal.load_asset(f"{folder}/{name}")
        assert mesh, f"Failed loading {folder}/{name}"
        return mesh

    tmp_name = f"{name}_FbxTmp"
    tmp_path = f"{folder}/{tmp_name}"
    if EA.does_asset_exist(tmp_path):
        EA.delete_asset(tmp_path)
    _import_tasks([_fbx_task(fbx_path, folder, tmp_name, skeletal=False)])
    tmp = unreal.load_asset(tmp_path)
    assert tmp, f"Failed importing temp FBX {tmp_path}"

    dm = unreal.DynamicMesh()
    from_opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    for prop, val in (("apply_build_settings", True), ("request_tangents", True)):
        try:
            from_opts.set_editor_property(prop, val)
        except Exception:
            pass
    unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
        tmp, dm, from_opts, unreal.GeometryScriptMeshReadLOD()
    )

    to_opts = unreal.GeometryScriptCopyMeshToAssetOptions()
    for prop, val in (
        ("enable_recompute_normals", False),
        ("enable_recompute_tangents", True),
        ("replace_materials", True),
        ("new_materials", [s.material_interface for s in tmp.static_materials]),
        ("new_material_slot_names", [s.material_slot_name for s in tmp.static_materials]),
    ):
        try:
            to_opts.set_editor_property(prop, val)
        except Exception:
            pass
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(
        dm, existing, to_opts, unreal.GeometryScriptMeshWriteLOD()
    )
    # Ensure static_materials slot names match tmp exactly even if copy_opts skipped them
    existing.set_editor_property("static_materials", list(tmp.static_materials))
    EA.delete_asset(tmp_path)
    return existing


def apply_nests():
    _editor_world()
    before = _protected_snapshot()
    void_mat = _build_void_material("M_MoonNest_Void")
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    ed_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    report = dict(spires=[], burrows_open=[], burrows_rubble=[], rifts=[])

    # 1. SPIRE COLONY TOWERS (SM_SpireColony_0..2)
    layouts = json.loads((SPIRE_SRC / "colony_layout.json").read_text(encoding="utf-8"))
    spire_meshes = []
    for idx, row in enumerate(layouts):
        name = row["name"]
        bc, rg, nm = _import_texture_triplet(f"T_SpireColony_{idx}")
        m_main = _build_pbr_material(f"M_SpireColony_Baked_{idx}", bc, rg, nm, specular=0.34, instanced=True)
        mesh = _import_or_copy_static_mesh(SPIRE_SRC / f"{name}.fbx", SPIRE_FOLDER, name)
        slots = list(mesh.static_materials)
        for slot in slots:
            sname = str(slot.material_slot_name)
            slot.material_interface = void_mat if "Interior" in sname else m_main
        mesh.set_editor_property("static_materials", slots)
        mesh.get_editor_property("body_setup").set_editor_property(
            "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
        )
        _save(mesh)
        spire_meshes.append(mesh)
        bb = mesh.get_bounding_box()
        report["spires"].append(dict(
            name=name, height_cm=round(bb.max.z, 2),
            tris=_sm_tris(sm_sub, mesh),
            slots=[str(s.material_slot_name) for s in slots],
        ))

    bp_col = unreal.load_asset(f"{BP_FOLDER}/BP_MoonClosedColony")
    cdo_col = unreal.get_default_object(bp_col.generated_class())
    cdo_col.set_editor_property("closed_mesh", spire_meshes[0])
    cdo_col.get_editor_property("colony_defense").set_editor_property(
        "entrance_offsets", [unreal.Vector(*v) for v in layouts[0]["entrances_cm"]]
    )
    unreal.BlueprintEditorLibrary.compile_blueprint(bp_col)
    _save(bp_col)

    colony_actors = sorted((a for a in ed_actors if isinstance(a, unreal.JTSPlanetColonyNest)), key=lambda a: a.get_actor_label())
    for i, nest in enumerate(colony_actors):
        v = i % len(spire_meshes)
        nest.modify()
        nest.set_editor_property("closed_mesh", spire_meshes[v])
        nest.get_editor_property("nest_mesh").set_static_mesh(spire_meshes[v])
        nest.get_editor_property("colony_defense").set_editor_property(
            "entrance_offsets", [unreal.Vector(*p) for p in layouts[v]["entrances_cm"]]
        )
        top = spire_meshes[v].get_bounding_box().max.z
        if top > 10.0:
            sc = 400.0 / top
            nest.set_actor_scale3d(unreal.Vector(sc, sc, sc))

    # 2. MIRROR SKIMMER BURROWS & COLLAPSED RUBBLE (SM_MS3_SafeSlopingRefuge_0..3 & SM_MS3_EntranceRubble_0..3)
    for collapsed, prefix, key, tag in (
        (False, "SM_MS3_SafeSlopingRefuge_", "burrows_open", "Open"),
        (True,  "SM_MS3_EntranceRubble_",    "burrows_rubble", "Rubble"),
    ):
        for v in range(4):
            name = f"{prefix}{v}"
            bc, rg, nm = _import_texture_triplet(f"T_MoonBurrow_{tag}_{v}")
            m_main = _build_pbr_material(f"M_MoonBurrow_{tag}_{v}", bc, rg, nm, specular=0.36, instanced=True)
            mesh = _import_or_copy_static_mesh(EARTHEN_SRC / f"{name}.fbx", MESH_FOLDER, name)
            slots = list(mesh.static_materials)
            for slot in slots:
                sname = str(slot.material_slot_name)
                slot.material_interface = void_mat if "Shadow" in sname else m_main
            mesh.set_editor_property("static_materials", slots)
            mesh.set_editor_property("allow_cpu_access", True)
            mesh.get_editor_property("body_setup").set_editor_property(
                "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
            )
            _save(mesh)
            bb = mesh.get_bounding_box()
            report[key].append(dict(
                name=name, tris=_sm_tris(sm_sub, mesh),
                size_cm=[round(bb.max.x - bb.min.x, 1), round(bb.max.y - bb.min.y, 1), round(bb.max.z - bb.min.z, 1)],
                slots=[str(s.material_slot_name) for s in slots],
            ))

    fixed_nests = sorted((a for a in ed_actors if a.get_actor_label().startswith("Moon_Nest_")), key=lambda a: a.get_actor_label())
    assert len(fixed_nests) == 7, f"Expected 7 Moon_Nest_*, found {len(fixed_nests)}"
    for nest in fixed_nests:
        v = (int(nest.get_actor_label()[-2:]) - 1) % 4
        rmesh = unreal.load_asset(f"{MESH_FOLDER}/SM_MS3_SafeSlopingRefuge_{v}")
        bmesh_asset = unreal.load_asset(f"{MESH_FOLDER}/SM_MS3_EntranceRubble_{v}")
        nest.modify()
        nest.get_editor_property("refuge_mesh").set_static_mesh(rmesh)
        nest.get_editor_property("entrance_blocker").set_static_mesh(bmesh_asset)

    # 3. RIFTLIP FISSURE NESTS (SM_MS3_RiftRim_0..3)
    for v in range(4):
        name = f"SM_MS3_RiftRim_{v}"
        bc, rg, nm = _import_texture_triplet(f"T_MoonRift_{v}")
        m_main = _build_pbr_material(f"M_MoonRift_Baked_{v}", bc, rg, nm, specular=0.32, instanced=True)
        mesh = _import_or_copy_static_mesh(RIFT_SRC / f"{name}.fbx", MESH_FOLDER, name)
        slots = list(mesh.static_materials)
        for slot in slots:
            sname = str(slot.material_slot_name)
            slot.material_interface = void_mat if "Void" in sname else m_main
        mesh.set_editor_property("static_materials", slots)
        mesh.set_editor_property("allow_cpu_access", True)
        sm_sub.remove_collisions(mesh)
        _save(mesh)
        bb = mesh.get_bounding_box()
        report["rifts"].append(dict(
            name=name, tris=_sm_tris(sm_sub, mesh),
            size_cm=[round(bb.max.x - bb.min.x, 1), round(bb.max.y - bb.min.y, 1), round(bb.max.z - bb.min.z, 1)],
            slots=[str(s.material_slot_name) for s in slots],
        ))

    after = _protected_snapshot()
    assert after == before, f"Protected snapshot changed! before={before} after={after}"
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    report["protected_verified"] = True
    return report
