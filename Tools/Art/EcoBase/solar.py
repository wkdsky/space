"""R2 exterior power plant. Site coordinates and dimensions in metres."""
from eco import *

routes={}
landing=None
R=296.76928
sites={'A':(315,50,24,18,9,62,30,50,'orange'),
       'B':(25,62,28,20,10,74,45,69,'blue'),
       'C':(115,48,22,16,7,58,30,48,'yellow')}
RZ=lambda a:Matrix.Rotation(a,3,'Z')
RX=lambda a:Matrix.Rotation(a,3,'X')

def basis(o):
    z=(o+Vector((0,0,R))).normalized()
    y=z.cross(Vector((1,0,0))).normalized()
    return Matrix((y.cross(z),y,z)).transposed()

def hit(p,axis):
    # Intersect the local leg axis with the same terrain used for rendering.
    q=p.copy()
    for _ in range(6):
        gap=ground(q.x,q.y)-q.z
        if abs(gap)<.0004: break
        q+=axis*(gap/axis.z)
    return q

def panel(k,row,col,origin,is_proto):
    color=sites[k][-1]
    b=basis(origin)
    z=b.col[2]
    # Cross-fall rolls the whole trunnion about its fore-aft axis.
    height=lambda dx: (hit(origin+b.col[0]*dx,z)-origin).dot(z)
    roll=atan2(height(-1)-height(1),2)
    base=b@Matrix.Rotation(roll,3,'Y')
    tilt=radians(25)
    m=base@RX(tilt)
    spans=[(x,y) for x in [-1.2,0,1.2] for y in [-1.8,-.90,0,.9,1.8]]
    gaps=[]
    for x,y in spans:
        t=origin+m@Vector((x,y,-.12))
        gaps.append((t-hit(t,z)).dot(z))
    lift=.65+1.8*sin(tilt)
    c=origin+z*(lift/cos(roll))
    p=lambda x,y,h:c+m@Vector((x,y,h))
    group('SM_Eco_PVPanel' if is_proto else 'PV_'+k)
    box('Collector | anodised return',p(0,0,-.051),(2.4,3.6,.102),'titan',.018,m)
    box('EPDM seal',p(0,0,.002),(2.331,3.531,.018),'black',.008,m)
    box('N-type cells',p(0,0,.013),(2.289,3.489,.014),'pv',.006,m)
    box('Silver bus',p(0,0,.022),(.022,3.49,.006),'steel',.002,m)
    box('Panel ID',p(.8,-1.804,-.047),(.45,.018,.053),color,.005,m)
    box('Cable trunk',p(0,.41,-.141),(.29,2.32,.09),'dark',.022,m)
    box('Termination',p(0,.9,-.214),(.42,.48,.156),'steel',.026,m)
    for s in [-1,1]:
        box('Spar',p(s*.61,0,-.159),(.105,3.43,.114),'grey',.018,m)
    rod('Trunnion',p(-.83,0,-.241),p(.83,0,-.241),.082,'titan')
    group('SM_Eco_PVFoot' if is_proto else 'Supports_'+k)
    legs=[]
    for s in [-1,1]:
        a=p(s*.61,0,-.241)
        q=hit(a,z)
        legs.append((a-q).length)
        box('Footing',q-z*.042,(.53,.65,.30),'concrete',.055,b)
        box('Anchor shoe',q+z*.14,(.39,.45,.075),'dark',.012,b)
        beam('Upper tube',q+z*.23,a,.121,.121,'steel',.014)
        beam('Lower sleeve',q+z*.165,q.lerp(a,.56),.167,.167,'white',.014)
        box('Lock nut',q.lerp(a,.56),(.18,.18,.072),color,.012,b)
        beam('Knee',q.lerp(a,.3),p(s*.61,1.06,-.17),.084,.094,'titan',.009)
    if (row,col) in [(0,1),(1,4),(2,6)]:
        group('LooseStone_'+k)
        # Deliberately faceted, independent removable rocks.
        loops=[(.0,.76),(.115,1),(.27,.59)]
        vs=[tuple(p(-.52+scale*.32*cos(i*tau/7+u),.68+scale*.44*sin(i*tau/7+u),
                     .008+u+.041*sin(i+col))) for u,scale in loops for i in range(7)]
        fs=[tuple(range(6,-1,-1)),tuple(range(14,21))]
        fs+=[(j+i,j+(i+1)%7,j+7+(i+1)%7,j+7+i) for j in (0,7) for i in range(7)]
        mesh('Dust jam '+k,vs,fs,'regolith',False,.014)
    return dict(center=tuple(c),roll_deg=degrees(roll),low_datum=lift-1.8*sin(tilt),
                high_datum=lift+1.8*sin(tilt),min_ground_gap=min(gaps)+lift/cos(roll),
                legs=legs)

def combiner(k,o):
    color=sites[k][-1]
    m=basis(o)@RZ(-pi/2 if k=='C' else 0)
    p=lambda x,y,z:o+m@Vector((x,y,z))
    group('Combiner_'+k)
    for side in [-1,1]:
        x=.71*side
        box('Plinth',p(x,0,-.048),(1.39,1.28,.52),'concrete',.07,m)
        box('Float base',p(x,0,.24),(1.27,1.10,.129),'dark',.035,m)
        box('Combiner',p(x,0,1.08),(1.2,1,1.58),'white',.09,m)
        box('Seal',p(x,-.496,1.08),(1.026,.076,1.465),'dark',.034,m)
        box('Hatch',p(x,-.553,1.08),(.973,.078,1.375),'white',.034,m)
        box('Rain shield',p(x,0,1.89),(1.28,1.145,.096),'steel',.027,m)
        box('Header',p(x,-.602,1.589),(.925,.025,.091),color,.008,m)
        box('Rocker',p(x+.319,-.641,1.165),(.085,.11,.34),'dark',.021,m)
        for i in range(6):
            box('Slit',p(x,-.595,.52+i*.043),(.68,.023,.023),'dark',.008,m)
        label('ID',k+'  /  0'+('1' if side<0 else '2'),p(x-.09,-.601,1.327),.146,'dark',m@RX(pi/2))
    box('Gland saddle',p(0,-.422,.525),(.496,.235,.435),'dark',.021,m)
    box('Bridge',p(0,-.482,1.10),(.54,.235,.62),'steel',.031,m)
    box('EDS backplate',p(0,-.638,1.10),(.37,.146,.55),'dark',.035,m)
    box('EDS shroud',p(0,-.718,1.10),(.31,.058,.495),color,.022,m)
    label('Test port','EDS',p(0,-.75,1.247),.094,'black',m@RX(pi/2))
    rod('EDS',p(0,-.75,1.041),p(0,-.82,1.041),.093,'black')
    rod('EDS key',p(0,-.82,1.041),p(0,-.844,1.041),.061,'cyan')
    rod('Gland',p(0,-.37,.46),p(0,-.84,.46),.145,'dark')
    rod('Sleeve',p(0,-.73,.46),p(0,-.804,.46),.16,color)
    return p(0,-.814,.46),m.col[1]

def rounded(points,step):
    """Continuous path through tangent quadratic fillets; never stamp segments."""
    pts=[points[0]]
    def line(b):
        a=pts[-1]
        n=max(1,ceil((a-b).length/step))
        pts.extend(a.lerp(b,i/n) for i in range(1,n+1))
    for i,m in enumerate(points[1:-1],1):
        a,b=points[i-1],points[i+1]
        d=min(4.,(m-a).length*.48,(b-m).length*.48)
        v=m+(a-m).normalized()*d
        w=m+(b-m).normalized()*d
        line(v)
        n=ceil(d*2/step)
        for j in range(1,n+1):
            t=j/n
            pts.append(v.lerp(m,t).lerp(m.lerp(w,t),t))
    line(points[-1])
    return pts

def track(k,port,end,forward,t,step=.156):
    # solve variable dogleg against 3D length, never stretch the mesh
    a,b=Vector(port[:2]),Vector(end[:2])
    way={'A':[(-14.6,-7.72),(-28,-3),(-37-12*t,2),(-37-12*t,22),(-35.6,23.4)],
         'B':[(-11.89,-6.42),(-12.48,-2),(-12.29,3.5),(-11.4,6.5),(-8.5,15),(-10.7,23.4),(-11.5-14*t,28.2), (8,39)],
         'C':[(-11.84,-7.47),(-10.08,-10.72),(-4.48,-21),(5,-21),(18,-24-14*t),(28,-21)]}[k]
    f=Vector(forward[:2]).normalized()
    xy=rounded([a]+[Vector(p) for p in way]+[b-1.13*f,b],step)
    p=[Vector((x,y,ground(x,y)+.078)) for x,y in xy]
    def fade(t):
        u=min(1,t)
        return 1-u*u*(3-2*u)
    for i,v in enumerate(p):
        v.z+=(port.z-v.z)*fade((xy[i]-a).length/1.52)
        v.z+=(end.z-v.z)*fade((xy[i]-b).length/1.02)
    # Ease the line over triangle boundaries. Short duct below the west gallery.
    if k=='B':
        for v in p:
            v.z-=.23*fade(max(0,abs(v.y-5.25)-2.2)/.96)
    distance=[0.]
    for a,b in zip(p,p[1:]):
        distance.append(distance[-1]+(b-a).length)
    return p,distance

def connect(k,port,end,forward):
    from bisect import bisect_left
    length,s,e,color=sites[k][5:]
    lo,hi=0.,1.
    lo_length=track(k,port,end,forward,lo)[1][-1]
    hi_length=track(k,port,end,forward,hi)[1][-1]
    print('Cable brackets',k,lo_length,hi_length,flush=True)
    for _ in range(19):
        t=(lo+hi)/2
        p,d=track(k,port,end,forward,t)
        if d[-1]<length:lo=t
        else:hi=t
    assert abs(length-d[-1])<.025,(k,d[-1],length)
    def at(u):
        i=bisect_left(d,u)
        return p[i-1].lerp(p[i],(u-d[i-1])/(d[i]-d[i-1]))
    routes[k]=[tuple(v) for v in p]
    group('SM_Eco_HVCable_'+k)
    pipe('SPL_Eco_Line'+k,p,.09,color,False,48)
    for u in range(2,length,2 if k=='C' else 6):
        if s<u<e:continue
        rod('HV ferrule',at(u-.084),at(u+.084),.0995,'black')
        rod('HV key',at(u-.074),at(u-.044),.103,'titan')
    if k=='B':
        group('SM_Eco_CableDuct')
        pipe('Gallery service sleeve',[v for v in p if 1.96<v.y<8.66],.127,'dark',False,48)
    group('SM_Eco_SandCap_'+k)
    # A closed loft over the cable, removable without modifying SM_Mars.
    vs=[];fs=[]
    rows=ceil((e-s)/.245)
    W=48
    for i in range(rows+1):
        u=s+i*(e-s)/rows
        v=at(u)
        a=at(u+.119)-at(u-.119)
        normal=Vector((a.y,-a.x,0)).normalized()
        width=.73+.126*cos(.93*u)+.051*sin(4*u)
        for j in range(W):
            t=j*tau/W
            w=v+normal*(width*cos(t))
            w.z=ground(w.x,w.y)-.039+(.40+.036*cos(2.5*u))*sin(t)*min(1,.68+.19*min(u-s,e-u))
            vs.append(tuple(w))
            if i:
                h=i*W+j
                f=i*W+(j+1)%W
                fs.append((h-W,f-W,f,h))
    fs+=[tuple(range(W-1,-1,-1)),tuple(range(rows*W,(rows+1)*W))]
    mesh('Shallow drift '+k,vs,fs,'regolith',True)
    for u in (s,e):
        a=at(u)
        rod('Boundary',a-Vector((0,0,.16)),a+Vector((0,0,.46)),.045,'dark')
        rod('Marker',a+Vector((0,0,.42)),a+Vector((0,0,.59)),.056,color)
    u=(s+e)/2
    group('BreakJoint_'+k)
    rod('Buried coupler',at(u-.141),at(u+.141),.12,'black')
    rod('Fault witness',at(u-.025),at(u+.025),.126,'orange')
    return dict(length_m=d[-1],target_m=length,diameter=.18,cross_section=48,
                buried_m=[s,e],break_m=u,break_ENU=tuple(at(u)),
                entry=tuple(port),exit=tuple(end),centerline=routes[k])

def find_pad():
    """Screen grid candidates against all power routes and a conservative core envelope."""
    import numpy as np
    candidates=[]
    samples=0
    lines={k:np.asarray(p) for k,p in routes.items()}
    def is_clear(x,y):
        if abs(x)<63 and -44<y<46:return False
        for k,(az,r,w,h,*_) in sites.items():
            if abs(x-r*sin(radians(az)))<24+w/2 and abs(y-r*cos(radians(az)))<24+h/2:
                return False
        return all(np.min(np.maximum(abs(p[:,0]-x),abs(p[:,1]-y)))>=23 for p in lines.values())
    def check(x,y,n):
        nonlocal samples
        if not is_clear(x,y):return
        samples+=1
        p=Vector(radial(x,y))
        m=basis(p)
        samples_z=[]
        for i in range(n):
            for j in range(n):
                p0=p+m@Vector((-20+40*i/(n-1),-20+40*j/(n-1),0))
                samples_z.append((hit(p0,m.col[2])-p0).dot(m.col[2]))
        relief=max(samples_z)-min(samples_z)
        if relief>9:return
        corners=[samples_z[h] for h in [0,n-1,-n,-1]]
        spread=max(corners)-min(corners)
        score=relief+.4*spread+.45*float(np.std(samples_z))+.001*hypot(x,y+20)
        candidates.append((score,x,y,relief,spread))
    for x in range(-68,69,4):
        for y in range(-56,53,4):
            check(x,y,5)
    seeds=sorted(candidates)[:7]
    candidates.clear()
    fine=set()
    for _,x,y,*_ in seeds:
        for i in range(-4,5):
            for j in range(-4,5):
                if abs(x+i)<=68 and -57<=y+j<=52:fine.add((x+i,y+j))
    for x,y in sorted(fine):check(x,y,9)
    finalists=sorted(candidates)[:8]
    candidates.clear()
    for _,x,y,*_ in finalists:check(x,y,41)
    _,x,y,relief,spread=min(candidates)
    p=Vector(radial(x,y))
    m=basis(p)
    z=m.col[2]
    def surface(a,b):
        return hit(p+m@Vector((a,b,0)),z)
    def h(a,b):
        return (surface(a,b)-p).dot(z)
    corners=[surface(i,j) for i in (-20,20) for j in (-20,20)]
    # Reference ship footprint bounded by a 20 m square; check full descent prism.
    envelope=max(h(i,j) for i in range(-10,11) for j in range(-10,11))
    a=p+z*(envelope+1.25)
    global landing
    landing=tuple(p)
    door=Vector((0.,-20.,ground(0,-20)))
    path=[door.lerp(p,i/180) for i in range(181)]
    for v in path:v.z=ground(v.x,v.y)
    walk=sum((a1-a2).length for a1,a2 in zip(path,path[1:]))
    clearance={}
    for k,(az,r,w,d,*_) in sites.items():
        # Local OBB transverse separations from a bounding box around the array.
        cx,cy=r*sin(radians(az)),r*cos(radians(az))
        # Enclose rows, plinths and power heads in the same local prism.
        base=Vector(radial(cx,cy))
        q=basis(base)
        heights=[(hit(base+q@Vector((i*w/10,j*d/10,0)),q.col[2])-base).dot(q.col[2])
                 for i in range(-5,6) for j in range(-5,6)]
        extents=np.array([tuple(m.transposed()@(base+q@Vector((i,j,u))-p))
                 for i in (-w/2-1.25,w/2+1.25) for j in (-d/2-1.25,d/2+1.25)
                 for u in (min(heights)-1,max(heights)+4)])
        clearance[k+'_site']=max(float(np.min(extents[:,:2],axis=0).max()),
                                 float(-np.max(extents[:,:2],axis=0).min()))-20
        delta=(lines[k]-np.asarray(tuple(p)))@np.array(m)
        halfstep=float(np.linalg.norm(np.diff(delta,axis=0),axis=1).max())*.5
        clearance[k+'_line']=float(np.min(np.max(abs(delta[:,:2]),axis=1))-20-.17-halfstep)
    assert min(clearance.values())>0,clearance
    group('LandingReference')
    matl('survey',(.045,.79,.98),.08,.27,1.6,.58)
    for i in (-20,20):
        for j in (0,1):
            edge=[surface(i,t) if j else surface(t,i) for t in range(-20,21)]
            pipe('Extent 40 m',[v+z*.24 for v in edge],.132,'survey',False,48)
    for q in corners:
        rod('Site beacon',q-z*.16,q+z*2,.17,'steel')
        rod('Clearance',q+z*1.97,q+z*2.8,.174,'survey')
    # Compact VTOL reference with a tapered faceted nose, outriggers and four feet.
    def pt(e,n,u):return a+m@Vector((e,n,u))
    hull=[(-7,2.1,2.1),(-4.9,2.7,2.9),(2,2.6,2.5),(6,1.28,1.65),(7.4,.8,1.1)]
    vs=[tuple(pt(e*w,n,u*h)) for n,w,h in hull for e,u in
        [(-.76,0),(.76,0),(1,.32),(.81,.8),(.45,1),(-.45,1),(-.81,.8),(-1,.32)]]
    fs=[tuple(range(7,-1,-1)),tuple(range(32,40))]
    fs+=[(i+j,i+(j+1)%8,i+8+(j+1)%8,i+8+j) for i in range(0,32,8) for j in range(8)]
    mesh('Approach reference',vs,fs,'white',False,.117)
    box('Canopy',pt(0,3.37,2.072),(2.41,4.08,.71),'dark',.255,m@RX(-.214))
    for s in (-1,1):
        beam('Wing',pt(1.37*s,.75,.72),pt(5.46*s,-1.93,.66),.7,3.46,'white',.21)
        rod('Thruster',pt(5*s,-5.46,.98),pt(5*s,1.72,.98),1.,'dark')
        rod('Engine trim',pt(5*s,-4.79,.98),pt(5*s,-.7,.98),1.09,'white')
        rod('Telemetry',pt(5*s,1.2,.98),pt(5*s,1.48,.98),1.04,'orange')
        for n in (-4,3):
            toe=surface(s*3,n)
            rod('Strut',toe,pt(s*1.57,n,.55),.187,'dark')
            box('Landing foot',toe,(1.25,1.83,.24),'steel',.087,m)
    return dict(search_count=samples,method='4 m grid, 1 m local refinement, 41x41 final normal heights',
        nominal_EN=[x,y],MC_Station_Landing=tuple(p),Mars_LandingAnchor=tuple(a),
        size=[40,40,16],radial_up=tuple(z),corners_ENU=[tuple(q) for q in corners],
        corner_spread_local=spread,corner_spread_O=max(q.z for q in corners)-min(q.z for q in corners),
        local_relief_1m=relief,walk_m=walk,clearances_m=clearance,
        approach=[tuple(a+z*t) for t in (80,40,16,0)],ship_footprint=[20,20],
        hull_clearance_m=1.25,scope='Reference VTOL, 1m ground samples along local vertical approach only')

def build():
    matl('regolith',(.285,.098,.045),0,.88)
    result={}
    for k,(az,r,w,d,count,*_) in sites.items():
        cx,cy=r*sin(radians(az)),r*cos(radians(az))
        center=Vector(radial(cx,cy))
        m=basis(center)
        pts=[]
        for row in range(3):
            for col in range(count):
                q=center+m@Vector(((col-(count-1)*.5)*2.51,(row-1)*5.4,0))
                o=hit(q,m.col[2])
                pts.append(panel(k,row,col,o,k=='A' and row==1 and col==4))
        o=Vector(radial(*{'A':(-35.355,26.92),'B':(14,47.1),'C':(33.38,-20.286)}[k]))
        end,forward=combiner(k,o)
        i={'A':0,'B':1,'C':-1}[k]
        port=Vector((-10.3923-.15*i,-6+.2598*i,.34))
        result[k]=dict(azimuth=az,distance=r,site_EN=[cx,cy],center_ENU=tuple(center),
            footprint=[w,d],rows=3,columns=count,pitch=5.4,tilt=25,rocks=3,panels=pts,
            cabinet=tuple(o),cable=connect(k,port,end,forward))
    result['landing']=find_pad()
    return result
