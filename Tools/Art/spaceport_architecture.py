"""Continuous architectural profiles and impact damage. Executed in spaceport_blender's mesh context."""
T='Transit'
J='Facade'
I='Inox'
Q='Ceramic'
def skin(rows,finishes,scorched=False):
    # Share the vertices at every change of finish so reflection lines stay continuous.
    n=len(rows[0])
    offset=len(ids)
    link(rows,D)
    for i,m in enumerate(finishes):
        ids[offset+i*n:offset+(i+1)*n]=[m]*n
        if m!=J:continue
        # Window coordinates follow the perimeter including both curved ends.
        row=rows[i]
        length=[0]
        for j in range(n):length.append(length[-1]+math.dist(row[j],row[(j+1)%n]))
        count=round(length[-1]/(1.19*abs(rows[i+1][0][2]-row[0][2])))
        for j in range(n):
            a,b=[v*count/length[-1] for v in length[j:j+2]]
            if scorched:
                # Impact lies just inboard of the right-hand return on the front wall.
                hit=(length[3*n//4]-.42)*count/length[-1]
                strips[offset+i*n+j]=((a-hit,-2),(b-hit,-2),(b-hit,-1),(a-hit,-1))
            else:strips[offset+i*n+j]=((a,0),(b,0),(b,1),(a,1))
def lathe(profile,n=48,x=0,y=0,sy=1):
    skin([[(x+r*cos(t*tau/n),y+sy*r*sin(t*tau/n),z) for t in range(n)] for z,r,_ in profile],
         [m for z,r,m in profile[:-1]])
def swept(m,points,r,n=8):
    pts=list(map(Vector,points))
    rows=[]
    axis=Vector((0,1,0))
    for i,p in enumerate(pts):
        v=(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
        if abs(axis.dot(v))>.995:axis=Vector((1,0,0))
        b=v.cross(axis).normalized();axis=b.cross(v)
        rows.append([p+r*(axis*cos(t*tau/n)+b*sin(t*tau/n)) for t in range(n)])
    link(rows,m)
def droop(a,b,fall):
    return [Vector(a).lerp(Vector(b),i/16)-Vector((0,0,fall*i*(16-i)/64)) for i in range(17)]

# Tall load-bearing accelerator wings. The crowns swell as they turn over the bore.
for s in (-1,1):
    def wing(t,r,v):
        bulge=.5+.5*sin(2.38*t+.34)
        radial=12.35+(r-12.)*(1.08+.71*bulge)
        return (s*(radial*cos(t)-3.21),v*(1.1+.51*bulge),14.1+1.22*radial*sin(t))
    angles=[-.922+2.099*j/52 for j in range(53)][::s]
    cross=[(12,-.64,D),(12.14,-1.32,'Inductor'),(12.51,-1.32,I),(12.74,-1.57,Q),
           (14.13,-1.57,I),(14.32,-1.32,D),(14.52,-1.2,I),(14.69,-.84,M),
           (14.69,.8,I),(14.36,1.46,D),(12.36,1.46,D),(12,.64,'Inductor')]
    # One blast ripped the cladding off the left coil. Keep the structural
    # rails continuous through the exposed section and let cables fall free.
    spans=[angles] if s<0 else [angles[:26],angles[35:]]
    for span in spans:
        off=len(ids)
        link([[wing(t,r,y) for r,y,m in cross] for t in span],D)
        ids[off:-2]=[m for r,y,m in cross]*(len(span)-1)
        for r,w,y,mat in [(13.8,.046,-1.579,D),(14.38,.058,-1.316,T)]:
            poly([wing(t,r+a*w,y) for t in span for a in (-1,1)],
                 [(i,i+1,i+3,i+2) for i in range(0,2*len(span)-2,2)],mat)
    if s>0:
        arc=angles[24:37]
        for r,y,mat,radius in [(12.35,0,'Inductor',.19),(12.74,-.61,D,.31),(13.8,.72,B,.44),
                               (13.32,.15,M,.15),(14.05,-.42,I,.12),(13.04,-.74,O,.068)]:
            swept(mat,[wing(t,r,y) for t in arc],radius)
        for j,t in enumerate(arc[2:-2:2]):
            tube(M,wing(t,12.58,-.65),wing(t+.068,14.05,-.42),.094,n=6)
            tube(D,wing(t,12.58,-.65),wing(t,13.8,.72),.17,n=6)
            if j!=2:tube('Weathered',wing(t,14.05,-.42),wing(t-.03,14.69+.18*j,-1.61),.156,n=5)
        for j in range(5):
            t=arc[-2]
            swept(B if j%2==0 else M,droop(wing(t,13+j*.24,-1.38),wing(arc[1],13.97-j*.33,-1.72),3.3+j*1.44),.052+j*.014)
        for i in range(7):
            t=arc[1] if i<4 else arc[-2]
            r=12.65+.42*(i%4)
            tip=wing(t+(.084 if i<4 else -.12),r+.37*sin(i*2),-2.52-.62*sin(i))
            p,q=wing(t,r,-1.54),wing(t,r+.39,-1.54)
            poly([p,q,tip],[(0,1,2),(2,1,0)],'Weathered')
            tube(S,q,tip,.034,n=5)
        for j in range(3):
            box('Weathered',9.1+j*.63,-3.5-j*.82,.36,1.92,2.73,.27,.081,rot=j*.91,tilt=.34*sin(j))
        swept(B,droop(wing(arc[1],14.2,-1.53),(9.8,-3.88,.47),5.1),.088)
    for t in (-.27,.58,.99):
        poly([wing(t+b,r,-1.584) for b,r in [(0,12.76),(0,14.1),(.005,14.1),(.005,12.76)]],[(0,1,2,3) if s>0 else (3,2,1,0)],D)
    box(I,s*6.6,0,1.67,7.4,7,3.34,1.4)
    box(Q,s*6.6,0,.57,8,7.53,1.14,1.65)
    for z,r in ((10,4.68),(23.4,5.34)):
        x=s*(sqrt(12.45**2-((z-14.1)/1.22)**2)-3.21)
        # Blade supports narrow towards the field collar.
        link([[(x0,y,z+v) for y,v in [(-d,-h),(d,-h),(d,h),(-d,h)]]
              for x0,d,h in [(s*(r-.26),.42,.13),(x,.99,.76)]][::s],I)
        box(T,(x+s*r)/2,-.91,z,abs(x)-r+.1,.044,.094)
for z,r in ((10,4.68),(23.4,5.34)):
    lathe([(z-.55,r-.74,I),(z-.27,r,Q),(z-.13,r+.03,'Inductor'),
           (z+.11,r+.03,I),(z+.34,r-.18,D)],48)
    del faces[-2:];del ids[-2:]
    poly(verts[-48:]+verts[-240:-192],[(j,(j+1)%48,48+(j+1)%48,48+j) for j in range(48)],'Inductor')
lathe([(0,8,D),(1.6,6,Q),(2,5.5,M),(2.7,5,T),(2.86,5,Q),(3.5,4.6,D),(3.81,3,'Inductor'),(3.94,3,D)],40)
# Enclosed power cell. The upper collector rests on the top coil, and
# the flat end faces are metal from above as well as from the ground.
lathe([(3.83,2.64,I),(4.34,2.64,Q),(4.69,2.36,D),(4.87,2.36,'Inductor'),
       (5.1,2.36,M),(5.54,1.88,'Cell'),(21.88,1.88,I),(22.26,2.26,'Inductor'),
       (22.42,2.26,D),(22.78,2.78,I),(23.04,4.81,D),(23.63,4.96,Q),
       (23.87,4.5,M),(23.98,3.37,I),(24.31,2.95,D)],36)
# The outer refraction layer dissolves into both grounded collars.
lathe([(5.17,2.06,'Flux'),(9.9,2.62,'Flux'),(16,2.58,'Flux'),(22.31,2.17,D)],32)
del faces[-2:];del ids[-2:]
save('BrokenCoil')

def dish(x,y,z,r):
    a=Vector((x,y,z+r*1.7));b=Vector((.51,-.56,.65))
    cyl(D,z,1.8*r,.15*r,x=x,y=y,n=16)
    tube(M,a,a+b*r*.38,r*.22,r,32)
    tube(W,a+b*r*.38,a+b*r*.44,r,r,32)
    tube(D,a,a+b*r*1.23,r*.05)
    tube(H,a+b*r*1.21,a+b*r*1.29,r*.08)

def oval(levels,n=7,scorched=False):
    skin([[(x,y,z) for x,y in rounded(w,d,r,n)] for z,w,d,r,m in levels],[l[-1] for l in levels[:-1]],scorched)
def panel(m,x,y,z,w,h,seed,skew=0,angle=0):
    for i,(a,b) in enumerate(((0,0),(1,0),(1,1),(0,1))):
        fxuv[len(verts)+i]=(a+seed*2,1-b)
    poly([(x+u*cos(angle)+skew*v,y+u*sin(angle),z+h*v) for u,v in
         [(-w/2,0),(w/2,0),(w/2,1),(-w/2,1)]],[(0,1,2,3)],m)
def burn(x,y,z,r,seed):
    panel('Smoke',x,y+.45*r,z+.42*r,3.6*r,5.9*r,seed,2.2*r)
    panel('Flame',x,y,z,2.3*r,2.7*r,seed,.36*r)
    panel('Flame',x,y-.14*r,z-.13*r,1.62*r,1.94*r,seed+1,-.21*r,1.18)
exec(compile(Path(__file__).with_name('spaceport_fracture.py').read_text('utf8'),'spaceport_fracture.py','exec'))

def hangar(broken,hit=False):
    # Continuous eaves, glazing recessed behind a double return and a brushed drip edge.
    oval([(0,10.44,6.04,1.64,B),(.32,10.44,6.04,1.64,M),(.49,10.65,6.24,1.77,D),
          (.87,10.65,6.24,1.77,I),(.93,10.75,6.34,1.87,I),(1.08,10.75,6.34,1.87,B),
          (1.18,10.62,6.2,1.78,"Weathered" if hit or broken else Q),(4.52,10.62,6.2,1.78,Q),(4.73,10.55,6.13,1.71,I),
          (4.83,10.42,6,1.58,D),(4.93,10.05,5.69,1.55,J),(6.91,10.32,5.92,1.78,B),
          (7.02,10.52,6.12,1.97,I),(7.09,10.82,6.35,2.12,I),(7.23,10.89,6.42,2.2,D),
          (7.36,10.89,6.42,2.2,D if broken else T),(7.4,10.9,6.43,2.21,I),
          (7.5,10.9,6.43,2.21,"Weathered" if hit or broken else Q),(7.64,10.86,6.39,2.17,Q),(7.87,10.53,6.11,2,M)],8,broken or hit)
    # Bay doors and their inset tracks. Deep intake chambers have independent fins.
    for s in (-1,1):
        box(D,s*2,-6.26,2.3,3.97,.25,4.6)
        box(I,s*2.08,-6.41,2.33,3.58,.06,3.68)
        box(M,s*2.06,-6.46,2.33,3.46,.075,3.55)
        box(B,s*4.4,-6.4,2.52,.85,.85,5.04)
        box(I,s*4.54,-6.86,2.52,.5,.21,4.87)
        box(C,s*4.14,-6.86,2.36,.046,.054,3.64)
        box(D,s*6.95,-6.24,2.94,3.66,.22,3.26)
        box(I,s*6.95,-6.37,3.02,3.34,.102,2.95)
        box(B,s*6.95,-6.46,3.06,3.12,.12,2.64)
        for j in range(9):
            if hit and s>0 and 3<=j<=6:
                box(D,6.14,-6.71,2.05+j*.212,1.17,.22,.086,tilt=.14*(j-2))
                box(M,7.91,-6.68,2.03+j*.212,.92,.24,.086,tilt=-.16*(j-2))
            else:box(M,s*6.94,-6.53,2.05+j*.212,2.89,.24,.086)
        for j in range(4):
            box(I,s*(5.62+j*.86),-6.68,2.91,.042,.071,1.94,tilt=s*.14)
        for j in range(3):
            box(A,s*(6.14+.19*j),-6.54,4.15,.096,.05,.044)
        box(Q,s*7.58,-6.55,4.17,1.61,.19,.21)
        box(I,s*7,-6.53,1.53,3.44,.34,.15)
        # Ceramic flying struts bridging glazing to the projecting sun visor.
        for x in (4.6,8.63):
            box(I,s*x,-6.06,5.96,.21,.42,2.34,tilt=-s*.34)
            box(Q,s*x,-6.29,5.96,.095,.065,2.32,tilt=-s*.34)
        box(D,s*10.64,0,2.97,.22,7.24,3.12)
        box(B,s*10.77,0,2.93,.17,6.64,2.44)
        for k in range(9):
            if (broken and s==1 or hit and s==-1) and k in range(1,8):
                for edge in (-1,1):
                    tube(M,(s*10.91,edge*3.11,1.94+.24*k),
                         (s*(11.3+.27*sin(k)),edge*(.51+.51*sin(k*4)),1.54+.25*k),.066,n=5)
            else:box(M,s*10.91,0,1.94+.24*k,.26,6.22,.084)
        for y in (-3.45,0,3.45):
            box(I,s*10.95,y,3.18,.37,.26,3.85)
            box(A if broken else C,s*11.15,y,4.08,.051,.07,.92)
        if not broken:mast(s*7,1,7.83,3.6)
    box(I,0,-6.54,4.84,9.95,1.26,.32)
    box(B,0,-6.92,4.72,8.6,.59,.24)
    box(T,0,-7.23,4.74,7.42,.043,.066)
    if hit or broken:
        # Buckled roller doors. Tear the outer paint to expose the dark
        # substrate, then pick out just the torn lip with a bright bevel.
        side=-1 if hit else 1
        rnd=random.Random(701+side)
        for j in range(6):
            x=side*(1.08+j*.36)
            z=4.09-j*.51
            w=rnd.uniform(.071,.168)
            fissure([(x,-6.514,z),(x+side*.34,-6.516,z-.23),
                     (x+side*.26,-6.516,z-.38),(x+side*.36,-6.515,z-.51)],w)
            for i in range(8):
                u=x+rnd.uniform(-.32,.32)
                h=z-rnd.uniform(0,.43)
                a=rnd.uniform(.019,.128)
                plate(rnd.choice((S,B,'Weathered',M)),(u,-6.519,h),(u+a,-6.52,h+.31*a),(u+a*.7,-6.524,h+a*.81))
        for j in range(4):
            x=side*(6.2+j*.59)
            box('Weathered',x,-6.862,1.38+j*.17,.53,.095,.36,tilt=-side*.23*j)
            tube(M,(x,-6.94,1.28+j*.17),(x,-6.94,2.83-.21*j),.034,n=6)
        for j in range(8):
            x=side*(4.63+.51*j)
            tube(M,(x,-6.27,4.74),(x+.29*sin(j),-6.57,4.91+.62*abs(sin(j))),.038,n=6)
        for j in range(4):
            tube(B,(side*(5+j),-6.47,7.32),(side*(5.9+j),-6.47,7.32),.082,n=6)
    if not broken:
        oval([(7.84,8,4.2,3.31,I),(8.09,7.65,4,3.11,D),(8.52,6.98,3.67,3.1,Q),(8.78,6.44,3.2,3,I)],5)
        dish(0,0,8.78,1.7)
hangar(False)
save('Hangar')
# A smaller electrical fire on the second hangar. Preserve the dish and bay access.
hangar(False,True)
for j in range(7):
    box(B if j%3 else M,6.1+.48*j,-4.74,7.88,.65,2.84,.17+j*.043,rot=j*.09,tilt=(j-3)*.24)
box(D,7.29,-5.13,8.17,2.41,.86,.26,tilt=-.31)
swept(B,droop((8.4,-5.11,8.24),(7.37,-6.99,3.07),1.92),.067)
swept(M,droop((8.25,-5.09,8.24),(6.4,-6.88,4.08),1.41),.034)
tube(H,(7.33,-6.77,2.85),(7.51,-6.77,3.13),.049,n=6)
# The wall facing the player has lost its glazing and part of its visor.
break_glass(0,(-7.23,-4.96,5.9),7.86,71,True)
break_glass(0,(6.65,-5.7,5.92),2.69,78,True)
break_glass(0,(9.8,1.83,5.91),3.58,54,True)
break_glass(0,(-2.15,5.6,5.9),5.19,96,True)
fissure([(-8.79,-6.232,4.49),(-9.02,-6.235,3.84),(-8.83,-6.24,3.37),
         (-9.11,-6.24,2.89),(-8.7,-6.24,2.25),(-8.94,-6.24,1.22)],.095)
sink(0,-1,2.91,4.46,.21)
box(I,-8.75,-6.92,4.56,5.2,.61,.32,tilt=-.69)
tube(M,(-6.6,-6.95,6.18),(-10.8,-7.25,1.44),.115,n=7)
swept(B,droop((-5.5,-6.8,6.49),(-10.7,-6.6,4.2),3.32),.079)
spill(-7.7,-7.1,3.19,14)
save('TornHall')
lathe([(0,10,M),(2,8.3,W),(2.52,10,W),(2.78,10,T),(2.88,10,J),(4.35,9.75,M),(4.5,10.15,W),(4.92,10.15,"Weathered"),
       (5.21,9.97,W),(5.48,9.45,M),(5.65,6.45,J),(6.85,6.22,C),(6.93,6.63,W),(7.21,6.56,W),(7.4,6.15,D)],64)
for j in range(10):
    t=j*tau/10
    box(W,9.4*cos(t),9.4*sin(t),1,1.1,1.2,2.7,rot=t,tilt=-.46)
box(D,0,-9.8,1.6,4,1.6,3.2,.22)
box(C,0,-10.61,2.8,3.4,.1,.11)
break_glass(0,(4.2,-8.2,4.1),6.87,81,True)
break_glass(0,(-6.1,-7.38,3.64),3.97,311,True)
break_glass(0,(-2.5,-5.78,6.27),4.13,782,True)
break_glass(0,(1.73,8.9,3.66),5.62,79,True)
sink(0,1,5.4,2.27,.32)
for j in range(4):
    tube(I,(5+j,-7+j*.66,4.8),(5.3+j,-9.5+j*.66,1.21+j*.27),.087)
spill(6,-9,2.94,21)
swept(B,droop((-5,-4.47,6.62),(-7.36,-7.27,4.52),2.41),.071)
box('Weathered',-5.84,-8.62,3.56,3.52,.23,.55,rot=-.57,tilt=.89)
spill(-4.9,-9.33,2.36,24,.74)
save('FracturedDrum')

# Suspended concourse: razor-thin leading edges, shadow gaps and setback clerestory.
oval([(28,20,6,5,D),(30,29,8,7,I),(30.4,30,8.3,7,I),(30.6,30,8.3,7,T),
      (30.8,30,8.3,7,B),(31.8,32,9,8,D),(33.8,41,11.3,10,Q),(34.56,46.5,12.9,12,I),
      (34.93,47,13,12,I),(35.21,47,13,12,D),(35.59,44.8,11.95,11,J),(40.65,47,13.6,13,B),
      (40.91,49,14,13,I),(41.41,51,15,14,Q),(42.25,51,15,14,Q),(42.74,50.6,14.8,14,I),
      (43.04,49.6,14.2,14,D),(43.35,43,12,11,D)],10)
oval([(43.21,36,10,9,I),(43.53,35,9.9,9,J),(48.22,32,9,8,B),(48.55,34,10,9,T),
      (48.75,34,10,9,I),(49.16,34,10,9,Q),(49.97,29,8,7,D)],8)
for s in (-1,1):
    for x in (9,17,25,33):
        box(I,s*x,-12.88,38.1,.41,1.8,5.91,tilt=-s*.43)
        box(Q,s*x,-13.8,38.1,.2,.15,5.91,tilt=-s*.43)
        box(I,s*x,-11.2,33.04,.49,1.35,4.83,tilt=s*.58)
    for y in (-5,5):
        for m,offset,width,d in [(I,0,6,3),(Q,4.2,2.1,2.7),(T,3.05,.26,3)]:
            rows=[]
            for j in range(21):
                t=j/20
                x=s*(11+22*t*t+offset)
                rows.append([(x+a*width,y+b*d,34*t) for a,b in [(-.5,-1),(.5,-1),(.5,1),(-.5,1)]])
            link(rows,m)
    mast(s*23,0,49,10 if s<0 else 6)
dish(14,0,49,3)
# Keep the supporting piers plumb. Tear the soffit and shear a few bays
# of the deck without folding the whole concourse.
south=(verts[:],faces[:],ids[:],strips.copy())
for side,name in ((-1,'AirTerminal'),(1,'SouthHall')):
    verts[:],faces[:],ids[:],old_uv=south
    strips.update(old_uv)
    break_glass(0,(side*25,-12,40),20,88+side)
    break_glass(0,(side*45,1,39),12,53)
    slope=.075 if side<0 else .174
    sink(0,side,9,18,slope)
    for k in range(6):
        x=side*(16+3.61*k)
        h=33-(abs(x)-9)*slope
        tube(D,(x,-7,h),(x+side*4.73,-9,h-5.2-3.4*sin(k)),.26,n=6)
        tube(Q,(x,-7,h),(x+side*3.6,-7,h-2.6),.21,n=6)
    for j in range(9):
        box(M if j%3 else Q,side*(21+j*2.71),-6*sin(j),2.71,6+j,5.3,1.64,rot=j,tilt=j*.53)
    swept(B,droop((side*17,-9,27),(side*40,-8,27),7),.23)
    if side<0:
        burn(-36,-9,4,4.3,15)
        panel('Smoke',-26,-6,16,18,26,11,11)
    save(name)
del south

def gallery(broken=False):
    lathe([(38.6,3.42,M),(40,4.4,W),(41.8,8.5,M),(42.6,8.6,T),(42.85,8.6,J),
           (45.5,9.2,W),(46,9.6,W),(46.8,9.56,M),(47.7,6.6,D),(48,3.9,D)],40)
    mast(0,0,48,3 if broken else 13)
def foot():
    lathe([(0,13,M),(1.1,12.7,W),(4,8,D),(6,6,D),(9,4.8,D)],32)
    for j in range(8):
        t=tau*(j+.5)/8
        link([[(r*cos(t)-v*sin(t),r*sin(t)+v*cos(t),z) for r,v in [(a-1.6,-1),(a,-1),(a,1),(a-1.6,1)]]
             for z,a in [(0,15),(3,12),(7,8),(12,6),(16,5.2)]],W)
foot()
cyl(D,8,32,4.95,3.45)
gallery()
for j in range(8):
    t=tau*(j+.5)/8
    tube(W,(5*cos(t),5*sin(t),15),(3.6*cos(t),3.6*sin(t),40),.44)
    mast(2.4*cos(t),2.4*sin(t),48,rand(3,9))
break_glass(0,(1,7,44),8,22)
for i,(x,y,z) in enumerate(verts):
    if z>39:
        relative=Vector((x,y,z-39))
        verts[i]=Matrix.Rotation(-.38,3,'Y')@relative+Vector((-2,0,38))
tube(D,(-5,4,37),(-9,5.3,29),.31)
swept(B,droop((-8,6,39),(3,7,43),12),.154)
save('BentSpire')

# Rupture surfaces. Broken steel stays put, just the plasma, flames and soot move.
fract=random.Random(449)
def short_circuit(a,b,seed,scale):
    # Voltage jumps between two stripped conductors. Encode strand index and
    # distance along its path for pinned vertex displacement and spark flight.
    a,b=Vector(a),Vector(b)
    rnd=random.Random(seed*191)
    def strand(pts,r,key):
        offset=len(verts)
        swept('Arc',pts,r*scale,3)
        for j in range(len(pts)):
            for k in range(3):fxuv[offset+3*j+k]=(seed*32+key+.25,1-j/(len(pts)-1))
    for j in range(2):
        pts=[]
        for k in range(15):
            t=k/14
            deviation=Vector((rnd.uniform(-.18,.18)+j*.33,rnd.uniform(-.2,.2),rnd.uniform(-.1,.1)))
            pts.append(a.lerp(b,t)+deviation*(scale*sin(pi*t)))
        strand(pts,.042 if not j else .021,j)
    for j,p in enumerate((a,b)):
        # Local corona on the copper contacts, no full-height bolt plane.
        c=p+Vector((0,-.04,0))
        for rotation in (0,pi*.5):
            axis=Vector((cos(rotation),sin(rotation),0))
            for i,(x,z) in enumerate(((-1,-1),(1,-1),(1,1),(-1,1))):
                fxuv[len(verts)+i]=(seed*32+2.5+x*.438, .5-z*.5)
            poly([c+(axis*x+Vector((0,0,z)))*scale*.91 for x,z in ((-1,-1),(1,-1),(1,1),(-1,1))],[(0,1,2,3)],'Arc')
    for j in range(17):
        velocity=Vector((rnd.uniform(-1.96,1.96),rnd.uniform(-1.63,-.23),rnd.uniform(-1.52,1.4)))
        p=a if j%3 else b
        strand([p+scale*(velocity*t-Vector((0,0,1.52*t*t))) for t in (0,.25,.5,.75,1)],rnd.uniform(.022,.034),3+j)
def tear(z,r,h):
    rows=[]
    for b in (0,1):
        rows.append([(cos(t*tau/32)*r,sin(t*tau/32)*r,z+b*h*fract.uniform(.26,1.23)) for t in range(32)])
    link(rows if h>0 else rows[::-1],D,False)
    for i in range(0,32,2):
        p=Vector(rows[1][i])
        tube(M,p*Vector((1,1,0))+Vector((0,0,z)),p+Vector((fract.uniform(-.8,.8),0,h*.46)),.23,n=6)
foot()
cyl(D,8,11,4.96,4.2)
for j in range(8):
    t=tau*(j+.5)/8
    tube(W,(5*cos(t),5*sin(t),15),(4.1*cos(t),4.1*sin(t),fract.uniform(19,24)),.52)
tear(18.9,4.18,3.9)
cyl('Lava',19,.5,4.29,4.09)
for j in range(6):
    x=fract.uniform(-3,2)
    tube(M,(x,1.5,19),(x+fract.uniform(-1,3),-.35,29),.31,n=8)
idx=len(verts)
gallery(True)
tear(29.1,3.89,-3.4)
cyl(D,29,11,3.94,3.44)
for j in range(6):
    t=tau*j/6
    tube(S,(4*cos(t),4*sin(t),fract.uniform(25,30)),(3.55*cos(t),3.55*sin(t),40),.48)
for x in (-3,2):mast(x,0,47,4)
tilt=Matrix.Rotation(.67,3,'Y')
for i in range(idx,len(verts)):
    verts[i]=Vector((.54,.38,21.8))+tilt@(Vector(verts[i])-Vector((0,0,25)))

swept(D,droop((13,-3,34),(3,-3,17),8),.13)
swept(M,droop((18,-2,37),(4,-2,16),11),.086)
burn(-2.7,-3.5,19,5.3,1)
burn(2.5,-4.4,18.95,2.7,3)
burn(11,-5.8,33.4,2.7,5)
# Loose end hanging from the tilted observation deck above a torn rail.
swept(B,droop((14,-4.8,34.8),(10,-5.45,24.4),2.14),.215,6)
tube(S,(10,-5.45,24.4),(9.71,-5.55,23.96),.119,n=7)
swept(I,[(3.8,-2,16),(6,-4,20),(7.41,-5.4,21.93)],.184,6)
short_circuit((9.71,-5.55,23.96),(7.41,-5.4,21.93),2,1.71)
save('Wreck')

hangar(True)
break_glass(0,(6.75,-5.66,5.9),8.43,181,True)
break_glass(0,(-7.94,-5.71,5.89),3.48,86,True)
break_glass(0,(-9.7,1,5.97),3.43,55,True)
break_glass(0,(5.74,5.68,5.89),6.57,77,True)
# The bay door has been ripped from the runner. One leaf hangs across the entry.
for i,(x,y,z) in enumerate(verts):
    if 0<x<3.92 and -6.54<y<-6.35 and z<4.45:
        verts[i]=(x+.54*(4.45-z),y-.57*(4.45-z),z+.24*x)
for j in range(7):
    box(D if j%2 else M,1.6+j*.24,-6.93,1.82,.17,.32,3.98,tilt=.49)
spill(3.2,-7.6,5.71,39,1.35)
for j in range(19):
    x=fract.uniform(1,9)
    box(fract.choice([D,M,B]),x,fract.uniform(-4,2),8.07,fract.uniform(.4,1.4),1,fract.uniform(1,4),tilt=fract.uniform(-.9,1))
for z in (0,.9):
    tube(M,(1,-1,8+z),(8,-1,11+z),.14)
for j in range(6):
    tube(D,(1+j,-1,8+j*.43),(2+j,-1,9.32+j*.43),.085,n=8)
swept(B,droop((8,-1,11),(9,-5,6),2),.058)
swept(D,droop((5,-3,8),(8,-5,7),1.6),.044)
burn(8.15,-1.2,7.7,3.03,6)
burn(9.44,.75,7.65,1.71,8)
# The feed has pulled out of the distribution panel. Track the burnt connector
# to the fractured eave rather than extending an arc through intact glass.
box(B,7.63,-6.8,4.02,1.63,.47,1.48)
box(I,7.63,-7.07,4.02,1.39,.14,1.26)
box(B,7.63,-7.18,4.05,1.21,.09,1.07)
box(M,6.69,-7.48,4.04,.85,.095,1.4,rot=.87,tilt=.17)
for x in (7.23,7.59,7.95):
    tube(S,(x,-7.2,4.15),(x,-7.48,4.15),.088,n=8)
def cable(p0,p1,p2,p3):
    a,b,c,d=map(Vector,(p0,p1,p2,p3))
    return [a*(1-t)**3+3*b*t*(1-t)**2+3*c*t*t*(1-t)+d*t**3 for t in [j/18 for j in range(19)]]
swept(B,cable((8.75,-5.45,7.71),(8.74,-8.65,8.67),(7.22,-7.28,6.84),(8.15,-7.57,5.82)),.089,8)
swept(M,cable((8.69,-5.41,7.73),(8.58,-8.81,8.3),(7.56,-7.44,6.49),(7.68,-7.52,6.09)),.038,6)
tube(S,(8.15,-7.57,5.82),(8.22,-7.57,5.58),.051,n=7)
swept(D,droop((9.13,-5.2,7.42),(7.23,-7.48,4.15),2.13),.049,6)
short_circuit((8.22,-7.57,5.58),(7.95,-7.48,4.15),5,1.)
sink(0,1,5.47,4.51,.29)
tube(Q,(4.7,-7.45,7.25),(10.13,-7.74,.29),.21,n=7)
swept(B,droop((5.12,-7.55,6.87),(10.26,-6.54,5.22),4.21),.062)
save('BrokenBay')
