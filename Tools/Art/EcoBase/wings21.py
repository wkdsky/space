"""R2.1 wing modules. Both axial galleries open onto short straight arrival ramps."""
from eco import *
from wings import prism, sweep, cut, base, panel, dish
from math import *

E,H,L=1.30,1.69,2.20
X=-26.5
W,T,D,K,G,S,F='white','titan','dark','black','glass','steel','floor'
Z=Vector((0,0,1))


def threshold(tag,sign):
    # Continuous solid ceramic return around a rounded, genuinely open passage.
    x=sign*19.5
    group('SM_Eco_'+tag+'Portal')
    def arch(r):
        p=[(-1.32-r,0)]
        for s in [-1,1]:
            for a in np.linspace(0,pi/2,17):
                t=a if s<0 else pi/2-a
                p.append((s*(1.32+r*cos(t)),2.48+r*sin(t)))
        return p+[(1.32+r,0)]
    def surround(name,a,b,lo,hi,m):
        sweep(tag+' | '+name,[[(x+t*sign,y,E+h) for t,(y,h) in
            [(lo,u),(hi,u),(hi,v),(lo,v)]] for u,v in zip(arch(a),arch(b))],m,0 if name=='inset light' else .006,True)
    surround('gasket',.28,.325,0,.258,D)
    surround('jamb',.325,.443,0,.272,W)
    surround('reveal',.443,.481,0,.252,S)
    surround('inset light',.333,.355,.272,.28,'cyan')
    top=(H if sign<0 else L)+3-E
    path=arch(.481)+[(2.14,0),(2.14,top),(-2.14,top),(-2.14,0)]
    prism(tag+' | wall return',[(x,y,E+h) for y,h in path],
          [(x+.212*sign,y,E+h) for y,h in path],W,.006)
    box(tag+' | crossing',(x+.117*sign,0,E+.009),(.232,3.18,.018),S,.007)
    for s in [-1,1]:
        box(tag+' | reader',(x+.245*sign,1.949*s,E+1.36),(.071,.216,.397),D,.026)
        box(tag+' | reader lamp',(x+.283*sign,1.949*s,E+1.46),(.008,.155,.042),'cyan',.003)
    label(tag+' | route','M3    /    HUB',(x+.222*sign,0,E+3.237),.166,D,(pi/2,0,sign*pi/2))


def chair(tag,x,y,z,az):
    R=Matrix.Rotation(az,3,'Z')
    def p(d,h):return Vector((x,y,z))+R@Vector((0,d,h))
    for h,r,b,m in [(.039,.304,.078,S),(.255,.077,.354,D),(.426,.167,.061,T)]:
        cyl(tag+' | swivel',p(0,h),r,b,m,.018,seg=32)
    box(tag+' | seat',p(0,.507),(.71,.665,.149),W,.067,R)
    box(tag+' | lumbar',p(.301,.782),(.716,.164,.51),W,.071,R@Matrix.Rotation(-.094,3,'X'))


def ramp(tag,s,end,z):
    # Flat at both seals with matching faceted returns under the 3.2 m clear path.
    bottom=E-.226
    for u,v,lo,hi in [(19.5,19.74,E,E),(19.74,end,E,z)]:
        def profile(x,t):
            return [(s*x,y,h) for y,h in [(-1.6,bottom),(1.6,bottom),(1.6,t),(-1.6,t)]]
        prism(tag+' | arrival',profile(u,lo),profile(v,hi),F,.004)
    for k in [-1,1]:
        beam(tag+' | lane',(s*19.74,k*1.524,E+.005),(s*end,k*1.524,z+.005),.042,.009,'orange',.002)
        if s>0:
            beam(tag+' | handrail',(s*19.943,k*1.632,z+.872),(s*(end-.21),k*1.632,z+.872),.067,.068,T,.014)
            for x in (19.943,(19.943+end-.21)*.5,end-.21):
                cyl(tag+' | stand',(s*x,k*1.632,z+.433),.026,.866,D,.003,seg=24)


def hab():
    group('SM_Eco_HabDeck')
    ramp('Hab',-1,22.1,H)
    audit=base('Hab',[(-33.32,-18.82),(-19.68,-18.82),(-19.68,6.82),(-33.32,6.82)],H-.78)
    box('Hab | plinth',(X,-6,H-.603),(14.01,26.02,.363),D,.058)
    outline=[(-33.7,-19.2),(-19.5,-19.2),(-19.5,-1.60),(-22.1,-1.60),
             (-22.1,1.60),(-19.5,1.60),(-19.5,7.2),(-33.7,7.2)]
    for name,lo,hi,m in [('sill',-.421,-.166,W),('platform',-.166,0,F)]:
        prism('Hab | '+name,[(x,y,H+lo) for x,y in outline],[(x,y,H+hi) for x,y in outline],m,.012)
    for s in [-1,1]:
        for i in range(8):
            y=-17.375+3.25*i
            if s<0 or abs(y)>3:
                box('Hab | subframe',(X+s*6.882,y,H-1.304),(.192,3.22,1.037),'grey',.035)
                box('Hab | drip',(X+s*6.992,y,H-1.706),(.043,2.838,.047),T,.009)
        for off,m in [(4.84,T),(5.01,'orange'),(6.75,T)]:
            box('Hab | aisle marker',(X+s*off,-12.59,H+.002),(.042,12.78,.004),m,.001)
        for j in range(4):
            box('Hab | toe panel',(X-5.1+3.4*j,-6+s*12.885,H-1.293),(3.363,.184,1.06),'grey',.045)
    for y in [-15.8,-12.6,-9.4,-6.2,-4.5,-2,1,4]:
        end=-22.1 if abs(y)<1.6 else -19.5
        box('Hab | joint',((-33.5+end)*.5,y,H+.001),(33.5+end,.014,.002),D,0)
    threshold('Hab',-1)
    group('SM_Eco_HabShell')
    for a,b in [(-4.5,-2.14),(2.14,7)]:
        box('Hab | pantry wall',(-19.606,(a+b)/2,H+1.5),(.212,b-a,3),W,.009)
        box('Hab | skirting',(-19.72,(a+b)/2,H+.096),(.024,b-a-.02,.19),D,.007)
    # The glass vault starts on the opaque shoulder, whose portal rises
    # to the exact crown height of the gallery. No glass crosses the opening.
    join=asin(1.12/4)
    angles=[*np.linspace(0,join,13),*np.linspace(join,pi,85)[1:]]
    def pos(a,d):return X+(7+d)*cos(a), H+3+(4+d)*sin(a)
    def profile(d):return [(X+7+d,H+.14)]+[pos(a,d) for a in angles]+[(X-7-d,H+.14)]
    def arc(name,a,b,d1,d2,m,start=0,stop=None,bev=0):
        def p(y,q):return (q[0],y,q[1])
        rows=[[p(a,u),p(b,u),p(b,v),p(a,v)] for u,v in zip(profile(d1),profile(d2))]
        return cut(sweep('Hab | '+name,rows[start:stop],m,bev,True),'hab')
    arc('continuous vault',-19,7,0,.035,G,13)
    for a,b in [(-19,-2.14),(2.14,7)]:
        arc('spring glazing',a,b,0,.035,G,1,14)
    arc('east dorm glazing',-19,-4.5,0,.035,G,0,2)
    crown=[pos(a,0) for a in angles[:13]]
    back=[(x-.212,z) for x,z in reversed(crown)]
    # Fill out the crown to the tangent wall and seal the roof in the reveal.
    cap=[(-19.5,H+3),(-19.5,H+4.12)]+back
    prism('Hab | ceramic crown',[(x,-2.14,h) for x,h in cap],[(x,2.14,h) for x,h in cap],W,.012)
    for y in [-2.14,2.14]:
        arc('cap seal',y-.042,y+.042,-.052,.072,S,1,14,.008)
    for s in [-1,1]:
        for a,b in ([(-19,-4.5)] if s>0 else [(-19,7)]):
            for h,w,d,m in [(.14,.23,.28,W),(.315,.095,.07,T),(3,.125,.09,D)]:
                o=box('Hab | cant rail',(X+s*7.063,(a+b)/2,H+h),(w,b-a,d),m,.017)
                if h>1:cut(o,'hab')
    for y,m in [(-19,W),(7,G)]:
        loop=profile(.007)
        loop[0]=(X+7,H)
        loop[-1]=(X-7,H)
        cut(prism('Hab | end curtain',[(x,y,z) for x,z in loop],[(x,y+copysign(.094,y),z) for x,z in loop],m,.009),'hab')
    feet=[]
    for i,y in enumerate([-18.96,-14.2,-9.4,-4.5,6.96]):
        w=.35 if i in (0,4) else .275
        arc('arch gasket',y-w-.04,y+w+.04,.035,.105,D,bev=.012)
        arc('sculpted bow',y-w,y+w,.105,.372,W,bev=.036)
        for k in (-1,1):
            a=y+k*(w-.075)
            arc('reveal',a-.021,a+.021,.37,.392,T,bev=.006)
        for s in (-1,1):
            x=X+7*s
            z=ground(x+s*1.17,y)
            feet.append([x+s*1.17,y,z])
            def section(v):
                return [(x+s*d,y+v,h) for d,h in [(.058,z-.17),(.058,H-.26),(.398,H-.26),(.679,H-.48),(1.272,z+.305),(1.272,z-.17)]]
            prism('Hab | tapered caisson',section(-w-.086),section(w+.086),'concrete',.052)
            box('Hab | steel flange',(x+s*.256,y,H-.224),(.587,2*w+.32,.094),S,.028)
            box('Hab | shoe',(x+s*.256,y,H-.012),(.459,2*w+.054,.334),W,.041)
            for k in [-1,1]:
                for dx in [.082,.436]:
                    cyl('Hab | recessed bolt',(x+s*dx,y+k*(w+.091),H-.166),.043,.024,D,.006,seg=12)
            cut(beam('Hab | buttress',(x+s*.59,y,H+.18),(x+s*.269,y,H+1.8),.317,.294,W,.042),'hab')
            box('Hab | knee',(x+s*.401,y,H+.158),(.548,2*w+.026,.403),W,.043)
    for t in [1.04,pi-1.04]:
        x,h=pos(t,.041)
        cut(box('Hab | ridge cap',(x,-6,h),(.11,26,.103),T,.016),'hab')
    pods()
    galley()
    audit.update(clear_width=14,height_at_aisle_outer_edge=3,pods=[2,4],pod_slot=[3.2,4.8,2.8],
                 floor=H,arch_segments=96,piers=feet,arch_lines=[-18.96,-14.2,-9.4,-4.5,6.96],
                 opening=[-19.5,0,E],entry=E,approach_slope_deg=degrees(atan((H-E)/(22.1-19.74))),south_face=-19,aisles=[2.2,2.2],dining=[-4.5,7])
    return audit

def pods():
    group('SM_Eco_PodShell')
    for i in range(4):
        y=-7.8-i*3.2
        for s in [-1,1]:
            x=X+s*2.4
            def p(d,h,v=0):return (X+s*d,y+v,H+h)
            num=i+(1 if s<0 else 5)
            name='POD %02d'%num
            box('Pod | pallet',p(2.379,.105),(4.677,3.09,.21),D,.054)
            box('Pod | pressure case',p(2.29,1.48),(4.575,3.2 if i==3 else 3.193,2.6),W,.211)
            box('Pod | hatch gasket',p(4.594,1.31),(.095,2.54,2.215),D,.046)
            box('Pod | recess',p(4.649,1.31),(.031,2.43,2.121),K,.014)
            shift=.653 if num==3 else 0
            width=2.37-shift
            box('Pod | slider',p(4.697,1.319,shift/2),(.091,width,2.065),W,.042)
            box('Pod | viewport frame',p(4.753,1.786,shift/2),(.036,1.328,.61),D,.016)
            box('Pod | viewport',p(4.773,1.786,shift/2),(.019,1.205,.48),'visor',.008)
            box('Pod | handle',p(4.765,1.063,shift-1.06),(.067,.089,.352),T,.022)
            box('Pod | telltale',p(4.598,1.78,-1.344),(.046,.066,.236),'amber' if num==3 else 'cyan',.015)
            label('Pod | number',name,p(4.589,2.548),.254,D,(pi/2,0,s*pi/2))
            box('Pod | dorsal access',p(2.39,2.786),(3.82,2.568,.014),'grey',.006)
            box('Pod | dorsal cover',p(2.39,2.795),(3.697,2.443,.009),W,.003)
            label('Pod | dorsal ID',name,p(3.198,2.802),.408,D,(0,0,s*pi/2))
            box('Pod | dorsal vent',p(1.032,2.8),(.314,1.738,.013),D,.004)
            for j in [-1,0,1]:
                box('Pod | return',p(1.032+.077*j,2.809),(.027,1.634,.009),T,.003)


def galley():
    group('SM_Eco_GalleyWall')
    # Stainless two-door chiller immediately north of the gallery.
    box('Hab | chiller',(-20.219,2.977,H+1.29),(1.004,1.778,2.58),D,.051)
    for y in [2.51,3.39]:
        box('Hab | refrigerator door',(-20.776,y,H+1.313),(.113,.858,2.433),S,.042)
        box('Hab | chiller handle',(-20.873,2.95+(y-2.95)*.293,H+1.254),(.088,.064,.817),D,.026)
    box('Hab | climate',(-20.84,3.462,H+1.766),(.036,.412,.427),K,.012)
    label('Hab | cold','04 C',(-20.865,3.462,H+1.766),.124,'cyan',(pi/2,0,-pi/2))
    for y in [-3.323,4.918]:
        box('Hab | tall case',(-20.197,y,H+1.317),(.967,2.12,2.634),W,.073)
        for h in [.392,2.277]:
            box('Hab | locker',(-20.702,y,H+h),(.054,2.065,.633),'grey',.024)
        for j in range(2):
            h=1.017+j*.599
            box('Hab | oven surround',(-20.718,y-.339,H+h),(.094,1.341,.563),S,.032)
            box('Hab | oven window',(-20.771,y-.391,H+h),(.039,1.127,.437),'visor',.016)
            box('Hab | oven pull',(-20.823,y-.391,H+h+.118),(.074,.887,.047),T,.018)
        box('Hab | filter',(-20.713,y+.694,H+1.3),(.135,.591,1.074),D,.03)
        rod('Hab | water',(-20.913,y+.694,H+1.583),(-20.739,y+.694,H+1.583),.048,S)
        box('Hab | basin',(-20.823,y+.694,H+.874),(.346,.569,.061),S,.019)
    # The arc is tangent to the north wall at its midpoint.
    center=(-26.5,-12.0,H)
    for h,ri,ro,d,m in [(.472,17.261,18.401,.944,W),(.993,17.17,18.47,.098,S)]:
        ring('Hab | wall counter',(center[0],center[1],H+h),ri,ro,d,m,.022,84,pi/2-.306,pi/2+.372)
    for x in [-27.782,-26.783]:
        box('Hab | sink rim',(x,5.783,H+1.06),(.951,.788,.036),S,.016)
        box('Hab | sink',(x,5.783,H+1.083),(.811,.637,.022),D,.01)
        pipe('Hab | gooseneck',[(x,6.203,H+1.031),(x,6.203,H+1.46),(x,6.133,H+1.54),
             (x,5.91,H+1.54),(x,5.85,H+1.483),(x,5.85,H+1.392)],.036,S)
    for i in range(4):
        cyl('Hab | canister',(-24+i*.454,5.41,H+1.204),.153,.324,W,.02)
        cyl('Hab | lid',(-24+i*.454,5.41,H+1.385),.16,.041,T)
    group('SM_Eco_DiningTable')
    x,y=-26.,.403
    box('Hab | table',(x,y,H+.811),(2.051,4.827,.171),W,.081)
    for s in [-1,1]:
        box('Hab | pedestal',(x,y+1.441*s,H+.363),(1.214,.267,.726),T,.053)
        for j in [-1,0,1]:
            chair('Hab',x+1.491*s,y+j*1.442,H,-s*pi/2)
    box('Hab | waterproof diagram',(x,y,H+.906),(1.498,2.528,.018),'blue',.008)
    for i in range(3):
        k=x-.41+.197*i
        v=y+.582-i*.17
        pts=[(k,y-.866,H+.923),(k,v-.193,H+.923),(k+.193,v,H+.923),(x+.511,v,H+.923)]
        pipe('Hab | circuit',pts,.009,'light',seg=8)
        for node in [pts[0],pts[-1]]:
            cyl('Hab | contact',node,.052,.011,'light',.002,seg=16)
    label('Hab | diagram ID','PV   /   M3',(x,y-.998,H+.918),.139,W,(0,0,0))
    for y in [-1.91,2.157]:
        for xoff,h,w,d,b,m in [(0,.187,1.176,3.331,.374,W),(.076,.47,.904,3.14,.242,D),(-.463,.751,.266,3.255,.878,D)]:
            box('Hab | lounge',(-32.541+xoff,y,H+h),(w,d,b),m,.111)
        for s in [-1,1]:
            box('Hab | arm',(-32.45,y+s*1.578,H+.462),(1.041,.181,.721),W,.076)
    box('Hab | kiosk',(-30.135,.052,H+1.02),(.434,2.236,2.04),W,.093)
    box('Hab | display',(-30.377,.052,H+1.255),(.063,1.935,1.228),'visor',.026)
    for j in range(5):
        box('Hab | data',(-30.416,.052,H+1.621-.146*j),(.009,1.47-.216*j,.032),'cyan',.003)
    group('SM_Eco_Library')
    for x in [-30.39,-28.39,-26.39,-24.39,-22.39]:
        box('Hab | upright',(x,-4.5,H+1.188),(.101,.628,2.376),W,.027)
    for j in range(5):
        box('Hab | shelf',(-26.39,-4.5,H+.148+j*.558),(8.101,.673,.098),W,.024)
        if j<4:
            for i in range(4):
                box('Hab | folios',(-29.636+2*i,-4.5,H+.397+j*.558),(1.128,.424,.393),[D,T,'grey'][(i+j)%3],.025)

def lab_footing(outline,surface):
    # Keep every contour station on the same sampled support surface as the pads.
    points=[]
    for i,a in enumerate(outline):
        b=outline[(i+1)%len(outline)]
        n=ceil(dist(a,b)/1.10)
        points.extend(Vector(a).lerp(Vector(b),j/n) for j in range(n))
    levels=[]
    rows=[]
    z=E-.235
    for i,p in enumerate(points):
        before=p-points[i-1]
        after=points[(i+1)%len(points)]-p
        tangent=before.normalized()+after.normalized()
        normal=Vector((tangent.y,-tangent.x)).normalized()*min(1.41,2/max(.1,tangent.length))
        def at(t):return tuple(p+normal*t)
        levels.append(surface(*at(0)))
        h=min(z-.48,*[surface(*at(t)) for t in [-.20,0,.38]])
        rows.append([(*at(-.20),z),(*at(0),z),(*at(0),min(z-.28,h+.54)),
                     (*at(.38),h+.025),(*at(.38),h-.22),(*at(-.20),h-.22)])
    sweep('Lab | contour skirt',rows,'concrete',closed=True)
    return dict(grade_min=min(levels),grade_max=max(levels),samples=len(levels))


def lab():
    from grade21 import preview_ground
    group('SM_Eco_LabDeck')
    ramp('Lab',1,24.90,L)
    # Both wings flare from their lower sill to the rails and tuck in at the
    # skylights. All changes of heading have one common station at each tier.
    levels=[]
    for dz,offset,head,hip in [(0,-.477,42.891,.22),(.714,-.288,43.116,.16),
                               (3.26,0,43.50,0),(4.29,-1.217,41.842,.494)]:
        stations=[(19.5,3.89+offset),(20.91,4.685+offset),
                  (25.5,4.685+offset),(27.413+hip,6+offset),(34.033-hip,6+offset),
                  (35.831,4.646+offset),(40.722-hip,4.646+offset),(head,2.681+offset*.44)]
        contour=[(x,-y) for x,y in stations]+stations[::-1][:-2]
        levels.append([Vector((x,y,L+dz)) for x,y in contour])
    annex=[(25.5,11.793),(24.793,12.5),(20.201,12.5),(19.5,11.799)]
    deckpath=[(v.x,v.y) for v in levels[0]]+annex
    # A load-bearing recessed core leaves a clear pocket for the diagonal braces.
    outline=[(19.88,-3.32),(21.41,-3.90),(39.78,-3.90),(42.302,-1.985),
             (42.302,1.985),(39.78,3.90),(25.15,3.90),(25.15,11.61),(24.49,12.177),
             (20.425,12.177),(19.88,11.61)]
    # The skirt and every individual flange follow the same preview cut.
    audit=lab_footing(outline,preview_ground)
    outline.extend([(19.88,1.6),(24.9,1.6),(24.9,-1.6),(19.88,-1.6)])
    deckpath.extend([(19.5,1.6),(24.9,1.6),(24.9,-1.6),(19.5,-1.6)])
    prism('Lab | support',[(x,y,E-.242) for x,y in outline],[(x,y,L-.399) for x,y in outline],D,.025)
    for h1,h2,m in [(-.416,-.235,W),(-.235,-.146,D),(-.146,0,F)]:
        prism('Lab | deck',[(x,y,L+h1) for x,y in deckpath],[(x,y,L+h2) for x,y in deckpath],m,.015)
    for x in [25.5,28.5,31.5,34.5,37.5,40.4]:
        box('Lab | floor seam',(x,0,L+.002),(.014,7.525,.004),S,0)
    for s in [-1,1]:
        box('Lab | aisle',(31.11,s*2.87,L+.004),(15.945,.041,.007),T,.002)
    feet=[]
    for s in [-1,1]:
        for x,y in [(22.192,5.818),(27.199,7.096),(33.318,7.096),(39.179,5.818)]:
            if s==1 and x<25.5:continue
            upper=5.103 if y>6 else 4.007
            y*=s
            samples=[preview_ground(x+dx,y+dy) for dx in [-.635,0,.635] for dy in [-.536,0,.536]]
            toe=max(samples)+.052
            bottom=min(samples)-.115
            feet.append(dict(center=(x,y,samples[4]),shoe=toe,top=L-.211,seat_min=toe-max(samples)))
            box('Lab | anchor pad',(x,y,(toe+bottom)*.5),(1.308,1.117,toe-bottom),'concrete',.063)
            box('Lab | anchor flange',(x,y,toe+.058),(1.244,1.058,.116),S,.038)
            for a in [-1,1]:
                for b in [-1,1]:
                    cyl('Lab | dowel',(x+a*.518,y+b*.413,toe+.147),.05,.063,D,.008,seg=12)
            def profile(dx):
                return [(x+dx,s*v,z) for v,z in
                    [(abs(y)+.365,toe+.116),(abs(y)+.365,toe+.167),
                     (upper+.303,L-.287),(upper-.242,L-.287),
                     (abs(y)-.387,toe+.116)]]
            prism('Lab | diagonal brace',profile(-.441),profile(.441),W,0)
            box('Lab | thrust cap',(x,s*upper,L-.347),(1.182,.737,.155),D,.021)
            beam('Lab | inlay',(x,y+s*.367,toe+.167),(x,s*(upper+.303),L-.287),.246,.05,S,.012)
    for s in [-1,1]:
        for x in [22.622,30.243,37.143]:
            if x<25 and s==1:continue
            box('Lab | intake',(x,s*3.971,L-.712),(3.316,.148,.458),K,.037)
            for j in [-1,0,1]:
                box('Lab | louver',(x,s*4.059,L-.712+j*.132),(3.225,.133,.046),S,.012,(-s*.32,0,0))
    threshold('Lab',1)
    group('SM_Eco_LabShell')
    # Angular weather shell with recessed, through-cut windows.
    for i in range(len(levels[0])-1):
        for j in range(3):
            a,b=levels[j][i:i+2]
            d,c=levels[j+1][i:i+2]
            n=2 if (j==2 and i in (3,7,11)) else 1
            for k in range(n):
                u,v=k/n,(k+1)/n
                q=[a.lerp(b,u),a.lerp(b,v),d.lerp(c,v),d.lerp(c,u)]
                window=(j==1 and i not in (0,11)) or (j==2 and i in (1,3,7,11))
                ob=panel('Lab | facet %02d'%i,q,.171,W,window,.018)
                if j==0:ob['cut']='none'
                if i in (3,7,11) and j==1:
                    cut(beam('Lab | mullion',q[0].lerp(q[1],.495),q[3].lerp(q[2],.495),.102,.105,D,.016))
    roof=levels[3]+[Vector((19.5,levels[3][-1].y,L+4.29))]
    cut(prism('Lab | roof',roof,[q-Z*.181 for q in roof],W,.018))
    def west(points):
        prism('Lab | west return',[(19.5,y,z) for y,z in points],[(19.715,y,z) for y,z in points],W,.009)
    west([(r[0].y,r[0].z) for r in levels]+[(-2.14,L+4.29),(-2.14,L)])
    west([(-2.14,L+3),(2.14,L+3),(2.14,L+4.29),(-2.14,L+4.29)])
    west([(2.14,L),(6,L),(6,L+4.29),(2.14,L+4.29)])
    group('SM_Eco_ToolAnnex')
    # The open end of the annex tracks the moving shoulder of the north wing.
    east=[(v[-1].y,v[-1].z) for v in levels]
    cut(prism('Lab | east return',[(25.5,b,c) for b,c in east]+[(25.5,6,L+4.29),(25.5,6,L)],
              [(25.289,y,z) for y,z in east]+[(25.289,6,L+4.29),(25.289,6,L)],W,.012))
    # Main roof closes across the northern throat at the tool bay ceiling.
    throat=levels[-1][-1].y
    cut(box('Lab | annex header',(22.5,(6+throat)*.5,L+4.145),(6,6-throat,.29),W,.026))
    outline=[(25.5,6)]+annex+[(19.5,6)]
    for i,(a,b) in enumerate(zip(outline,outline[1:])):
        ob=panel('Lab | annex',[(*a,L),(*b,L),(*b,L+4.2),(*a,L+4.2)],.187,W,False,.018)
        if i!=0:ob['cut']='none'
    cut(prism('Lab | annex roof',[(x,y,L+4) for x,y in outline],[(x,y,L+4.2) for x,y in outline],W,.041))
    for x in (20.544,24.456):
        cut(box('Lab | cap rail',(x,9.191,L+4.213),(.12,6.241,.071),T,.019))
    before=set(bpy.data.objects)
    instruments()
    for o in set(bpy.data.objects)-before:cut(o)
    supplies=equipment()
    audit.update(deck=L,opening=[19.5,0,E],entry=E,approach_slope_deg=degrees(atan((L-E)/(24.9-19.74))),braces=feet,
                 dish_azimuth_segments=72,island=[8.5,2],annex=[19.5,25.5,6,12.5],supplies=supplies)
    return audit

def instruments():
    z=L+4.29
    group('SM_Eco_Louver')
    for x,y,dx,dy,h in [(30.631,0,7.032,4.17,.91),(22.514,8.456,4.209,2.731,.546)]:
        floor=z if y==0 else L+4.2
        loop=[]
        for off in [0,h]:
            a=dx*.5-off*.77
            b=dy*.5-off*.434
            v=.474
            loop.append([(x+u,y+w,floor+off) for u,w in
                         [(-a+v,-b),(a-v,-b),(a,-b+v),(a,b-v),(a-v,b),(-a+v,b),(-a,b-v),(-a,-b+v)]])
        prism('Lab | spine',*loop,W,.057)
        for s in [-1,1]:
            yp=y+s*(dy*.5-.198*h)
            rot=(-s*.407,0,0)
            box('Lab | cooler',(x,yp,floor+h*.47),(dx-2.57,.086,h*.78),K,.022,rot)
            for j in [-1,0,1]:
                box('Lab | exhaust',(x,yp+s*(.081-j*.078*h),floor+h*(.469+.182*j)),(dx-2.719,.146,.048),D,.013,rot)
    group('SM_Eco_Dish')
    dish(30.46,.147,L+5.2,1.518,-2.05,.851)
    dish(40.403,1.013,z,1.292,-.532,.927)
    group('SM_Eco_TelemetryMast')
    for x,y,height in [(21.065,1.879,4.045),(38.853,-1.695,3.018)]:
        box('Lab | mast mount',(x,y,z+.174),(.915,.916,.348),D,.046)
        for k in range(3):
            a=tau*k/3
            b=tau*(k+1)/3
            def at(t,i):
                r=.311-.042*i
                return x+r*cos(t),y+r*sin(t),z+.34+i*height*.121
            rod('Lab | truss leg',at(a,0),at(a,4),.038,T,16)
            for j in range(4):
                rod('Lab | truss web',at(a,j),at(b,j+1),.02,D,12)
                rod('Lab | truss sill',at(a,j+1),at(b,j+1),.021,T,12)
        rod('Lab | monopole',(x,y,z+.326),(x,y,z+height),.047,S)
        rod('Lab | beacon',(x,y,z+height),(x,y,z+height+.218),.057,'red')
        rod('Lab | VHF',(x+.328,y,z+.26),(x+.328,y,z+height*.73),.033,D)
    group('SM_Eco_LabShell')
    for x in [24.139,36.545]:
        for y in [-1.255,1.255]:
            box('Lab | PV tray',(x,y,z+.118),(3.481,2.141,.236),D,.043)
            for j in [-1,0,1]:
                u=x+j*1.121
                box('Lab | PV trim',(u,y,z+.287),(1.11,2.023,.102),S,.018)
                box('Lab | PV film',(u,y,z+.351),(1.041,1.953,.026),'pv',.008)
    for x in [22.087,26.344,34.541,38.519]:
        box('Lab | roof join',(x,0,z+.014),(.037,6.462,.032),T,.007)


def stores():
    from solar21 import core
    group('SM_Eco_ToolAnnex')
    box('Lab | tool bulkhead',(21.535,12.201,L+1.693),(2.374,.214,3.358),'grey',.044)
    box('Lab | tool insert',(21.535,12.047,L+1.581),(2.309,.104,2.668),W,.044)
    box('Lab | inspection light',(21.535,11.975,L+3.179),(2.277,.146,.082),'light',.018)
    group('SM_Eco_ProbeSpade')
    positions=[]
    for i in range(4):
        x=20.698+.558*i
        y=11.848
        positions.append((x,y,L+.557))
        blade=[(-.205,.966),(-.221,.731),(-.152,.541),(0,.411),(.152,.541),(.221,.731),(.205,.966)]
        prism('Lab | blade',[(x+a,y-.046,L+h) for a,h in blade],[(x+a,y+.033,L+h) for a,h in blade],S,.026)
        rod('Lab | rib',(x,y-.05,L+.59),(x,y-.05,L+.951),.027,D,16)
        rod('Lab | shaft',(x,y,L+.933),(x,y,L+2.233),.052,T,24)
        for h,r,depth,m in [(1.024,.077,.149,D),(1.187,.059,.161,'orange'),(2.06,.063,.332,D)]:
            cyl('Lab | tool grip',(x,y,L+h),r,depth,m,.011,seg=20)
        for a in [-1,1]:
            rod('Lab | yoke',(x,y,L+2.219),(x+a*.155,y,L+2.442),.031,D,16)
        rod('Lab | cross grip',(x-.176,y,L+2.441),(x+.176,y,L+2.441),.049,'orange',24)
        box('Lab | wall clip',(x,y+.098,L+1.718),(.212,.117,.102),D,.022)
    group('SM_Eco_ToolRack')
    cores=[]
    for i,(x,y,az) in enumerate([(23.966,11.417,0),(20.138,9.298,pi/2)]):
        R=Matrix.Rotation(az,3,'Z')
        def p(u,v,h):return Vector((x,y,L))+R@Vector((u,v,h))
        def case(name,u,v,h,w,d,b,m,bev=.018):
            box('Lab | '+name,p(u,v,h),(w,d,b),m,bev,R)
        for a in [-1,1]:
            for b in [-1,1]:
                case('stanchion',a*1.091,b*.379,1.559,.095,.087,3.118,S,.012)
        for j in range(4):
            h=.246+.721*j
            case('shelf',0,0,h-.051,2.242,.791,.102,D)
            case('shelf trim',0,-.412,h-.052,2.081,.034,.069,S)
            if j in (0,1):
                for a in [-1,1]:
                    k=.486*a
                    case('field kit',k,0,h+.219,.885,.652,.428,'grey',.041)
                    case('lid strap',k,0,h+.346,.893,.673,.057,D)
                    case('closure',k,-.344,h+.292,.224,.048,.136,T)
            elif i==0:
                for a in [-1,1]:
                    c=p(a*.476,-.126,h+.151)
                    core(c,R)
                    cores.append(tuple(c))
            elif j==2:
                for a in [-1,0,1]:
                    rod('Lab | coil',p(a*.612,-.302,h+.241),p(a*.612,.31,h+.241),.241,'grey',32)
                    rod('Lab | mandrel',p(a*.612,-.315,h+.241),p(a*.612,.315,h+.241),.113,D,24)
            else:
                for a in [-1,1]:
                    for n in range(3):
                        cyl('Lab | drum tray',p(a*.496,0,h+.066+.135*n),.344,.132,T,.015,seg=32)
        case('rack header',0,0,3.126,2.289,.86,.146,W)
        case('rack lamp',0,-.423,3.047,1.884,.067,.056,'cyan')
    return dict(spades=positions,healthy_cores=cores,metal_racks=2,shelf_tiers=4)

def equipment():
    supplies=stores()
    matl('cryogel',(.072,.713,.886),.11,.242,.61,.208)
    matl('icons',(.051,.556,.886),.11,.27,.843)
    group('SM_Eco_SpecimenTube')
    box('Lab | clean bay',(30.74,5.142,L+1.844),(7.731,.217,3.688),D,.051)
    box('Lab | service header',(30.74,4.718,L+3.562),(7.792,1.053,.284),W,.047)
    for i,key in enumerate(['B1','B2','B3','BM']):
        x,y=27.863+i*1.921,4.203
        for dz,r,h,m in [(.173,.75,.346,D),(.395,.708,.098,T),(.476,.671,.064,'cyan'),
                          (1.757,.663,2.498,G),(3.039,.690,.066,S),(3.191,.75,.238,W),(3.355,.692,.09,K)]:
            cyl('Lab | specimen '+key,(x,y,L+dz),r,h,m,.014)
        fluid=cyl('Lab | medium',(x,y,L+1.755),.648,2.477,'cryogel',.009)
        fluid.visible_shadow=False
        for j in [-1,1]:
            cyl('Lab | clamp',(x+j*.673,y,L+1.755),.037,2.553,S,.009,seg=16)
        box('Lab | tag',(x,y-.723,L+.218),(.625,.074,.232),K,.018)
        label('Lab | address',key,(x,y-.769,L+.221),.161,'light')
        label('Lab | bay',key,(x,4.179,L+3.568),.222,K)
        # Four distinct static suspension dummies for the blockout.
        path=[]
        for j,a in enumerate(np.linspace(0,1,17)):
            r=.046+.223*max(0,sin(pi*a))**(.52+i*.31)*(.86+.14*cos(a*8*pi))
            u=.134*sin(a*(i+1)*pi)
            path.append([(x+u+r*cos(t),y+r*sin(t),L+.878+a*1.696) for t in np.linspace(0,tau,24,endpoint=False)])
        sweep('Lab | suspension '+key,path,[S,D,T,'orange'][i],smooth=True)
        for j in range(4):
            for s in [-1,1]:
                dz=1.56+j*.181
                rod('Lab | sensor',(x,y,L+dz),(x+s*(.437+.028*i),y-.087,L+dz-.177),.035,S,12)
    group('SM_Eco_Island')
    x,y=31.141,-.12
    for s in [-1,1]:
        box('Lab | instrument island',(x+s*2.133,y,L+.482),(4.082,1.837,.964),W,.081)
        box('Lab | surface',(x+s*2.133,y,L+1.031),(4.234,2,.134),S,.043)
        for j in [-1,0,1]:
            u=x+s*2.133+1.307*j
            box('Lab | drawer',(u,y-.938,L+.512),(1.242,.043,.786),'grey',.018)
            box('Lab | pull',(u,y-.97,L+.706),(.669,.055,.056),D,.012)
    box('Lab | glove box',(x-2.855,y,L+1.676),(2.419,1.533,1.156),G,.048)
    box('Lab | hood',(x-2.855,y,L+2.325),(2.539,1.609,.142),W,.056)
    for s in [-1,1]:
        u=x-2.855+s*.486
        rod('Lab | port',(u,y-.72,L+1.63),(u,y-.9,L+1.63),.232,D)
        rod('Lab | gauntlet',(u,y-.872,L+1.63),(u+.064,y-1.273,L+1.388),.139,K)
        box('Lab | cuff',(u+.066,y-1.277,L+1.354),(.272,.222,.222),K,.076)
    # Optical stand, objective turret and paired eyepieces.
    u=x-.873
    box('Lab | microscope foot',(u,y,L+1.191),(1.061,1.042,.186),W,.046)
    beam('Lab | focus',(u,y+.328,L+1.247),(u,y+.218,L+1.984),.181,.148,D)
    box('Lab | stage',(u,y,L+1.45),(.745,.68,.083),D,.027)
    box('Lab | microscope body',(u,y,L+1.963),(.351,.657,.274),W,.07)
    cyl('Lab | lens',(u,y-.143,L+1.718),.12,.216,D)
    for s in [-1,1]:
        rod('Lab | ocular',(u+s*.08,y-.147,L+2.051),(u+s*.09,y-.392,L+2.283),.056,D,20)
    for i in range(4):
        for j in range(4):
            u=x+.273+.842*j
            v=y-.53+.35*i
            rod('Lab | stratum',(u,v,L+1.243),(u+.819,v,L+1.243),.143,['concrete',T,'grey',D][(i+j)%4],20)
    group('SM_Eco_RelayDesk')
    box('Lab | telemetry desk',(30.737,-4.704,L+.466),(6.934,1.089,.932),W,.065)
    box('Lab | trunk',(30.737,-4.843,L+1.221),(6.734,.636,.578),D,.045)
    for i in range(4):
        u=28.294+1.63*i
        box('Lab | telemetry',(u,-4.511,L+1.247),(1.493,.045,.419),'visor',.019)
        for j in range(5):
            box('Lab | signal',(u-.566+j*.259,-4.483,L+1.231),(.139,.017,.087+.045*((j+i)%5)),'icons',.005)
    for u in [29.11,32.362]:
        chair('Lab',u,-3.608,L,0)
    group('SM_Eco_GuideDesk')
    x,y=38.642,0
    for h,r1,r2,depth,m in [(.47,2.744,3.553,.94,W),(.995,2.61,3.621,.11,T),(1.11,2.987,3.436,.12,S)]:
        ring('Lab | archive desk',(x,y,L+h),r1,r2,depth,m,.019,56,-.826,.826)
    for j in [-1,0,1]:
        a=j*.544
        R=Matrix.Rotation(a,3,'Z')
        for h,r1,r2,depth,m,arc in [(1.794,3.198,3.375,1.244,D,.264),(1.794,3.166,3.198,1.073,'visor',.24)]:
            ring('Lab | archive display',(x,y,L+h),r1,r2,depth,m,.016,24,a-arc,a+arc)
        for k in range(5):
            q=Vector((x,y,L+2.033-.115*k))+R@Vector((3.065,.28,0))
            box('Lab | data readout',q,(.031,.721-.077*k,.041),'icons',.009,R)
        q=Vector((x,y,L+1.864))+R@Vector((3.065,-.337,0))
        label('Lab | station',['BM','03','02'][j+1],q,.205,'cyan',(pi/2,0,a-pi/2))
    chair('Lab',40.578,0,L,pi/2)
    return supplies


def build():
    return {'hab':hab(),'lab':lab()}
