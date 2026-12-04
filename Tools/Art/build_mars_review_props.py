"""Export the Mars control terminal, mechanical cradle, and creature effect meshes."""
import sys

from build_mars_surface_lift import Assembly, configure_export, radial

MATERIALS = ('ReviewDesk', 'IceEggShell', 'IceEggVeil')


def terminal(single_cradle=False):
    part = Assembly('ReviewTerminalSingleCradle' if single_cradle else 'ReviewTerminal')
    for side in (-1, 1):
        x = side * 105
        part.box((x, 9, 8), (64, 83, 16), 'Graphite', 5)
        part.box((x, 7, 45), (52, 63, 79), 'Graphite', 7, pitch=side * 9)
        part.box((x, -22, 46), (50, 10, 63), 'Enamel', 5, pitch=side * 9)
        part.box((x, -28, 50), (6, 3, 55), 'Cyan', 1, pitch=side * 9)
        part.box((side * 112, 42, 140), (22, 20, 65), 'Graphite', 4)
        part.box((side * 112, 34, 166), (23, 15, 19), 'Alloy', 2, yaw=-side * 14)
        part.box((side * 149, 0, 110), (22, 77, 20), 'ReviewDesk', 4)
    part.box((0, 13, 45), (139, 47, 80), 'Graphite', 6)
    part.box((0, -17, 57), (103, 15, 36), 'Black', 4)
    for x in range(-42, 43, 12):
        part.box((x, -26, 56), (4, 2, 24), 'Alloy', .65)
    part.box((0, 0, 97), (305, 113, 23), 'Graphite', 8)
    part.box((0, -1, 106), (287, 111, 9), 'ReviewDesk', 4)
    part.box((0, -56, 101), (265, 5, 17), 'Black', 3)
    if not single_cradle:
        for x in (-85, 85):
            part.box((x, -59, 102), (84, 1.4, 3.5), 'Cyan', .6)
        for x in (-87, 87):
            part.box((x, -21, 112), (82, 39, 4), 'Black', 3)
            for dx in (-27, -9, 9, 27):
                for y in (-31, -18):
                    part.box((x + dx, y, 115), (13, 8, 2.5), 'Alloy' if dx != 27 else 'Cyan', .8)
    # The raised guides leave the center clear for the elevator tray.
    part.box((0, -26, 111), (58, 47, 2), 'Black', 3)
    for y in (-37, -15):
        part.box((0, y, 114), (36, 6, 7), 'Graphite', 1.8)
    for side in (-1, 1):
        part.box((side * 24, -26, 116), (13, 42, 12), 'ReviewDesk', 2)
        part.box((side * 22, -43, 122), (10, 7, 4), 'Orange', .8)
        part.beam((side * 31, -26, 120), (side * 12, -26, 120), 2.7, 'Alloy', 8)
    part.box((0, -50, 116), (29, 7, 6), 'Graphite', 2)
    part.finish()


def clamp(side):
    part = Assembly('ReviewClampLeft' if side < 0 else 'ReviewClampRight')
    part.box((0, 0, 0), (12, 22, 9), 'Alloy', 2.3)
    part.box((0, 0, 7), (12, 17, 8), 'ReviewDesk', 1.7)
    for y in (-6, 6):
        part.box((-side * 6, y, 7), (13, 5, 6), 'Orange', 1)
        part.box((-side * 11, y, 5), (4, 5, 9), 'Graphite', 1)
    part.finish()


def tray():
    part = Assembly('ReviewCradleTray')
    part.box((0, 0, -2), (22, 14, 4), 'Alloy', 1)
    part.box((0, -6.5, -2.2), (18, 1.8, 1.9), 'Orange', .4)
    part.beam((0, 0, -24), (0, 0, -3.5), 4.4, 'Alloy', 12)
    part.beam((0, 0, -18), (0, 0, -12), 5.2, 'Graphite', 12)
    part.finish()


def ice_eggs():
    part = Assembly('ReviewIceEggCluster')
    rings = ((.17, 0), (.6, .04), (.85, .16), (1, .34), (.97, .51),
             (.82, .7), (.59, .85), (.34, .96), (.07, 1))
    for x, y, width, height in ((-46, -5, 25, 55), (0, -20, 31, 69), (50, 3, 26, 60),
                                (24, 30, 20, 46), (-23, 32, 19, 43)):
        vertices = [(x + dx + .16 * width * h, y + dy * .88, height * h)
                    for scale, h in rings for dx, dy, _ in (radial(width * scale, i * 30) for i in range(12))]
        shell = [tuple(reversed(range(12))), tuple(range(96, 108))]
        veil = []
        for ring in range(len(rings) - 1):
            faces = [(ring * 12 + i, ring * 12 + (i + 1) % 12,
                      (ring + 1) * 12 + (i + 1) % 12, (ring + 1) * 12 + i) for i in range(12)]
            (veil if ring in (3, 4) else shell).extend(faces)
        part.add(vertices, shell, 'IceEggShell')
        part.add(vertices, veil, 'IceEggVeil')
    part.finish()


def stun_star():
    part = Assembly('ReviewStunStar')
    star = [radial(11 if i % 2 == 0 else 5, 90 + 36 * i)[:2] for i in range(10)]
    part.prism(star, -2.7, 2.7, 'Amber')
    for index in range(10):
        a, b = star[index], star[(index + 1) % 10]
        part.beam((*a, 2.45), (*b, 2.45), 1.05, 'Label', 5)
    part.finish()


if __name__ == '__main__':
    configure_export(sys.argv[sys.argv.index('--') + 1], MATERIALS)
    terminal()
    terminal(single_cradle=True)
    clamp(-1)
    clamp(1)
    tray()
    ice_eggs()
    stun_star()
