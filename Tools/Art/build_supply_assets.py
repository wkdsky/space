"""Sci-fi space supply props: Food Ration Can & Pressurized Water Canister.

Builds centimetre-scale stylized NASA-punk / Astroneer-clean meshes for Unreal
(world pickups, Earth resource pickups, held items) and renders matching
512x512 transparent RGBA HUD icons directly from the authored 3D assets.

Run headless:
    D:/Software/blender/blender.exe --background --python D:/projects/space/Tools/Art/build_supply_assets.py
"""

import json
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

ROOT = Path("D:/projects/space")
ART_DIR = ROOT / "SourceArt" / "Supplies"
ICON_DIR = ROOT / "SourceAssets" / "UI" / "Supplies"
ART_DIR.mkdir(parents=True, exist_ok=True)
ICON_DIR.mkdir(parents=True, exist_ok=True)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01


def make_material(name, color, metallic=0.1, roughness=0.42, emission=None, emission_strength=0.0):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = (*color, 1.0)
    tree = mat.node_tree
    tree.nodes.clear()
    out = tree.nodes.new("ShaderNodeOutputMaterial")
    bsdf = tree.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if emission is not None and emission_strength > 0.0:
        bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    tree.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def create_materials():
    return {
        "ceramic": make_material("M_Supply_Ceramic", (0.93, 0.95, 0.96), metallic=0.08, roughness=0.30),
        "frame": make_material("M_Supply_Frame", (0.065, 0.098, 0.135), metallic=0.62, roughness=0.40),
        "steel": make_material("M_Supply_Steel", (0.72, 0.79, 0.84), metallic=0.85, roughness=0.22),
        "grip": make_material("M_Supply_Grip", (0.03, 0.045, 0.06), metallic=0.05, roughness=0.80),
        "food_amber": make_material("M_Supply_FoodAmber", (1.0, 0.50, 0.05), metallic=0.12, roughness=0.34),
        "food_cream": make_material("M_Supply_FoodCream", (1.0, 0.95, 0.84), metallic=0.04, roughness=0.36),
        "food_glow": make_material(
            "M_Supply_FoodGlow",
            (1.0, 0.82, 0.24),
            metallic=0.04,
            roughness=0.18,
            emission=(1.0, 0.76, 0.16),
            emission_strength=3.0,
        ),
        "water_cobalt": make_material("M_Supply_WaterCobalt", (0.04, 0.52, 0.98), metallic=0.14, roughness=0.28),
        "water_accent": make_material("M_Supply_WaterAccent", (0.14, 0.84, 1.0), metallic=0.14, roughness=0.24),
        "water_glow": make_material(
            "M_Supply_WaterGlow",
            (0.10, 0.86, 1.0),
            metallic=0.04,
            roughness=0.14,
            emission=(0.08, 0.84, 1.0),
            emission_strength=3.4,
        ),
    }


class MeshBuilder:
    def __init__(self, col_name):
        self.collection = bpy.data.collections.new(col_name)
        bpy.context.scene.collection.children.link(self.collection)
        self.pieces = []

    def _finish_obj(self, obj, mat):
        for c in list(obj.users_collection):
            c.objects.unlink(obj)
        self.collection.objects.link(obj)
        obj.data.materials.append(mat)
        self.pieces.append(obj)
        return obj

    def cylinder(self, name, center, radius, depth, mat, vertices=8, rot_deg=(0, 0, 0), bevel=0.35, cap_ends=True):
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=vertices,
            radius=radius,
            depth=depth,
            end_fill_type="NGON" if cap_ends else "NOTHING",
            location=center,
            rotation=[math.radians(a) for a in rot_deg],
        )
        obj = bpy.context.object
        obj.name = name
        if bevel and bevel > 0:
            mod = obj.modifiers.new("Bevel", "BEVEL")
            mod.width = bevel
            mod.segments = 2
            mod.limit_method = "ANGLE"
            mod.angle_limit = math.radians(32)
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.modifier_apply(modifier=mod.name)
        return self._finish_obj(obj, mat)

    def cone(self, name, center, r1, r2, depth, mat, vertices=8, rot_deg=(0, 0, 0), bevel=0.25):
        bpy.ops.mesh.primitive_cone_add(
            vertices=vertices,
            radius1=r1,
            radius2=r2,
            depth=depth,
            location=center,
            rotation=[math.radians(a) for a in rot_deg],
        )
        obj = bpy.context.object
        obj.name = name
        if bevel and bevel > 0:
            mod = obj.modifiers.new("Bevel", "BEVEL")
            mod.width = bevel
            mod.segments = 2
            mod.limit_method = "ANGLE"
            mod.angle_limit = math.radians(32)
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.modifier_apply(modifier=mod.name)
        return self._finish_obj(obj, mat)

    def box(self, name, center, size, mat, rot_deg=(0, 0, 0), bevel=0.35):
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=center, rotation=[math.radians(a) for a in rot_deg])
        obj = bpy.context.object
        obj.name = name
        obj.dimensions = size
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        if bevel and bevel > 0:
            mod = obj.modifiers.new("Bevel", "BEVEL")
            mod.width = bevel
            mod.segments = 2
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.modifier_apply(modifier=mod.name)
        return self._finish_obj(obj, mat)

    def torus(self, name, center, major_r, minor_r, mat, major_seg=24, minor_seg=10, rot_deg=(0, 0, 0)):
        bpy.ops.mesh.primitive_torus_add(
            major_segments=major_seg,
            minor_segments=minor_seg,
            major_radius=major_r,
            minor_radius=minor_r,
            location=center,
            rotation=[math.radians(a) for a in rot_deg],
        )
        obj = bpy.context.object
        obj.name = name
        return self._finish_obj(obj, mat)

    def join_and_clean(self, final_name):
        bpy.ops.object.select_all(action="DESELECT")
        for o in self.pieces:
            o.select_set(True)
        bpy.context.view_layer.objects.active = self.pieces[0]
        bpy.ops.object.join()
        obj = bpy.context.object
        obj.name = final_name
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

        # Center XY and rest bottom at Z = 0 for clean placement on trays/ground
        bbox = [obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
        cx = 0.5 * (min(v.x for v in bbox) + max(v.x for v in bbox))
        cy = 0.5 * (min(v.y for v in bbox) + max(v.y for v in bbox))
        min_z = min(v.z for v in bbox)
        obj.location = Vector((-cx, -cy, -min_z))
        bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)

        # Recalculate normals & auto-UV unwrap
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(obj.data)
        bm.free()

        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.02)
        bpy.ops.object.mode_set(mode="OBJECT")

        # Keep sharp architectural/industrial shading where edges exceed 36 deg
        for poly in obj.data.polygons:
            poly.use_smooth = False

        return obj


def build_food_ration_can(mats):
    """Chunky octagonal pressurized space ration tin (Starfield / Astroneer sci-fi feel).

    Approx 16.5 cm wide x 16.5 cm deep x 18.0 cm tall.
    """
    b = MeshBuilder("FoodRation")
    rot_oct = (0, 0, 22.5)  # Flat faces aligned to +/-X and +/-Y

    # Bottom shock-ring & ceramic foot base
    b.cylinder("BaseFoot", (0, 0, 1.0), 7.4, 2.0, mats["frame"], vertices=8, rot_deg=rot_oct, bevel=0.30)
    b.cylinder("LowerCollar", (0, 0, 2.7), 7.85, 1.8, mats["ceramic"], vertices=8, rot_deg=rot_oct, bevel=0.35)

    # Recessed seam groove
    b.cylinder("LowerGroove", (0, 0, 3.8), 7.15, 0.7, mats["frame"], vertices=8, rot_deg=rot_oct, bevel=0.10)

    # Main vibrant amber-orange pressurized ration drum
    b.cylinder("MainRationDrum", (0, 0, 8.6), 7.65, 9.2, mats["food_amber"], vertices=8, rot_deg=rot_oct, bevel=0.30)

    # Upper seam groove & ceramic locking collar
    b.cylinder("UpperGroove", (0, 0, 13.4), 7.15, 0.7, mats["frame"], vertices=8, rot_deg=rot_oct, bevel=0.10)
    b.cylinder("UpperCollar", (0, 0, 14.7), 7.95, 2.1, mats["ceramic"], vertices=8, rot_deg=rot_oct, bevel=0.35)
    b.cylinder("TopRimLock", (0, 0, 16.1), 7.35, 1.1, mats["frame"], vertices=8, rot_deg=rot_oct, bevel=0.25)

    # Raised vacuum-sealed metallic lid + inner pressure recess ring
    b.cylinder("MetalLid", (0, 0, 16.7), 6.25, 0.75, mats["steel"], vertices=16, bevel=0.15)
    b.torus("LidSealRing", (0, 0, 17.05), 5.35, 0.28, mats["frame"], major_seg=24, minor_seg=8)

    # Self-heating pull-tab ring assembly on top lid (iconic ration can detail!)
    b.box("TabRivetBase", (-2.6, 0.0, 17.25), (1.8, 1.6, 0.45), mats["frame"], bevel=0.12)
    b.box("TabBridge", (-0.8, 0.0, 17.52), (2.4, 1.35, 0.30), mats["steel"], rot_deg=(0, -8, 0), bevel=0.08)
    b.torus("PullRing", (1.6, 0.0, 17.92), 1.95, 0.34, mats["steel"], major_seg=20, minor_seg=10, rot_deg=(0, -14, 0))
    # Bright amber thermal-seal indicator stud next to tab
    b.cylinder("ThermalStud", (-3.9, 0.0, 17.25), 0.72, 0.55, mats["food_glow"], vertices=12, bevel=0.10)

    # 4 heavy vertical corner bumper ribs (anti-roll + industrial sci-fi grip)
    for idx in range(4):
        ang = math.radians(45 + idx * 90)
        rx = math.cos(ang) * 7.25
        ry = math.sin(ang) * 7.25
        b.box(f"CornerRib_{idx}", (rx, ry, 8.6), (1.35, 2.0, 11.4), mats["frame"], rot_deg=(0, 0, 45 + idx * 90), bevel=0.24)
        # Small ceramic bolt studs top and bottom of each rib
        for z_bolt in (4.1, 13.1):
            bx = math.cos(ang) * 7.85
            by = math.sin(ang) * 7.85
            b.box(f"RibBolt_{idx}_{z_bolt}", (bx, by, z_bolt), (0.45, 0.85, 0.85), mats["steel"], rot_deg=(0, 0, 45 + idx * 90), bevel=0.08)

    # Front & back high-contrast nutrition label plaques + glowing freshness strip
    for sign in (1, -1):
        # Dark recessed frame plaque on +/-X flat octagonal face (face distance = 7.65 * cos(22.5 deg) ~= 7.07)
        x_face = sign * 7.12
        b.box(f"LabelBackplate_{sign}", (x_face, 0, 8.7), (0.45, 5.2, 6.2), mats["frame"], bevel=0.12)
        # Cream ration band badge
        b.box(f"LabelCream_{sign}", (x_face + sign * 0.16, 0, 9.2), (0.30, 4.4, 3.6), mats["food_cream"], bevel=0.08)
        # Bold amber nutrient chevron / ration stripe bars on cream label
        b.box(f"LabelBar1_{sign}", (x_face + sign * 0.28, 0, 10.2), (0.20, 3.1, 0.62), mats["food_amber"], bevel=0.05)
        b.box(f"LabelBar2_{sign}", (x_face + sign * 0.28, 0, 9.2), (0.20, 3.1, 0.62), mats["food_amber"], bevel=0.05)
        b.box(f"LabelBar3_{sign}", (x_face + sign * 0.28, 0, 8.2), (0.20, 2.1, 0.62), mats["food_amber"], bevel=0.05)
        # Glowing golden thermal/freshness LED status strip under badge
        b.box(f"FreshnessLED_{sign}", (x_face + sign * 0.18, 0, 6.55), (0.28, 3.8, 0.72), mats["food_glow"], bevel=0.08)

    # Side grip indents on +/-Y faces with dark rubber grip pads
    for sign in (1, -1):
        y_face = sign * 7.12
        b.box(f"SideGripPad_{sign}", (0, y_face, 8.6), (4.0, 0.45, 6.0), mats["grip"], bevel=0.12)
        for z_bar in (6.5, 8.6, 10.7):
            b.box(f"SideGripRib_{sign}_{z_bar}", (0, y_face + sign * 0.22, z_bar), (3.3, 0.30, 0.65), mats["steel"], bevel=0.06)

    return b.join_and_clean("SM_Supply_FoodRation")


def build_water_canister(mats):
    """Tall pressurized sci-fi hydration canister / tactical canteen.

    Distinct tall canteen silhouette (~14.5 cm wide x 10.5 cm deep x 23.5 cm tall)
    with side armored carry handle, angled spout nozzle + flip-lock bail, and
    glowing vertical cyan water-level window.
    """
    b = MeshBuilder("WaterCanister")

    # Lower protective ceramic/frame base boot (chamfered rounded rectangle via beveled box)
    b.box("BasePad", (0, 0, 1.0), (10.6, 8.4, 2.0), mats["frame"], bevel=0.75)
    b.box("LowerBoot", (0, 0, 2.7), (11.2, 9.0, 2.2), mats["ceramic"], bevel=0.85)

    # Main pressurized cobalt-blue hydration tank (chamfered flask body)
    b.box("TankBody", (0, 0, 9.2), (10.6, 8.4, 11.4), mats["water_cobalt"], bevel=1.25)

    # Horizontal reinforcement belt strap around waist
    b.box("WaistStrap", (0, 0, 9.2), (11.1, 8.9, 1.35), mats["frame"], bevel=0.35)
    b.box("WaistAccent", (0, 0, 9.2), (11.25, 9.05, 0.42), mats["water_accent"], bevel=0.10)

    # Upper protective ceramic shoulder armor
    b.box("UpperShoulder", (0, 0, 15.8), (11.0, 8.8, 2.6), mats["ceramic"], bevel=0.95)
    b.cone("ShoulderTaper", (0, 0, 17.9), 4.6, 3.0, 2.0, mats["frame"], vertices=8, rot_deg=(0, 0, 22.5), bevel=0.25)

    # Neck collar & pressure valve ring
    b.cylinder("NeckRing", (0, 0, 19.3), 2.75, 1.3, mats["steel"], vertices=16, bevel=0.18)
    b.cylinder("CyanSealRing", (0, 0, 20.1), 2.95, 0.55, mats["water_accent"], vertices=16, bevel=0.12)

    # Tactical flip-top spout cap + drinking nozzle (slightly offset/angled for iconic canteen look)
    b.cylinder("MainCap", (0, 0, 21.15), 2.65, 1.75, mats["frame"], vertices=12, bevel=0.28)
    b.cylinder("CapCrown", (0, 0, 22.2), 2.1, 0.55, mats["ceramic"], vertices=12, bevel=0.14)
    # Angled drink spout protruding toward -Y / +X top shoulder
    b.cylinder("SpoutNozzle", (-1.8, 0.0, 21.85), 0.95, 2.6, mats["steel"], vertices=12, rot_deg=(0, -34, 0), bevel=0.14)
    b.cylinder("SpoutTip", (-2.65, 0.0, 22.85), 1.12, 0.55, mats["water_glow"], vertices=12, rot_deg=(0, -34, 0), bevel=0.10)
    # Locking bail loop arching over cap
    b.torus("CapLockBail", (1.6, 0.0, 21.1), 1.7, 0.26, mats["steel"], major_seg=18, minor_seg=8, rot_deg=(90, 0, 0))

    # Ergonomic armored side carry handle on +X side (makes canteen silhouette 100% unmistakable!)
    b.box("HandleUpperMount", (5.9, 0, 15.1), (2.4, 2.8, 1.7), mats["frame"], bevel=0.28)
    b.box("HandleLowerMount", (5.9, 0, 3.4), (2.4, 2.8, 1.7), mats["frame"], bevel=0.28)
    b.box("HandleSpine", (7.15, 0, 9.25), (1.35, 2.35, 12.6), mats["grip"], bevel=0.35)
    # Rubber grip ribs along handle
    for z_rib in (5.8, 7.2, 8.6, 10.0, 11.4, 12.8):
        b.box(f"HandleRib_{z_rib}", (7.6, 0, z_rib), (0.55, 2.55, 0.55), mats["frame"], bevel=0.10)

    # Protective vertical sight-glass water-level window on front & back (+/-Y faces)
    for sign in (1, -1):
        y_face = sign * 4.25
        # Dark recessed bezel
        b.box(f"GaugeBezel_{sign}", (-0.5, y_face, 9.3), (3.4, 0.60, 9.6), mats["frame"], bevel=0.16)
        # Luminous cyan liquid column inside bezel (4 crisp segmented bars!)
        for idx, z_seg in enumerate((5.9, 7.9, 10.6, 12.6)):
            b.box(f"FluidSeg_{sign}_{idx}", (-0.5, y_face + sign * 0.20, z_seg), (2.15, 0.34, 1.45), mats["water_glow"], bevel=0.08)
        # Bright metallic H2O droplet chevron crest on upper shoulder
        b.box(f"ShoulderBadge_{sign}", (-0.5, sign * 4.42, 15.8), (3.8, 0.36, 1.25), mats["water_accent"], bevel=0.08)

    # Opposite (-X) side pressure-gauge dial / filtration cartridge bump
    b.cylinder("FilterPort", (-5.45, 0, 12.2), 1.45, 0.9, mats["steel"], vertices=12, rot_deg=(0, 90, 0), bevel=0.14)
    b.cylinder("FilterLED", (-5.95, 0, 12.2), 0.72, 0.35, mats["water_glow"], vertices=12, rot_deg=(0, 90, 0), bevel=0.06)

    return b.join_and_clean("SM_Supply_WaterCanister")


def export_fbx(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=str(path),
        use_selection=True,
        apply_unit_scale=True,
        bake_space_transform=False,
        axis_forward="-Y",
        axis_up="Z",
        add_leaf_bones=False,
        object_types={"MESH"},
        mesh_smooth_type="FACE",
    )


def render_hero_icon(obj, out_png, cam_loc, look_at, ortho_scale):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 64
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 4
    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Punchy"
    scene.view_settings.exposure = 0.48

    # Hide all other mesh objects
    for other in bpy.data.objects:
        if other.type == "MESH":
            other.hide_render = (other != obj)

    # World subtle ambient fill so metallic darks still read cleanly on dark HUD backgrounds
    world = bpy.data.worlds.get("IconWorld") or bpy.data.worlds.new("IconWorld")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.34, 0.40, 0.48, 1.0)
        bg.inputs["Strength"].default_value = 0.85
    scene.world = world

    # Remove old studio lights/cameras
    for o in list(bpy.data.objects):
        if o.type in {"CAMERA", "LIGHT"}:
            bpy.data.objects.remove(o, do_unlink=True)

    # Camera
    cam_data = bpy.data.cameras.new("IconCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = ortho_scale
    cam_obj = bpy.data.objects.new("IconCam", cam_data)
    scene.collection.objects.link(cam_obj)
    cam_obj.location = Vector(cam_loc)
    direction = Vector(look_at) - cam_obj.location
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj

    # 3-point bright studio rig for crisp icon contrast
    def add_area(name, loc, energy, size, color):
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = size
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = Vector(loc)
        lo.rotation_euler = (Vector(look_at) - lo.location).to_track_quat("-Z", "Y").to_euler()

    add_area("KeyLight", (38, -42, 46), 4200, 32, (1.0, 0.98, 0.94))
    add_area("FillLight", (-42, -26, 22), 1800, 36, (0.76, 0.88, 1.0))
    add_area("RimLight", (-26, 42, 34), 3200, 26, (0.95, 0.98, 1.0))
    add_area("TopSpec", (0, -6, 52), 1600, 24, (1.0, 1.0, 1.0))

    scene.render.filepath = str(out_png)
    bpy.ops.render.render(write_still=True)


def main():
    clear_scene()
    mats = create_materials()

    food = build_food_ration_can(mats)
    water = build_water_canister(mats)

    # Export FBX meshes (centered cleanly at origin XY, bottom at Z=0)
    food_fbx = ART_DIR / "SM_Supply_FoodRation.fbx"
    water_fbx = ART_DIR / "SM_Supply_WaterCanister.fbx"
    export_fbx(food, food_fbx)
    export_fbx(water, water_fbx)

    # Save authoring .blend
    bpy.ops.wm.save_as_mainfile(filepath=str(ART_DIR / "Supplies.blend"))

    # Render crisp 3/4 hero HUD icons from the exact same meshes
    food_png = ICON_DIR / "T_Icon_Supply_Food.png"
    water_png = ICON_DIR / "T_Icon_Supply_Water.png"

    # Food can: 3/4 front-top view showing octagonal body, bright orange band, label bars, pull-tab lid!
    render_hero_icon(food, food_png, cam_loc=(36, -16, 22), look_at=(0, 0, 9.2), ortho_scale=25.0)

    # Water canister: 3/4 front-right view showing tall cobalt flask, glowing cyan gauge, side handle & angled spout!
    render_hero_icon(water, water_png, cam_loc=(22, -40, 19), look_at=(0.6, 0, 11.7), ortho_scale=27.8)

    summary = {
        "food": {
            "fbx": str(food_fbx),
            "icon": str(food_png),
            "verts": len(food.data.vertices),
            "dims_cm": [round(x, 2) for x in food.dimensions],
        },
        "water": {
            "fbx": str(water_fbx),
            "icon": str(water_png),
            "verts": len(water.data.vertices),
            "dims_cm": [round(x, 2) for x in water.dimensions],
        },
    }
    print("SUPPLY_BUILD_OK " + json.dumps(summary))


if __name__ == "__main__":
    main()
