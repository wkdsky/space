def tube(p,axis,r,h,m,k=36,b=.35):
    e=min(h*.28,b,r*.22)
    return rawturn('Journal',p,axis,[(-h/2,r-e),(-h/2+e,r),(h/2-e,r),(h/2,r-e)],m,k)
def pin(p,r,length):
    tube(p,Y,r,length,'graphite')
    for s in [-1,1]:
        tip=V(p)+Y*s*length*.5
        tube(tip,Y,.89*r,1.3,'foil')
        trim(tip+Y*s*.73,Y,r*.77,.17*r,.68,'copper',40)
        tube(tip+Y*s*1.1,Y,r*.49,1.4,'nickel',32)
        tube(tip+Y*s*1.8,Y,r*.26,.35,'graphite',6)
def tendon(a,b,r,m):
    a,b=V(a),V(b)
    tube((a+b)*.5,b-a,r,(b-a).length,m,20)
def lug(poly,z,h,m,b=.6,rake=0):
    return grid('Forging',[[(x,y,d+rake*abs(x)) for x,y in poly] for d in (z,z+h)],m,bev=b)
def leg(x):
    def segment(k,z):
        n=hull('Gear'+k)+('Rear' if x<0 else '')
        custom(n,T(x,-555,z),'stock','Gear'+k)
        instance(n,T(x,555,z))
    segment('Upper',-62)
    pin((0,0,0),12,43)
    # Hollow hydraulic sleeve. The knee slides 34 cm into the barrel before the hip turns.
    rawturn('Cylinder',(0,0,0),Z,[(-61,10),(-60,12),(-52,12),(-46,14),(-12,14),(-6,10),(-6,8.4),(-61,8.4)],'magnesium',48,True)
    for z,r,h,m in [(-58,12.6,3,'copper'),(-53,13.1,3,'foil'),(-48,14.4,2,'orange'),(-19,14.55,3,'nickel')]:
        trim((0,0,z),Z,r,2,h,m,40)
    for s in (-1,1):
        form('Shock guard',(0,0,0),Z,[(-50,3,7,15*s,0),(-45,5,13,15*s,0),(-31,6,18,16*s,1),(-14,7,20,16*s,0),(-7,5,15,16*s,0)],'silk',.68,24)
        for i in range(3):
            box((i*4-5,s*21.7,-23-i*1.4),(2.2,1.6,7),'graphite',.45)
    segment('Shin',-132)
    tube((0,0,5),Z,8.1,55,'nickel',48)
    for z,r,h,m in [(-19,10,4,'graphite'),(-21,10.4,1.7,'copper'),(-24,10,4,'foil'),(-27,9,2,'graphite')]:
        tube((0,0,z),Z,r,h,m)
    for s in [-1,1]:
        # Forged clevis ears, torque scissors and a protected braided return loop.
        form('Fork',(0,0,0),Z,[(-43,2.1,5,s*11,0),(-40,3.1,8,s*11,0),(-34,2.8,8.6,s*11,0),(-26,3.3,7.4,s*8,0),(-22,3,6,s*6,0)],'silk',.55,24)
        for a,b in [((0,s*10,-30),(16,s*10,-17)),((16,s*10,-17),(2,s*10,-5))]:
            tendon(a,b,2.55,'foil')
            tendon(V(a)+Y*1.7*s,V(b)+Y*1.7*s,1.06,'graphite')
        for a,z in [(16,-17),(2,-5),(0,-30)]:
            tube((a,s*10,z),Y,3.65,6.2,'graphite',24)
            tube((a,s*13.2,z),Y,2.35,1.8,'copper',24)
            tube((a,s*14,z),Y,1.4,.9,'nickel',12)
        def hose(t):return V((-5-13*sin(pi*t),s*(8+5*sin(pi*t)),1-31*t))
        rawpipe([hose(t) for t in steps(40)],1.48,'tread','Hydraulics')
        for phase in [0,pi]:
            rawpipe([hose(t)+1.47*(Y*sin(38*pi*t+phase)+V((31,0,-13*pi*cos(pi*t))).normalized()*cos(38*pi*t+phase)) for t in steps(146)],.19,'foil','Braid').data.bevel_resolution=0
        for t in [.05,.93]:tube(hose(t),hose(t+.01)-hose(t),2.25,6,'copper',20)
    segment('Foot',-172)
    rawturn('Gimbal',(0,0,0),Z,[(10*sin(t),10*cos(t)) for t in np.linspace(-1.48,1.48,22)],'nickel',48)
    pin((0,0,0),6.4,29)
    tube((0,0,-1),X,5.5,29,'magnesium')
    for s in (-1,1):tube((s*14,0,-1),X,4,2,'copper')
    tube((0,0,-11.5),Z,15.4,7,'graphite',12,.9)
    trim((0,0,-8.7),Z,14.5,2.5,2.2,'copper',48)
    tube((0,0,-15.5),Z,13,4,'foil',12)
    for s in (-1,1):
        for t in (-1,1):
            def leaf(pts):return [(s*x,t*y) for x,y in pts]
            sole=leaf([(6,6),(25,4),(43,9),(47,20),(39,30),(15,29),(5,18)])
            lug(sole,-17.7,5.7,'magnesium',.92)
            lug(leaf([(10,8),(25,6),(41,10),(44,19),(38,28),(16,27),(9,18)]),-19.73,2.6,'foil',.51)
            for j in [0,1,2]:
                lug(leaf([(13+9*j,10),(15+9*j,10),(20+9*j,25),(17+9*j,25)]),-20,2.3,'graphite',.32)
            # Sloped ceramic plume shield, separated by a dark thermal break.
            lug(leaf([(10,9),(26,5),(43,10),(46,19),(38,29),(18,28),(9,19)]),-14,4.3,'foil',.68,.103)
            lug(leaf([(14,10),(27,7),(42,11),(44,19),(37,28),(20,27),(13,19)]),-10.26,2.8,'silk',.68,.109)
            lug(leaf([(34,8.4),(37,9.2),(40,24),(37,27)]),-7.51,.55,'orange',.19,.109)
            tendon((10*s,8*t,-10),(26*s,18*t,-5.3),3.35,'graphite')
            tube((26*s,18*t,-5),Z,4.3,4,'magnesium',24)
            tube((26*s,18*t,-2.9),Z,2.75,1.5,'nickel',24)
            tube((26*s,18*t,-2),Z,1.38,.45,'graphite',6)
            box((27*s,29.4*t,-13.3),(13,2,4.3),'graphite',.75)
            box((27*s,30.47*t,-13.25),(8,.6,1.54),'gold',.28)
for xleg in (250,-470):leg(xleg)
