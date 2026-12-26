"""Pressure envelope, fitted portals, lift installation and control stations in ENU metres."""
from eco import *
import eco, random
DATUM=0.0
RISE=1.30

def ground(x,y):
    return eco.ground(x,y)-DATUM


def part(s): group("SM_Eco_"+s)

def sweep(name,rows,m,bev=0,loop=False):
    # Connected ring sections, correspondence preserved all along the loft.
    k=len(rows[0]); n=len(rows)
    v=[p for row in rows for p in row]
    f=[]
    for i in range(n if loop else n-1):
        h=(i+1)%n
        for j in range(k):
            q=(j+1)%k
            f.append((i*k+j,i*k+q,h*k+q,h*k+j))
    if not loop:
        f.extend([tuple(reversed(range(k))),tuple(range(k*(n-1),n*k))])
    obj=mesh(name,v,f,m,True,bev)
    obj['segments']=n if loop else n-1
    return obj

def steps(a,b,n): return [a+(b-a)*i/n for i in range(n+1)]
def basis(a):
    return Vector((cos(a),sin(a),0)),Vector((-sin(a),cos(a),0))
def polar(a,r,z=0,t=0):
    d,u=basis(a)
    return r*d+t*u+Vector((0,0,z))
def band(name,z,ri,ro,h,m,bev=.01,start=0,end=tau):
    return ring(name,(0,0,z),ri,ro,h,m,bev,128,start,end)
def orbit(name,profile,m,bev=0):
    return sweep(name,[[polar(a,r,z) for r,z in profile] for a in steps(0,tau,160)[:-1]],m,bev,True)

# Portal angles and physical widths are shared by the glazed drum and spandrels.
DOORS=[(0,2.1),(pi,2.1),(3*pi/2,2.75)]
R=11.83
def foliage(start,end):
    # Blades have folded sections and closed roots. Pack by cultivar, not by leaf.
    rng=random.Random(round(start*2717))
    batches=[([],[]) for i in range(3)]
    for i,a in enumerate(steps(start+.031,end-.031,max(1,round(20*(end-start))))):
        origin=polar(a,rng.uniform(10.59,10.78),.745)
        for j in range(12):
            vv,ff=batches[rng.randrange(3)]
            idx=len(vv)
            u,v=basis(rng.uniform(-.16,.16)+j*2.4)
            height=rng.uniform(.36,.94)*(.83 if i%5 else 1.37)
            reach=rng.uniform(.16,.37)
            for k,(t,w) in enumerate([(0,.025),(.33,.073),(.7,.068),(1,.005)]):
                p=origin+u*reach*t**1.35+Vector((0,0,height*t*(1.5-.58*t)))
                vv.extend((p-v*w,p+u*w*.36,p+v*w,p-u*w*.19))
                n=idx+k*4
                if k:
                    for l in range(4):
                        b=(l+1)%4
                        ff.append((n+l-4,n+b-4,n+b,n+l))
            ff.extend([(idx+3,idx+2,idx+1,idx),(n,n+1,n+2,n+3)])
    for j,(vv,ff) in enumerate(batches):
        mesh('Agave',vv,ff,matl('leaf'+str(j),[(.067,.166,.052),(.13,.255,.065),(.042,.105,.064)][j],0,.68))

def dome():
    part('Skirt')
    orbit('Footing',[(10.98,-1.18),(12.21,-1.18),(12.21,-.67),(11.98,-.22),(11.98,-.025),(10.98,-.025)],'concrete',.025)
    band('SealSeat',-.15,10.98,12.03,.20,'dark',.02)
    band('DrumFloor',-.044,11,11.98,.064,'floor',.008)
    # Gaps are through-open down to the walking surface.
    for i,(a,w) in enumerate(DOORS):
        b,t=DOORS[(i+1)%3]
        l=a+asin(w/R); h=b+(tau if i==2 else 0)-asin(t/R)
        def skin(name,z,ri,ro,height,m,bev=.01):
            return band(name,z,ri,ro,height,m,bev,l,h)
        skin('DrumSkin',.46,11.12,11.88,.92,'white',.036)
        skin('DrumSill',.915,11.06,11.94,.14,'titan',.016)
        skin('PressureSkirt',1.46,11.71,11.76,1.1,'glass',.005)
        skin('DrumBelt',2.07,11.0,11.98,.35,'white',.045)
        skin('BeltInlay',1.98,10.98,11.03,.062,'light')
        skin('OuterBelt',2.18,11.90,12,.052,'dark')
        skin('DrumGasket',.14,11.78,11.94,.115,'steel')
        part('DomeGlass')
        # Single continuous latitude strip sandwiched between belt and dome.
        sweep('LowerPressure',[[polar(y,rx*cos(x),2.2+rz*sin(x))
            for x,rx,rz in [(0,R,11.18),(.19,R,11.18),(.19,R-.04,11.14),(0,R-.04,11.14)]]
            for y in steps(l,h,80)],'glass')
        part('Skirt')
        start,end=l+.05,h-.05
        if i==1:end=radians(203)
        if i==2:start=max(start,radians(297))
        for z,ri,ro,height,m in [(.235,10.27,11.14,.48,'white'),(.48,10.24,11.17,.092,'titan'),
                                (.538,10.34,11.035,.052,'dark'),(.111,10.24,10.29,.06,'light'),
                                (.67,10.24,10.35,.291,'white'),(.80,10.231,10.36,.055,'titan'),
                                (.648,10.99,11.13,.266,'white'),(.221,10.259,10.292,.042,'steel')]:
            band('HydroponicRecess',z,ri,ro,height,m,.012,start,end)
        band('RootMedia',.655,10.35,11,.225,matl('soil',(.053,.026,.012),0,.96),.007,start,end)
        for a0 in (start,end):
            box('PorcelainEnd',polar(a0,10.685,.649),(.864,.055,.317),'white',.017,(0,0,a0))
        foliage(start,end)
        for a in steps(start,end,max(1,round((end-start)*3.2))):
            box('ReservoirDivider',polar(a,10.677,.657),(.88,.068,.281),'titan',.011,(0,0,a))
            box('IrrigationClamp',polar(a,10.285,.562),(.155,.153,.541),'steel',.018,(0,0,a))
            box('LockTab',polar(a,10.20,.673),(.029,.069,.18),'orange',.008,(0,0,a))
    part('DomeGlass')
    lat=acos(2.17/R)
    profile=[(R*cos(x),2.2+11.18*sin(x)) for x in steps(.19,lat,40)]
    orbit('DomePressure',profile+[(r-.038,z-.035) for r,z in reversed(profile)],'glass')
    part('DomeRib')
    for j in range(32):
        a=j*tau/32
        heavy=j%4==2
        width=.40 if heavy else .108
        blocked=any(abs(atan2(sin(a-b),cos(a-b)))<asin((w+.18)/R) for b,w in DOORS)
        def meridian(name,w,inner,outer,m,bev):
            rows=[]
            for u in steps(.19 if blocked else 0,lat,48):
                rows.append([polar(a,(R+s)*cos(u),2.2+(11.18+s)*sin(u),t)
                             for s,t in [(inner,-w),(inner,w),(outer,w),(outer,-w)]])
            sweep(name,rows,m,bev)
        meridian('Meridian',width*.5,-.205 if heavy else -.084,.146 if heavy else .07,'white' if heavy else 'titan',.026 if heavy else .012)
        if heavy:
            meridian('MeridianInset',.031,-.215,-.19,'light',.005)
        if not blocked:
            box('Transom',polar(a,11.73,1.42),(.20,.135,1.03),'titan',.018,(0,0,a))
            if heavy:
                box('Buttress',polar(a,11.91,.99),(.54,.54,2.45),'white',.08,(0,0,a))
                beam('FlaredBase',polar(a,11.94,.8),polar(a,12.66,(ground(*polar(a,12.66)[:2]) or -.62)-.04),.55,.44,'white',.05)
    for u in (.19,.47,.75,1.03,1.255):
        r=R*cos(u); z=2.2+11.18*sin(u)
        band('Latitude',z,r-.105,r+.083,.17 if u==.19 else .112,'titan',.015)
    band('SkylightCrown',13.19,2.05,2.81,.32,'white',.052)
    band('SkylightGasket',13.37,2,2.32,.075,'titan',.012)
    cyl('OculusLens',(0,0,13.435),2.07,.13,'glass',.05,None,128)

def arch(w,h,r):
    # A single rounded top profile. Each semicorner is sampled in 24 steps.
    return [(-w,0)]+[(-w+r+r*cos(a),h-r+r*sin(a)) for a in steps(pi,pi/2,24)]+[
        (w-r+r*cos(a),h-r+r*sin(a)) for a in steps(pi/2,0,24)]+[(w,0)]
def arch_shell(name,fn,a,b,d1,d2,m,bev=0,n=1):
    rows=[]
    for x in steps(a,b,n):
        rows.append([fn(x,y,z) for y,z in arch(*d1)+list(reversed(arch(*d2)))])
    # Loft along the arch for constant section caps with no concave n-gons at bends.
    if n==1:
        k=len(rows[0])//2
        rows=[[rows[0][i],rows[1][i],rows[1][-i-1],rows[0][-i-1]] for i in range(k)]
    return sweep(name,rows,m,bev)

def portal(a,w,shape):
    part('Skirt')
    def fn(x,y,z):return polar(a,x,z,y)
    # Transition arch to near-square opening beneath lower glass.
    arch_shell('HubCollar',fn,11.08,12.01,(w+.18,4.34,.27),shape,'white',.024)
    arch_shell('DoorLiner',fn,11.01,11.11,shape,(shape[0]-.064,shape[1]-.064,shape[2]-.064),'titan',.009)
    for s in (-1,1):
        box('Jamb',fn(11.52,s*(w+.045),1.118),(1.04,.33,2.236),'white',.028,(0,0,a))
    # Spandrel between flat header and tangent of the round drum.
    sweep('CrownFlashing',[[fn(x,y,z) for x,z in [(11.08,4.29),(11.9,4.29),(11.9,4.41),(11.08,4.41)]]
              for y in [-w-.2,w+.2]],'titan',.018)

def galleries():
    for side,(a,w) in enumerate(DOORS[:2]):
        portal(a,w,(1.925,3.86,1.75))
        part('Arcade')
        sign=-1 if side else 1
        def p(t,y,z):
            return Vector((sign*(12+t),y,z+RISE*max(0,t)/7.5))
        ts=steps(0,7.5,8)
        arch_shell('ArcadePressure',p,.11,7.39,(2,3.93,1.82),(1.976,3.906,1.796),'glass')
        for t0,t1 in [(0,.31),(1.77,1.98),(3.645,3.855),(5.52,5.73),(7.19,7.5)]:
            c=(t0+t1)/2
            arch_shell('ArcadeRib',p,t0,t1,(2.094,3.994,1.914),(1.885,3.785,1.705),'white',.022)
            arch_shell('ArchGasket',p,c-.052,c+.052,(1.89,3.79,1.71),(1.86,3.76,1.68),'titan',.008)
            arch_shell('PressureSeal',p,c-.031,c+.031,(2.1,4,1.92),(2.076,3.976,1.896),'steel',.007)
        for s in (-1,1):
            for z,r,m in [(1.9,.048,'titan'),(.23,.105,'dark'),(.34,.036,'light')]:
                pipe('ArcadeStringer',[p(t,s*1.955,z) for t in ts],r,m,False,32)
            sweep('StringDeck',[[p(t,s*y,z) for y,z in [(1.99,-.39),(2.094,-.39),(2.094,-.499),(1.99,-.499)]] for t in (0,7.5)],'white',.009)
            for t in (1.875,3.75,5.625):
                x=sign*(12+t)
                base=ground(x,s*2.47)
                beam('GalleryStrut',p(t,s*2.05,-.232),(x,s*2.47,base+.085),.238,.212,'white',.022)
                box('GalleryFoot',(x,s*2.47,base+.027),(.51,.53,.179),'concrete',.034)
        part('ArcadeDeck')
        outline=[(-2.095,-.31),(2.095,-.31),(2.095,0),(-2.095,0)]
        sweep('Deck',[[p(t,x,z) for x,z in outline] for t in [-1]+ts],'floor',.015)
        for s in (-1,1):
            sweep('ArcadeTrim',[[p(t,x*s,z) for x,z in [(1.934,0),(2.1,0),(2.1,-.39),(1.934,-.39)]] for t in ts],'dark',.012)
        part('FittedPlinth')
        rows=[]
        for t in steps(-.4,7.5,52):
            left,right=p(t,-2.04,-.29),p(t,2.04,-.29)
            row=[left,right]
            for q in (right.copy(),left.copy()):
                q.z=min(q.z-.09,ground(q.x,q.y)-.12)
                row.append(q)
            rows.append(row)
        sweep('PressureTunnelBase',rows,'concrete',.015)

def lock():
    portal(1.5*pi,2.75,(2.4,3.90,.78))
    part('Airlock')
    def p(t,x,z): return (x,-t,z)
    # Two pressure shells, double hull, insulated bulkhead end plates.
    box('LockSlab',(0,-15.52,-.174),(5.41,8.96,.328),'floor',.014)
    box('LockCurb',(0,-15.93,-.394),(5.50,8.14,.18),'dark',.025)
    rows=[]
    for t in steps(12,19.99,18):
        rows.append([(-2.63,-t,-.465),(2.63,-t,-.465),
                     (2.63,-t,min(-.55,ground(2.63,-t)-.09)),(-2.63,-t,min(-.55,ground(-2.63,-t)-.09))])
    sweep('LockFoundation',rows,'concrete',.014)
    for t in (12,16):
        arch_shell('AirlockCasing',p,t,t+4,(2.645,4.105,.985),(2.41,3.87,.75),'white',.026)
        for s in (-1,1):
            box('LockOuterPanel',p(t+2,s*2.653,1.62),(.062,3.16,2.08),'titan',.024)
            box('LockOuterPanel',p(t+2,s*2.666,1.62),(.084,3.045,1.96),'white',.035)
            box('LockMonitor',p(t+2,s*2.704,1.85),(.09,1.87,.72),'dark',.04)
            for j in range(5):
                box('RadiatorBlade',p(t+2,s*2.76,1.62+.113*j),(.05,1.67,.051),'steel',.016)
            box('LockSkirting',p(t+2,s*2.63,.18),(.082,3.8,.24),'dark',.018)
            box('LockGuide',p(t+2,s*2.399,.22),(.038,3.15,.076),'light',.009)
            box('LockRoofSeam',p(t+2,s*1.44,4.11),(.08,3.76,.045),'titan',.01)
    for t in (12.14,16,19.84):
        arch_shell('LockRib',p,t-.14,t+.14,(2.75,4.2,1.09),(2.39,3.84,.73),'titan',.018)
        arch_shell('LockBuff',p,t-.094,t+.094,(2.765,4.216,1.105),(2.74,4.188,1.08),'white',.01)
        if t==16:
            arch_shell('StageGate',p,15.81,16.19,(2.41,3.87,.75),(2,3.46,.47),'dark',.026)
        for s in (-1,1):
            q=(3.15*s,-t,ground(3.15*s,-t)-.03)
            beam('LockStrut',p(t,2.50*s,.55),q,.29,.39,'white',.036)
    for t in (12.15,19.74):
        arch_shell('GateLintel',p,t-.23,t+.22,(2.45,3.91,.79),(1.44,3.29,.39),'white',.045)
        arch_shell('GateSeal',p,t-.25,t+.25,(1.49,3.34,.44),(1.26,3.11,.21),'dark',.022)
        arch_shell('GateAlert',p,t+.21,t+.26,(1.65,3.50,.51),(1.46,3.31,.32),'orange',.019)
        arch_shell('GateLight',p,t+.27,t+.285,(1.45,3.30,.32),(1.407,3.257,.277),'light',.006)
        box('AccessReader',p(t+.25,1.97,1.35),(.32,.11,.76),'steel',.024)
        box('Status',p(t+.327,1.97,1.38),(.19,.048,.26),'cyan',.01)
        box('LockHead',p(t+.23,0,3.67),(1.65,.089,.28),'dark',.028)
        label('GateID','M3   /   AIRLOCK',p(t+.28,0,3.66),.17,'light')
        for s in (-1,1):
            part('AirlockLeaf')
            x=s*.65
            box('AirlockSlide',p(t,x,1.60),(1.30,.2,3.20),'steel',.046)
            box('AirlockFacing',p(t+.09,x,1.60),(1.21,.13,3.13),'white',.063)
            box('LockWindowSeat',p(t+.164,x,1.90),(.62,.061,.9),'black',.03)
            box('LockWindow',p(t+.191,x,1.90),(.52,.052,.78),'pv',.025)
            box('SealRail',p(t+.14,s*.032,1.52),(.064,.068,3.04),'dark',.012)
            box('RescueLatch',p(t+.18,s*.26,1.18),(.085,.08,.33),'orange',.016)
            part('Airlock')
    part('EntryApron')
    rows=[]
    for t in steps(20,22.35,18):
        q=(t-20)/2.35
        row=[]
        for x in (-1.92,1.92):
            z=(ground(x,-22.35)-.014)*q
            row.append((x,-t,z))
        for x in (1.92,-1.92):
            row.append((x,-t,min(row[0][2]-.12,ground(x,-t)-.08)))
        rows.append(row)
    sweep('Ramp',rows,'steel',.021)
    for s in (-1,1):
        z=ground(s*1.82,-22.35)
        beam('RampStripe',p(20,1.82*s,.025),p(22.35,1.82*s,z+.015),.07,.07,'orange',.014)
    for t in steps(20.19,22.17,10):
        q=(t-20)/2.35
        beam('AntiSlip',p(t,-1.66,q*ground(-1.92,-22.35)+.009),p(t,1.66,q*ground(1.92,-22.35)+.009),.055,.018,'dark',.005)

def deck():
    part('RingDeck')
    band('RingSlab',-.189,5,11,.362,matl('pearl_grip',(.43,.456,.471),.29,.54),.008)
    for r in (5.3,5.5,7.12,9.18,10.1):
        band('ExpansionJoint',-.006,r,r+.035,.006,'dark',.002)
    for a in steps(0,tau,24)[:-1]:
        box('RadialJoint',polar(a,7.76,-.006),(4.89,.033,.008),'dark',.002,(0,0,a))
    for r,w,m in [(5.19,.057,'dark'),(5.267,.018,'orange'),(5.61,.037,'titan'),
                  (7.22,.018,'steel'),(9.107,.032,'titan'),(9.22,.081,'dark'),(9.332,.037,'titan')]:
        band('Inlay',-.005,r,r+w,.007,m,.002)
    for a in steps(pi/24,2*pi+pi/24,12)[:-1]:
        box('DrainSlot',polar(a,9.732,-.002),(.239,.997,.015),'steel',.006,(0,0,a))
        box('Drain',polar(a,9.732,.004),(.161,.911,.012),'dark',.005,(0,0,a))
        for side in (-1,1):
            box('LockPin',polar(a,5.43,.001,side*.243),(.113,.113,.018),'titan',.007,(0,0,a))
        box('Index',polar(a,5.43,.001),(.073,.194,.018),'orange',.006,(0,0,a))
    part('PitSkirt')
    # SM_Mars has a 4.439 m minimum sampled cut radius. Wall clears it at 4.39.
    orbit('PitCollar',[(4.19,-.5),(4.39,-.5),(5.03,-.28),(5.03,-.185),(4.31,-.185),(4.19,-.29)],'white',.017)
    band('Coping',-.094,4.26,5.009,.17,'white',.011,1.5*pi+.509,3.5*pi-.509)
    band('Throat',-.335,4.151,4.201,.07,'titan',.009)
    for j in range(6):
        top=-.5-2.3*j
        band('Lining',top-1.15,4.22,4.39,2.3,'concrete',.009)
        for k in range(16):
            a=(k+.5)*tau/16
            box('PourJoint',polar(a,4.217,top-1.16),(.019,.032,2.141),'dark',.004,(0,0,a))
        band('TensionHoop',top,4.085,4.234,.17,'steel',.018)
        band('HoopInset',top,4.07,4.088,.047,'titan',.006)
        for k in range(8):
            a=k*tau/8
            light=matl('WorkLamp%d_%d'%(k%2,j),(.33,.68,1) if not k%2 else (1,.46,.108),.04,.3,3.8*.71**j)
            for r,h,w,m in [(4.159,.284,.84,'dark'),(4.078,.194,.723,'steel'),(4.022,.112,.599,light)]:
                box('WellLamp',polar(a,r,top-.57),(.096,w,h),m,.025,(0,0,a))
    for k in range(8):
        a=(k+.5)*tau/8
        for r,t,w,m in [(4.012,0,.52,'dark'),(3.92,0,.093,'steel'),(3.822,0,.198,'titan')]:
            box('WellGuide',polar(a,r,-7.33,t),(.115,w,13.69),m,.015,(0,0,a))
        for s in (-1,1):
            rod('WellConduit',polar(a,3.92,-14.1,s*.18),polar(a,3.92,-.57,s*.18),.052,'steel',16)
    part('PitRail')
    # A tangent return instead of a mitre. The stanchion has 107.5 mm clearance.
    R0=5.035; fillet=.34; half=1.90
    x0=half+fillet
    y0=-sqrt((R0-fillet)**2-x0*x0)
    gap=asin(x0/(R0-fillet))
    for z,ri,ro,h,m in [(.049,4.946,5.12,.121,'titan'),(.127,4.99,5.078,.08,'steel'),
                        (.604,5.013,5.057,.965,'glass'),(1.09,4.995,5.076,.052,'dark'),
                        (1.135,4.975,5.095,.069,'titan'),(.064,5.112,5.135,.027,'light')]:
        section=[(r-R0,z+v*h/2) for r,v in [(ri,-1),(ro,-1),(ro,1),(ri,1)]]
        def turn(s,a):
            return [(s*(x0+(fillet+d)*cos(a)),y0+(fillet+d)*sin(a),u) for d,u in section]
        def end(s):return [(s*(half-d),-3.49,u) for d,u in section]
        curve=steps(pi,1.5*pi+gap,22)[:-1]
        rows=[end(1)]+[turn(1,a) for a in curve]
        rows+=[[polar(a,R0+d,u) for d,u in section] for a in steps(1.5*pi+gap,3.5*pi-gap,160)]
        rows+=[turn(-1,a) for a in reversed(curve)]+[end(-1)]
        sweep('PitRailGlass' if m=='glass' else 'PitRailTrim',rows,m,.007)
    for s in (-1,1):
        box('GuardTerminal',(s*half,-3.478,.577),(.163,.091,1.177),'titan',.029)
        box('TerminalGuide',(s*half,-3.528,.619),(.032,.016,.818),'light',.006)
    part('GlassBridge')
    # The deck meets a 5 m circle. Lateral supports terminate at the rail ends.
    sweep('GlassBridge',[[ (x,y,z) for y,z in [(-sqrt(25-x*x),-.012),(-2.8,-.012),(-2.8,-.16),(-sqrt(25-x*x),-.16)]]
                         for x in steps(-1.99,1.99,64)],'glass',.012)
    for s in (-1,1):
        x=s*half
        box('BridgeBeam',(x,-3.785,-.092),(.148,1.68,.174),'titan',.015)
        box('BridgeGuide',(s*1.67,-3.92,-.018),(.033,1.57,.029),'light',.006)
        box('Cantilever',(s*.94,-3.91,-.255),(.155,2.02,.212),'steel',.035)
    box('Threshold',(0,-2.706,-.088),(2.42,.266,.17),'steel',.015)
    for d in (-2.62,-2.71,-2.79):
        box('ThresholdGuide',(0,d,.001),(2.04,.021,.01),'titan',.002)
    # R1 upper call button is 1.55 east and 3.82 south; the landing wall faces west.
    box('CallTower',(1.643,-3.82,.718),(.179,.265,1.464),'titan',.037)
    box('CallReader',(1.559,-3.82,1.19),(.031,.207,.403),'black',.015)
    cyl('Call',(1.535,-3.82,1.23),.07,.03,'cyan',.007,(0,pi/2,0))
    label('CallGlyph','V',(1.517,-3.82,1.23),.09,'dark',(pi/2,0,-pi/2))

def doors(y,outer):
    # Pocket, stop, gasket, central meeting stiles and separate glazed leaves.
    part('LiftShaft_Ext' if outer else 'LiftCab_Int')
    for s in (-1,1):
        x=.891*s
        box('Keeper',(x,y,1.525),(.222,.153,3.05),'titan',.022)
        normal=-1 if outer else 1
        box('DoorReveal',(s*.837,y+normal*.08,1.556),(.045,.027,2.968),'black',.008)
        box('DoorOptic',(s*.837,y+normal*.096,1.536),(.018,.011,2.714),'light',.003)
        x=.39*s
        cy=y-.11*normal
        box('LiftLeaf',(x,cy,1.525),(.769,.047,3.013),'glass',.01)
        box('AntiTrap',(s*.016,cy,1.525),(.032,.068,3.05),'black',.007)
        box('LeafStile',(s*.052,cy,1.525),(.05,.073,3.05),'titan',.009)
        box('DragStile',(s*.75,cy,1.525),(.073,.066,3.05),'titan',.009)
        for z,h,m in [(.094,.157,'steel'),(.208,.06,'titan'),(1.122,.033,'white'),(1.18,.014,'white'),
                      (2.958,.181,'steel'),(2.835,.059,'titan')]:
            box('LeafRail',(x,cy,z),(.717,.075 if m!='white' else .052,h),m,.005)
    box('LiftTransom',(0,y,3.159),(2.126,.235,.218),'titan',.032)
    box('TimingBelt',(0,y+normal*.11,3.155),(1.71,.049,.134),'black',.012)
    box('DirectionRibbon',(0,y+normal*.141,3.162),(1.435,.024,.055),'cyan',.009)
    for z in (3.33,3.417):
        box('SilentTrack',(0,y, z),(3.032,.114,.064),'steel',.012)
    if outer:
        box('LandingSign',(0,y-.01,3.632),(2.06,.19,.362),'dark',.037)
        label('LandingGlyph','M3   /   SURFACE',(0,y-.11,3.617),.187,'light')
    else:
        box('CarHead',(0,y,3.61),(2.74,.18,.35),'dark',.026)
        label('CarGlyph','M3   /   SURFACE',(0,y+.101,3.6),.197,'light',(pi/2,0,pi))

def shaft():
    part('LiftShaft_Ext')
    gap=asin(1.82/3.074)
    band('LowerPressure',1.944,3.05,3.098,4.316,'glass',.006,1.5*pi+gap,3.5*pi-gap)
    band('ShaftPressure',8.693,2.735,2.783,8.593,'glass',.006)
    for s in (-1,1):
        box('LandingSide',(1.41*s,-2.867,1.945),(.816,.054,3.89),'glass',.019)
        box('LandingJamb',(1.777*s,-2.919,1.96),(.228,.915,4.03),'white',.049)
        box('LandingShield',(1.778*s,-3.373,1.955),(.139,.08,3.84),'titan',.025)
        box('Standby',(1.775*s,-3.417,1.95),(.041,.028,3.33),'amber',.009)
        box('LandingHead',(1.427*s,-2.876,3.832),(.831,.144,.326),'steel',.016)
    doors(-2.931,True)
    # Lower sleeve maintains radial clearance throughout the entire 41.2 m stroke.
    for z,ri,ro,h,m in [(-.196,3.012,3.35,.34,'white'),(-.396,3.08,3.24,.07,'cyan'),
                      (-.49,3.036,3.30,.106,'titan'),(4.053,2.977,3.309,.207,'steel'),
                      (4.225,2.783,3.38,.177,'white'),(4.347,2.76,3.34,.078,'titan'),
                      (4.416,2.745,3.17,.065,'cyan'),(4.497,2.73,3.034,.095,'dark'),
                      (4.59,2.732,2.921,.103,'titan'),(8.61,2.721,2.835,.119,'titan'),
                      (8.72,2.738,2.811,.037,'light'),(11.502,2.704,2.99,.124,'titan'),
                      (11.621,2.72,3.056,.083,'cyan'),(12.308,2.62,3.63,.17,'steel'),
                      (12.473,2.66,3.687,.153,'white'),(12.623,2.485,3.423,.134,'titan'),
                      (12.794,2.11,3.256,.178,'white'),(12.959,2.065,2.914,.134,'light')]:
        band('DriveFlange',z,ri,ro,h,m,.015)
    orbit('CrownBell',[(2.71,11.67),(3.006,11.67),(3.111,11.955),(3.505,12.226),(2.71,12.226)],'white',.029)
    for j in range(8):
        a=(j+.5)*tau/8
        if j not in (5,6):
            box('LandingSpar',polar(a,3.113,1.98),(.26,.195,4.091),'titan',.033,(0,0,a))
            box('LandingBlade',polar(a,3.22,1.968),(.086,.09,3.811),'white',.023,(0,0,a))
        box('Spine',polar(a,2.821,8.068),(.245,.186,7.152),'titan',.028,(0,0,a))
        box('SpineLight',polar(a,2.945,8.116),(.036,.054,6.77),'light',.012,(0,0,a))
        # Curved crown stays spring directly into the roof compression ring.
        for r,w,m in [(0,.137,'white'),(.152,.047,'light')]:
            rows=[]
            for b in steps(0,pi/2,32):
                rows.append([polar(a,4.28-(1.439-r+h)*cos(b),10.806+(1.439-r+h)*sin(b),t)
                              for t,h in [(-w,-w),(w,-w),(w,w),(-w,w)]])
            sweep('Capital',rows,m,.018)
    for a in steps(0,tau,24)[:-1]:
        cyl('CollarBolt',polar(a,3.228,4.144),.049,.037,'titan',.006,None,48)

# Car: the floor is a continuous extruded rounded rectangle with a flat leading
# edge. Pockets and guide rails occupy the void between car and shaft glazing.
def carline(inset):
    a,b=.89,.91
    r=1.64-inset
    return [(s*a+cos(t)*r,q*b+sin(t)*r)
            for i,(s,q) in enumerate([(1,-1),(1,1),(-1,1),(-1,-1)])
            for t in steps((i-1)*pi/2,i*pi/2,30)]

def car():
    part('LiftCab_Ext')
    def slab(name,d,z,h,m,bev):
        return sweep(name,[[(x,y,u) for x,y in carline(d)] for u in (z-h/2,z+h/2)],m,bev)
    def carband(name,d,e,z,h,m,bev,loop=True):
        return sweep(name,[[(x,y,z-h/2),(x,y,z+h/2),(u,v,z+h/2),(u,v,z-h/2)]
                     for (x,y),(u,v) in zip(carline(d),carline(e))],m,bev,loop)
    slab('CabinFloor',0,-.134,.212,'steel',.027)
    carband('Skid',.004,.082,-.088,.129,'titan',.019)
    carband('CabPressure',.034,.074,1.948,3.819,'glass',.005,False)
    carband('CabKick',.012,.101,.136,.275,'titan',.022,False)
    carband('CabHeader',.012,.095,3.712,.211,'titan',.017,False)
    slab('CabRoof',.018,3.889,.151,'dark',.027)
    carband('CabCrown',.004,.08,3.821,.135,'white',.017)
    carband('CabCrownLight',.003,.025,3.734,.036,'cyan',.007)
    for i in (0,15,30,31,61,62,92,93,108,123):
        x,y=carline(.08)[i]
        a=(i//31-1+i%31/30)*pi/2
        box('CabMullion',(x,y,1.93),(.122,.119,3.836),'titan',.021,(0,0,a))
        box('CabGasket',(x+.06*cos(a),y+.06*sin(a),1.898),(.027,.047,3.42),'dark',.008,(0,0,a))
    part('LiftCab_Int')
    slab('CarDeck',.088,-.014,.028,'dark',.006)
    # Four concentric machined rings, radial inspection seams and fasteners.
    cyl('TractionDisc',(0,0,-.004),1.563,.017,'floor',.005,None,128)
    for r,w,m in [(1.452,.009,'steel'),(1.487,.018,'titan'),(1.54,.019,'dark'),
                  (1.562,.065,'titan'),(1.638,.027,'light'),(1.671,.019,'steel')]:
        band('DeckInlay',.004,r,r+w,.008,m,.002)
    for a in steps(0,tau,12)[:-1]:
        box('ServiceJoint',polar(a,1.103,.006),(.677,.008,.005),'dark',.002,(0,0,a))
        cyl('FlushPin',polar(a,1.406,.007),.016,.005,'titan',.001,None,48)
    for z,h,m in [(.19,.061,'steel'),(.224,.017,'light'),(3.493,.028,'titan'),(3.589,.078,'light')]:
        carband('Cornice',.064,.126,z,h,m,.005,False)
    # Continuous smooth metal handrail, sweep a round section along the car wall.
    rows=[]
    for i,(x,y) in enumerate(carline(.134)):
        a=(i//31-1+i%31/30)*pi/2
        rows.append([(x+.033*cos(t)*cos(a),y+.033*cos(t)*sin(a),1.014+.033*sin(t))
                     for t in steps(0,tau,20)[:-1]])
    sweep('CabRail',rows,'titan')
    for i in (0,123):
        x,y=carline(.134)[i]
        rod('HandrailStop',(x-.04,y,1.014),(x+.04,y,1.014),.039,'orange')
    for i in (15,30,31,61,62,92,93,108):
        x,y=carline(.134)[i]
        u,v=carline(.075)[i]
        rod('RailAnchor',(x,y,1.01),(u,v,.904),.024,'steel')
    cyl('Diffuser',(0,0,3.810),1.634,.016,'white',.006,None,128)
    for r,w,z,h,m in [(2.041,.144,3.827,.054,'titan'),(1.98,.065,3.826,.05,'black'),
                      (1.784,.191,3.815,.030,'light'),(1.693,.091,3.839,.075,'steel'),
                      (1.648,.033,3.816,.032,'amber'),(1.575,.025,3.821,.042,'titan'),
                      (.627,.016,3.82,.040,'titan')]:
        band('EmergencyRing' if m=='amber' else 'Halo',z,r,r+w,h,m,.006)
    doors(-2.389,False)
    for s in (-1,1):
        box('CarPortal',(s*1.279,-2.335,1.81),(.553,.138,3.62),'titan',.032)
        box('Seam',(s*1.275,-2.258,1.875),(.469,.028,3.391),'steel',.012)
        box('Blade',(s*1.48,-2.233,1.901),(.021,.022,3.197),'light',.006)
    x=-1.245
    box('COPBezel',(x,-2.235,1.375),(.406,.092,1.246),'titan',.034)
    box('COPInset',(x,-2.188,1.375),(.36,.031,1.194),'black',.014)
    box('COPDisplay',(x,-2.169,1.776),(.306,.015,.261),'steel',.006)
    def typeface(txt,z,size,m,x=x,y=-2.145):
        label('Etched',txt,(x,y,z),size,m,(pi/2,0,pi))
    typeface('M3',1.78,.147,'cyan')
    for z,txt in [(1.438,'M3'),(1.115,'B0')]:
        for y,r,h,m in [(-2.167,.131,.038,'titan'),(-2.144,.111,.024,'light'),(-2.127,.095,.026,'dark')]:
            cyl('PushButton',(x,y,z),r,h,m,.006,(pi/2,0,0))
        typeface(txt,z,.091,'light',x,-2.11)
    for s in (-1,1):
        x0=x+.086*s
        box('ManualOverride',(x0,-2.157,.883),(.161,.041,.143),'steel',.017)
        box('ButtonFace',(x0,-2.129,.883),(.146,.016,.131),'dark',.012)
        box('DoorAxis',(x0,-2.117,.883),(.006,.006,.084),'light',.001)
        for side in (-1,1):
            base=x0+(.036+.019*s)*side
            tip=x0+(.036-.019*s)*side
            for z in (.848,.918):
                beam('DoorIcon',(base,-2.118,z),(tip,-2.118,.883),.011,.009,'light',.002)
    # Metric checks in legacy lift frame: cabin Y is original -X and X is -Y.
    corner=hypot(1.71-.89,2.09-.91)
    people=[(-1.62,-.35,2.5),(-.43,.46,3.66),(.44,-.75,2.84),(1.36,.24,3.48)]
    for x,y,a in people: human(x,y,0,a)
    return dict(travel_m=41.2,well_depth_m=44.8,upper_lining_m=14.3,handrail_clearance_m=.1075,door_m=[1.56,3.05],floor_m=[5.10,5.06],half_extent_m=[2.09,1.71,1.9],
                rail_corner_clearance_m=1.64-.134-.033-corner,ref_positions=people,
                minimum_center_spacing_m=min(hypot(x-u,y-v) for x,y,_ in people for u,v,_ in people if x!=u),
                call_M3=[1.55,-3.82,1.23],call_B0_existing=[1.52,-3.39,-39.97-DATUM],swept_car_radius_m=hypot(.89,.91)+1.64,
                landing_jamb_radius_m=hypot(1.663,2.4615),clear_to_cop_m=.020,clear_to_portal_m=.176,clear_to_lower_flange_m=3.012-hypot(.89,.91)-1.64)

def consoles():
    part('SealedPort')
    a=7*pi/6
    def via(d,t,z):return polar(a,d,z,t)
    for r,width,height,m in [(11.12,1.63,.79,'titan'),(11.017,1.39,.63,'dark'),(11.95,1.4,.76,'steel')]:
        box('PressurePlate',via(r,0,.39),(.168,width,height),m,.033,(0,0,a))
    for s,m in [(-1,'orange'),(0,'blue'),(1,'yellow')]:
        t=.32*s
        rod('Grommet',via(10.81,t,.275),via(12.065,t,.275),.15,'black')
        rod('CeramicUnion',via(10.71,t,.275),via(10.81,t,.275),.14,'titan',12)
        rod('ColourKey',via(10.65,t,.275),via(10.71,t,.275),.115,m)
        points=[]
        for q in steps(0,1,64):
            blend=q*q*(3-2*q)
            points.append(via(10.65-4.53*q,t+1.125*blend,.275-.18*sin(pi*min(1,2*q)/2)**2+.63*q**9))
        pipe('Feed',points,.09,m,False,48)
    x,y=-4.73,-4.035
    b=radians(-29)
    rot=Matrix.Rotation(b,3,'Z')
    def desk(u,v,z):return Vector((x,y,0))+rot@Vector((u,v,z))
    part('MainDesk')
    box('DeskRail',desk(0,0,.804),(3.82,1.142,.263),'white',.085,rot)
    box('MatteDesk',desk(0,0,.949),(3.65,1.02,.048),'steel',.023,rot)
    box('DeskInsert',desk(0,-.276,.977),(3.07,.39,.032),'dark',.014,rot)
    for s in (-1,1):
        box('ConsoleSupport',desk(s*1.51,.005,.398),(.288,.796,.791),'white',.062,rot)
        box('FloorClamp',desk(s*1.51,0,.045),(.433,1.022,.09),'steel',.024,rot)
    for i,m in enumerate(('orange','blue','yellow')):
        u=(i-1)*1.144
        box('ScreenSupport',desk(u,.377,1.173),(.16,.18,.39),'dark',.029,rot)
        box('Screen',desk(u,.273,1.534),(1.113,.141,.677),'black',.051,rot)
        box('ScreenOff',desk(u,.194,1.534),(1.025,.036,.574),'visor',.016,rot)
        box('MonitorKey',desk(u,.174,1.316),(.85,.012,.024),m,.004,rot)
        for k in range(12):
            box('ScopeTrace',desk(u-.38+.071*k,.172,1.53+.09*sin(k*.86+i)),(.051,.008,.033),'cyan',.002,rot)
        key=-1.52+.322*i
        cyl('KeySurround',desk(key,-.23,1.018),.143,.077,'titan',.017)
        cyl('PowerKey',desk(key,-.23,1.081),.107,.066,m,.015)
    box('Keyboard',desk(-.238,-.237,1.003),(.839,.38,.046),'black',.017,rot)
    for i in range(13):
        for j in range(5):
            box('KeyCap',desk(-.6+i*.06,-.357+j*.06,1.04),(.054,.054,.025),'grey' if i%4==0 else 'dark',.006,rot)
    box('CommsDock',desk(.523,-.172,1.066),(.417,.54,.163),'white',.042,rot)
    box('TransceiverSlot',desk(.523,-.172,1.142),(.258,.45,.054),'black',.022,rot)
    for s in (-1,1):
        box('ChargingContact',desk(.523+s*.11,-.172,1.172),(.022,.267,.018),'titan',.004,rot)
    box('CommsLight',desk(.523,-.429,1.084),(.237,.039,.028),'cyan',.005,rot)
    box('Disconnect',desk(1.283,-.201,1.093),(.695,.547,.201),'dark',.04,rot)
    for s in (-1,1):
        u=1.283+s*.199
        box('PivotBlock',desk(u,-.194,1.224),(.102,.315,.152),'titan',.022,rot)
        rod('BladeArm',desk(u,-.194,1.254),desk(u,-.39,1.493),.039,'steel',20)
    rod('IsolationHandle',desk(1.01,-.39,1.493),desk(1.556,-.39,1.493),.081,'orange')
    left=desk(1.885,-.14,.78)
    a=atan2(-3.81,4.422)
    def p(y,x,z):return polar(a,y,z,x)
    rot=(0,0,a)
    part('Decoder')
    box('DecoderPlinth',p(5.704,0,.103),(.77,2.85,.203),'steel',.033,rot)
    for s in (-1,0,1):
        t=s*.95
        box('Decoder',p(5.704,t,.924),(.78,.944,1.512),'white',.091,rot)
        box('ChargeBand',p(6.094,t,1.47),(.028,.558,.077),'cyan',.008,rot)
        rod('Receiver',p(6.081,t,1.05),p(6.095,t,1.05),.28,'black')
        rod('Optic',p(6.092,t,1.05),p(6.099,t,1.05),.244,'visor')
        part('TubeShell')
        rod('TubeProxy',p(6.649,t,1.05),p(8.199,t,1.05),.17,'glass')
        rod('Quartz',p(6.657,t,1.05),p(8.189,t,1.05),.095,'cyan')
        for r in (6.712,7.428,8.099):
            rod('LensMount',p(r-.063,t,1.05),p(r+.063,t,1.05),.192,'steel')
            rod('Retainer',p(r-.023,t,1.05),p(r+.023,t,1.05),.204,'titan')
        for r in (6.819,8.009):
            box('Stanchion',p(r,t,.462),(.201,.161,.924),'steel',.024,rot)
            box('Mount',p(r,t,.064),(.426,.328,.128),'white',.042,rot)
        part('Decoder')

    part('DeskLink')
    box('JunctionBase',(0,-5.489,.102),(1.149,.621,.204),'dark',.051)
    box('JunctionCover',(0,-5.489,.237),(1.121,.608,.157),'white',.055)
    box('JunctionTag',(0,-5.489,.316),(.484,.092,.012),'orange',.004)
    for s,pt in [(-1,left),(1,p(5.773,-1.413,.22))]:
        socket=Vector((s*.263,-5.779,.163))
        rod('ArmouredJack',socket,socket+Vector((0,-.156,0)),.153,'steel',12)
        a0=socket+Vector((0,-.142,0))
        a1=Vector((s*.263,-6.934,.103))
        a2=Vector((s*2.455,-6.50,.141))
        a3=pt+Vector((0,0,-.49 if s==-1 else -.098))
        curve=[]
        for t in steps(0,1,56):
            u=1-t
            curve.append(a0*u**3+3*t*u*u*a1+3*t*t*u*a2+a3*t**3+(pt-a3)*t**10)
        pipe('ArmouredLink',curve,.107,'black',False,24)
        for i in range(1,56,2):
            axis=(curve[i+1]-curve[i-1]).normalized()
            rod('ArmourRidge',curve[i]-.027*axis,curve[i]+.027*axis,.115,'steel',20)

def deep_well():
    # Independent lower lining for inspection. Leave the B0 landing and sweep clear.
    part('PitExtension')
    wall=matl('shaft concrete',(.274,.301,.32),.04,.79,.081)
    backing=matl('sump steel',(.13,.162,.192),.39,.58,.096)
    rail=matl('shaft guide',(.435,.421,.359),.62,.37,.088)
    for j in range(12):
        top=-14.3-j*2.3 if j<11 else -41.2
        bottom=top-2.3 if j<10 else (-41.2 if j==10 else -44.8)
        a,b=(1.5*pi+.33,3.5*pi-.33) if j==10 else (0,tau)
        band('DepthSegment',(top+bottom)/2,4.22,4.39,top-bottom,wall,.014,a,b)
        band('DepthSeat',top,4.09,4.224,.157,backing,.008,a,b)
        band('DepthSeam',top-.025,4.07,4.09,.037,rail,.004,a,b)
        for i in range(8):
            if j==10 and i==6:continue
            angle=i*pi/4
            light=matl('Inspection%d_%d'%(i%2,j),(.33,.68,1) if not i%2 else (1,.46,.108),.04,.3,.52*.91**j+.061)
            box('DepthLampFrame',polar(angle,4.131,top-.57),(.173,.764,.209),backing,.018,(0,0,angle))
            box('DepthLamp',polar(angle,4.026,top-.57),(.041,.622,.108),light,.014,(0,0,angle))
    for i in range(8):
        a=(i+.5)*pi/4
        for r,w,m in [(4.012,.52,backing),(3.92,.093,backing),(3.822,.198,rail)]:
            box('DepthGuide',polar(a,r,-29.4875),(.115,w,30.625),m,.014,(0,0,a))
        for s in [-1,1]:
            rod('DepthConduit',polar(a,3.92,-44.8,s*.18),polar(a,3.92,-14.1,s*.18),.052,backing,16)
    cyl('SumpDeck',(0,0,-44.9),4.225,.2,backing,.02,None,96)
    for r in [1.5,3.44]:
        band('SumpInspection',-44.78,r,r+.12,.041,rail,.006)
    for s in (-1,1):
        box('SumpBuffer',(s*1.19,0,-44.57),(.88,2.76,.46),wall,.055)
        for q in (-1,1):cyl('BufferCap',(s*1.19,q*.84,-44.22),.276,.24,rail,.016)

def build():
    dome()
    galleries()
    lock()
    deck()
    shaft()
    lift=car()
    consoles()
    deep_well()
    h=[ground(*polar(a,12)[:2]) for a in steps(0,tau,128)[:-1]]
    return dict(geometry=dict(dome=[160,40],arcade_arch=48,airlock_arch=48,lift_rings=128,cab_corner=30),
                lift=lift,terrain_under_drum_m=[min(h),max(h)],
                arcade_chord_m=7.5,arcade_width_m=4.2,arcade_height_m=4,axes_EN=[[[s*12,0],[s*19.5,0]] for s in [-1,1]],bridge_m=2.2,tube_gap_m=.55,wing_floors_m=[RISE,RISE],ramp_angle_deg=degrees(atan(RISE/7.5)),ramp_length_m=hypot(7.5,RISE),airlock_apron_end_m=ground(0,-22.35))
