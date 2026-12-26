"""R2.1 exterior power plant. Site coordinates and dimensions in metres."""
from eco import *

routes={}
landing=None
R=296.76928
sites={'A':(315,50,24,18,9,62,30,50,'orange'),
       'B':(25,62,28,20,10,74,45,69,'blue'),
       'C':(115,48,22,16,7,61.5,30,48,'yellow')}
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



pivots={}
cameras={}
def prototype(name,p,m):
    group('SM_Eco_'+name)
    a=m.to_4x4()
    a.translation=p
    pivots['SM_Eco_'+name]=[list(v) for v in a]

def core(center,rot=Matrix.Identity(3),burnt=False):
    p=lambda x,y,z:Vector(center)+rot@Vector((x,y,z))
    m='black' if burnt else 'steel'
    box('Core | exchanger',p(0,.035,0),(.4,.29,.3),m,.027,rot)
    box('Core | insulating face',p(0,-.116,0),(.379,.018,.273),'dark',.008,rot)
    for s in [-1,1]:
        box('Core | grip latch',p(s*.126,-.144,-.053),(.035,.058,.065),m,.008,rot)
        box('Core | status',p(s*.153,-.13,.083),(.029,.01,.048),'red' if burnt else 'cyan',.004,rot)
    rod('Core | grip',p(-.14,-.162,-.055),p(.14,-.162,-.055),.018,'black' if burnt else 'orange',16)
    for i in range(-3,4):
        box('Core | fins',p(i*.032,-.135,.055),(.014,.019,.094),'black' if burnt else 'titan',.004,rot)
    if burnt:
        for j in range(5):
            rod('Core | arc scar',p(-.14+j*.052,-.147,.08),p(-.086+j*.052,-.147,.03+.027*sin(j)),.007,'amber' if j==2 else 'black',9)

def cells():
    for key,layer in [('mono',0),('dust',1)]:
        m=matl(key,(.013,.026,.084),.24,.51)
        nt=m.node_tree
        bs=nt.nodes.get('Principled BSDF')
        def nd(t):return nt.nodes.new('ShaderNode'+t)
        link=nt.links.new
        def op(k,a,b):
            n=nd('Math');n.operation=k
            link(a,n.inputs[0])
            if isinstance(b,(int,float)):n.inputs[1].default_value=b
            else:link(b,n.inputs[1])
            return n.outputs[0]
        s=nd('SeparateXYZ')
        co=nd('TexCoord').outputs['Generated'];link(co,s.inputs[0])
        def grid(i,f,w):return op('LESS_THAN',op('FRACT',op('MULTIPLY',s.outputs[i],f),0),w)
        mask=op('MAXIMUM',grid(0,12,.039),grid(1,18,.042))
        mask=op('MAXIMUM',mask,op('MULTIPLY',grid(0,48,.032),.53))
        mask=op('MAXIMUM',mask,op('MULTIPLY',grid(1,252,.062),.14))
        g=nd('MixRGB');link(mask,g.inputs[0])
        g.inputs[1].default_value=(.013,.026,.084,1)
        g.inputs[2].default_value=(.57,.63,.73,1)
        tex=nd('TexNoise');tex.inputs['Scale'].default_value=11;link(co,tex.inputs[0])
        fall=op('SUBTRACT',op('MULTIPLY',tex.outputs[0],1.12),op('MULTIPLY',s.outputs[1],3.2))
        dust=nd('MixRGB');link(op('MULTIPLY',op('MAXIMUM',fall,0),.66*layer),dust.inputs[0])
        link(g.outputs[0],dust.inputs[1]);dust.inputs[2].default_value=(.40,.156,.059,1)
        link(dust.outputs[0],bs.inputs['Base Color'])
        for i,n in enumerate(list(nt.nodes)[2:]):n.location=(-1900+i%8*218,-(i//8)*520)

def rock(k,p,n):
    from random import Random
    rng=Random(73+n)
    loops=[]
    for j,(h,r) in enumerate(((0,.84),(.04,1),(.1,.96),(.134,.97),(.23,.81),(.248,.72),(.3,.54),(.32,.28))):
        row=[]
        for i in range(29):
            a=i*tau/29+j*.032
            R=r*(1+.11*sin(3*a+n)+.072*cos(7*a)+rng.uniform(-.047,.048))
            row.append(p(-.25+.43*R*cos(a)+.39*h,.45+.32*R*sin(a),h+.14*h*sin(a)+rng.uniform(0,min(.008,h))))
        loops.append(row)
    sweep('Aeolian breccia '+k,loops,'ferric',False,0)

def array(k,o,b,count):
    up=b.col[2]
    m=b@RX(radians(25))
    color=sites[k][-1]
    panels=[];ends=[]
    for row in range(3):
        base=o+b.col[1]*(row-1)*5.4
        xs=[(j-(count-1)*.5)*2.49 for j in range(count)]
        def gap(p):return (p-hit(p,up)).dot(up)
        floors=[]
        for x in xs:
            floors.append(min(gap(base+m@Vector((x+i,j,-.19)))
                       for i in [-1.2,-.6,0,.6,1.2] for j in [-1.8,-.9,0,.9,1.8]))
        lift=max(1.52,.61-min(floors))
        origin=base+lift*up
        shaft=origin-m.col[2]*.32
        ext=xs[-1]+1.35
        pt=lambda x,y,z:shaft+b@Vector((x,y,z))
        group('SM_Eco_PVRow_'+k)
        rod('Continuous torque tube',pt(-ext,0,0),pt(ext,0,0),.09,'steel',32)
        rod('Armoured bus conduit',pt(-ext,.275,-.036),pt(ext,.275,-.036),.049,'black',20)
        for s in [-1,1]:
            rod('Ground lug',pt(s*ext,0,0),pt(s*(ext+.057),0,0),.101,'yellow',24)
            rod('PE',pt(s*(ext+.057),0,0),pt(s*(ext+.067),0,0),.056,'dark',16)
            box('Earth | tab',pt(s*(ext-.08),-.119,0),(.16,.058,.18),'yellow',.009,b)
            box('Earth | stem',pt(s*(ext-.08),-.149,.031),(.012,.004,.076),'black',.001,b)
            for j in range(3):
                box('Earth | reference',pt(s*(ext-.08),-.149,-.009-.023*j),(.11-.033*j,.004,.009),'black',.001,b)
        end=pt(-ext,.275,-.036)
        toe=hit(end,up)
        pipe('Bus drop',[end,end-b.col[0]*.135-up*.039,end-b.col[0]*.18-up*.17,toe-b.col[0]*.18-up*.24],.049,'dark')
        ends.append(tuple(toe-b.col[0]*.18-up*.24))
        for col,x in enumerate(xs):
            c=origin+x*b.col[0]
            p=lambda i,j,z:c+m@Vector((i,j,z))
            proto=k=='A' and (row,col)==(1,4)
            if proto:prototype('PVPanel',c,m)
            else:group('SM_Eco_PVStrings_'+k)
            box('Collector | anodised return',p(0,0,-.035),(2.4,3.6,.07),'steel',.011,m)
            box('EPDM',p(0,0,.003),(2.336,3.536,.006),'black',.002,m)
            box('N-type cells',p(0,0,.01),(2.308,3.508,.008),'mono' if col%3==0 else 'dust',.002,m)
            box('Silver bus',p(0,0,.016),(.014,3.504,.004),'steel',.001,m)
            box('Collector | tag',p(.86,-1.805,-.035),(.42,.01,.049),color,.003,m)
            for s in [-1,1]:
                u=s*.635
                for h in [-.080,-.18]:
                    box('Rail flange',p(u,0,h),(.112,3.43,.02),'grey',.003,m)
                box('Rail web',p(u-s*.046,0,-.13),(.02,3.43,.08),'steel',.002,m)
                clamp=ring('Trunnion clamp',p(u,0,-.32),.0906,.13,.134,'titan',.003,32)
                clamp.rotation_euler=(b@Matrix.Rotation(pi/2,3,'Y')).to_euler()
                for side in [-1,1]:
                    box('Clamp lug',p(u,side*.13,-.208),(.116,.087,.036),'steel',.005,m)
                    rod('Clamp bolt',p(u,side*.14,-.226),p(u,side*.14,-.253),.022,'dark',6)
            box('IP65 | junction',p(.31,.93,-.124),(.363,.36,.108),'black',.022,m)
            box('IP65 | face',p(.31,.93,-.185),(.31,.29,.014),'grey',.005,m)
            for dx in [.235,.39]:
                a=p(dx,.75,-.13)
                dest=pt(x+dx,.275,-.036)
                pipe('DC | string',[a,p(dx,.63,-.13),p(dx,.54,-.185),p(dx,.48,-.302),dest],.021,'black',False,10)
                for i in range(5):
                    rod('DC | ribs',p(dx,.742-i*.026,-.13),p(dx,.729-i*.026,-.13),.026,'dark',10)
                rod('DC | gland',dest-b.col[0]*.021,dest+b.col[0]*.021,.055,'grey',12)
            for dx in [-.752,.752]:
                box('DC | stay',pt(x+dx,.158,-.036),(.036,.152,.028),'steel',.004,b)
                tie=ring('DC | tie',pt(x+dx,.275,-.036),.0501,.057,.032,'grey',.002,16)
                tie.rotation_euler=(b@Matrix.Rotation(pi/2,3,'Y')).to_euler()
            a=pt(x,0,0)
            q=hit(a,up)
            height=(a-q).dot(up)
            if proto:
                prototype('PVFoot',q,b)
                cameras['rear']=(tuple(pt(x+1.24,1.64,-1.02)),tuple(pt(x+.06,0,-.043)),32)
            else:group('SM_Eco_PVSupports_'+k)
            def shoe(h):return q+up*h
            box('Foundation',shoe(-.02),(.72,.68,.56),'concrete',.043,b)
            box('Anchor',shoe(.29),(.48,.43,.06),'dark',.015,b)
            for i in [-1,1]:
                for j in [-1,1]:rod('Anchor nut',shoe(.32)+b@Vector((i*.176,j*.15,0)),shoe(.366)+b@Vector((i*.176,j*.15,0)),.033,'steel',6)
            lock=.32+.52*(height-.32-.25)
            box('Sleeve',shoe((.32+lock-.039)*.5),(.214,.214,lock-.359),'white',.012,b)
            box('Post collar',shoe(lock),(.241,.241,.078),color,.012,b)
            box('Post',shoe((lock+.039+height-.25)*.5),(.15,.15,height-.289-lock),'steel',.009,b)
            box('U saddle | base',pt(x,0,-.222),(.32,.368,.056),'dark',.006,b)
            for s in [-1,1]:
                box('U saddle | cheek',pt(x,s*.154,-.096),(.17,.06,.196),'steel',.007,b)
                rod('U saddle | nut',pt(x,s*.184,-.07),pt(x,s*.205,-.07),.032,'titan',6)
            tr=ring('Trunnion bearing',a,.0906,.124,.17,'dark',.003,32)
            tr.rotation_euler=(b@Matrix.Rotation(pi/2,3,'Y')).to_euler()
            if (row,col) in [(0,1),(1,4),(2,6)]:
                group('SM_Eco_Breccia_'+k)
                rock(k,lambda i,j,z:p(i,j,z+.014),row+ord(k))
            assert height>.93,(k,row,col,height)
            panels.append(dict(center=tuple(c),min_ground_gap=floors[col]+lift,legs=[height],row=row,axis_origin=tuple(a),toe=tuple(q)))
        if row==0 and k=='A':
            cameras['cells']=(tuple(pt(xs[1]-1.65,-2.81,1.72)),tuple(pt(xs[1]-.06,.08,.38)),42)
            cameras['array']=(tuple(pt(-8,-6.9,9.7)),tuple(pt(-2,.85,-.03)),31)
    return panels,ends


def stripes(p,m,x,y,h,w):
    pieces=[box('Warning | polymer',p(x,y,h),(w,.008,.08),'yellow',.002,m)]
    for i in range(int((w-.04)/.093)):
        pieces.append(box('Warning | slash',p(x-w/2+.062+.093*i,y-.006,h),(.039,.004,.075),'black',.001,m@Matrix.Rotation(-.53,3,'Y')))
    return pieces

def combiner(k,o):
    color=sites[k][-1]
    m=basis(o)
    location=lambda x,y,z:o+m@Vector((x,y,z))
    # Lift the cabinet soles above the highest surveyed corner. All pads reach the terrain.
    up=m.col[2]
    corners=[(hit(location(x,y,0),up)-o).dot(up) for x in [-1.52,0,1.48,2.6] for y in [-.56,0,.56]]
    o=o+up*(max(corners)-.037)
    if k=='C':cameras['cabinet']=(tuple(location(2.51,-5.47,2.22)),tuple(location(.41,-.23,1.2)),42)
    for j,x in enumerate([-.753,.753]):
        proto=k=='C' and j==0
        p=lambda i,y,z:location(x+i,y,z)
        if proto:prototype('CombinerBody',p(0,0,0),m)
        else:group('SM_Eco_Substation_'+k)
        a=.24-min(corners)+max(corners)
        box('Plinth',p(0,0,.205-a*.5),(1.472,1.12,a),'concrete',.039,m)
        box('Combiner | float',p(0,0,.266),(1.27,.767,.122),'dark',.019,m)
        box('Combiner | back',p(0,.265,1.24),(1.346,.18,1.826),'white',.021,m)
        for s in [-1,1]:
            box('Combiner | side',p(s*.642,-.088,1.24),(.062,.526,1.826),'white',.012,m)
            box('Combiner | return',p(0,-.088,1.24+s*.882),(1.222,.526,.062),'white',.012,m)
            box('Combiner | lip',p(s*.632,-.369,1.24),(.057,.036,1.768),'dark',.009,m)
            box('Combiner | gasket',p(0,-.369,1.24+s*.88),(1.219,.036,.043),'dark',.006,m)
        box('Combiner | shield',p(0,-.032,2.182),(1.424,.91,.058),'steel',.01,m)
        box('Insulator',p(0,.106,1.24),(1.22,.138,1.699),'black',.014,m)
        box('DIN | power chassis',p(0,-.04,1.612),(1.14,.152,.848),'dark',.012,m)
        box('DIN | jack base',p(-.326,-.04,.816),(.488,.152,.744),'dark',.012,m)
        for h,mat in [(1.94,'orange'),(1.833,'blue'),(1.726,'yellow')]:
            box('Cu | tie',p(0,-.144,h),(1.056,.056,.072),'copper',.009,m)
            box('Cu | insulation',p(0,-.178,h),(.977,.019,.045),mat,.004,m)
            for a in [-.428,-.287,-.146,-.005,.136,.277,.418]:
                rod('Busbar | hex',p(a,-.1875,h),p(a,-.222,h),.026,'steel',6)
        box('DIN | rail',p(0,-.149,1.466),(1.04,.066,.33),'grey',.009,m)
        burnt=k=='C' and j==1
        for a in range(6):
            dx=.156*(a-2.5)
            trip=burnt and a in (1,2,3)
            box('RCD',p(dx,-.231,1.466),(.148,.098,.309),'white',.01,m)
            box('RCD | guide',p(dx,-.287,1.463),(.082,.014,.18),'dark',.003,m)
            box('RCD | trip lever',p(dx,-.327,1.463+(-.049 if trip else .049)),(.097,.084,.065),'red' if trip else 'black',.009,m@RX(.3 if trip else -.3))
            box('RCD | pilot',p(dx,-.285,1.581),(.076,.01,.023),'red' if trip else 'cyan',.002,m)
        # Left face carries data jack, right side accepts a sliding cartridge.
        box('Drawer | support',p(.215,.01,.913),(.573,.052,.532),'black',.016,m)
        for s in [-1,1]:
            box('Drawer | rail',p(.215+s*.232,-.185,.913),(.06,.338,.38),'steel',.012,m)
            box('Drawer | skid',p(.215,-.185,.913+s*.164),(.401,.338,.028),'titan',.005,m)
        box('Probe | insert',p(-.318,-.203,.898),(.359,.174,.416),'steel',.023,m)
        jack=ring('Probe | socket',p(-.318,-.329,.879),.066,.106,.078,'titan',.004,32)
        jack.rotation_euler=(m@RX(pi/2)).to_euler()
        rod('Probe | isolation',p(-.318,-.29,.879),p(-.318,-.305,.879),.066,'black',24)
        for dx in [-.026,.026]:rod('Probe | pins',p(-.318+dx,-.305,.879),p(-.318+dx,-.346,.879),.009,'copper',12)
        box('Probe | lamp',p(-.318,-.297,1.048),(.188,.014,.031),'red' if burnt else 'cyan',.004,m)
        for s in [-1,1]:
            pipe('HV | load', [p(s*.361,-.172,.451),p(s*.361,-.197,.516),p(s*.349,-.234,.582),p(s*.317,-.246,.645)],.026,'orange' if s>0 else 'blue',False,12)
        for h in [.527,1.24,1.953]:
            box('Hinge | tenon',p(-.684,-.348,h),(.052,.207,.089),'steel',.011,m)
            rod('Hinge | pin',p(-.684,-.452,h-.123),p(-.684,-.452,h+.123),.023,'titan',20)
        if k=='C':
            prototype('CoreBurnt' if burnt else 'CoreModule',p(.215,-.20,.913),m)
        else:group('SM_Eco_Cartridges_'+k)
        core(p(.215,-.20,.913),m,burnt)
        hinge=p(-.684,-.452,1.24)
        door=m@RZ(radians(-55) if k=='C' else 0)
        if proto:prototype('CombinerDoor',hinge,door)
        else:group('SM_Eco_Substation_'+k)
        q=lambda x,y,z:hinge+door@Vector((x,y,z))
        leaf=box('Swing | '+k+'-'+str(j+1),q(.684,.029,0),(1.282,.068,1.792),'white',.024,door)
        children=[]
        def detail(*args):children.append(box(*args))
        detail('Door | reveal',q(.684,-.012,0),(1.188,.014,1.698),'grey',.005,door)
        detail('Door | porcelain',q(.684,-.025,0),(1.157,.012,1.667),'white',.004,door)
        detail('Door | stripe',q(.684,-.035,.604),(1.146,.008,.128),color,.002,door)
        detail('Door | lock',q(1.136,-.066,.002),(.103,.074,.404),'dark',.012,door)
        detail('Door | bar',q(1.136,-.126,.018),(.071,.049,.254),'steel',.008,door)
        children.append(label('ID',k+'  /  0'+str(j+1),q(.518,-.035,.288),.211,'dark',door@RX(pi/2)))
        children.append(label('Output','DC   /   1200 V',q(.68,.066,.38),.092,'dark',door@RZ(pi)@RX(pi/2)))
        for h in [-.713,0,.713]:
            for s in [-1,1]:
                tube=ring('Hinge | barrel',q(0,0,h+s*.084),.0235,.043,.068,'dark',.002,24)
                tube.rotation_euler=door.to_euler()
                children.append(tube)
        for h in [-.616,-.56,-.504,-.448,-.392]:
            detail('Door | louvre',q(.625,-.044,h),(.788,.026,.022),'dark',.005,door)
        children.extend(stripes(q,door,.684,-.035,-.768,1.068))
        leaf.data.transform(Matrix.Translation((.684,.029,0)))
        leaf.location=hinge
        leaf['hinge_axis']='local Z';leaf['swing_deg']=-55 if k=='C' else 0
        for obj in children:
            loc=door.transposed()@(obj.location-hinge)
            rot=door.transposed()@obj.rotation_euler.to_matrix()
            obj.parent=leaf;obj.location=loc;obj.rotation_euler=rot.to_euler()
    a=.24-min(corners)+max(corners)
    if k=='C':prototype('EDS',location(2.056,0,0),m)
    else:group('SM_Eco_Substation_'+k)
    p=lambda i,y,z:location(2.056+i,y,z)
    box('EDS | pad',p(0,0,.204-a*.5),(.989,1.12,a),'concrete',.05,m)
    box('EDS | enclosure',p(0,0,.812),(.9,.73,1.216),'grey',.043,m)
    box('EDS | face',p(0,-.389,.878),(.813,.048,.911),'dark',.018,m)
    stripes(p,m,0,-.417,1.25,.774)
    label('EDS | legend','EDS',p(0,-.417,1.048),.225,'white',m@RX(pi/2))
    rod('EDS | bezel',p(0,-.413,.722),p(0,-.49,.722),.151,'steel',32)
    rod('EDS | pulse',p(0,-.49,.722),p(0,-.57,.722),.111,'orange',32)
    for i in [-1,0,1]:
        cyl('EDS | capacitor',p(.267*i,.045,1.559),.116,.278,'dark',.014,m,24)
        cyl('EDS | electrode',p(.267*i,.045,1.72),.092,.044,'titan',.012,m,24)
    group('SM_Eco_Substation_'+k)
    rod('HV | gland',location(-.42,-.56,.091),location(-.42,-.729,.091),.101,'black',20)
    rod('HV | ring',location(-.42,-.729,.091),location(-.42,-.783,.091),.116,color,24)
    return location(-.42,-.783,.091),m.col[1],location(0,.497,-.41)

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



def track(k,port,end,forward,t,step=.154):
    from bisect import bisect_left
    a=Vector((-.866025403784,-.5,0))
    # Aligned outlet tails clear the flared plinth before reaching the trench.
    toe=port+a*1.83
    toe.z=ground(toe.x,toe.y)+.078
    depth={'A':0.,'B':.79,'C':0.}[k]
    toe.z-=depth
    p=[]
    for t0 in np.linspace(0,1,25):
        h=max(0,(t0-.29)/.71)
        p.append(port+a*(1.83*t0)+Vector((0,0,(toe.z-port.z)*h*h*(3-2*h))))
    b=Vector(end[:2])
    way={'A':[(-14.1,-7.79),(-16.7,-6.42),(-16.7,6.6),(-17.1,11),(-24,12.2),(-40-10*t,14.4),(-40-10*t,20.4),(-35.35,22.8)],
         'B':[(-13.77,-7.87),(-14.4,-4.3),(-14.4,6.1),(-12,13.1),(-7-14*t,22),(.7,31.2),(13.8,40.8)],
         'C':[(-12.34,-8.8),(-9,-13),(-7,-21),(-4.35,-27.3),(4.9,-27.6),(15,-25-12*t),(29,-24)]}[k]
    f=Vector(forward[:2]).normalized()
    xy=rounded([Vector(toe[:2])]+[Vector(v) for v in way]+[b-1.56*f,b],step)
    def fade(u):
        h=min(1,max(0,u))
        return 1-h*h*(3-2*h)
    for q in xy[1:]:
        x,y=q
        z=ground(x,y)+.078
        if k=='A':z-=.67*fade((abs(y)-2.8)/2)
        if k=='B':z-=depth*fade((y-2.8)/2)
        z+=(end.z-z)*fade((q-b).length/1.32)
        p.append(Vector((x,y,z)))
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
    target=min(hi_length,max(length,lo_length))
    for _ in range(18):
        t=(lo+hi)/2
        p,d=track(k,port,end,forward,t)
        if d[-1]<target:lo=t
        else:hi=t
    length=d[-1]
    def at(u):
        i=bisect_left(d,u)
        return p[i-1].lerp(p[i],(u-d[i-1])/(d[i]-d[i-1]))
    routes[k]=[tuple(v) for v in p]
    group('SM_Eco_HVCable_'+k)
    pipe('SPL_Eco_Line'+k,p,.09,color,False,28)
    for u in range(2,int(length),2 if k=='C' else 6):
        if s<u<e:continue
        v=at(u)
        if v.z<ground(v.x,v.y):continue
        rod('HV ferrule',at(u-.084),at(u+.084),.0995,'black',20)
        rod('HV key',at(u-.074),at(u-.044),.103,'titan',20)
    if k!='C':
        group('SM_Eco_CableDuct')
        tunnel=[v for v in p if -3.2<v.y<3.2 and v.x<-13]
        # Hollow sleeves. Both ends are below grade; leave 20 mm around the cable.
        sleeve=[]
        for i,v in enumerate(tunnel):
            axis=(tunnel[min(len(tunnel)-1,i+1)]-tunnel[max(i-1,0)]).normalized()
            u=axis.cross(Vector((0,0,1))).normalized()
            w=u.cross(axis)
            sleeve.append((v,u,w))
        for start,stop,r,mat in [(0,1,.156,'steel'),(1,len(sleeve)-2,.133,'dark'),(len(sleeve)-2,len(sleeve)-1,.156,'steel')]:
            sections=[[(v+(u*cos(theta)+w*sin(theta))*r) for v,u,w in sleeve[start:stop+1]]
                      +[(v+(u*cos(theta)+w*sin(theta))*.11) for v,u,w in reversed(sleeve[start:stop+1])]
                      for theta in np.linspace(0,tau,32,endpoint=False)]
            sweep('Gallery service sleeve',sections,mat,True,0)
    group('SM_Eco_SandCap_'+k)
    # Independently sampled shoulders intersect the unmodified survey at zero relief.
    rows=ceil((e-s)/.166)
    W=36;sections=[]
    for i in range(rows+1):
        u=s+i*(e-s)/rows
        v=at(u)
        a=at(u+.75)-at(u-.75)
        normal=Vector((a.y,-a.x,0)).normalized()
        width=1.392+.165*cos(.8*u)+.083*sin(2*u)
        r=min(1,min(u-s,e-u)/1.56)
        feather=r*r*(3-2*r)
        section=[]
        for j in range(W+1):
            q=2*j/W-1
            off=q*width*(1+.083*q*sin(u+.347))
            w=v+normal*off
            relief=(1-q*q)**2*(.297+.037*sin(u*.75+q)+.012*sin(4*u+13*q)+.017*cos(2*u-6*q))
            w.z=ground(w.x,w.y)-.022+feather*relief
            section.append(tuple(w))
        for j in range(W,-1,-1):
            x,y,z=section[j]
            section.append((x,y,ground(x,y)-.22))
        sections.append(section)
    sweep('Shallow drift '+k,sections,'mars',False,0)
    for u in (s,e):
        v=at(u+.25)-at(u-.25)
        a=at(u)+Vector((v.y,-v.x,0)).normalized()*.45
        a.z=ground(a.x,a.y)+.08
        rod('Boundary',a-Vector((0,0,.16)),a+Vector((0,0,.32)),.035,'dark',16)
        rod('Marker',a+Vector((0,0,.32)),a+Vector((0,0,.44)),.042,color,16)
    u=(s+e)/2
    group('SM_Eco_BreakJoint_'+k)
    rod('Buried coupler',at(u-.141),at(u+.141),.12,'black',20)
    rod('Fault witness',at(u-.025),at(u+.025),.126,'orange',20)
    return dict(length_m=d[-1],target_m=target,diameter=.18,cross_section=28,
                buried_m=[s,e],break_m=u,break_ENU=tuple(at(u)),
                entry=tuple(port),exit=tuple(end),centerline=routes[k])

def build():
    cells()
    matl('copper',(.91,.345,.092),.79,.32)
    ferric=matl('ferric',(.201,.078,.038),.02,.83)
    nt=ferric.node_tree
    link=nt.links.new
    bs=nt.nodes.get('Principled BSDF')
    coord=nt.nodes.new('ShaderNodeTexCoord');coord.location=(-1480,160)
    def noise(frequency,detail,y):
        item=nt.nodes.new('ShaderNodeTexNoise');item.location=(-1180,y)
        item.inputs['Scale'].default_value=frequency
        item.inputs['Detail'].default_value=detail
        item.inputs['Roughness'].default_value=.73
        link(coord.outputs['Object'],item.inputs[0])
        return item.outputs[0]
    mix=nt.nodes.new('ShaderNodeMixRGB');mix.location=(-855,220)
    link(noise(8,8,610),mix.inputs[1]);link(noise(112,5,50),mix.inputs[2])
    mix.inputs[0].default_value=.24
    ramp=nt.nodes.new('ShaderNodeValToRGB');ramp.location=(-625,315)
    link(mix.outputs[0],ramp.inputs[0]);cr=ramp.color_ramp
    cr.elements[0].position=.36;cr.elements[0].color=(.048,.022,.015,1)
    cr.elements[1].position=.654;cr.elements[1].color=(.55,.246,.115,1)
    cr.elements.new(.52).color=(.196,.057,.028,1)
    link(ramp.outputs[0],bs.inputs['Base Color'])
    bump=nt.nodes.new('ShaderNodeBump');bump.location=(-600,-90)
    bump.inputs['Strength'].default_value=.66;bump.inputs['Distance'].default_value=.032
    link(mix.outputs[0],bump.inputs['Height']);link(bump.outputs[0],bs.inputs['Normal'])
    result={}
    for k,(az,r,w,d,count,*_) in sites.items():
        cx,cy=r*sin(radians(az)),r*cos(radians(az))
        center=Vector(radial(cx,cy))
        m=basis(center)
        pts,ends=array(k,center,m,count)
        o=Vector(radial(*{'A':(-35.355,26.27),'B':(14,47.1),'C':(30.57,-20.286)}[k]))
        end,forward,duct=combiner(k,o)
        group('SM_Eco_PVRow_'+k)
        for i,point in enumerate(ends):
            entry=duct+m.col[0]*(.21*(i-1))
            route=[Vector(point)]
            for q in [entry.lerp(Vector(point),j/28) for j in range(27,-1,-1)]:
                q.z=ground(q.x,q.y)-.51-.21*i
                route.append(q)
            route.extend([entry+Vector((0,0,.32)),entry+Vector((0,-.14,.61))])
            pipe('Buried collection line',route,.049,'black',False,10)
        t={'A':-.32,'B':0,'C':.32}[k]
        port=Vector((-12.065*.8660254+.5*t,-12.065*.5-.8660254*t,0.275))
        result[k]=dict(azimuth=az,distance=r,site_EN=[cx,cy],center_ENU=tuple(center),
            footprint=[w,d],rows=3,columns=count,pitch=5.4,tilt=25,rocks=3,panels=pts,
            cabinet=tuple(o),cable=connect(k,port,end,forward))
    result['cameras']=cameras
    result['pivots']=pivots
    return result
