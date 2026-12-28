group('04   /   Monocoque')
# One folded surface sweeps from the tail around the cheeks, returning into the display recess.
# Stations are x, half breadth, lower/upper tangent and squareness.
body=[(-401,130,-18,130,.335),(-403.5,146,-28,140,.335),(-405,150,-32,144,.335),(-402,151,-33,145,.335),
 (-289,182,-48,130,.22),(-141,194,-53,119,.26),(12,184,-54,106,.26),(123,174,-54,95,.24),
 (194,167,-53,90,.23),(242,158,-52,86,.24),(276,144,-52,82,.29),(297,127,-52,77,.35),
 (307,108,-52,73,.39),(310,96,-51,69,.43),(312,86,-50,65,.47),(312,81,-49,62,.49),
 (309,77,-48,59,.49),(303,76,-48,58,.49),(301,76,-48,58,.49),(300,76,-48,58,.49)]
def cpoint(row,t):
    x,w,l,h,a=row;c=cos(t);s=sin(t)
    y=w*c*(1+a*s*s);z=(l+h)/2+(h-l)/2*s*(1+a*c*c)
    if x>=301 and w<=96:
        # Blend into an almost rectangular return, preserving gasket corners.
        u=max(0,min(1,(96-w)/15))
        y=y*(1-u)+u*w*c/(c**20+s**20)**.05
        z=z*(1-u)+u*((l+h)/2+(h-l)*.5*s/(c**20+s**20)**.05)
    return V((x,y,z))
o=grid('One-piece pressure cell',[[cpoint(r,t) for t in angles(96)] for r in body],'silk',2)
o.data.materials.append(M['carbon']);o.data.materials.append(M['graphite']);o.data.materials.append(M['foil'])
for p in o.data.polygons:
    i,j=divmod(p.index,96)
    if i==0:p.material_index=2
    elif i==1:p.material_index=3
    elif i>=15:p.material_index=2
    elif i==14:p.material_index=3
    elif 52<=j<92 and i<12:p.material_index=1
    elif j in [51,92] and i<12:p.material_index=2
box((300,0,5),(4,150,106),'graphite',.7,'DATUM | X302 | 148 x 104')
part('SM_Ship_CentralTerminal',(308,0,5),-pi/2)
def cp(u,t):
    i=int(u);return V(spline([cpoint(r,t) for r in body[i:i+4]],u-i))
for s in [-1,1]:
    def cheek(u,t):return cp(u,t if s>0 else pi-t)
    for k in range(2):
        pipe([cheek(12.35+k*.4+.43*sin(pi*t),-.48+1.44*t)+X*(1.1 if k==0 else .3) for t in steps(60)],2.4 if k==0 else 1.35,'teal' if k==0 else 'ice')
    pipe([cheek(2+8.1*t,-.20+.29*t)+Y*s*.22 for t in steps(140)],1.42,'orange')
    pipe([cheek(5+5.2*t,.035+.12*t) for t in steps(100)],.85,'graphite')
    for j in range(3):
        pipe([cheek(8.8+j*.16+.3*t,.22+.48*t) for t in steps(25)],2,'graphite')
# Canopy is a single arched spline over the sill. Rear stations are an opaque load-bearing spine.
can=[(-399,58,58,129),(-382,93,65,146),(-348,119,67,169),(-311,139,70,192),
    (-248,166,70,222),(-155,176,69,229),(-66,171,66,230),(14,162,62,226),
    (103,152,56,205),(181,138,51,172),(242,114,48,126),(276,83,44,96),(292,47,40,76),(296,15,40,61)]
def arch(r,t):
    x,w,z,h=r
    return V((x,w*sin(t)*(1+.14*cos(t)**2),z+(h-z)*cos(t)))
def ap(u,t):
    i=int(u);return V(spline([arch(r,t) for r in can[i:i+4]],u-i))
narc=48
o=grid('Panoramic | laminated',[[arch(r,(t-.5)*pi) for t in steps(narc)] for r in can],'canopy',2,False,False,flip=False)
for m in ['silk','graphite','teal']:o.data.materials.append(M[m])
for p in o.data.polygons:
    i,j=divmod(p.index,narc)
    if i<6:p.material_index=1 if 4<j<43 else 3
    if i==5 or j in (0,47):p.material_index=2
if o.data.polygons[narc*7+24].normal.z<0:o.data.flip_normals()
for s in (-1,1):
    for angle,r,m in [(1.41,5,'graphite'),(1.395,2,'nickel'),(1.35,1.7,'teal')]:
        pipe([ap(1+9.5*t,s*angle) for t in steps(100)],r,m,'Sill')
    pipe([ap(4.94+2.87*u**1.28,s*(.16+1.25*u)) for u in steps(80)],5.4,'graphite','A-pillar')
    pipe([ap(4.94+2.87*u**1.28,s*(.16+1.25*u))+V((1,s*3.8*u,4*(1-u))) for u in steps(80)],2.3,'foil')
    for angle,r,m in [(.39,1,'foil'),(.48,1.6,'orange'),(.94,1,'graphite')]:
        pipe([ap(.75+4.24*t,s*angle) for t in steps(80)],r,m)
    # Strake ends forward of the removable collar.
    oval('Flying spine',[(-396,s*90,84,3,3),(-357,s*101,112,15,18),(-310,s*124,133,20,24),(-268,s*138,139,21,20),(-206,s*148,138,13,16),(-112,s*147,103,3,3)],'silk')
for u,r,m in [(4.96,5,'graphite'),(4.89,1.7,'nickel'),(4.79,2.4,'teal')]:
    pipe([ap(u,(t-.5)*pi) for t in steps(120)],r,m,'Hoop')
group('05   /   Interior')
# Raised cockpit with double bucket seats, harnesses and holographic repeaters.
oval('Carbon glare shield',[(112,0,95,55,6),(143,0,98,120,13),(182,0,90,116,14),(229,0,79,80,12),(244,0,81,54,8)],'carbon')
for j in range(-4,5):
    box((186+2*abs(j),j*12,101.4-.17*j*j),(11,7,5.2),'teal' if j%2 else 'foil',.7)
box((-76,0,142),(16,211,107),'carbon',7)
for j in (-1,1):
    y=j*60
    box((9,y,112),(107,73,37),'graphite',10)
    box((2,y,131),(70,60,16),'tread',7)
    box((-16,y,154),(23,68,91),'foil',11)
    box((-6,y,154),(20,59,82),'tread',9)
    box((-9,y,190),(32,43,27),'orange',11)
    box((5,y,190),(11,36,23),'graphite',5)
    text('R   04',(10.7,y,190),6,X)
    for a in [-1,1]:
        pipe([(9,y+a*14,184),(10,y+a*15,192),(9,y+a*12,199)],1,'orange')
        box((4,y+a*28,158),(29,14,58),'graphite',6)
        box((5,y+a*15,161),(6,6,47),'orange',2)
        box((10,y+a*15,157),(5,7,8),'nickel',1)
        box((34,y+a*35,132),(67,10,17),'carbon',4)
        rod((86,y+a*27,95),(100,y+a*24,141),3,'foil')
        rod((94,y+a*14,126),(79,y+a*14,132),3.8,'foil')
        rod((79,y+a*14,132),(70,y+a*18,152),3,'graphite')
    rod((70,y-18,146),(70,y+18,146),2.5,'graphite')
    box((104,y,127),(33,68,22),'graphite',6)
    box((120,y,128),(4,56,15),'oled',1)
    for i in range(11):
        box((122.3,y-24+i*4.8,127),(.8,2.9,2+6*sin(i/4)**2),'ion' if i<8 else 'gold',.2)
    for i in range(7):
        box((100,y-24+i*8,138),(11,4,1.5),'teal' if i%3 else 'ion',.4)
    for i in range(4):box((-65,y-21+i*14,170),(7,4,30),'ion' if i==0 else 'foil',1)
box((82,0,114),(142,33,40),'carbon',6)
for i in range(8):
    for j in [-1,1]:box((39+12*i,j*6,134),(7,8,2),'gold' if i==3 else 'ion' if i%2 else 'foil',.5)
box((149,0,117),(15,31,26),'graphite',4)
box((157,0,118),(2,24,18),'oled',.6)
for j in [-1,1]:box((158.5,j*6,118),(1,3,12),'ion',.25)