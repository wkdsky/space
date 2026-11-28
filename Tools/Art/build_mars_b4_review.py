"""Export the B4 fuel cell and its carryable feedstock in centimetres."""
from pathlib import Path
import math
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_mars_surface_lift import Assembly, configure_export, radial


def fuel_cell():
    part = Assembly('B4FuelCell')
    part.box((0, 0, 13), (224, 191, 26), 'Graphite', 4)
    for x in (-85, 85):
        for y in (-75, 75):
            part.box((x, y, 103), (21, 19, 175), 'Enamel', 3)
    part.prism([radial(74, i * 22.5)[:2] for i in range(16)], 23, 73, 'Alloy')
    part.ring([(73, 71), (73, 190), (79, 190), (79, 71)], 'Glass', 24)
    part.prism([radial(63, i * 30)[:2] for i in range(12)], 54, 136, 'WarmMark')
    for z in (70, 185):
        part.ring([(69, z), (69, z + 14), (83, z + 14), (83, z)], 'LinerSteel', 24)
    part.ring([(46, 194), (84, 246), (92, 246), (55, 194)], 'Hazard', 12)
    part.ring([(84, 244), (84, 253), (94, 253), (94, 244)], 'Graphite', 12)
    part.box((83, 0, 157), (15, 54, 37), 'Graphite', 3)
    part.text('MFC-04', (92, 0, 157), 11)
    # A single lightning mark on the approach side of the funnel.
    outline = ((-7, 243), (7, 243), (1, 231), (9, 231), (-7, 214), (-3, 227), (-10, 227))
    part.add([(x, y, z) for x in (87, 91) for y, z in outline],
             [tuple(range(6, -1, -1)), tuple(range(7, 14))]
             + [(i, (i + 1) % 7, (i + 1) % 7 + 7, i + 7) for i in range(7)], 'Amber')
    part.finish()


def vermicake():
    part = Assembly('Vermicake')
    profiles = ((0, .82), (7, 1.), (15, .68), (21, .24))
    points = [(x * scale, y * scale * .72, z + 1.3 * math.sin(3 * angle))
              for z, scale in profiles for i in range(11)
              for angle in (i * 360 / 11,)
              for x, y, _ in (radial(18 + 2.5 * math.sin(i * 3.5), angle),)]
    faces = [tuple(range(10, -1, -1)), tuple(range(33, 44))]
    faces += [(11 * row + i, 11 * row + (i + 1) % 11, 11 * (row + 1) + (i + 1) % 11, 11 * (row + 1) + i)
              for row in range(3) for i in range(11)]
    part.add(points, faces, 'VermicakeSoil')
    for a, b in ((points[35], points[24]), (points[24], points[12]),
                 (points[41], points[30]), (points[30], points[19]), (points[34], points[35])):
        part.beam(tuple(v + d for v, d in zip(a, (0, 0, .24))),
                  tuple(v + d for v, d in zip(b, (0, 0, .24))), .41, 'Amber', 5)
    part.finish()


if __name__ == '__main__':
    configure_export(sys.argv[sys.argv.index('--') + 1], ('LinerSteel', 'WarmMark', 'VermicakeSoil'))
    fuel_cell()
    vermicake()
