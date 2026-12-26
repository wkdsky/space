"""Habitation refit, site coordinates in metres. Install after wings21."""
from eco import *
from r3 import skin,face,pivot
from wings21 import H,X,W,T,D,K,G,S,F
import eco

L='light'
O='orange'
A='amber'
C='cyan'
V='visor'
B='fabric'
U='linen'
R=lambda a:Matrix.Rotation(a,3,'Z')
RX=lambda a:Matrix.Rotation(a,3,'X')
RY=lambda a:Matrix.Rotation(a,3,'Y')
unit=(0,0,1,1)

def block(name,c,s,m,b=.012,rot=None,steps=1):
    o=box(name,c,s,m,b,rot)
    if o.modifiers:o.modifiers[0].segments=steps
    return o

def sheet(name,c,s,m,axis,rect=unit,rot=None):
    o=block(name,c,s,m,0,rot)
    face(o,axis,rect)
    return o

def rounded(name,c,size,r,m,rot=None,steps=4):
    # A rounded rectangular solid in the XY plane with true corner radii.
    w,d,h=size
    row=[]
    for j,(u,v) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)]):
        for k in range(steps+1):
            t=(j+k/steps)*pi/2
            row.append((u*(w/2-r)+r*cos(t),v*(d/2-r)+r*sin(t)))
    o=sweep(name,[[(x,y,z) for x,y in row] for z in [-h/2,h/2]],m,False,0)
    return place(o,c,rot)

def cup(c):
    x,y,z=c
    ring('Hab | mug',(x,y,z+.06),.048,.055,.12,W,0,24)
    cyl('Hab | coffee',(x,y,z+.047),.048,.094,K,0,seg=24)
    pipe('Hab | handle',[(x+.051+.041*cos(a),y,z+.06+.041*sin(a)) for a in np.linspace(-pi/2,pi/2,11)],.006,T,seg=7)

def dining():
    # Retain R2.1 wall carcasses, continuous countertops and table supports.
    group('SM_Eco_HabShell')
    a=asin(1.12/4)
    def arc(t,r,y):return (X+(7+r)*cos(t),y,H+3+(4+r)*sin(t))
    crown=sweep('Hab | glazed transom',[[arc(t,r,y) for r,y in [(0,-2.14),(0,2.14),(.035,2.14),(.035,-2.14)]]
                      for t in np.linspace(0,a,13)],G,False,0)
    crown['cut']='hab'
    block('Hab | flush lintel',(-19.743,0,H+2.969),(.059,4.276,.062),T)
    for y,dy in [(4.08,3.85),(-3.32,2.19)]:
        block('Hab | overhead cabinet',(-20.207,y,H+2.816),(.956,dy,.363),W,.031,None,2)
        for k in [-1,1]:
            block('Hab | flush reveal',(-20.71,y+k*dy/4,H+2.819),(.051,dy*.5-.022,.313),W)
            block('Hab | valance',(-20.741,y+k*dy/4,H+2.711),(.011,dy*.31,.018),T,0)
    group('SM_Eco_GalleyWall')
    sheet('Hab | cold chain',(-20.868,3.462,H+1.766),(.004,.381,.381),'HabService','-X',(0,0,.5,.5))
    for y in [-3.323,4.918]:
        sheet('Hab | purifier',(-20.784,y+.694,H+1.724),(.005,.231,.231),'HabService','-X',(.5,0,1,.5))
        for j in range(2):
            z=H+1.017+j*.599
            block('Hab | bezel',(-20.795,y+.233,z),(.033,.152,.461),D)
            sheet('Hab | meal selector',(-20.814,y+.233,z+.117),(.004,.141,.141),'HabService','-X',(.5*j,.5,.5+.5*j,1))
            for k in range(2):rod('Hab | selector',(-20.819,y+.233,z-.034-.104*k),(-20.853,y+.233,z-.034-.104*k),.041,T,18)
            for k in range(5):block('Hab | door screen',(-20.792,y-.391,z-.021-k*.036),(.002,.928,.006),D,0)
        rod('Hab | chilled tap',(-20.913,y+.694,H+1.583),(-20.913,y+.694,H+1.509),.041,S,16)
        for k in range(12):block('Hab | drip tray',(-20.84,y+.456+.044*k,H+.906),(.245,.014,.004),K,0)
        cup((-20.877,y+.694,H+.91))
    for x in [-27.782,-26.783]:
        cyl('Hab | strainer',(x,5.783,H+1.098),.075,.006,S,0,seg=24)
        for j in [-1,1]:
            cyl('Hab | sink mixer',(x+.161*j,6.213,H+1.113),.041,.131,T,0,seg=16)
    for j in range(4):
        x=-24+j*.454
        ring('Hab | batch seal',(x,5.41,H+1.19),.151,.155,.058,[O,D,T,S][j],0,24)
    for x in [-29.6,-29.2,-25.47]:cup((x,5.61,H+1.043))
    x,y=-26,.403
    group('SM_Eco_DiningTable')
    rounded('Hab | worktop',(x,y,H+.81),(2.051,4.827,.169),.24,W,steps=8)
    rounded('Hab | capping',(x,y,H+.749),(2.054,4.83,.026),.241,T,steps=8)
    for i in [-1,1]:
        for j in [-1,0,1]:
            v=y+j*1.442
            u=x+1.483*i
            cyl('Hab | foot',(u,v,H+.025),.309,.05,S,0,seg=24)
            cyl('Hab | swivel',(u,v,H+.247),.064,.404,D,0,seg=16)
            cyl('Hab | apron',(u,v,H+.407),.157,.076,T,0,seg=16)
            rounded('Hab | molded seat',(u,v,H+.485),(.633,.672,.103),.16,W)
            rounded('Hab | seat pad',(u,v,H+.55),(.524,.573,.046),.123,B)
            arc=ring('Hab | wrap back',(u-i*.161,v,H+.818),.408,.463,.584,W,0,20,-.934,.934)
            if i<0:arc.rotation_euler.z=pi
            rod('Hab | strut',(u+.235*i,v,H+.509),(u+.30*i,v,H+.63),.048,T,12)
        cup((x+i*.636,y+i*1.64,H+.895))
    group('SM_Eco_WiringCloth')
    pivot('SM_Eco_WiringCloth',(x,y,H+.895))
    block('Hab | laminated border',(x,y,H+.899),(1.868,1.868,.008),D,.003)
    sheet('Hab | field wiring print',(x,y,H+.905),(1.844,1.844,.004),'WiringBlueprint','+Z')
    for a in [-1,1]:
        for b in [-1,1]:
            block('Hab | spring clip',(x+a*.892,y+b*.892,H+.913),(.132,.024,.013),S,.004,R(a*b*-pi/4))
            cyl('Hab | pin',(x+a*.892,y+b*.892,H+.921),.014,.005,T,0,seg=12)
            cyl('Hab | magnetic cap',(x+a*.892,y+b*.892,H+.925),.009,.004,D,0,seg=10)
            block('Hab | drive slot',(x+a*.892,y+b*.892,H+.9275),(.011,.002,.001),T,0,R(a*b*-pi/4))
    group('SM_Eco_Lounge')
    for y in [-1.91,2.157]:
        block('Hab | plinth',(-32.541,y,H+.171),(1.176,3.331,.342),W,.101,None,3)
        for j in [-1,0,1]:
            v=y+j*.96
            block('Hab | seat cushion',(-32.414,v,H+.469),(.861,.936,.256),B,.093,None,3)
            block('Hab | back cushion',(-32.885,v,H+.785),(.274,.936,.898),B,.104,RY(-.154),3)
            block('Hab | welt',(-32.416,v,H+.485),(.87,.944,.011),'grey',.004)
        for k in [-1,1]:block('Hab | bolster',(-32.472,y+k*1.555,H+.538),(1.125,.223,.696),W,.088,None,3)
    group('SM_Eco_HabKiosk')
    x,y=-30.135,.052
    block('Hab | kiosk base',(x,y,H+.13),(.745,2.469,.26),D,.071,None,2)
    block('Hab | kiosk shroud',(x,y,H+1.126),(.433,2.372,1.931),W,.095,None,3)
    block('Hab | kiosk display',(x-.227,y,H+1.325),(.093,2.174,1.173),K,.044,None,2)
    sheet('Hab | kiosk records',(x-.276,y,H+1.325),(.004,2.082,1.042),'HabKiosk','-X',(0,0,1,.5))
    for k in [-1,1]:
        block('Hab | edge light',(x-.221,y+k*.718,H+2.003),(.01,.509,.023),C,.003)
        for j in range(5):block('Hab | speaker',(x-.22,y+k*.569,H+.381+j*.059),(.012,.912,.029),D,0)
        # Brushed side spine, acoustic vents, leveling feet and service screws.
        block('Hab | kiosk spine',(x,y+k*1.187,H+1.148),(.267,.022,1.621),S,.009)
        block('Hab | acoustic duct',(x,y+k*1.202,H+.743),(.193,.018,.596),D,.008)
        block('Hab | ambient strip',(x,y+k*1.201,H+1.55),(.048,.012,.624),C,0)
        for j in range(12):block('Hab | louver',(x,y+k*1.216,H+.51+j*.042),(.157,.019,.012),T,0,RX(.147))
        for j in [-1,1]:
            cyl('Hab | leveler',(x+j*.247,y+k*.971,H+.041),.078,.082,S,0,seg=16)
            for z in [.306,1.925]:
                u=x+j*.095
                rod('Hab | stud',(u,y+k*1.194,H+z),(u,y+k*1.203,H+z),.018,D,12)
                block('Hab | stud key',(u,y+k*1.204,H+z),(.023,.003,.005),S,0)
        for i in range(7):
            u=y+k*(.178+.126*i)
            rod('Hab | speaker recess',(x-.226,u,H+.639),(x-.241,u,H+.639),.027,K,12)
    block('Hab | focus bar',(x-.228,y,H+2.009),(.064,.421,.112),D,.023)
    rod('Hab | camera rim',(x-.259,y,H+2.012),(x-.277,y,H+2.012),.041,T,20)
    rod('Hab | lens',(x-.277,y,H+2.012),(x-.286,y,H+2.012),.031,V,20)
    group('SM_Eco_Library')
    rng=np.random.default_rng(941)
    for j in range(4):
        h=H+.199+j*.558
        for i in range(4):
            x=-30.39+2*i
            for k in range(10):
                u=x+.135+.117*k;ht=rng.uniform(.327,.438);idx=(j*3+i*2+k)%8
                block('Hab | binder',(u,-4.485,h+ht/2),(.105,.422,ht),[D,'grey',T][k%3],0)
                sheet('Hab | archive spine',(u,-4.271,h+ht/2),(.106,.005,ht),'HabManuals','+Y',(idx/8,0,(idx+1)/8,1))
            for k in range(2):
                block('Hab | sample case',(x+1.589,-4.491,h+.096+k*.209),(.614,.478,.187),['grey',W][k],.018)
                block('Hab | release',(x+1.589,-4.248,h+.096+k*.209),(.167,.011,.044),[T,D][k],0)
        block('Hab | shelf return',(-26.39,-4.172,h-.052),(8.067,.025,.039),T,0)

def pod(num):
    before=set(bpy.data.objects)
    opened=num in (1,3)
    wreck=num==3
    anchor=Vector((X+(-4.8 if num<5 else 4.8),-7.8-3.2*((num-1)%4),H+.18))
    Q=R(0 if num<5 else pi)
    def p(u,v,z):return anchor+Q@Vector((u,v,z))
    def b(name,x,y,z,w,d,h,m=W,bev=.012,rot=None,n=1,cut=False):
        o=block('Pod | '+name,p(x,y,z),(w,d,h),m,bev,Q@rot if rot is not None else Q,n)
        if cut:o['pod_cut']=True
        return o
    def f(name,x,y,z,w,d,h,m,axis,rect=unit,rot=None):
        return sheet('Pod | '+name,p(x,y,z),(w,d,h),m,axis,rect,Q@rot if rot is not None else Q)
    def c(name,x,y,z,r,h,m,seg=16):return cyl('Pod | '+name,p(x,y,z),r,h,m,0,Q,seg)
    def bar(name,a,e,r,m,seg=10):return rod('Pod | '+name,p(*a),p(*e),r,m,seg)
    def disk(name,x,y,z,w,d,h,r,m,rot=None):
        return rounded('Pod | '+name,p(x,y,z),(w,d,h),r,m,Q@rot if rot is not None else Q)
    group('SM_Eco_Pod%02d'%num if opened else 'SM_Eco_PodShell')
    rect=((num-1)%2*.5,((num-1)//2)*.25,(num-1)%2*.5+.5,((num-1)//2)*.25+.25)
    b('sled',2.4,0,-.1,4.706,3.117,.16,D,.05,n=2)
    b('sole',2.4,0,-.009,4.706,3.168,.041,'grey',.016)
    b('dorsal panel',2.397,0,2.542,4.73,3.178,.141,W,.064,n=3,cut=True)
    b('dorsal seal',2.398,0,2.619,3.837,2.443,.013,T,.004,cut=True)
    b('access plate',2.398,0,2.629,3.76,2.381,.008,W,0,cut=True)
    f('top mark',1.225,0,2.637,1.196,.598,.006,'PodNumbers','+Z',rect,R(-pi/2))['pod_cut']=True
    for j in range(7):b('vent',3.45+.051*j,0,2.637,.026,1.862,.006,D,0,cut=True)
    if not opened:
        b('monocoque',2.471,0,1.24,4.573,3.187,2.51,W,.174,n=4)
    else:
        b('end wall',4.697,0,1.251,.124,3.176,2.492,W,.052,n=2)
        b('back liner',2.447,1.532,1.24,4.386,.118,2.506,W,.048,n=2)
        b('front liner',2.447,-1.532,1.317,4.386,.118,2.342,W,.048,n=2,cut=True)
        b('sill',2.447,-1.532,.071,4.386,.118,.156,W,.032)
        b('aluminium cut',2.447,-1.532,.151,4.386,.091,.016,T,0)
        b('ceiling strip',2.45,0,2.443,3.925,.104,.049,L,.014,cut=True)
        for j in range(4):b('deck seam',.414+j*1.129,0,.013,.008,2.915,.003,D,0)
        for j in [-1,1]:b('edge marker',2.449,j*1.403,.015,4.353,.018,.005,T,0)
        b('service chase',.325,.754,1.138,.133,1.516,2.281,W,.036,n=2)
        b('internal jamb',.325,-1.464,1.138,.133,.169,2.281,W)
    b('lintel',.184,0,2.36,.323,3.157,.317,W,.082,n=3)
    f('side mark',.018,-.55,2.352,.006,.607,.302,'PodNumbers','-X',rect)
    b('threshold',.18,-.69,.024,.337,1.414,.047,S)
    for j in [-1,1]:
        b('jamb',.185,.738+j*.73,1.103,.292,.098,2.213,W)
    b('lower gasket',.174,-1.461,1.103,.296,.189,2.213,D)
    for z in [.091,2.143]:
        b('door rail',.165,0,z,.154,2.948,.067,D)
        b('track',.078,0,z,.018,2.876,.025,S,0)
    b('lock insert',.102,1.026,1.273,.212,.803,1.742,W,.063,n=2)
    b('status',-.006,.942,1.523,.035,.21,.231,K)
    b('lamp',-.025,.942,1.575,.011,.146,.057,(A if wreck else C) if opened else 'red',0)
    for j in range(8):b('return',-.005,1.012,.598+j*.041,.023,.389,.018,D,0)
    if opened:
        name='SM_Eco_Pod%02dDoor'%num
        group(name)
    shift=-.281 if wreck else .653 if opened else -.693
    hinge=p(.144,shift,1.115)
    if opened:pivot(name,tuple(hinge))
    turn=Q@(R(.126)@RX(-.048) if wreck else R(0))
    def dp(x,y,z):return hinge+turn@Vector((x,y,z))
    def door(name,x,y,z,w,h,t,r,m):
        return rounded('Hatch | '+name,dp(x,y,z),(h,w,t),r,m,turn@RY(pi/2))
    door('seal',0,0,0,1.389,2.034,.102,.103,D)
    door('slab',-.032,0,0,1.311,1.971,.092,.097,W)
    door('liner',.042,0,0,1.309,1.968,.045,.095,W)
    for side in ([-1,1] if opened else [-1]):
        door('window seal',side*.084,0,.468,.869,.49,.041,.081,K)
        door('observation',side*.108,0,.468,.779,.391,.017,.065,V)
        door('sill',side*.12,0,.272,.684,.029,.014,.009,T)
    side=1 if wreck else -1
    if wreck:
        sheet('Hatch | impact',dp(.068,-.057,-.336),(.003,1.038,1.067),'POD03_Damage','+X',unit,turn)
    def wheel(a,r=.219):
        kink=max(0,cos(a-2.9))**4 if wreck else 0.
        return dp(side*(.172+.153*kink),-.057+(r-.084*kink)*cos(a),-.336+r*sin(a))
    pipe('Hatch | handwheel',[wheel(a) for a in np.linspace(0,tau,24,endpoint=False)],.023,T,True,8)
    for j in range(3):rod('Hatch | spoke',dp(side*.166,-.057,-.336),wheel(j*tau/3),.019,D,10)
    for x1,x2,r,m in [(.072,.155,.083,S),(.155,.19,.059,O)]:
        rod('Hatch | lock',dp(side*x1,-.057,-.336),dp(side*x2,-.057,-.336),r,m,16)
    if wreck:
        group('SM_Eco_SnappedBolt')
        pivot('SM_Eco_SnappedBolt',tuple(dp(.141,-.473,-.336)))
        for i in range(2):
            a=dp(.13,-.47,-.346);e=dp(.174,-.697,-.41)
            rod('Hatch | shear' if not i else 'Hatch | socket',a,e,.046,D,16) if i==0 else rod('Hatch | socket',a,dp(.135,-.363,-.334),.061,T,16)
        for j in range(3):
            t=.33+j*.089
            rod('Hatch | thread',a.lerp(e,t),a.lerp(e,t+.036),.049,S,14)
        for j in range(4):
            v=j*tau/4
            rod('Hatch | sheared spline',e+turn@Vector((.026*cos(v),.013,.026*sin(v))),e+turn@Vector((.031*cos(v),-.013-.004*j,.031*sin(v))),.012,S,7)
        rod('Hatch | severed',p(.415,-1.187,.061),p(.618,-1.113,.061),.046,S,12)
        rod('Hatch | collar',p(.417,-1.187,.061),p(.454,-1.173,.061),.057,D,12)
    if opened:
        group('SM_Eco_Pod%02d'%num)
        # Twin berth stack with restrained blankets, folded hems and a recessed control panel.
        b('plinth',1.387,.917,.164,1.971,1.067,.301,D)
        for j in range(3):
            x=.751+.634*j
            b('drawer',x,.349,.168,.607,.134,.265,W,.022)
            b('pull',x,.277,.225,.231,.017,.041,D,.005)
        for k in [0,1]:
            z=.324+k*1.01
            b('slab',1.397,.91,z,2.034,1.114,.086,W,.033)
            b('berth lining',1.373,1.437,z+.501,1.901,.047,.838,D)
            b('linen',1.392,.913,z+.126,1.92,.976,.17,U,.071,n=3)
            b('quilt',1.116,.88,z+.214,1.393,.985,.148,B,.061,n=3)
            b('hem',1.817,.88,z+.244,.154,.986,.108,U,.049,n=2)
            b('restraint',.839,.88,z+.294,.069,.992,.019,D,.006)
            b('buckle',.839,.446,z+.317,.089,.063,.028,T)
            b('pillow',2.127,.881,z+.293,.423,.676,.157,U,.067,RY(-.126),3)
            b('guard',1.171,.397,z+.118,1.502,.11,.232,W,.038,n=2)
            b('light',1.197,1.404,z+.727,.804,.026,.045,L,.003)
            b('bedside panel',2.035,1.402,z+.621,.309,.032,.196,K)
            f('alarm',2.035,1.383,z+.621,.261,.004,.132,'HabKiosk','-Y',(k*.5,.75,(k+1)*.5,1))
        b('berth wall',2.43,.898,1.24,.078,1.137,2.449,W,.028)
        b('cap',1.416,.913,2.4,2.037,1.137,.109,W,.026)
        # Fold-down consoles and pedestal chairs. Tip one chair into the aisle.
        for k in range(2):
            x=2.772+k*.615
            b('folding desk',x,1.181,.745,.596,.585,.063,W,.024)
            for i in [-1,1]:bar('stay',(x+i*.28,1.435,1.167),(x+i*.28,.923,.751),.009,S)
            b('panel',x,1.384,1.035,.563,.108,.343,D,.034,n=2)
            f('archive',x,1.326,1.035,.508,.007,.261,'HabKiosk','-Y',(k*.5,.5,(k+1)*.5,.75))
            b('input tray',x-.02,1.036,.788,.398,.16,.019,D)
            f('keycaps',x-.02,1.036,.799,.378,.144,.003,'PodKeys','+Z')
            b('mouse',x+.231,1.055,.8,.058,.094,.043,'grey',.019,n=2)
            b('locker',x,1.244,2.037,.608,.446,.706,D)
            b('locker face',x,1.017,2.037,.589,.064,.668,W,.025,n=2)
            b('recess',x,.978,1.778,.216,.018,.034,D,.003)
            b('lamp',x,1.228,1.672,.473,.108,.031,L)
            old=set(eco.current.objects)
            cy=.669
            c('post',x,cy,.247,.043,.387,D)
            for j in range(5):
                a=tau*j/5
                u=x+cos(a)*.224;v=cy+sin(a)*.224
                bar('spider',(x,cy,.118),(u,v,.084),.018,S,8)
                c('caster',u,v,.051,.033,.071,K,10)
            b('chair pan',x,cy,.454,.456,.425,.087,W,.034,n=2)
            b('chair cushion',x,cy,.501,.409,.381,.051,B,.021,n=2)
            b('support',x,cy-.224,.611,.075,.044,.336,S)
            b('backrest',x,cy-.217,.75,.43,.095,.311,W,.036,RX(.085),2)
            if wreck and k==0:
                root=p(x,cy,0)
                tilt=R(-.47)@RX(pi/2)
                for ob in set(eco.current.objects)-old:
                    ob.location=p(x+.103,.234,.289)+tilt@(ob.location-root)
                    ob.rotation_euler=(tilt@ob.rotation_euler.to_matrix()).to_euler()
        b('book ledge',2.78,1.335,1.298,.594,.239,.032,S)
        for k in range(7):
            x=2.556+k*.073
            b('manual',x,1.347,1.457,.066,.189,.281,'grey',0)
            f('spine',x,1.249,1.457,.066,.009,.281,'HabManuals','-Y',(k/8,0,(k+1)/8,1))
        b('suit case',2.243,-1.166,.217,.621,.514,.396,W,.051,n=2)
        b('case seal',2.243,-1.166,.316,.631,.521,.039,D)
        b('grip',2.243,-1.166,.444,.25,.052,.054,S)
        for j in range(3):
            x=2.716+j*.141
            c('water',x,-1.219,.159,.057,.277,'grey')
            c('foil',x,-1.219,.176,.059,.101,'blue')
            c('stopper',x,-1.219,.316,.039,.039,T)
            b('ration',3.334,-1.226,.057+j*.082,.341,.304,.074,T)
            b('seal',3.334,-1.226,.057+j*.082,.035,.31,.077,O,0)

        # Recessed sliding bath screen. The pocket remains open on the aisle side.
        for z in [.046,2.305]:
            b('bath rail',3.755,0,z,.092,2.943,.069,D)
            b('runner',3.702,0,z,.018,2.855,.023,T,0)
        b('lintel',3.755,0,2.407,.114,2.928,.132,W)
        for y in [.606,1.391]:
            b('screen gasket',3.746,y,1.172,.042,.054,2.216,S)
        pane=disk('frosted slider',3.75,.998,1.178,2.18,.752,.027,.086,'PodFrost',RY(pi/2))
        # Horizontal direction of the door texture follows its local Y, height is -X.
        for v in pane.data.vertices:v.co=Vector((v.co.y,-v.co.x,v.co.z))
        pane.rotation_euler=(Q@R(-pi/2)@RX(pi/2)).to_euler()
        pane.data.update()
        face(pane,'+Z')
        b('pull',3.684,.655,1.122,.051,.039,.327,T)
        b('cistern',4.161,1.34,.527,.795,.217,1.006,W,.064,n=2)
        b('flush plate',4.161,1.224,.829,.175,.021,.088,S)
        c('pedestal',4.16,1.013,.174,.136,.313,W,20)
        shape=[]
        for r,z in [(.121,.161),(.174,.221),(.202,.342),(.203,.408),(.167,.418),(.119,.322),(.088,.296)]:
            shape.append([p(4.161+r*cos(t),.979+1.289*r*sin(t),z) for t in np.linspace(0,tau,20,endpoint=False)])
        sweep('Pod | vacuum bowl',shape,W,False,0)
        disk('lid',4.16,.979,.448,.415,.551,.053,.171,W)
        bar('paper axle',(4.451,.861,.736),(4.451,1.071,.736),.031,T)
        bar('roll',(4.451,.888,.736),(4.451,1.037,.736),.076,U,16)
        b('paper',4.378,.966,.648,.009,.143,.189,U,0)
        b('vanity',4.446,.223,.425,.334,.637,.803,W,.032)
        disk('basin',4.381,.223,.84,.466,.602,.114,.097,S)
        disk('sink',4.359,.223,.896,.332,.486,.016,.073,D)
        c('drain',4.363,.222,.906,.036,.005,S)
        pipe('Pod | mixer',[p(*q) for q in [(4.57,.223,.89),(4.57,.223,1.067),(4.545,.223,1.112),(4.402,.223,1.112),(4.402,.223,1.083)]],.019,S,seg=10)
        b('mirror locker',4.558,.219,1.59,.139,.654,.916,D,.039,n=2)
        b('diffuser',4.479,.219,1.59,.023,.611,.878,L)
        b('mirror',4.464,.219,1.59,.011,.552,.806,S)
        b('wet tray',4.187,-.887,.063,.827,1.097,.091,W,.038)
        b('drain well',4.187,-.887,.111,.669,.822,.014,D,0)
        for i in range(13):b('grate',4.187,-1.264+i*.063,.121,.652,.031,.009,S,0)
        b('wet partition',4.185,-.309,1.132,.814,.023,2.125,G,0)
        for y in [-.309,-1.388]:
            bar('mullion',(3.799,y,.067),(3.799,y,2.192),.02,S)
        b('shower door',3.812,-1.033,1.123,.023,.662,2.084,G,0)
        b('shower handle',3.774,-.732,1.021,.041,.038,.313,T)
        bar('riser',(4.563,-.831,.65),(4.563,-.831,2.163),.017,S)
        bar('arm',(4.563,-.831,2.162),(4.224,-.831,2.162),.021,S)
        c('shower',4.224,-.831,2.127,.141,.044,S,20)
        c('spray',4.224,-.831,2.101,.121,.008,D,20)
        bar('valves',(4.518,-.987,.979),(4.518,-.659,.979),.044,T)
        pipe('Pod | hose',[p(4.492,-.825+.18*cos(a),.984+.551*sin(a)+.337*(1-cos(a))) for a in np.linspace(0,-pi,17)],.009,D,seg=7)
        bar('shower wand',(4.492,-1.005,1.647),(4.418,-1.005,1.824),.025,S)
        bar('shower jet',(4.418,-1.005,1.824),(4.375,-1.005,1.791),.051,T,16)
        if wreck:
            group('SM_Eco_Pod03Spill')
            # Continues down the sill onto the external deck, each patch has a dedicated crop.
            f('wipe',.843,-.966,.019,1.05,.829,.002,'WipedBloodDecal','+Z',(.49,0,1,1))
            f('wipe',.168,-.966,.051,.314,.829,.002,'WipedBloodDecal','+Z',(.37,0,.49,1))
            f('wipe',-.416,-.966,-.173,.827,.829,.002,'WipedBloodDecal','+Z',(0,0,.37,1))
            group('SM_Eco_Pod03Tablet')
            pivot('SM_Eco_Pod03Tablet',tuple(p(.829,-.787,.014)))
            turn=R(-.471)
            b('tablet',.829,-.787,.039,.331,.214,.04,D,.016,turn,2)
            b('display',.829,-.787,.062,.297,.176,.008,V,.003,turn)
            for j in [-1,1]:
                for k in [-1,1]:
                    q=turn@Vector((.153*j,.096*k,0))
                    c('captive screw',.829+q.x,-.787+q.y,.059,.004,.003,T,10)
                    b('bumper',.829+q.x,-.787+q.y,.037,.031,.029,.044,K,.008,turn)
                q=turn@Vector((.166,.044*j,0))
                b('volume rocker',.829+q.x,-.787+q.y,.041,.006,.044,.013,S,.002,turn)
            q=turn@Vector((0,.096,0))
            c('camera housing',.829+q.x,-.787+q.y,.061,.008,.004,S,16)
            c('lens',.829+q.x,-.787+q.y,.064,.005,.003,K,16)
            for j in range(5):
                q=turn@Vector(((j-2)*.012,-.096,0))
                c('microphone',.829+q.x,-.787+q.y,.061,.003,.003,K,8)
            group('SM_Eco_Pod03Clipboard')
            pivot('SM_Eco_Pod03Clipboard',tuple(p(1.223,-1.021,.014)))
            turn=R(.292)
            b('clipboard',1.223,-1.021,.031,.216,.318,.027,T,.009,turn,2)
            b('sheet',1.223,-1.021,.049,.191,.296,.01,U,0,turn)
            for j in range(14):
                q=turn@Vector((0,.103-j*.016,0))
                b('notes',1.223+q.x,-1.021+q.y,.055,.144-.016*(j%4),.002,.001,D,0,turn)
            for j in [-1,1]:
                q=turn@Vector((.027*j,.135,0))
                c('hinge pins',1.223+q.x,-1.021+q.y,.081,.006,.006,D,10)
            b('clasp',1.185,-.892,.069,.084,.019,.026,S,.006,turn)
    for ob in set(bpy.data.objects)-before:ob['pod']=num

def build():
    for mat in ['PodNumbers','HabManuals','WiringBlueprint','PodKeys']:skin(mat)
    for mat in ['WipedBloodDecal','POD03_Damage']:skin(mat,decal=True)
    skin('HabKiosk',emit=1.27)
    skin('HabService',emit=.75)
    skin('PodFrost',alpha=.44)
    remove=[]
    for o in bpy.data.objects:
        col=o.users_collection[0].name if o.users_collection else ''
        if (col=='SM_Eco_PodShell' or
            col=='SM_Eco_DiningTable' and not o.name.startswith('Hab | pedestal') or
            col=='SM_Eco_GalleyWall' and o.name.startswith('Hab | cold') or
            col=='SM_Eco_HabShell' and o.name.startswith('Hab | ceramic crown') or
            col=='SM_Eco_Library' and o.name.startswith('Hab | folios')):
            remove.append(o)
    if remove:bpy.data.batch_remove(ids=remove)
    dining()
    for num in range(1,9):pod(num)
    return dict(door_header_ENU_m=H+3,opened=[1,3],locked=[2,4,5,6,7,8],cutaway='pod=1 or 3 and !pod_cut',
                pod_centres=[[-28.9,-7.8],[-28.9,-14.2]],blueprint=[-26,.403,H+.907],seats=6,
                library=dict(tiers=4,manuals=160,sample_cases=32),bunks_per_open_pod=2,workplaces_per_open_pod=2)

