import sys,struct
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io21 import *
import bpy
from mathutils import Vector
from math import *
shots={
'1':((34,-148,104),(-20,-10,0),37.6),
'2':((-13,10,200),(-13,10,0),176),
'3':((0,-10.58,9.56),(0,-.76,4.91),10.4),
'4':((4.6,-8.61,11.25),(0,0,7.9),16.2),
'4b':((1.78,-5.42,3.31),(1.79,-3.89,.984),38),
'4c':((2.97,-1.24,-.85),(3.76,1.46,-4.85),18),
'5':((-.53,2.32,5.57),(0,-1.12,5.4),11.6),
'6':((-51,14.8,20.5),(-24.7,-5,5.12),29),
'7':((-50,9,34),(-25.2,-5.2,3.8),34),
'8':((43,-21,15.25),(29.0,.05,5.56),24.7),
'9':((20,-30,24.5),(29.6,1.59,5.25),35),
'9b':((23.25,5.15,5.86),(22.4,11.8,5.1),22),
'12w':((-12.64,-9.26,10.07),(-17.23,0,5.97),26),
'12e':((12.64,-9.26,10.07),(17.23,0,5.97),26),
'12wi':((-26.4,1.76,5.90),(-19.44,1.02,5.09),23),
'12ei':((25.86,-2.42,5.64),(20.31,2.45,5.03),18),
}
def render(numbers,draft):
    data=json.loads(report.read_text(encoding='utf8'))
    bpy.ops.wm.open_mainfile(filepath=str(master))
    s=bpy.context.scene;cam=s.camera
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='OPTIX';prefs.refresh_devices()
    for d in prefs.devices:d.use=d.type=='OPTIX'
    print('OPTIX',[(d.name,d.use) for d in prefs.devices],flush=True)
    s.cycles.device='GPU';s.cycles.use_denoising=True;s.cycles.denoiser='OPENIMAGEDENOISE'
    s.cycles.max_bounces=5;s.cycles.adaptive_threshold=.042
    s.render.use_persistent_data=True
    haze=bpy.data.materials['MI_Eco_mars'].node_tree.nodes['Exterior haze']
    shots.update(data['solar']['cameras'])
    base={o:o.hide_render for o in s.objects}
    groups={4:['4','4b','4c'],9:['9','9b'],10:['array','cells','rear','cabinet'],12:['12w','12e','12wi','12ei']}
    with writing([png(i) for i in numbers]):
        for i in numbers:
            clips=[]
            for k in groups.get(i,[str(i)]):
                print('SHOT',i,k,flush=True)
                pt,aim,lens=shots[k]
                if k=='rear':lens=26;aim=(aim[0],aim[1],aim[2]+.12)
                if i in (3,4,5,6,7,8,9,12) and k not in ['4b','4c']:
                    shift=3.72 if i in (3,4,5) else 2.03 if i in (6,7) else 1.52 if i in (8,9) else 2.35
                    pt=(*pt[:2],pt[2]-shift);aim=(*aim[:2],aim[2]-shift)
                s.world.node_tree.nodes['Horizon angle'].inputs[1].default_value=.305 if i==1 else .085 if i in [6,7,8,9,12] else 0
                for material in [bpy.data.materials['Review only | R5 retaining cut']]:
                    x=material.node_tree.nodes['Exterior haze']
                    for j,h in enumerate({1:(163,268),2:(500,650)}.get(i,(75,169))):x.inputs[j+1].default_value=h
                cam.location=pt;cam.rotation_euler=(Vector(aim)-Vector(pt)).to_track_quat('-Z','Y').to_euler()
                if i==2:cam.rotation_euler=(0,0,0)
                cam.data.type='ORTHO' if i==2 else 'PERSP'
                cam.data.ortho_scale=lens;cam.data.lens=lens;cam.data.clip_start=.035
                for ob,original in base.items():
                    hide=original or (i==7 and ob.get('cut')=='hab') or (k=='9' and ob.get('cut')=='lab')
                    if k=='9' and ob.name.startswith('Lab | facet ') and int(ob.name[12:14])>=7 and max((ob.matrix_world@Vector(v)).z for v in ob.bound_box)<5.51:hide=False
                    if i==4 and (ob.name.startswith('Feed') or ob.users_collection[0].name in {'SM_Eco_DeskLink','SM_Eco_Decoder','SM_Eco_TubeShell','SM_Eco_MainDesk'}):hide=True
                    if ob.users_collection[0].name.startswith('Scale') and i in (3,4) and abs(ob.location.x)<3:hide=True
                    if hide!=ob.hide_render:ob.hide_render=hide
                for j,h in enumerate({1:(163,268),2:(500,650)}.get(i,(75,169))):haze.inputs[j+1].default_value=h
                s.view_settings.exposure={'4c':.05,'rear':.67,'cabinet':.26,'9b':.42,'12ei':.21}.get(k,-.46)
                w,h={1:(2700,1392),2:(2112,1776),4:(1700,1940),5:(2240,1568),6:(2352,1512),7:(2352,1680),8:(2352,1512),9:(2400,1536),10:(1628,1100),12:(1716,1100)}.get(i,(2352,1323))
                if k=='9b':w,h=1536,896
                if k in ['4b','4c']:w,h=1360,920
                s.render.resolution_x,s.render.resolution_y=w,h
                s.render.resolution_percentage=32 if draft else 100
                s.cycles.samples=3 if draft else (30 if i in (3,4,5,6,12) else 20)
                s.render.filepath=str(png(i))
                bpy.ops.render.render(write_still=True)
                if i in groups:
                    blob=png(i).read_bytes();clips.append(struct.pack('<I',len(blob))+blob)
            if (clips or i==2) and (not draft or i!=2):
                subprocess.run(['python','-B','-X','utf8',str(Path(__file__).with_name('plates21.py')),str(i)],input=b''.join(clips),check=True)
if __name__=='__main__':
    args=sys.argv[sys.argv.index('--')+1:]
    render([int(k) for k in args if k.isdigit()] or list(range(1,11))+[12],'draft' in args)
