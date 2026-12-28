"""Earth launch campus, in metres. Run from spaceport_blender.py."""
import subprocess,json
land=random.Random(8031)
exec(compile(Path(__file__).with_name('spaceport_damage.py').read_text('utf8'),'spaceport_damage.py','exec'))
# Blender does not ship GEOS. Use the system Python for the plan and
# exchange the constrained triangles in memory, without an intermediate file.
plan=Path(__file__).with_name('spaceport_roads.py')
surfaces,dashes,lamps=json.loads(subprocess.check_output(
    ['py','-3','-B',str(plan)],creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)))
for m,z,triangle in surfaces:
    poly([(x,y,z) for x,y in triangle],[(0,1,2)],m)
for x,y,a in dashes:
    decal(W,x,y,-.097,3.45,.17,a)
    if abs(x)<205 and abs(y)<170:
        for s in (-1,1):
            decal(A,x+s*4.49*sin(a),y-s*4.49*cos(a),-.084,.34,.16,a)

def luminaire(x,y,a):
    def at(u,v,z):return (x+u*cos(a)-v*sin(a),y+u*sin(a)+v*cos(a),z)
    near=max(abs(x),abs(y))<205
    if near:
        cyl(M,-.58,1.15,.38,.29,x,y,n=8)
        cyl(O,.57,.22,.28,.28,x,y,n=8)
        box(D,x,y,1.02,.45,.43,.54,rot=a)
    tube(M,at(0,0,-.58),at(0,0,6.23),.165,.094,6)
    tube(I,at(0,0,6.2),at(0,1.74,6.95),.135,.084,6)
    box(D,*at(0,2,6.91),.68,1.93,.27,rot=a)
    box(W,*at(0,2,7.07),.7,1.87,.11,rot=a)
    box('Gold',*at(0,2,6.74),.65,1.74,.17,rot=a)
    if near:
        for sign in (-1,1):
            box(A,*at(sign*.35,2,6.82),.049,1.63,.082,rot=a)
        box('Gold',*at(0,2.99,6.82),.54,.06,.13,rot=a)
    # A soft elliptical footprint below every emitter. UV0 covers the lens.
    for i,(u,v) in enumerate([(-10,-6),(10,-6),(10,6),(-10,6)]):
        fxuv[len(verts)+i]=(.5+u/20.,.5+v/12.)
    poly([at(u,v+3.4,-.062) for u,v in [(-10,-6),(10,-6),(10,6),(-10,6)]],[(0,1,2,3)],'RoadPool')
for lamp in lamps:luminaire(*lamp)

# EV parking: six-metre stalls clear of the through lanes. Glazed cabs,
# wheel arches, rear lighting, charge stands, bollards and end stops.
def rover(x,y,j):
    box(B,x,y,.46,2.38,4.69,.57,.41)
    box(Q if j%3 else O,x,y,.99,2.49,5.04,.81,.48)
    box(G,x,y+.31,1.66,2.28,3.72,1.17,.68)
    box(I,x,y+.37,2.25,2.36,3.63,.24,.69)
    box(D,x,y+.34,2.39,1.8,2.6,.1,.26)
    for s in (-1,1):
        for t in (-1,1):
            py=y+t*1.61
            tube(B,(x+s*.93,py,.35),(x+s*1.294,py,.35),.55,n=10)
            tube(S,(x+s*1.285,py,.35),(x+s*1.31,py,.35),.31,n=10)
        box(M,x+s*1.15,y+.42,1.76,.085,.17,.98)
        box('Heat',x+s*.89,y+2.55,1.08,.4,.1,.16)
        box('PadLight',x+s*.78,y-2.55,1.07,.67,.085,.155)
        box(M,x+s*1.24,y-.1,1.06,.085,3.4,.13)
    box(D,x,y-2.54,.74,1.27,.13,.31)
for start,y in [(65,-81.4),(-108,-6.6)]:
    for j in range(10):
        x=start+j*3.6
        decal(W,x,y,-.119,.115,6.1)
        if j==9:break
        x+=1.8
        box(M,x,y+2.73,-.007,2.3,.34,.29,.1)
        for side in (-1,1):box(O,x+side*.71,y+2.73,.151,.38,.29,.05)
        if j%2==0:
            box(I,x+1.39,y+2.86,.73,.52,.38,1.86,.09)
            box(D,x+1.39,y+2.64,1.28,.42,.09,.65)
            box(C,x+1.39,y+2.57,1.43,.26,.06,.086)
        if j in (0,1,3,6,8):rover(x,y,j)
    decal(W,start+16.2,y+3.03,-.111,32.4,.13)

# Service buildings sit on contiguous pavement. Drain channels and sealed
# trenches define its edge, stopping short of the service-road entrances.
box('Paving',0,0,-.487,218,224,.41,13)
for s in (-1,1):
    for y,d in [(52,37),(-56,17)]:
        x=s*39
        decal(D,x,y,-.206,.72,d)
        for j in range(int(d*2)):
            decal(M,x,y-d*.5+j*.5+.18,-.19,.7,.145)
    # Hazard setbacks at the taxi lane ends and recessed hangar work bays.
    for y in (-8,-22):
        for dx in (49,53,57):
            cyl(M,-.32,1.12,.2,.17,s*dx,y,n=8)
            cyl(O,.8,.28,.17,.17,s*dx,y,n=8)
            cyl(A,1.08,.12,.17,.16,s*dx,y,n=8)
    for y in (-33,41):
        for dx in (47,51,55):
            decal(O,s*dx,y,-.196,2.8,.19)
    for y in (-27,28):
        decal(O,62*s,y,-.221,28,.21)
        for i in range(16):
            decal(W,s*(48+i*1.74),y+.7,-.208,.74,.23,-.52)
    # Low modular pump skids, supply pipes with clamped bends, cooling fins.
    for j in range(3):
        x=s*(65+j*7)
        y=32
        box(D,x,y,.26,6.6,10.6,1.06,.59)
        box(Q,x,y,2.12,6.26,9.95,3.18,.76)
        box(I,x,y,3.87,6.81,10.4,.49,.93)
        for off in (-2.23,2.23):
            cyl(D,4.08,.22,2.07,x=x,y=y+off,n=20)
            ring(M,4.32,2.07,.21,.18,x,y+off,n=18)
            for k in range(7):
                box(M,x,y+off,4.39,3.79,.13,.09,rot=pi*k/7)
        box(D,x,y-5,2.33,5.48,.21,2.11)
        for k in range(6):box(M,x,y-5.18,1.58+k*.28,5.21,.26,.12)
        box(A,x,y-5.07,3.54,1.49,.21,.11)
        if j==1:roof_rupture(x,y-2,4.33,1.28,7+s,False)
    for t in (-1,1):
        y=21+t*.71
        swept(I,[(s*57,y,-.41),(s*57,y,1.72),(s*58,y,2.72),(s*83,y,2.72),
                 (s*84,y,1.72),(s*84,y,-.41)],.4)
        for j in range(6):
            x=s*(59+j*4.51)
            tube(O,(x,y,2.72),(x+.22,y,2.72),.46)
            box(M,x,y,1.1,.31,.49,2.8)
    for j in range(7):
        x=s*(56+7*j)
        box(D,x,-29,.21,5.91,3.11,.98,.24)
        box(M,x,-29,1.58,5.7,2.88,2.35,.28)
        for k in range(6):box(I,x-2.46+.98*k,-29,1.71,.17,3.06,2.04)
        box(O,x,-29,2.83,5.9,3.05,.16)
        for side in (-1,1):
            box(I,x+side*2.7,-30.51,1.65,.16,.14,2.49)
            box(D,x+side*1.3,-30.55,1.57,2.4,.14,1.5)
            for k in range(4):box(M,x+side*1.3,-30.67,1.04+k*.31,2.25,.14,.086)
        box(A,x,-30.59,2.14,.83,.14,.17)

# Leave a broad, low opening on the strike bearing. The towers cluster around
# the rail stops, with enclosed links above recessed lobbies.
for args in [(77,202,-.24,56,26,8,.22,11),(132,202,.12,39,24,4,-.18,0),
             (113,246,-.27,47,26,11,-.24,14),(-124,201,.24,53,28,5,-.96,7),
             (-175,212,.2,35,23,9,.5,11),(-199,177,.2,30,21,3,0,0),
             (181,-74,1.15,64,31,5,1,8),(228,-105,1.15,62,27,8,-.75,0),
             (-168,-51,1.72,48,23,3,.81,0),(-216,-65,1.73,56,29,6,-.74,9),
             (-76,-206,.19,66,25,4,-.32,6),(53,-223,-.1,44,26,7,.66,9)]:
    office(*args)
# The access highway ends at a collapsed processing plant on the outer rim.
for px,py,w,d,h in [(-345,744,65,44,10),(-226,765,76,41,14),(-374,821,91,55,9),
                    (-231,863,66,37,11),(-147,487,57,32,8),(-84,483,35,30,5)]:
    box('Paving',px,py,-.48,w+9,d+10,.42,3)
    office(px,py,0,w,d,h,0,0)
for x,y,a in [(105,202,0),(-149,206,-.21),(204,-89,-.46),(-193,-58,.16)]:
    # Torn elevated links. Opposite ends remain attached at the building.
    for end in (-1,1):
        pitch=-end*(.62 if end<0 else .31)
        for m,z,h,d in [(M,12,.77,5.7),(G,13.92,2.89,5.3),(Q,15.63,.74,6)]:
            box(m,x+end*11*cos(a),y+end*11*sin(a),z-abs(sin(pitch))*8,16,d,h,rot=a,tilt=pitch)
        tube(M,(x+end*4,y-2.6,9),(x+end*3,y-2.6,4.6),.28)

# Double-track guideway and deep covered stations.
for x in range(-200,201,25):
    if x in (-75,75):continue
    box(D,x,139,.09,5.2,6.8,1.48,.71)
    for s in (-1,1):
        tube(Q,(x,139+s*.74,0),(x,139+s*3.68,7),.89,.62,8)
    box(I,x,139,6.62,3.4,10,.74)
for m,z,h,w in [(D,7.28,.8,9.9),(Q,7.86,.41,10.1),(M,8.18,.27,9.64)]:
    box(m,0,139,z,524,w,h)
for s in (-1,1):
    box(T,0,139+4.99*s,7.49,510,.23,.125)
    for edge in (-1,1):
        box(I,0,139+s*2.27+edge,8.39,510,.24,.21)
    for x in range(-200,201,10):box(A,x,139+5.1*s,7.95,.82,.22,.19)
    x=s*224
    box(D,x,139,3.62,59,17,8.55,4)
    for k in (-1,1):
        for j in range(-2,3):
            u=x+j*11.68
            v=139+k*7.48
            if j==s or j==0:
                for edge in (-1,1):
                    plate(G,(u-5.84,v,11+3*edge),(u+5.84,v,11+3*edge),(u+2*edge,v,11+edge))
                tube(I,(u-5.68,v,8.2),(u+3.9,v,14.2),.26)
            else:box(G,u,v,11.4,11.72,.6,6)
            box(W,u-5.75,v,11.4,.62,.65,6)
    box(Q,x,139,14.41,63,20,1.08,7)
    box(T,x,139,13.72,62,19,.26,6)
    box(I,x,139,15.23,53,16,1.19,6)
    damage=exposure(x,139)
    box(Q,x+s*6,130,10.8,19,1,.73,tilt=-.32*s)
    if s<0:burn(x-5,130,8.3,2.27+7*damage,19)
    else:swept(B,droop((x-6,130,14),(x+11,130,14),9),.17)
    # One opaque section. Each piece carries its lane and paint index in UV0.
    def car_part(color,x,y,z,w,d,h,r=0):
        start=len(verts)
        box('Express',x,y,z,w,d,h,r)
        for i in range(start,len(verts)):fxuv[i]=(color+(8 if s<0 else 0),0.)
    for j in (-1,0,1):
        x=j*12.35
        y=139+s*2.27
        car_part(1,x,y,8.74,12.32,2.38,.54,.72)
        car_part(0,x,y,9.55,12.17,3.41,1.23,1.44)
        car_part(1,x,y,10.76,11.85,3.28,1.22,1.41)
        car_part(0,x,y,11.53,11.77,3.37,.42,1.42)
        for edge in (-1,1):
            car_part(3,x,y+edge*1.715,9.81,9.68,.085,.19)
            for v in range(-3,4):car_part(1 if j==(0 if s>0 else -1) and abs(v)<3 else 2,x+v*1.3,y+edge*1.65,10.76,1.07,.12,.76)
        if j:car_part(4,x+j*6.08,y,9.55,.24,1.15,.24)
    # Both trains use the car's lane bit in UV0. The moving plume and the
    # roof breach share its exact sinusoidal track offset, even at reversal.
    x=1.26 if s>0 else -13.7
    seed=1 if s>0 else 5
    car_part(1,x,y,11.81,6.3,3.12,.24,.26)
    car_part(3,x,y-1.1,11.99,4.21,.34,.21)
    for j in range(5):
        car_part(1,x-2.4+1.13*j,y+.72,12.01,.47,1.12,.7+.53*sin(j*2))
    panel('TrainSmoke',x,y,12.21,16,26,seed,9*s)
    panel('TrainFire',x,y-.91,11.72,9.4,10.8,seed,.95*s)
    panel('TrainFire',x-2.15,y-.76,11.58,6.16,7.67,seed+1,-.86*s,1.27)
    panel('TrainFire',x+1.81,y-1.73,10.28,4.24,5.36,seed+2,.87)
# Cryogenic plant, downlink antennas and a staggered solar field.
for s in (-1,1):
    for j in range(3):
        x=s*(163+j*23)
        y=53
        start=len(verts)
        lathe([(-.8,9,D),(1.,9,M),(1.8,7.9,Q),(15,7.9,I),(16,7.8,Q),
               (18,6.6,I),(19,4.9,D),(19.45,3.8,D)],24,x,y)
        for z in (3,12.5,15):
            ring(O if z<15 else M,z,7.97,.15,.58,x,y,n=24)
        tube(M,(x,y-6.5,3.5),(x,y-14,3.5),.66)
        if j==(2 if s<0 else 0):
            # Pressure loss crumpled the shoulder and buckled its retaining bands.
            for idx in range(start,len(verts)):
                u,v,h=verts[idx]
                t=max(0,min(1,(h-3)/10))
                verts[idx]=(u+s*3.43*t,v-1.82*t,h-t*(6.3+sin(u*.76)*1.47+(v-y)*.38))
            tube(I,(x-5,46,4),(x+5,44,8),.42)
            swept(M,[(x,46,6),(x-3,42,8),(x-5,41,2),(x-7,42,.1)],.22)
            if s<0:burn(x,45,3,2.82,9)
            else:panel('Smoke',x,45,5,7,16,7,8)
        else:
            box(A,x,y,19.63,.45,.45,.45)
            # A blown pressure seam peels the insulation off the shoulder.
            for k in range(4):
                u=x-3+s*j+1.2*k
                z=10+2*sin(j+k*.65)
                tube(B,(u,45,z),(u+.74,44.65,z+3.27),.33,n=6)
                box('Weathered',u,44.59,z,1.12,.24,3.05,rot=.66*s,tilt=.2*k)
            swept(B,droop((x-3,45,14),(x+2,45,10),5.41),.147)
    tube(I,(s*140,39,3.5),(s*214,39,3.5),.72)
    for j in range(6):box(D,s*(141+14*j),39,1.32,.67,2.1,4)
    for x,y,r in [(92,68,6),(146,-146,9),(188,-162,7),(265,76,12)]:
        cyl(M,-.75,3.4,r,r*.78,x*s,y,n=18)
        start=len(verts)
        dish(x*s,y,2.65,r)
        if x==92 and s<0:
            for j in range(start,len(verts)):
                a,b,c=verts[j]
                verts[j]=Matrix.Rotation(1.04,3,'Y')@Vector((a-x*s,b-y,c-2.65))+Vector((x*s,y,2.65))
    for i in range(6):
        for j in range(4):
            x=s*(265+20*i)
            y=-78-j*13
            box(M,x,y,1.11,2,2,3.54)
            box(I,x,y,3.3,17.8,9,.46,tilt=.24*s)
            for k in (-1,0,1):
                box(G,x+k*5.67,y,3.63-k*s*1.39,5.67,8.74,.21,tilt=.24*s)
for x,y,w,d in [(-79,211,11,77),(122,177,11,38),(-165,175,13,68),(165,13,87,15),
                (163,-16,65,32),(-161,-14,67,31),(243,256,12,188),(-105,-172,10,131),
                (61,-163,10,111),(-78,-139,115,11),(43,-174,89,11)]:
    decal('Deck',x,y,-.48,w,d)
# Set the apron and buildings into hardstands with perimeter lighting.
for x,y,w,d in [(-69,-79,101,79),
                (157,121,116,50),(184,52,81,51),(-184,52,81,51),(-183,196,185,97),
                (131,219,181,103),(201,-87,111,118),(-191,-62,102,98),
                (-76,-206,94,57),(53,-223,72,53),(-223,139,78,43),(224,139,78,43)]:
    box('Paving',x,y,-.55,w,d,.4,5.5)
    for s in (-1,1):
        decal(M,x,y+s*(d*.5-1),-.311,w-11,.85)
        for t in (-1,1):
            box(A,x+t*(w*.5-5.8),y+s*(d*.5-1),-.03,1.45,.42,.43)
# Rescue beacons, each with two reflector bands, and the outer approach lights.
for j in range(14):
    for side in (-1,1):
        x=14+side*9
        y=166+10*j
        box(M,x,y,.09,1.3,1.3,1.35)
        box(C if j%4 else A,x,y,.96,1.35,1.35,.49)
for x,y in [(-33,98),(38,98),(-31,239),(37,239),(-108,52),(113,-34),(-175,358),(272,360),
            (-188,467),(-249,579),(-273,692),(-110,-117),(133,-130),(-281,112)]:
    cyl(M,-.7,2.7,2,1,x,y,n=8)
    for z,m,r,h in [(2,W,.54,7),(9,O,.54,2),(11,W,.48,3),(14,O,.48,1),(15,A,.56,.76)]:
        cyl(m,z,h,r,x=x,y=y,n=8)
    box(I,x,y,8.65,5,1.1,.52)
    for s in (-1,1):box(C,x+s*2.41,y,8.87,.61,1.22,.5)
save('Aftershock',0)
