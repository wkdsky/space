"""Cycles / OptiX, render the LOD0 meshes in the shipping file and the original SubD scene."""
from pathlib import Path
import sys,bpy,math
from mathutils import Matrix as Mat,Vector as V
here=Path(__file__).resolve().parent
args=sys.argv[sys.argv.index('--')+1:]
draft='draft' in args
def setup(old=False):
    global S,C,cam,items
    bpy.ops.wm.open_mainfile(filepath=str(here.parent/'TwinforkR4_1'/'Twinfork_R4_1.blend' if old else here/'Twinfork_R4_2.blend'))
    S=bpy.context.scene;C=bpy.data.collections;cam=S.camera
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='OPTIX';prefs.get_devices()
    for d in prefs.devices:d.use=d.type=='OPTIX'
    assert any(d.use for d in prefs.devices)
    print('OPTIX',[d.name for d in prefs.devices if d.use],flush=True)
    S.cycles.device='GPU';S.cycles.samples=4 if draft else 32
    S.cycles.adaptive_threshold=.14 if draft else .023
    S.cycles.use_denoising=True;S.render.resolution_percentage=40 if draft else 100
    S.view_settings.exposure=-.46
    S.render.image_settings.file_format='PNG'
    bg=next(n for n in S.world.node_tree.nodes if n.type=='BACKGROUND')
    bg.inputs[0].default_value=(.245,.318,.415,1)
    C['Dusk'].hide_render=True
    S.frame_set(1)
    items=[o for o in S.objects if o.get('id')]
    if not old:C['Stock skin'].hide_render=False
def lamp(p,t,w,h,power,color):
    data=bpy.data.lights.new('Panel','AREA')
    data.energy=power*1e6;data.shape='RECTANGLE';data.size=w;data.size_y=h;data.color=color
    ob=bpy.data.objects.new('Reflector',data);S.collection.objects.link(ob)
    ob.location=p;ob.rotation_euler=(V(t)-V(p)).to_track_quat('-Z','Y').to_euler()
    return ob
def view(n,p,t,l,w,h,ortho=False):
    if n not in args:return
    cam.location=p;cam.rotation_euler=(V(t)-V(p)).to_track_quat('-Z','Y').to_euler()
    cam.data.type='ORTHO' if ortho else 'PERSP'
    if ortho:cam.data.ortho_scale=l
    else:cam.data.lens=l
    S.render.resolution_x=w;S.render.resolution_y=h
    S.render.filepath=str(here/'plates'/(('draft_' if draft else '')+n+'.png'))
    bpy.context.view_layer.update()
    bpy.ops.render.render(write_still=True)
def select(test):
    for o in items:o.hide_render=not test(o,o['id'])
def equipped(o,n):return n!='SM_Mech_ForkArmor'
def standard(o,n):return (n.startswith('SM_Mech_') and not n.endswith(('MainCannon','Bays'))) or n=='SM_Ship_CentralTerminal'
def pair(n):
    view(n,(2360,1470,1030),(0,0,5),48,1700,1180)
if 'subd' in args:setup(True);pair('subd')
setup()
select(standard);pair('stock')
select(equipped)
for s,x in [(-1,-65),(1,125)]:
    lamp((x-90,1120*s,108),(x,s*640,-40),210,270,1.33,(.74,.87,1))
    lamp((x,574*s,38),(x,486*s,0),82,12,.037,(.25,.63,1))
view('hero',(2210,1380,645),(5,-40,-22),43,2560,1440)
C['Cove'].hide_render=False
view('material',(-184,-1178,85),(-65,-675,-31),54,1320,1420)
view('weapon',(245,1175,94),(125,675,-31),54,1320,1420)
view('front',(918,0,56),(302,0,21),60,2240,1260)
view('fwd',(1000,789,134),(624,520,7),61,1400,1000)
view('turret',(472,760,283),(135,520,157),65,1400,1000)
C['Apron'].hide_render=True;C['Cove'].hide_render=True
lamp((60,-70,-506),(73,0,-95),428,122,2,(.86,.93,1))
view('belly',(691,454,-317),(52,0,-94),54,1400,1000)
S.frame_set(113)
view('split',(-1030,2570,2240),(202,0,-17),48,2304,1458)
lamp((65,-105,185),(540,0,56),268,90,1.53,(.74,.86,1))
view('tail',(-135,244,207),(562,0,58),49,1152,729)
view('bay',(300,-239,220),(-440,0,52),54,1152,729)
S.frame_set(1)
# Isolated product views use consistent scale within each assembly.
for n in ['mp','wm','terminal','comms','keel','laser','bow','shutters']:
    if n not in args:continue
    if n in ['mp','wm','shutters']:
        s=1 if n=='wm' else -1;x=125 if s==1 else -65
        select(lambda o,k:k.startswith('SM_Dock_') and o.location.y*s>0)
        if n=='shutters':
            for o in items:
                if o.hide_render:continue
                if o['id'].endswith('Door'):o.location=(x,646*s,-5)
                elif not o['id'].endswith('Mount'):o.hide_render=True
        p=(x+88*s,1180*s,72);t=(x,687*s,-21);width=384
    elif n=='terminal':
        select(lambda o,k:'Central' in k);p=(620,95,63);t=(308,0,5);width=192
    elif n=='comms':
        select(lambda o,k:'Comms' in k)
        for o in items:
            if not o.hide_render and 'Saddles' not in o.name:
                o.animation_data_clear();o.location.y-=math.copysign(84,o.location.y)
            elif 'Saddles' in o.name:o.hide_render=True
        p=(600,0,87);t=(309,0,7);width=142
    elif n=='keel':
        select(lambda o,k:'MainCannon' in k);p=(675,697,-478);t=(10,0,-89);width=620
    elif n=='laser':
        select(lambda o,k:'Laser' in k and o.location.y>0 and o.location.x>0)
        p=(405,800,273);t=(163,520,149);width=203
    elif n=='bow':
        select(lambda o,k:'Nose' in k and o.location.y>0)
        p=(878,805,124);t=(652,520,4);width=195
    view(n,p,t,width,840,650,True)

# R2 hardware is embedded in the R4.1 comparison collections. Reuse its original materials.
if any(a.startswith('legacy') for a in args):
    setup(True)
    for col in S.view_layers[0].layer_collection.children:
        if col.name.startswith('FIT   /'):col.exclude=False;col.collection.hide_render=False
    C['Apron'].hide_render=True
    lamp((35,1120,108),(125,640,-40),210,270,1.33,(.74,.87,1))
    for name,p,t,size,prefix,idx in [
        ('legacyDock',(213,1180,72),(125,687,-21),384,'SM_Dock_Weapon','.001'),
        ('legacyTerminal',(620,95,63),(308,0,5),192,'SM_Ship_Central','.001'),
        ('legacyLaser',(405,800,273),(163,520,149),203,'SM_Laser_','.003'),
        ('legacyBow',(878,805,124),(652,520,4),195,'SM_Nose_','.002')]:
        for o in S.objects:
            if o.type not in ('CAMERA','LIGHT'):o.hide_render=not (o.name.startswith(prefix) and o.name.endswith(idx))
        view(name,p,t,size,840,650,True)
