group('Bridge','01  |  Transverse torque box')
box((-540,0,22),(143,850,145),'Soot',7,31,0)
for z in [-41,96]:
    box((-611,0,z),(35,862,24),'Titanium',3,8,0)
    beam((-633,-433,z),(-633,433,z),6,'Bronze')
for i in range(-4,4):
    y=105*i
    a=(-625,y,94 if i%2 else -41)
    b=(-625,y+105,-41 if i%2 else 94)
    beam(a,b,14,'Basalt',8)
    beam(V(a)-X*9,V(b)-X*9,6,'Inox')
    disk(a,X,18,29,'Titanium')
    disk(V(a)-X*15,X,9,4,'Rescue')
box((-618,0,24),(21,228,81),'Basalt',1.4,16,0)
box((-637,0,25),(17,195,50),'Cerakote',1,8,0)
ink('JTS-EXPEDITION',(-646,0,31),16,'Pearl',-X,Z)
for k in range(-6,7):box((-646,k*11,12),(2,6,3),'Rescue' if abs(k)<5 else 'Ice')
for s in [-1,1]:
    group('Bridge','02  |  Reactor cassette')
    y=206*s
    box((-544,y,46),(180,155,196),'Basalt',5,38,0)
    box((-544,y,121),(141,157,75),'Pearl',4,24,0)
    box((-547,y,161),(119,99,11),'Cerakote',1,13)
    for i in range(8):box((-596+i*14,y,169),(6,84,13),'Titanium',1)
    box((-635,y,68),(22,125,148),'Petrol',3,24,0)
    box((-648,y,61),(11,91,112),'Rubber',2,13,0)
    for i in range(9):
        box((-656,y,16+11*i),(19,76,5),'Titanium')
        if i%2:box((-653,y,21+11*i),(4,64,3),'Amber')
    for j in [-1,1]:
        box((-645,y+j*55,69),(24,18,122),'Alumina',2,5,0)
        pipe([(-640,y+j*43,110),(-647,y+j*43,131),(-611,y+j*43,153)],4,'Rescue')
    for x in [-617,-485]:
        a=V((x,270*s,-27));b=V((x,435*s,111))
        beam(a,b,11,'Inox');beam(a,a.lerp(b,.59),16,'Basalt')
        beam(a.lerp(b,.53),a.lerp(b,.61),17,'Rescue')
    box((-550,s*345,94),(120,110,39),'Foil',4,11)
    for i in range(6):box((-600+i*20,s*345,114),(5,102,10),'Basalt')
    group('Propulsion','03  |  Vector bell')
    y=s*520
    p=V((-545,y,20))
    def lathe(profile,m,k=64):turn(p,-X,profile,m,k)
    disk(p,X,102,37,'Soot',48)
    lathe([(2,105),(34,116),(74,108),(90,91),(85,83),(20,88)],'Titanium',32)
    lathe([(22,79),(64,65),(116,88),(132,93),(132,86),(71,50),(20,57)],'Bronze')
    lathe([(35,75),(77,59),(125,88),(130,86),(76,53),(35,63)],'Soot')
    for x,r,t,d,m in [(29,116,14,13,'Basalt'),(42,115,8,8,'Rescue'),(77,104,15,11,'Soot'),(93,95,12,8,'Inox'),(122,95,9,9,'Titanium'),(132,95,10,5.35,'Inox'),(72,56,5,4,'Arc'),(101,72,4,3,'Ice')]:
        ring(p-X*x,X,r,t,d,m,64)
    disk(p-X*50,X,62,7,'Rubber',48)
    for r in [27,47,54]:ring(p-X*55,X,r,3,5,'Arc')
    disk(p-X*57,X,22,22,'Titanium')
    disk(p-X*69,X,16,5,'Ice')
    for i in range(24):
        a=tau*i/24
        u=Y*cos(a)+Z*sin(a);v=Z*cos(a)-Y*sin(a)
        def petal(x,r,w,t,shift=0):
            return [p-X*x+u*(r+h)+v*(shift+k) for k,h in [(-w,0),(w,0),(w,t),(-w,t)]]
        loft([petal(48,98,12,15),petal(87,87,10,14),petal(119,88,10,8)],'Pearl' if i%6 in (0,1,2) else 'Basalt',1)
        loft([petal(54,21,1.5,28,7),petal(69,28,1.3,25,0)],'Titanium',.4)
        loft([petal(76,51,3,6),petal(126,83,5,5)],'Titanium' if i%3 else 'Bronze',.45)
        if i%3==0:beam(p-X*83+u*57,p-X*119+u*78,1.4,'Arc',8)
    bolts(p-X*134.8,X,90,24,1.65,'Soot')
    for j in [-1,1]:
        box((-564,y+76*j,98),(80,42,39),'Alumina',3,10,0)
        box((-604,y+76*j,98),(6,29,11),'Cerakote')
        box((-608,y+76*j,98),(3,22,5),'Ice')
# Separate unloaded mechanical origins. Z -62 -70 -40 -20 = -192.
legs={}
for x in [250,-470]:
    for s in [-1,1]:
        y=s*555
        leg=('Front' if x>0 else 'Rear')+(' R' if s>0 else ' L')
        path='Gear/'+leg
        legs[leg]=(path,x,y)
        group(path+'/Hip '+leg,'Upper '+leg)
        box((x,y,-61),(135,100,18),'Titanium',2,19)
        disk((x,y,-76),Y,21,107,'Basalt')
        for j in [-1,1]:
            a=y+j*36
            beam((x-47,a,-68),(x,a,-130),10,'Titanium')
            beam((x+39,a,-66),(x+5,a,-129),9,'Inox')
            slab(1,a,17,[(x-40,-72),(x+33,-72),(x+22,-124),(x-11,-131)],'Pearl',3)
            slab(1,a+9*j,3,[(x-19,-76),(x+23,-76),(x+11,-112),(x-1,-115)],'Petrol',1)
            for z,r in [(-76,17),(-132,14)]:
                disk((x,y+53*j,z),Y,r,6,'Inox')
                disk((x,y+57*j,z),Y,r*.72,4,'Rescue')
                disk((x,y+60*j,z),Y,r*.38,4,'Soot',8)
            beam((x-54,y+22*j,-66),(x-11,y+22*j,-127),7,'Basalt')
            disk((x+7,y+16*j,-99),Z,12,57,'Basalt')
            disk((x+7,y+16*j,-119),Z,13,8,'Rescue')
        disk((x,y,-132),Y,16,109,'Basalt')
        box((x+28,y,-94),(18,74,50),'Alumina',2,11,0)
        box((x+38,y,-94),(4,63,14),'Cerakote')
        stripegear=leg.split()[0].upper()
        ink(stripegear+'  //  03',(x+40.2,y,-94),8,'Chalk',X,Z)
        group(path+'/Ram '+leg,'Shin '+leg)
        for j in [-1,1]:
            disk((x+7,y+16*j,-144),Z,8,51,'Inox')
            disk((x+7,y+16*j,-160),Z,10,13,'Titanium')
            beam((x-13,y+j*29,-132),(x-25,y+j*29,-151),5,'Rescue')
            beam((x-25,y+j*29,-151),(x,y+j*29,-172),5,'Basalt')
        disk((x,y,-172),Y,12,85,'Titanium')
        group(path+'/Sole '+leg,'Foot '+leg)
        box((x,y,-182),(134,95,15),'Basalt',1.5,17)
        box((x,y,-176),(112,89,13),'Titanium',2,14)
        for i in range(-3,4):box((x+i*17,y,-190),(11,76,4),'Rubber',.7,3)
        for j in [-1,1]:
            box((x+j*45,y,-171),(31,73,14),'Pearl',2,7)
            box((x+j*64,y,-179),(13,57,17),'Rescue',2,5,0)
            box((x+j*71,y,-179),(2,31,4),'Amber')
            box((x,y+j*47,-181),(69,4,7),'Rescue')
            box((x,y+j*50,-181),(39,2,4),'Amber')
            disk((x,y+j*39,-172),Y,13,10,'Basalt')
            disk((x,y+j*45,-172),Y,7,4,'Inox',8)
