"""R3.1 service hardware; work on the individual assemblies, preserving their pivots."""
from math import sin, exp
import bpy
from mathutils import Matrix, Vector
import eco, lab3, solar3, solar21
from eco import rod, box, sweep, group
from r3 import face, skin


_original_spade = lab3.spade
_original_core = lab3.core
_original_combiner = solar3.combiner


def spade(x,y,i):
    _original_spade(x,y,i)
    # Keep one emission source. An independent gasket, ferrule and lens give
    # the status light a lip and avoid painting a second light beside it.
    p = lab3.p
    lens = next(o for o in eco.current.objects if o.name.startswith('Tool | green LED'))
    # Centre of the 361,875 seat inside the UV crop (0,.532,.455,1).
    led_x=x+.130*(361/1024/.455-.5)
    led_z=2.21+.157*((1-875/1024)/.468-.5)
    lens.location=p(led_x,y-.102,led_z)
    lens.scale=(.88,.88,.52)
    lens.active_material=eco.mats['ProbeLED']
    lens['state']='ready'
    rod('Tool | lens gasket',p(led_x,y-.0929,led_z),p(led_x,y-.096,led_z),.0176,'black',20)
    rod('Tool | lens ferrule',p(led_x,y-.096,led_z),p(led_x,y-.0999,led_z),.0141,'steel',20)
    for s in (-1,1):
        for h in (2.14,2.28):
            rod('Tool | bezel rivet',p(x+s*.057,y-.093,h),p(x+s*.057,y-.094,h),.003,'titan',8)


def warped_fin(i,center,rot):
    # Twelve cross-sections buckle near the fault while the root of each fin
    # stays bonded to the casing. Map each wall to the slag strip on UV0.
    rows=[]
    for j in range(12):
        u=j/11
        z=-.0075+u*.119
        heat=exp(-((i-4.2)/2.5)**2-((u-.46)/.34)**2)
        offset=.0054*heat*sin(8*u+.55*i)
        x=.018+i*.018
        y=-.137+heat*(.0032*sin(7*i+14*u)-.002)
        edge=.0035-.0013*heat*sin(4*i+22*u)
        rows.append([(x-.0035,-.126,z),(x-edge+offset,y,z),
                     (x+edge+offset,y,z),(x+.0035,-.126,z)])
    ob=sweep('Core | fused exchanger',rows,'CoreBurnt',False,0)
    eco.place(ob,center,rot)
    me=ob.data
    uv=me.uv_layers.new(name='UV0')
    for poly in me.polygons:
        for k in poly.loop_indices:
            j,corner=divmod(me.loops[k].vertex_index,4)
            if poly.index<44:
                u=.04+i*.085+j*.024
                v=.018+.021*corner
            else:
                u=.04+i*.085+.027*(corner>1)
                v=.022+.031*(corner in (1,2))
            uv.data[k].uv=u,v


def core(center,rot=lab3.J,burnt=False):
    if not burnt:
        return _original_core(center,rot,False)
    def q(x,y,z):
        return Vector(center)+rot@Vector((x,y,z))
    black='black'
    burnt_skin='CoreBurnt'
    box('Core | cassette',q(0,.035,0),(.397,.29,.296),black,.022,rot)
    plate=box('Core | dielectric plate',q(0,-.116,0),(.388,.021,.291),burnt_skin,.008,rot)
    face(plate,'-Y',(0,0,1,.75))
    for i in range(8):
        warped_fin(i,center,rot)
    for s in (-1,1):
        box('Core | keyed catch',q(s*.132,-.141,-.072),(.032,.047,.055),black,.005,rot)
        rod('Core | lock screw',q(s*.132,-.164,-.072),q(s*.132,-.168,-.072),.011,black,8)
        box('Core | status',q(s*.163,-.128,.089),(.015,.006,.027),black,0,rot)
        box('Core | terminal',q(s*.13,.176,0),(.056,.011,.087),'titan',0,rot)
    grip=rod('Core | scorched extraction loop',q(-.118,-.158,-.071),q(.118,-.158,-.071),.015,burnt_skin,24)
    lab3.arc(grip,(0,.765,1,.88))


def identify(pivot):
    # Coordinates relative to the base of the left cabinet.
    rot=pivot.to_3x3()
    p=lambda x,y,z:pivot@Vector((x,y,z))
    for j,col in enumerate(('SM_Eco_CombinerDoor','SM_Eco_Substation_C')):
        active=group(col)
        leaf=next(o for o in active.objects if o.name.startswith('Swing | C-'+str(j+1)))
        # The transfer follows the hinge in either door state.
        old=next(o for o in active.objects if o.parent==leaf and o.name.startswith('ID'))
        bpy.data.objects.remove(old,do_unlink=True)
        patch=box('Door | stencilled C / 0'+str(j+1),(.644,-.033,.295),(.829,.004,.24),'CombinerID',0)
        patch.parent=leaf
        face(patch,'-Y',(.008,j*.5+.206,.992,j*.5+.492))
        active=group('SM_Eco_CombinerBody' if not j else col)
        if not j:
            old=next(o for o in active.objects if o.name.startswith('Ceramic transfer')
                     and (o.location-p(0,-.197,2.022)).length<.01)
            bpy.data.objects.remove(old,do_unlink=True)
        badge=box('Bus | transfer C / 0'+str(j+1),p(j*1.506+.046,-.197,2.033),
                  (.643,.003,.101),'CombinerID',0,rot)
        face(badge,'-Y',(.008,j*.5+.007,.992,j*.5+.176))
    def shot(x,y,z,tx,ty,tz,lens):
        return tuple(p(x+.753,y,z)),tuple(p(tx+.753,ty,tz)),lens
    solar3.cameras['cabinet']=shot(2.48,-6.1,2.38,.55,-.27,1.22,43)
    solar3.cameras['codes']=shot(-2.84,-5.0,2.10,-.29,-.85,1.52,61)


def combiner(k,o):
    result=_original_combiner(k,o)
    if k=='C':
        identify(Matrix(solar3.pivots['SM_Eco_CombinerBody']))
    return result


def install():
    skin('CombinerID')
    led=eco.matl('ProbeLED',(.015,.98,.133),.02,.145,2.1)
    led.node_tree.nodes['Principled BSDF'].inputs['Coat Weight'].default_value=.41
    lab3.spade=spade
    lab3.core=solar3.core=solar21.core=core
    solar3.combiner=combiner
