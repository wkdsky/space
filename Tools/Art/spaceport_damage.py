"""Blast damage for the launch campus. Coordinates and distances in metres."""
def exposure(x,y):
    r=math.hypot(x+440,y-1540)
    # Falloff outside the crater, then the shock front through the north district.
    if r<=1320:
        return min(1.,.64+max(0.,1320-r)*.36/620)
    return max(0.,(1610-r)*.64/290)

def office(x,y,angle,w,d,floors,lean,antenna):
    # Build in the facade frame. The long side facing the apron is -Y.
    if y*cos(angle)-x*sin(angle)<0:angle+=pi
    first=len(verts)
    rnd=random.Random(int(71*x+11*y))
    e=exposure(x,y)
    side=1 if int(x+y)%4<2 else -1
    # Alternate collapse modes along each street, including the rear elevation.
    kind={77:2,132:0,113:1,-124:1,-175:0,-199:2,181:0,228:1,
          -168:1,-216:2,-76:2,53:0}.get(x,int(abs(x))%3)
    high=e>.3
    plant=y>300
    # Distinct failure patterns: a folded end, a stripped frame, a snapped core.
    lost=round(floors*e)
    if not high:lost=1 if floors>5 else 0
    standing=max(0,floors-lost)
    if kind==2 and high and not plant:standing=max(1,standing-1)
    def deck(h,k,u):
        return [(a+u,b,h) for a,b in rounded(w*k*.5,d*k*.5,min(w,d)*.31*k,4)]
    def stack(levels):
        skin([deck(*row[:3]) for row in levels],[m for z,k,dx,m in levels[:-1]])
    plinth=1.3 if plant else 5.25
    stack([(-.75,1.065,0,M),(.54,1.065,0,I),(.84,1,0,B),(plinth,.8,0,D)])
    if not plant:
        for k in (-1,1):
            for j in (-1,0,1):
                u=w*j*.33
                tube(I,(u-1,k*d*.44,.32),(u+1,k*d*.37,5.3),.53,n=6)
            box(M,0,k*.418*d,3.91,w*.77,1.07,.36)
    for j in range(standing):
        z=plinth+4.02*j
        u=j*lean
        face=len(faces)
        stack([(z,1,u,I),(z+.38,1.012,u,Q),(z+.92,.974,u,B),
               (z+1,.949,u,J),(z+3.83,.949,u+lean,M),(z+4.02,1,u+lean,D)])
        # The blast cuts a diagonal path across multiple floors and returns
        # around the end of the building. Leave individual lit bays between holes.
        t=(j+1)/standing
        if high or t>.31 or j==0:
            cx=side*w*(.13+.28*t)+u
            break_glass(face,(cx,-.46*d,z+2.3),w*(.1+.19*e+.067*t),j+17)
            if t>.48:
                break_glass(face,(u+side*.48*w,.06*d,z+2),d*(.23+.48*t),j+74)
        if j==standing-1 and high:
            break_glass(face,(u-side*w*.23,-.46*d,z+2.1),w*.13,j+33)
    # Allow a wing to sag into its supports. Floors near grade still meet the ground.
    hinge=.085*w
    slope=(.43 if kind==0 else .21 if kind==1 else .08) if high else (.24 if kind==0 else .14)
    if x>0 and 175<y<270:slope*=.36
    roof=plinth+4.02*standing
    slope=min(slope,.78*roof/(.53*w+abs(lean)*standing))
    offset=standing*lean
    stack([(roof,1.,offset,D),(roof+.41,1.02,offset,I),(roof+.67,.96,offset,B)])
    if not plant and kind!=2:
        for j in range(5):
            u=side*w*(.084+.08*j)
            tube(M,(u,-d*.46,1),(u+offset,-d*.46,roof),.208,n=6)
        tube(I,(.14*w*side,-.5*d,roof-.8),(.39*w*side,-.51*d,roof-5.9),.24,n=6)
        swept(B,droop((.09*w*side,-d*.51,roof),(.38*w*side,-.54*d,roof-.51),6.9),.137,5)
    sink(first,side,hinge,0,slope)
    # A vertical service riser, cantilevered broken slabs, wrenched balconies.
    count=min(lost,1+kind) if not plant else (1 if e>.92 else 2)
    u0=offset-side*.23*w
    if kind==0 and not plant:
        count=0
        # The first storey has failed. The upper block has rotated into
        # the collapsed end; overlapping plates build a dense rubble pile.
        for j in range(4):
            box(I if j%2 else M,side*w*(.21+.043*j),-.08*d,2.26+j*1.13,w*.53,d*.84,1.01,
                rot=.065*j,tilt=side*(.17+.055*j))
        box(Q,side*w*.24,-d*.4,4.12,w*.53,4.1,1.65,rot=.22,tilt=side*.38)
        for j in range(6):
            tube(M,(-side*6+j,-d*.4,4.7),(-side*6+j*1.7,-d*.6,rnd.uniform(0,3)),.22,n=5)
        for i in range(first,len(verts)):
            a,b,h=verts[i]
            t=max(0,min(1,(a*side/w+.47)*1.16))
            if h>1:
                verts[i]=(a-side*.14*h,b-.092*h,1+(h-1)*(1.-t*(.76 if high else .51)))
    elif kind==2 and not plant:
        count=0
        # Open steel frame with the facade gone. Shorter columns outline
        # the missing corner, exposing daylight between the remaining decks.
        for j in range(5):
            u=offset+side*w*(j-2)*.189
            for sign in (-1,1):
                v=sign*.39*d
                tall=(5-j)*3.39
                tube(I,(u,v,roof-3),(u,v,roof+tall),.32,n=6)
                tube(D,(u,v,roof+tall),(u+side*.17*w,v-1.3,roof+tall-3.8),.25,n=5)
                if j<4:
                    for level in range(4-j):
                        a=roof+level*3.37
                        tube(M,(u,v,a),(u+side*w*.19,v,a),.27,n=6)
                        if (j+level)%2:tube(I,(u,v,a),(u+side*w*.19,v,a+3.37),.18,n=5)
            box(M,u,0,roof+tall,.49,.79*d,.53)
        for j in range(3):
            box(I,offset-side*w*(.12+.08*j),.09*d,roof+3.37*(j+1),w*(.52-.13*j),.68*d,.49)
        box(D,offset-side*w*.24,.23*d,roof+6,w*.13,d*.24,12)
        swept(B,droop((offset-side*w*.38,-d*.39,roof+16),(offset+side*w*.19,-d*.39,roof+6),10),.16)
    if count:
        height=4.14*count+rnd.uniform(.2,2.5)
        box(D,u0,0,roof+.5*height,.204*w,.38*d,height)
        for j in range(count):
            h=roof+.68+j*4.06
            edge=.29*w-(j+.5)*.115*w
            for k in range(5):
                v=(k-2)*d*.164
                end=edge+rnd.uniform(-.11,.06)*w
                length=.43*w+end
                pitch=side*(.061+.071*j) if kind==0 else 0
                box(I if j%2 else M,offset+side*(end-.5*length),v,h,
                    length,d*.164,.58,tilt=pitch)
                u=offset+side*end
                z=h-.5*length*sin(pitch)*side
                box(Q if k%3 else M,u,v,z,2.46,d*.149,.44,tilt=side*rnd.uniform(.25,1.32))
                tube(D,(u,v,z),(u+side*2.8,v+.52,z-rnd.uniform(.21,2.96)),.12,n=5)
            for k in (-1,1):
                x0=offset-side*w*.415
                y0=k*d*.38
                box(I,x0,y0,h+2,.48,.53,4.28)
                box(M,x0+side*w*.141,y0,h+4.02,w*.30,.59,.49)
                tube(D,(x0,y0,h),(x0+side*w*.145,y0,h+4.16),.205,n=6)
                tube(M,(x0+side*w*.31,y0,h),(x0+side*w*.35,y0,h+4.5),.18,n=6)
            if j%2==0:
                box(B,u0,-.2*d,h+1.44,w*.19,.23,3.36)
                box(A,u0,-.22*d,h+1.47,.9,.2,.24)
        if antenna and not plant:
            tube(M,(u0,0,roof+height),(u0+side*antenna*.79,0,roof+height+antenna*.41),.4,.14,8)
    elif antenna and kind==1:
        dish(u0,0,roof+.54,2.3)
    # A detached portion of the elevation has tipped from the broken edge.
    # The exposed end shows the actual section through the slabs and framing.
    if standing and kind==1:
        length=min(.51*w,roof*.95)
        a=Vector((side*w*.38,-d*.512,roof*.73))
        b=Vector((side*(.38*w-length*.81),-d*.58,.39))
        for k in (0,1):
            delta=Vector((-side*k*1.91,0,1.42*k))
            tube(Q,a+delta,b+delta,.44,n=6)
        for k in range(7):
            p=a.lerp(b,k/6)
            tube(M,p,p+Vector((-side*1.91,0,1.42)),.19,n=5)
    if plant or kind==0:
        # Flattened remnant of a second wing, still recognisably stacked.
        for j in range(4):
            box(M if j%2 else Q,side*.31*w,-.38*d+j*.44,.62+1.12*j,
                w*.36,d*.55,.8,rot=.08*j,tilt=side*(.13+.069*j))
    for j in range(17+int(e*17)):
        u=rnd.uniform(-.48,.48)*w
        v=rnd.uniform(-.66,-.48)*d
        size=rnd.uniform(.41,2.8)*(1+e*.44)
        box(rnd.choice((B,M,I,Q)),u,v,size*.18,size*1.7,size*.77,size*.48,
            rot=rnd.uniform(0,pi),tilt=rnd.uniform(-.61,.93))
    # Secondary fires start at floor level, a breached mid-floor or a stair core.
    if high:
        r=2.41+e*6.91
        burn(side*.24*w,-.54*d,max(.18,(roof*.44 if kind==2 else 0)),r,rnd.randrange(2,24))
        if plant:burn(u0,-.24*d,roof+.27,r*.81,rnd.randrange(3,22))
        if e>.91:burn(-side*.36*w,.23*d,1.5,r*.65,23)
    elif kind==2:panel('Smoke',side*.39*w,-.53*d,.56,6,15,11,6)
    for i in range(first,len(verts)):
        u,v,h=verts[i]
        verts[i]=(x+u*cos(angle)-v*sin(angle),y+u*sin(angle)+v*cos(angle),h)

def roof_rupture(x,y,z,r,seed,flaming=True):
    rnd=random.Random(seed)
    for i in range(9):
        t=tau*i/9
        box(B if i%2 else D,x+.46*r*cos(t),y+.44*r*sin(t),z,.91*r,.53*r,.21*r,
            rot=t,tilt=rnd.uniform(-1.28,.34))
    for j in range(3):
        tube(M,(x,y,z),(x+r*rnd.uniform(-1,1),y-r*.57,z+r*rnd.uniform(.48,1.07)),.06*r,n=6)
    if flaming:burn(x,y,z-.11*r,r,seed)
    else:panel('Smoke',x,y,z,2.9*r,4.65*r,seed,1.92*r)
