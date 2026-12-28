stations42={'Material':T(-65,646,-5),'Weapon':T(125,-646,-5)@R('Z',180)}
custom('SM_Dock_Strut',stations42['Material']@dock_pose('Material',1)['Rod-1'])
rawturn('Ram',(0,0,0),Z,[(-50,1.35),(-47,1.6),(50,1.6)],'nickel',12)
trim((0,0,-22),Z,2.1,.6,54,'graphite',12)
trim((0,0,4),Z,2.17,.65,3,'orange',12)
for kind,root in stations42.items():
    wm=kind=='Weapon'
    L=75 if wm else 66
    c='gold' if wm else 'ion'
    code='WM-02' if wm else 'MP-01'
    transforms=dock_pose(kind,1)
    def item(s):custom(dock(kind,s),root@transforms[s],relation=kind)
    for key in ['Rod-1','Rod1']:
        if not wm and key=='Rod-1':continue
        instance('SM_Dock_Strut',root@transforms[key],kind)
    item('Mount')
    # Recessed tunnel. Trim the R4.1 skin locally on the equipped variant only.
    plate((0,-177,0),2*L+4,117,4,'graphite')
    plate((0,-174,0),2*L,111,4,'foil')
    plate((0,-171,0),2*L-6,100,3.6,'carbon')
    label(code,0,-168.8,1,18,c)
    for a in [-1,1]:
        blade((0,-169,21*a),82,1.35,'display')
        for j in range(5):blade((0,-169,a*(28+j*3)),73-j*8,1.5,'foil')
        for j in range(3):bar((a*(L-4),-123+35*j,0),(1.4,1.5,85),'display')
        ax=62 if wm else 53
        disc((a*(ax+7.8),-65,28),X,5,11,'foil',0,16)
        disc((a*(ax+2.5),-65,28),X,4,.6,'orange',0,16)
    for a in [-1,1]:
        # Fixed rails straddle the sweep of each moving shutter.
        form('Saddle shoulder',(a*(L+.65),0,0),Z,[(z,d,w,dy,0) for z,d,w,dy in [
            (-99,9,1.1,16),(-77,23,1.15,27),(-53,27,1.15,26),(0,22,1.15,19),(54,24,1.15,23),(80,16,1.15,23),(100,6,1,15)]],'graphite',.46,16)
        bar((a*(L-1),-101,0),(3,148,115),'carbon')
        bar((0,-104,a*59),(2*L,142,2),'carbon')
        # Soft visor and wraparound seal, with the shutters sliding behind.
        form('Fairing',(0,0,85*a),Y,[(-1.9,L,25),(0,L+1,25),(3,L-.4,26),(6,L-6,22),(7,L-20,13)],'carbon',.21,40)
        form('Ceramic eyebrow',(0,6,85*a),Y,[(-3,L-2,25),(0,L-5,23),(2,L-12,18),(2.5,L-29,13)],'silk',.38,32)
        blade((0,8.42,79*a),1.43*L,4.2,'graphite')
        if a>0:label(code,0,8.76,91,7,'graphite')
        blade((0,8.62,79*a),1.21*L,1.12,c)
        for i in range(3):blade((a*(L-26)-a*i*7,8.35,89*a),4,1.55,'orange')
        bar((0,-33,a*103),(L*1.52,29,5),'graphite')
        item('UpperDoor' if a>0 else 'LowerDoor')
        plate((0,1.04,a*27.7),2*L-2,54,2.6,'carbon',.22)
        plate((0,2.95,a*28),2*L-3,52,3.1,'silk',.33)
        blade((0,4.49,a*15),L*1.38,1.24,'foil')
        blade((a*(L-24),4.56,a*26),24,1.5,c)
        if a==1:
            plate((-21,4.48,30),57,15,.56,'graphite')
            label(code,-21,4.85,30,9)
        group(dock(kind,'Mount'))
    item('Body')
    W=59 if wm else 50
    plate((0,-1,0),W*2,36,19,'graphite')
    plate((0,7,0),W*2-1,35,9,'silk')
    plate((0,11,0),W*2-6,35,7,'carbon')
    for a in [-1,1]:
        line((a*(W-6),0,12),(a*(W-1.45),-4,25),2,'foil')
        disc((a*(W-1.45),-4,25),X,4.2,3.3,'graphite',0,16)
        plate((a*(W-4.8),16,0),8,28,11,'foil')
        blade((a*(W-4.8),21.5,0),1.5,18,c)
    if not wm:
        for a in [-1,1]:
            x=a*32
            rawturn('Reaction cell',(x,15,0),Z,[(-18,7),(-15,9),(15,9),(18,7)],'canopy',28)
            disc((x,15,-1.5),Z,6.6,23,'teal',0,24)
            for z in [-15,14]:trim((x,15,z),Z,9.7,2.1,4,'nickel')
            for z in [-11,9]:trim((x,15,z),Z,9.2,1,1.3,'ion')
            blade((x,24.15,-1),2.4,16,'ice')
            for j in range(5):bar((x+4,23.4,j*3-6),(2,.56,.63),'etch')
            pipe([(x,15,16),(x,14,19),(a*21,14,19),(a*18,14,15),(a*18,14,-12)],1.45,'copper')
        plate((0,16,0),30,32,12,'foil')
        for z in range(-9,11,5):blade((0,22,z),21,2.6,'deep')
    else:
        for z in [-11,0,11]:
            plate((-32,17,z),42,10,10,'graphite')
            blade((-32,22,z),23,1.9,'nickel')
            blade((-47,22,z),3,1.7,'gold')
        for j in range(7):plate((-4+j*3.2,16,0),2.25,29,11,'copper' if j%3==0 else 'foil')
        disc((37,17,0),Y,15,9,'deep',0)
        for r,m in [(15,'nickel'),(11,'orange'),(6,'foil'),(3,'gold')]:trim((37,22,0),Y,r,1.85,2,m)
        for t in angles(8):disc((37+8*cos(t),22,8*sin(t)),Y,1.4,1.6,'nickel',0,8)
    item('Screen')
    w,h=(120,59) if wm else (102,64)
    plate((0,2.6,h/2),w,h,5,'silk',.29)
    plate((0,5,h/2),w-4,h-4,3.5,'carbon')
    plate((0,6.64,h/2),w-8,h-8,1.85,'oled',.23)
    label(code+'    /    '+('CALIBRATE' if wm else 'REFINE'),0,7.9,h-11,5.3,c)
    graph(0,7.91,h*.48,c,int(wm))
    blade((0,7.73,6),38,.88,'display')
    item('Tray')
    w,d=(116,29.5) if wm else (99,29.5)
    plate((0,d/2,0),d,w,5,'silk',.26,Z)
    plate((0,d*.50,2),d-5,w-5,3.2,'carbon',.23,Z)
    blade((0,d-.1,0),w*.66,1.64,c)
    for i in range(-10,11):bar((i*5,d*.5,3.75),(.65,d-13,.55),'graphite')
    if wm:
        for a in [-1,1]:
            plate((a*37,15,5),21,13,5,'foil',.46,Z)
            for y in [9,20]:plate((a*37,y,8),6,12,5,'orange',.48,Z)
    else:
        for j in range(5):disc((-23,5+5*j,5.4),X,2.35,42,'foil',0,12)
        for x in [15,36]:
            trim((x,15,5),Z,8.7,2.8,3,'nickel')
            trim((x,15,5),Z,5.8,1.5,3,'ion')
