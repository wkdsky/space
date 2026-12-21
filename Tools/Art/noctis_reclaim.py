"""Noctis H. All dimensions follow the mine's local deck, in metres."""
import math
import numpy as np

SOLID, TRIM, LED = 'Reclaim', 'Detail', 'Signal'
ink, slate, steel, rim, white = '06090e','121922','293643','596975','b4b9b8'
ice, aqua, amber = 'bfdfff','16ecff','ff8b22'
sides=(-1,1)


def build_hub(add,box,sweep,data):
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

    # Solid deck above the berths. Only the outbound lane beyond the lintel is glazed.
    panel(-146,-109.5,-10,10,4.56,5,steel)
    x0,x1,r=-109.20,-108.16,2.20
    for a,b in [(-109.5,x0),(x1,-106)]:
        panel(a,b,-r,r,4.56,5,steel)
    for s in sides:
        sweep(SOLID,[[(x,y,5) for y in sorted((s*r,s*w))]
                     for x,w in [(-109.5,10),(-106,6.5)]],.44,steel)
    panel(x0,x1,-r,r,4.97,5,'ffffff','DeckGlass')
    for d,w,z,c,k in [(.065,.16,5.006,ink,TRIM),(.085,.073,5.013,rim,TRIM),
                      (.012,.018,5.016,aqua,LED)]:
        outline((x0+x1)/2,0,x1-x0+2*d,2*(r+d),.045,z,w,c,k)
    for x in (x0-.032,x1+.032):
        block(x,0,4.78,.08,2*r-.016,.43,ink)
    for s in sides:
        block((x0+x1)/2,s*(r+.032),4.78,x1-x0,.08,.43,ink)
    # Flush service panels between the operator stations and the field.
    for x in np.arange(-121.25,-109.5,2):
        for y in (-4,-2,0,2,4):
            block(x,y,5.003,1.982,1.982,.008,'45515c')
            for dx in (-.86,.86):
                block(x+dx,y+.85,5.01,.083,.024,.008,slate)

    # Continuous visor, with planar facets sharing the same corner vertices.
    def visor(d,z):
        return [(-116,-10-d,z),(-109.5+.414*d,-10-d,z),(-106+d,-6.5-.414*d,z),
                (-106+d,6.5+.414*d,z),(-109.5+.414*d,10+d,z),(-116,10+d,z)]
    faces=[]
    for j in range(5):
        faces.extend(((j,j+1,j+7),(j,j+7,j+6)))
    add('Viewport',visor(0,5.44)+visor(.62,8.88),faces,'ffffff')
    for h,H,d,D,c in [(4.27,4.55,-.42,-.14,ink),(4.55,4.71,-.14,.07,slate),
                        (4.71,5.31,.07,.15,white),(5.31,5.48,.15,.07,ink),
                        (8.83,9.04,.70,.82,ink),(9.04,9.16,.82,.84,rim),
                        (9.16,10.06,.84,.40,white),(10.06,10.23,.40,.26,slate)]:
        a,b=visor(d,h),visor(D,H)
        for i in range(5):
            loft([[row[i],row[i+1],inner[i+1],inner[i]] for row,inner in
                  [(a,visor(-.48,h)),(b,visor(-.48,H))]],c,SOLID)
    for s in sides:
        beam((-116,10*s,5.22),(-116,10.65*s,9.17),.46,.55,ink,SOLID)
        beam((-116.08,10.22*s,5.22),(-116.08,10.87*s,9.22),.3,.36,white)
        for y in [2.6,5.65]:
            block(-105.26,y*s,8.95,.1,.57,.097,amber,LED)
            beam((-106.95,y*s,4.13),(-105.85,y*s,4.75),.4,.24,slate)
            block(-105.94,y*s,4.61,.12,.22,.11,amber,LED)
        for x in [-111.1,-114.3]:
            block(x,10.63*s,9.36,.09,.48,.61,slate)
    # Segmented perimeter cladding and corner hinge plates.
    for y in np.arange(-6,6.1,1.5):
        for x,z,angle in ((-105.88,5.02,1.44),(-105.45,9.75,2.024)):
            if z>9 and abs(y)<3.6:continue
            block(x,y,z,.50,1.462,.028,'909a9e',tilt=angle)
        block(-105.85,y,5.24,.023,1.39,.026,rim)
        for s in sides:block(-105.85,y+.61*s,5.12,.05,.044,.046,steel)
    for s in sides:
        for x in (-113,-110):
            beam((x-1.15,s*9.58,5.11),(x+1.15,s*9.58,5.11),.028,.052,amber,LED)
        for x in (-122,-118,-114,-111):
            block(x,s*5.43,5.016,1.65,.057,.015,rim)
        for i in range(5):
            x=-119.8+2.1*i
            block(x,s*7.17,5.023,.044,2.14,.01,steel)
            block(x+.35,s*7.17,5.03,.39,.055,.012,rim)
    # Deckhouse, end walls, independent recessed hatches and rear field entrance.
    panel(-146,-115.96,-10,10,9,9.86,slate)
    panel(-146,-145.62,-10,10,5,9,steel)
    loft([[(x,y,z) for x,y,_ in visor(d,z)] for d,z in ((.25,8.92),(.25,9.85),(-.4,10.13))],steel,SOLID)
    for s in sides:
        openings=[-119]+([-131] if s<0 else [])
        end=-146
        for x in sorted(openings):
            block((end+x-1.5)/2,s*9.9,7,x-1.5-end,.32,4,steel,SOLID)
            block(x,s*9.9,8.48,3,.32,1.04,steel,SOLID)
            end=x+1.5
            for j in sides:
                for dx,w,depth,c in [(1.6,.52,.72,ink),(1.60,.4,.82,white),(1.37,.1,.63,rim)]:
                    block(x+j*dx,s*9.88,6.46,w,depth,2.92,c,SOLID)
                beam((x+1.41*j,s*9.88,7.48),(x+1.02*j,s*9.88,7.92),.74,.22,slate,SOLID)
                block(x+1.59*j,s*9.46,6.18,.072,.032,1.43,amber,LED)
            block(x,s*9.88,8.06,3.77,.85,.44,slate,SOLID)
            block(x,s*9.88,8.09,1.52,.9,.105,ice,LED)
            block(x,s*9.88,5.016,2.62,.84,.032,rim)
        block((end-116)/2,s*9.9,7,-116-end,.32,4,steel,SOLID)
        for x in range(-144,-116,2):
            if min(abs(x-o) for o in openings)<2.6:continue
            for h,d,c in ((6.31,2.30,'818b90'),(8.29,1.18,white)):
                block(x,s*9.72,h,1.96,.12,d,c)
            block(x,s*9.59,5.22,1.98,.22,.44,slate)
            for z in (5.24,7.65):block(x,s*9.44,z,.44,.035,.048,amber,LED)
        for x in (-142,-136,-126,-122):
            block(x,9.62*s,7,.36,.56,4,slate,SOLID)
            beam((x,s*9.52,8.08),(x,s*8.57,8.96),.32,.34,rim)
            block(x,s*10.12,7.23,.71,.48,5.32,slate)
            block(x,s*10.39,7.23,.45,.09,4.92,white)
        for x in np.arange(-144,-108,3):
            for y in (2.2,6.72):
                block(x,s*y,8.949,2.94,4.35,.105,'8e989e')
                block(x,s*y,8.867,2.5,.38,.08,ink)
                block(x,s*y,8.818,2.27,.16,.028,ice,LED)
            block(x-1.5,4.6*s,8.881,.16,9.18,.25,slate)
            block(x-1.5,4.6*s,8.744,.074,9.18,.035,rim)
        for y in (.18,4.45,9.04):block(-128,y*s,8.79,34,.19,.22,slate)
        for x in np.arange(-144,-109,2):
            block(x,s*7.42,5.006,1.96,4.22,.014,'47545d')
            block(x,s*8.88,5.017,1.94,.041,.013,'be7934')
    # Broad matte roof shoulders and raised, recessed equipment spine.
    casing(-127.5,0,34.6,17,1.35,9.76,10.34,white,bevel=.22)
    casing(-128,0,31,13,1.14,10.28,10.70,ink,bevel=.15)
    for x in range(-142,-112,3):
        block(x,0,10.69,2.9,12.65,.19,steel)
        for s in sides:block(x,s*5.6,10.81,2.37,.9,.1,slate)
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
        for a,b,z in [((-120.45,10),(-120.45,14.5),5),((-120.45,14.5),(-117.5,14.5),5),
                      ((-117.5,10),(-117.5,11.7),5),((-111,14.5),(-108.15,14.5),1.65),
                      ((-108.15,14.5),(-108.15,9.29),1.65),((-111,11.7),(-111,6.5),1.65),
                      ((-111,6.5),(-108.1,6.5),1.65)]:
            rail((a[0],s*a[1],z),(b[0],s*b[1],z))
        for x in (-110.65,-108.47):
            beam((x,s*7.23,-.24),(x,s*13.99,1.39),.23,.31,slate)
            beam((x,s*7.23,-.24),(x,s*7.23,1.36),.27,.29,steel)
        beam((-120,9.64*s,.04),(-120,14.21*s,4.74),.27,.36,slate)
        for x in (-120,-117.85):block(x,s*11.4,4.47,.23,5.94,.33,steel)
    # D1 and the escape room retain their datum below the cultivation deck.
    # Side access rises behind the left balcony and turns into the field.
    flight(-129.5,-117,-12.1,5,0,30)
    panel(-132.5,-129.5,-13.55,-9.98,4.58,5,steel)
    rail((-132.43,-10,5),(-132.43,-13.5,5))
    rail((-132.43,-13.5,5),(-129.5,-13.5,5))
    for x in (-132,-126,-121):
        height=min(4.65,(-117-x)*.4-.24)
        block(x,-12.1,height/2,.41,2.41,height,slate,SOLID)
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
    for s in sides:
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
        for j in range(8):
            crag(-150+j*3.4,s*(17.9+rng.random()*1.7),5.2,3.45,-17,28+rng.uniform(1,12) if s<0 or j<4 else 14)
        for i in range(5):
            crag(-116+i*4,s*5.4,5.8,4.8,-30,28.7)
    for i in range(6):crag(-149,-13+i*5,3.16,5,-8,28+rng.uniform(-2,5))
    for s in sides:
        # Recessed cliff returns, leaving the escape shaft and all bridge sockets free.
        for x in ([-119,-114,-109] if s>0 else [-120]):
            crag(x,20.67*s,3.16,3.76,-6.5,23.5+rng.uniform(0,5.6))
        for i in range(5):
            crag(-116+i*6,s*(23+rng.random()*3),4.63,5.62,-21,15+rng.uniform(0,1.5))
    # Continuous soil bed. Ridges are a single triangulated surface.
    outline(-133,0,21.5,14.7,.45,5.06,.28,ink)
    outline(-133,0,21.3,14.5,.4,5.074,.05,rim)
    v=[]; f=[]
    for i,x in enumerate(np.linspace(-143.6,-122.4,67)):
        for j,y in enumerate(np.linspace(-7.2,7.2,83)):
            v.append((x,y,5.058+.043*(j%2)+rng.uniform(-.021,.021)))
            a=len(v)-1
            if i and j:f.extend(((a-84,a-1,a),(a-84,a,a-83)))
    add(TRIM,v,f,rng.uniform(.54,1.18,(len(v),1))*[.157,.073,.036])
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
    label('RECLAIM HUB',(-105.32,0,9.61),6.24,(0,-1,0),(-.49,0,1),ink,TRIM)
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
            else:
                for j in range(6):
                    plate(u,-.31+j*.081,cell*(.41+.25*math.sin(i+j+1)),.022,.03,.011,'1596ac',LED)
                plate(u,.165,cell*.78,.024,.03,.012,aqua,LED)
    terminal(-107.53,0,7.7,0,['Assign'+s for s in 'ABCD'],'',True)
    for s,name,cap in [(-1,'Select','UNIT'),(1,'Recall','RECALL')]:
        terminal(-107.75,s*5.05,1.91,-18*s,[name],cap)
    terminal(-115.25,-8.54,4.05,-90,['Crop','Plow','Split'],'BIO / PROCESS')
    terminal(-115.25,8.54,4.05,90,['Make%d'%i for i in range(3)],'SHOP / ROBOTICS')
    for i in range(3):
        terminal(-120.6,(-5.78,-2.25,4.45)[i],3.22,180,['Tech%d%d'%(i,j) for j in range(3)],['LIGHT','MEDIUM','HEAVY'][i])
    # Beveled, translucent interactive covers. The underlying map stays visible.
    casing(0,0,1,1,.046,-.5,.5,'ffffff','Touch')
    return pads
