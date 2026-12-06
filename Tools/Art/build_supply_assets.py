"""Sci-fi space supply props: Food Ration Can & Pressurized Water Canister.

Builds centimetre-scale stylized space expedition supply meshes for Unreal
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
from mathutils import Vector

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
        "food_amber": make_material("M_Supply_FoodAmber", (0.86, 0.19, 0.025), metallic=0.12, roughness=0.34),
        "food_cream": make_material("M_Supply_FoodCream", (1.0, 0.95, 0.84), metallic=0.04, roughness=0.36),
        "food_glow": make_material(
            "M_Supply_FoodGlow",
            (1.0, 0.82, 0.24),
            metallic=0.04,
            roughness=0.18,
            emission=(1.0, 0.76, 0.16),
            emission_strength=3.0,
        ),
        "water_cobalt": make_material("M_Supply_WaterCobalt", (0.015, 0.23, 0.68), metallic=0.14, roughness=0.28),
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

    def prism(self, name, outline, depth, mat, center=0, vertical=False, hole=None, bevel=0.25):
        # A vertical prism uses X/Z coordinates and extrudes along Y.
        def point(pair, level):
            x, y = pair
            return (x, -level, y) if vertical else (x, y, level)

        loops = [outline] if hole is None else [outline, hole]
        vertices = [point(pair, center + side * depth / 2)
                    for side in (-1, 1) for loop in loops for pair in loop]
        n = len(outline)
        if hole is None:
            faces = [tuple(reversed(range(n))), tuple(range(n, 2*n))]
            faces.extend((i, (i+1) % n, (i+1) % n+n, i+n) for i in range(n))
        else:
            faces = []
            for i in range(n):
                j = (i+1) % n
                faces.extend(((i, j, j+n, i+n), (i+2*n, i+3*n, j+3*n, j+2*n),
                              (i, i+2*n, j+2*n, j), (i+n, j+n, j+3*n, i+3*n)))

        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(vertices, [], faces)
        mesh.update()
        obj = bpy.data.objects.new(name, mesh)
        self.collection.objects.link(obj)
        obj.data.materials.append(mat)
        self.pieces.append(obj)
        if bevel:
            mod = obj.modifiers.new("Rolled edges", "BEVEL")
            mod.width = bevel
            mod.segments = 3
            mod.limit_method = "ANGLE"
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.modifier_apply(modifier=mod.name)
        return obj

    def lettering(self, text, pos, size, mat, front=False):
        curve = bpy.data.curves.new(text, "FONT")
        curve.body = text
        curve.align_x = "CENTER"
        curve.align_y = "CENTER"
        curve.size = size
        curve.extrude = .014
        obj = bpy.data.objects.new(text, curve)
        self.collection.objects.link(obj)
        obj.location = pos
        if front:
            obj.rotation_euler.x = math.pi / 2
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.convert(target="MESH")
        obj.data.materials.append(mat)
        self.pieces.append(obj)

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
    b = MeshBuilder("Ration / Folded-Triangle Tin")
    outline = [(-11.2,-6.8), (-5.9,-9.1), (7.7,-7.0), (11,-4.4), (10.8,-1.0),
               (2.1,8.0), (-1.5,9.0), (-6.9,5.3), (-11.8,-3.0)]

    def tin_layer(name, scale, height, depth, material, bevel):
        b.prism(name, [(x*scale, y*scale) for x,y in outline], depth,
                mats[material], center=height, bevel=bevel)

    tin_layer("Recessed stacking base", .87, .70, 1.40, "frame", .35)
    tin_layer("Deep drawn pepper enamel", .96, 3.75, 5.6, "food_amber", .65)
    tin_layer("Double rolled seal", 1.0, 6.37, .92, "steel", .22)
    tin_layer("Laser scored lid", .91, 6.92, .45, "frame", .13)
    tin_layer("Ceramic lid face", .84, 7.17, .20, "food_cream", .07)

    # Exposed offset opening lever in a recessed corner, with a genuine finger opening.
    b.cylinder("Lever pivot", (-5.6,-2.7,7.40), .58, .42, mats["steel"], 24, bevel=.08)
    loop = [(-9.2,-5.2), (-6.5,-5.1), (-5.3,-3.8), (-5.7,-2.3), (-7.5,-1.8), (-9.5,-2.9)]
    hole = [(-8.8,-4.5),(-7.2,-4.4),(-6.5,-3.7),(-6.8,-3.0),(-7.6,-2.7),(-8.8,-3.3)]
    b.prism("Off-centre pull loop", loop, .49, mats["food_amber"], center=7.55, hole=hole, bevel=.12)
    stripe = [(1.95,5.7),(3.04,4.77),(-.04,-6.11),(-1.46,-6.36)]
    b.prism("Diagonal tear stripe", stripe, .08, mats["food_amber"], center=7.30, bevel=0)
    b.lettering("MEAL", (3.8,-2.6,7.35), 2.42, mats["frame"])
    b.lettering("RC-03", (-3.7,0,7.34), .92, mats["frame"])

    for x, y, angle in ((-8.3,-7.9,21),(8.4,-5.9,-31),(1.9,7.8,-43)):
        b.box("Dry-lock stacking clip", (x,y,3.75), (2.65,1.16,4.91),
              mats["frame"], rot_deg=(0,0,angle), bevel=.28)
        b.box("Clip index", (x,y,6.23), (1.64,.93,.40),
              mats["food_glow"], rot_deg=(0,0,angle), bevel=.13)
    return b.join_and_clean("SM_Supply_FoodRation")


def build_water_canister(mats):
    b = MeshBuilder("Water / Open-Yoke Flask")
    flask = [(-6.8,1.1),(3.5,1.1),(6.45,3.2),(7.0,8.5),(5.4,12.3),
             (2.0,13.3),(-4.9,12.6),(-7.9,9.8),(-8.0,4.2)]
    b.prism("Welded cobalt reservoir", flask, 7.6, mats["water_cobalt"], vertical=True, bevel=.95)
    boot = [(-7.2,.1),(3.9,.1),(6.8,2.0),(7.0,3.8),(4.5,3.7),(-6.8,3.8),(-8.1,2.5)]
    b.prism("Non-skid bumper", boot, 8.3, mats["frame"], vertical=True, bevel=.42)

    # Through-hole above the reservoir makes the open yoke read in silhouette.
    yoke = [(-7.5,10.3),(-6.8,17.9),(-4.4,20.6),(-.7,20.9),
            (5.4,18.5),(6.5,15.4),(5.5,12.5),(2.3,10.4)]
    opening = [(-4.8,12.3),(-4.3,16.8),(-3.1,18.2),(-.9,18.4),
               (3.8,16.6),(4.1,15.0),(3.2,13.5),(1.5,12.3)]
    b.prism("Ceramic carry yoke", yoke, 4.3, mats["ceramic"], vertical=True, hole=opening, bevel=.51)
    b.box("Yoke grip pad", (-2.5,0,19.96), (2.85,4.5,1.28), mats["frame"], bevel=.5)

    blade = [(-7.6,9.5),(-6.1,10.9),(5.5,5.7),(5.6,3.9),(4.3,3.2),(-7.4,8.4)]
    b.prism("Diagonal manifold guard", blade, .90, mats["frame"], center=4.0, vertical=True, bevel=.25)
    gauge = [(-6.6,9.39),(-5.96,9.8),(3.9,5.38),(3.72,4.85),(-6.28,8.78)]
    b.prism("Water sight strip", gauge, .13, mats["water_glow"], center=4.51, vertical=True, bevel=.04)
    b.lettering("H2O", (1.1,-3.86,8.98), 2.18, mats["ceramic"], front=True)
    b.lettering("0.6 L", (-3.3,-3.88,5.1), 1.04, mats["water_accent"], front=True)

    valve_angle = (0,55,0)
    b.cylinder("Angled one-way valve boss", (5.86,0,12.19), 1.86, 2.95, mats["steel"], 16, valve_angle, bevel=.26)
    b.cylinder("Blue dust cap", (7.37,0,13.24), 1.70, 1.64, mats["water_accent"], 12, valve_angle, bevel=.23)
    b.cylinder("Valve seal", (8.16,0,13.80), 1.11, .42, mats["frame"], 20, valve_angle, bevel=.1)
    b.cylinder("Valve opening", (8.34,0,13.93), .46, .18, mats["water_glow"], 20, valve_angle, bevel=.045)
    for y in (-2.5,2.5):
        b.cylinder("Captive yoke pin", (-6.15,y,12.3), .69, .38, mats["water_accent"], 10,
                   (90,0,0), bevel=.08)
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


def render_hero_icon(obj, out_png, cam_loc, look_at):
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
    cam_obj = bpy.data.objects.new("IconCam", cam_data)
    scene.collection.objects.link(cam_obj)
    cam_obj.location = Vector(cam_loc)
    direction = Vector(look_at) - cam_obj.location
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    bpy.context.view_layer.update()
    camera_inverse = cam_obj.matrix_world.inverted()
    points = [camera_inverse @ obj.matrix_world @ vert.co for vert in obj.data.vertices]
    left, right = min(p.x for p in points), max(p.x for p in points)
    bottom, top = min(p.y for p in points), max(p.y for p in points)
    cam_data.ortho_scale = max(right - left, top - bottom) / .87
    center_offset = Vector(((left + right) / 2, (bottom + top) / 2, 0))
    cam_obj.location += cam_obj.rotation_euler.to_matrix() @ center_offset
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

    # Stage the products side by side in the editable source file after export.
    food.location.x = -15.0
    water.location.x = 15.0
    # Save authoring .blend
    bpy.ops.wm.save_as_mainfile(filepath=str(ART_DIR / "Supplies.blend"))

    food.location.x = 0
    water.location.x = 0
    # Render hero HUD icons from the exact same meshes
    food_png = ICON_DIR / "T_Icon_Supply_Food.png"
    water_png = ICON_DIR / "T_Icon_Supply_Water.png"

    render_hero_icon(food, food_png, cam_loc=(20, -33, 42), look_at=(0, 0, 4))
    render_hero_icon(water, water_png, cam_loc=(17, -44, 26), look_at=(0, 0, 10.2))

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
