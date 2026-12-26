"""M3 controls. Install after hub21.build(); all in surveyed ENU metres."""
from eco import *
import eco, random, json, hashlib
from pathlib import Path
from r3 import skin, face, pivot
from hub21 import polar,basis,steps,DOORS,RISE,R

P='SM_Eco_'
Z=Vector((0,0,1))
ROOT=Path(__file__).resolve().parents[3]/'Docs/Mars/\u751f\u6001\u57fa\u5730\u5730\u8868/\u4e09\u7b52\u89e3\u8c1c'
def remove(o):
    data=o.data
    bpy.data.objects.remove(o,do_unlink=True)
    if data and data.users==0:bpy.data.meshes.remove(data)
def asset(k,pt=None,n=1):
    name=P+k
    if pt is not None and n==1:pivot(name,tuple(pt))
    group(name if n==1 else name+'@'+str(n))
def axis(R):return Matrix.Rotation(R,3,'Z')
def project(o,uvfunc):
    uv=o.data.uv_layers.new(name='UVMap')
    for f in o.data.polygons:
        for l in f.loop_indices:
            i=o.data.loops[l].vertex_index
            uv.data[l].uv=uvfunc(o.data.vertices[i].co,f.normal,i)
    return o
def grip(o,reps=3):
    # Unwrap turned rubber grips without a seam running across the barrel.
    uv=o.data.uv_layers.new(name='UVMap')
    for f in o.data.polygons:
        theta=atan2(f.normal.y,f.normal.x)
        zmax=max(abs(o.data.vertices[i].co.z) for i in f.vertices)
        for l in f.loop_indices:
            x,y,z=o.data.vertices[o.data.loops[l].vertex_index].co
            t=atan2(y,x)-theta
            u=(theta+atan2(sin(t),cos(t)))*reps/tau
            uv.data[l].uv=(u,.5+z/(zmax*2)) if abs(f.normal.z)<.1 else (x*7,y*7)
    return o
def conservatory():
    asset('Skirt')
    rng=random.Random(42759)
    for o in list(eco.current.objects):
        if o.name.startswith('Agave'):remove(o);continue
        if o.name.startswith('RootMedia'):o.data.materials[0]=mats['Loam']
        if not o.name.startswith(('RootMedia','HydroponicRecess','PorcelainEnd','ReservoirDivider','IrrigationClamp','LockTab')):continue
        # Align end mitres with the western and eastern inner jamb faces.
        if o.name.startswith(('RootMedia','HydroponicRecess')):
            for v in o.data.vertices:
                dy=abs(v.co.y)
                if dy>=2.94:continue
                end=hypot(v.co.x,dy)*sin(asin(2.1/R)+.05)
                if dy<=end+.56:v.co.y=copysign(2.18+(dy-end)*(2.94-2.18)/(2.94-end),v.co.y)
            o.data.update()
        elif abs(o.location.y)<2.7:
            o.location.y=copysign(2.18,o.location.y);o.rotation_euler.z=0 if o.location.x>0 else pi
    # Closed folded laminae, three different cultivars, author one UV island per face.
    for i,(a,w) in enumerate(DOORS):
        b,t=DOORS[(i+1)%3]
        lo=a+asin(w/R)+.060;hi=b+(tau if i==2 else 0)-asin(t/R)-.060
        if i==1:hi=radians(201.7)
        if i==2:lo=radians(298.3)
        verts=[];faces=[];uv=[]
        for k,angle in enumerate(steps(lo,hi,round((hi-lo)*17.4))):
            base=polar(angle,rng.uniform(10.54,10.83),.748)
            tall=k%6==0
            for j in range(10 if tall else 8):
                fwd,right=basis(angle+j*2.4+rng.uniform(-.25,.25))
                reach=rng.uniform(.19,.44)
                h=rng.uniform(.61,1.59) if tall else rng.uniform(.25,.91)
                wide=rng.uniform(.067,.129)
                var=(j+k*2)%3
                idx=len(verts)
                for row,(s,width) in enumerate([(0,.27),(.49,1.),(.83,.74),(1,.065)]):
                    mid=base+fwd*reach*s**1.69+Z*h*s*(1.85-.92*s)
                    for side,ridge in [(-1,0),(0,.27),(1,0),(0,-.12)]:
                        verts.append(mid+wide*width*(side*right+ridge*fwd))
                        uv.append(((var+.5+side*.474)/3,s*.995))
                    n=idx+4*row
                    if row:
                        for q in range(4):
                            m=(q+1)%4
                            faces.append((n+q-4,n+m-4,n+m,n+q))
                faces.extend([(idx+3,idx+2,idx+1,idx),(n,n+1,n+2,n+3)])
        project(mesh('Aloe | folded rosettes',verts,faces,'LeafAtlas',True),lambda p,v,i:uv[i])
    asset('AirMonitor',(-7.78,3.88,0))
    o=Vector((-7.78,3.88,0))
    box('Ceramic shoe',o+Z*.078,(.856,.752,.148),'white',.068)
    for r,h,z,m in [(.274,.09,.173,'steel'),(.198,.031,.233,'cyan'),(.153,.126,.288,'titan')]:
        cyl('Sensor nest',o+Z*z,r,h,m,0,None,32)
    c=o+Z*.958
    for j,(r,m) in enumerate([(.636,'steel'),(.551,'titan'),(.477,'steel'),(.385,'cyan')]):
        q=ring('Floating gimbal',c,r-.038,r,.038,m,0,48)
        q.rotation_euler=(1.24+j*.4,.78*j,-.23+j*.69)
    rows=[[(.181*cos(a)*cos(b),.181*sin(a)*cos(b),.181*sin(b)) for a in np.linspace(0,tau,20,endpoint=False)] for b in steps(-1.5,1.5,10)]
    place(sweep('Atmospheric probe',rows,'cyan',False,0),c,None)
    for j in [-1,1]:
        rod('Trunnion',c+Z*(.17*j),c+Z*(.636*j),.022,'steel',12)
        ring('Gyro',c+Z*(j*.082),.152,.187,.033,'dark',0,28)
    asset('RingDeck')
    for a in steps(0,tau,24)[:-1]:
        box('Egress | emergency',polar(a+.067,9.19,.005),(.082,.435,.011),'amber',.003,(0,0,a))
        box('Egress | low',polar(a-.068,5.613,.005),(.061,.17,.013),'red',.002,(0,0,a))

def badge():
    center=Vector((-12.5,-.44,.5*RISE/7.5+.002))
    rot=Matrix.Rotation(atan(RISE/7.5),3,'Y')@axis(.47)
    asset('EmployeeID',center)
    x=.052;y=.026;r=.0041
    rows=[[(sx*(x-r)+r*cos(a),sy*(y-r)+r*sin(a),h)
           for j,(sx,sy) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)])
           for a in steps(j*pi/2,(j+1)*pi/2,8)] for h in [-.0012,.0012]]
    o=place(sweep('SEC-M3 | Lin Yu',rows,'EmployeeID',False,0),center,rot)
    o.data.materials.append(mats['steel'])
    for f in o.data.polygons:
        if abs(f.normal.z)<.8:f.material_index=1
    project(o,lambda p,n,i:(.5+.497*p.x/x,(.75 if n.z>0 else .25)+copysign(.247,n.z)*p.y/y))
    def at(x,y,z):return center+rot@Vector((x,y,z))
    box('Lanyard clip',at(-.052,0,0),(.006,.018,.0031),'dark',.0011,rot)
    box('Brushed lip',at(-.0534,0,.0016),(.005,.018,.0006),'steel',0,rot)
    q=ring('Broken tether',at(-.061,0,.0001),.0057,.0079,.0017,'titan',0,24)
    q.rotation_euler=rot.to_euler()

def operator():
    center=Vector((-4.73,-4.035,0))
    b=radians(-29);R=axis(b)
    def at(x,y,z):return center+R@Vector((x,y,z))
    def B(name,p,size,material,bev=.012):
        return box(name,at(*p),size,material,bev,R)
    asset('MainDesk',center)
    for s in [-1,1]:
        B('Console shoe',(s*1.451,.301,.064),(.37,.483,.137),'steel',.048)
        B('Console leg',(s*1.451,.301,.424),(.221,.398,.75),'white',.045)
        B('Console inlay',(s*1.451,.101,.401),(.056,.016,.437),'titan',.005)
        B('Return',(s*1.675,-.171,.82),(.476,1.301,.237),'white',.077)
        B('Return cap',(s*1.675,-.28,.943),(.426,1.004,.039),'steel',.016)
    B('Wide ceramic wing',(0,0,.805),(3.332,1.123,.257),'white',.068)
    B('Titanium rail',(0,-.557,.813),(3.279,.02,.061),'titan',.007)
    B('Glare shield',(0,0,.945),(3.249,1.024,.042),'dark',.017)
    B('Rear bus',(0,.387,1.009),(3.214,.188,.126),'steel')
    for i,col in enumerate(['orange','blue','yellow']):
        k=i-1
        u=k*1.166
        lean=axis(b-k*.156)
        def M(name,y,z,size,m,v=.012):
            return box(name,at(u,.328-abs(k)*.092,z)+lean@Vector((0,y,0)),size,m,v,lean)
        M('Swivel',.057,1.231,(.171,.14,.429),'steel')
        M('Screen case',0,1.564,(1.13,.139,.708),'dark',.042)
        M('Metallic bezel',-.073,1.564,(1.106,.034,.663),'titan')
        M('Edge seal',-.096,1.572,(1.091,.019,.637),'black',.008)
        face(M('HUB | display',-.11,1.574,(1.048,.012,.586),'HubScope'+str(i+1),.004),'-Y')
        M('Bus key',-.113,1.264,(.122,.014,.013),col,0)
        x=-1.545+i*.265
        for z,rad,h,m in [(1.003,.116,.088,'black'),(1.045,.114,.027,'titan'),(1.073,.087,.036,'Pilot'+str(i))]:
            cyl('Bus | '+col,at(x,-.162,z),rad,h,m,0,None,24)
        q=cyl('Lamp dome',at(x,-.162,1.095),.081,.032,'glass',0,None,24);q.visible_shadow=False
        # Feed penetrates the back of the contactor leading directly beneath the glass cap.
        via=polar(7*pi/6,10.65,.275,.32*k)
        end=at(x,-.162,.724)
        p1=via+Vector((1.9,1,0));p1.z=.043
        p2=at(x-.17,-1.21,.03)
        pts=[]
        for t in steps(0,1,36):
            v=1-t
            q=via*v**3+3*p1*t*v*v+3*p2*v*t*t+end*t**3
            q.z=.088+.187*max(0,1-t*5)**2+.636*t**12
            pts.append(q)
        asset('SealedPort')
        pipe('Feed | '+col,pts,.081,col,False,12)
        rod('Cable stop',end-Z*.15,end,.093,'steel',12)
        asset('MainDesk')
    face(B('Pilot designation',(-1.281,-.374,.973),(.671,.124,.011),'DeskControl',.002),'+Z',(0,.50,1,.75))
    B('Transceiver return',(-1.58,-.608,.991),(.361,.362,.082),'white',.028)
    B('Comms aperture',(-1.58,-.58,1.038),(.264,.229,.027),'black',.009)
    for s in (-1,1):
        B('Guide',(-1.58+s*.132,-.584,1.064),(.026,.216,.042),'titan',.007)
        B('Guide edge',(-1.58+s*.114,-.584,1.059),(.008,.206,.012),'cyan',0)
    B('ID throat',(-1.58,-.7,1.052),(.185,.019,.011),'black',0)
    face(B('Dock plate',(-1.58,-.745,1.038),(.279,.061,.011),'DeskControl',0),'+Z',(0,0,1,.25))
    B('Breaker base',(1.375,-.264,1.028),(.588,.57,.137),'dark',.028)
    B('Breaker slot',(1.375,-.264,1.106),(.358,.435,.031),'black',.014)
    for s in (-1,1):
        x=1.375+s*.233
        B('Breaker cheek',(x,-.221,1.183),(.089,.416,.182),'titan',.021)
        rod('Pivot',at(x-.066,-.221,1.229),at(x+.066,-.221,1.229),.053,'steel',16)
        marks=B('Throw marks',(x,-.222,1.276),(.382,.084,.009),'DeskControl',0)
        marks.rotation_euler.z+=pi*.5
        face(marks,'+Z',(0,.75,1,1))
        pipe('Breaker guard',[at(1.375+s*.332,y,z) for y,z in [(-.517,.954),(-.517,1.19),(-.496,1.23),(-.438,1.251),(-.046,1.251),(-.024,1.196),(-.024,.965)]],.021,'steel',False,10)
    face(B('Breaker plate',(1.375,-.485,1.128),(.344,.072,.016),'DeskControl',0),'+Z',(0,.25,1,.5))
    asset('BreakerLever',at(1.375,-.221,1.229))
    for s in [-1,1]:
        x=1.375+s*.156
        beam('Lever arm',at(x,-.221,1.229),at(x,-.414,1.482),.052,.074,'steel',.009)
        rod('Knuckle',at(x-.063,-.221,1.229),at(x+.063,-.221,1.229),.076,'dark',20)
        rod('Safety stop',at(1.375+s*.191,-.414,1.482),at(1.375+s*.23,-.414,1.482),.081,'titan',20)
    grip(rod('Isolation handle',at(1.168,-.414,1.482),at(1.582,-.414,1.482),.071,'Grip',32),2)
    asset('Keyboard',at(-.104,-.191,.966))
    B('Mechanical keyboard',(-.104,-.191,1.001),(.971,.441,.068),'black',.022)
    B('Keyboard tray',(-.104,-.191,1.036),(.914,.357,.016),'steel',.007)
    for j in range(5):
        for i in range(13):
            key=B('Doubleshot key',(-.104+(i-6)*.069,-.191+(2-j)*.069,1.057),(.066,.066,.029),'ConsoleKeys',0)
            face(key,'+Z',(i/13,j/5,(i+1)/13,(j+1)/5))
    return at(1.887,-.14,.78)

def relay(left):
    a=atan2(-3.81,4.422);rot=axis(a);d,u=basis(a)
    orient=Matrix((u,Z,d)).transposed()
    def p(y,x,z):return polar(a,y,z,x)
    asset('DeskLink')
    box('Flush chase',(0,-5.489,.014),(1.129,.57,.054),'dark',.022)
    box('Recess bevel',(0,-5.489,.041),(1.078,.536,.039),'steel',.017)
    box('Split lid',(0,-5.489,.06),(.86,.374,.012),'dark',.004)
    for s,pt in [(-1,left),(1,p(5.773,-1.413,.22))]:
        # Low bottom datum on top of the inlay, cast-in rounded cable channel.
        start=Vector((s*.35,-5.69,.036))
        p1=Vector((s*.38,-6.594,.035))
        p2=Vector((s*2.391,-6.37,.032))
        end=Vector((pt.x,pt.y,.037))
        pts=[(1-t)**3*start+3*t*(1-t)**2*p1+3*t*t*(1-t)*p2+t**3*end for t in steps(0,1,36)]
        for m,w,h,offset in [('dark',.112,.032,.0),('steel',.089,.023,.012),('titan',.021,.012,.027)]:
            rows=[]
            for j,q in enumerate(pts):
                right=Z.cross(pts[min(36,j+1)]-pts[max(0,j-1)]).normalized()
                rows.append([q+w*right*cos(t)+Z*(offset+h*sin(t)) for t in np.linspace(0,tau,10,endpoint=False)])
            sweep('Cable chase | '+m,rows,m,False,0)
        box('Caution',(s*.323,-5.481,.069),(.179,.031,.008),'orange',.001)
        pipe('Feed riser',[end,end+Z*.063,pt],.077,'black',False,12)
    asset('Decoder',p(5.704,0,0))
    box('Decoder plinth',p(5.704,0,.102),(.746,2.85,.204),'steel',.029,rot)
    box('Decoder cowl',p(5.69,0,1.628),(.752,2.838,.104),'white',.041,rot)
    for i in range(1,4):
        x=(i-2)*.95
        box('Decoder | '+str(i),p(5.688,x,.894),(.748,.944,1.482),'white',.068,rot)
        box('Receiver inset',p(6.056,x,1.035),(.04,.768,.858),'dark',.017,rot)
        for y,ri,ro,h,m in [(6.073,.279,.355,.028,'titan'),(6.081,.278,.334,.024,'dark'),(6.09,.278,.288,.013,'steel')]:
            q=ring('Emitter lip',p(y,x,1.05),ri,ro,h,m,0,44)
            q.rotation_euler=orient.to_euler()
        obj=cyl('M2 | projection',p(6.095,x,1.05),.28,.01,'Decoder'+str(i),0,orient,56)
        face(obj,'+Z')
        box('Lock indicator housing',p(6.06,x,1.523),(.037,.485,.081),'black',.015,rot)
        box('Lock lamp | '+str(i),p(6.078,x,1.523),(.021,.409,.041),'PilotLock',.008,rot)
        for q in range(4):
            box('Chiller',p(6.065,x,.31+.046*q),(.027,.529,.022),'dark',0,rot)
        for j in [-1,1]:
            box('Receiver tab',p(6.081,x+.348*j,1.345),(.024,.018,.162),'orange',0,rot)
    example=json.loads((ROOT/'Example.json').read_text('utf8'))
    for i,t in enumerate(example['tubes'],1):
        x=(i-2)*.95
        def point(mm,tan=0,h=0):return p(8.199-.001*mm,x+tan,1.05+h)
        def band(name,mm,ri,ro,w,m,seg=24):
            q=ring(name,point(mm),ri,ro,w,m,0,seg)
            q.rotation_euler=orient.to_euler()
            return q
        def slab(name,mm,tan,h,size,m,bev=.0):
            return box(name,point(mm,tan,h),size,m,bev,rot)
        def disc(name,mm,r,w,m,seg=20):
            return cyl(name,point(mm),r,w,m,0,orient,seg)
        asset('TubeBody',point(0),i)
        for mm in [33,1340]:
            slab('Bedway base',mm,0,-.993,(.302,.374,.121),'white',.036)
            slab('Stanchion',mm,0,-.515,(.153,.169,.856),'steel',.018)
            slab('Taper socket',mm,0,-.868,(.182,.203,.143),'titan')
            slab('Foot inlay',mm,-.084,-.495,(.072,.006,.435),'dark')
            slab('Saddle',mm,0,-.169,(.155,.255,.091),'dark',.015)
        for s in (-1,1):
            rod('Linear way',point(0,s*.074,-.165),point(1550,s*.074,-.165),.016,'steel',12)
            rod('Internal guide',point(24,s*.076,-.084),point(1542,s*.076,-.084),.008,'titan',10)
        for mm,ri,ro,w,m in [(34,.091,.17,.068,'steel'),(12,.117,.17,.018,'titan'),
                              (995,.083,.167,.107,'white'),(1054,.096,.166,.022,'titan'),
                              (1340,.096,.167,.094,'dark'),(1505,.086,.17,.09,'steel'),(1533,.114,.17,.019,'titan')]:
            band('Relay stage',mm,ri,ro,w,m,24)
        disc('Field lens',1041,.094,.015,'glass')
        disc('Objective',1548,.09,.004,'glass')
        band('Open core',1254,.106,.11,.399,'glass')
        for s in [-1,1]:
            rod('Dewar rail',point(1047,s*.133),point(1460,s*.133),.013,'steel',10)
        slab('Vernier bed',135,-.104,.127,(.112,.055,.027),'titan',.009)
        gauge=slab('Travel scale',135,-.104,.141,(.1024,.044,.003),'LampVernier')
        gauge.rotation_euler.z+=pi
        face(gauge,'+Z')
        def xcam(theta,j):
            return 1054-(1054-[0,350,589,825][j])*1.075**((theta-135)/180)
        for j in [1,2,3]:
            front=xcam(270,j)-29
            dial=band('Stationary dial',front+7,.116,.17,.025,'CamDial',36)
            face(dial,'+Z')
            dial.data.materials.append(mats['titan'])
            for f in dial.data.polygons:
                if f.normal.z<.9:f.material_index=1
            path=[]
            for th in steps(0,270,32):
                v=radians(th-135)
                path.append(point(xcam(th,j),.164*sin(v),.164*cos(v)))
            pipe('Cam rail | '+str(j),path,.0058,'titan',False,4)
        # A 1:1 relay separates the virtual M2 image plane from the external target.
        asset('Projection',point(1550),i)
        for name,near,far,m in [('Beam | corona',.083,.278,'BeamHalo'),('Beam | core',.027,.112,'BeamCore')]:
            rows=[[point(mm,r*sin(th),r*cos(th)) for th in np.linspace(0,tau,24,endpoint=False)] for mm,r in [(1550,near),(2095,far)]]
            beam=sweep(name,rows,m,False,0);beam.visible_shadow=False
        rod('Beam | internal',point(t['start'][0]),point(1547),.014,'BeamCore',12).visible_shadow=False
        light=t['start'][0]
        asset('LampSlide',point(light),i)
        band('Lamp carrier',light,.024,.089,.056,'dark',20)
        band('Iris adjuster',light+25,.032,.102,.019,'titan',20)
        disc('Emitter face',light+19,.025,.012,'cyan')
        disc('Service cap',light-27,.069,.021,'steel')
        disc('Diaphragm',light-40,.034,.006,'dark')
        disc('Standby optic',light-44,.019,.005,'cyan')
        rod('Lamp trolley',point(light,0,.074),point(light,0,.189),.022,'titan',12)
        grip(rod('Lamp handle',point(light,-.067,.208),point(light,.067,.208),.032,'Grip',16))
        slab('Slide pointer',light,-.051,.147,(.005,.062,.008),'orange')
        slide=slab('Vernier window',light,-.104,.159,(.026,.054,.009),'glass')
        slide.visible_shadow=False
        slab('Reticle',light,-.104,.166,(.0012,.044,.003),'orange')
        t['carriage_mm']=[]
        for j in [1,2,3]:
            theta=t['start'][j]
            mm=xcam(theta,j);t['carriage_mm'].append(mm)
            asset('LensRing_'+str(j),point(mm),i)
            band('Moving collar',mm,.085,.146,.029,'dark',24)
            band('Lens bezel',mm-14,.083,.119,.01,'steel',20)
            lens=disc('Mask | '+str(t['order'][j-1]),mm,.085,.005,f'Etch{i}{j}',24)
            project(lens,lambda p,n,k:(.5+p.x/.17,.5+p.y/.17))
            lens.visible_shadow=False
            lens['cam_angle']=theta;lens['motif']=t['order'][j-1];lens['axial_mm']=mm
            v=radians(theta-135)
            def handle(r):return point(mm,r*sin(v),r*cos(v))
            rod('Cam follower',handle(.138),handle(.189),.017,'steel',12)
            grip(rod('Lens | grip',handle(.179),handle(.254),.032,'Grip',16))
            rod('Thumb pad',handle(.254),handle(.259),.025,'dark',12)
            rod('Index tip',handle(.259),handle(.264),.012,'orange',10)
            # Pointer runs above the cam rail to the calibrated angular face.
            start=xcam(270,j)-29
            marker=point(start-10,.185*sin(v),.185*cos(v))
            rod('Pointer arm',handle(.185),marker,.007,'orange',8)
            rod('Pointer',marker,point(start-10,.16*sin(v),.16*cos(v)),.007,'orange',8)
    example.update(physical_m={'height':1.05,'pitch':.95,'body_length':1.55,'body_diameter':.34,'projection_gap':.55,'receiver_diameter':.56,'cabinet':[2.85,.78,1.68]},
        axial_mm='From tail towards receiver. 1:1 optical relay from virtual M2 image plane 1054 to front objective 1550 and receiver 2100.',
        cam='1054 - (1054 - z) * 1.075 ** ((angle-135)/180); z = [350,589,825]',screen_clip=106.5,glass_clip=85,
        sha256={k:hashlib.sha256((ROOT/k).read_bytes()).hexdigest() for k in ['Masks.m2','Example.json','MarsMix.hpp']})
    return example

def build():
    for k in ['DeskLink','Decoder','TubeShell','MainDesk']:
        col=bpy.data.collections[P+k]
        for o in list(col.objects):remove(o)
        if k=='TubeShell':bpy.data.collections.remove(col)
    for o in list(bpy.data.collections[P+'SealedPort'].objects):
        if o.name.startswith('Feed'):remove(o)
    for name in ['CamDial','LampVernier','LeafAtlas','Loam','ConsoleKeys','DeskControl','EmployeeID','Grip']:skin(name)
    for i,c in enumerate([(1,.168,.024),(.044,.283,1),(1,.72,.032)]):
        matl('Pilot'+str(i),c,.11,.22,2.1)
        skin('Decoder'+str(i+1),emit=2.2)
        skin('HubScope'+str(i+1),emit=1.25)
        for j in [1,2,3]:skin(f'Etch{i+1}{j}',emit=.42,decal=True)
    matl('PilotLock',(.022,1,.256),.08,.22,1.45)
    matl('BeamHalo',(.07,.91,1),0,.4,3.8,.11)
    matl('BeamCore',(.15,.89,1),0,.31,4.6,.20)
    conservatory();badge()
    info=relay(operator())
    return dict(optics=info,card_center=[-12.50,-.44,.5*RISE/7.5+.002],breaker_pivot_axis=list(axis(radians(-29))@Vector((1,0,0))))
