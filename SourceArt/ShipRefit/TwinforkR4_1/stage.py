S.world=bpy.data.worlds.new('Wind tunnel');S.world.use_nodes=True
bg=next(n for n in S.world.node_tree.nodes if n.type=='BACKGROUND')
bg.inputs[0].default_value=(.1,.15,.23,1)
def light(n,p,t,w,h,pow,c):
    a=bpy.data.lights.new(n,'AREA');a.energy=pow*1e6;a.shape='RECTANGLE';a.size=w;a.size_y=h;a.color=c
    o=obj(n,a);o.location=p;o.rotation_euler=(V(t)-V(p)).to_track_quat('-Z','Y').to_euler()
    return o
group('Studio')
light('Silk',(450,-530,1330),(0,0,30),1280,450,19,(.91,.96,1))
light('Edge',(-943,210,1090),(0,0,40),1350,169,16,(.71,.84,1))
light('Strip',(390,1440,626),(0,0,0),1210,116,10,(.94,.975,1))
light('Fill',(1370,375,330),(60,0,40),780,590,8,(1,.89,.81))
light('Rear',(-1460,-460,510),(-600,0,0),1030,320,9,(.92,.96,1))
light('Bounce',(1200,-350,-95),(0,0,-100),620,94,2.4,(.5,.71,1))
group('Practical')
light('Dash',(103,0,157),(0,0,151),127,18,.228,(.08,.69,1))
for s in (-1,1):
    light('Seat',(57,s*91,175),(13,s*48,150),32,13,.11,(1,.29,.093))
    light('Core',(-626,s*520,21),(-700,s*520,21),105,105,.155,(.065,.41,1))
light('Headliner',(64,0,195),(-8,0,160),128,26,.17,(.82,.94,1))
group('Apron')
disc((0,0,-202),Z,140000,20,'floor',0,128)
# Tangent cyclorama for the close-up cameras.
group('Cove')
prof=[(3170,-193),(3200,-192)]+[(3200+1450*sin(t*pi/2),-192+1450*(1-cos(t*pi/2))) for t in steps(40)[1:]]+[(4650,3700)]
grid('Infinity sweep',[[(r*cos(a),r*sin(a),z) for a in angles(144)] for r,z in prof],'floor',cap=False,flip=True)
C['Cove'].hide_render=C['Cove'].hide_viewport=True
group('Apron')
for r,w,m in [(877,1.7,'foil'),(884,1,'orange'),(936,2,'graphite'),(1170,2,'graphite')]:
    turn('Pad',(0,0,-192),Z,[(-.5,r),(.11,r),(.11,r+w),(-.5,r+w)],m,256,True)
for i in range(96):
    a=i*tau/96;d=X*cos(a)+Y*sin(a);v=Z.cross(d);p=898*d-192*Z
    rod(p-v*10,p+v*10,1.4,'ion' if i%8==0 else 'foil',0,8)
    if i%8==0:rod(p+d*38,p+d*3300,1,'graphite',0,6)
group('Dusk')
light('Cyan',(-414,-1200,411),(0,0,0),1000,310,27,(.037,.39,1))
light('Papaya',(-1100,678,350),(0,0,0),970,416,28,(1,.211,.036))
light('Streak',(220,1244,191),(0,0,0),920,58,5,(.044,.46,1))
u=V((.85,.527,0));v=Z.cross(u)
def wall(y,z,w,h,dist,m):
    p=-dist*u+y*v+z*Z
    grid('Cyclorama',[[p+v*a*w/2+Z*b*h/2+u*i for a,b in [(-1,-1),(1,-1),(1,1),(-1,1)]] for i in (-8,8)],m,bev=2)
wall(0,372,7800,1740,2130,'deep')
for j in [-1,1]:
    for i in range(8):
        y=j*(178+i*357);wall(y,363,350,1250,2080,'graphite')
        wall(y,0,341,11,2068,'deep')
        if i in (2,4,5):
            for k in range(2):wall(y+j*32*k,374,13-8*k,1070,2050,'ion' if j<0 else 'gold')
    light('Wall wash',-u*1450+v*1160*j+Z*235,-u*2070+v*930*j+Z*160,1050,570,9,(1,.19,.021) if j>0 else (.014,.29,1))
group('Cameras')
cam=obj('Launch',bpy.data.cameras.new('Vista'));S.camera=cam
cam.data.clip_start=1;cam.data.clip_end=45000;cam.data.sensor_fit='HORIZONTAL'
cam.location=(2190,1270,385);cam.rotation_euler=(V((0,-20,11))-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.lens=44
S.render.engine='CYCLES';S.cycles.samples=48;S.cycles.use_denoising=True;S.cycles.max_bounces=6;S.cycles.diffuse_bounces=2;S.cycles.glossy_bounces=3;S.cycles.sample_clamp_indirect=4
S.render.resolution_x=1920;S.render.resolution_y=1080;S.render.resolution_percentage=100
S.render.image_settings.file_format='PNG';S.render.image_settings.color_mode='RGB'
S.view_settings.view_transform='AgX';S.view_settings.look='AgX - Medium High Contrast';S.view_settings.exposure=-.58
for a in bpy.context.screen.areas:
    if a.type=='VIEW_3D':
        a.spaces.active.clip_end=45000;a.spaces.active.region_3d.view_distance=2170
        a.spaces.active.region_3d.view_perspective='CAMERA';a.spaces.active.shading.color_type='MATERIAL'
