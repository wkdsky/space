"""Blender 5.2 -b --factory-startup -P build.py -- [preview | export]. No writes to the reference."""
from pathlib import Path
import json,sys,collections,itertools
dst=Path(__file__).resolve().parent
ref=dst.parent/'TwinforkR4_1'
def execute(file):
    exec(compile(file.read_text(encoding='utf8'),str(file),'exec'),globals())
src=(ref/'build.py').read_text(encoding='utf8').split('def read(')[0]
exec(src.replace('here=Path(__file__).resolve().parent','here=ref'),globals())
execute(dst/'pose.py')
def part(*args):pass  # replace the old terminal below
def update():
    bpy.context.view_layer.update()
    return bpy.context.evaluated_depsgraph_get()
def run41(name):execute(ref/(name+'.py'))
rawpipe=pipe
def pipe(pts,r,m,n='Bead',loop=False):
    step=max(1,min(7,len(pts)//20))
    if n=='Flush split':step=1
    sel=pts[::step]
    if not loop and sel[-1]!=pts[-1]:sel.append(pts[-1])
    ob=rawpipe(sel,r,m,n,loop)
    ob.data.bevel_resolution=1
    return ob
rawturn=turn
def turn(n,p,d,profile,m,k=64,loop=False,bev=0,sub=0):
    if n.startswith('Socket |'):return rawturn(n,p,d,profile,m,k,loop,bev,sub)
    return rawturn(n,p,d,profile,m,min(k,max(8,round(max(r for _,r in profile)*.65)+6)),loop,bev,sub)
run41('forks')
run41('cell')
# Keep the approved shells and shoe outline. Register the bearing centres to the live rig.
chassis=(ref/'chassis.py').read_text(encoding='utf8')
original='hip=V((x+(15 if x>0 else 17),y,-67));knee=V((x+29*d,y,-121));foot=V((x,y,-168))'
assert original in chassis
exec(chassis.replace(original,'hip=V((x,y,-62));knee=V((x,y,-132));foot=V((x,y,-172))'),globals())
run41('interface')
run41('comms')
run41('stage')
S['Frame']='cm | bow X | Blender Y = -UE Y | Z up'
for key,m in M.items():m.name='R42_'+key
update()
def obs(id):return list(next(c for n,c in C.items() if n.startswith('%02d '%id)).objects)
def center(o):return o.matrix_world@(sum([V(p) for p in o.bound_box],V())/8)
def only(id,axis=1,value=0):return [o for o in obs(id) if center(o)[axis]>value]
def hull(n):return 'SM_Mech_'+n
def dock(k,s):return 'SM_Dock_'+k+'_'+s
def laser(s):return 'SM_Laser_'+s
def nose(s):return 'SM_Nose_Recess'+s
parts={};placements=[];meta={}
# All output mesh coordinates are numerical UE local cm. The world reflection is applied once.
flipY=Mat.Diagonal((1,-1,1,1))
def add(n,obs,world=None,group='stock',relation='ship',author=None):
    if world is None:world=T()
    parts[n]=(obs,author if author is not None else world.inverted()@flipY)
    meta[n]=dict(group=group,parent=relation)
    instance(n,world,relation)
def instance(n,world,relation=None):
    placements.append((n,world,relation or meta[n]['parent']))
def custom(n,world=T(),group='equipment',relation='ship'):
    globals()['group'](n)
    add(n,layer.objects,world,group,relation,T())
def geom(objs,mat=None):
    dg=update()
    vs=[];fs=[]
    for o in objs:
        e=o.evaluated_get(dg);me=e.to_mesh()
        a=len(vs);tf=e.matrix_world if mat is None else mat@e.matrix_world
        vs.extend(tf@v.co for v in me.vertices)
        fs.extend(tuple(a+j for j in t.vertices) for t in me.loop_triangles)
        e.to_mesh_clear()
    return vs,fs
def tree(g):return BVHTree.FromPolygons(*g,all_triangles=True)
def surf(obs):return tree(geom(obs,flipY))
def head(key):return next(o for o in bpy.data.objects if o.name.startswith(key))
# Split R4.1 construction sets by pivot. Preserve the four SCS roots even where the fairings are asymmetric.
add(hull('CabinArmor'),obs(4)+obs(10),relation='cabin')
add(hull('CabinFrame'),obs(5),relation='cabin')
add(hull('ForkArmor'),obs(1)+obs(2)+obs(3))
add(hull('ForkFrame'),[o for o in obs(6) if o.name.startswith(('Manta','Ventral','Bead','Axle'))])
fixed=[o for o in obs(6) if o not in parts[hull('ForkFrame')][0]]
# Captive slideways and wear strips stay with the housing. Only the thrust plate travels.
piston=[o for o in fixed if o.name.startswith('Cradle | thrust')]
# Inset the travelling plate to pass inside the keyways, with a shaft nested in the fixed master cylinder.
for v in piston[0].data.vertices:
    v.co.y*=.84
    v.co.z=56+(v.co.z-56)*.77
group('Travel hardware')
piston.extend([rod((-610,0,56),(-481,0,56),12,'nickel',0,20),
               disc((-487,0,56),X,19,9,'graphite',0,20)])
fixed.append(rod((-611,0,56),(-488,0,56),20,'carbon',0,20))
add(hull('RearPiston'),piston,T(-560,0,35),relation='eject')
add(hull('RearCradle'),[o for o in fixed if o not in piston],T(-510,0,35))
side=only(11,1,0)
slides=sorted(heads[1][1],key=lambda o:o.name)
add(hull('CabinSocket'),only(12),T(0,-191,32)@R('Z',180),relation='cabin')
add(hull('CouplerHousing'),[o for o in side if o not in slides],T(0,-402,32)@R('Z',180))
# Head indicators are the independent locking dogs. They move with the carriage and lift 32 cm.
pins=[o for o in slides if center(o).z>51 and center(o).y<216 and o.data.materials[0]==M['orange']]
for sign in (-1,1):
    pins.extend([disc((sign*38,223,51),Z,4.1,53,'nickel',0,12),
                 disc((sign*38,223,76),Z,6.4,6,'orange',0,12)])
# The illuminated latch face is carried by the same crosshead as the two captive rods.
pins.append(box((0,219,56),(84,11,6),'graphite',1))
add(hull('CouplerPins'),pins,T(0,-209,64)@R('Z',180),relation='pin')
add(hull('CouplerSlide'),[o for o in slides if o not in pins],T(0,-402,32)@R('Z',180),relation='slide')
add(hull('CabinSocketOpposite'),[o for o in obs(12) if o not in only(12)],T(0,191,32),relation='cabin')
for key,y,z in [('CouplerHousing',402,32),('CouplerSlide',402,32),('CouplerPins',209,64)]:
    instance(hull(key),T(0,y,z))
# Dedicated rear leg contour. Pivot locations and transforms remain interchangeable with the old templates.
for x in [250,-470]:
    g=[o for o in only(8) if abs(center(o).x-x)<110]
    foot=[o for o in g if center(o).z<-157]
    shin=[o for o in g if o not in foot and (o.name.startswith('Tibia') or center(o).z<-126 or o.name.startswith('Axle') and o.dimensions.z>96)]
    upper=[o for o in g if o not in foot+shin]
    for key,a,z in [('GearUpper',upper,-62),('GearShin',shin,-132),('GearFoot',foot,-172)]:
        n=hull(key)+('Rear' if x<0 else '')
        add(n,a,T(x,-555,z),relation=key)
        instance(n,T(x,555,z))
parts[hull('ForkFrame')][0].extend(obs(7))
# Comms use the original imported geometry. Preserve local +X grab direction and the 6.4 cm device seat.
radios=obs(13)
roots=sorted([o for o in radios if o.type=='EMPTY'],key=lambda o:o.name)
plinths=[o for o in radios if o.name.startswith('Magnetic plinth')]
for i,root in enumerate(roots):
    q=flipY@root.matrix_world@flipY
    kids=[o for o in radios if o.parent==root]
    device=[o for o in kids if o.name.startswith('SM_CommsTerminal') or (root.matrix_world.inverted()@center(o)).x>7.6]
    carrier=[o for o in kids if o not in device and not o.name.startswith('Isolator')]
    if i==0:add('SM_CommsCradle',carrier,q,'equipment','cabin')
    else:instance('SM_CommsCradle',q)
    add('SM_CommsTerminal'+('' if i==0 else str(i+1)),device,q@T(6.4),'equipment','cabin')
add('SM_CommsSaddles',plinths,T(),'equipment','cabin')
execute(dst/'modules.py')
execute(dst/'reduce.py')
execute(dst/'verify.py')
if 'preview' in sys.argv or 'export' in sys.argv:execute(dst/'package.py')
