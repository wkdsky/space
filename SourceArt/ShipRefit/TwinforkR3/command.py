group('Cabin','01  |  Pressure cell')
hull(0,[(-463,144,-55,128,30,39,39),(-373,176,-65,204,29,39,47),(-244,182,-65,229,41,44,49),(-37,179,-65,227,35,40,47),(35,168,-65,207,39,37,35)],'Basalt',3)
hull(0,[(23,167,-65,106,35,14,38),(165,159,-65,96,34,13,36),(268,139,-65,78,31,13,34),(301,110,-53,63,26,16,27)],'Soot',3)
# The armoured waist flares below the panoramic windscreen.
hull(0,[(12,176,34,106,16,19,19),(158,167,23,99,21,17,20),(257,149,16,87,20,16,23),(295,117,13,76,17,19,18)],'Alumina',2)
hull(0,[(-455,139,64,146,26,31,20),(-366,177,60,211,16,45,32),(-241,188,64,234,21,42,40),(-70,182,72,233,21,37,36),(43,170,84,210,20,32,27)],'Pearl',2)
hull(0,[(-337,94,194,222,9,11,8),(-240,129,215,234,10,15,6),(-20,128,212,234,12,17,8),(85,107,215,228,11,16,5),(100,94,217,225,8,9,3)],'Frost',2)
group('Cabin','02  |  Flight deck')
box((42,0,150),(13,291,110),'Rubber',4)
for j in [-1,1]:
    y=67*j
    box((89,y,131),(78,65,22),'Basalt',5)
    box((69,y,162),(23,61,78),'Titanium',6,12,0)
    box((83,y,161),(12,52,68),'Rubber',4,9,0)
    box((79,y,194),(26,40,25),'Rescue',4,5,0)
    box((94,y,194),(6,34,21),'Rubber',2)
    box((97,y,190),(2,19,3),'Rescue',.4)
    for q in [-1,1]:beam((112,y+q*22,136),(120,y+q*15,164),3,'Basalt')
    for a in [-1,1]:
        box((91,y+a*17,161),(5,6,55),'Rescue')
        box((117,y+a*31,142),(53,8,10),'Basalt',2)
    # Repeater screens and HUD projectors
    box((170,y,108),(39,76,46),'Basalt',3,10,0)
    box((191,y,115),(5,68,24),'Lens',1.5)
    for a in range(7):
        box((194,y-24+a*8,112),(1,5,3+a%3*4),'Ice' if a<4 else 'Amber',.2)
    box((98,j*120,123),(95,19,47),'Cerakote',3)
    for i in range(8):box((56+12*i,j*120,148),(6,10,3),'Amber' if i%3==0 else 'Ice')
    box((49,104*j,175),(6,6,55),'Ice')
box((133,0,121),(113,26,41),'Soot',4)
for x in range(110,186,13):box((x,0,143),(6,16,3.5),'Ice' if x%2 else 'Amber')
# Inclined consoles with real support columns and colour-coded key banks.
for j in [-1,1]:
    y=j*67
    box((88,j*67,117),(39,51,33),'Soot',2)
    for yy in (-1,1):
        beam((172,y+yy*34,128),(159,y+yy*34,139),3,'Titanium')
    box((165,y,132),(39,78,7),'Cerakote',2)
    for k in range(6):
        for q in range(3):
            box((153+q*6,y-27+k*10,136),(3,7,1),'Titanium' if (q+k)%4 else 'Amber',.2)
    box((111,j*122,102),(95,26,14),'Basalt',2)
group('Cabin','03  |  Pressure glazing')
# Triangulated single sheets. Coated glass is thin, with a paired perimeter seal.
top=[(97,0,218),(91,102,216),(41,155,194),(23,168,181)]
bot=[(283,0,83),(262,112,88),(205,154,95),(28,171,105)]
def pane(a,b,c,d):
    me=bpy.data.meshes.new('Canopy laminate')
    me.from_pydata([a,b,c,d],[],[(0,1,2),(0,2,3)])
    me.materials.append(M['Polarised']);obj('Laminated canopy',me)
for j in [-1,1]:
    t=[V((x,j*y,z)) for x,y,z in top]
    l=[V((x,j*y,z)) for x,y,z in bot]
    for i in range(3):
        pts=[l[i],l[i+1],t[i+1],t[i]]
        pane(*(pts if j==1 else [pts[0],*pts[:0:-1]]))
        beam(t[i],t[i+1],11,'Cerakote')
        beam(t[i]+Z*6,t[i+1]+Z*6,6,'Titanium')
        beam(l[i],l[i+1],8,'Basalt')
        beam(l[i]-Z*5,l[i+1]-Z*5,5,'Petrol')
    for i in range(4):
        if i==0 and j<0:continue
        beam(l[i],t[i],6 if i<2 else 8,'Cerakote')
        beam(l[i]+Z*5,t[i]+Z*5,2.3,'Titanium')
    beam(t[0]+Z*5+X*5,t[1]+Z*5+X*5,7,'Soot',8)
    a=l[1].lerp(l[0],.12)+Z*7
    b=l[0].lerp(l[1],.37).lerp(t[0].lerp(t[1],.37),.17)+Z*5
    beam(a,b,1.55,'Titanium');beam(b-Y*j*23+X*4,b+Y*j*26-X*5,1.8,'Rubber')
    disk(a,Z,4,6,'Basalt')
    beam(t[1],(-80,132*j,218),13,'Petrol')
    beam(l[2],(3,173*j,94),8,'Pearl')
group('Cabin','04  |  Chin optics')
box((300,0,10),(12,185,114),'Basalt',2,24,0)
box((306,0,9),(5,170,92),'Cerakote',1,19,0)
box((309,0,43),(4,146,17),'Petrol',1,4,0)
ink('TWINFORK   /   03',(311.3,0,43),14,'Chalk',X,Z)
for j in [-1,1]:
    hull(91*j,[(195,58,-64,37,15,16,18),(264,49,-64,36,19,11,19),(301,35,-46,22,11,13,14)],'Pearl',2)
    box((303,89*j,-11),(6,54,56),'Petrol',1.5,12,0)
    for i in [-1,1]:box((307,89*j+i*14,-8),(4,5,28),'Lamp' if i==j else 'Ice')
    box((311,53*j,-6),(8,20,44),'Titanium',2)
    disk((316,53*j,0),X,8,5,'Lamp')
    disk((316,53*j,-16),X,5,6,'Amber')
    box((296,107*j,17),(11,33,25),'Titanium',1.3,6,0)
    for k in range(4):
        box((302,107*j,10+k*5),(3,21,2.6),'Rubber',.25)
    for yy in [36,68]:
        for zz in [-30,22]:disk((310,yy*j,zz),X,2.6,4,'Inox',8)
    # Paired reinforced sills just below the side glazing.
    a=V((269,118*j,77));b=V((205,157*j,84));c=V((42,174*j,95))
    pipe([a,b,c],5,'Petrol')
    for q in [.2,.5,.8]:
        u=b.lerp(c,q)
        beam(u-Z*8,u+Z*7,2,'Inox')
    disk((302,j*80,35),X,8,16,'Soot',16)
    disk((311,j*80,35),X,5,3,'Amber',16)
# Removable survey cartridge clears the terminal when replaced.
group('HardpointCaps','Gimballed rangefinder')
disk((317,0,-6),Y,24,78,'Titanium')
for x,r,m in [(332,25,'Soot'),(342,20,'Inox'),(347,17,'Lens'),(350,9,'Arc')]:
    disk((x,0,-6),X,r,8,m)
ring((351,0,-6),X,14,1.4,3,'Ice')
hull(0,[(-255,89,-84,-58,9,9,7),(147,97,-83,-57,9,9,7),(257,70,-73,-56,8,8,6)],'Titanium')
for j in [-1,1]:
    group('HardpointCaps','Gimballed rangefinder')
    ring((317,j*32,-6),Y,25.3,3.2,7,'Basalt',40)
    ring((317,j*32,-6),Y,25.6,1.4,2,'Inox',40)
    group('Cabin','05  |  Thermal vanes & grab rails')
    def flank(x,y,z,w,d,h,m,c=0):
        box((x,j*y,z),(w,d,h),m,.8,c,1)
    flank(-196,183,132,214,14,101,'Basalt',19)
    flank(-196,191,132,194,4,83,'Rubber',15)
    for i in range(9):
        a=-281+i*20
        slab(1,j*194,12,[(a,99),(a+10,99),(a+29,166),(a+20,166)],'Titanium',1)
    flank(-189,190,184,183,10,10,'Rescue')
    flank(-22,178,132,116,12,74,'Petrol',10)
    ink('03',(-21,184.5*j,137),55,'Chalk',j*Y,Z)
    ink('JTS-EXPEDITION',(-21,184.6*j,111),9,'Chalk',j*Y,Z)
    for x in [-364,-307,-79]:
        beam((x,152*j,-31),(x+14,184*j,87),11,'Pearl',8)
    pipe([(-305,161*j,12),(-280,194*j,12),(-86,194*j,12),(-72,167*j,12)],4,'Rescue')
    for x in [-279,-182,-97]:beam((x,165*j,12),(x,194*j,12),5,'Titanium')
    for u in [80,93]:
        pipe([(-359,j*u,191),(-266,j*u,233),(-203,j*u,239),(-82,j*u,239),(5,j*u,223)],4,'Bronze' if u==80 else 'Petrol')
group('Cabin','05b  |  Aft shield')
for j in [-1,1]:
    a=V((-448,90*j,151));b=V((-368,90*j,210))
    beam(a,b,8,'Basalt',8)
    beam(a+Z*4,b+Z*4,5,'Petrol',8)
    for i in range(6):
        t=.16+i*.138;p=a.lerp(b,t)
        beam(p,p-Y*j*57,4.6,'Titanium',8)
        beam(p+Z*1.5,p-Y*j*57+Z*1.5,3,'Soot',8)
    for i in [0,1]:
        beam((-452,j*(16+i*9),143),(-364,j*(16+i*9),210),3,'Bronze')
group('Cabin','06  |  Escape panel')
socket((-120,0,238),1.2)
group('Cabin','07  |  Communication array')
box((4,0,233),(109,130,9),'Basalt',2,19)
box((4,0,239),(96,116,6),'Pearl',1,17)
box((0,0,242),(16,51,4),'Rescue')
ink('ESCAPE',(27,0,242.3),10,'Basalt',Z,-X)
for j in [-1,1]:
    box((-219,j*118,227),(49,30,19),'Petrol',3)
    for a in [-1,1]:
        beam((-219+12*a,j*118,229),(-236+12*a,j*118,260+a*8),3,'Inox')
    disk((-230,118*j,248),Z,7,5,'Port' if j<0 else 'Amber')
    disk((-230,118*j,238),Z,8,16,'Soot')
disk((-285,0,224),Z,39,16,'Titanium')
beam((-288,0,228),(-292,0,243),10,'Basalt')
d=V((-.36,0,.933))
turn((-291,0,243),d,[(-8,8),(-5,28),(4,49),(8,49),(-2,24),(-4,8)],'Pearl')
disk((-291,0,243),d,11,14,'Rescue')
for j in [-1,1]:beam((-291,j*43,247),(-301,0,267),1.5,'Basalt')
disk((-301,0,265),d,6,9,'Titanium')
