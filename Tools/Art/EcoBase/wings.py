"""R2 side wings, all dimensions in local ENU metres."""
from eco import *
from math import *

H,Y,L=.18,14.46,1.72
W,T,D,K,G='white','titan','dark','black','glass'


def prism(name,a,b,mat,bevel=.015,smooth=False):
    n=len(a)
    faces=[tuple(reversed(range(n))),tuple(range(n,n*2))]
    faces.extend((i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n))
    return mesh(name,a+b,faces,mat,smooth,bevel)


def sweep(name,profiles,mat,bevel=0,smooth=False,closed=False):
    n=len(profiles[0])
    m=len(profiles)
    faces=[]
    for i in range(m if closed else m-1):
        for j in range(n):
            a,b=i*n,(i+1)%m*n
            k=(j+1)%n
            faces.append((a+j,a+k,b+k,b+j))
    if not closed:
        faces.extend([tuple(reversed(range(n))),tuple(range(n*(m-1),m*n))])
    result=mesh(name,[p for row in profiles for p in row],faces,mat,smooth,bevel)
    if smooth: result['segments']=m-int(not closed)
    return result


def cut(o,kind='lab'):
    o['cut']=kind
    return o


def base(tag,outline,z):
    # Continuous perimeter curtain sampled on the actual terrain, flared toe.
    loop=[]
    samples=[]
    for i,p in enumerate(outline):
        q=outline[(i+1)%len(outline)]
        N=ceil(dist(p,q)/1.1)
        for j in range(N):
            loop.append(Vector(p).lerp(Vector(q),j/N))
    sections=[]
    for i,p in enumerate(loop):
        normal=Vector()
        for v in [p-loop[i-1],loop[(i+1)%len(loop)]-p]:
            normal+=Vector((v.y,-v.x,0)).normalized()
        normal=normal.normalized()*min(1.41,2/max(.1,normal.length))
        def at(t):
            return p.x+t*normal.x,p.y+t*normal.y
        h=min(ground(*at(t)) for t in [-.20,0,.38])
        samples.append(ground(*at(0)))
        h=min(z-.48,h)
        foot=min(z-.28,h+.54)
        sections.append([(*at(-.20),z),(*at(.00),z),(*at(.00),foot),(*at(.38),h+.025),
                         (*at(.38),h-.22),(*at(-.20),h-.22)])
    sweep(tag+' | contour skirt',sections,'concrete',closed=True)
    return {'grade_min':min(samples),'grade_max':max(samples),'samples':len(samples)}


def hab():
    group('SM_Eco_HabDeck')
    audit=base('Hab',[(-38.57,7.28),(-12.44,7.28),(-12.44,21.64),(-38.57,21.64)],H-.26)
    box('Hab | service sill',(-25.5,Y,H-.20),(26.4,14.64,.27),D,.07)
    box('Hab | ceramic deck',(-25.5,Y,H-.056),(26.28,14.56,.112),'floor',.035)
    for s in [-1,1]:
        box('Hab | lower sill',(-25.5,Y+s*7.28,H-.18),(26.42,.11,.23),W,.028)
        for off in [4.84,6.7]:
            box('Hab | aisle inlay',(-18.99,Y+s*off,H+.002),(12.96,.038,.006),T,.002)
        box('Hab | colour key',(-18.99,Y+s*5,H+.003),(12.9,.045,.008),'orange',.002)
    for x in [-37,-34,-31,-28,-25.3,-22.1,-18.9,-15.7]:
        box('Hab | joint',(x,Y,H+.001),(.019,14,.003),D,.001)
    group('SM_Eco_HabShell')
    # One superellipse with a short shoulder outside the 14m clear floor.
    p=2.65
    phi=asin((1.50/4.7)**(p/2))
    ts=[phi*i/8 for i in range(8)]+[phi+(pi-2*phi)*i/64 for i in range(65)]+[pi-phi+phi*i/8 for i in range(1,9)]
    def pos(t,d):
        c=cos(t)
        return Y-copysign(abs(c)**(2/p),c)*(7.25+d),H+2.30+(4.70+d)*max(0,sin(t))**(2/p)
    def section(d):
        return [(Y-7.25-d,H+.13)]+[pos(t,d) for t in ts]+[(Y+7.25+d,H+.13)]
    def arc(name,x1,x2,a,b,m,start=0,stop=None,bevel=0):
        aa,bb=section(a),section(b)
        rows=[[(x1,*u),(x2,*u),(x2,*v),(x1,*v)] for u,v in zip(aa,bb)]
        return cut(sweep('Hab | '+name,rows[start:stop],m,bevel,True),'hab')
    # Three joined glass spans with exactly one routed opening beneath the spring rib.
    arc('continuous vault',-38.5,-12.5,0,.035,G,9)
    for a,b in [(-38.5,-20.116),(-15.916,-12.5)]:
        arc('south glazing',a,b,0,.035,G,0,10)
    for s in [-1,1]:
        for a,b in ([(-38.5,-20.116),(-15.916,-12.5)] if s<0 else [(-38.5,-12.5)]):
            for h,w,d,m in [(.14,.45,.28,W),(.315,.25,.07,T),(2.3,.125,.09,D)]:
                obj=box('Hab | cant rail',((a+b)/2,Y+s*(7.225 if h<1 else 7.26),H+h),(b-a,w,d),m,.018)
                if h>1: cut(obj,'hab')
    for x,m in [(-38.56,G),(-12.4,W)]:
        yz=section(.01)
        yz[0]=(yz[0][0],H)
        yz[-1]=(yz[-1][0],H)
        dh=.05 if m==G else .097
        cut(prism('Hab | end curtain',[(x-dh,*v) for v in yz],[(x+dh,*v) for v in yz],m,.009),'hab')
    # Spans straddle the south collar, without a pier in the opening.
    for i,x in enumerate([-38.47,-32.6,-26.74,-20.87,-15.14,-12.53]):
        w=.38 if i in (0,5) else .27
        arc('arch gasket',x-w-.035,x+w+.035,.028,.12,D,bevel=.012)
        arc('sculpted bow',x-w,x+w,.105,.355,W,bevel=.032)
        for k in (-1,1):
            arc('titan reveal',x+k*(w-.05)-.015,x+k*(w-.05)+.015,.349,.366,T,bevel=.004)
        for s in [-1,1]:
            if s<0 and i>=4:  # The oblique bridge carries this corner.
                continue
            y=Y+s*7.25
            h=ground(x,y+s*1.13)-.21
            def block(xk):
                return [(xk,y+s*t,z) for t,z in [(.06,h),(.06,H+1.79),(.30,H+1.65),(.54,H+.52),(1.30,H-.16),(1.30,h)]]
            prism('Hab | splayed foot',block(x-w-.105),block(x+w+.105),'concrete',.048)
            cut(beam('Hab | buttress fin',(x,y+s*.47,H+.42),(x,y+s*.12,H+2.67),.28,.24,W,.042),'hab')
    for t in [1.04,pi-1.04]:
        y,z=pos(t,.04)
        cut(box('Hab | ridge cap',(-25.5,y,z),(26,.12,.12),T,.016),'hab')
    for k in [-1,1]:
        cut(box('Hab | portal jamb',(-18.016+k*2.185,7.31,H+1.93),(.17,.64,3.86),W,.027),'hab')
    cut(box('Hab | portal transom',(-18.016,7.42,H+3.918),(4.56,.72,.236),W,.036),'hab')
    # Eight double-cabin volumes in two banks. Keep trim inside the aisle boundary.
    group('SM_Eco_PodShell')
    for i in range(4):
        x=-23.70+3.2*i
        for s in [-1,1]:
            y=Y+s*2.4
            box('Pod | pallet',(x,y,H+.106),(3.07,4.55,.212),D,.05)
            box('Pod | pressure case',(x,Y+s*2.306,H+1.48),(3.194,4.602,2.60),W,.18)
            box('Pod | hatch inset',(x,Y+s*4.61,H+1.32),(2.64,.098,2.24),D,.044)
            box('Pod | pocket',(x,Y+s*4.667,H+1.325),(2.45,.108,2.128),'grey',.05)
            box('Pod | blind',(x,Y+s*4.727,H+1.82),(1.43,.056,.52),K,.025)
            box('Pod | latch',(x+.96,Y+s*4.75,H+1.15),(.11,.10,.39),'orange',.022)
            box('Pod | dorsal access',(x,y,H+2.768),(2.54,3.71,.024),'grey',.012)
            box('Pod | dorsal cover',(x,y,H+2.781),(2.42,3.58,.016),W,.001)
            number='POD   %02d'%(i+(1 if s<0 else 5))
            label('Pod | number',number,(x,Y+s*4.612,H+2.555),.226,D,(pi/2,0,pi if s>0 else 0))
            label('Pod | dorsal ID',number,(x,y,H+2.794),.326,K,(0,0,0))
            box('Pod | dorsal vent',(x,y-s*1.42,H+2.786),(1.74,.22,.018),D,.009)
            for i_vent in [-1,0,1]:
                box('Pod | return',(x,y-s*1.42+.061*i_vent,H+2.796),(1.63,.024,.008),T,.006)
            box('Pod | telltale',(x-.905,Y+s*4.74,H+1.77),(.058,.045,.254),'amber',.016)
    group('SM_Eco_GalleyWall')
    box('Hab | galley',(-32.62,Y+6.22,H+1.34),(9.64,1.18,2.68),W,.087)
    for x in [-36.15,-33.81,-31.47,-29.13]:
        box('Hab | galley insert',(x,Y+5.595,H+1.46),(2.28,.12,1.14),D,.056)
        box('Hab | galley shelf',(x,Y+5.30,H+.862),(2.28,.66,.096),T,.038)
        box('Hab | galley task light',(x,Y+5.525,H+1.938),(2.05,.02,.04),'light',.008)
        for dx in [-.59,.59]:
            box('Hab | lower cabinet',(x+dx,Y+5.629,H+.444),(1.127,.062,.692),'grey',.022)
            box('Hab | drawer pull',(x+dx,Y+5.586,H+.712),(.436,.046,.051),T,.014)
        box('Hab | galley control',(x-.964,Y+5.503,H+1.469),(.151,.083,.614),'grey',.023)
    group('SM_Eco_DiningTable')
    box('Hab | common table',(-32.54,Y,H+.80),(4.82,1.92,.16),W,.075)
    box('Hab | chart',(-32.54,Y,H+.89),(1.86,1.18,.024),'blue',.01)
    for s in [-1,1]:
        box('Hab | pedestal',(-32.54+s*1.52,Y,H+.36),(.248,1.25,.72),T,.04)
        for x in [-34,-32.54,-31.08]:
            cyl('Hab | stool',(x,Y+s*1.42,H+.225),.125,.45,T)
            box('Hab | seat',(x,Y+s*1.42,H+.48),(.72,.67,.15),W,.066)
            box('Hab | back',(x,Y+s*1.74,H+.71),(.72,.105,.5),W,.036)
    human(-26.34,8.52,H,-.4)
    audit.update({'clear_width':14,'height_at_aisle_outer_edge':2.30+4.70*(1-(7/7.25)**p)**(1/p),'pods':[2,4],'pod_slot':[3.2,4.8,2.8],'floor':H,'arch_segments':80})
    return audit


def panel(name,quad,thickness,mat=W,window=False,bevel=.031):
    """Weather skin with an eight-sided inset and a real opening."""
    a,b,c,d=map(Vector,quad)
    n=((b-a).cross(d-a)).normalized()
    w=(dist(a,b)+dist(c,d))/2
    h=(dist(a,d)+dist(b,c))/2
    def loc(u,v,t):
        return a.lerp(b,u).lerp(d.lerp(c,u),v)+t*n
    if not window:
        return cut(prism(name,list(map(Vector,quad)),[Vector(p)-n*thickness for p in quad],mat,bevel))
    def octagon(dx,dy,r):
        u,v,r1,r2=dx/w,dy/h,r/w,r/h
        return [(u+r1,v),(1-u-r1,v),(1-u,v+r2),(1-u,1-v-r2),
                (1-u-r1,1-v),(u+r1,1-v),(u,1-v-r2),(u,v+r2)]
    outer=[(0,0),(1,0),(1,1),(0,1)]
    rim=octagon(.255,.253,.18)
    lip=octagon(.357,.355,.13)
    verts=[loc(u,v,t) for t in (0,-thickness) for u,v in outer+rim]
    faces=[]
    for i in range(4):
        j=(i+1)%4
        r,s=4+2*i,4+2*j
        faces.append((i,j,r+1,r))
        faces.append((j,s,r+1))
    faces+=[tuple(12+k for k in reversed(f)) for f in faces]
    for start,length in [(0,4),(4,8)]:
        for i in range(length):
            j=(i+1)%length
            faces.append((start+i,start+j,start+12+j,start+12+i))
    cut(mesh(name+' | shell',verts,faces,mat,False,bevel))
    rows=[]
    for (u,v),(i,j) in zip(rim,lip):
        rows.append([loc(u,v,-.018),loc(i,j,-.042),loc(i,j,-thickness+.01),loc(u,v,-thickness+.01)])
    cut(sweep(name+' | thermal break',rows,D,.012,closed=True))
    cut(prism(name+' | canopy',[loc(u,v,-.072) for u,v in lip],[loc(u,v,-.103) for u,v in lip],G,.006))


def dish(x,y,z,r,az,tilt):
    # Surface of revolution, with the receiver at f = r^2/(4*sag).
    basepoint=Vector((x,y,z+1.12))
    axis=Matrix.Rotation(az,3,'Z') @ Matrix.Rotation(tilt,3,'Y')
    def p(q,a,bias=0):
        return basepoint+axis @ Vector((q*cos(a),q*sin(a),.315*q*q/r+bias))
    for h,rad,dh,m in [(.135,.91,.27,D),(.32,.74,.16,W),(.575,.46,.38,T),(.83,.33,.18,K)]:
        cyl('Lab | drive',(x,y,z+h),rad,dh,m,.026)
    rod('Lab | trunnion',(x,y,z+.76),p(0,0,-.035),.21,D)
    N=72
    path=[(r*i/16,-.082) for i in range(1,17)]+[(r*i/16,0) for i in range(16,0,-1)]
    # Closed central socket, occupied by the drive.
    cut(sweep('Lab | paraboloid',[[p(q,tau*i/N,bias) for q,bias in path] for i in range(N)],W,smooth=True,closed=True))
    pipe('Lab | reflector rim',[p(r,tau*i/N,-.041) for i in range(N)],.047,T,True)
    rod('Lab | vertex socket',p(0,0,-.125),p(0,0,.047),r/15,D)
    for i in range(3):
        a=tau*i/3+pi/2
        rod('Lab | feed support',p(.885*r,a),p(0,0,r*.792),.026,D)
    rod('Lab | receiver',p(0,0,r*.693),p(0,0,r*.841),.109,T)
    rod('Lab | feed tip',p(0,0,r*.84),p(0,0,r*.895),.083,'orange')


def instruments(z):
    group('SM_Eco_Dish')
    dish(22.24,11.63,z,1.63,-1.88,.91)
    dish(33.47,12.53,z,1.39,-.43,.99)
    group('SM_Eco_TelemetryMast')
    for x,y,height in [(18.36,12.56,5.5),(31.48,8.41,3.8)]:
        box('Lab | mast mount',(x,y,z+.22),(.99,.99,.44),D,.048)
        for k in range(3):
            a=tau*k/3
            b=tau*(k+1)/3
            def point(t,i):
                r=.354-.046*i
                return x+r*cos(t),y+r*sin(t),z+.4+i*height*.133
            rod('Lab | truss leg',point(a,0),point(a,4),.038,T)
            for j in range(4):
                rod('Lab | truss web',point(a,j),point(b,j+1),.02,D)
                rod('Lab | truss sill',point(a,j+1),point(b,j+1),.021,T)
        rod('Lab | monopole',(x,y,z+.4),(x,y,z+height),.042,T)
        rod('Lab | beacon',(x,y,z+height),(x,y,z+height+.17),.055,'red')
        rod('Lab | VHF',(x+.375,y,z+.26),(x+.375,y,z+height*.73),.032,D)
    group('SM_Eco_Louver')
    for x,y,span in [(19.94,8.42,5.86),(27.47,14.29,6.07)]:
        # Chamfered heat exchanger with a recessed dark bank.
        section=[(-span/2,0),(-span/2+.46,1.18),(span/2-.46,1.18),(span/2,0)]
        prism('Lab | radome',[(x+k,y-.91,z+dz) for k,dz in section],[(x+k,y+.91,z+dz) for k,dz in section],W,.064)
        box('Lab | radiator',(x,y-.929,z+.558),(span-1.24,.08,.84),K,.038)
        for j in range(5):
            box('Lab | heat fin',(x,y-.999,z+.243+j*.16),(span-1.38,.21,.064),D,.013,(.39,0,0))
    group('SM_Eco_LabShell')
    for x,y,n in [(27.2,8.67,6),(33.45,14.83,4)]:
        box('Lab | PV undertray',(x,y,z+.171),(n*1.02+.13,2.05,.31),D,.04)
        for k in range(n):
            u=x+(k-(n-1)*.5)*1.02
            box('Lab | PV trim',(u,y,z+.38),(1.01,2.06,.123),T,.021,(.215,0,0))
            box('Lab | PV film',(u,y-.015,z+.443),(.96,1.99,.026),'pv',.012,(.215,0,0))
    for x in [24.07,30.54,35.24]:
        box('Lab | seam',(x,11.24,z+.015),(.038,8.76,.035),T,.009)


def lab():
    group('SM_Eco_LabDeck')
    outline=[(16.6,5.08),(36.28,5.08),(37.91,6.72),(37.91,14.33),(36.24,16.36),
             (20.35,16.36),(20.35,22.10),(19.58,22.83),(15.39,22.83),(14.74,22.15),(14.74,6.84)]
    # Variable wall perimeter down to grade. The recessed arrival segment is low.
    audit=base('Lab',outline,.62)
    def deck(poly,top=L,bottom=L-.235,m='floor'):
        return prism('Lab | platform',[(x,y,bottom) for x,y in poly],[(x,y,top) for x,y in poly],m,.012)
    edge=[(16.61,5.10),(36.19,5.10),(37.91,6.82),(37.91,14.48),(36.19,16.5),
          (20.5,16.5),(20.5,22.16),(19.66,23),(15.34,23),(14.5,22.16),(14.5,13.43),
          (19.48,13.43),(19.48,9.11),(14.5,9.11),(14.5,6.84)]
    deck(edge)
    deck(edge,L-.238,.616,D)
    deck([(14.5,9.11),(14.98,9.11),(14.98,13.43),(14.5,13.43)],.86,.615,T)
    prism('Lab | arrival incline',[(14.98,y,z) for y,z in [(9.11,.61),(13.43,.61),(13.43,.86),(9.11,.86)]],
          [(19.48,y,z) for y,z in [(9.11,.61),(13.43,.61),(13.43,L),(9.11,L)]],'floor',.009)
    for y in [9.19,13.35]:
        beam('Lab | ramp guide',(14.98,y,.877),(19.48,y,L+.016),.065,.034,'orange',.007)
    for x in [20.52,23.16,26.15,29.14,32.13,35.12]:
        box('Lab | joint',(x,10.8,L+.002),(.018,11.07,.005),T,.001)
    for y in [6.95,13.78]:
        box('Lab | route',(26.23,y,L+.005),(12.93,.048,.007),'orange',.001)
    for x in [18.69,26.61,33.88]:
        h=ground(x,2.92)-.28
        def foot(a):
            return [(x+a,y,z) for y,z in [(2.59,h),(2.59,h+.43),(4.67,L-.102),(5.55,L-.102),(5.55,h)]]
        prism('Lab | thrust foot',foot(-.49),foot(.49),W,.072)
        beam('Lab | leg insert',(x,2.67,h+.49),(x,4.66,L-.081),.47,.093,T,.02)
        box('Lab | brace plate',(x,4.98,L-.093),(1.21,1.25,.192),D,.051)
    for x in [22.57,30.22]:
        box('Lab | air return',(x,5.073,L-.728),(5.85,.165,.621),K,.047)
        for j in range(4):
            box('Lab | radiator blade',(x,4.971,L-.954+.147*j),(5.63,.133,.059),T,.015,(.36,0,0))
    # Tapered side and roof faces share matching perimeter stations.
    group('SM_Eco_LabShell')
    levels=[
        [(16.61,5.10),(36.19,5.10),(37.91,6.82),(37.91,14.48),(36.19,16.5),(14.5,16.5),(14.5,6.84)],
        [(16.54,4.91),(36.45,4.91),(38.11,6.57),(38.11,14.53),(36.14,16.5),(14.5,16.5),(14.5,6.95)],
        [(16.49,4.5),(36.51,4.5),(38.5,6.49),(38.5,14.51),(36.51,16.5),(14.5,16.5),(14.5,6.49)],
        [(17.22,6.68),(35.4,6.68),(36.62,7.90),(36.62,15.28),(35.4,16.5),(14.5,16.5),(14.5,9.40)]]
    zs=[0,.731,3.64,5.2]
    levels=[[Vector((x,y,L+zs[j])) for x,y in level] for j,level in enumerate(levels)]
    for i in [0,1,2,3,6]:
        for j in range(3):
            a,b=levels[j][i],levels[j][(i+1)%7]
            d,c=levels[j+1][i],levels[j+1][(i+1)%7]
            count=([1,3,3] if i==0 else [1,1,2] if i==2 else [1,1,1])[j]
            for k in range(count):
                m=k/count
                n=(k+1)/count
                pane=[a.lerp(b,m),a.lerp(b,n),d.lerp(c,n),d.lerp(c,m)]
                panel('Lab | fascia',pane,.207,W,j>0 and (i in (0,2) or j==1))
                if i==0 and j==1:
                    cut(beam('Lab | status rail',pane[0]+Vector((.51,-.008,.017)),
                         pane[1]+Vector((-.51,-.008,.017)),.046,.056,T,.01))
    # West bulkhead, opening into the gallery. Keep the portal clear up to 4.66 m.
    west=[(v[6].y,v[6].z) for v in levels]
    def side(poly):
        return cut(prism('Lab | west return',[(14.5,y,z) for y,z in poly],[(14.73,y,z) for y,z in poly],W,.022))
    side(west+[(13.37,L+5.2),(13.37,4.66),(9.17,4.66),(9.17,L)])
    side([(13.37,L),(16.5,L),(16.5,L+5.2),(13.37,L+5.2)])
    for y in (9.052,13.488):
        cut(box('Lab | entrance jamb',(14.62,y,2.76),(.29,.23,3.80),W,.042))
    cut(box('Lab | entrance lintel',(14.62,11.27,4.805),(.31,4.78,.29),W,.038))
    rear=[(v[4].x,v[4].z) for v in levels]
    rear+=[(20.50,L+5.2),(20.50,L)]
    cut(box('Lab | annex lintel',(17.5,16.38,L+4.64),(6,.239,1.12),W,.027))
    prism('Lab | rear bulkhead',[(x,16.49,z) for x,z in rear],[(x,16.27,z) for x,z in rear],W,.032)
    box('Lab | tank rail',(27.93,16.155,L+.335),(14.8,.278,.67),D,.061)
    box('Lab | service header',(27.93,16.139,L+3.93),(14.8,.30,.47),'grey',.052)
    for x in (21.48,24.125,26.815,29.505,32.195,34.885):
        box('Lab | service rib',(x,16.14,L+2.18),(.182,.264,3.12),T,.038)
    box('Lab | archive threshold',(32.94,10.61,L+.006),(.178,6.88,.011),T,.003)
    for y in (7.39,13.83):
        box('Lab | archive marker',(33.13,y,L+.495),(.48,.49,.99),W,.07)
        box('Lab | archive lamp',(33.13,y,L+1.011),(.389,.392,.049),'amber',.019)
    cut(prism('Lab | flight deck',levels[3],[v-Vector((0,0,.22)) for v in levels[3]],W,.045))
    group('SM_Eco_ToolAnnex')
    annex=edge[5:10]+[(14.5,16.5)]
    for i in range(len(annex)-1):
        a,b=annex[i],annex[i+1]
        wall=panel('Lab | annex',[(*a,L),(*b,L),(*b,L+4.2),(*a,L+4.2)],.208,W,False)
        if i in (1,2,3):
            wall['cut']='none'
    cut(prism('Lab | annex roof',[(x,y,L+3.99) for x,y in annex],[(x,y,L+4.2) for x,y in annex],W,.052))
    for x in [15.9,19.21]:
        cut(box('Lab | annex reveal',(x,19.73,L+4.221),(.13,6.28,.078),T,.019))
    before=set(bpy.data.objects)
    instruments(L+5.2)
    for o in set(bpy.data.objects)-before:
        cut(o)
    equipment()
    audit.update({'deck':L,'entry':.86,'approach_slope_deg':degrees(atan(.86/4.5)),
                  'dish_azimuth_segments':72,'island':[8.5,2],
                  'island_aisles_north_south':[round(14.2695-11.61,4),2.5],
                  'island_aisles_east_west_to_thresholds':[2.461,2.41]})
    return audit


def equipment():
    group('SM_Eco_ToolAnnex')
    box('Lab | tool board',(16.86,22.49,L+1.47),(2.94,.53,2.94),W,.061)
    box('Lab | peg wall',(16.86,22.18,L+1.57),(2.68,.13,2.26),D,.037)
    for i in range(4):
        x=15.88+i*.653
        rod('Lab | tool',(x,22.07,L+.82),(x,22.07,L+2.31),.045,T)
        box('Lab | tool head',(x,22.07,L+.79),(.30,.13,.45),'steel',.044)
        box('Lab | grip',(x,22.07,L+2.33),(.31,.14,.16),'orange',.045)
    box('Lab | core rack',(19.73,20.19,L+1.24),(.88,3.26,2.48),D,.071)
    for i in range(4):
        box('Lab | rack rail',(19.25,20.19,L+.31+.61*i),(.27,3.18,.095),W,.026)
    group('SM_Eco_SpecimenTube')
    for i,key in enumerate(['B1','B2','B3','BM']):
        x,y=22.78+i*2.69,15.03
        for dz,r,h,m in [(.19,.75,.38,D),(.437,.706,.114,T),(.524,.655,.06,'cyan'),(1.79,.658,2.474,G),
                            (3.052,.697,.064,T),(3.212,.75,.26,W),(3.371,.68,.058,K)]:
            cyl('Lab | specimen '+key,(x,y,L+dz),r,h,m,.014)
        box('Lab | specimen tab',(x,y-.721,L+.241),(.60,.079,.239),K,.028)
        label('Lab | specimen ID',key,(x,y-.772,L+.247),.152,'light')
        label('Lab | bay number',key,(x,15.987,L+3.916),.284,K)
        cyl('Lab | suspension',(x,y,L+1.78),.293,1.68,'grey',.041)
    group('SM_Eco_Island')
    x,y=26.14,10.61
    box('Lab | instrument island',(x,y,L+.488),(8.26,1.83,.976),W,.083)
    box('Lab | worktop',(x,y,L+1.018),(8.5,2,.127),T,.042)
    box('Lab | glove box',(x-2.12,y,L+1.628),(3.41,1.52,1.093),G,.034)
    box('Lab | hood',(x-2.12,y,L+2.23),(3.51,1.61,.137),W,.048)
    for dx in [-2.73,-1.51]:
        rod('Lab | port',(x+dx,y-.72,L+1.55),(x+dx,y-.91,L+1.55),.229,D)
    for i in range(4):
        rod('Lab | stratum',(x+.32,y-.51+.34*i,L+1.225),(x+3.78,y-.51+.34*i,L+1.225),.138,'concrete')
    group('SM_Eco_RelayDesk')
    box('Lab | front console',(26.5,6.47,L+.462),(8.02,1.28,.924),W,.066)
    box('Lab | telemetry',(26.5,6.32,L+1.089),(7.74,.75,.56),D,.056,(-.17,0,0))
    for i in range(4):
        box('Lab | readout',(23.68+i*1.88,6.721,L+1.081),(1.54,.046,.363),'visor',.021,(-.17,0,0))
    group('SM_Eco_GuideDesk')
    for h,r1,r2,depth,mat in [(.49,2.78,3.51,.98,W),(1.024,2.61,3.59,.096,T),
                              (1.668,3.32,3.47,1.21,D),(1.72,3.296,3.324,.926,'visor')]:
        ring('Lab | archive desk',(33.62,10.67,L+h),r1,r2,depth,mat,.019,56,-.808,.808)
    human(31.99,9.02,L,.31)


def build():
    return {'hab':hab(),'lab':lab()}
