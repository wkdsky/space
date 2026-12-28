# Uniform bicubic control net. Angular harmonics flatten the service belt without planar facets.
# x, inboard edge, outboard edge, waterline, semi-depth, shoulder fullness
stations=[
 (-582,415,625,21,103,.03),(-568,411,629,21,106,.04),(-529,402,649,25,115,.05),
 (-435,403,676,26,111,.06),(-325,402,672,21,103,.14),(-229,400,650,14,99,.29),
 (-151,414,643,9,92,.44),(-44,431,641,5,89,.48),(64,434,641,6,90,.48),
 (164,417,643,9,97,.46),(245,401,643,13,106,.42),(333,407,659,19,113,.21),
 (440,409,671,21,106,.09),(525,411,649,10,84,.07),(600,447,613,-1,57,.11),
 (633,472,581,-4,40,.13),(645,495,552,-5,23,.1),(647,511,532,-5,9,.04),(647,517,524,-5,3,0)]
def section(row,t):
    x,inner,outer,z,h,q=row
    c=cos(t);s=sin(t)
    y=(inner+outer)/2+(outer-inner)/2*c*(1+q*s*s)
    # Concave longitudinal flutes beneath the swept leading lips.
    for a,r,w,d in [(392,117,.28,28),(-390,119,.21,20)]:
        y-=d*c*exp(-((x-a)/r)**2-((s-.23)/w)**2)*c**4
    return (x,y,z+h*s)
def atx(rows,x):
    lo=0;hi=len(rows)-3
    for _ in range(22):
        v=(lo+hi)/2
        if spline(rows,v)[0]<x:lo=v
        else:hi=v
    return (lo+hi)/2
from functools import lru_cache
@lru_cache(None)
def forkrow(x):
    v=atx(stations,x);i=int(v)
    return v-i,stations[i:i+4]
def skin(x,t,b=0):
    v,rows=forkrow(x);xx,y,z=spline([section(r,t) for r in rows],v)
    return V((xx,side*(y+b*cos(t)),z+b*sin(t)))
def ribbon(n,fun,a,b,m,count=80,k=6):
    return grid(n,[[fun(a+(b-a)*u,t) for t in steps(k)] for u in steps(count)],m,wrap=False,cap=False)
def streak(a,b,mid,width,m,offset=0,inner=False):
    def point(u,t):
        angle=mid(u)+width(u)*(2*t-1)
        return skin(a+(b-a)*u,pi-angle if inner else angle,offset)
    return ribbon('Inlay / '+m,point,0,1,m)
def vent(a,b,inner,rear):
    # Double skin over an open throat. The lip returns to the shoulder at both ends.
    def phi(u):return .13+.285*sin(pi*u)+(.11 if rear else 0)
    def form(u):return sin(pi*u)**.72
    def lip(u,t,offset):
        h=form(u);ang=phi(u)+(.042+.2*h)*cos(t)
        return skin(a+(b-a)*u,pi-ang if inner else ang,-5+(20 if inner else (29 if rear else 37))*h+(1+5*h)*sin(t)+offset)
    streak(a,b,lambda u:phi(u)-.18*form(u),lambda u:.006+.325*form(u),'deep',.26,inner)
    grid('Ram air | flying buttress',[[lip(u,t,0) for t in angles(16)] for u in steps(24)],'silk',2)
    pipe([lip(u,4.1,-.15) for u in steps(90)],1.45,'orange' if rear else 'foil')
    for j in range(3):
        u=.24+j*.083
        p=lip(u,pi,0);q=skin(a+(b-a)*(u+.075),pi-phi(u)+.3 if inner else phi(u)-.3,-2)
        rod(p,q,2.3,'copper' if rear else 'foil')
    streak(a,b,lambda u:phi(u)-.40*form(u),lambda u:.012*form(u)+.001,'ion' if not rear else 'copper',.65,inner)
for side in (-1,1):
    group('01   /   Pressure skins')
    # Two continuous sections share the same limit surface at the lower colour break.
    rows=[[(x,side*y,z) for x,y,z in [section(r,t) for t in angles(64)]] for r in stations]
    o=grid('Bicubic fork '+str(side),rows,'silk',2)
    o.data.materials.append(M['carbon']);o.data.materials.append(M['graphite'])
    for p in o.data.polygons:
        if p.index<(len(rows)-1)*64:
            i=p.index%64
            p.material_index=1 if 40<=i<56 else 2 if i in (39,56) else 0
    group('02   /   Aero')
    for inner in (False,True):
        vent(278,548,inner,False);vent(-527,-242,inner,True)
        f=lambda u:-.652+.116*cos(tau*u)+.23*exp(-((u-.74)/.12)**2)
        for d,w,m,b in [(0,.052,'graphite',.32),(.022,.017,'orange',.58),(-.069,.007,'foil',.4)]:
            streak(-537,627,lambda u:f(u)+d,lambda u:w*(.05+sin(pi*u)**.35),m,b,inner)
        # Deep smoked wrap-around headlamp and two converging blades.
        g=lambda u:.055+.24*u-.185*sin(pi*u)
        streak(470,641,g,lambda u:.005+.205*sin(pi*u)**.68,'oled',.43,inner)
        for d,m,w in [(0.094,'ice',.032),(-.021,'ion',.017)]:
            streak(474,638,lambda u:g(u)+d*sin(pi*u)**.6,lambda u:.002+w*sin(pi*u)**.62,m,.98,inner)
        for j in range(4):
            x=548+10*j;u=(x-470)/171;t=g(u)-.122
            pipe([skin(x+q*3,pi-t-.06*q if inner else t+.06*q,.7) for q in steps(5)],.92,'foil')
        f=lambda u:1.02+.23*sin(pi*u)-.31*u
        streak(-540,598,f,lambda u:.007,'graphite',.22,inner)
        streak(-496,-214,lambda u:1.029+.18*u,lambda u:.02*sin(pi*u)+.001,'orange',.38,inner)
        streak(32,434,lambda u:1.51-.45*u,lambda u:.043*sin(pi*u)+.001,'teal',.35,inner)
    for x,sweep in [(-537,0),(-212,46),(194,83),(550,-32)]:
        pipe([skin(x+sweep*sin(t)**2,t,.05) for t in angles(144)],.63,'graphite','Flush split',True)
    for j in range(3):
        # Flush swept gill slots.
        a=473+19*j
        ribbon('Bleed',lambda u,t:skin(a+27*u+(t-.5)*(1+6*sin(pi*u)**.56),1.02-.37*u,.32),0,1,'graphite',32,3)
    for j in range(5):
        x=-227-j*9
        pipe([skin(x-7*u,.84-.24*u,.35) for u in steps(9)],1.4,'orange' if j==0 else 'graphite')
    if side>0:
        group('03   /   Flush refuel')
        p=V((228,646,16))
        turn('Socket | rolled rim',p,Y,[(-12,21),(-4,21),(-1,19),(0,18),(0,16),(-3,14),(-9,14)],'graphite',72,True,sub=2)
        disc(p-Y*4,Y,16,4,'deep');ring(p-Y*1.45,Y,17.6,1,1.2,'orange')
        disc(p-Y*1.8,Y,12.8,2.3,'foil');disc(p-Y*1.1,Y,10.6,1.3,'graphite')
        box(p-Y*.54,(15,1.8,3.6),'nickel',.8)
        for a in angles(3):disc(p+X*14*cos(a)+Z*14*sin(a)-Y*1.4,Y,1.1,2,'nickel',.1,6)
        for j in range(3):box((225+j*3,645.4,-1.6),(1.7,1.3,1.8),'ion',.25)
        text('H2',(228,645.69,22),4.5,Y)

# Project the livery onto the evaluated skin at the paint film thickness.
bpy.context.view_layer.update()
for side in [-1,1]:
    group('02   /   Aero')
    bvh=BVHTree.FromObject(next(o for o in C['01   /   Pressure skins'].objects if o.name.endswith(' '+str(side))),bpy.context.evaluated_depsgraph_get())
    def mark(body,x,z,size,m):
        ob=text(body,(x,711*side,z),size,Y*side,m)
        bpy.context.view_layer.update()
        ev=ob.evaluated_get(bpy.context.evaluated_depsgraph_get());me=ev.to_mesh()
        vs=[];fs=[]
        for v in me.vertices:
            q=ob.matrix_world@v.co;pt=bvh.ray_cast(q,-Y*side,190)[0];vs.append(pt+Y*side*.19)
        fs=[tuple(tr.vertices) for tr in me.loop_triangles];ev.to_mesh_clear();bpy.data.objects.remove(ob,do_unlink=True)
        mesh('Ink | '+body,vs,fs,m,smooth=False)
    mark('T W I N F O R K',-55,15,17,'graphite')
    mark('0 4    /    E X P E D I T I O N',-55,-1,6.4,'teal')
    for i in range(3):
        x=-55+side*(100-i*9)
        ribbon('Slash',lambda u,t:skin(x+side*(10*u+5*t),.015+.19*u,.25),0,1,'orange' if i==0 else 'graphite',10,2)
    if side>0:
        mark('H2   /   FILL',271,17,6.6,'graphite')
        mark('PUSH',228,-13,5.4,'graphite')
