'''M3 science wing. All dimensions in metres, Z relative to the laboratory deck unless explicitly ENU.'''
from eco import *
from wings import prism
import wings21 as w
import solar21
from r3 import skin,face,pivot
from random import Random
W,T,D,K,G,S,F=w.W,w.T,w.D,w.K,w.G,w.S,w.F
L=w.L
J=Matrix.Identity(3)
O='orange'
C='cyan'
U='light'
N='SM_Eco_'
keys=('B1','B2','B3','BM')
P='ProbeSpade'
def p(x,y,h):return Vector((x,y,L+h))
def b(k,x,y,h,dx,dy,dz,m,bev=.0,R=None):
    return box('Lab | '+k,p(x,y,h),(dx,dy,dz),m,bev,R)
def c(k,x,y,h,r,d,m,n=20,bev=0):
    return cyl('Lab | '+k,p(x,y,h),r,d,m,bev,seg=n)
def unit(k,i=0,at=None):
    group(N+k+('@'+str(i+1) if i else ''))
    if not i and at is not None:pivot(N+k,at)
def arc(o,uv=(0,0,1,1),f=None):
    # Continuous cylindrical seam UV on the long axis. Caps sample the edge of the machining strip.
    m=o.data
    layer=m.uv_layers.new(name='UVMap')
    lo=min(v.co.z for v in m.vertices);hi=max(v.co.z for v in m.vertices)
    x,y,r,t=uv
    for poly in m.polygons:
        pts=[m.vertices[i].co for i in poly.vertices]
        u=[f(q) if f else (atan2(q.y,q.x)/tau)%1 for q in pts]
        if not f and max(u)-min(u)>.5:u=[v+1 if v<.5 else v for v in u]
        for l,q,v in zip(poly.loop_indices,pts,u):
            layer.data[l].uv=(x+v*(r-x),1-t+(q.z-lo)/(hi-lo)*(t-y))
    return o

def core(center,rot=J,burnt=False):
    def q(x,y,z):return Vector(center)+rot@Vector((x,y,z))
    m='CoreBurnt' if burnt else 'CoreModule'
    shell=K if burnt else S
    box('Core | cassette',q(0,.035,0),(.397,.29,.296),shell,.022,rot)
    o=box('Core | dielectric plate',q(0,-.116,0),(.388,.021,.291),m,.008,rot)
    face(o,'-Y',(0,0,1,.75))
    for i in range(8):
        box('Core | exchanger',q(.018+i*.018,-.1315,.052),(.007,.011,.119),K if burnt else T,0,rot)
    for s in [-1,1]:
        box('Core | keyed catch',q(s*.132,-.141,-.072),(.032,.047,.055),shell,.005,rot)
        rod('Core | lock screw',q(s*.132,-.164,-.072),q(s*.132,-.168,-.072),.011,K,8)
        box('Core | status',q(s*.163,-.128,.089),(.015,.006,.027),K if burnt else C,0,rot)
        box('Core | terminal',q(s*.13,.176,0),(.056,.011,.087),T,0,rot)
    arc(rod('Core | extraction loop',q(-.118,-.158,-.071),q(.118,-.158,-.071),.015,m,16),(0,.765,1,.88))
    if burnt:
        for i in range(4):
            box('Core | cracked ceramic',q(.084+i*.013,-.138,.036+.006*i),(.005,.008,.04),K,0,rot@Matrix.Rotation(-.5+i*.26,3,'Y'))

def spade(x,y,i):
    unit(P,i,p(x,y,.411))
    blade=[(-.192,.941),(-.221,.731),(-.152,.541),(0,.411),(.152,.541),(.221,.731),(.192,.941)]
    o=prism('Tool | forged blade',[(a,-.026,h) for a,h in blade],[(a,.017,h) for a,h in blade],P,.009)
    o.location=p(x,y,0)
    face(o,'-Y',(0,0,1,.515))
    prism('Tool | central rib',[p(x+a,y-.031,h) for a,h in [(0,.523),(-.036,.94),(.036,.94)]],
          [p(x+a,y-.055,h) for a,h in [(0,.523),(-.036,.94),(.036,.94)]],T,0)
    c('shaft',x,y,1.57,.044,1.353,S)
    for h,r,d,m in [(1.004,.072,.179,D),(1.27,.073,.05,D),(1.676,.047,.733,O),(1.88,.063,.042,S),(2.23,.07,.068,T)]:
        c('coupling',x,y,h,r,d,m,16)
    arc(c('coil',x,y,1.17,.068,.154,P,24),(.475,.55,.692,.97))
    arc(c('knurl',x,y,2.056,.061,.29,P,20),(.722,.54,.988,.98))
    for s in (-1,1):
        rod('Tool | yoke',p(x,y,2.21),p(x+s*.155,y,2.45),.028,D,12)
    rod('Tool | brace',p(x-.179,y,2.45),p(x+.179,y,2.45),.045,O,16)
    arc(rod('Tool | grip',p(x-.124,y,2.45),p(x+.124,y,2.45),.051,P,16),(.722,.54,.988,.98))
    b('transducer',x,y-.054,2.21,.139,.067,.166,T,.011)
    face(b('buzzer',x,y-.089,2.21,.13,.008,.157,P),'-Y',(0,.532,.455,1))
    rod('Tool | green LED',p(x+.034,y-.091,2.164),p(x+.034,y-.103,2.164),.012,'LabGreen',12)

def stores():
    unit('ToolRack')
    b('locker frame',21.535,12.20,1.69,2.374,.214,3.36,D,.042)
    b('locker liner',21.535,12.047,1.58,2.309,.105,2.67,W,.04)
    b('inspection light',21.535,11.975,3.18,2.277,.146,.082,U,.017)
    positions=[];cores=[]
    for i in range(4):
        x=20.698+.558*i;y=11.848
        positions.append(tuple(p(x,y,.411)))
        spade(x,y,i)
        unit('ToolRack')
        for h in [.762,1.718]:
            b('clip',x,y+.097,h,.211,.124,.107,D,.014)
    for i,(x,y,az) in enumerate([(23.966,11.417,0),(20.138,9.298,pi/2)]):
        R=Matrix.Rotation(az,3,'Z')
        def q(u,v,h):return p(x,y,0)+R@Vector((u,v,h))
        def case(k,u,v,h,w,d,z,m,bv=.0):
            box('Rack | '+k,q(u,v,h),(w,d,z),m,bv,R)
        for a in [-1,1]:
            for s in [-1,1]:
                case('stanchion',a*1.091,s*.379,1.559,.095,.087,3.118,S,.012)
                beam('Rack | tie',q(a*1.09,s*.33,.295),q(a*1.09,-s*.33,1.654),.038,.036,T,0)
        for j in range(4):
            h=.246+.721*j
            case('shelf',0,0,h-.051,2.242,.791,.102,D,.014)
            case('trim',0,-.412,h-.052,2.081,.034,.069,S)
            if j<2:
                for a in (-1,1):
                    k=.486*a
                    case('field kit',k,0,h+.219,.885,.652,.428,'grey',.041)
                    case('seal',k,0,h+.344,.894,.677,.055,D)
                    case('pull',k,-.344,h+.292,.221,.052,.105,T)
                    for l in (-1,1):case('clasp',k+.29*l,-.343,h+.317,.069,.042,.138,S)
            elif not i:
                for a in (-1,1):
                    u=a*.48
                    ctr=q(u,-.126,h+.151)
                    core(ctr,R)
                    cores.append(tuple(ctr))
                    for sign in [-1,1]:case('guide',u+.222*sign,-.11,h+.063,.026,.405,.126,T)
            elif j==2:
                for a in (-1,0,1):
                    o=ring('Rack | insulation',q(a*.615,0,h+.24),.094,.24,.547,[T,'grey',O][a+1],0,24)
                    o.rotation_euler=(R@Matrix.Rotation(pi/2,3,'X')).to_euler()
                    for t in (-.186,.186):
                        rod('Rack | strap',q(a*.615,t-.02,h+.24),q(a*.615,t+.02,h+.24),.245,D,24)
            else:
                for a in (-1,1):
                    for n in range(3):
                        ctr=q(a*.496,0,h+.059+.14*n)
                        cyl('Rack | tray',ctr,.337,.10,T,0,seg=28)
                        ring('Rack | lip',ctr+Vector((0,0,.059)),.31,.343,.036,S,0,28)
        case('header',0,0,3.126,2.289,.86,.146,W,.028)
        case('lamp',0,-.423,3.047,1.884,.067,.056,C)
    return dict(spades=positions,healthy_cores=cores,metal_racks=2,shelf_tiers=4)

def organism(i,x,y):
    key=keys[i];mat='Specimen'+key
    unit(mat,0,p(x,y,1.755))
    # Parallel-transport a section along the curved spine. Segment UVs follow local arc length.
    def tissue(tag,path,m=mat,n=12,d=.82,repeat=1):
        spine=[Vector((u,v,h)) for u,v,h,r in path]
        rows=[];axis=Vector((0,1,0));arclen=[0.]
        for j,(q,row) in enumerate(zip(spine,path)):
            tangent=(spine[min(len(spine)-1,j+1)]-spine[max(j-1,0)]).normalized()
            if j:arclen.append(arclen[-1]+(q-spine[j-1]).length)
            side=axis.cross(tangent).normalized()
            axis=tangent.cross(side).normalized()
            rows.append([q+row[3]*(side*cos(tau*k/n)+axis*(d*sin(tau*k/n))) for k in range(n)])
        obj=sweep(key+' | '+tag,rows,m,False,0)
        obj.location=p(x,y,0)
        me=obj.data
        for f in me.polygons:
            if len(f.vertices)==4:f.use_smooth=True
        for e in me.edges:
            a,b=e.vertices
            if a//n not in (0,len(rows)-1) or a//n!=b//n:e.use_edge_sharp=False
        uv=me.uv_layers.new(name='UVMap')
        for f in me.polygons:
            indices=f.vertices[:]
            seam=any(a%n==0 for a in indices) and any(a%n==n-1 for a in indices)
            for l,a in zip(f.loop_indices,indices):
                t=a%n
                uv.data[l].uv=(1 if seam and not t else t/n,repeat*arclen[a//n]/arclen[-1])
        return obj
    def pod(u,v,h,r,hz,m=mat,n=12,d=.8):
        tissue('scute',[(u,v,h+hz*sin(t),r*cos(t)) for t in (-1.38,-.8,-.24,.35,.94,1.39)],m,n,d)
    def paired(tag,rows,m=mat,n=7,d=.83):
        for s in (-1,1):
            tissue(tag,[(u*s,v,z,r) for u,v,z,r in rows],m,n,d)
    if not i:
        for j in range(10):
            t=j/9
            u=.084*sin(t*tau-.63)
            h=2.36-1.30*t
            r=.25+.046*sin(t*pi)-.166*t*t
            tissue('dorsal carapace',[(u,.0,h+z,r*q) for z,q in [(-.143,.61),(-.059,1),(.03,.96),(.112,.64)]],n=16)
            for s in (-1,1):
                if j<8:
                    tissue('pleopod',[(u+s*r*.74,-.02,h,.04),(u+s*(r+.098),-.072,h+.013,.026),(u+s*(r+.166),-.09,h-.107,.015),(u+s*(r+.197),-.102,h-.193,.002)],n=7)
                pod(u+.52*s*r,-r*.68,h,.018,.027,C,6)
        pod(-.057,-.082,2.442,.199,.181)
        for s in (-1,1):
            pod(-.057+s*.113,-.221,2.478,.051,.04,K,10)
            tissue('palpus',[(-.057+s*.078,-.183,2.54,.023),(-.034+s*.157,-.222,2.674,.016),(s*.277,-.237,2.776,.008),(s*.41,-.24,2.809,.003)],n=7)
    elif i==1:
        tissue('thorax',[(.022,.14,.91,.018),(.072,.118,1.21,.137),(.018,.101,1.49,.176),(0,.016,1.81,.11),(0,-.006,1.99,.183),(0,-.071,2.113,.094),(0,-.143,2.325,.057)],n=18)
        tissue('facial shield',[(0,-.19,2.191,.03),(0,-.214,2.279,.12),(0,-.198,2.42,.201),(0,-.16,2.519,.105)],n=12)
        for s in [-1,1]:
            pod(s*.15,-.282,2.401,.076,.088,K)
            pod(s*.155,-.337,2.413,.023,.031,'amber',8)
        paired('antenna',[(.09,-.21,2.45,.019),(.18,-.19,2.636,.012),(.37,-.1,2.786,.004)])
        paired('tegmen',[(.092,.06,2.019,.043),(.18,.112,1.87,.111),(.291,.19,1.48,.167),(.377,.246,1.147,.026)],'LabWing',10,.21)
        paired('elytral ridge',[(.092,.05,2.011,.017),(.255,.071,1.81,.012),(.365,.159,1.50,.008),(.377,.23,1.147,.004)])
        paired('raptorial leg',[(.093,-.043,1.97,.065),(.28,-.213,1.805,.041),(.421,-.18,2.098,.092),(.496,-.167,2.216,.023)],n=10)
        paired('sickle',[(.485,-.177,2.184,.049),(.499,-.186,1.958,.071),(.421,-.241,1.714,.029),(.358,-.267,1.601,.003)],n=10)
        for j in range(4):
            paired('tooth',[(.47-j*.012,-.208,1.972-j*.056,.017),(.402-j*.009,-.236,1.939-j*.056,.002)],n=6)
        for j in range(2):
            paired('stilt',[(.089,.0,1.681-.19*j,.044),(.361+j*.11,-.096,1.485+.13*j,.056),(.238+j*.2,-.154,1.145,.022),(.329+j*.17,-.201,.819-.059*j,.006)],n=8)
    elif i==2:
        tissue('lateral line',[(-.389,-.079,2.428,.044),(-.269,-.039,2.446,.139),(-.085,0,2.432,.202),(.178,.056,2.283,.178),(.285,.11,1.992,.124),(.212,.09,1.682,.091),(-.024,0,1.459,.062),(-.182,-.082,1.251,.033),(-.221,-.106,1.045,.014)],n=18)
        for j in range(7):
            t=j/6
            tissue('ice fin',[(-.154+.174*t,0,2.465-.139*t,.044),(.065+.16*t,.048,2.70-.37*t,.067),(.321+.165*t,.069,2.813-.54*t,.008)],n=8,d=.25)
            tissue('filament',[(-.188+.04*j,-.10,2.35,.015),(-.272+.038*j,-.149,2.27-.05*t,.014),(-.34+.042*j,-.16,2.11-.136*t,.004)],C,6)
        for s in (-1,1):
            pod(-.245,s*.125,2.473,.059,.053,K)
            pod(-.256,s*.173,2.481,.018,.02,C,7)
        for j in range(9):
            u=(j-4)/4
            tissue('caudal streamer',[(-.167,-.089,1.303,.021),(-.235+.167*u,-.083,1.069,.041),(-.071+.289*u,-.066,.85+.081*u,.019),(.09+.33*u,-.022,.729+.077*u,.002)],n=7,d=.29)
    else:
        for j in range(16):
            t=j/15
            a=t*1.61*pi
            u=.306*sin(a-.27)+.048
            h=2.407-1.425*t+.19*sin(1.10*a)
            if j>11:h+=.028*(j-11)**2
            r=.215-.085*t+.014*cos(3*a)
            pod(u,.019*cos(a),h,r,r*.99,n=16)
        pod(-.111,-.065,2.44,.259,.236,n=16)
        for j in range(8):
            u=-.132+.143*cos(j*pi/4)
            h=2.442+.128*sin(j*pi/4)
            tissue('radula',[(u,-.212,h,.039),((u-.132)*.5,-.299,(h+2.442)*.5,.011)],T,7)
        pod(-.132,-.255,2.443,.077,.07,K)
        pod(-.132,-.311,2.443,.035,.039,'amber')

def specimen_wall():
    unit('SpecimenBackplane')
    b('service panel',30.745,5.093,1.81,7.681,.208,3.62,D,.032)
    b('header',30.745,4.689,3.548,7.721,.864,.223,W,.03)
    rng=Random(311)
    for i,key in enumerate(keys):
        x,y=27.863+i*1.921,4.203
        unit('SpecimenTube'+key,0,p(x,y,0))
        b('sterile backing',x,4.958,1.79,1.839,.057,3.23,'grey',.021)
        for h,r,d,m in [(.143,.792,.286,D),(.30,.745,.062,S),(.393,.702,.124,'grey'),(.47,.667,.05,C),(1.752,.663,2.515,G),(3.01,.685,.05,C),(3.063,.707,.056,T),(3.19,.749,.203,W),(3.31,.676,.04,D),(3.385,.619,.11,S)]:
            c(key,x,y,h,r,d,m,44)
        c('medium',x,y,1.75,.645,2.485,'LabGel',40).visible_shadow=False
        for s in [-1,1]:
            c('clamp',x+.682*s,y,1.743,.036,2.586,S,12)
            for h in (.51,2.973):c('coupling',x+.682*s,y,h,.056,.092,D,12)
            b('badge',x+s*.556,y-.519,.172,.16,.124,.286,S,.012,Matrix.Rotation(s*.876,3,'Z'))
        for j in range(44):
            a=rng.uniform(-pi,pi);r=rng.uniform(.45,.603)
            q=p(x+r*cos(a),y+r*sin(a),rng.uniform(.55,2.941))
            z=rng.uniform(.005,.016)
            mesh('Medium | bubble',[(u*z,v*z,w*z) for u,v,w in [(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1),(0,0,-1)]],
                 [(a,b,d) for a in (0,1) for b in (2,3) for d in (4,5)],'LabMist',True).location=q
        b('tag socket',x,y-.761,.21,.79,.124,.266,K,.02)
        for h,d,offset in [(.21,.178,.829),(3.191,.149,.762)]:
            face(b('cryo ID',x,y-offset,h,d*4,.024,d,'SpecimenTag'),'-Y',(0,i*.25,1,i*.25+.25))
        organism(i,x,y)

def glove_box(x,y):
    unit('GloveBox',0,p(x,y,1.10))
    b('negative pressure chamber',x,y,1.142,2.31,1.45,.088,D,.027)
    profile=[(-.704,1.168),(.695,1.168),(.695,2.222),(-.356,2.222),(-.704,1.70)]
    prism('Lab | pressure glass',*[ [p(x+1.123*s,y+u,h) for u,h in profile] for s in (-1,1)],G,0).visible_shadow=False
    for s in (-1,1):
        for (u,h),(v,k) in zip(profile,profile[1:]+profile[:1]):
            beam('Lab | sash',p(x+s*1.125,y+u,h),p(x+s*1.125,y+v,k),.036,.032,S,0)
    b('hood',x,y+.169,2.273,2.354,1.144,.133,W,.029)
    b('germicidal tube',x,y+.009,2.197,2.199,.067,.03,C)
    b('vacuum pump',x+.63,y+.22,2.415,.82,.754,.188,D,.031)
    for j in range(7):b('HEPA',x+.352+j*.091,y+.219,2.512,.032,.584,.019,T)
    for m,u in [(C,.799),('amber',.964)]:
        b('vacuum lamp',x+u,y-.407,2.27,.123,.018,.049,m)
    for s in (-1,1):
        u=x+.478*s
        o=ring('Lab | nitrile cuff',p(u,y-.713,1.47),.153,.209,.131,K,0,28)
        o.rotation_euler.x=pi/2
        o=ring('Lab | cuff clamp',p(u,y-.784,1.47),.148,.19,.051,S,0,28)
        o.rotation_euler.x=pi/2
        rows=[]
        for v,h,r,a in [(-.737,1.47,.148,.0),(-.83,1.47,.14,.09),(-.943,1.439,.117,.31),(-1.066,1.329,.10,.79),(-1.183,1.192,.075,1.072),(-1.215,1.043,.094,1.427),(-1.224,.938,.081,1.554)]:
            rows.append([p(u+r*cos(t),y+v-r*sin(t)*sin(a),h+r*sin(t)*cos(a)) for t in np.linspace(0,tau,14,endpoint=False)])
        sweep('Lab | gauntlet',rows,K,False,0)
        for j in range(4):
            dx=(j-1.5)*.039
            pipe('Lab | glove digit',[p(u+dx,y-1.223,.964),p(u+dx,y-1.244,.866),p(u+.78*dx,y-1.201,.778+.021*abs(j-1))],.018,K,seg=7)
        rod('Lab | thumb',p(u-s*.053,y-1.198,1.087),p(u-s*.119,y-1.222,.958),.029,K,9)
    for i in range(3):
        c('culture',x-.34,y+.045,1.223+i*.056,.169,.053,'LabGel',24)
        c('petri cap',x-.34,y+.045,1.249+i*.056,.177,.014,S,24)
    b('centrifuge',x+.509,y+.048,1.307,.707,.583,.236,W,.023)
    c('rotor',x+.509,y+.048,1.449,.214,.064,D,24)
    for j in range(6):
        a=tau*j/6
        c('rotor cap',x+.509+.149*cos(a),y+.048+.149*sin(a),1.488,.041,.035,T,12)

def microscope(x,y):
    unit('Microscope',0,p(x,y,1.10))
    b('optics shoe',x,y,1.153,.59,.735,.11,W,.035)
    b('mount',x,y+.23,1.287,.336,.206,.173,T,.012)
    beam('Lab | support',p(x,y+.267,1.192),p(x,y+.145,1.91),.171,.123,D,.023)
    b('stage',x,y-.035,1.426,.466,.364,.067,D,.014)
    c('condenser',x,y-.081,1.323,.079,.14,S,18)
    c('slide',x,y-.081,1.467,.071,.012,C,16)
    b('body',x,y+.029,1.928,.219,.457,.236,W,.035)
    c('turret',x,y-.103,1.787,.123,.064,D,24)
    for j in range(3):
        a=j*tau/3
        rod('Lab | objective',p(x+.06*cos(a),y-.103+.06*sin(a),1.764),p(x+.09*cos(a),y-.103+.095*sin(a),1.568),.04,S,12)
    for s in (-1,1):
        rod('Lab | ocular',p(x+s*.048,y-.105,1.93),p(x+s*.074,y-.276,2.172),.042,D,16)
        rod('Lab | eye stop',p(x+s*.072,y-.248,2.143),p(x+s*.076,y-.291,2.195),.051,K,16)
        rod('Lab | focus knob',p(x+s*.073,y+.184,1.573),p(x+s*.167,y+.184,1.573),.063,K,16)

def glassware(x,y):
    unit('SampleStand',0,p(x,y,1.10))
    b('rack sole',x,y,1.123,.652,.359,.05,D,.015)
    b('rack bridge',x,y,1.342,.652,.359,.031,S,.008)
    for s in (-1,1):
        b('rack leg',x+s*.287,y,1.24,.036,.306,.206,T)
        for j in range(4):
            u=x+(j-1.5)*.129;v=y+.082*s
            c('vial',u,v,1.313,.047,.386,G,14)
            c('serum',u,v,1.22+j*.01,.042,.166+j*.02,['amber','LabMist','LabMist',T][j],12)
            c('seal',u,v,1.53,.049,.052,D,12)
    for i in range(2):
        u=x-.17+.314*i;v=y-.459
        rows=[[p(u+r*cos(t),v+r*sin(t),h) for t in np.linspace(0,tau,16,endpoint=False)] for r,h in [(.117,1.098),(.131,1.133),(.048,1.319),(.048,1.472),(.061,1.479),(.061,1.501)]]
        sweep('Lab | flask',rows,G,False,0).visible_shadow=False
        c('precipitate',u,v,1.159,.097,.094,T if i else 'LabMist',16)

def island():
    x=31.141;y=-.12
    unit('Island',0,p(x,y,0))
    for s in [-1,1]:
        u=x+s*2.169
        b('kickboard',u,y,.069,3.909,1.68,.138,D,.031)
        b('lab bench',u,y,.533,4.059,1.846,.826,W,.055)
        b('bench seam',u,y,.971,4.092,1.922,.06,D,.02)
        b('work surface',u,y,1.041,4.162,2,.114,W,.046)
        for j in range(-1,2):
            v=u+1.303*j
            for h,z in [(.415,.47),(.8,.226)]:
                b('inset',v,y-.93,h,1.269,.042,z,'grey',.012)
                b('drawer',v,y-.951,h,1.232,.037,z-.035,W,.012)
                b('pull',v,y-.988,h+.052,.461,.038,.038,S,.008)
    glove_box(x-2.828,y+.027)
    microscope(x-1.143,y-.352)
    glassware(x-.493,y+.391)
    unit('DrillSamples',0,p(x+1.7,y,1.098))
    for i in range(4):
        u=x+.574+i*.525
        for j in range(3):
            v=y-.497+j*.354
            rod('Lab | core section',p(u-.246,v,1.262),p(u+.247,v,1.262),.114,[T,'concrete','grey',D][(i+j)%4],18)
            for a in [-1,1]:
                rod('Lab | stainless seal',p(u+.217*a,v,1.262),p(u+.248*a,v,1.262),.12,S,16)
            rod('Lab | sleeve',p(u-.196,v,1.262),p(u+.196,v,1.262),.127,G,18)
    b('drill cradle',x+1.366,y-.14,1.122,2.264,1.153,.048,D,.012)
    for i in range(4):
        b('sample guide',x+1.366,y-.677+.355*i,1.183,2.24,.052,.121,S)
    for j in range(7):
        u=x+.421+j*.294
        c('outcrop tube',u,y+.649,1.437,.071,.675,G,16)
        c('strata',u,y+.649,1.287,.065,.373,[T,'grey','concrete'][j%3],12)
        c('collar',u,y+.649,1.784,.074,.036,S,12)
    for a in (-1,1):
        b('upright',x+1.29+a*1.063,y+.649,1.377,.041,.221,.558,D)
    b('vertical rack',x+1.29,y+.649,1.644,2.172,.155,.047,T)
    b('analyzer shoe',x+3.344,y+.163,1.143,.779,.509,.089,S,.018)
    b('analyzer neck',x+3.344,y+.163,1.348,.16,.111,.395,D,.014)
    R=Matrix.Rotation(-.24,3,'X')
    ctr=p(x+3.344,y+.111,1.726)
    box('Lab | analyzer',ctr,(1.219,.113,.801),D,.035,R)
    face(box('Lab | bore log',ctr+R@Vector((0,-.061,0)),(1.137,.011,.711),'LabStrata',0,R),'-Y')
    b('tool tray',x+3.278,y-.569,1.126,1.276,.452,.055,S,.022)
    for j in range(3):
        v=y-.705+j*.141
        rod('Lab | trocar',p(x+2.829,v,1.179),p(x+3.477,v,1.179),.021,D,12)
        rod('Lab | grip',p(x+3.477,v,1.179),p(x+3.681,v,1.179),.031,T if j else O,12)

def caster(x,y,a,index):
    unit('LabChair',index,p(x,y,0))
    R=Matrix.Rotation(a,3,'Z')
    def q(u,v,z):return p(x,y,0)+R@Vector((u,v,z))
    for i in range(5):
        t=i*tau/5
        u,v=.324*cos(t),.324*sin(t)
        beam('Chair | arm',q(0,0,.191),q(u,v,.121),.048,.046,S,0)
        rod('Chair | wheel',q(u-.033,v,.056),q(u+.034,v,.056),.056,K,14)
        rod('Chair | hub',q(u-.038,v,.056),q(u+.038,v,.056),.027,T,10)
        rod('Chair | knuckle',q(u,v,.086),q(u,v,.142),.024,S,10)
    c('piston',x,y,.301,.068,.275,D)
    c('shoulder',x,y,.404,.161,.065,T)
    box('Chair | shell',q(0,0,.476),(.66,.65,.123),W,.052,R)
    box('Chair | pad',q(0,-.027,.552),(.605,.553,.108),'fabric',.05,R)
    box('Chair | lumbar',q(0,.276,.884),(.618,.142,.691),W,.065,R@Matrix.Rotation(-.1,3,'X'))
    box('Chair | cushion',q(0,.207,.921),(.544,.093,.51),'fabric',.042,R@Matrix.Rotation(-.1,3,'X'))
    box('Chair | headrest',q(0,.321,1.297),(.431,.14,.153),W,.05,R)
    rod('Chair | lift lever',q(.07,-.03,.384),q(.319,-.196,.405),.013,S,12)
    box('Chair | actuator',q(.336,-.213,.406),(.092,.125,.039),D,.015,R)
    box('Chair | index',q(.381,-.206,.407),(.01,.065,.013),O,0,R)
    for s in [-1,1]:
        beam('Chair | support',q(s*.315,.043,.475),q(s*.347,-.055,.787),.039,.044,S,0)
        box('Chair | rest',q(s*.35,-.033,.789),(.084,.337,.061),D,.022,R)

def relay():
    x=30.737
    unit('RelayDesk',0,p(x,-4.704,0))
    for dx in [-2.587,0,2.587]:
        b('communications pedestal',x+dx,-4.719,.447,1.222,.953,.894,W,.053)
        for j in range(3):
            b('data drawer',x+dx,-4.232,.184+j*.279,1.094,.047,.247,'grey',.013)
            b('grab',x+dx,-4.193,.219+j*.279,.446,.039,.038,D)
    b('telemetry desk',x,-4.704,.918,6.71,1.311,.119,W,.051)
    b('trunk',x,-4.968,1.395,6.508,.638,.836,'grey',.04)
    for i in range(4):
        u=x-2.357+i*1.569
        b('monitor housing',u,-4.633,1.392,1.513,.14,.741,D,.035)
        if i in (1,2):
            face(b('oscilloscope',u,-4.559,1.392,1.424,.012,.673,'LabScope' if i==1 else 'LabRF'),'+Y')
        else:
            b('RF panel',u,-4.549,1.395,1.442,.041,.676,S,.013)
            for j in range(7):
                a=u-.566+j*.183
                m=('blue','yellow',O,C,'red',K,T)[j]
                for k in [-1,1]:
                    h=1.403+k*.184
                    rod('RF | jack',p(a,-4.544,h),p(a,-4.489,h),.05,K,10)
                    rod('RF | plug',p(a,-4.491,h),p(a,-4.413,h),.033,m,10)
                a2=u-.566+.183*((j+2)%7)
                v=-4.323+.042*(j%3)
                pipe('RF | patch', [p(a,-4.414,1.587),p(a,-4.362,1.581),p(a+.05,v,1.467),p(a2,v-.02,1.189),p(a2,-4.413,1.219)],.0145,m,seg=7)
        if i in (1,2):
            b('relay control',u,-4.263,1.014,1.241,.335,.066,D,.017)
            for j in range(7):
                c('selector',u-.491+j*.157,-4.281,1.079,.049,.073,[S,O,S,S,C,D,T][j],12)
    u=x-3.11
    b('radio cradle',u,-4.237,1.019,.186,.321,.087,D,.019)
    unit('Handset',0,p(u,-4.237,1.129))
    b('handset',u,-4.24,1.143,.103,.412,.084,K,.036)
    for s in (-1,1):
        b('receiver',u,-4.24+s*.196,1.124,.173,.126,.127,D,.044)
        for j in range(4):
            b('grille',u-.04+j*.027,-4.24+s*.196,1.191,.012,.064,.008,K)
    pipe('Radio | coiled cord',[p(u,-4.011,1.12),p(u-.042,-3.982,1.082),p(u-.137,-3.966,.905),p(u-.21,-3.972,.728),p(u-.31,-4.014,.667),p(u-.343,-4.245,.72),p(u-.356,-4.681,1.005),p(u-.133,-4.78,1.231)],.011,K,seg=8)
    caster(x-1.328,-3.468,0,0)
    caster(x+1.328,-3.468,0,1)

def archive():
    x,y=38.642,0
    unit('GuideDesk',0,p(x,y,0))
    for h,r1,r2,depth,m in [(.445,3.011,3.551,.89,W),(.891,2.764,3.558,.079,D),(.981,2.574,3.621,.109,W),(1.099,3.086,3.446,.124,S)]:
        ring('Lab | library',p(x,y,h),r1,r2,depth,m,0,40,-.826,.826)
    for j in (-1,0,1):
        a=j*.544
        R=Matrix.Rotation(a,3,'Z')
        ring('Lab | monitor casing',p(x,y,1.794),3.198,3.375,1.244,D,0,18,a-.263,a+.263)
        o=ring('Lab | atlas scan',p(x,y,1.794),3.166,3.198,1.078,'LabGuideB'+str(j+2),0,18,a-.241,a+.241)
        arc(o,f=lambda q:.5-(atan2(q.y,q.x)-a)/.482)
        ctr=p(x,y,2.465)+R@Vector((3.23,0,0))
        box('Lab | status',ctr,(.134,1.431,.111),S,.017,R)
        box('Lab | signal',ctr+R@Vector((-.072,.53,0)),(.012,.176,.031),C,0,R)
    b('sync module',x+2.857,-.39,1.086,.479,.405,.099,D,.026)
    b('sync slot',x+2.843,-.39,1.138,.329,.179,.011,K)
    for j in [-1,1]:b('sync rail',x+2.843,-.39+j*.124,1.147,.37,.027,.027,C)
    for j in range(7):
        b('contact',x+2.977,-.453+j*.021,1.145,.071,.011,.009,T)
    b('library controller',x+2.819,.366,1.076,.32,.651,.084,D,.013)
    for j in range(3):
        for k in range(8):b('switch',x+2.752+j*.077,.123+k*.069,1.123,.051,.051,.022,C if j==1 and k==5 else 'grey')
    caster(40.552,0,pi/2,2)
    unit('OfficeDesk',0,p(38.43,-3.367,0))
    b('window desk',38.43,-3.367,.878,3.118,1.08,.137,W,.039)
    for j in [-1,1]:
        b('file cabinet',38.43+j*1.038,-3.404,.408,.792,.921,.816,W,.031)
        b('cabinet grip',38.43+j*1.038,-2.925,.646,.407,.048,.051,S,.007)
    b('monitor base',38.28,-3.53,1.023,.537,.278,.157,D,.016)
    b('office monitor',38.28,-3.59,1.415,1.209,.111,.772,W,.029)
    face(b('workstation',38.28,-3.529,1.414,1.13,.019,.699,'LabStrata'),'+Y')
    b('keypad',38.27,-3.112,.962,.974,.335,.04,D,.015)
    for i in range(4):
        for j in range(12):b('key',37.868+j*.073,-2.998-i*.074,.989,.061,.059,.022,'grey' if j else O)
    for i in range(3):b('folders',39.4,-3.32,.977+i*.07,.435,.678,.066,[T,D,W][i],.009)
    # Articulated task light and a lidded sample tumbler beside the monitor.
    c('lamp foot',37.258,-3.421,.978,.15,.066,S,20)
    for u,v,h,xx,yy,hh in [(37.258,-3.421,1.012,37.097,-3.364,1.481),(37.097,-3.364,1.481,37.514,-3.219,1.655)]:
        beam('Office | lamp link',p(u,v,h),p(xx,yy,hh),.051,.039,D,.008)
        rod('Office | pivot',p(xx,yy-.058,hh),p(xx,yy+.058,hh),.054,T,16)
    b('lamp shade',37.514,-3.211,1.597,.312,.209,.084,W,.026)
    b('lamp diffuser',37.514,-3.211,1.552,.267,.172,.014,U)
    c('tumbler',37.528,-3.113,1.077,.086,.259,S,20)
    c('thermal grip',37.528,-3.113,1.07,.09,.119,D,20)
    c('tumbler seal',37.528,-3.113,1.21,.091,.035,T,20)
    caster(38.391,-2.179,0,3)

def equipment():
    supplies=stores()
    specimen_wall()
    island()
    relay()
    archive()
    return supplies

def install():
    import solar3
    solar3.core=solar21.core=core
    w.equipment=equipment
    matl('LabGel',(.055,.58,.81),.02,.19,.72,.151)
    matl('LabWing',(.059,.14,.24),.32,.27,.3,.67)
    matl('LabMist',(.40,.877,1),.02,.25,1.07,.61)
    matl('LabGreen',(.129,.98,.337),.03,.24,2.1)
    for key in keys:
        skin('Specimen'+key,emit=1.36 if key=='B3' else .59,alpha=.89 if key=='B3' else 1)
    for k in ['LabGuideB1','LabGuideB2','LabGuideB3','LabScope','LabRF','LabStrata']:
        skin(k,emit=1.64)
    skin('CoreModule')
    skin('CoreBurnt',emit=.57)
    skin('ProbeSpade')
    skin('SpecimenTag',emit=.61)

def build():
    rails=[]
    for ob in bpy.data.collections['SM_Eco_LabDeck'].objects:
        if ob.name.startswith(('Lab | handrail','Lab | stand')):
            ob.location.y=copysign(1.669,ob.location.y)
            rails.append(ob.name)
    assert len(rails)==8
    return dict(ramp_rail_center_y_m=[-1.669,1.669],ramp_clear_width_m=3.2,
                island_size_m=[8.5,2],specimens=list(keys),spades=4,spare_cores=4,
                telemetry_taps=14,archive_curved_monitors=3)
