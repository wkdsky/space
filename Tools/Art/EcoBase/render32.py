'''One Cycles process. Write only the four named proof sheets.'''
import sys,io,struct
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io32 import *
def assemble(i,pics=None):
    from PIL import Image,ImageFont,ImageDraw
    if pics is None:
        f=sys.stdin.buffer
        pics=[]
        while header:=f.read(4):
            size,=struct.unpack('<I',header)
            pics.append(Image.open(io.BytesIO(f.read(size))).convert('RGB'))
    white='#eef2ed';blue='#96d2db';gold='#ffad63';grey='#7193a3'
    accent=['#ff812f','#469dff','#ffdb48']
    if i==1:
        title='科研区   /   工具延伸舱'
        sub='TOOL ANNEX     /     WEST WALL + NORTH WALL'
        rows=[[(pics[0],'01     主厅入口','ENTRY')],[(pics[1],'02     正面','FRONT'),(pics[2],'03     斜前方','45°')]]
    elif i==2:
        title='中枢左主控台   /   嵌入式玻璃指示灯'
        sub='PILOT LAMPS     /     Ø 65 mm'
        rows=[[(pics[0],'断电   /   灭灯','OFF     A   ·   B   ·   C')],[(pics[1],'三线供电   /   亮灯','ON      A   ·   B   ·   C')]]
    elif i==3:
        title='室外双联汇流箱   /   通电指示灯'
        sub='LINE OK     /     左侧排线区     +     右侧外门'
        rows=[[(pics[3*j+n],k+'     /     '+('断电' if not j else '供电'), 'OFF' if not j else 'ON') for n,k in enumerate('ABC')] for j in range(2)]
    else:
        title='科研区   /   冰冻静滞柱'
        sub='CRYOBANK     /     BM     ·     R4A.2'
        rows=[[(pics[0],'B1      /      B2      /      B3      /      BM','SOL 188.04')],
              [(pics[1],'BM   /   冰冻幼体','IN SITU'),(pics[2],'图鉴终端','GUIDE'),(Image.open(card).convert('RGB').resize((944,944),Image.Resampling.LANCZOS),'BM   /   图鉴原图','04 / 04')]]
    gap=32;margin=48
    w=sum(pic.width for pic,_,_ in rows[0])+gap*(len(rows[0])-1)
    h=170+sum(94+r[0][0].height for r in rows)+48
    sheet=Image.new('RGB',(w+2*margin,h),'#0d1921')
    draw=ImageDraw.Draw(sheet)
    def text(x,y,t,size,col=white,zh=False,anchor='lm'):
        font=ImageFont.truetype('C:/Windows/Fonts/'+('msyhbd.ttc' if zh else 'consolab.ttf'),size)
        draw.text((x,y),t,col,font=font,anchor=anchor)
    text(margin,47,'MARS    /    ARES 07      +      ECOLOGY BASE',29,blue)
    text(w+margin,47,'R3.2      /      0%d    OF    04'%i,29,blue,False,'rm')
    text(margin,115,title,52,white,True)
    text(margin+w,117,sub,31,gold,i==3,'rm')
    draw.line((margin,166,w+margin,166),'#435965',3)
    y=170
    for r,row in enumerate(rows):
        x=margin
        for j,(pic,cap,code) in enumerate(row):
            stripe=accent[j] if i==3 else (gold if i==2 and r else blue)
            draw.rectangle((x,y+33,x+7,y+65),stripe)
            text(x+30,y+48,cap,34,white,True)
            text(x+pic.width,y+50,code,32,stripe,False,'rm')
            sheet.paste(pic,(x,y+94))
            x+=pic.width+gap
        assert x-gap==w+margin
        y+=94+row[0][0].height
    sheet.save(plates[i-1],compress_level=3)
def render(ids):
    import bpy
    from mathutils import Vector as V,Matrix as M
    from math import radians,sin,cos
    from build32 import desk,rz
    d=json.loads(report.read_text('utf8'))
    if Path(bpy.data.filepath)!=master or bpy.data.objects.get('Proof fill'):
        bpy.ops.wm.open_mainfile(filepath=str(master),load_ui=False)
    s=bpy.context.scene
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='OPTIX';prefs.refresh_devices()
    for dev in prefs.devices:dev.use=dev.type=='OPTIX'
    print('Device',[(dev.name,dev.use) for dev in prefs.devices],flush=True)
    assert any(dev.use for dev in prefs.devices)
    s.render.engine='CYCLES'
    s.cycles.device='GPU'
    s.cycles.use_denoising=True;s.cycles.denoiser='OPENIMAGEDENOISE'
    s.cycles.max_bounces=5;s.cycles.sample_clamp_indirect=5;s.cycles.adaptive_threshold=.04
    s.render.use_persistent_data=True
    s.render.film_transparent=False
    s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGB'
    s.render.resolution_percentage=100
    cam=s.camera;cam.data.clip_start=.006;cam.data.type='PERSP'
    cam.data.sensor_width=36;cam.data.sensor_fit='HORIZONTAL'
    s.world.node_tree.nodes['Horizon angle'].inputs[1].default_value=0
    haze=bpy.data.materials['MI_Eco_mars'].node_tree.nodes['Exterior haze']
    haze.inputs[1].default_value=77;haze.inputs[2].default_value=178
    bpy.data.objects['Sun'].rotation_euler=V((-11,46,-83)).to_track_quat('-Z','Y').to_euler()
    for ob in s.objects:
        if ob.type=='MESH' and ob.users_collection[0].name.startswith('Scale'):ob.hide_render=True
    def area(pos,aim,w,size,color=(.80,.91,1)):
        l=bpy.data.lights.new('Proof fill','AREA')
        l.shape='DISK';l.energy=w;l.size=size;l.color=color
        o=bpy.data.objects.new('Proof fill',l)
        s.collection.objects.link(o);o.location=pos
        o.rotation_euler=(V(aim)-V(pos)).to_track_quat('-Z','Y').to_euler()
    def on(power):
        for k in 'ABC':
            nt=bpy.data.materials['MI_Eco_Lamp'+k].node_tree
            nt.nodes['Line power'].outputs[0].default_value=power
    def frame(pos,aim,lens,w,h,exposure=0,samples=20,up=None):
        cam.location=pos
        cam.rotation_euler=(V(aim)-V(pos)).to_track_quat('-Z','Y').to_euler()
        if up is not None:
            z=(V(pos)-V(aim)).normalized()
            x=up.cross(z).normalized()
            cam.rotation_euler=M((x,z.cross(x),z)).transposed().to_euler()
        cam.data.lens=lens
        s.render.resolution_x=w;s.render.resolution_y=h
        s.view_settings.exposure=exposure
        s.cycles.samples=samples
        s.render.filepath=str(dest)
        print('VIEW',i,len(frames)+1,w,h,flush=True)
        bpy.ops.render.render(write_still=True)
        raw=dest.read_bytes()
        frames.append(struct.pack('<I',len(raw))+raw)
    for i in ids:
        dest=plates[i-1];frames=[]
        with writing([dest]):
            if i==1:
                area((22.68,8.95,5.99),(21.24,10.33,3.52),188,3.6)
                area((23.45,9.9,5.9),(23.25,11.72,3.95),84,1.9,(1,.88,.72))
                area((21.74,6.04,5.99),(20.34,8.11,3.68),126,2.8)
                for j,v in enumerate(d['tool_annex_layout']['visibility']):
                    frame(v['eye_ENU_m'],v['target_ENU_m'],v['lens_mm'],2656 if not j else 1312,1360 if not j else 1220,.12,26)
            elif i==2:
                def p(x,y,z):return desk@V((x,y,z))
                area(p(-1.79,-.38,1.60),p(-1.28,-.162,.98),8.7,.63,(1,.86,.68))
                area(p(-.66,-.29,1.52),p(-1.32,-.17,.98),6.8,.49)
                for power in (0,1):
                    on(power)
                    frame(p(-1.28,-.907,1.846),p(-1.28,-.187,.978),46,2320,874,-.47,24)
            elif i==3:
                # One bay open, one closed. Preserve the saved hinge poses in the master.
                cams=[]
                for k in 'ABC':
                    for j in (1,2):
                        o=next(o for o in s.objects if o.name.startswith('Swing | '+k+'-'+str(j)))
                        r=o.rotation_euler.to_matrix()@rz(-o['swing_deg'])
                        o.rotation_euler=(r@rz(-55 if j==1 else 0)).to_euler()
                    origin=o.location-r@V((.822,-.452,1.24))
                    def q(x,y,z):return origin+r@V((x,y,z))
                    cams.append((q(1.19,-3.41,1.90),q(1.064,-.37,1.82),47,r.col[2].copy()))
                    area(q(1.18,-2.31,2.51),q(1,-.44,1.81),53,1.94)
                for power in (0,1):
                    on(power)
                    if power:
                        # Show the repaired position of the three tripped C breakers only in this proof.
                        for ob in bpy.data.collections['SM_Eco_CombinerBody'].objects:
                            if ob.active_material and ob.active_material.name=='MI_Eco_red':
                                if ob.name.startswith('RCD | trip lever'):
                                    ob.location+=r.col[2]*.098
                                    ob.rotation_euler=(r@M.Rotation(-.3,3,'X')).to_euler()
                                    ob.active_material=bpy.data.materials['MI_Eco_black']
                                elif ob.name.startswith('RCD | pilot'):
                                    ob.active_material=bpy.data.materials['MI_Eco_cyan']
                    for pos,aim,lens,up in cams:
                        frame(pos,aim,lens,1152,652,-.24,20,up)
            else:
                hidden={'RelayDesk','Handset','LabChair','LabChair@2','Island','GloveBox','Microscope','SampleStand','DrillSamples'}
                for o in s.objects:
                    if o.type=='MESH' and (o.get('cut')=='lab' or o.users_collection[0].name[7:] in hidden):o.hide_render=True
                area((30.8,2.53,5.8),(30.8,2.53,2.2),288,4.3,(.7,.93,1))
                frame((30.76,-2.5,4.19),(30.76,4.25,3.94),29,2896,1360,-.08,36)
                center=V(d['specimen_delta']['BM']['center_ENU_m'])
                frame(center+V((-.94,-2.44,.52)),center,60,944,944,-.34,40)
                def g(r):return V((38.642+r*cos(-.544),r*sin(-.544),3.994))
                frame(g(.40),g(3.16),55,944,944,-.52,24)
            subprocess.run(['python','-B','-X','utf8',str(Path(__file__).resolve()),'sheet',str(i)],input=b''.join(frames),check=True)
            print('SHEET',dest,flush=True)
if __name__=='__main__':
    if 'sheet' in sys.argv:assemble(int(sys.argv[-1]))
    else:
        # Resume interrupted sheet production without rendering completed panels again.
        render([i for i,p in enumerate(plates,1) if not p.exists() or struct.unpack('>II',p.read_bytes()[16:24])[0] != [2752,2416,3616,2992][i-1]])
