from solar21 import *
from r3 import face,skin
yaw=dict(A=13,B=8,C=5)
sites['A']=(315,60,24,18,9,73,30,50,'orange')
def tag(p,m,pos,width,height,top,bottom):
    o=box('Ceramic transfer',p(*pos),(width,.003,height),'CombinerInterior',0,m)
    return face(o,'-Y',(.004,top/1024,.996,bottom/1024))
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
        burnt=k in 'AB' and j==0
        for a in range(6):
            dx=.156*(a-2.5)
            trip=k=="C" and j==0 and a in (1,2,3)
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
        if k in 'AC' and j==0:
            prototype('CoreBurnt' if burnt else 'CoreModule',p(.215,-.20,.913),m)
        else:group('SM_Eco_Cartridges_'+k)
        core(p(.215,-.20,.913),m,burnt)
        group('SM_Eco_CombinerBody' if proto else 'SM_Eco_Substation_'+k)
        if not j:
            top='ABC'.index(k)*154
            tag(p,m,(0,-.197,2.022),.68,.082,top+5,top+147)
        tag(p,m,(-.318,-.296,.728),.353,.06,532,672)
        tag(p,m,(0,-.196,1.26),.787,.079,836 if k=='C' and not j else 694,963 if k=='C' and not j else 820)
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
    face(box('EDS | face',p(0,-.389,.878),(.813,.048,.911),'EDS',.003,m))
    rod('EDS | bezel',p(0,-.413,.722),p(0,-.49,.722),.151,'steel',32)
    rod('EDS | pulse',p(0,-.49,.722),p(0,-.57,.722),.111,'orange',32)
    for i in [-1,0,1]:
        cyl('EDS | capacitor',p(.267*i,.045,1.559),.116,.278,'dark',.014,m,24)
        cyl('EDS | electrode',p(.267*i,.045,1.72),.092,.044,'titan',.012,m,24)
    group('SM_Eco_Substation_'+k)
    rod('HV | gland',location(-.42,-.56,.091),location(-.42,-.729,.091),.101,'black',20)
    rod('HV | ring',location(-.42,-.729,.091),location(-.42,-.783,.091),.116,color,24)
    return location(-.42,-.783,.091),m.col[1],location(0,.497,-.41)

def build():
    skin('CombinerInterior');skin('EDS');cells()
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
        m=basis(center)@RZ(radians(yaw[k]))
        pts,ends=array(k,center,m,count)
        o=Vector(radial(*{'A':(-42.43,33.32),'B':(14,47.1),'C':(30.57,-20.286)}[k]))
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
            footprint=[w,d],yaw_deg=yaw[k],normal_ENU=tuple((m@RX(radians(25))).col[2]),rows=3,columns=count,pitch=5.4,tilt=25,rocks=3,panels=pts,
            cabinet=tuple(o),cable=connect(k,port,end,forward))
    result['cameras']=cameras
    result['pivots']=pivots
    return result
