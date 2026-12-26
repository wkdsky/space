import sys,struct
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io31 import *
import bpy
from mathutils import Vector,Matrix
from math import *
shots={
'3':((0,-10.58,5.84),(0,-.76,1.19),10.4,3200,1800),
'6':((-6.48,-7.18,2.65),(-4.73,-4.03,1.29),27,2632,1580),
'7':((-37.5,8.5,10.3),(-26.15,.30,2.30),27,2700,1740),
'7b':((-25.7,-.68,5.15),(-26,.403,2.59),32,1344,1216),
'9':((-26.6,-20.,5.2),(-29.28,-14.2,2.60),33,2688,1728),
'10':((22,-30,23),(30.55,2.3,3.51),39,3104,1832),
'10c':((31.83,-.93,4.34),(30.77,-4.6,3.41),19,1600,944),
'11':((33.2,-8.,7.42),(30.79,2.,3.65),31,2816,1664),
'14':((44,-21,12.45),(30,.05,3.79),25,3024,1780)}
shots['4']=shots['3']
shots.update({
'6b':((-30.267,-15.413,2.142),(-30.293,-15.269,1.883),29,1584,992),
'6c':((-10.4,-1.06,1.64),(-14.25,-.17,.31),29,1456,740),
'7c':((-29.81,-3.22,3.217),(-29.845,-4.27,3.197),34,1456,744),
'8':((-26.85,-14.7,5.87),(-28.94,-7.8,2.84),35,2688,1728),
'8b':((-30.51,-8.29,3.035),(-31.065,-7.985,2.90),50,1200,960),
'8c':((-31.93,-8.24,3.14),(-31.244,-7.985,2.90),52,1200,960),
'9b':((-29.77,-15.58,3.28),(-30.92,-15.039,2.46),26,1456,1256),
'9c':((-30.46,-15.205,3.07),(-31.018,-14.774,2.90),46,1456,1060),
'9d':((-30.49,-15.29,2.47),(-30.79,-15.27,1.90),38,1472,840),
'10b':((36.48,.13,4.23),(41.51,0,3.89),33,1900,1100),
'11b':((30.76,-2.5,4.19),(30.76,4.25,3.94),29,3940,1844),
'12':((22.02,6.38,4.38),(22.49,11.58,3.83),32,2240,1428),
'12s':((20.533,11.148,4.54),(20.488,11.726,4.46),51,1424,1250),
'12e':((24.55,8.536,4.035),(21.325,11.806,3.66),40,1640,1148)})
for j,k in enumerate('cdef'):
    x=27.863+j*1.921
    shots['11'+k]=((x+(-.92,-.71,.71,.80)[j],2.08,4.12),(x,4.203,3.955),
                  [47,47,48,39][j],1256,1570)
groups={6:['6','6b','6c'],7:['7','7b','7c'],8:['8','8b','8c'],9:['9','9b','9c','9d'],
        10:['10','10b','10c'],11:['11','11b','11c','11d','11e','11f'],
        12:['12','12c','12a','12b','12s','12d','12e']}
def render(numbers,draft):
    data=json.loads(report.read_text(encoding='utf8'))
    bpy.ops.wm.open_mainfile(filepath=str(master))
    s=bpy.context.scene;cam=s.camera
    for k,name in [('12a','CoreModule'),('12b','CoreBurnt')]:
        m=Matrix(data['solar']['pivots']['SM_Eco_'+name])
        shots[k]=(m@Vector((.02,-.735,.067)),m@Vector((0,-.025,0)),46,1152,1024)
    shots['12c']=(*data['solar']['cameras']['cabinet'],1896,1212)
    shots['12d']=(*data['solar']['cameras']['codes'],1656,1120)
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='OPTIX';prefs.refresh_devices()
    for d in prefs.devices:d.use=d.type=='OPTIX'
    print('OPTIX',[(d.name,d.use) for d in prefs.devices],flush=True)
    s.cycles.device='GPU';s.cycles.use_denoising=True;s.cycles.denoiser='OPENIMAGEDENOISE'
    s.cycles.max_bounces=5;s.cycles.adaptive_threshold=.04
    s.cycles.sample_clamp_indirect=5
    s.render.use_persistent_data=True
    haze=bpy.data.materials['MI_Eco_mars'].node_tree.nodes['Exterior haze']
    def area(pt,w,size,col=(1,.86,.69)):
        l=bpy.data.lights.new('Close bounce','AREA');l.energy=w;l.shape='DISK';l.size=size;l.color=col
        o=bpy.data.objects.new('Close bounce',l);s.collection.objects.link(o);o.location=pt
    area((-29,-8.7,5.5),175,2.8)
    area((-30.29,-15.09,3.42),32,.92,(.93,.97,1))
    area((-29,-15.4,5.5),175,2.8)
    area((30.8,2.53,5.8),288,4.3,(.7,.93,1))
    area((5.67,-5.25,3.4),107,2.5)
    area((-5,-4.22,3.7),114,3)
    # Neutral seamless support beneath isolated lodging cutaways.
    bpy.ops.mesh.primitive_plane_add(size=900,location=(-29,-10,1.688))
    studio=bpy.context.object
    studio.name='Cutaway stage';studio.hide_render=True
    mat=bpy.data.materials.new('Graphite | studio');mat.use_nodes=True
    mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value=(.061,.082,.106,1)
    mat.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value=.78
    studio.data.materials.append(mat)
    base=[(o,o.hide_render,o.users_collection[0].name,o.location.copy()) for o in s.objects if o.type=='MESH']
    for i in sorted(numbers,key=lambda i:i==4):
        if i==4:
            for o,_,_,_ in base:
                if o.get('power_screen'):
                    for n in range(len(o.data.materials)):o.data.materials[n]=bpy.data.materials['MI_Eco_ScreenOff']
                if o.get('blackout_material'):o.data.materials[0]=bpy.data.materials[o['blackout_material']]
                if o.name.startswith('Egress'):
                    emergency=o.active_material.copy()
                    emergency.name='Emergency | runway'
                    o.data.materials[0]=emergency
                    emergency.node_tree.nodes['Principled BSDF'].inputs['Emission Strength'].default_value=.96
            for m in bpy.data.materials:
                if m.name.startswith('Emergency'):continue
                bs=m.node_tree.nodes.get('Principled BSDF') if m.use_nodes else None
                if bs:bs.inputs['Emission Strength'].default_value=0
            for o in s.objects:
                if o.type=='LIGHT':
                    o.data.energy=0
            s.world.node_tree.nodes['Background'].inputs[1].default_value=.058
            for x in [-6,-3,0,3,6]:
                l=bpy.data.lights.new('Emergency','POINT');l.energy=1.35 if x==3 else 2.4 if x==6 else 5.3;l.color=(1,.103,.011);l.shadow_soft_size=.18
                o=bpy.data.objects.new('Emergency',l);s.collection.objects.link(o);o.location=(x,-5.96+.36*abs(x),.125 if x>0 else .206)
        clips=[]
        keys=groups.get(i,[str(i)])
        if draft:keys=[k for k in keys if k in sys.argv or 'all' in sys.argv]
        paths=[images/('proof_'+k+'.png') for k in keys] if draft else [png(i)]
        with writing(paths):
            if i in (10,12) and 'spades' in sys.argv:
                keys=['12','12s','12e'] if i==12 else [str(i)]
                old=png(i).read_bytes()
                clips.append(struct.pack('<I',len(old))+old)
            for k in keys:
                print('SHOT',k,flush=True)
                pt,aim,lens,w,h=shots[k]
                s.world.node_tree.nodes['Horizon angle'].inputs[1].default_value=.318 if i==1 else .1 if i in (7,10,14) else 0
                for j,v in enumerate({1:(138,253),2:(500,650)}.get(i,(77,178))):haze.inputs[j+1].default_value=v
                cam.location=pt;cam.rotation_euler=(Vector(aim)-Vector(pt)).to_track_quat('-Z','Y').to_euler()
                if i==2:cam.rotation_euler=(0,0,0)
                cam.data.type='ORTHO' if i==2 else 'PERSP'
                cam.data.ortho_scale=lens;cam.data.lens=lens;cam.data.clip_start=.009
                for ob,orig,col,loc in base:
                    hide=orig or col.startswith('Scale') or (i==7 and ob.get('cut')=='hab') or (i in (10,11,12) and ob.get('cut')=='lab')
                    if i==4 and ob.name.startswith('Beam'):hide=True
                    if i in (8,9):hide=not (ob.get('pod')==(1 if i==8 else 3) and not ob.get('pod_cut') or ob==studio)
                    if i==11 and col[7:] in ['RelayDesk','Handset','LabChair','LabChair@2']:hide=True
                    if i==11 and k!='11' and col[7:] in ['Island','GloveBox','Microscope','SampleStand','DrillSamples']:hide=True
                    if k=='10c' and col[7:] in ['Island','GloveBox','Microscope','SampleStand','DrillSamples']:hide=True
                    if k in ('12a','12b'):hide=col!='SM_Eco_Core'+('Module' if k=='12a' else 'Burnt')
                    if hide!=ob.hide_render:ob.hide_render=hide
                if i==2:
                    bpy.data.objects['Sun'].rotation_euler=Vector((-.62,.21,-.82)).to_track_quat('-Z','Y').to_euler()
                elif i!=4:bpy.data.objects['Sun'].rotation_euler=Vector((-11,46,-83)).to_track_quat('-Z','Y').to_euler()
                s.render.film_transparent=k in ('5b','12a','12b')
                s.view_settings.exposure={'4':.38,'12c':.43,'12':.26,'12s':.42,'11b':-.08,'6b':-.28,'6c':.12,'12e':.26,'12d':.36}.get(k,-.52)
                s.render.resolution_x,s.render.resolution_y=w,h
                s.render.resolution_percentage=31 if draft else 100
                s.cycles.samples=6 if draft else (42 if i==11 or k in ('9c','12s','6b') else 28 if i in (3,4,5,6,7,8,9,10,11,12) else 16)
                s.render.filepath=str(images/('proof_'+k+'.png') if draft else png(i))
                bpy.ops.render.render(write_still=True)
                if not draft and i in groups:
                    blob=png(i).read_bytes();clips.append(struct.pack('<I',len(blob))+blob)
            if not draft and (clips or i==2):
                subprocess.run(['python','-B','-X','utf8',str(Path(__file__).with_name('plates31.py')),str(i)],input=b''.join(clips),check=True)
if __name__=='__main__':
    args=sys.argv[sys.argv.index('--')+1:]
    ids=[int(k) for k in args if k.isdigit()] or [9,6,8,11,12,10,7,14,4]
    assert set(ids)<=set(groups)|{4,14}
    render(ids,False)
