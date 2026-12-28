group('06   /   Gull bridge')
# Continuous swept upper and lower foils with a through-slot and bronze turning vanes.
def bridge(y,t,lower=False):
    v=abs(y)/520
    x=-553+54*sin(pi*v)**2-11*v+151*v**6
    z=60+41*sin(pi*v)**2-36*v**2
    if lower:return V((x-6+(93-20*sin(pi*v)**2)*cos(t),y,z-80+24*sin(t)))
    return V((x+(118-24*sin(pi*v)**2)*cos(t),y,z+49*sin(t)*(1+.32*cos(t))))
for low in [False,True]:
    o=grid('Ventral diffuser' if low else 'Manta spar',[[bridge(y,t,low) for t in angles(36)] for y in range(-520,521,40)],'graphite' if low else 'silk',2)
    o.data.materials.append(M['carbon'])
    for p in o.data.polygons:
        if p.index%36>=18:p.material_index=1
    for a,m,r in [(pi,'orange' if not low else 'foil',2.3),(pi-.21,'graphite',1.1),(2.45,'foil',.9)]:
        pipe([bridge(y,a,low) for y in range(-469,470,4)],r,m)
for s in (-1,1):
    for i in range(10):
        y=s*(83+i*32)
        a=bridge(y,pi,True);b=bridge(y+s*19,pi)
        rod(a+X*23-Z*6,b+X*41+Z*4,6,'copper' if i%3==0 else 'foil')
        rod(a+X*53-Z*6,b+X*69+Z*4,8,'graphite')
    for i in range(4):
        t=2.08+.107*i
        pipe([bridge(s*(148+195*u),t+.14*sin(pi*u)) for u in steps(50)],3.65,'graphite')
    pipe([bridge(s*(62+279*u),pi+.24) for u in steps(80)],2.1,'ion')
    for i in (124,366):
        pipe([bridge(s*i,t) for t in angles(96)],.85,'graphite',loop=True)
oval('Aft keel',[(-688,0,34,19,10),(-678,0,35,67,29),(-620,0,37,104,72),(-546,0,39,106,81),(-448,0,38,64,48)],'graphite')
bpy.context.view_layer.update()
keel=BVHTree.FromObject(bpy.data.objects['Aft keel'],bpy.context.evaluated_depsgraph_get())
for z in (30,41):
    points=[keel.ray_cast((-750,y,z),(1,0,0),155)[0] for y in range(-48,49,2)]
    pipe(points,3.3,'deep','Light gasket')
    pipe([p-X*2.7 for p in points[2:-2]],1.5,'gold','Running light')
group('07   /   Vector drives')
for s in (-1,1):
    p=V((-554,s*520,21))
    def lathe(prof,m,sub=1):
        return turn('Nozzle | '+m,p,-X,prof,m,80,True,sub=sub)
    lathe([(-38,102),(-28,116),(2,116),(21,111),(34,107),(45,104),(45,96),(0,95)],'graphite',2)
    lathe([(8,111),(19,112),(23,110),(24,107),(12,107)],'orange')
    lathe([(21,106),(25,111),(35,110),(66,104),(109,98),(125,90),(122,84),(91,81),(13,82)],'foil')
    lathe([(31,87),(127,87),(133,83),(129,79),(115,76),(56,68),(30,70)],'carbon')
    disc(p-X*47,X,76,10,'deep')
    for x,r,w,d,m in [(55,68,2,4,'ion'),(65,52,3,4,'ice'),(68,50,6,9,'copper'),(61,25,2,6,'ion'),(100,82,10,5,'ion'),(122,86,3,7,'nickel'),(42,108,4,5,'copper')]:
        ring(p-X*x,X,r,w,d,m)
    for a in angles(32):
        rows=[]
        for r in [19,24,45,62,69]:
            b=a+r*.008
            rows.append([p-X*(58+10*cos(t))+r*(Y*cos(b+.043*sin(t))+Z*sin(b+.043*sin(t))) for t in angles(8)])
        grid('Inducer',rows,'foil',1)
    turn('Core',p,-X,[(50,24),(64,26),(86,18),(94,8),(95,2)],'graphite',48,sub=2)
    ring(p-X*78,X,22,2,3,'ion')
    for i,a in enumerate(angles(18)):
        rows=[]
        for x,r,w in [(38,104,.15),(45,110,.17),(56,110,.172),(94,104,.168),(125,97,.159),(139,91,.135),(141,89,.125)]:
            rows.append([p-X*(x-5*u*u)+(r+v-2*u*u)*(Y*cos(a+w*u+.0014*x)+Z*sin(a+w*u+.0014*x)) for u,v in [(-1,-5),(-1,0),(-.88,2),(0,3),(.88,2),(1,0),(1,-5),(0,-6)]])
        grid('Iris petal',rows,'graphite' if i%3 else 'foil',2)
        d=Y*cos(a+.072)+Z*sin(a+.072)
        disc(p-X*54+d*112,d,2.5,4,'nickel',.15,8)
    for a in angles(9):
        d=Y*cos(a)+Z*sin(a)
        rod(p-X*3+d*113,p-X*13+d*111,2,'foil')
# Landing system retains four original sole centres. Axles are transverse.
for x in (250,-470):
    for s in (-1,1):
        group('08   /   Gear')
        y=s*555;d=1 if x>0 else -1
        hip=V((x+(15 if x>0 else 17),y,-67));knee=V((x+29*d,y,-121));foot=V((x,y,-168))
        def fair(n,a,b,controls,m):
            v=b-a;u=v.normalized().cross(Y)
            return grid(n,[[a+v*q+Y*w*cos(t)+u*h*sin(t) for t in angles(20)] for q,w,h in controls],m,2)
        fair('Coxa',hip+Z*38,knee,[(0,29,42),(.2,49,61),(.36,48,48),(.55,40,30),(.87,31,20),(1.1,26,14)],'graphite')
        for a in [-1,1]:
            fair('Coxa fairing',hip+Y*a*34+Z*21,knee+Y*a*33,[(0,5,12),(.16,14,44),(.4,13,32),(.72,8,19),(.98,5,12)],'silk')
            A=hip-X*d*23+Y*a*25;B=foot-X*d*17+Y*a*25
            rod(A,B,5,'nickel');rod(A,A.lerp(B,.6),7.8,'graphite')
            rod(A.lerp(B,.49),A.lerp(B,.61),8.3,'orange')
            rod(knee+Y*a*21,foot+Y*a*21,8,'nickel')
        for p,r,w in [(hip,17,99),(knee,15,83),(foot,13,76)]:
            disc(p,Y,r,w,'foil',1)
            for a in [-1,1]:
                pt=p+Y*a*w/2
                disc(pt,Y,r*.74,3,'graphite')
                ring(pt+Y*a*1.2,Y,r*.73,1.8,2,'copper')
                disc(pt+Y*a*1.8,Y,r*.36,3,'nickel',.4,8)
        fair('Tibia',knee,foot,[(0,18,13),(.32,23,15),(.76,18,20),(1,28,17)],'teal')
        oval('Shoe',[(x+i,y,z,w,h) for i,z,w,h in [(-72,-180,14,4),(-58,-175,40,10),(-23,-173,47,19),(21,-172,46,18),(56,-177,40,10),(76,-180,9,3)]],'graphite')
        for i in range(-3,4):box((x+17*i,y,-187),(15,73,10),'tread',3)
        for a in [-1,1]:
            pipe([(x-53+106*u,y+a*(36+9*sin(pi*u)),-178+4*sin(pi*u)) for u in steps(28)],2,'orange')
            disc((x+60*a,y,-178),X,4,10,'ice' if a>0 else 'gold')
