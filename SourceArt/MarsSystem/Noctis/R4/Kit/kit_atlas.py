"""Noctis industrial stencil set. Run with Python + Pillow before exporting kit_mesh.py."""
from pathlib import Path
import random

OUT = Path(__file__).parent
TILES = {
    name: (16 + (i % 2)*1024, 16 + (i//2)*352, 984, 328, 2.4, .8)
    for i, name in enumerate(('SecA', 'SecB', 'SecC', 'SecD', 'Core01', 'Key'))
}
TILES.update(Hazard=(24, 1072, 2000, 160, 4, .32),
             Arrow=(20, 1264, 756, 756, 1.2, 1.2),
             Bay=(800, 1264, 756, 756, 3, 3))


def atlas():
    from PIL import Image, ImageDraw, ImageChops
    rng = random.Random(424)
    tex = Image.new('RGBA', (2048, 2048), (177, 167, 151, 0))
    bone, mustard, black = '#EDE6D5', '#FAB637', '#262931'
    colors = ('#FAAD35', '#64D8FD', '#FC622F', '#54E5BC', mustard, '#9FF3ED')
    # Each character uses the same 100 x 160 angular stencil grid.
    glyph = {
        'N': [(0,160),(0,0),(29,0),(70,91),(70,0),(100,0),(100,160),(70,160),(30,68),(30,160)],
        '2': [(0,30),(0,17),(17,0),(83,0),(100,17),(100,70),(31,112),(31,130),(100,130),(100,160),(0,160),(0,95),(69,53),(69,30)],
        '3': [(0,0),(82,0),(100,18),(100,65),(86,80),(100,95),(100,142),(82,160),(0,160),(0,130),(69,130),(69,95),(25,95),(25,65),(69,65),(69,30),(0,30)],
        '4': [(45,0),(77,0),(31,87),(59,87),(59,49),(89,49),(89,87),(100,87),(100,116),(89,116),(89,160),(59,160),(59,116),(0,116),(0,87)],
        'L': [(0,0),(31,0),(31,130),(100,130),(100,160),(0,160)],
        'I': [(5,0),(95,0),(95,30),(66,30),(66,130),(95,130),(95,160),(5,160),(5,130),(34,130),(34,30),(5,30)],
        'F': [(0,160),(0,0),(100,0),(100,30),(31,30),(31,66),(82,66),(82,96),(31,96),(31,160)],
        'T': [(0,0),(100,0),(100,30),(66,30),(66,160),(34,160),(34,30),(0,30)],
        'S': [(17,0),(100,0),(100,30),(31,30),(31,60),(82,67),(100,85),
              (100,142),(82,160),(0,160),(0,130),(68,130),(68,96),(17,88),
              (0,71),(0,17)],
        'E': [(0,0),(100,0),(100,30),(31,30),(31,64),(83,64),(83,93),(31,93),
              (31,130),(100,130),(100,160),(0,160)],
        'C': [(19,0),(100,0),(100,31),(32,31),(32,129),(100,129),(100,160),
              (19,160),(0,141),(0,19)],
        'A': [(0,160),(0,20),(20,0),(80,0),(100,20),(100,160),(69,160),(69,109),
              (31,109),(31,160)],
        'B': [(0,0),(81,0),(100,19),(100,65),(86,79),(100,93),(100,141),(81,160),
              (0,160)],
        'D': [(0,0),(72,0),(100,28),(100,132),(72,160),(0,160)],
        'O': [(20,0),(80,0),(100,20),(100,140),(80,160),(20,160),(0,140),(0,20)],
        'R': [(0,0),(81,0),(100,19),(100,83),(80,103),(100,160),(67,160),
              (48,104),(31,104),(31,160),(0,160)],
        '1': [(0,25),(41,0),(69,0),(69,130),(100,130),(100,160),(0,160),
              (0,130),(36,130),(36,38),(0,55)],
        'K': [(0,0),(31,0),(31,63),(43,63),(67,0),(100,0),(68,78),(100,160),
              (66,160),(43,95),(31,95),(31,160),(0,160)],
        'Y': [(0,0),(34,0),(50,61),(67,0),(100,0),(66,99),(66,160),(34,160),
              (34,99)],
        '-': [(8,63),(92,63),(92,95),(8,95)]
    }
    glyph['0'] = glyph['O']
    cuts = {
        'A': [(31,30,69,78),(46,-2,54,30)],
        'B': [(31,30,68,65),(31,95,68,130),(65,44,102,52),(66,108,102,116)],
        'D': [(31,30,68,130),(66,76,102,84)],
        'R': [(31,30,68,73),(66,45,102,53)],
        'O': [(31,30,68,130),(46,-2,54,162)],
        '0': [(31,30,68,130),(46,-2,54,162)]
    }
    transparent = (220, 210, 191, 0)
    for i, (name, (u, v, w, h, _, _)) in enumerate(TILES.items()):
        tile = Image.new('RGBA', (w, h), transparent)
        d = ImageDraw.Draw(tile)
        if i < 6:
            accent = colors[i]
            # Bracket and three skewed register marks repeat across all six labels.
            d.polygon([(30,288),(30,64),(60,34),(144,34),(144,51),(71,51),
                       (49,73),(49,288)], accent)
            d.rectangle((67,284,164,302), accent)
            for x in (819,860,901):
                d.polygon([(x,303),(x+16,280),(x+42,280),(x+26,303)], accent)
            code = ('SEC-N1','SEC-N2','SEC-N3','SEC-N4','N-LIFT','N-KEY')[i]
            scale = 1.10 if i < 5 else 1.28
            x0 = 492 - (len(code)*119-19)*scale/2
            for j, c in enumerate(code):
                factor = 1.04 if i < 4 and j >= 4 else 1
                def point(x, y):
                    return round(x0 + (119*j+x*factor)*scale), round(158 + (y-80)*1.18*factor)
                d.polygon([point(x, y) for x, y in glyph[c]], bone if i >= 4 or j < 4 else accent)
                for a,b,e,f in cuts.get(c, ()):
                    d.rectangle([point(a,b),point(e,f)], transparent)
        elif name == 'Hazard':
            d.rectangle((8,10,w-9,h-11), black)
            for x in range(20, w-160, 178):
                d.polygon([(x,137),(x+85,22),(x+171,22),(x+86,137)], mustard)
            for y in (10,143):
                d.rectangle((8,y,w-9,y+6), mustard)
        elif name == 'Arrow':
            for y, paint in [(42,bone),(352,mustard)]:
                d.polygon([(378,y),(667,y+214),(667,y+357),(378,y+150),
                           (89,y+357),(89,y+214)], paint)
        else:
            for sx in (-1,1):
                for sy in (-1,1):
                    def corner(x,y):
                        return 378+sx*(378-x),378+sy*(378-y)
                    d.polygon([corner(x,y) for x,y in [(26,64),(64,26),(220,26),
                       (220,51),(77,51),(51,77),(51,220),(26,220)]], mustard)
                    d.line([corner(80,80),corner(113,113)], bone, 11)
                    for t in (286,335):
                        d.line([corner(t,38),corner(t+26,38)], bone, 12)
        # Small paint chips and partial rake scratches break up the screened edge.
        alpha = tile.getchannel('A')
        tile_mask = alpha.copy()
        chips = ImageDraw.Draw(alpha)
        for _ in range(w*h//240):
            x, y = rng.randrange(w), rng.randrange(h)
            size = rng.choice((1,1,2,3,4))
            chips.ellipse((x,y,x+size,y+size//2), rng.randrange(145))
        for _ in range(w*h//6600):
            x,y = rng.randrange(w),rng.randrange(h)
            chips.line((x,y,x+rng.randint(5,38),y+rng.randint(-8,4)),rng.randrange(140),rng.randrange(1,3))
        # Slight ink-density variation. Keep the alpha channel sharply masked.
        for band in range(0,h,32):
            rect = (0,band,w,min(h,band+32))
            patch = tile.crop(rect).convert('RGB')
            noise = Image.frombytes('L',patch.size,rng.randbytes(patch.width*patch.height))
            shade = noise.point(lambda value: 224 + value//9).convert('RGB')
            tile.paste(ImageChops.multiply(patch,shade),rect)
        tile.putalpha(ImageChops.darker(alpha,tile_mask))
        tex.paste(tile,(u,v))
    tex.save(OUT/'T_N4_Stencil.png')


if __name__ == '__main__':
    atlas()
