"""Export the observation shaft FBXs in the lift's local centimetre frame."""
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_mars_surface_lift import Assembly, configure_export, radial, station

SHAFT_MATERIALS = ('Concrete', 'ConcreteAlt', 'Basalt', 'LinerSteel',
                   'WarmMark', 'CoolGuide', 'WarmGuide', 'ShaftGlazing',
                   'CavernBasalt', 'CavernBed')
TOP = 2800
PIT = -80
PORTAL_WIDTH = 178
PORTAL_TOP = 305
SIDES = 56
PORTAL_EDGES = 8
RIBS = tuple(range(336, TOP - 57, 238))
HUB_CLEAR_TOP = 420
SHROUD_RAIL_START = 540


def profile(r):
    """A continuous polygon, with exact edges at the two Hub portal jambs."""
    angle = math.asin(PORTAL_WIDTH / r)
    angles = [-angle + i * 2 * angle / PORTAL_EDGES for i in range(PORTAL_EDGES)]
    angles += [angle + i * (math.tau - 2 * angle) / SIDES for i in range(SIDES)]
    return [(r * math.cos(a), r * math.sin(a)) for a in angles]


def wall(name, r0, r1, finish, edge, cap_z):
    part = Assembly(name)
    faces = []
    count = SIDES + PORTAL_EDGES
    heights = (PIT, 0, PORTAL_TOP, TOP)
    p0, p1 = profile(r0), profile(r1)
    points = [(x, y, z) for p in (p0, p1) for z in heights for x, y in p]

    def at(layer, level, n):
        return (layer * len(heights) + level) * count + n % count

    slot_faces = {}
    def face(slot, keys):
        slot_faces.setdefault(slot, []).append([at(*key) for key in keys])

    for i in range(count):
        j = i + 1
        for level in range(len(heights)-1):
            if level == 1 and i < PORTAL_EDGES:
                continue
            slot = 'ConcreteAlt' if finish == 'Concrete' and i % 9 in (3,4,8) else finish
            face(slot, ((0,level,i),(0,level+1,i),(0,level+1,j),(0,level,j)))
            face(edge, ((1,level,j),(1,level+1,j),(1,level+1,i),(1,level,i)))
        # Radial returns close the annulus at the ends and across the jamb header/sill.
        for level, reverse in ((0,False),(3,True),(1,True),(2,False)):
            if level in (1,2) and i >= PORTAL_EDGES:
                continue
            keys = ((0,level,i),(0,level,j),(1,level,j),(1,level,i))
            face(edge, tuple(reversed(keys)) if reverse else keys)
    for i, reverse in ((0,False),(PORTAL_EDGES,True)):
        keys = ((0,1,i),(0,2,i),(1,2,i),(1,1,i))
        face(edge, tuple(reversed(keys)) if reverse else keys)

    # Use one vertex set for each section even when the material changes.
    for slot, slot_polys in slot_faces.items():
        faces.extend((slot, poly) for poly in slot_polys)
    vertex_start = len(part.vertices)
    part.vertices.extend(points)
    for slot, poly in faces:
        part.faces.append(tuple(vertex_start + i for i in reversed(poly)))
        part.slots.append(slot)

    part.prism(profile(r0 + 3), cap_z - 18, cap_z, edge)
    part.finish()


def connectors():
    part = Assembly('T3_Closures')
    # Seat the surface collar against the foundation and tie the Hub roof through both skins.
    for lo, hi, inner, outer in ((2740,2800,306,366),(960,1080,306,375)):
        part.ring([(inner,lo),(inner,hi),(outer,hi),(outer,lo)],'Basalt',n=64)
        for offset, width in ((6,11),(hi-lo-17,11)):
            z = lo + offset
            part.ring([(300,z),(300,z+width),(319,z+width),(319,z)],'LinerSteel',n=64)

    # The landing portal has its own solid side pockets. Keep this sill
    # below the panels and the shaft collar above their full height.
    part.box((322, 0, 314), (79, 356, 15), 'Graphite', 0)
    part.box((308, 0, -9), (106, 356, 18), 'Graphite', 0)
    part.finish()


def observation_shaft():
    glazing = Assembly('T3_Glazing')
    panes = profile(322)
    for i, start in enumerate(panes):
        end = panes[(i+1) % len(panes)]
        levels = ((-70, TOP-12),) if i >= PORTAL_EDGES else ((-70, 0), (PORTAL_TOP, TOP-12))
        for low, high in levels:
            glazing.add([(*start, low), (*end, low), (*end, high), (*start, high)], [(0, 1, 2, 3)], 'ShaftGlazing')
    glazing.finish()

    frame = Assembly('T3_Shroud')
    rail_start = SHROUD_RAIL_START
    for yaw in range(30,360,30):
        frame.box(radial(343, yaw, (TOP+rail_start)/2),
                  (34, 23, TOP-rail_start), 'Graphite', 3, yaw=yaw)
        side = radial(11.5, yaw + 90)
        vertices = []
        for z, inner, outer in ((HUB_CLEAR_TOP, 319, 322), (rail_start, 326, 360)):
            for r, sign in ((inner,-1), (outer,-1), (outer,1), (inner,1)):
                x, y, _ = radial(r, yaw)
                vertices.append((x + sign * side[0], y + sign * side[1], z))
        frame.add(vertices, [(0,3,2,1),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)], 'Graphite')
    for z in (608, 984, 1072, 1470, 1970, 2443, TOP-32):
        frame.ring([(320,z-9),(320,z+9),(368,z+9),(368,z-9)], 'LinerSteel', n=64)
    frame.finish()

    cavity = Assembly('T3_Cavern')
    samples = 52
    contours = ((1050, 910), (1145, 860), (1320, 821), (1530, 790), (1725, 856),
                (1970, 795), (2180, 731), (2420, 770), (2645, 709), (2794, 628), (2800, 335))
    vertices = []
    for row, (height, radius) in enumerate(contours):
        for i in range(samples):
            a = i*math.tau/samples
            wave = 44*math.sin(4*a+row*.35) + 35*math.sin(13*a-row*.75) + 19*math.cos(21*a+row)
            z = height + (17*math.sin(8*a+row*.65) if 0 < row < len(contours)-1 else 0)
            vertices.append(radial(radius + (wave if row < len(contours)-1 else 0), math.degrees(a), z))
    for row in range(len(contours)-1):
        for i in range(samples):
            j = (i+1) % samples
            a, b, c, d = (vertices[r*samples+k] for r, k in ((row,i),(row,j),(row+1,j),(row+1,i)))
            material = 'CavernBed' if (row*5+i*7) % 11 < 3 else 'CavernBasalt'
            cavity.add((a, b, c, d), [(0, 2, 1), (0, 3, 2)], material)
    for yaw in (11, 101, 191, 281):
        for z in (1215, 1625, 2050, 2460):
            cavity.box(radial(540, yaw, z), (165, 17, 16), 'Graphite', 2, yaw=yaw)
            cavity.box(radial(607, yaw, z-13), (43, 56, 31), 'LinerSteel', 3, yaw=yaw)
            cavity.box(radial(607, yaw, z-30), (35, 47, 6), 'WarmGuide', 1, yaw=yaw)
    cavity.finish()


def lower_observation_frame():
    frame = Assembly('T3_LowerShroud')
    # Reuse the exterior posts and hoop cross-sections. The +X pair stops on the
    # landing header and the bottom hoop ties in just below the landing deck.
    for yaw in range(30, 360, 30):
        bottom = -995 if yaw in (30, 330) else -1331
        height = SHROUD_RAIL_START - bottom
        frame.box(radial(343, yaw, bottom + height / 2), (34, 23, height), 'Graphite', 3, yaw=yaw)
    for z in (285, -45, -375, -705, -995, -1331):
        frame.ring([(320, z-9), (320, z+9), (368, z+9), (368, z-9)], 'LinerSteel', n=64)
    frame.finish()


def detail():
    part = Assembly('T3_Interior')
    for row, z in enumerate(RIBS):
        if z < HUB_CLEAR_TOP:
            continue
        part.ring([(296,z-17),(292,z-10),(292,z+10),(296,z+17),(320,z+17),
                   (320,z-17)],'Graphite',n=64)
        for dz in (-15,11):
            part.ring([(293.8,z+dz),(293.8,z+dz+4),(313,z+dz+4),(313,z+dz)],'LinerSteel',n=64)
        for yaw in range(0,360,90):
            part.box(radial(291,yaw,z),(2,40,13),'WarmMark',1,yaw=yaw)
            for offset in (-28,28):
                x,y,_ = radial(291,yaw)
                dx,dy,_ = radial(offset,yaw+90)
                part.beam((x+dx,y+dy,z), (x*.982+dx,y*.982+dy,z),3.7,'Alloy',6)
            # Floor references follow the rib module, labelled with the real distance below grade.
            if row % 2 == 0:
                height = z+59
                part.box(radial(311,yaw,height),(9,104,36),'Black',2,yaw=yaw)
                part.box(radial(305,yaw,height),(4,96,30),'Graphite',2,yaw=yaw)
                part.text(f'B  {(TOP-z)/100:04.1f} m',radial(302.5,yaw,height-7),
                          14,'Enamel',yaw=(yaw+180)%360)
                for offset, size in ((-41,12),(-34,7),(34,7),(41,12)):
                    x,y,_ = radial(302,yaw)
                    dx,dy,_ = radial(offset,yaw+90)
                    part.box((x+dx,y+dy,height),(1.8,2.8,size),'WarmMark',0,yaw=yaw)
    lo, hi = HUB_CLEAR_TOP, TOP-40
    half = (hi-lo)/2
    for yaw in (42,132,222,312):
        def along(r, y, z):
            x1,y1,_ = radial(r,yaw)
            x2,y2,_ = radial(y,yaw+90)
            return x1+x2,y1+y2,z

        # Cap, web, running flange, backing plates, parallel cable tray and conductors.
        for r, tangent, depth, span, mat in (
            (314,0,8,42,'Black'),(303,0,20,10,'Graphite'),(291,0,9,32,'LinerSteel'),
            (285,0,4,13,'Alloy'),(308,42,14,33,'Graphite'),(302,26,13,4,'LinerSteel'),
            (302,58,13,4,'LinerSteel'),(300,36,6,5,'Black'),(300,47,6,6,'WarmMark')):
            part.box(along(r,tangent,lo+half),(depth,span,2*half),mat,1,yaw=yaw)

        for row, z in enumerate(RIBS):
            if z < HUB_CLEAR_TOP:
                continue
            for tangent in (-22,22):
                part.box(along(307,tangent,z),(19,13,43),'Graphite',2,yaw=yaw)
            part.box(along(294,41,z+29),(7,43,7),'LinerSteel',1,yaw=yaw)
            if z > TOP-120:
                continue
            height = z + 113
            part.box(along(310,-48,height),(16,27,110),'Black',3,yaw=yaw)
            part.box(along(302,-48,height),(4,18,96),'Graphite',2,yaw=yaw)
            part.box(along(299,-48,height),(3,10,86),'WarmGuide' if (yaw==222 or row%4==0) else 'CoolGuide',2,yaw=yaw)
    part.finish()



if __name__ == '__main__':
    configure_export(sys.argv[sys.argv.index('--') + 1], SHAFT_MATERIALS)
    wall('T3_Liner', 316, 333, 'Concrete', 'LinerSteel', -44)
    observation_shaft()
    lower_observation_frame()
    wall('T3_CameraGuard', 299, 307, 'Black', 'Black', -34)
    connectors()
    detail()
    station(True, hub_asset='T3_HubPortal', include_hub_riser=False)
