"""Replaceable assemblies, authored directly in numerical UE local centimetres."""
def ovalcut(t,p):
    return math.copysign(abs(t)**p,t)
def rim2(a,b,e=.45,k=32):
    return [(a*ovalcut(cos(t),e),b*ovalcut(sin(t),e)) for t in angles(k)]
def form(name,p,d,profiles,m,e=.55,k=32,loop=False):
    d,u,v=axis(d)
    return grid(name,[[V(p)+u*(x+(a[3] if len(a)>3 else 0))+v*(y+(a[4] if len(a)>4 else 0))+d*a[0] for x,y in rim2(a[1],a[2],e,k)] for a in profiles],m,cap=not loop,loop=loop)
def plate(p,w,h,b,m,e=.32,d=Y,k=24):
    return form('Radial chamfer',p,d,[(b*q,w*.5*r,h*.5*r) for q,r in [(-.5,.90),(-.32,.99),(.04,1),(.36,.98),(.5,.91)]],m,e,k)
def blade(p,w,h,m):return plate(p,w,h,.48,m,.56,k=12)
def trim(p,d,r,w,b,m,k=28):
    return rawturn('Precision race',p,d,[(-b/2,r),(b/2,r),(b/2,r-w),(-b/2,r-w)],m,k,True)
def line(a,b,r,m):return rod(a,b,r,m,0,8)
def label(s,x,y,z,size,m='etch'):
    o=text(s,(x,y,z),size,Y,m);o.data.resolution_u=2;o.scale.x=-1;return o
def bar(p,dim,m):return box(p,dim,m,0)
def graph(x,y,z,color,mode):
    for i in range(3):
        u=x+30*(i-1)
        if mode==0:
            trim((u,y,z),Y,8.6 if i==1 else 6.2,.74,.3,color)
            disc((u,y,z),Y,2.1,.26,'ice',0,8)
        else:
            for j in range(-2,3):
                h=3+(j*5+i*4)%13
                bar((u-j*3.8,y,z-7+h/2),(2.1,.26,h),color if j<2 else 'etch')
    if not mode:
        for a in [-1,1]:blade((x+a*16,y,z),13,1,color)
    for i in range(22):bar((x+42-i*4,y,z-13),(2.3,.25,1.4 if i%5 else 2.6),color if i<14 else 'foil')
custom('SM_Ship_CentralTerminal',T(308,0,5)@R('Z',-90),relation='cabin')
plate((0,-3.45,0),139,102,5.1,'carbon',.26)
plate((0,1,0),137,99,7,'silk',.29)
plate((0,4.15,.5),129,92,4.9,'graphite',.28)
plate((0,6,1),121,82,2.65,'foil',.24)
plate((0,7.24,1),118,79,1.6,'oled',.23)
label('T W I N F O R K     /     0 4',0,8.15,29,5.8,'display')
label('FLIGHT   SYSTEMS',0,8.15,-28,4.7)
for a in [-1,1]:
    blade((a*15,8.19,1),6,35,'display')
    for j in range(4):
        bar((a*40,8.13,14-j*9),(15,.11,1.35),'teal')
        bar((a*40+1+j,8.23,14-j*9),(13-2*j,.12,1.45),'display' if j!=2 else 'gold')
blade((0,8.19,-10),30,3,'display')
blade((0,8.21,3),11,20,'ice')
blade((0,6.56,-42.5),32,1.25,'ice')
# Narrow floating rails leave both terminal side grips clear.
group('SM_CommsCradle')
for a in [-1,1]:
    form('Magnetic wing',(0,a*17.2,0),X,[(-.04,1.5,9),(.3,3.2,13.65),(1,2.65,12.6),(1.8,1.5,9)],'silk',.64,16)
    disc((1.8,a*17.2,0),X,1.13,.25,'gold',0,12)
for ob in layer.objects:
    ob.parent=roots[0]
    ob.location.y*=-1
    parts['SM_CommsCradle'][0].append(ob)
# Saddle skirts follow evaluated panels. Leave the bearing and elevating body independent.
forktop=surf(obs(1));roof=surf([head('Panoramic')])
mounts=[(130,-520,130,1),(-320,-520,135,1),(-120,0,238,1.2)]
for i,(x,y,z,k) in enumerate(mounts):
    pose=T(x,y,z)@Mat.Scale(k,4)
    name=laser(['Mount','MountAft','MountRoof'][i])
    custom(name,pose,relation='ship' if i<2 else 'cabin')
    if i<2:instance(name,T(x,-y,z))
    outline=[((49 if i==2 else 62)*cos(a)-10,39*sin(a)*(1+.17*cos(a))) for a in angles(48)]
    def trace(a,b):
        hit=(forktop if i<2 else roof).ray_cast(pose@V((a,b,50)),-Z,200)[0]
        return (hit.z-z)/k+.15
    pts=[[V((a,b,trace(a,b))) for a,b in outline]]
    for d,w,h,u in [(.3,46 if i==2 else 58,39,-9),(.62,40 if i==2 else 47,36,-5),(1,34,33,0)]:
        pts.append([(u+w*cos(a),h*sin(a),pt.z*(1-d)+6*d) for a,pt in zip(angles(48),pts[0])])
    grid('Aero socket',pts,'graphite',cap=False)
    trim((0,0,5.9),Z,34,3,2,'orange',40)
    rawturn('Load ring',(0,0,0),Z,[(4,32),(7,34),(11,32),(13,27),(16,26)],'foil',40)
    trim((0,0,14.6),Z,27,2,1.7,'ion')
    disc((0,0,16.4),Z,23,2,'carbon',0,32)
def top(n,offset):
    custom(laser(n),T(130,-520,130+offset))
    for x,y,z,k in mounts:
        for s in ([-1,1] if y else [1]):
            if x==130 and s==1:continue
            instance(laser(n),T(x,s*y,z)@Mat.Scale(k,4)@T(0,0,offset),'cabin' if not y else 'ship')
top('Cradle',0)
rawturn('Slew',(0,0,0),Z,[(17.55,24),(19,29),(22,31),(23,29)],'carbon',40)
for s in (-1,1):
    form('Sculpted yoke',(0,s*25,0),Z,[(20,4,17),(23,6,27,0,-4),(31,8,33,0,-6),(43,8,30,0,-5),(55,6,21,0,-4),(62,4,12,0,-5),(64,1,4,0,-6)],'silk',.83,24)
    disc((0,s*33,48),Y,12,4,'carbon',0,28)
    trim((0,s*35,48),Y,9,2,1,'orange')
    disc((0,s*35.3,48),Y,5,1.2,'foil',0,16)
    disc((0,s*36,48),Y,2,.6,'ice',0,12)
top('Gun',48)
form('Receiver',(0,0,0),X,[(-15,4,4),(-13,11,8),(-6,15,12),(14,16,13),(29,15,11),(45,13,8),(53,11,6)],'graphite',.68)
form('Dorsal crest',(0,0,0),X,[(-12,3,2,0,7),(-4,11,4,0,10),(13,14,6,0,11),(33,13,5,0,9),(52,10,3,0,6),(63,3,1,0,4)],'silk',.86)
pipe([(-4,0,14),(12,0,17),(32,0,14),(52,0,9)],.92,'ion')
for s in (-1,1):
    p=(0,8*s,0)
    rawturn('Bore',p,X,[(36,7),(69,6.7),(94,5),(110,6),(118,6.5)],'carbon',24)
    for a in [53,59,65,71,77,83]:trim((a,8*s,0),X,7.6,1.9,2.3,'foil',16)
    trim((88,8*s,0),X,6.9,2,3,'orange',20)
    rawturn('Focuser',p,X,[(91,5.6),(94,7.2),(101,7.65),(116,7.3),(118.4,6),(118.4,5),(91,5)],'silk',24,True)
    disc((118.28,8*s,0),X,4,.45,'ion',0,24)
    trim((118.52,8*s,0),X,3.3,1.2,.35,'ice')
# The original nose tangency is sampled in +X. The lumen is open from rim to bore.
for key,x in [('Housing',648),('Barrel',680)]:
    custom(nose(key),T(x,-520,6));instance(nose(key),T(x,520,6))
    if key=='Housing':
        rows=[]
        for w,h,u,skew in [(61,33,None,0),(59,33,.47,0),(52,33,10,0),(43,32,36,6),(34,30,56,7),(30,28,64,6),(26,25,63,6),(25,25,58,4),(24,24,31,0),(24,24,10,0)]:
            ringpts=[]
            for t in angles(48):
                y,z=w*cos(t),h*sin(t)
                if u is None:
                    hit=forktop.ray_cast((740,-520+y,z+6),-X,240)[0]
                    baseX=hit.x-648+.18
                elif u<1:baseX=rows[0][len(ringpts)][0]*(1-u)+u*7
                else:baseX=u+skew*sin(t)
                ringpts.append((baseX,y,z))
            rows.append(ringpts)
        o=grid('Swept nacelle',rows,'silk',cap=False)
        for m in ['carbon','foil','orange']:o.data.materials.append(M[m])
        for f in o.data.polygons:
            i,j=divmod(f.index,48)
            if i>=7:f.material_index=1
            elif i==6:f.material_index=2
            elif i==5:f.material_index=3
            elif 28<=j<44:f.material_index=1
        disc((9,0,0),X,25,3,'deep',0,48)
        trim((17,0,0),X,24.45,2.4,3.4,'ion',40)
        for s in [-1,1]:
            for j in range(4):
                a=4+j*7
                pipe([(a-5*t,s*(54-.35*a-5*t*t),t*15) for t in [-1,-.5,0,.5,1]],1.9,'graphite')
    else:
        rawturn('Gimbal optics',(0,0,0),X,[(-12,13),(-7,16),(4,17),(18,15),(23,16),(27,15),(27,10),(-12,10)],'foil',36,True)
        for a in [0,5,10,15]:trim((a,0,0),X,17,2.7,2,'carbon')
        trim((26,0,0),X,13,2,3,'ice',40)
        disc((20,0,0),X,11,2,'deep',0)
        rawturn('Emitter face',(21,0,0),X,[(-.5,7),(.5,7)],'ion',32)
custom(hull('MainCannon'),T(0,0,-65),relation='cabin')
form('Power keel',(0,0,0),X,[(-296,14,7,0,-8),(-262,48,19,0,-14),(-190,79,29,0,-23),(-90,92,37,0,-31),(42,98,41,0,-35),(157,87,37,0,-34),(228,79,29,0,-33),(264,65,25,0,-35)],'carbon',.78,48)
# A shallow concave contact flange under the monocoque.
bottom=surf([head('One-piece pressure')])
rows=[]
for x in range(-250,251,10):
    pts=[]
    for a in angles(40):
        y=(68-26*(x/250)**2)*ovalcut(cos(a),.56)
        h=bottom.ray_cast((x,y,-130),Z,150)[0].z+65-.52
        pts.append((x,y,h-(1-ovalcut(sin(a),.45))*(11+6*(1-(x/250)**2))))
    rows.append(pts)
grid('Belly transition',rows,'graphite')
for s in [-1,1]:
    form('Keel chine',(0,0,0),X,[(x,w,h,y*s,z) for x,y,z,w,h in [(-242,51,-18,5,5),(-150,74,-27,14,18),(-40,85,-28,19,24),(84,89,-28,18,23),(177,77,-27,13,17),(253,58,-31,5,6)]],'silk',.82)
    pipe([(x,s*y,z) for x,y,z in [(-222,63,-20),(-150,87,-27),(-40,104,-28),(84,107,-28),(177,90,-27),(241,67,-29)]],2,'orange')
    for j in range(9):
        x=-104+25*j
        form('Cooling gill',(x,s*(66-8*(x/110)**2),-66),Y*s,[(-14,6,10),(-2,8,14),(14,4,12)],'copper' if j%3==0 else 'foil',.65,12)
    p=(0,32*s,-37)
    rawturn('Axial brake',p,X,[(193,30),(221,32),(253,29),(272,24),(279,20),(279,15),(228,15)],'foil',40,True)
    for x,r,m in [(253,30,'graphite'),(260,28,'copper'),(266,27,'carbon'),(273,24,'orange'),(278,19,'ion')]:
        trim((x,32*s,-37),X,r,3.5,3,m,32)
    disc((266,32*s,-37),X,17,3,'deep',0)
    disc((269,32*s,-37),X,11,3,'ice',0)
execute(dst/'stations.py')
