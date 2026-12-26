'''R3.1 local refit. Keep the R3 shell, hatch, furniture and controls as the datum.'''
from eco import *
from hab3 import X,H,W,T,D,K,S,R,RX,RY,block,sheet,rounded
from r3 import pivot,skin
import eco,hab3,hub3

stats={'employee_id_ENU_m':[-30.303,-15.322,1.8827],
       'employee_id_yaw_rad':.22,'support_U_m':1.8815,
       'access':'Open habitat in blackout, collect POD 03 ID at the tablet and return to main console',
       'latches':[], 'ladders':[1,3], 'monitor_stands':4}
base_badge=hub3.badge
base_pod=hab3.pod

def badge():
    base_badge()
    name='SM_Eco_EmployeeID'
    col=bpy.data.collections[name]
    card=next(o for o in col.objects if o.name.startswith('SEC-M3'))
    offset=card.location.copy()
    center=Vector(stats['employee_id_ENU_m'])
    turn=R(stats['employee_id_yaw_rad'])@card.rotation_euler.to_matrix().transposed()
    for o in col.objects:
        o.location=center+turn@(o.location-offset)
        o.rotation_euler=(turn@o.rotation_euler.to_matrix()).to_euler()
        if o.name.startswith('Lanyard clip'):
            for v in o.data.vertices:v.co.z*=.0024/.0031
        o['pod']=3
    pivot(name,center)
    bottom=min((o.location+o.rotation_euler.to_matrix()@v.co).z for o in col.objects for v in o.data.vertices)
    assert abs(bottom-stats['support_U_m'])<.000005
    stats['employee_id_contact_error_mm']=round((bottom-stats['support_U_m'])*1000,5)

def water(o):
    # Three repeats. Split UVs at the back of the bottle.
    me=o.data
    me.materials.append(mats['PodWater'])
    uv=me.uv_layers.new(name='UV0')
    for f in me.polygons:
        side=abs(f.normal.z)<.5
        f.material_index=int(side)
        a=atan2(f.normal.x,-f.normal.y)
        for j in f.loop_indices:
            x,y,z=me.vertices[me.loops[j].vertex_index].co
            if side:
                b=atan2(x,-y)
                uv.data[j].uv=(.5+3*(b/tau+round((a-b)/tau)),.5+z/.101)
            else:uv.data[j].uv=(.5+x*5,.5+y*5)

def furnishings(p):
    # Fold-up desk top at z .7765. The broad foot lands directly on it.
    for x in [2.772,3.387]:
        rounded('Pod | VESA foot',p(x,1.307,.7845),(.277,.187,.016),.032,D)
        rounded('Pod | foot inlay',p(x,1.307,.7945),(.237,.148,.004),.021,S)
        block('Pod | VESA stem',p(x,1.351,.84),(.103,.071,.09),D,.011)
        rod('Pod | tilt hinge',p(x-.08,1.347,.866),p(x+.08,1.347,.866),.028,T,16)
    # Narrow titanium ladder at the foot of the bunk, clear of the door travel.
    for x in [.542,.94]:
        pipe('Pod | climb rail',[p(x,.18,.019),p(x,.18,1.53),p(x,.189,1.566),
              p(x,.218,1.595),p(x,.251,1.603),p(x,.34,1.603),
              p(x,.367,1.593),p(x,.379,1.57),p(x,.379,1.543)],.019,T,seg=12)
        cyl('Pod | non-slip heel',p(x,.18,.032),.029,.041,D,0,seg=16)
        for z in (.324,1.334):
            rod('Pod | ladder support',p(x,.18,z),p(x,.372,z),.017,S)
            block('Pod | retainer',p(x,.34,z),(.056,.032,.071),D,.007)
    for k in range(5):
        z=.247+.26*k
        block('Pod | rung',p(.741,.18,z),(.396,.061,.028),T,.011)
        block('Pod | grip',p(.741,.174,z+.014),(.306,.044,.007),D,.002)
        for x in [.542,.94]:
            cyl('Pod | knuckle',p(x,.18,z),.025,.043,S,0,seg=12)

def latch(num,dp,turn):
    # Two escutcheons referenced to the same pocket in the sliding leaf.
    name='SM_Eco_PodDoorLatch'
    group(name if num==1 else name+'@'+str(num))
    center=dp(0,-.5945,-.085)
    if num==1:pivot(name,center)
    status='PilotLock' if num==1 else K if num==3 else 'red'
    stats['latches'].append(dict(pod=num,ENU_m=list(center),
            height_m=round(center.z-H-.18-.0115,4),run_to_edge_m=.1,
            size_m=[.1,.26],max_projection_m=.039,indicator=status,
            rotation=[list(row) for row in turn]))
    def plate(n,x,u,v,w,h,d,r,m,a=0):
        return rounded('Privacy | '+n,center+turn@Vector((x,u,v)),(h,w,d),r,m,turn@RX(a)@RY(pi/2),3)
    def disk(n,x,u,v,r,d,m,seg=20):
        return cyl('Privacy | '+n,center+turn@Vector((x,u,v)),r,d,m,0,turn@RY(pi/2),seg)
    for sign,plane in [(-1,-.078),(1,.0645)]:
        plate('gasket',plane,0,0,.10,.26,.006,.018,K)
        plate('bead',plane+sign*.004,0,0,.096,.256,.004,.016,T)
        plate('seat',plane+sign*.006,0,0,.087,.247,.003,.013,D)
        for v in [-.108,.108]:
            disk('countersink',plane+sign*.0078,.029,v,.005,.0014,S,12)
            disk('hex',plane+sign*.0086,.029,v,.0028,.0006,K,6)
    # External pull. Green standby, red occupied, black failed circuit.
    plate('track',-.086,0,-.015,.055,.178,.003,.018,K)
    plate('pilot channel',-.086,-.003,.096,.051,.017,.003,.007,K)
    led=plate('state',-.088,-.003,.096,.041,.008,.002,.003,status)
    led['blackout_material']='MI_Eco_black'
    for v in [-.086,.056]:
        plate('bridge',-.099,0,v,.022,.023,.028,.006,S)
    plate('pull',-.111,0,-.015,.021,.164,.012,.009,T)
    plate('finger rail',-.117,0,-.015,.008,.111,.001,.003,D)
    # Interior thumb turn and separate short emergency pull.
    disk('barrel',.074,0,.065,.037,.005,K,24)
    disk('rim',.078,0,.065,.032,.005,T,24)
    disk('hub',.081,0,.065,.027,.006,D,24)
    a={1:0,3:-.49}.get(num,pi/2)
    plate('manual deadbolt',.09,0,.065,.061,.014,.016,.006,T,a)
    plate('index',.098,.02*cos(a),.065+.02*sin(a),.01,.005,.001,.002,K,a)
    plate('recess',.073,0,-.049,.059,.129,.004,.018,K)
    for v in [-.094,-.005]:
        plate('return',.086,0,v,.024,.018,.027,.005,S)
    plate('emergency pull',.098,0,-.05,.024,.11,.011,.008,T)
    for v in [-.086,-.079,-.072]:
        plate('grip',.1035,0,v,.017,.003,.0015,.001,'red')

def trim(pt,wreck):
    # Formed channel viewed from inside. The upper lip splits and curls
    # backwards while the lower lip buckles toward the cabin.
    if wreck:
        bands=[
          [(-.875,0,0),(-.195,0,0),(-.163,.003,.002),(-.117,.017,.012),
           (-.082,.031,-.004),(-.061,.053,-.013),(-.044,.062,-.027)],
          [(.046,.069,-.029),(.06,.059,-.008),(.072,.043,.008),
           (.098,.018,.018),(.139,.005,.007),(.197,0,0),(.875,0,0)]]
    else:bands=[[(-.875,0,0),(.875,0,0)]]
    for seq in bands:
        for mat,profile in [(T,[(0,0),(.013,0),(.013,.039),(.008,.043),(0,.043)]),
                           (S,[(.013,.005),(.015,.005),(.015,.011),(.013,.011)])]:
            rows=[]
            for z,u,v in seq:
                row=[]
                for x,y in profile:
                    curl=1-y/.059
                    tear=(y-.018)*sin(190*y)*.54 if abs(z)<.048 else 0
                    row.append(pt(x+u*curl,y+v*curl,z+tear))
                rows.append(row)
            sweep('Pod | torn return' if wreck else 'Pod | return edge',rows,mat,False,0)
    if wreck:
        # Jagged tabs, still attached at their roots.
        for i,(z,sgn) in enumerate([(-.063,1),(.062,-1),(.076,-1)]):
            y=.009*i
            sweep('Pod | bare fracture',[
              [pt(x+dx,y+dy,h+dz) for dx,dy,dz in
               [(0,0,0),(.004,0,0),(.004,w,.003),(0,w,.003)]]
              for x,h,w in [(.043-.01*i,z,.011),(.058-.006*i,z+sgn*.017,.009),
                            (.069-.005*i,z+sgn*(.042-.007*i),.003)]],S,False,0)

def breach(p,dp,turn):
    # Inside face near the torn lock. The decal only covers this corner.
    sheet('Pod | scraped enamel',dp(.06475,-.444,-.055),(.0004,.42,.42),
          'POD03_Damage','+X',rot=turn).visible_shadow=False
    block('Pod | latch pocket',dp(.058,-.672,-.085),(.017,.046,.122),K,.005,turn)
    block('Pod | sheared root',dp(.068,-.682,-.085),(.019,.038,.042),S,.004,turn@RX(.12))
    for i in range(4):
        block('Pod | sheared web',dp(.071,-.702,-.101+i*.01),
              (.022,.009+.004*i,.008),T if i%2 else S,0,turn@R(.1*i))
    block('Pod | strike recess',p(.369,-1.382,1.03),(.065,.037,.099),K,.008)
    block('Pod | strike',p(.401,-1.38,1.03),(.016,.042,.054),S,.004,R(-.31))
    name='SM_Eco_SnappedBolt'
    group(name)
    # An 112 mm rectangular slide lying on the sole, 150 mm clear of the sill.
    pos=p(.557,-1.189,.0115)
    pivot(name,pos)
    rot=R(.488)
    def at(x,y,z):return pos+rot@Vector((x,y,z))
    block('Privacy | broken slide',at(.006,0,.015),(.100,.039,.025),S,.006,rot)
    block('Privacy | guide',at(-.037,0,.015),(.031,.05,.03),D,.006,rot)
    block('Privacy | tongue',at(-.054,0,.015),(.012,.039,.027),T,.003,rot)
    block('Privacy | slot',at(.006,0,.0275),(.044,.012,.001),D,0,rot)
    for j in range(5):
        block('Privacy | torn spline',at(.056,-.015+.0075*j,.015),
              (.008+.003*(j*3%5),.007,.022),T if j%2 else S,0,rot@RY(.21-.1*j))
    stats['snapped_bolt_ENU_m']=list(pos)
    group('SM_Eco_Pod03Spill')
    # One wipe crossing three surfaces with different heights. Keep the ID clear.
    for x,z,w,u,v in [(-.416,-.1794,.827,0,.424),(.178,.0479,.334,.424,.595),(.736,.01191,.78,.595,1)]:
        sheet('Pod | wipe',p(x,-.838,z),(w,.478,.0005),'WipedBloodDecal',
              '+Z',(u,0,v,1)).visible_shadow=False

def refit(num):
    base_pod(num)
    opened=num in (1,3)
    wreck=num==3
    shell='SM_Eco_Pod%02d'%num if opened else 'SM_Eco_PodShell'
    door=shell+'Door' if opened else shell
    anchor=Vector((X+(-4.8 if num<5 else 4.8),-7.8-3.2*((num-1)%4),H+.18))
    Q=R(0 if num<5 else pi)
    def p(x,y,z):return anchor+Q@Vector((x,y,z))
    turn=Q@R(.074)@RX(-.027) if wreck else Q
    hinge=p(.144,{1:.41,3:.024}.get(num,-.693),1.115)
    if opened:pivot(door,hinge)
    def dp(x,y,z):return hinge+turn@Vector((x,y,z))
    old=p(.144,{1:.653,3:-.281}.get(num,-.693),1.115)
    delta=turn@(Q@R(.126)@RX(-.048) if wreck else Q).transposed()
    # Replace all of the former hatch hardware, including the old wall reader.
    for o in list(bpy.data.objects):
        if o.get('pod')!=num:continue
        key=o.name.split('.')[0]
        if (o.users_collection[0].name in ['SM_Eco_SnappedBolt','SM_Eco_Pod03Spill'] or
            key in ['Hatch | handwheel','Hatch | spoke','Hatch | lock','Hatch | impact',
                    'Pod | lamp' if abs(o.location.x-anchor.x)<.1 else '',
                    'Pod | status','Pod | lock insert','Pod | return']):
            hub3.remove(o)
        elif key.startswith('Hatch |'):
            o.location=hinge+delta@(o.location-old)
            o.rotation_euler=(delta@o.rotation_euler.to_matrix()).to_euler()
        elif key=='Pod | foil':
            water(o)
        elif key=='Pod | jamb' and abs(o.location.y-anchor.y)<.1:
            # Pocket return stops short of both latch faces.
            o.location=p(.024,.051,1.103)
            for v in o.data.vertices:v.co.x*=.026/.292
        elif key=='Pod | service chase':
            o.location=p(.325,.778,1.138)
            for v in o.data.vertices:v.co.y*=1.459/1.516
        elif key=='Pod | monocoque':
            # Clear the interior lever on the six closed shells.
            o.location=p(2.518,0,1.24)
            for v in o.data.vertices:v.co.x*=4.479/4.573
    before=set(bpy.data.objects)
    group(shell)
    block('Pod | sliding pocket',p(.009,.764,1.107),(.028,1.406,1.961),W,.021,Q)
    for i in range(6):
        block('Pod | return vent',p(-.006,1.012,.598+i*.041),(.004,.389,.018),D,0,Q)
    if opened:furnishings(p)
    if wreck:trim(lambda x,y,z:p(.39+x,-1.38-y,1.03+z),True)
    group(door)
    trim(lambda x,y,z:dp(.0505+x,-.6945+y,-.085+z),wreck)
    if wreck:breach(p,dp,turn)
    latch(num,dp,turn)
    for o in set(bpy.data.objects)-before:o['pod']=num

def install():
    skin('PodWater')
    hub3.badge=badge
    hab3.pod=refit
