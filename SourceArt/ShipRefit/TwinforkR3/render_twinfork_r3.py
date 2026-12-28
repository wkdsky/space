"""Blender -b Twinfork_R3.blend -P render_twinfork_r3.py [-- 1 4 ... draft]"""
import bpy,sys,math,numpy as np,zlib,struct
from pathlib import Path
from mathutils import Vector as V
HERE=Path(__file__).resolve().parent
OUT=HERE.parents[2]/'Saved/MenuRedesign/Round1_ShipR3'
OUT.mkdir(parents=True,exist_ok=True)
names=["01_hero_menu_angle.png","02_old_vs_new_comparison.png","03_ortho_front_side_top_rear.png","04_rear_three_quarter.png","05_closeup_cockpit.png","06_closeup_fork_gear_fuel.png","07_equipped_comparison.png"]
args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
shots=[int(i) for i in args if i.isdigit()] or list(range(1,8))
draft='draft' in args
S=bpy.context.scene;cam=S.camera;C=bpy.data.collections
prefs=bpy.context.preferences.addons['cycles'].preferences
for api in ['OPTIX','CUDA','HIP']:
    try:
        prefs.compute_device_type=api;prefs.get_devices()
        if any(d.type==api for d in prefs.devices):
            for d in prefs.devices:d.use=d.type==api
            S.cycles.device='GPU';print('TF03 GPU',api);break
    except TypeError:pass
S.cycles.samples=6 if draft else 36
S.cycles.adaptive_threshold=.09 if draft else .024
S.render.resolution_percentage=50 if draft else 100
def on(name,v):
    C[name].hide_render=not v
    C[name].hide_viewport=not v
def setup(mode='neutral',old=False,equip=False):
    for n in ['Hull','Cabin','Bridge','Gear','Propulsion','Instrument']:on(n,not old)
    on('R2',old);on('Comparison_Weapons',equip)
    on('HardpointCaps',not (old or equip))
    on('Dusk',mode=='menu');on('Apron',mode!='ortho')
    bg=next(n for n in S.world.node_tree.nodes if n.type=='BACKGROUND')
    bg.inputs[0].default_value={'ortho':(.82,.86,.93,1),'menu':(.1,.145,.23,1),'neutral':(.26,.32,.42,1)}[mode]
    S.view_settings.exposure={'ortho':-.52,'menu':-.38,'neutral':-.24}[mode]
    S.render.film_transparent=mode=='ortho'
    S.render.image_settings.color_mode='RGBA' if mode=='ortho' else 'RGB'
def view(pos,focus,lens,w=1920,h=1080,ortho=False,dof=0):
    cam.location=pos;cam.rotation_euler=(V(focus)-V(pos)).to_track_quat('-Z','Y').to_euler()
    cam.data.type='ORTHO' if ortho else 'PERSP'
    cam.data.sensor_fit='HORIZONTAL'
    if ortho:cam.data.ortho_scale=lens
    else:cam.data.lens=lens
    cam.data.dof.use_dof=dof!=0
    if dof:cam.data.dof.focus_distance=dof
    S.render.resolution_x=w;S.render.resolution_y=h
    bpy.context.view_layer.update()
    S.render.filepath=str(file)
    bpy.ops.render.render(write_still=True)
def pixels():
    im=bpy.data.images.load(str(file),check_existing=False)
    im.colorspace_settings.name='Non-Color'
    a=np.empty(im.size[0]*im.size[1]*4,dtype='f')
    im.pixels.foreach_get(a);a=a.reshape(im.size[1],im.size[0],4)[::-1]
    rgb=(a[:,:,:3]+(1-a[:,:,3:])*np.array([.955,.965,.974],dtype='f'))
    bpy.data.images.remove(im)
    return (rgb.clip(0,1)*255+.5).astype('uint8')
def sheet(a):
    def chunk(t,b):
        return struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
    h,w,_=a.shape
    file.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(b'\0'+row.tobytes() for row in a)))+chunk(b'IEND',b''))
for shot in shots:
    file=OUT/names[shot-1]
    print('TF03 shot',file,flush=True)
    if shot==1:
        setup('menu');view((2090,1370,314),(0,-34,18),44,dof=2190)
    if shot==2:
        pair=[]
        for old in (True,False):
            setup(old=old);view((2100,1450,700),(0,0,24),44,1600,960);pair.append(pixels())
        sheet(np.hstack(pair))
    if shot==3:
        setup('ortho')
        views=[]
        for pos in [(3000,0,30),(0,3000,30),(-3000,0,30)]:
            view(pos,(0,0,30),1540,1560,600,True);views.append(pixels())
        view((0,0,3000),(0,0,0),1510,1640,1800,True)
        sheet(np.hstack([np.vstack(views),pixels()]))
    if shot==4:
        setup();view((-2160,1080,583),(-130,0,10),45)
    if shot==5:
        setup();view((1060,237,264),(69,0,84),41)
    if shot==6:
        setup();view((1100,1430,121),(350,530,-2),49)
    if shot==7:
        setup(equip=True);view((1940,1520,1310),(48,0,-43),40)
