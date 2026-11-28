"""Tuantuan's shared skin, articulated conglobation and combat poses."""
from math import acos, cos, pi, radians, sin, sqrt

import bpy
from mathutils import Euler, Matrix, Vector


SWATCHES = {
    "shell": "5A4A40", "crown": "766253", "ridge": "9A7E66", "seam": "332826",
    "rim": "7F6958", "joint": "5D4640", "claw": "46332C", "eye": "21181A",
    "flesh": "BB7968", "brood": "E5AF91", "fold": "9B6059", "soft": "D8B992",
    "fresh": "EFD9AE", "soft_edge": "B88776", "vein": "AD533B", "vein_tip": "713229",
}
FORMS = {"SK_MP_Tuantuan": 0, "SK_MP_Tuantuan_ShedRear": 3, "SK_MP_Tuantuan_Soft": 7}
STATIONS = (-2.45, -1.68, -.88, -.04, .79, 1.58, 2.32)
WIDTHS = (1.06, 1.49, 1.76, 1.86, 1.83, 1.65, 1.37)
CROWNS = (2.04, 2.44, 2.67, 2.76, 2.74, 2.61, 2.36)
SPANS = (.90, 1.04, 1.07, 1.08, 1.06, 1.00, .91)
PIVOT = 1.23


def mix(a, b, t):
    return a + (b - a) * t


def plate_point(x, width, crown, span, index, hard, axial, lift, flare, theta):
    side = sin(theta)
    arch = max(0, cos(theta))
    keel = (.085 if hard else .033) * max(0, 1 - abs(side) * 5)
    z = mix(.71, crown, arch ** .67) + lift + keel
    z += .07 * abs(side) ** 8 * cos(index * 1.4 + axial * 4)
    z += .022 * sin(index * 1.1 + theta * 5) * abs(side)
    return (x + span * axial + .15 * abs(side) ** 1.7 * (axial - .55),
            width * side * flare, z)


def pleural_weight(bone, region, point):
    if region in ("deck", "skirt", "seam") and bone.startswith("Shell"):
        index = int(bone[-1])
        t = min(1, max(0, (abs(point[1]) / WIDTHS[index] - .65) / .29))
        if t:
            return f"Skirt{'L' if point[1] < 0 else 'R'}{index}", t * t * (3 - 2 * t)
    return None, 0


class Skin:
    def __init__(self):
        self.bones = {}
        self.parts = []
        self.legs = []

    def bone(self, name, pivot, tip, parent="Body"):
        self.bones[name] = (Vector(pivot), Vector(tip), parent)
        return name

    def surface(self, points, faces, colors, bone, covered=-1, region=None):
        if isinstance(colors, str):
            colors = [colors] * len(faces)
        self.parts.append((points, faces, colors, bone, covered, region))

    def rings(self, rows, colors, bone, covered=-1, region=None):
        count = len(rows[0])
        faces = [tuple(reversed(range(count)))]
        bands = [colors[0] if isinstance(colors, list) else colors]
        for row in range(len(rows) - 1):
            base = row * count
            for j in range(count):
                k = (j + 1) % count
                faces.append((base + j, base + k, base + count + k, base + count + j))
                bands.append(colors[row] if isinstance(colors, list) else colors)
        faces.append(tuple(range((len(rows) - 1) * count, len(rows) * count)))
        bands.append(bands[-1])
        self.surface([p for row in rows for p in row], faces, bands, bone, covered, region)

    def ellipsoid(self, center, radii, color, bone, sides=16, rings=8, region=None):
        x, y, z = center
        a, b, c = radii
        rows = []
        for i in range(1, rings):
            lat = pi * i / rings
            rows.append([(x - a * cos(lat), y + b * sin(lat) * cos(j * 2 * pi / sides),
                          z + c * sin(lat) * sin(j * 2 * pi / sides)) for j in range(sides)])
        # Closed, truncated poles keep the facets shallow at overlapping seams.
        self.rings(rows, color, bone, region=region)

    def tendril(self, path, radii, colors, bone, sides=8, flatten=1, covered=-1, region=None):
        path = [Vector(p) for p in path]
        rows = []
        for index, p in enumerate(path):
            axis = (path[min(index + 1, len(path) - 1)] - path[max(0, index - 1)]).normalized()
            cross = axis.cross(Vector((0, 0, 1)))
            if cross.length < .05:
                cross = axis.cross(Vector((0, 1, 0)))
            cross.normalize()
            up = axis.cross(cross)
            rows.append([p + radii[index] * (cos(j * 2 * pi / sides) * cross
                         + flatten * sin(j * 2 * pi / sides) * up) for j in range(sides)])
        self.rings(rows, colors, bone, covered, region)

    def plate(self, x, width, crown, span, bone, index, hard=False):
        steps = 20
        profiles = ((-.62, -.06, .83), (-.49, .045, 1.01), (-.26, .085, 1.04),
                    (.03, .067, 1), (.30, .011, .94), (.53, -.09, .84))
        points = []
        for axial, lift, flare in profiles:
            for j in range(steps + 1):
                points.append(plate_point(x, width, crown, span, index, hard,
                                          axial, lift, flare, (j / steps - .5) * pi))
        faces, colors = [], []
        for i in range(len(profiles) - 1):
            for j in range(steps):
                start = i * (steps + 1) + j
                faces.append((start, start + steps + 1, start + steps + 2, start + 1))
                if hard:
                    color = "rim" if i == 0 else "shell"
                    if 7 <= j <= 12 and i in (1, 2, 3):
                        color = "ridge" if j in (9, 10) and i == 1 else "crown"
                    if j in (0, steps - 1):
                        color = "seam"
                else:
                    color = "fresh" if 5 <= j < 15 and i < 3 else "soft"
                    if i == 0 or j in (0, steps - 1):
                        color = "soft_edge"
                colors.append(color)
        last = (len(profiles) - 1) * (steps + 1)
        perimeter = (list(range(steps + 1)) + list(range(2 * steps + 1, last + steps + 1, steps + 1))
                     + list(range(last + steps - 1, last - 1, -1))
                     + list(range(last - steps - 1, 0, -steps - 1)))
        start = len(points)
        thick = .14 if hard else .087
        for k in perimeter:
            px, py, pz = points[k]
            points.append((px, py * .973, pz - thick))
        for j, a in enumerate(perimeter):
            k = (j + 1) % len(perimeter)
            faces.append((a, perimeter[k], start + k, start + j))
            colors.append("seam" if hard else "soft_edge")
        self.surface(points, faces, colors, bone, index if hard else -1, "deck")

    def trunk(self):
        self.bone("Body", (0, 0, PIVOT), (0, 0, 2.2), "Root")
        for i, (x, width, crown, span) in enumerate(zip(STATIONS, WIDTHS, CROWNS, SPANS)):
            shell = self.bone(f"Shell{i}", (x, 0, PIVOT), (x + .3, 0, PIVOT))
            self.ellipsoid((x, 0, .93), (span * .56, width * .86, .67),
                           "flesh", shell, 18, 10, "belly")
            for side in (-1, 1):
                rim = (x, side * width * .79, 1.18)
                self.bone(f"Skirt{'L' if side < 0 else 'R'}{i}", rim, (x + .26, rim[1], rim[2]), shell)
                self.ellipsoid((x + .035, side * width * .34, .71),
                               (span * .50, width * .45, .49), "brood", shell, 10, 7, "belly")
                self.tendril([(x - .44 * span, side * width * .61, .93),
                              (x - .38 * span, side * width * .73, .71),
                              (x - .30 * span, side * width * .57, .43)],
                             (.028, .052, .014), "fold", shell, 6)
                # The lower overlapping lobe grows out of the pleural edge.
                self.tendril([(x + .37 * span, side * .86 * width, 1.58),
                              (x + .17 * span, side * .96 * width, 1.37),
                              (x - .15 * span, side * 1.02 * width, 1.04),
                              (x - .50 * span, side * .98 * width, .66)],
                             (.065, .235, .255, .024), ["rim", "shell", "seam"], shell,
                             8, .59, i, "skirt")
                for hard in (True, False):
                    params = (width, crown, span) if hard else (width * .916, crown - .20, span * .97)
                    vessel = []
                    for j, theta in enumerate((.49, .68, .90, 1.125)):
                        p = Vector(plate_point(x, *params, i, hard, -.465 + .007 * j,
                                               .068, 1.015, side * theta))
                        p.z += .016
                        vessel.append(p)
                    self.tendril(vessel, (.003, .020, .018, .003),
                                 ["vein_tip", "vein", "vein_tip"], shell, 4,
                                 covered=i if hard else -1, region="seam")
                self.leg(i, side, x, width)
            self.plate(x, width * .916, crown - .20, span * .97, shell, i)
            self.plate(x, width, crown, span, shell, i, hard=True)

    def leg(self, index, side, x, width):
        name = f"Leg{'L' if side < 0 else 'R'}{index}"
        rake = (index - 2.7) * .105
        hip = Vector((x, side * width * .63, .85))
        knee = Vector((x + rake, side * (width + .17), .65))
        ankle = Vector((x + 1.5 * rake + .08, side * (width + .38), .135))
        claw = ankle + Vector((.24, side * .065, -.124))
        self.legs.append((name, index, side, hip, knee, ankle))
        self.bone(name, hip, knee)
        self.bone(name + "Knee", knee, ankle, name)
        self.bone(name + "Tarsus", ankle, claw, name + "Knee")
        self.tendril([hip, hip.lerp(knee, .38), hip.lerp(knee, .75), knee],
                     (.138, .172, .137, .097), ["joint", "crown", "shell"], name, 8, .77)
        self.tendril([knee, knee.lerp(ankle, .36), knee.lerp(ankle, .75), ankle],
                     (.11, .145, .088, .054), ["rim", "shell", "joint"], name + "Knee", 8, .80)
        for toe in (-1, 1):
            self.tendril([ankle, ankle.lerp(claw, .48) + Vector((0, .043 * toe, .019)),
                          claw + Vector((-.065 if toe < 0 else 0, .059 * toe, -.007))],
                         (.061, .061, .004), ["claw", "seam"], name + "Tarsus", 7, .55)

    def head(self):
        head = self.bone("Head", (2.39, 0, 1.15), (2.98, 0, 1.15))
        self.ellipsoid((2.63, 0, 1.07), (.57, .96, .56), "joint", head, 20, 12, "head")
        self.plate(2.65, 1.02, 1.80, .83, head, -1, hard=True)
        for side in (-1, 1):
            self.ellipsoid((2.93, side * .72, 1.37), (.245, .216, .19),
                           "rim", head, 12, 8, "head")
            for j in range(3):
                self.ellipsoid((3.10 - .042 * j, side * (.58 + .10 * j), 1.36 + .035 * j),
                               (.074, .065, .058), "eye", head, 10, 6)
            pivot = (2.92, side * .63, .93)
            tip = (3.46, side * .29, .65)
            jaw = self.bone(f"Mandible{side}", pivot, tip, head)
            self.tendril([pivot, (3.18, side * .69, .81), (3.42, side * .52, .63), tip],
                         (.188, .196, .127, .009), ["crown", "shell", "claw"], jaw, 10, .75,
                         region="head")
            self.tendril([(3.15, side * .60, .78), (3.32, side * .51, .74),
                          (3.35, side * .32, .65)], (.10, .084, .006), "claw", jaw, 7)
            feeler = [(2.96, side * .54, 1.47), (3.23, side * .79, 1.69),
                      (3.53, side * 1.04, 1.79), (3.71, side * 1.24, 1.72),
                      (3.80, side * 1.33, 1.62)]
            antenna = self.bone(f"Antenna{side}", feeler[0], feeler[1], head)
            self.tendril(feeler, (.072, .061, .043, .026, .006),
                         ["joint", "rim", "claw", "ridge"], antenna, 8)

    def mesh(self, name, shed, rig, materials):
        points, faces, colors, spans = [], [], [], []
        for part, part_faces, part_colors, bone, covered, region in self.parts:
            if 0 <= covered < shed:
                continue
            start = len(points)
            faces.extend(tuple(start + index for index in face) for face in part_faces)
            colors.extend(part_colors)
            points.extend(part)
            spans.append((bone, region, range(start, len(points))))
        data = bpy.data.meshes.new(name)
        data.from_pydata(points, [], faces)
        data.update()
        # Orient the closed tubes and convex decks consistently before export.
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(data)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(data)
        bm.free()
        model = bpy.data.objects.new(name, data)
        bpy.context.collection.objects.link(model)
        for material in materials:
            data.materials.append(material)
        uv = data.uv_layers.new(name="PaletteUV").uv
        names = list(SWATCHES)
        for face, color in zip(data.polygons, colors):
            face.material_index = int(color.startswith("vein"))
            face.use_smooth = True
            for loop in face.loop_indices:
                uv[loop].vector = ((names.index(color) + .5) / len(names), .5)
        groups = {bone: model.vertex_groups.new(name=bone) for bone in self.bones}
        for bone, region, vertices in spans:
            groups[bone].add(list(vertices), 1, 'REPLACE')
            for index in vertices:
                rim, weight = pleural_weight(bone, region, points[index])
                if rim:
                    groups[rim].add([index], weight, 'REPLACE')
                    if weight < 1:
                        groups[bone].add([index], 1 - weight, 'REPLACE')
                    else:
                        groups[bone].remove([index])
        mod = model.modifiers.new("Tuantuan skin", 'ARMATURE')
        mod.object = rig
        model.parent = rig
        return model

    def collision(self):
        zones = []
        for i in range(len(STATIONS)):
            bone = f"Shell{i}"
            deck = [p for pts, _, _, owner, _, region in self.parts
                    if owner == bone and region == "deck"
                    for p in pts if abs(p[1]) < WIDTHS[i] * .88 and p[2] >= 1.17]
            zones.append(box_for(bone, deck, True))
            soft = [p for pts, _, _, owner, _, region in self.parts
                    if owner == bone and region == "belly"
                    for p in pts if p[2] < 1.16]
            zones.append(box_for(bone, soft, False))
        head = [p for pts, _, _, bone, _, region in self.parts if region == "head" or
                (bone == "Head" and region == "deck") for p in pts]
        zones.append(box_for("Head", head, False))
        return zones


def box_for(bone, points, block):
    low = [min(p[i] for p in points) for i in range(3)]
    high = [max(p[i] for p in points) for i in range(3)]
    return {"bone": bone, "min_m": low, "max_m": high, "blocks_movement": block}


def palette_materials(out):
    image = bpy.data.images.get("Tuantuan Palette")
    if image:
        bpy.data.images.remove(image)
    width = len(SWATCHES) * 16
    image = bpy.data.images.new("Tuantuan Palette", width=width, height=16, alpha=False)
    row = []
    for hex_color in SWATCHES.values():
        rgb = [int(hex_color[i:i + 2], 16) / 255 for i in (0, 2, 4)]
        row.extend((*rgb, 1) * 16)
    image.pixels.foreach_set(row * 16)
    image.filepath_raw = str(out / "T_MP_TuantuanPalette.png")
    image.file_format = 'PNG'
    image.save()
    image.pack()
    result = []
    for name in ("MP_Palette", "MP_Luminous"):
        local_name = "Tuantuan" + name.removeprefix("MP")
        stale = bpy.data.materials.get(local_name)
        if stale and not stale.users:
            bpy.data.materials.remove(stale)
        material = bpy.data.materials.new(local_name)
        material.use_nodes = True
        nodes = material.node_tree.nodes
        links = material.node_tree.links
        shader = next(node for node in nodes if node.type == 'BSDF_PRINCIPLED')
        shader.inputs["Roughness"].default_value = .84
        shader.inputs["Specular IOR Level"].default_value = .24
        uv = nodes.new("ShaderNodeUVMap")
        uv.uv_map = "PaletteUV"
        tex = nodes.new("ShaderNodeTexImage")
        tex.image = image
        tex.interpolation = 'Closest'
        links.new(uv.outputs["UV"], tex.inputs["Vector"])
        links.new(tex.outputs["Color"], shader.inputs["Base Color"])
        if name == "MP_Luminous":
            links.new(tex.outputs["Color"], shader.inputs["Emission Color"])
            shader.inputs["Emission Strength"].default_value = .25
        result.append(material)
    return result


def armature(skin):
    bpy.ops.object.select_all(action='DESELECT')
    data = bpy.data.armatures.new("Tuantuan_Skeleton")
    rig = bpy.data.objects.new("Armature", data)
    bpy.context.collection.objects.link(rig)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode='EDIT')
    root = data.edit_bones.new("Root")
    root.head = (0, 0, 0)
    root.tail = (0, 0, .4)
    for name, (pivot, tip, parent) in skin.bones.items():
        bone = data.edit_bones.new(name)
        bone.head, bone.tail = pivot, tip
        bone.parent = data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    return rig


# Time is normalized to the existing combat duration. Keys give anticipation,
# impact and recoil independently of the current phase's playback rate.
# Columns following time are X/Y/Z, pitch/roll/yaw, shell flare and jaw spread.
POSES = {
    "Idle": [(0,), (.26, 0, 0, .025, -1, 0, 0, .02),
             (.53, -.024, .024, .036, -1.2, 1.2, -1, .07),
             (.81, .013, -.011, -.015, .5, -.5, 1, .01), (1,)],
    "Walk": [(0, 0, 0, -.055, 0, 2), (.22, .018, .04, .035, -1.2, -1),
             (.48, .025, -.01, -.024, .6, -2.4), (.73, -.02, -.044, .036, -.8, 1),
             (1, 0, 0, -.055, 0, 2)],
    "Emerge": [(0, -.30, 0, -1.74, 8, 3, -7, .12, .1),
               (.24, -.16, .07, -1.22, -9, -5, 5, .30, .06),
               (.51, .12, -.07, -.52, -20, 7, -3, .47, .55),
               (.72, .18, 0, -.08, -9, -2, 3, .18, .92),
               (.85, .08, 0, .08, -5, 0, 0, .04, .35),
               (.93, 0, 0, -.065, 2, 0, 0, .12, .20), (1,)],
    "Slam": [(0,), (.10, -.12, 0, -.20, 3, -3, -3, .03, .12),
             (.28, -.34, 0, .32, -23, 2, -2, .07, .75),
             (.37, -.31, 0, .47, -30, 1, 0, .10, .92),
             (.425, .22, 0, -.24, 19, -1, 0, .34, .96),
             (.47, .20, 0, -.33, 15, 0, 0, .47, .88),
             (.53, .12, 0, -.12, 5, 2, 0, .22, .63),
             (.70, -.02, 0, -.14, 2, -1, 0, .09, .30), (1,)],
    "Sweep": [(0,), (.13, -.12, -.19, -.10, -3, 8, 19, .06, .53),
              (.33, -.28, -.30, -.08, -6, 11, 54, .19, .9),
              (.375, -.17, -.24, -.10, -4, 12, 49, .28, 1.0),
              (.46, .15, .25, -.13, 2, -12, 0, .32, 1.0),
              (.56, -.03, .23, -.19, 4, -15, -56, .39, .79),
              (.67, -.15, .17, -.22, 3, -7, -63, .25, .58),
              (.85, -.06, .07, -.09, 0, -2, -17, .10, .25), (1,)],
    "Stagger": [(0,), (.08, -.18, .13, -.12, 7, -15, 10, .68, .40),
                (.20, .15, -.16, .12, -7, 13, -8, 1., .98),
                (.35, -.06, .13, -.07, 2, -9, 4, .91, .6),
                (.50, .03, -.06, -.06, -2, 6, -3, .98, .45),
                (.64, -.07, .04, -.08, 1, -4, 3, .94, .52),
                (.80, -.05, -.04, -.07, -1, 3, -1, .86, .48),
                (.92, -.03, .01, -.08, 0, -2, 0, .81, .45),
                (1, -.02, 0, -.09, 0, 0, 0, .80, .42)],
    "Death": [(0,), (.12, -.22, .10, -.10, 4, -7, 6, .55, .84),
              (.29, -.25, -.12, .19, -9, -18, 2, .81, .86),
              (.49, .07, -.21, -.42, 7, -31, -10, .72, .60),
              (.54, .14, -.23, -.56, 7, -38, -10, .66, .59),
              (.61, .13, -.20, -.45, 5, -33, -8, .58, .54),
              (.79, .13, -.22, -.55, 6, -37, -9, .54, .50),
              (1, .13, -.22, -.55, 6, -37, -9, .54, .50)],
    "Charge": [(0,), (.12, -.16, 0, -.17, -5, 2, 0, .07, .12),
               (.26, -.06, 0, -.01, 6), (.72,), (.83, .06, 0, -.10, 3),
               (.93, .08, 0, -.14, 2, -1, 0, .18, .26), (1,)],
    "Turn": [(0,), (.21, -.04, .08, -.06, -.2, -5, 7, .03),
             (.46, .06, .10, .018, 0, -3, 13, .02),
             (.73, .01, -.045, -.045, 1, 3, -5, .03), (1,)],
}
CLIP_LENGTHS = {"Emerge": 2.7, "Idle": 3.4, "Walk": 1.45, "Slam": 3.0,
                "Sweep": 2.7, "Charge": 4.8, "Stagger": 2.8, "Death": 3.2,
                "TurnLeft": 1.35, "TurnRight": 1.35}


def sample(keys, t, smooth=True):
    for first, second in zip(keys, keys[1:]):
        if t <= second[0]:
            alpha = (t - first[0]) / (second[0] - first[0])
            if smooth:
                alpha = alpha * alpha * (3 - 2 * alpha)
            return tuple(mix(a, b, alpha) for a, b in zip(first[1:], second[1:]))
    return keys[-1][1:]


def rotation(x=0, y=0, z=0):
    return Euler(tuple(radians(a) for a in (x, y, z)), 'XYZ').to_matrix().to_4x4()


def about(pivot, turn, offset=(0, 0, 0)):
    return Matrix.Translation(Vector(pivot) + Vector(offset)) @ turn @ Matrix.Translation(-Vector(pivot))


def align(source, dest, a, b):
    q = (b - a).rotation_difference(dest - source).to_matrix().to_4x4()
    return Matrix.Translation(source) @ q @ Matrix.Translation(-a)


def plant(hip, target, rest_hip, rest_knee, rest_ankle, hinge):
    upper = (rest_knee - rest_hip).length
    lower = (rest_ankle - rest_knee).length
    delta = target - hip
    distance = min(max(delta.length, abs(upper - lower) + .002), upper + lower - .002)
    direction = delta.normalized()
    target = hip + direction * distance
    side = (hinge - hip) - direction * (hinge - hip).dot(direction)
    if side.length < .001:
        side = direction.cross(Vector((1, 0, 0)))
    along = (upper * upper - lower * lower + distance * distance) / (2 * distance)
    knee = hip + along * direction + sqrt(max(0, upper * upper - along * along)) * side.normalized()
    return align(hip, knee, rest_hip, rest_knee), align(knee, target, rest_knee, rest_ankle), target


def support_points(skin):
    # Extremal samples in mesh space keep the rolling shell grounded without
    # introducing motion into the Root track. Keep rim weights on those samples.
    groups = {}
    for vertices, _, _, bone, _, region in skin.parts:
        for p in vertices:
            rim, weight = pleural_weight(bone, region, p)
            groups.setdefault((bone, rim), []).append((Vector(p), weight))
    directions = [Vector((sin(i * pi / 16), 0, cos(i * pi / 16))) for i in range(32)]
    directions += [Vector((x, y, z)) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 1)]
    return [(bone, rim, Vector(p), weight)
            for (bone, rim), vertices in groups.items()
            for p, weight in {(tuple(v), weight) for d in directions
                              for v, weight in [max(vertices, key=lambda pair: pair[0].dot(d))]}]


def support_heights(supports, transforms):
    for bone, rim, point, weight in supports:
        height = (transforms[bone] @ point).z
        yield mix(height, (transforms[rim] @ point).z, weight) if rim else height


def pose(skin, clip, t, supports):
    turning = clip.startswith("Turn")
    keys = POSES["Turn" if turning else clip]
    x, y, z, pitch, roll, yaw, flare, jaw = sample([key + (0,) * (9 - len(key)) for key in keys], t)
    # UE reflects Blender's transverse axis on the existing FBX import path.
    turn = -1 if clip == "TurnRight" else 1
    if turning:
        y, roll, yaw = turn * y, turn * roll, turn * yaw
    charge = clip == "Charge"
    curl = sample([(0, 0), (.09, 0), (.23, .81), (.276, 1),
                   (.704, 1), (.79, .77), (.91, .08), (1, 0)], t)[0] if charge else 0
    spin = sample([(0, 0), (.271, 0), (.288, 20), (.682, 697), (.719, 720), (1, 720)],
                  t, smooth=False)[0] if charge else 0
    body = about((0, 0, PIVOT), rotation(roll, pitch, yaw), (x, y, z))
    deform = {"Root": Matrix.Identity(4), "Body": body}
    for i, (x, width, crown, span) in enumerate(zip(STATIONS, WIDTHS, CROWNS, SPANS)):
        center = (x, 0, PIVOT)
        ratio = (i - 3) * (2 * pi / 7)
        radial = .94
        lift = flare * (.085 + .10 * (i % 3) / 2)
        offset = (curl * (radial * sin(ratio) - x) + flare * x * .055,
                  0, curl * radial * (cos(ratio) - 1) + lift)
        segment_turn = rotation(y=curl * ratio * 180 / pi - x * flare * 5)
        # The telescoping rim takes up a full arc as the crowned plate tips inward.
        # Collapse the compliant inner edge and overlap all seven rims at the tread.
        shell_shape = Matrix.Diagonal((mix(1, 1.73 / span, curl), mix(1, 1.67 / width, curl),
                                       mix(1, .80 / (crown + .17 - PIVOT), curl), 1))
        shell = deform[f"Shell{i}"] = body @ about(center, segment_turn @ shell_shape, offset)
        for side in (-1, 1):
            name = f"Skirt{'L' if side < 0 else 'R'}{i}"
            deform[name] = shell @ about(skin.bones[name][0], rotation(x=-side * 16 * curl),
                                         (0, -side * .12 * curl, -1.24 * curl))
    head = skin.bones["Head"][0]
    nod = -pitch * .32 + flare * 9
    head_turn = about(head, rotation(y=nod + curl * 154, z=yaw * .31),
                      (-2.37 * curl, 0, -1.30 * curl))
    deform["Head"] = body @ head_turn
    feeler_motion = sample([(0, 0), (.23, 1), (.45, -.5), (.74, .62), (1, 0)], t)[0]
    for side in (-1, 1):
        antenna = f"Antenna{side}"
        deform[antenna] = deform["Head"] @ about(skin.bones[antenna][0],
            rotation(y=feeler_motion * (7 + 17 * flare) - curl * 32,
                     z=side * (jaw * 10 - curl * 49)))
        mandible = f"Mandible{side}"
        deform[mandible] = deform["Head"] @ about(skin.bones[mandible][0],
            rotation(y=jaw * 9, z=side * (jaw * 26 - curl * 15)))

    for name, index, side, hip, knee, ankle in skin.legs:
        anchor = deform[f"Shell{index}"]
        foot = ankle.copy()
        if clip == "Walk" or turning:
            phase = (t + .25 * (index % 2) + (.5 if side > 0 else 0)
                     + .075 * (index // 2)) % 1
            lift = sample([(0, 0), (.10, .27), (.29, .21), (.41, 0), (1, 0)], phase)[0]
            stride = sample([(0, -.74), (.11, -.63), (.38, 1), (.45, .94), (1, -.74)],
                            phase, smooth=False)[0]
            foot.x += stride * (.61 if not turning else .41 * side * turn)
            foot.y += .33 * stride * turn * (index - 3) / 3 if turning else side * lift * .29
            foot.z += lift
        elif clip == "Slam":
            foot.z += max(0, (index - 2) / 4) * max(0, -pitch) * .036
            foot.x += max(0, (index - 2) / 4) * max(0, -pitch) * .016
        elif clip == "Emerge":
            foot = ankle.lerp(body @ ankle, max(0, 1 - 1.7 * t))
        elif clip in ("Stagger", "Sweep", "Death"):
            foot.y += side * (.17 if clip != "Death" else .26) * flare
            foot.x += yaw * -.004 * side
            foot.z += max(0, roll * side) * (.013 if clip != "Death" else .019)
        tucked = anchor @ (hip + Vector((.26 if index < 4 else -.22, -side * .69, -.24)))
        foot = foot.lerp(tucked, curl)
        upper, lower, foot = plant(anchor @ hip, foot, hip, knee, ankle,
                                   anchor @ (knee + Vector((0, side * .05, .34 * curl))))
        deform[name] = upper
        deform[name + "Knee"] = lower
        toe = rotation().to_quaternion().slerp(anchor.to_quaternion(), curl).to_matrix().to_4x4()
        deform[name + "Tarsus"] = Matrix.Translation(foot) @ toe @ Matrix.Translation(-ankle)

    if charge:
        roll_about = about((0, 0, PIVOT - .94 * curl), rotation(y=spin))
        for name in deform:
            if name != "Root":
                deform[name] = roll_about @ deform[name]
    if clip != "Emerge":
        ground = min(support_heights(supports, deform))
        correction = Matrix.Translation((0, 0, -ground if charge and curl > .2 else max(0, -ground)))
        for name in deform:
            if name != "Root":
                deform[name] = correction @ deform[name]
    return deform


def export(out, name, rig, model=None):
    bpy.ops.object.select_all(action='DESELECT')
    rig.select_set(True)
    if model:
        model.select_set(True)
    bpy.context.view_layer.objects.active = rig
    scene = bpy.context.scene
    original_rig = rig.data
    original_mesh = model.data if model else None
    original_action = rig.animation_data.action if not model else None
    cm_rig = original_rig.copy()
    cm_mesh = original_mesh.copy() if original_mesh else None
    cm_action = original_action.copy() if original_action else None
    centimeters = Matrix.Scale(100, 4)
    try:
        # Bake physical units into the FBX bones and keys. The legacy UE mesh
        # and animation factories handle scale on the Armature node differently.
        scene.unit_settings.scale_length = .01
        cm_rig.transform(centimeters)
        rig.data = cm_rig
        if model:
            cm_mesh.transform(centimeters)
            model.data = cm_mesh
        if cm_action:
            rig.animation_data.action = cm_action
            slot = rig.animation_data.action_slot
            curves = cm_action.layers[0].strips[0].channelbag(slot).fcurves
            for curve in curves:
                if curve.data_path.endswith(".location"):
                    for key in curve.keyframe_points:
                        key.co.y *= 100
                        key.handle_left.y *= 100
                        key.handle_right.y *= 100
        bpy.ops.export_scene.fbx(filepath=str(out / (name + ".fbx")), use_selection=True,
            object_types={'MESH', 'ARMATURE'} if model else {'ARMATURE'},
            bake_anim=model is None, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
            bake_anim_simplify_factor=0, add_leaf_bones=False, axis_forward='-Y', axis_up='Z',
            apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', mesh_smooth_type='FACE',
            use_armature_deform_only=True)
    finally:
        scene.unit_settings.scale_length = 1
        rig.data = original_rig
        bpy.data.armatures.remove(cm_rig)
        if model:
            model.data = original_mesh
            bpy.data.meshes.remove(cm_mesh)
        if cm_action:
            rig.animation_data.action = original_action
            bpy.data.actions.remove(cm_action)


def build(out):
    skin = Skin()
    skin.trunk()
    skin.head()
    rig = armature(skin)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 1
    scene.render.fps = 30
    materials = palette_materials(out)
    models = {}
    canonical = ("MP_Palette", "MP_Luminous")
    original = [bpy.data.materials.get(name) for name in canonical]
    local_names = [m.name for m in materials]
    try:
        for material, shared, name in zip(materials, original, canonical):
            if shared:
                shared.name = name + "_Shared_Export"
            material.name = name
        for name, shed in FORMS.items():
            model = skin.mesh(name, shed, rig, materials)
            triangles = sum(len(face.vertices) - 2 for face in model.data.polygons)
            if not 8000 <= triangles <= 15000:
                raise ValueError(f"{name} has {triangles} triangles")
            export(out, name, rig, model)
            models[name] = triangles
            model.hide_set(shed != 0)
            model.hide_render = shed != 0
    finally:
        for material, shared, name, local in zip(materials, original, canonical, local_names):
            material.name = local
            if shared:
                shared.name = name

    supports = support_points(skin)
    rest = {name: bone.matrix_local.copy() for name, bone in rig.data.bones.items()}
    previous = {}
    highest = 0
    for clip, duration in CLIP_LENGTHS.items():
        scene.frame_start = 1
        scene.frame_end = round(duration * 30) + 1
        name = "A_MP_Tuantuan_" + clip
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        rig.animation_data_create().action = action
        previous.clear()
        for frame in range(1, scene.frame_end + 1):
            t = (frame - 1) / (scene.frame_end - 1)
            transforms = pose(skin, clip, t, supports)
            if clip == "Stagger":
                highest = max(highest, max(support_heights(supports, transforms)))
            for bone in rig.pose.bones:
                parent = transforms[bone.parent.name] if bone.parent else Matrix.Identity(4)
                basis = rest[bone.name].inverted() @ parent.inverted() @ transforms[bone.name] @ rest[bone.name]
                location, rot, scale = basis.decompose()
                if bone.name in previous:
                    rot.make_compatible(previous[bone.name])
                previous[bone.name] = rot.copy()
                bone.rotation_mode = 'QUATERNION'
                bone.rotation_quaternion = rot
                bone.location = location
                bone.scale = scale
                bone.keyframe_insert('rotation_quaternion', frame=frame, group=bone.name)
                bone.keyframe_insert('location', frame=frame, group=bone.name)
                if clip == "Charge" and bone.name.startswith("Shell"):
                    bone.keyframe_insert('scale', frame=frame, group=bone.name)
        export(out, name, rig)
    rig.animation_data_clear()
    for bone in rig.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    scene.frame_end = 120
    scene.frame_set(1)
    return {"mesh": "SK_MP_Tuantuan", "revision": 4, "bones": len(rig.data.bones),
            "triangles": models["SK_MP_Tuantuan"], "forms": models, "clips": list(CLIP_LENGTHS),
            "hit_zones": skin.collision(), "flip_clearance_cm": round(highest * 100, 1)}
