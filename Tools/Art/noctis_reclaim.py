"""Noctis H. All dimensions follow the mine's local deck, in metres."""
import math
import numpy as np

SOLID, TRIM, LED = 'Reclaim', 'Detail', 'Signal'
ink, slate, steel, rim, white = '06090e','121922','293643','596975','b4b9b8'
ice, aqua, amber = 'bfdfff','16ecff','ff8b22'
sides=(-1,1)


def build_hub(add,box,sweep,data,external_rails=True):
    # Route the original enclosures and their lettering into separate draw
    # layers. Solid room parts stay in deck coordinates, including the west end.
    raw_add,raw_box=add,box
    group=None
    def layer(k):
        if not group or k not in (SOLID,TRIM,LED):return k
        return 'RH'+group+('Light' if k==LED else '')
    def add(k,v,f,c):raw_add(layer(k),v,f,c)
    def box(k,*args):raw_box(layer(k),*args)
    rng=np.random.default_rng(582)
    def block(x,y,z,l,w,h,c=slate,k=TRIM,tilt=0,yaw=0):
        box(k,(x,y,z),(l,w,h),c,yaw,tilt)

    def panel(x,X,y,Y,z,Z,c=slate,k=SOLID):
        block((x+X)/2,(y+Y)/2,(z+Z)/2,X-x,Y-y,Z-z,c,k)

    def beam(a,b,w,h,c,k=TRIM):
        d=np.subtract(b,a)
        block(*np.mean([a,b],axis=0),np.linalg.norm(d),w,h,c,k,
              math.atan2(d[2],math.hypot(*d[:2])),math.degrees(math.atan2(d[1],d[0])))

    def loft(rows,c,k=TRIM):
        n=len(rows[0])
        f=[]
        for j in range(len(rows)-1):
            for i in range(n):
                a,b=j*n+i,j*n+(i+1)%n
                f.extend(((a,b,b+n),(a,b+n,a+n)))
        end=n*(len(rows)-1)
        for i in range(1,n-1):
            f.extend(((0,i+1,i),(end,end+i,end+i+1)))
        add(k,np.vstack(rows),f,c)

    def chamfer(x,y,l,w,r):
        a,b=l/2,w/2
        return np.array([(x+i,y+j) for i,j in
            ((-a+r,-b),(a-r,-b),(a,-b+r),(a,b-r),(a-r,b),(-a+r,b),(-a,b-r),(-a,-b+r))])

    def casing(x,y,l,w,r,z,Z,c,k=TRIM,bevel=.05):
        rows=[]
        for d,h in ((bevel,z),(0,z+bevel),(0,Z-bevel),(bevel,Z)):
            rows.append([[a,b,h] for a,b in chamfer(x,y,l-2*d,w-2*d,r)])
        loft(rows,c,k)

    def outline(x,y,l,w,r,z,g,c,k=TRIM):
        pts=chamfer(x,y,l,w,r)
        for a,b in zip(pts,np.roll(pts,-1,axis=0)):
            beam((*a,z),(*b,z),g,.012,c,k)

    # The observation nose is the fixed datum. All new depth runs away from H.
    # A single walkable pane spans the two banks of live robot berths.
    panel(-122,-118,-10,10,4.56,5,steel)
    panel(-112,-109.5,-10,10,4.56,5,steel)
    for s in sides:
        panel(-118,-112,*sorted((s*4.5,s*10)),4.56,5,steel)
        sweep(SOLID,[[(x,y,5) for y in sorted((0,s*w))]
                     for x,w in [(-109.5,10),(-106,6.5)]],.44,steel)
    # Flush laminated floor. A single collision box sits on the four recessed steel ledges.
    panel(-118,-112,-4.5,4.5,4.88,5,'ffffff','DeckGlass')
    for s in sides:
        block(-115+2.92*s,0,4.745,.22,9,.26,slate)
        block(-115,4.42*s,4.745,5.6,.22,.26,slate)
        block(-115+2.82*s,0,4.84,.036,8.68,.028,'137082',LED)
        block(-115,4.32*s,4.84,5.6,.036,.028,'137082',LED)
        for j in sides:
            beam((-115+2.77*s,4.01*j,4.75),(-115+2.42*s,4.36*j,4.75),.16,.25,steel)
    # Continuous machined rebate with mitred corners. No stacked coplanar strips.
    rings=[(6.41,9.41,.32,5.008),(6.33,9.33,.30,5.034),(6.25,9.25,.29,5.034),
           (6.20,9.20,.28,5.023),(5.91,8.91,.23,5.023),(5.83,8.83,.21,4.996)]
    rows=[np.column_stack((chamfer(-115,0,l,w,r),np.full(8,z))) for l,w,r,z in rings]
    for a,b,c in zip(rows,rows[1:],[steel,rim,slate,ink,rim]):
        add(TRIM,np.vstack([a,b]),[(j,(j+1)%8,8+(j+1)%8) for j in range(8)]+
            [(j,8+(j+1)%8,8+j) for j in range(8)],c)
    for y in (-2.26,0,2.26):
        block(-115,y,4.79,5.80,.107,.165,slate)
        block(-115,y,4.875,5.69,.046,.008,rim)
        for s in sides:
            block(-115+s*2.75,y,4.73,.32,.23,.29,steel)
            block(-115+s*2.67,y,4.878,.13,.073,.005,aqua,LED)
    for i in range(6):
        for j in range(10):
            x,y=-121+2*i,-9+2*j
            if -118<x<-112 and abs(y)<5:continue
            edge=-118<x<-112 and abs(y)==5
            block(x,y+(.25*np.sign(y) if edge else 0),5.002,1.982,1.482 if edge else 1.982,.008,'899197')
            if not edge:block(x+.84,y+.88,5.009,.079,.022,.008,rim)
    for s in sides:
        for y in [-1,1,3,5,7]:
            block(-115+y,s*9.2,5.01,1.98,.034,.01,'ce8135')
        block(-121.55,4.6*s,5.01,.032,9.2,.01,'ce8135')

    for s in sides:
        for j in range(7):
            block(-115+(j-3)*.81,4.478*s,5.032,.43,.029,.011,'45aebd',LED)
        for x in (-117.96,-112.04):
            block(x,4.303*s,5.034,.071,.26,.02,aqua,LED)
    # Continuous visor, with planar facets sharing the same corner vertices.
    def visor(d,z):
        return [(-116,-10-d,z),(-109.5+.414*d,-10-d,z),(-106+d,-6.5-.414*d,z),
                (-106+d,6.5+.414*d,z),(-109.5+.414*d,10+d,z),(-116,10+d,z)]
    faces=[]
    for j in range(5):
        faces.extend(((j,j+1,j+7),(j,j+7,j+6)))
    add('Viewport',visor(0,5.44)+visor(.62,10.38),faces,'ffffff')
    for h,H,d,D,c in [(4.27,4.55,-.42,-.14,ink),(4.55,4.71,-.14,.07,slate),
                        (4.71,5.31,.07,.15,white),(5.31,5.48,.15,.07,ink),
                        (10.33,10.54,.70,.82,ink),(10.54,10.66,.82,.84,rim),
                        (10.66,11.56,.84,.40,white),(11.56,11.73,.40,.26,slate)]:
        a,b=visor(d,h),visor(D,H)
        for i in range(5):
            loft([[row[i],row[i+1],inner[i+1],inner[i]] for row,inner in
                  [(a,visor(-.48,h)),(b,visor(-.48,H))]],c,SOLID)
    for s in sides:
        beam((-116,10*s,5.22),(-116,10.65*s,10.67),.46,.55,ink,SOLID)
        beam((-116.08,10.22*s,5.22),(-116.08,10.87*s,10.72),.3,.36,white)
        for y in [2.6,5.65]:
            block(-105.26,y*s,10.45,.1,.57,.097,amber,LED)
            beam((-106.95,y*s,4.13),(-105.85,y*s,4.75),.4,.24,slate)
            block(-105.94,y*s,4.61,.12,.22,.11,amber,LED)
        for x in [-111.1,-114.3]:
            block(x,10.63*s,10.86,.09,.48,.61,slate)
    # Segmented perimeter cladding and corner hinge plates.
    for y in np.arange(-6,6.1,1.5):
        for x,z,angle in ((-105.88,5.02,1.44),(-105.45,11.25,2.024)):
            if z>9 and abs(y)<3.6:continue
            block(x,y,z,.50,1.462,.028,'909a9e',tilt=angle)
        block(-105.85,y,5.24,.023,1.39,.026,rim)
        for s in sides:block(-105.85,y+.61*s,5.12,.05,.044,.046,steel)
    for s in sides:
        for x in (-113,-110):
            beam((x-1.15,s*9.58,5.11),(x+1.15,s*9.58,5.11),.028,.052,amber,LED)
    # Shared soffit level, open from the gallery through the collector.
    panel(-122,-115.96,-10,10,10.5,11.36,slate)
    loft([[(x,y,z) for x,y,_ in visor(d,z)] for d,z in ((.25,10.42),(.25,11.35),(-.4,11.63))],steel,SOLID)
    for s in sides:
        x=-119
        for a,b in [(-122,-120.5),(-117.5,-116)]:
            block((a+b)/2,s*9.9,7.75,b-a,.32,5.5,white,SOLID)
        block(x,s*9.9,9.23,3,.32,2.54,white,SOLID)
        for j in sides:
            for dx,w,depth,c in [(1.6,.52,.72,ink),(1.60,.4,.82,white),(1.37,.1,.63,rim)]:
                block(x+j*dx,s*9.88,6.46,w,depth,2.92,c,SOLID)
            beam((x+1.41*j,s*9.88,7.48),(x+1.02*j,s*9.88,7.92),.74,.22,slate,SOLID)
            block(x+1.59*j,s*9.46,6.18,.072,.032,1.43,'ffda83',LED)
        block(x,s*9.88,8.06,3.77,.85,.44,slate,SOLID)
        block(x,s*9.88,8.09,1.52,.9,.105,ice,LED)
        block(x,s*9.88,5.016,2.62,.84,.032,rim)
        for x in np.arange(-120.5,-109,3):
            for y in (2.2,6.72):
                block(x,s*y,10.449,2.94,4.35,.105,white)
                block(x,s*y,10.367,2.5,.38,.08,ink)
                block(x,s*y,10.318,2.27,.16,.028,ice,LED)
            block(x-1.5,4.6*s,10.381,.16,9.18,.25,slate)
        for y in (.18,4.45,8.8):block(-116,y*s,10.29,12,.19,.22,slate)
    casing(-116,0,12,17,1.35,11.26,11.84,white,bevel=.22)
    # Continuous collision under the flush collector and the loam.
    panel(-178,-122,-22.5,22.5,4.56,5,ink)
    panel(-178.45,-122,-22.85,22.85,10.5,11.05,white)
    panel(-178.45,-178,-22.5,22.5,5,10.5,white)
    for y,Y in [(-22.5,-10),(10,22.5)]:
        panel(-122,-121.72,y,Y,5,10.5,white)
    for y,Y,spans in [(22.5,22.82,[(-178,-162.5),(-147.5,-122)]),(-22.82,-22.5,[(-178,-165),(-145,-122)])]:
        for a,b in spans:
            panel(a,b,y,Y,5,10.5,white)
            for z,h in [(5.32,.64),(8.1,.19),(10.3,.38)]:
                block((a+b)/2,(y+Y)/2,z,b-a,.43,h,steel)
            for x in np.arange((-178 if y<0 else a)+.24,b-.1,4.5):
                if x<a:continue
                block(x,(y+Y)/2,7.75,.19,.55,5.5,slate)
                block(x,(y+Y)/2,8.1,.086,.59,.08,amber,LED)
    # The existing truss heels begin at 8.92. Keep the opening below them
    # and retain the original global stud spacing on both surviving walls.
    panel(-165,-145,-28,-22.5,4.56,5,steel,'RHBay')
    panel(-165.30,-144.70,-28.32,-28,4.56,8.90,white,'RHBay')
    for a in (-165.30,-145):
        panel(a,a+.30,-28,-22.82,4.56,8.90,white,'RHBay')
    panel(-165.30,-144.70,-28.32,-22.82,8.90,9.28,slate,'RHBay')
    panel(-165,-145,-22.82,-22.5,8.90,10.5,white,'RHBay')
    block(-155,-22.66,10.30,20,.43,.38,steel)
    block(-155,-22.62,9.07,20,.49,.34,steel)
    for i in range(4):
        x=-147.5-5*i
        outline(x,-25.25,4.54,5.18,.24,5.012,.055,'5c9e96')
        block(x,-27.97,6.92,4.56,.06,3.50,steel)
        block(x,-27.927,6.94,4.28,.03,3.21,slate)
        block(x,-23.48,8.825,4.28,.46,.15,ink)
        for s in sides:
            block(x,-23.48+s*.111,8.74,3.88,.068,.024,ice,LED)
            block(x+s*2.32,-25.25,5.016,.07,5.22,.028,rim)
            block(x+s*2.26,-27.83,6.95,.14,.33,3.9,rim)
        for j in range(3):
            block(x+(j-1)*.32,-22.361,9.07,.22,.04,.055,aqua,LED)
    for y,Y in [(-22.5,-10),(10,22.5)]:
        for z,h in [(5.35,.7),(8.12,.22),(10.32,.32)]:
            block(-122.03,(y+Y)/2,z,.16,Y-y,h,steel)
        for a in np.arange(y+.14,Y,4.5):
            block(-122.09,a,7.75,.25,.18,5.5,slate)
    # Matching return panels in front of the escape link and the opposite wing.
    # Keep the lower edge behind the existing stair guard, outside both paths.
    for s in sides:
        block(-117.22,19.24*s,7.61,.25,9.22,5.84,steel)
        block(-119.59,19.24*s,10.51,4.94,9.22,.3,slate)
        block(-119.59,19.24*s,4.72,4.94,9.22,.26,ink)
        block(-119.59,14.72*s,9.54,4.94,.16,1.8,slate)
        block(-117.24,14.72*s,6.66,.26,.16,4,steel)
        for i in range(3):
            y=16.24+3*i
            block(-117.08,y*s,7.67,.19,2.93,4.32,white)
            block(-116.94,y*s,9.56,.15,2.34,.25,ink)
            block(-116.84,y*s,9.56,.052,1.98,.062,ice,LED)
            for j in sides:
                beam((-116.86,(y+j*1.37)*s,7.05),(-116.86,(y+j*.44)*s,5.55),.19,.24,steel)
                block(-116.94,(y+j*1.15)*s,9.06,.12,.069,.07,rim)
        for i in range(4):
            y=(14.74+i*3)*s
            block(-116.94,y,7.61,.28,.21,5.8,slate)
            block(-116.77,y,7.7,.088,.26,.57,ink)
            block(-116.715,y,7.7,.044,.12,.29,amber,LED)
    # Repeated dark steel    # Repeated dark steel trusses and cool, twin-strip luminaires.
    for i in range(12):
        x=-177.9+4.65*i
        block(x,0,10.33,.21,45,.35,steel)
        for j in range(10):
            y=-20.25+4.5*j
            block(x+2.29,y,10.32,3.95,.48,.19,ink)
            for s in sides:block(x+2.29,y+s*.115,10.21,3.78,.104,.04,'e6f5ff',LED)
        for y,s in [(-22.5,1),(22.5,-1)]:
            beam((x,y,8.92),(x,y+s*1.46,10.39),.21,.26,steel)
    for j in range(11):block(-150,-22.5+4.5*j,10.16,56,.22,.31,slate)
    for i in range(45):
        y=-22+i
        for j in range(16):
            block(-123.935+j*.125,y,5.006,.059,.981,.016,steel)
        block(-123,y-.48,5.011,2,.04,.022,rim)
    for x in (-123.97,-123,-122.03):
        block(x,0,5.015,.058,45,.029,rim)
    for y in (-18,-9,0,9,18):
        for s in sides:
            beam((-123.85,y+.29*s,5.019),(-123.51,y,5.019),.053,.014,'d98a3f')
    # A full-depth service recess, with separate docking cradles.
    panel(-162.5,-147.5,22.5,28.0,4.56,5,steel)
    panel(-162.8,-147.2,28.0,28.32,5,9,white)
    panel(-162.8,-147.2,22.5,28.32,9,9.45,slate)
    panel(-162.5,-147.5,22.5,22.82,9,10.5,steel)
    for x in (-162.65,-147.35):block(x,25.25,7,.3,5.5,4,white,SOLID)
    for i,x in enumerate((-150,-155,-160)):
        outline(x,25.25,4.56,5.29,.19,5.016,.072,'f09532')
        block(x,27.81,6.36,2.75,.36,2.72,steel)
        block(x,27.6,6.88,1.4,.08,.081,aqua,LED)
        block(x,25.25,8.94,3.47,.36,.081,ice,LED)
        for s in sides:
            block(x+1.45*s,25.25,5.014,.16,4.5,.023,ink)
            block(x+1.45*s,27.31,5.17,.33,.52,.34,'e57619')
    # Five recessed blower plenum faces, low dosing jets and overhead manifold.
    def tube(p,q,r,c,k=TRIM):
        axis=np.subtract(q,p)
        axis=axis/np.linalg.norm(axis)
        a=np.cross(axis,[0,1,0] if abs(axis[2])>.9 else [0,0,1])
        a/=np.linalg.norm(a)
        b=np.cross(axis,a)
        ring=[r*(a*math.cos(t)+b*math.sin(t)) for t in np.arange(12)*math.pi/6]
        loft([p+np.array(ring),q+np.array(ring)],c,k)
    for i in range(5):
        group=None
        y=-18+i*9
        for x,l,w,h,c in [(-177.94,.17,4.75,5.36,steel),(-177.81,.14,4.39,5.12,white),
                          (-177.72,.11,3.98,3.36,slate),(-177.65,.065,3.74,3.09,ink)]:
            block(x,y,7.73 if w>4 else 8.41,l,w,h,c)
        for j in range(9):
            block(-177.55,y,7.1+.32*j,.37,3.68,.092,rim,tilt=-.34)
        for s in sides:
            block(-177.68,y+s*1.74,6.17,.09,.36,.071,ink)
        block(-177.56,y,5.58,.54,2.2,1,steel,SOLID)
        for j in range(-3,4):
            tube((-177.32,y+.285*j,5.55),(-177.15,y+.285*j,5.55),.106,rim)
            block(-177.14,y+.285*j,5.55,.02,.132,.132,ink)
        group='Doser'
        tube((-177.08,y,9.61),(-177.08,y+2.62,9.61),.11,steel)
        tube((-177.08,y+2.62,9.61),(-177.08,y+2.62,5.69),.105,'cc691e')
        tube((-177.08,y+2.62,5.69),(-177.44,y+1.04,5.69),.105,rim)
    tube((-129,21.82,9.61),(-177.08,21.82,9.61),.253,'d77c29')
    tube((-177.08,21.82,9.61),(-177.08,-18.0,9.61),.242,'d77c29')
    tube((-129,21.82,6.95),(-129,21.82,9.61),.225,rim)
    for x in range(-176,-128,3):
        tube((x-.09,21.82,9.61),(x+.09,21.82,9.61),.31,steel)
        block(x,21.82,10.02,.097,.14,.82,steel)
    casing(-129,21.5,2.85,1.7,.2,5,6.55,white,SOLID)
    casing(-129,21.5,3,1.83,.18,6.46,6.71,'cc6218')
    tube((-129,21.5,6.7),(-129,21.5,7.09),.42,steel)
    loft([[(*p,z) for p in chamfer(-129,21.5,2*r,2*r,.32*r)]
          for r,z in [(.35,6.98),(.81,7.57),(.81,8.02)]],white)
    tube((-129,21.5,7.99),(-129,21.5,8.14),.88,'d2681a')
    block(-129,20.63,5.91,2.58,.075,1.11,ink)
    tube((-129,21.82,9.61),(-129.31,21.82,9.61),.29,steel)
    for h in (8.24,9.42):tube((-129,21.82,h),(-129,21.82,h+.12),.27,steel)
    for j in range(5):
        block(-129.92+.46*j,20.58,5.57,.32,.056,.065,amber if j==0 else aqua,LED)
    for j in range(6):
        block(-129.64+.238*j,20.574,5.32,.124,.038,.074,rim)
    for i in range(3):
        block(-129.86,20.58,5.82+.11*i,.45+.17*i,.06,.032,rim)
    for s in sides:
        block(-129+s*1.35,20.57,5.76,.12,.15,1.4,slate)
        block(-129+s*1.35,20.48,5.94,.054,.05,.61,amber,LED)
    group=None
    # Dark hangar, one open vehicle aperture. All player blocking is separate.
    panel(-122.5,-122,-6,6,0,4.57,ink)
    panel(-122,-109.8,-5.8,5.8,.003,.026,'101820',TRIM)
    panel(-111.1,-109.8,-5.9,5.9,-.46,0,slate)
    for s in sides:
        block(-116.1,s*5.72,2.28,12.4,.55,4.56,ink,SOLID)
        block(-110.2,s*4.52,2.27,.8,3.04,4.54,slate,SOLID)
        for j in range(6):
            x=-111.45-j*1.84
            outline(x,3.12*s,1.75,2.89,.19,.04,.054,'b29451')
            block(x,1.33*s,.036,.98,.075,.014,'c6973e')
            block(x,s*5.43,2.7,1.46,.04,.07,ice,LED)
        for x in np.arange(-109.4,-101.5,1.28):
            block(x,s*1.33,.035,.94,.074,.025,'d99732')
        for x in (-108,-105,-102):
            beam((x-.4,.57*s,.04),(x,0,.04),.084,.016,'c38b3b')
        for j in sides:
            a=(-109.5,(4.93+j*1.49)*s,.18)
            b=(-109.5,(4.93-j*1.49)*s,4.48)
            beam(a,b,.57,.53,ink,SOLID)
            beam(np.add(a,[.31,0,0]),np.add(b,[.31,0,0]),.08,.31,steel)
        block(-109.13,4.93*s,2.33,.22,.71,.71,rim)
        block(-108.99,4.93*s,2.33,.1,.48,.48,ink)
        for y,w,c in ((3.08,.39,steel),(2.82,.14,rim),(2.71,.09,ink)):
            block(-109.75,y*s,1.76,.87,w,3.52,c,SOLID)
        beam((-109.69,2.8*s,2.74),(-109.69,2.11*s,3.46),.94,.36,steel,SOLID)
        block(-109.27,3.02*s,1.03,.12,.08,.8,amber,LED)
        for x in (-120,-116,-112):
            block(x,s*5.99,2.24,3.94,.14,4.44,slate,SOLID)
            beam((x,s*6.07,.06),(x,s*9.44,4.51),.38,.47,steel,SOLID)
    block(-110.18,0,3.98,.82,6.1,1.15,slate,SOLID)
    block(-109.59,0,3.92,.42,5.76,.76,ink,SOLID)
    block(-109.33,0,3.91,.15,4.35,.19,aqua,LED)

    # Open switchbacks. Tread noses ride on smooth collision spans.
    def rail(a,b):
        a,b=np.array(a),np.array(b)
        for p in np.linspace(a,b,math.ceil(np.linalg.norm(b-a)/1.55)+1):
            block(*np.add(p,(0,0,.49)),.082,.082,1.06,steel,SOLID)
            block(*np.add(p,(0,0,.12)),.136,.136,.23,rim)
        for z,r,c in [(.1,.14,slate),(.54,.055,rim),(1.045,.092,steel)]:
            beam(a+[0,0,z],b+[0,0,z],r,r,c,SOLID)
        beam(a+[0,0,1.094],b+[0,0,1.094],.034,.014,rim)
        for p in np.linspace(a,b,math.ceil(np.linalg.norm(b-a)/2.9),endpoint=False):
            block(*np.add(p,(0,0,.21)),.127,.126,.067,aqua,LED)
    def flight(x,X,y,h,H,n):
        d=(X-x)/n
        sweep('Walk',[[[u,y-1.45,z],[u,y+1.45,z]] for u,z in ((x,h),(X,H))],.26,steel)
        for j in range(n):
            u=x+d*(j+.5)
            z=h+(H-h)*(j+.5)/n
            block(u,y,z-.19,d+.001,2.92,.38,steel)
            block(u+d/2-.032,y,z,.063,2.58,.021,rim)
            for s in sides:
                block(u,y+s*1.21,z+.013,d-.012,.074,.02,'d99036' if not j%4 else 'dbeaff',TRIM if j%4 else LED)
        for s in sides:
            b=y+1.398*s
            rail((x,b,h),(X,b,H))
            beam((x,b,h-.25),(X,b,H-.25),.18,.47,slate)
            beam((x,b,h-.1),(X,b,H-.1),.2,.089,rim)
    for s in sides:
        def landing(x,X,y,Y,z):
            block((x+X)/2,s*(y+Y)/2,z-.205,X-x,Y-y,.41,steel,SOLID)
            block((x+X)/2,s*(y+Y)/2,z-.443,X-x-.16,Y-y-.12,.09,ink)
        landing(-120.5,-117.5,9.96,14.55,5)
        flight(-117.5,-111,13.1*s,5,1.65,20)
        landing(-111,-108.1,6.45,14.55,1.65)
        flight(-108.1,-103,7.9*s,1.65,0,14)
        landing(-104.5,-102.94,6.45,9.35,0)
        for a,b,z in [((-120.45,10),(-120.45,14.5),5),
                      ((-117.5,10),(-117.5,11.7),5),((-111,14.5),(-108.15,14.5),1.65),
                      ((-108.15,14.5),(-108.15,9.29),1.65),((-111,11.7),(-111,6.5),1.65),
                      ((-111,6.5),(-108.1,6.5),1.65)]:
            rail((a[0],s*a[1],z),(b[0],s*b[1],z))
        if s<0:rail((-120.45,-14.5,5),(-117.5,-14.5,5))
        for x in (-110.65,-108.47):
            beam((x,s*7.23,-.24),(x,s*13.99,1.39),.23,.31,slate)
            beam((x,s*7.23,-.24),(x,s*7.23,1.36),.27,.29,steel)
        beam((-120,9.64*s,.04),(-120,14.21*s,4.74),.27,.36,slate)
        for x in (-120,-117.85):block(x,s*11.4,4.47,.23,5.94,.33,steel)
    # Level escape link off the left-hand landing when looking into the gallery.
    panel(-120.5,-117.5,14.55,24.16,4.59,5,steel)
    panel(-120.66,-117.34,14.55,23.65,8.5,8.78,slate)
    for s in sides:
        x=-119+1.54*s
        block(x,19.1,6.75,.18,9.1,3.5,white,SOLID)
        block(x,19.1,5.33,.24,9.1,.66,slate)
        block(x,19.1,5.63,.26,9.1,.062,aqua,LED)
        block(-119+s*1.18,19.14,5.01,.065,9.1,.018,amber,LED)
    for y in (14.68,17.59,20.5,23.41):
        for s in sides:block(-119+1.43*s,y,6.75,.19,.18,3.5,steel)
        block(-119,y,8.4,3.15,.31,.2,ink)
        block(-119,y,8.28,2.28,.14,.04,ice,LED)
    # Lower circulation round the outside of each switchback, clear of D1.
    for s in sides:
        # Follow the outside of the existing district ramp rail. Its deck drops
        # below this one, so neither the sill nor the upright may overhang it.
        edge=[(9.33,-105.0),(10.22,-105.0),(10.53,-105.6),(16.84,-107.35)]
        sweep(SOLID,[[[x,s*y,0] for x in (-108.13,X)] for y,X in (edge if s<0 else edge[::-1])],.38,steel)
        if s<0 and not external_rails:
            # Clip only the south exterior landing to the D1 stair stringer.
            sweep(SOLID,[[[x,y,0],[-108.13,y,0]] for x,y in
                         [(-111.09,-16.84),(-111.9,-14.54),(-112.48,-12.88)]],.38,steel)
            rail((-111.11,-16.78,0),(-107.41,-16.78,0))
        else:
            block(-110.42,s*15.69,-.19,4.58,2.3,.38,steel,SOLID)
            block(-112.28,s*14.44,-.19,2.36,3.12,.38,steel,SOLID)
            rail((-112.64,16.78*s,0),(-107.41,16.78*s,0))
        rail((-107.41,16.78*s,0),(-105.76,10.83*s,0))
        for y in (11.2,12.8,14.4,16.0):
            block(-107.58,s*y,.013,.52,.07,.022,amber,LED)
    panel(-146,-145,-10,10,0,4.6,slate)
    panel(-145,-130,-10,10,0,4.55,slate)
    # Access between the ramp toe and the second escape hatch.
    panel(-129,-128.6,-10,11.95,0,4.57,slate)
    for i in range(4):
        block(-126.2,-6.46+4*i,4.44,3.19,.12,.047,ice,LED)
    # The original H polygon and route sockets are the datum for the markings.
    for w,r,c in [(.13,3.6,ink),(.065,3.37,'b58648'),(.055,1.41,rim)]:
        outline(-100,0,2*r,2*r,.586*r,.018,w,c)
    for link in data('terrain')['sockets']:
        if link['from']!='H':continue
        x,y,z=link['lo']
        p=np.array([100-z,x,0])
        p/=np.linalg.norm(p)
        for i in range(3):
            for s in sides:
                a=np.array([-100,0,.018])+p*(7.84+i*.62)
                beam(a,a-.32*p+np.cross(p,[0,0,.39*s]),.076,.015,link['color'][1:])
    # The widened maze pass owns the exterior H socket perimeter only.
    for s in (sides if external_rails else []):
        for x,y,X,Y in [(-99.99,11.06,-95.67,11.06),
                         (-95.67,11.06,-94.07,9.46),(-90.66,6.06,-88.99,4.41),(-88.99,4.41,-88.99,1.75)]:
            rail((x,y*s,0),(X,Y*s,0))
    # Radial panel seams, anti-slip inserts, and the central vehicle marshalling ring.
    for i in range(8):
        a=math.pi*(i+.5)/4
        d=np.array([math.cos(a),math.sin(a),0])
        p=np.array([-100.,0,.01])
        for r in [4.21,9.54]:
            beam(p+d*r,p+d*(r+2.32),.036,.014,ink)
        for j in range(5):
            v=p+d*(7.08+j*.15)
            block(*v,.07,.46,.015,rim,yaw=math.degrees(a))
    for r in (5.25,9.3):
        outline(-100,0,2*r,2*r,r*.586,.013,.035,'404c55')
    # Faceted buttresses join the cliff and the platform skirt, clear of all ramps.
    def crag(x,y,w,d,z,h):
        pts=[]
        for t,r in ((0,.73),(.28,1),(.6,.9),(.87,.82),(1,.52)):
            pts.append([(x+w*r*math.cos(a)*rng.uniform(.82,1.1),y+d*r*math.sin(a)*rng.uniform(.82,1.1),
                         z+h*(t+rng.uniform(-.044,.044))) for a in np.arange(8)*math.pi/4])
        for row,row2 in zip(pts,pts[1:]):
            for j in range(8):
                k=(j+1)%8
                add(TRIM,[row[j],row[k],row2[k],row2[j]],[(0,1,2),(0,2,3)],rng.choice(['56251b','472018','6c2e1b','311713','823a23']))
        add(TRIM,pts[-1],[(0,i,i+1) for i in range(1,7)],'683522')
    for s in sides:
        # Move the old side buttresses under the new bed. Preserve the
        # sampling order so the visible rocks below H remain identical.
        for j in range(8):
            crag(-174+j*4.6,s*(9+rng.random()*1.7),5.2,3.45,-29,
                 29+rng.uniform(1,2) if s<0 or j<4 else 30)
        for i in range(5):
            crag(-116+i*4,s*5.4,5.8,4.8,-30,28.7)
    for i in range(6):crag(-183,-10+i*5,3.16,5,-8,28+rng.uniform(-2,5))
    for s in sides:
        # Recessed cliff returns, leaving the escape shaft and all bridge sockets free.
        if s<0:
            crag(-134,-17.5,3.16,3.76,-26,23.5+rng.uniform(0,5.6))
        else:
            for x in (-123,-118,-113):
                crag(x,36.8,3.16,3.76,-6.5,23.5+rng.uniform(0,5.6))
        for i in range(5):
            crag(-116+i*6,s*(23+rng.random()*3),4.63,5.62,-21,15+rng.uniform(0,1.5))
    # Loose soil and mineral flecks share a smooth collision bed. No props
    # divide the working area. Run furrows in the same direction as the jets.
    v=[]; f=[]
    for i,x in enumerate(np.linspace(-178,-124,127)):
        for j,y in enumerate(np.linspace(-22.5,22.5,193)):
            z=5.014+.044*(j%2)+.009*math.sin(x*2+y)+rng.uniform(-.01,.01)
            v.append((x,y,z))
            a=len(v)-1
            if i and j:f.extend(((a-194,a-1,a),(a-194,a,a-193)))
    add(TRIM,v,f,rng.uniform(.56,1.28,(len(v),1))*[.183,.072,.032])
    for i in range(220):
        x,y=rng.uniform(-177,-124.5),rng.uniform(-22.3,22.3)
        r=rng.uniform(.042,.128)
        base=[(x+r*math.cos(t),y+r*math.sin(t),5.022) for t in np.arange(5)*math.pi*.4]
        lit=i%7==0
        add(LED if lit else TRIM,base+[(x+.2*r,y,5.05+r*.73)],[(j,(j+1)%5,5) for j in range(5)],
            'ff8317' if lit else rng.choice(['482215','35160c','693820']))
    # Labels are baked as triangles on the cladding, never camera-facing text.
    from fontTools.ttLib import TTFont
    from fontTools.pens.basePen import BasePen
    import shapely as sh
    font=TTFont('C:/Windows/Fonts/bahnschrift.ttf')
    glyphs=font.getGlyphSet()
    cmap=font.getBestCmap()
    class Outline(BasePen):
        def _moveTo(self,p):self.path=[p]
        def _lineTo(self,p):self.path.append(p)
        def _qCurveToOne(self,c,p):
            a=np.array(self.path[-1])
            for t in (.33,.67,1):
                self.path.append((1-t)**2*a+2*t*(1-t)*np.array(c)+t*t*np.array(p))
        def _closePath(self):
            if len(self.path)>2:self.shape=self.shape.symmetric_difference(sh.Polygon(self.path).buffer(0))
    def label(text,p,width,across,up,c,k):
        names=[cmap[ord(t)] for t in text]
        unit=width/sum(glyphs[n].width+80 for n in names)
        start=-width/2
        for name in names:
            pen=Outline(glyphs)
            pen.shape=sh.Polygon()
            glyphs[name].draw(pen)
            for tri in sh.constrained_delaunay_triangles(pen.shape).geoms:
                v=[p+np.multiply(across,start+u*unit)+np.multiply(up,(z-720)*unit) for u,z in list(tri.exterior.coords)[:3]]
                add(k,v,[(0,1,2)],c)
            start+=unit*(glyphs[name].width+80)
    label('RECLAIM HUB',(-105.32,0,11.11),6.24,(0,-1,0),(-.49,0,1),ink,TRIM)
    # Four independently targetable districts are integrated into one sloping surface.
    # Touch volumes are authored from the very same transforms as the screen graphics.
    pads=[]
    def terminal(x,y,w,yaw,keys,title,main=False):
        a=math.radians(yaw)
        f=np.array([math.cos(a),math.sin(a),0])
        right=np.array([-f[1],f[0],0])
        h=.60
        up=f*math.cos(h)+np.array([0,0,math.sin(h)])
        normal=np.cross(up,right)
        origin=np.array([x,y,5.99])
        def uv(u,v,d=0):return origin+right*u+up*v+normal*d
        def plate(u,v,l,b,d,t,c,k=TRIM):
            block(*uv(u,v,d),b,l,t,c,k,h,yaw)
        for z,l,b,H,c,k in [(5.11,w-.14,.94,.22,ink,SOLID),(5.43,w-.46,.69,.53,steel,SOLID),
                           (5.72,w-.23,.91,.14,rim,TRIM)]:
            block(x,y,z,b,l,H,c,k,yaw=yaw)
        plate(0,0,w,1.17,-.153,.24,white,SOLID)
        plate(0,0,w-.17,1.05,-.019,.057,ink)
        plate(0,0,w-.25,.96,.012,.018,'03141d')
        for s in sides:
            plate(0,s*.465,w-.28,.012,.025,.007,aqua,LED)
            plate(s*(w/2-.047),0,.099,1.18,-.09,.27,rim)
        if title:label(title,uv(0,.315,.034),min(1.81,w-.54,len(title)*.176),right,up,ice,LED)
        cell=(w-.3)/len(keys)
        for i,key in enumerate(keys):
            u=cell*(i+.5-len(keys)/2)
            pads.append((key,uv(u,0,.044).tolist(),yaw,cell-.04))
            if i:plate(u-cell/2,0,.016,.82,.029,.009,'087784',LED)
            if main:
                label(key[-1],uv(u-.68,.225,.041),.16,right,up,ice,LED)
                path=data('routes')['main'][i]['walkSurface']
                pts=np.array([[a,c] for a,b,c in path])
                pts=(pts-(pts.min(0)+pts.max(0))*.5)/np.maximum(1,np.ptp(pts,axis=0))
                for j,(p,q) in enumerate(zip(pts,pts[1:])):
                    def xy(v):return uv(u+v[0]*1.23,-v[1]*.65,.042)
                    if np.linalg.norm(p-q)>.001:beam(xy(p),xy(q),.016,.016,aqua,LED)
                    if j%5==0:plate(u+p[0]*1.23,-p[1]*.65,.052,.044,.046,.012,ice,LED)
                for j in range(8):
                    plate(u+.74,.27-j*.058,.095+.052*math.sin(i+j),.02,.03,.007,'128599',LED)
            elif key.startswith('Tech'):
                v=.09 if i%3==1 else -.16
                for angle in range(4):
                    a=angle*math.pi/2
                    plate(u+.088*math.cos(a),v+.088*math.sin(a),.018 if angle%2==0 else .19,
                          .19 if angle%2==0 else .018,.037,.009,aqua,LED)
                if i%3!=2:
                    beam(uv(u+.095,v,.037),uv(u+cell-.095,.09 if i%3==0 else -.16,.037),.016,.016,aqua,LED)
            else:
                for j in range(6):
                    plate(u,-.31+j*.081,cell*(.41+.25*math.sin(i+j+1)),.022,.03,.011,'1596ac',LED)
                plate(u,.165,cell*.78,.024,.03,.012,aqua,LED)
    terminal(-107.53,0,7.7,0,['Assign'+s for s in 'ABCD'],'',True)
    for s,name,cap in [(-1,'Select','UNIT'),(1,'Recall','RECALL')]:
        terminal(-107.75,s*5.05,1.91,-18*s,[name],cap)
    group='Doser'
    label('PNEUMATIC FEED',(-128.81,20.566,6.21),1.93,(-1,0,0),(0,0,1),ice,LED)
    group=None
    label('EXIT  02',(-119,14.47,8.61),1.73,(-1,0,0),(0,0,1),aqua,LED)
    # Operators face +Y. Their left is +X. Recess the hopper into the upper shell.
    terminal(-109.36,-7.32,2.13,-49,['Make0'],'COMMAND')
    terminal(-110.24,7.68,3.05,59,['Crop','Plow','Split'],'FIELD OPS')
    casing(-114.2,8.57,4.36,1.80,.17,5.006,5.16,ink,SOLID)
    casing(-114.2,8.77,4.32,1.32,.13,5.14,6.02,white,SOLID)
    casing(-114.2,9.13,4.30,.64,.13,5.87,6.98,white,SOLID)
    block(-114.2,8.29,5.995,4.24,1.20,.13,white,SOLID)
    block(-114.2,7.68,5.973,4.15,.035,.058,steel)
    # Sleeves have actual depth. The query covers sit at their open mouths.
    for x in [-116.22,-114.855,-113.545,-112.18]:
        block(x,7.96,5.54,.155,.58,.80,white,SOLID)
    for j,(key,name,c) in enumerate([('BioFood','FOOD','15ef41'),('BioWater','WATER','139cff'),
                                     ('BioFertilizer','FERTILIZER','ff9906')]):
        group='Port' if j==2 else None
        x=-112.89-1.31*j
        block(x,8.099,5.541,1.16,.051,.78,'010204')
        for s in sides:
            block(x+.54*s,7.89,5.537,.079,.49,.78,steel)
            block(x+.535*s,7.628,5.535,.085,.055,.77,rim)
        block(x,7.873,5.85,1.065,.49,.137,slate)
        block(x,7.858,5.215,1.085,.54,.115,slate)
        block(x,7.636,5.268,1.05,.26,.097,rim,tilt=0)
        block(x,7.596,5.322,.71,.14,.017,c,LED)
        block(x,7.623,5.857,.96,.031,.115,ink)
        label(name,(x,7.604,5.86),len(name)*.076,(-1,0,0),(0,0,1),c,LED)
        pads.append((key,[x,7.533,5.568],90,1.04,math.pi/2,.59))
    group='Seal'
    casing(-115.51,7.595,1.16,.144,.043,5.155,5.935,steel,bevel=.023)
    block(-115.51,7.514,5.54,1.02,.028,.64,slate)
    for s in sides:
        for j in sides:
            tube((-115.51+.458*s,7.502,5.54+.266*j),(-115.51+.458*s,7.477,5.54+.266*j),.029,rim)
    for j in range(3):block(-115.51,7.488,5.44+.095*j,.57,.026,.038,steel)
    group=None
    # Local u across the face, v up the incline and d out toward the operator.
    h=1.02
    up=np.array([0,math.cos(h),math.sin(h)])
    normal=np.array([0,-math.sin(h),math.cos(h)])
    def face(x,v,d=0):return np.array([x,7.764,6.054])+up*v+normal*d
    def trim(x,v,w,l,d,b,c,k=TRIM):block(*face(x,v,d),l,w,b,c,k,h,90)
    for x,w in [(-112.214,.30),(-114.667,.248),(-116.16,.285)]:
        trim(x,.545,w,1.17,-.24,.50,white,SOLID)
    trim(-115.4,.536,1.42,1.155,-.235,.51,white,SOLID)
    block(-114.2,8.85,6.94,4.2,1.10,.135,white,SOLID)
    block(-114.2,8.83,6.489,4.08,.18,.81,ink)
    # Chamfered rim, dark throat and a small set of metal rollers deep inside.
    def lip(w,l,r,d):
        return np.array([face(-113.44+x,.537+v,d) for x,v in chamfer(0,0,w,l,r)])
    rings=[lip(2.39,1.159,.16,-.018),lip(2.32,1.113,.16,.064),lip(2.18,1.002,.16,.074),
           lip(2.09,.922,.124,.029),lip(1.57,.573,.085,-.545),lip(1.41,.459,.069,-.644)]
    for a,b,c in zip(rings,rings[1:],[white,rim,ink,'0b1117','141f29']):
        add(TRIM,np.vstack([a,b]),[(j,(j+1)%8,8+(j+1)%8) for j in range(8)]+
            [(j,8+(j+1)%8,8+j) for j in range(8)],c)
    trim(-113.44,.537,1.53,.53,-.672,.044,'010204')
    trim(-113.44,.991,1.86,.035,-.115,.042,slate)
    for v in (.402,.52,.638):tube(face(-114.1,v,-.595),face(-112.78,v,-.595),.044,slate)
    for s in sides:
        trim(-113.44+.894*s,.544,.043,.279,-.169,.028,'ffa336',LED)
        x=-114.2+s*2.136
        block(x,8.82,6.289,.081,1.068,1.196,steel)
        block(x+s*.05,8.86,6.312,.041,.898,.978,white)
        # A continuous dark side return carries the dogleg running light.
        profile=[(7.82,5.16),(8.48,5.16),(8.48,6.89),(8.25,6.89),(7.82,6.179)]
        loft([[(x+s*t,y,z) for y,z in profile] for t in (-.081,.066)],slate)
        beam((x+.08*s,8.338,6.732),(x+.08*s,7.979,6.136),.051,.045,aqua,LED)
        block(x+.08*s,7.979,5.764,.045,.044,.796,aqua,LED)
        block(x,8.719,5.41,.099,.984,.484,slate)
        for j in range(5):block(x+.06*s,8.72,5.24+j*.077,.036,.758,.028,rim)
    pads.append(('BioFeed',face(-113.44,.537,.093).tolist(),90,2.12,h,.97))
    trim(-115.40,.543,1.158,.939,.048,.063,ink)
    label('BIO  /  MODE',face(-115.40,.888,.087),.85,(-1,0,0),up,ice,LED)
    for v,key,title,c in [(.613,'BioSupply','FOOD + WATER','0bbcf4'),(.259,'BioCompost','FERTILIZER','ff9105')]:
        group='Port' if key=='BioCompost' else None
        trim(-115.40,v,1.032,.303,.114,.082,steel)
        trim(-115.40,v,1.003,.26,.161,.038,'081219')
        trim(-114.983,v,.061,.184,.186,.019,c,LED)
        label(title,face(-115.457,v,.189),.747,(-1,0,0),up,c,LED)
        pads.append((key,face(-115.40,v,.205).tolist(),90,1.026,h,.304))
    group='Doser'
    block(-129.3,20.565,5.968,1.26,.082,.317,steel)
    block(-129.3,20.518,5.968,1.114,.023,.194,ink)
    label('FERTILIZER',(-129.3,20.499,5.965),.869,(-1,0,0),(0,0,1),amber,LED)
    pads.append(('Doser',[-129,20.466,5.947],90,2.37,math.pi/2,1.03))
    group=None
    pads.append(('Spread',[-151,0,4.995],0,45,0,54))
    # One skill console, three connected branches, nine traceable pads.
    terminal(-114.2,-8.29,5.38,-90,['Tech%d%d'%(i,j) for i in range(3) for j in range(3)],'SKILL TREE')
    # A flared pedestal ties the display to the subframe under the glass.
    casing(-115,0,1.73,2.26,.19,5.001,5.135,steel,SOLID)
    casing(-115,0,1.562,2.07,.18,5.128,5.188,'155961',LED,bevel=.015)
    casing(-115,0,1.415,1.921,.15,5.17,5.765,slate,SOLID)
    for s in sides:
        block(-115+.71*s,0,5.49,.045,1.31,.356,rim)
        block(-115+.741*s,0,5.49,.02,1.045,.04,aqua,LED)
    loft([[(*p,z) for p in chamfer(-115,0,l,w,.16)]
          for l,w,z in [(1.41,1.91,5.64),(2.97,3.95,5.89)]],ink,SOLID)
    casing(-115,0,3.2,4.2,.25,5.89,6.05,steel,SOLID)
    outline(-115,0,3.19,4.19,.25,5.98,.048,aqua,LED)
    casing(-115,0,3.04,4.04,.22,6.042,6.076,'032028',bevel=.008)
    # Match all 56 x 34 workshop cells, including the empty perimeter.
    cell=.057
    for i in range(-17,18):
        block(-115+i*cell,0,6.08,.003 if i%4 else .006,56*cell,.004,'043a46',LED)
    for i in range(-28,29):
        block(-115,i*cell,6.08,34*cell,.003 if i%4 else .006,.004,'043a46',LED)
    for s in sides:
        for j,(caption,tint) in enumerate([('OFF','344152'),('RUN','12ef91'),('WAIT','ffa415'),
                                           ('READY','42a2ff'),('JAM','ff1207')]):
            y=s*(j-2)*.59
            block(-115-1.25*s,y-.205*s,6.083,.072,.072,.008,tint,LED)
            label(caption,(-115-1.21*s,y+.045*s,6.086),len(caption)*.073,(0,s,0),(s,0,0),ice,LED)
    for s in sides:
        block(-115,s*1.87,6.116,.42,1.87,.09,ink,tilt=.32,yaw=-90*s)
        up=(0,-s*math.cos(.32),math.sin(.32))
        label('WORKSHOP',(-115,s*1.891,6.174),1.17,(s,0,0),up,ice,LED)
    pads.append(('Make2',[-115,0,5.965],90,3.22,0,4.22))
    # Anchor for the live workshop projection. Keep the interaction pads separate.
    pads.append(('Make1',[-115,0,6.105],90,.5,0,.5))
    for i in range(5):
        label('0%d'%(i+1),(-177.62,-18+i*9,6.47),.54,(0,-1,0),(0,0,1),ink,TRIM)
    for i,x in enumerate((-150,-155,-160)):
        label('P0%d'%(i+1),(x,22.47,9.55),1.35,(-1,0,0),(0,0,1),ice,LED)
    # A sealed pouch uses the same mesh on the tray, in hand and on the ground.
    pack='Fertilizer'
    def seam(z,l,w):return [[a,b,z] for a,b in chamfer(0,0,l,w,min(.022,w*.24))]
    loft([seam(0,.194,.088),seam(.023,.224,.124),seam(.154,.222,.117),
          seam(.20,.201,.068),seam(.226,.209,.018)],'d98819',pack)
    for z,w in [(.012,.112),(.224,.022)]:
        block(0,0,z,.225,w,.018,slate,pack)
    for s in sides:
        block(0,.061*s,.091,.172,.008,.109,'112325',pack)
        block(0,.066*s,.053,.158,.003,.006,amber,pack)
        label('BIO',(.026*s,.068*s,.113),.087,(s,0,0),(0,0,1),ice,pack)
        label('FERTILIZER',(0,.068*s,.076),.139,(s,0,0),(0,0,1),white,pack)
        block(-.049*s,.068*s,.11,.006,.004,.037,'66c856',pack)
        for j in sides:
            block((-.049+.012*j)*s,.068*s,.12,.029,.005,.012,'66c856',pack,tilt=j*s*.65)
        for i in range(5):
            block(.087*s,.015*(i-2),.225,.007,.008,.01, rim,pack)
    # Beveled, translucent interactive covers. The underlying map stays visible.
    casing(0,0,1,1,.046,-.5,.5,'ffffff','Touch')
    # New pieces have local pivots at deck height. The statistics kiosk
    # and the incubators face +Y. Keep the ratio overlay independently lit.
    group='Swarm'
    casing(0,0,2.54,1.03,.16,0,.18,ink)
    casing(0,0,1.96,.68,.1,.17,.85,steel)
    for s in sides:
        block(1.08*s,0,.62,.17,.72,.97,white)
        block(1.08*s,.37,.60,.04,.022,.53,aqua,LED)
    angle=1.24
    vertical=np.array([0,-math.cos(angle),math.sin(angle)])
    out=np.array([0,math.sin(angle),math.cos(angle)])
    def screen(x,v,d):return np.array([x,0,1.44])+v*vertical+d*out
    def bezel(x,v,w,h,d,t,c,k=TRIM):
        block(*screen(x,v,d),h,w,t,c,k,angle,-90)
    bezel(0,0,2.93,1.51,0,.25,white)
    bezel(0,0,2.78,1.42,.135,.052,ink)
    bezel(0,0,2.65,1.29,.17,.025,'02142f')
    for v in (-.57,.31,.57):bezel(0,v,2.49,.013,.19,.01,aqua,LED)
    label('SWARM  /  CENSUS',screen(0,.445,.20),1.97,(1,0,0),vertical,ice,LED)
    for i,title in enumerate(('SWARM','LARVAE','ADULTS')):
        v=.155-i*.235
        label(title,screen(-.84,v,.20),.65,(1,0,0),vertical,aqua,LED)
        label('---',screen(-.18,v,.20),.33,(1,0,0),vertical,ice,LED)
    bezel(.22,-.125,.012,.75,.193,.012,aqua,LED)
    label('RATIO',screen(.75,.12,.20),.57,(1,0,0),vertical,ice,LED)
    group='Ratio'
    label('3 : 7',screen(.75,-.14,.20),.63,(1,0,0),vertical,'68ff94',LED)
    for j in range(10):bezel(.367+.085*j,-.394,.065,.072,.20,.012,amber if j<3 else aqua,LED)

    group='Nursery'
    for z,Z,r,c in [(0,.25,1.65,ink),(.21,.67,1.57,steel),(.64,.79,1.48,white),
                    (.78,.90,1.33,ink),(2.87,3.04,1.4,ink),(3,3.26,1.51,white),(3.24,3.43,1.26,steel)]:
        casing(0,0,2*r,2*r,.41,z,Z,c,bevel=.036)
    tube((0,0,.87),(0,0,2.90),1.24,'63ff96','RHGlass')
    for z in (.91,2.85):tube((0,0,z-.036),(0,0,z+.036),1.29,'2af497',LED)
    for s in sides:
        for t in sides:
            block(s*1.11,t*1.11,1.88,.24,.24,2.36,steel,yaw=45)
            block(s*1.12,t*1.25,1.88,.065,.038,1.74,'42e499',LED)
        block(s*1.24,1.39,.49,.18,.35,.5,white)
        for i in range(5):block(s*.94,1.58,.30+i*.071,.28,.04,.026,ink)
    # Rear spine and suspended seed capsules show through the green vessel.
    tube((0,-.83,.86),(0,-.83,2.9),.22,steel)
    for j in range(7):
        t=math.tau*j/7
        x,y=.69*math.cos(t),.56*math.sin(t)
        z=1.63+.35*math.sin(2*t)
        tube((x,y,.86),(x,y,z),.044,rim)
        for i in range(5):
            a=(x+.08*math.cos(i*.7),y,z+i*.096)
            b=(x+.08*math.cos((i+1)*.7),y,z+(i+1)*.096)
            tube(a,b,.12+.034*math.sin(i*.8),'a6e17b')
    block(0,1.61,.38,1.22,.31,.72,rim)
    block(0,1.78,.29,.99,.04,.55,ink)
    block(0,1.81,.54,.88,.02,.032,'6bffac',LED)
    block(0,1.47,1.09,1.28,.25,.55,slate)
    label('INCUBATE',(0,1.605,1.11),.98,(1,0,0),(0,0,1),ice,LED)

    group='Composter'
    orange='e77015'
    casing(0,0,3.58,3.45,.28,0,.32,ink)
    casing(0,0,3.23,3.16,.29,.27,2.23,orange)
    casing(0,0,3.39,3.31,.27,2.18,2.42,steel)
    for s in sides:
        x=s*.81
        tube((x,0,2.4),(x,0,3.22),.70,slate)
        tube((x,0,3.18),(x,0,3.37),.76,orange)
        for z in (2.59,2.83,3.07):tube((x,0,z),(x,0,z+.05),.716,amber,LED)
        block(1.34*s,1.44,1.23,.3,.4,1.94,steel)
        block(1.34*s,1.65,1.41,.06,.022,1.06,amber,LED)
        for i in range(7):block(.71*s,1.60,.49+i*.08,.66,.06,.039,ink)
    block(0,1.6,1.48,2.19,.14,.74,ink)
    label('AUTO  /  FEED',(0,1.69,1.63),1.78,(1,0,0),(0,0,1),amber,LED)
    for i in range(12):block(-.88+.16*i,1.69,1.31,.11,.02,.09,'36ff8a',LED)
    group='Return'
    green='119555'
    # Sealed transfer through the west return, then a separate header
    # behind the blower outlets, spaced clear of the overhead yellow main.
    path=[(-162.5,-26.5,6.95),(-162.5,-27.34,6.95),(-162.5,-27.34,7.96),
          (-166,-27.34,7.96),(-166,-22.08,7.96),(-176.54,-22.08,7.96),(-176.54,18,7.96)]
    for p,q in zip(path,path[1:]):
        tube(p,q,.158,green)
        u=np.subtract(q,p)
        u=u/np.linalg.norm(u)
        for d in np.arange(0,np.linalg.norm(np.subtract(q,p)),2.46):
            tube(p+u*(d-.11),p+u*(d+.11),.194,steel)
            tube(p+u*(d-.033),p+u*(d+.033),.199,'32d988',LED)
    for y in range(-18,19,9):
        tube((-176.54,y,7.96),(-177.49,y,7.96),.131,green)
        tube((-176.91,y,7.96),(-177.05,y,7.96),.173,steel)
    group='Fan'
    for s in sides:
        block(.341,s*1.74,1.17,.046,.36,.071,amber,LED)
        block(.47,s*1.91,3.41,.06,.053,2.96,aqua,LED)
    for j in range(9):block(.30,0,2.21+.32*j,.055,3.47,.048,'0b99ac',LED)
    for j in range(7):block(.88,.285*(j-3),.55,.03,.09,.09,'72ffb4',LED)

    # Turner pivots match the parked chassis (axle frame 78 cm above grade).
    group='Push'
    casing(0,0,1.36,1.06,.16,-.27,.02,steel)
    casing(-.15,0,.85,.92,.1,.01,.31,orange)
    for j in range(6):block(-.44+j*.107,0,.317,.043,.64,.019,ink)
    for s in sides:
        y=s*.49
        tube((-.42,y,-.52),(-.42,y+s*.23,-.52),.254,ink)
        tube((-.42,y+s*.23,-.52),(-.42,y+s*.26,-.52),.159,rim)
        beam((-.42,y,-.52),(-.30,y,-.09),.095,.09,steel)
        # Both ends are usable by the original reverse push controls.
        for t in sides:
            beam((.50*t,.38*s,-.1),(1.38*t,.38*s,.49),.071,.07,rim)
            tube((1.38*t,.11*s,.49),(1.38*t,.41*s,.49),.049,ink)
        block(.64,y,-.15,.084,.084,.15,amber)
    for t in sides:tube((t*1.38,-.38,.49),(t*1.38,.38,.49),.035,orange)
    group='Track'
    casing(0,0,2.94,1.57,.25,-.19,.26,steel)
    casing(.71,0,1.32,1.53,.14,.23,.76,orange)
    for i in range(7):block(.34+.12*i,0,.77,.064,1.07,.035,ink)
    for s in sides:
        y=.954*s
        for j in range(4):
            x=-.91+.525*j
            tube((x,y-.21,-.43),(x,y+.21,-.43),.304,ink)
            tube((x,y-.22,-.43),(x,y+.22,-.43),.219,rim)
            tube((x,y-.235,-.43),(x,y+.235,-.43),.129,orange)
        for j in range(11):
            for z in (-.73,-.13):block(-.91+.1575*j,y,z,.143,.48,.09,slate)
        for t,x in [(-1,-.91),(1,.665)]:
            for a in np.arange(-4,5)*math.pi/10:
                block(x+t*.30*math.cos(a),y,-.43+.30*math.sin(a),.089,.48,.104,steel,tilt=t*a)
        beam((-1.19,s*.59,.24),(-1.19,s*.59,1.58),.097,.099,white)
        block(-.1,s*.93,.073,2.67,.53,.182,orange)
        block(.95,s*.92,.184,.43,.32,.07,ice)
    block(-1.19,0,1.58,.13,1.30,.15,white)
    block(-.61,0,.32,.68,.84,.16,ink)
    block(-.968,0,.70,.15,.85,.84,slate,tilt=-1.47)
    # One pickup head per tier. The two rows have staggered teeth.
    for group,rows,r,w,tooth in [('Single',1,.232,1.25,.045),('Wide',1,.263,2.20,.067),
                                 ('Twin',2,.233,2.33,.095),('Giant',1,.345,2.60,.152)]:
        for row in range(rows):
            x=.46+row*.73
            z=-.77+r+tooth
            tube((x,-w/2,z),(x,w/2,z),r,steel)
            for s in sides:
                y=s*(w/2+.036)
                tube((x,y-.054,z),(x,y+.054,z),r*1.1,orange)
                beam((x,y,z),(x-.26,y,-.12),.071,.081,rim)
            for i in range(10):
                for j in range(8):
                    a=math.tau*(i+.5*((row+j)%2))/10
                    block(x+(r+tooth*.39)*math.cos(a),w*(j-3.5)/8,z+(r+tooth*.39)*math.sin(a),
                          tooth*1.22,w*.086,.076 if rows==2 else .101,white if i%2 else rim,tilt=a)
    group=None
    return pads
