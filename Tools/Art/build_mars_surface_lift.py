"""Build the Central Shaft meshes in Blender. Dimensions are authored in centimetres."""
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

OUT = None
PALETTE = ('Graphite', 'Black', 'Alloy', 'Enamel', 'Orange', 'Hazard',
           'Glass', 'Milky', 'Amber', 'Cyan', 'Tread', 'Label')
MATS = {}


def configure_export(output, extra_materials=()):
    global OUT
    OUT = Path(output)
    OUT.mkdir(parents=True, exist_ok=True)
    MATS.clear()
    MATS.update((name, bpy.data.materials.new(name)) for name in (*PALETTE, *extra_materials))
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)


def radial(r, degrees, z=0):
    a = math.radians(degrees)
    return r * math.cos(a), r * math.sin(a), z


def hull(points):
    points = sorted(set(points))
    def half(items):
        result = []
        for p in items:
            while len(result) >= 2:
                a, b = result[-2:]
                if (b[0]-a[0])*(p[1]-a[1]) - (b[1]-a[1])*(p[0]-a[0]) > 1e-8:
                    break
                result.pop()
            result.append(p)
        return result[:-1]
    return half(points) + half(reversed(points))


def floor_profile():
    return hull([radial(253, i * 7.5)[:2] for i in range(48)] + [(257, -123), (257, 123)])


def aperture_radius(angle):
    x, y, _ = radial(1, angle)
    poly = floor_profile()
    checks = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        limit = dy*x - dx*y
        if limit > 0:
            checks.append((dy*a[0] - dx*a[1] + 3.8*math.hypot(dx,dy))/limit)
    return min(checks)


class Assembly:
    def __init__(self, name):
        self.name = 'SM_CSL_' + name
        self.vertices = []
        self.faces = []
        self.slots = []

    def add(self, points, faces, mat):
        index = len(self.vertices)
        self.vertices.extend(points)
        self.faces.extend(tuple(index + i for i in reversed(face)) for face in faces)
        self.slots.extend([mat] * len(faces))

    def prism(self, profile, bottom, top, mat):
        n = len(profile)
        self.add([(x,y,z) for z in (bottom,top) for x,y in profile],
                 [tuple(reversed(range(n))), tuple(range(n,n*2))] +
                 [(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)], mat)

    def ring(self, profiles, mat, n=96):
        vertices = []
        for radius, z in profiles:
            vertices.extend(radial(radius(a) if callable(radius) else radius,a,z)
                            for a in (i * 360/n for i in range(n)))
        self.add(vertices, [(j*n+i,((j+1)%len(profiles))*n+i,((j+1)%len(profiles))*n+(i+1)%n,j*n+(i+1)%n)
                            for j in range(len(profiles)) for i in range(n)], mat)

    def box(self, position, size, mat, bevel=2, yaw=0, roll=0, pitch=0):
        a,b,c = (d/2 for d in size)
        e = min(bevel,a*.45,b*.45,c*.45)
        profile = [(-a+e,-b),(a-e,-b),(a,-b+e),(a,b-e),
                   (a-e,b),(-a+e,b),(-a,b-e),(-a,-b+e)]
        rotation = Matrix.Rotation(math.radians(yaw),3,'Z') @ Matrix.Rotation(math.radians(pitch),3,'Y') @ Matrix.Rotation(math.radians(roll),3,'X')
        loc = Vector(position)
        outline = [(x * ratio,y * ratio,z) for z,ratio in ((-c,.96),(-c+e,1),(c-e,1),(c,.96)) for x,y in profile]
        self.add([loc + rotation @ Vector(p) for p in outline],
                 [tuple(reversed(range(8))),tuple(range(24,32))] +
                 [(row*8+i,row*8+(i+1)%8,row*8+(i+1)%8+8,row*8+i+8) for row in range(3) for i in range(8)],mat)

    def beam(self, start, end, radius, mat, sides=12):
        a, b = Vector(start), Vector(end)
        orient = (b-a).to_track_quat('Z','Y')
        points = [p + orient @ Vector(radial(radius,i * 360/sides)) for p in (a,b) for i in range(sides)]
        self.add(points,[tuple(reversed(range(sides))),tuple(range(sides,2*sides))] +
                 [(i,(i+1)%sides,(i+1)%sides+sides,i+sides) for i in range(sides)],mat)

    def text(self, words, pos, size, mat='Label', yaw=0, floor=False):
        bpy.ops.object.text_add()
        obj = bpy.context.object
        obj.data.body = words
        obj.data.size = size / 100
        obj.data.align_x = 'CENTER'
        obj.data.space_character = 1.08
        obj.rotation_euler = (0,0,-math.radians(yaw)) if floor else (math.pi/2,0,math.pi/2-math.radians(yaw))
        bpy.ops.object.convert(target='MESH')
        obj = bpy.context.object
        points = [(v.x*100+pos[0], -v.y*100+pos[1], v.z*100+pos[2])
                  for v in (obj.matrix_world @ p.co for p in obj.data.vertices)]
        self.add(points,[list(f.vertices) for f in obj.data.polygons],mat)
        bpy.data.objects.remove(obj,do_unlink=True)

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata([(p[0]/100,-p[1]/100,p[2]/100) for p in self.vertices],[],self.faces)
        mesh.update()
        keys = list(dict.fromkeys(self.slots))
        for key in keys:
            mesh.materials.append(MATS[key])
        for face, slot in zip(mesh.polygons,self.slots):
            face.material_index = keys.index(slot)
        obj = bpy.data.objects.new(self.name,mesh)
        bpy.context.collection.objects.link(obj)
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        collision = None
        if self.name == 'SM_CSL_CabinFloor':
            collision = bpy.data.objects.new('UCX_' + self.name + '_00', mesh.copy())
            bpy.context.collection.objects.link(collision)
            collision.select_set(True)
        bpy.ops.export_scene.fbx(filepath=str(OUT/(self.name + '.fbx')), use_selection=True,
                                 object_types={'MESH'}, apply_unit_scale=True, axis_forward='-Y', axis_up='Z',
                                 bake_anim=False, add_leaf_bones=False, mesh_smooth_type='FACE')
        bpy.data.objects.remove(obj,do_unlink=True)
        if collision:
            bpy.data.objects.remove(collision,do_unlink=True)


def polygon_radius(radius, n=12):
    step = 360 / n
    return lambda a: radius * math.cos(math.pi/n) / math.cos(math.radians((a+step/2)%step-step/2))


def collar():
    part = Assembly('Apron')
    edge = polygon_radius(357)
    part.ring([(aperture_radius,-24),(aperture_radius,0),(polygon_radius(334),0),
               (edge,-8),(edge,-24)], 'Graphite')
    part.ring([(polygon_radius(334),-.1),(polygon_radius(334),.25),
               (polygon_radius(341),.25),(polygon_radius(341),-.1)],'Hazard')
    for n in range(12):
        yaw = 30*n
        if yaw in (0,30,330):
            continue
        for y in (-40,40):
            x0, y0, _ = radial(330,yaw)
            dx, dy, _ = radial(y,yaw+90)
            part.box((x0+dx,y0+dy,.1),(6,26,.8),'Black',.2,yaw=yaw+26)
        x,y,_ = radial(323,yaw)
        part.beam((x,y,0),(x,y,1),3.5,'Alloy',8)
    part.finish()
    part = Assembly('Threshold')
    # The upper ramp absorbs the local dome deck pitch. The Hub uses the flush collar.
    part.add([(x,y,z) for x,z in ((260,-20),(360,-20),(360,-6),(331,0),(260,0))
              for y in (-119.8,119.8)],
             [(0,2,4,6,8),(9,7,5,3,1)]+[(2*i,2*i+1,(2*i+3)%10,(2*i+2)%10) for i in range(5)],'Graphite')
    for i in range(13):
        part.box((329,(i-6)*17,0.22),(8,9,1),'Hazard',.15,yaw=34)
    part.finish()


def cabin():
    part = Assembly('CabinFloor')
    part.prism(floor_profile(),-24,0,'Tread')
    part.finish()
    part = Assembly('CabinLining')
    # Floor hatches remain low profile. The front arc stays clear of the sill.
    for i in range(48):
        yaw=i*7.5
        if min(yaw,360-yaw) < 29:
            continue
        part.box(radial(220,yaw,.65),(4.5,24,1.2),'Cyan',.3,yaw=yaw)
        if i%3==0:
            part.box(radial(229,yaw,1),(4,16,.8),'Alloy',.2,yaw=yaw)
    for x in (-90,90):
        part.box((x,0,.46),(1.2,300,.9),'Black',.1)
    # Closed soffit with narrow light coffers. All exposed undersides start at 380 cm.
    part.prism(floor_profile(),392,415,'Graphite')
    for x in (-170,-115,-60,0,60,115,170):
        length=2*math.sqrt(222**2-x**2)
        part.box((x,0,386),(10,length,12),'Alloy',2.4)
    for x in (-143,143):
        for y in (-83,83):
            part.box((x,y,385),(24,133,10),'Black',1.8)
            part.box((x,y,382),(12,119,4),'Milky',.7)
    part.ring([(235,380),(235,389),(252,389),(252,380)],'Graphite')
    part.ring([(231,382),(231,385),(235,385),(235,382)],'Cyan')
    for deg in range(0,360,45):
        part.box(radial(243,deg,401),(21,37,20),'Alloy',2,yaw=deg)
    part.finish()
    part = Assembly('CabinWall')
    panel = 127.9
    # Model this bay with its origin on the inner wall plane.
    part.box((6,0,51.5),(12,panel,103),'Graphite',3)
    part.box((-.5,0,67),(3,panel-12,41),'Enamel',4)
    part.box((-2,0,81),(3,panel-16,7),'Orange',1)
    part.box((4,0,107),(14,panel,8),'Alloy',1)
    part.box((5,0,210),(6,panel-13,200),'Glass',1)
    for sign in (-1,1):
        part.box((6,sign*(panel/2-3.3),210),(12,7,204),'Graphite',1)
        part.box((-0.6,sign*39,95),(7,4,16),'Alloy',.6)
    part.beam((0,-panel/2,97),(0,panel/2,97),2.4,'Alloy')
    part.box((6,0,346),(13,panel,72),'Graphite',3)
    part.box((-.5,0,346),(3,panel-12,41),'Enamel',3)
    part.box((-2,0,350),(3,panel-20,4),'Orange',1)
    for sign in (-1,1):
        part.box((-2,sign*(panel/2-10),29),(4,9,7),'Alloy',1.5)
    part.finish()


def doors():
    for side, name in ((-1, 'Left'), (1, 'Right')):
        part = Assembly('Leaf' + name)
        part.box((0, 0, 152.5), (14, 81, 305), 'Graphite', 2.4)
        for face in (-1, 1):
            part.box((face * 7.5, 0, 151), (2, 72, 278), 'Enamel', 3)
            part.box((face * 9, side * 16, 190), (2, 30, 165), 'Alloy', 2)
            part.box((face * 10, side * 16, 190), (2, 21, 151), 'Graphite', 1.2)
            part.box((face * 11, side * 19, 190), (2, 3, 134), 'Cyan', .7)
            part.box((face * 9, 0, 43), (2, 69, 17), 'Orange', 1.3)
            part.box((face * 9, -side * 36, 151), (2, 3, 260), 'Alloy', .6)
        part.finish()


def portal(part, lower, compact=False):
    # Two fixed skins enclose each full-size leaf at the end of its travel.
    for side in (-1, 1):
        for x in (258, 307):
            part.box((x, side * 125, 152.5), (7, 94, 305), 'Graphite', 1.3)
        part.box((283, side * 175, 152.5), (55, 9, 305), 'Alloy', 1.2)
        part.box((313, side * 125, 155), (9, 94, 310), 'Alloy' if compact else 'Enamel', 2)
        if not compact:
            part.box((318, side * 83, 151), (3, 7, 298), 'Orange', .8)
    mount_x = 333 if lower else 376
    part.box((mount_x - 4, -152, 156), (8, 49, 312), 'Graphite', 1.2)
    part.box(((mount_x + 313) / 2, -152, 155), (mount_x - 313, 47, 310), 'Graphite', 1.5)
    part.box((284, 0, 317), (59, 360, 27), 'Graphite', 2)
    part.box((314, 0, 345), (12, 359, 53), 'Graphite' if compact else 'Enamel', 3)
    if not compact:
        part.box((321, 0, 326), (3, 276, 5), 'Orange', .6)
    part.text('B0  /  CENTRAL HUB' if lower else 'M3  /  CENTRAL SHAFT', (322, 0, 347), 15)


HEADHOUSE_SIDES = 8
HEADHOUSE_RADIUS = 405


def headhouse():
    part = Assembly('Headhouse')
    sides, radius = HEADHOUSE_SIDES, HEADHOUSE_RADIUS
    step = 360 / sides
    half = math.radians(step / 2)
    apothem = radius * math.cos(half)
    half_edge = radius * math.sin(half)
    angles = [i * step - step / 2 for i in range(sides)]

    def edge(index, inner_radius, outer_radius, bottom, top, material):
        a, b = angles[index], angles[(index + 1) % sides]
        part.prism([radial(r, angle)[:2] for r, angle in
                    ((inner_radius, a), (outer_radius, a), (outer_radius, b), (inner_radius, b))],
                   bottom, top, material)

    for index in range(sides):
        yaw = index * step
        for inner, outer, bottom, top, mat in (
                (radius - 24, radius + 5, 323, 407, 'Graphite'),
                (radius - 30, radius + 13, 407, 425, 'Alloy'),
                (radius - 48, radius - 4, 425, 439, 'Enamel')):
            edge(index, inner, outer, bottom, top, mat)
        if index:
            for inner, outer, bottom, top, mat in (
                    (radius - 24, radius + 5, 0, 112, 'Graphite'),
                    (radius - 17, radius - 9, 112, 323, 'Glass'),
                    (radius - 25, radius + 7, 107, 122, 'Alloy'),
                    (radius - 25, radius + 2, 313, 327, 'Alloy')):
                edge(index, inner, outer, bottom, top, mat)
            for z, height, mat in ((52, 54, 'Enamel'), (75, 12, 'Orange'), (362, 37, 'Enamel')):
                part.box(radial(apothem + 6, yaw, z), (6, 2 * half_edge - 48, height), mat, 2.8, yaw=yaw)
        a = angles[index]
        part.box(radial(radius - 9, a, 205), (31, 38, 410), 'Graphite', 3, yaw=a)
        part.box(radial(radius + 3, a, 198), (5, 23, 365), 'Alloy', 1, yaw=a)

    # Join the flat, shared portal to the octagonal frame with solid cheek walls.
    for side in (-1, 1):
        part.prism(hull([(307, side * 178), (326, side * 175), (374, side * 148), (376, side * 162)]),
                   0, 327, 'Graphite')
    part.box((347, 0, 320), (57, 246, 13), 'Graphite', 1.4)
    portal(part, False)
    for r, bottom, top, mat in (
            (radius - 20, 438, 453, 'Graphite'), (radius - 44, 453, 469, 'Alloy'),
            (radius - 67, 469, 481, 'Enamel')):
        part.prism([radial(r, angle)[:2] for angle in angles], bottom, top, mat)
    part.finish()


def station(lower, hub_asset='HubFrame', include_hub_riser=True):
    if not lower:
        headhouse()
        return
    part = Assembly(hub_asset)
    portal(part, lower, compact=not include_hub_riser)
    if not include_hub_riser:
        # The observation shaft already provides the enclosing glazing and collision liner.
        part.finish()
        return
    # Outer glazing alternates with load-bearing steel bays. The front two facets
    # run outside the parking pockets for the full-width sliding leaves.
    points = [radial(310,i*30+15) for i in range(12)]
    for index in range(12):
        a,b=points[index],points[(index+1)%12]
        yaw=45+index*30
        if index in (0,10,11):
            continue
        center=(a[0]+b[0])/2,(a[1]+b[1])/2
        def panel(z,width,height,depth,material,offset=0,shift=0):
            dx,dy,_=radial(offset,yaw)
            sx,sy,_=radial(shift,yaw+90)
            part.box((center[0]+dx+sx,center[1]+dy+sy,z),(depth,width,height),material,3,yaw=yaw)
        panel(56,163,114,26,'Graphite')
        panel(62,147,70,6,'Enamel',15)
        panel(79,145,15,7,'Orange',19)
        panel(50,43,16,7,'Alloy',19,-43)
        panel(218,154,202,8,'Glass')
        panel(117,164,10,25,'Alloy')
        panel(320,161,11,25,'Alloy')
        panel(360,166,73,26,'Graphite')
        panel(356,134,38,8,'Enamel',15)
        for shift in (-42,0,42):
            panel(356,26,12,6,'Black',20,shift)
    for index,(x,y,_) in enumerate(points):
        if index in (0,11):
            continue
        yaw = index*30+15
        heavy = index in (1,4,7,10)
        width=38 if heavy else 15
        part.box((x,y,209),(width,width,418),'Graphite',4,yaw=yaw)
        part.box((x,y,17),(width+13,width+13,34),'Alloy',3,yaw=yaw)
        if heavy:
            x0,y0,_=radial(326,yaw)
            part.box((x0,y0,201),(8,20,323),'Alloy',2,yaw=yaw)
            for z in (59,347):
                part.box((x0,y0,z),(9,25,19),'Orange',2,yaw=yaw)
    for side in (-1, 1):
        part.prism([(305, side * 174), (318, side * 176), (254, side * 230), (240, side * 225)],
                   0, 389, 'Graphite')
    # The legacy Hub riser extends into the ceiling collar.
    part.ring([(polygon_radius(293),396),(polygon_radius(293),1005),
               (polygon_radius(312),1005),(polygon_radius(312),396)],'Graphite')
    for yaw in range(0,360,30):
        part.box(radial(307,yaw,710),(24,20,600),'Alloy',2,yaw=yaw)
    for z in (409,560,835,989):
        part.ring([(polygon_radius(305),z-9),(polygon_radius(305),z+9),
                   (polygon_radius(318),z+9),(polygon_radius(318),z-9)],'Enamel',n=48)
    part.finish()


def signals():
    for powered in (False,True):
        part=Assembly('Powered' if powered else 'Standby')
        material='Cyan' if powered else 'Amber'
        delta=1.8 if powered else 0
        apothem = HEADHOUSE_RADIUS * math.cos(math.pi / HEADHOUSE_SIDES)
        for yaw in range(0, 360, 360 // HEADHOUSE_SIDES):
            part.box(radial(apothem + 6 + delta, yaw, 391), (4, 199, 6), material, 1, yaw=yaw)
        part.box((apothem + 6 + delta, 0, 320), (4, 229, 5), material, 1)
        part.finish()
        part=Assembly('HubPowered' if powered else 'HubStandby')
        part.box((343+delta,0,319),(4,245,5),material,1)
        part.finish()


def shaft():
    part=Assembly('Shaft')
    # The liner starts under the tower head and stays continuous behind the moving car.
    part.ring([(polygon_radius(306),-14),(polygon_radius(306),1816),
               (polygon_radius(320),1816),(polygon_radius(320),-14)],'Graphite',n=48)
    for yaw in range(0,360,30):
        part.box(radial(294,yaw,900),(15,13,1810),'Alloy',2,yaw=yaw)
        for z in range(110,1800,140):
            part.box(radial(284,yaw,z),(5,11,7),'Amber',.8,yaw=yaw)
    part.finish()


def panel():
    arrow = ((-2.25, -5.5), (2.25, -5.5), (2.25, 0), (6.5, 0), (0, 6),
             (-6.5, 0), (-2.25, 0))
    for name, direction in (('Console', -1), ('ConsoleUp', 1)):
        part = Assembly(name)
        part.box((0, 0, 0), (17, 45, 67), 'Graphite', 3)
        part.box((8.5, 0, 0), (4, 38, 59), 'Alloy', 2)
        part.box((11, 0, 15), (3, 31, 19), 'Black', 1)
        part.box((11, 0, -10), (3, 27, 28), 'Black', 2)
        profile = [(dy * direction, -6 + dz * direction) for dy, dz in arrow]
        points = [(x, py, pz) for x in (12.5, 14) for py, pz in profile]
        n = len(profile)
        part.add(points, [tuple(reversed(range(n))), tuple(range(n, 2 * n))] +
                 [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)], 'Label')
        part.finish()
    part = Assembly('COPButton')
    part.box((0, 0, 0), (16, 40, 37), 'Graphite', 3)
    part.box((8.5, 0, 0), (4, 34, 31), 'Alloy', 2)
    part.box((11, 0, 0), (3, 27, 24), 'Black', 2)
    part.finish()


if __name__ == '__main__':
    configure_export(sys.argv[sys.argv.index('--') + 1])
    collar()
    cabin()
    doors()
    station(False)
    station(True)
    signals()
    shaft()
    panel()
