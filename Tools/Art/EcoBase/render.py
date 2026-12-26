"""Run in Blender background from repository root. Arguments after -- are shot numbers."""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io_r2 import *
import bpy
from mathutils import Vector
from math import *
shots={
1:((45,-162,153),(-16,6,-1),43),
2:((0,5,185),(0,5,0),180),
3:((0,-10.26,5.92),(0,-.28,1.05),12.6),
4:((5.47,-8.24,4.14),(0,0,5.48),15.4),
5:((-.53,2.32,1.85),(0,-1.12,1.68),11.6),
6:((-49,-13,15.8),(-24.6,13.9,2.35),29),
7:((-33,-8,32),(-25.4,14.46,1.15),29),
8:((48.6,-16.2,15.8),(24.5,11,4.6),30),
9:((36,-16.6,29),(26.1,12.4,2.4),31),
10:((-44.5,17.7,5.9),(-35.5,31.,-.91),27)}
def render(indices,draft):
    bpy.ops.wm.open_mainfile(filepath=str(master))
    s=bpy.context.scene;cam=s.camera
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='OPTIX';prefs.refresh_devices()
    for d in prefs.devices:d.use=d.type=='OPTIX'
    s.cycles.device='GPU';s.cycles.use_denoising=True;s.cycles.denoiser='OPENIMAGEDENOISE'
    s.cycles.max_bounces=4;s.cycles.adaptive_threshold=.05
    s.render.use_persistent_data=True
    with writing([png(i) for i in indices]):
        for i in indices:
            print('SHOT',i,flush=True)
            pt,aim,lens=shots[i]
            cam.location=pt;cam.rotation_euler=(Vector(aim)-Vector(pt)).to_track_quat('-Z','Y').to_euler()
            if i==2:cam.rotation_euler=(0,0,0)
            cam.data.type='ORTHO' if i==2 else 'PERSP'
            cam.data.ortho_scale=lens;cam.data.lens=lens;cam.data.clip_start=.045
            for ob in s.objects:
                hide=(i==7 and ob.get('cut')=='hab') or (i==9 and ob.get('cut')=='lab')
                if i==4 and ob.name.startswith("Feed"):hide=True
                if i==4 and ob.users_collection[0].name in {"SM_Eco_Decoder","SM_Eco_TubeShell","SM_Eco_MainDesk"}:hide=True
                if i==10 and (ob.name.startswith('Hab |') or ob.users_collection[0].name.startswith('SM_Eco_Hab')):hide=True
                if ob.users_collection[0].name.startswith('Scale') and i in (3,4) and abs(ob.location.x)<3:hide=True
                if hide!=ob.hide_render:ob.hide_render=hide
            s.render.resolution_x,s.render.resolution_y=(1800,1500) if i==2 else (1920,1080)
            if i==4:s.render.resolution_x,s.render.resolution_y=1560,1740
            if i==5:s.render.resolution_x,s.render.resolution_y=1920,1344
            s.render.resolution_percentage=38 if draft else 100
            s.cycles.samples=3 if draft else (32 if i in (3,4,5,6) else 16)
            if i==10:
                # The secondary angle looks under the trunnions from the maintenance aisle.
                cam.location=(-46.45,38.11,-3.13)
                cam.rotation_euler=(Vector((-44.72,35.1,-2.91))-cam.location).to_track_quat('-Z','Y').to_euler()
                cam.data.lens=28
                s.view_settings.exposure=1.05
                s.render.filepath=str(png(i))
                bpy.ops.render.render(write_still=True)
                inset=png(i).read_bytes()
                s.view_settings.exposure=-.47
                cam.location=pt;cam.rotation_euler=(Vector(aim)-Vector(pt)).to_track_quat('-Z','Y').to_euler()
                cam.data.lens=lens
            s.render.filepath=str(png(i))
            bpy.ops.render.render(write_still=True)
            if i==10:
                subprocess.run(['python','-B',str(Path(__file__).with_name('plates.py')),'detail'],input=inset,check=True)
    if 2 in indices and not draft:
        subprocess.run(['python','-B','-X','utf8',str(Path(__file__).with_name('plates.py')),'map'],check=True)
if __name__=='__main__':
    args=sys.argv[sys.argv.index('--')+1:]
    render([int(x) for x in args if x.isdigit()] or list(range(1,11)),'draft' in args)
