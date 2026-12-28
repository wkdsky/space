def socket(p,s):
    x,y,z=p
    disk((x,y,z-9),Z,51*s,16,'Basalt',32)
    ring((x,y,z-2.02),Z,48*s,6*s,4,'Inox')
    disk((x,y,z-1.52),Z,42*s,3.04,'Soot')
    bolts((x,y,z-.7),Z,45*s,12,1.55,'Rubber')
    group('HardpointCaps','Pressure lid')
    disk((x,y,z+1),Z,40*s,2,'Petrol',32)
    disk((x,y,z+2.8),Z,32*s,2,'Titanium',8)
    ring((x,y,z+4),Z,26*s,2,1,'Rescue')
    box((x,y,z+4),(28,12,1),'Rubber',.25)
    ink('LOCK',(x,y,z+4.6),7)
def stripe(x,y,z,s,n):
    for j in range(n):
        u=x+j*11
        slab(1,y,1.25,[(u,z),(u+5,z),(u+5+s*6,z+10),(u+s*6,z+10)],'Rescue',.06)
for s in (-1,1):
    y=520*s
    side='R-02' if s==1 else 'L-01'
    def cheek(u,d,pts,m,b=.65):
        slab(1,y+s*u,d,pts,m,b)
    def plate(x,u,z,w,d,h,m,c=0,b=.55):
        box((x,y+s*u,z),(w,d,h),m,b,c,1)
    def mark(t,x,u,z,h,m='Chalk'):
        ink(t,(x,y+s*u,z),h,m,Y*s,Z)
    def stud(x,u,z,r,m='Inox',dep=2):
        disk((x,y+s*u,z),Y,r,dep,m,12,.2)
    group('Hull/'+side,'01  |  Pressure vessel')
    hull(y,[(-574,96,-45,94,29,26,30),(-480,113,-63,119,32,29,37),(-320,118,-68,121,32,30,39),(110,118,-66,118,29,34,37),(298,112,-63,109,29,30,36),(506,94,-53,76,27,29,30),(636,69,-43,43,20,18,21)],'Soot',3)
    # Skid rails and segmented heat shield.
    for x,w,a,l,h in [(-464,212,111,-68,-10),(-217,269,117,-68,-9),(55,262,117,-68,-10),(302,224,110,-66,-12),(478,120,91,-56,-13)]:
        hull(y,[(x-w/2,a,l,h,26,6,13),(x+w/2,a-3,l+3,h+3,27,6,12)],'Basalt',2)
    group('Hull/'+side,'02  |  Shoulder fairings')
    for rows,m in [
        ([(-574,107,1,107,16,29,28),(-500,123,-5,149,16,39,34),(-424,124,4,149,15,36,34),(-380,123,23,130,13,38,25)],'Pearl'),
        ([(-375,120,22,129,13,34,26),(-264,120,16,129,13,35,27)],'Alumina'),
        ([(-259,120,15,129,15,35,33),(-187,125,-5,146,16,42,39),(-79,125,-5,143,17,41,40),(-31,125,10,124,16,34,29)],'Alumina'),
        ([(-27,124,10,124,14,34,28),(71,124,-3,124,14,36,31)],'Petrol'),
        ([(75,124,-4,124,14,36,32),(187,122,-7,124,14,36,32),(293,118,7,118,12,33,29)],'Alumina'),
        ([(297,118,7,118,13,33,31),(377,114,9,111,13,36,35),(488,102,7,91,12,33,32)],'Frost'),
        ([(491,102,7,90,12,32,31),(521,98,6,83,13,31,30)],'Rescue'),
        ([(524,98,6,82,12,31,28),(610,83,5,58,12,25,21),(648,72,5,44,9,16,14)],'Alumina')]:
        hull(y,rows,m,1.75)
    # Dorsal intakes and livery on raked upper planes
    for a,b,h,g,w in [(303,374,118,112,52),(380,485,111,92,52),(526,607,82,59,44),(610,644,59,46,42)]:
        for offset,breadth,m in [(0,w,'Petrol'),(-s*(w/2+6),5,'Basalt')]:
            loft([[(x,y+offset+q,z+t) for q,t in [(-breadth/2,-2),(breadth/2,-2),(breadth/2,1.3),(-breadth/2,1.3)]] for x,z in [(a,h),(b,g)]],m,.35)
    for x,z,w in [(-487,149,105),(-143,146,91)]:
        box((x,y,z),(w,142,8),'Basalt',1.5,15)
        box((x,y,z+4),(w-13,128,3),'Rubber',.7,13)
        for i in range(7):
            box((x+(i-3)*(w-21)/7,y,z+7),(6,112,7),'Titanium',.9)
        for j in [-1,1]:box((x,y+j*66,z+5),(w-30,3,2),'Rescue')
    group('Hull/'+side,'02b  |  Inspection covers')
    # Local basis on the inclined bonnet. Keep paint and latches flush with slope.
    def topPanel(x,z,slope):
        d=V((1,0,slope)).normalized()
        n=d.cross(Y)
        p=V((x,y,z))
        def tile(u,v,w,h,offset,m,cut=1):
            rr=[]
            for dep in (offset-2,offset):
                rr.append([p+d*(u+a)+Y*(v+b)+n*dep for a,b in [(-w/2+cut,-h/2),(w/2-cut,-h/2),(w/2,-h/2+cut),(w/2,h/2-cut),(w/2-cut,h/2),(-w/2+cut,h/2),(-w/2,h/2-cut),(-w/2,-h/2+cut)]])
            loft(rr,m,.21)
        tile(0,0,86,73,2,'Basalt',10)
        tile(0,0,81,68,3.3,'Pearl',9)
        tile(0,0,76,41,4.1,'Petrol',6)
        ink(side,p+n*4.28,21,'Chalk',n,-X)
        for j in (-1,1):
            for i in (-1,1):
                disk(p+Y*26*j+d*28*i+n*3.4,n,2.3,1,'Soot',8,0)
            tile(0,j*47,66,5,1.8,'Titanium')
            for i in range(5):
                tile(i*11-22,j*47,6,4,2.4,'Rubber')
    topPanel(432,101.1,-.18)
    for x,z in [(-320,135),(130,130)]:
        group('Hull/'+side,'03  |  Turret rings')
        socket((x,y,z),1)
    group('Hull/'+side,'04  |  Side radiator & access')
    cheek(121,10,[(-584,-10),(-527,80),(-379,81),(-324,27),(-349,-24),(-551,-28)],'Basalt',3)
    cheek(127,4,[(-566,-8),(-520,66),(-396,66),(-357,-9)],'Rubber',1.6)
    for i in range(10):
        x=-551+i*18
        cheek(130,7,[(x,-6),(x+8,-6),(x+36,61),(x+29,61)],'Titanium',1)
    cheek(127,6,[(-567,5),(-537,87),(-433,98),(-412,83),(-526,76)],'Rescue',1)
    cheek(121,10,[(-347,-25),(-318,51),(-267,82),(-184,86),(-138,8),(-167,-24)],'Pearl',2)
    plate(-246,127,30,109,3,65,'Petrol',11)
    mark(side,-245,128.7,35,36)
    mark('JTS    /    EXPEDITION',-245,128.8,12,7)
    for x in [-303,-185]:
        for z in [0,53]:stud(x,126,z,3)
    # Flush paired external slide rails. UE material and weapon bays are on +Y.
    for x in [-65,125]:
        if s==1 and x>0:continue
        plate(x,123,2,178,5,105,'Soot',13)
        plate(x,126,0,164,2,90,'Pearl',10)
        plate(x,127.5,16,134,2,30,'Basalt',5)
        mark('ACCESS     //     0'+str(1+(x>0)),x,129,17,12)
        stripe(x-72,y+s*127.10,-36,s,6)
        for z in [-42,47]:beam((x-72,y+s*127,z),(x+72,y+s*127,z),2,'Titanium')
    if s==1:
        plate(117,122,15,108,8,95,'Petrol',12)
        mark('FUEL PORT',112,126.2,31,14)
        mark('LH2    /    02',112,126.2,11,9)
        stripe(76,y+126.4,-20,1,7)
        plate(228,120,16,124,12,123,'Basalt',24,2)
        for u,r,d,m in [(126,56,5,'Titanium'),(129,50,5,'Soot'),(133,41,7,'Rescue'),(138,36,6,'Basalt'),(141,30,4,'Inox'),(143,25,3,'Rubber'),(144,19,2,'Petrol')]:disk((228,y+u,16),Y,r,d,m,32)
        bolts((228,652,16),Y,45,12,3)
        ring((228,664,16),Y,23,1.2,2,'Amber')
        box((228,666,16),(26,4,6),'Inox')
        for j in [-1,1]:
            plate(228+j*52,128,16,10,10,32,'Rescue',2)
    group('Hull/'+side,'05  |  RCS & sill')
    cheek(109,14,[(302,-22),(318,74),(376,78),(480,32),(466,-23)],'Basalt',2)
    cheek(117,5,[(315,1),(325,65),(374,65),(457,28),(447,1)],'Cerakote')
    for x,z,r in [(348,33,21),(392,25,16),(428,18,10)]:
        turn((x,y+s*119,z),Y*s,[(0,r),(6,r),(7,r*.83),(0,r*.45)],'Titanium',20)
        stud(x,120,z,r*.53,'Rubber')
    cheek(95,27,[(467,-16),(479,35),(552,24),(578,-8),(525,-24)],'Basalt',1)
    cheek(109,15,[(465,-16),(481,34),(561,26),(572,-8),(536,-27)],'Pearl',1.5)
    plate(508,117,7,60,3,21,'Soot',5)
    plate(508,119,7,41,2,6,'Stbd' if s>0 else 'Port')
    for z,r,m in [(-32,4,'Titanium'),(-44,3,'Bronze')]:
        pipe([(-540,y+s*92,z+6),(-496,y+s*119,z),(-250,y+s*122,z),(219,y+s*122,z),(428,y+s*108,z),(475,y+s*82,z+10)],r,m)
    for x in [-463,-358,-219,-107,19,153,218,333,417]:
        plate(x,111 if x<315 else 103,-35,13,29,31,'Basalt',4)
    for x in [-306,360]:
        plate(x,-113,-2,188,19,105,'Basalt',12)
        plate(x,-123,2,164,2,69,'Petrol',7)
        for z in [-48,50]:plate(x,-123,z,176,4,6,'Inox')
        stripe(x-73,y-s*124.3,-29,s,12)
        ink('DOCK   /   '+side,(x,y-s*124.4,8),16,'Chalk',-Y*s,Z)
        plate(x,-123,39,61,4,4,'Lamp')
    group('Hull/'+side,'05b  |  Breaker access')
    for xx in [304,453]:
        plate(xx,115,19,8,10,40,'Titanium',2)
        for zz in [6,32]:stud(xx,120,zz,2,'Rubber')
    # Armour flange and screw line linked to the bumper.
    cheek(112,11,[(311,-22),(465,-22),(461,-12),(316,-12)],'Titanium')
    for k in range(7):stud(328+k*20,118,-17,2,'Rubber')
    plate(371,117,73,62,3,14,'Petrol',3)
    mark('RCS   /   03',371,118.7,73,8)
    for xx in [318,395,481]:
        plate(xx,102,-30,9,22,9,'Rescue',2)
    for xx in [-230,32]:
        for i in [-1,1]:
            # Raised hinge covers flank the dorsal stripe.
            yy=y+i*68
            zz=136 if xx<0 else 124
            box((xx,yy,zz),(40,24,5),'Titanium',1,4)
            box((xx,yy,zz+2.5),(30,14,3),'Rubber',.6,3)
            beam((xx-9,yy,zz+4),(xx+9,yy,zz+4),2.8,'Inox')
    ink('NO STEP',(34,y,124.22),12,'Chalk',Z,-X)
    ink('NO STEP',(-320,y-64*s,129.2),10,'Basalt',Z,-X)
    group('Hull/'+side,'06  |  Forward impact rail')
    hull(y,[(510,85,-55,-6,19,8,12),(592,84,-54,-19,19,10,10),(648,71,-44,-22,11,8,6)],'Titanium',1.6)
    box((638,y,6),(20,143,85),'Soot',1.7,16,0)
    for j in [-1,1]:
        box((635,y+j*70,8),(26,13,58),'Pearl',1.5,6,0)
        box((649,y+j*70,9),(3,6,31),'Ice')
        ring((613,y+j*47,-54),Y,13,5,8,'Rescue',16)
    group('HardpointCaps','Survey array  /  '+side)
    box((650,y,6),(6,126,71),'Petrol',1,13,0)
    box((654,y,6),(5,119,58),'Cerakote',1,11,0)
    for j in [-1,1]:
        for i in range(3):
            box((657,y+j*(24+i*12),21),(2,10,5),'Ice' if i!=2 else 'Lamp')
        box((657,y+j*37,-12),(3,32,4),'Titanium')
        for zz in (-20,33):
            disk((652.8,y+j*49,zz),X,2.2,1.5,'Inox',8)
        box((659,y+j*37,-12),(2,16,2),'Petrol',.3)
        for k in range(3):box((658,y+j*(25+k*10),0),(3,5,9),'Basalt')
    for r,m,h in [(20,'Titanium',658),(16,'Rubber',660),(13,'Lens',662),(7,'Arc',664)]:
        disk((h,y,6),X,r,3,m)
    ring((664.4,y,6),X,10,1,2.5,'Ice')
