# Cycles light stage; all distances in cm.
S.world=bpy.data.worlds.new('High bay')
S.world.use_nodes=True
bg=next(n for n in S.world.node_tree.nodes if n.type=='BACKGROUND')
def light(n,p,target,size,energy,color,rig='Softboxes',height=None):
    group(rig,n)
    data=bpy.data.lights.new(n,'AREA')
    o=obj(n,data);o.location=p;o.rotation_euler=(V(target)-V(p)).to_track_quat('-Z','Y').to_euler()
    data.energy=energy*1000000;data.color=color;data.size=size
    if height:data.shape='RECTANGLE';data.size_y=height
    else:data.shape='DISK'
    return o
light('Skylight',(660,-440,1320),(0,0,12),940,22,(.93,.96,1))
light('Bounce',(1200,900,370),(0,0,60),760,10,(1,.86,.72))
light('Edge',(-800,420,1090),(-50,0,80),1030,19,(.78,.88,1),height=260)
light('Underside',(1210,-530,-90),(0,0,-80),710,3,(.61,.78,1),height=180)
light('Blue bay',(-360,-1140,480),(0,0,10),840,33,(.058,.43,1),'Dusk',340)
light('Ignition',(-980,640,430),(70,290,5),680,37,(1,.235,.048),'Dusk',460)
light('Fresnel',(440,1200,380),(0,100,0),780,8,(.2,.58,1),'Dusk',150)
light('Cockpit strip',(152,0,167),(44,0,152),125,.145,(.08,.71,1),'Instrument',16)
for j in [-1,1]:
    light('Backlight',(138,j*90,174),(84,j*61,168),36,.077,(1,.33,.085),'Instrument')
    light('Turbine',(-640,j*520,20),(-718,j*520,20),90,.23,(.02,.38,1),'Instrument')
group('Apron','Graphite deck')
box((0,0,-199),(220000,220000,14),'Deck',0)
group('Apron','Sweep')
turn((0,0,0),Z,[(-193,3470),(-186,3600),(-163,3760),(-100,3950),(10,4110),(180,4240),(390,4300),(1700,4300),(1700,4360),(-220,4360),(-220,3470)],'Deck',128)
group('Apron','Pad 03')
for r,w,m in [(875,3,'Titanium'),(880,1,'Rescue'),(909,2,'Titanium'),(1080,3,'Basalt')]:
    ring((0,0,-192),Z,r,w,.17,m,256)
for i in range(120):
    a=tau*i/120;u=X*cos(a)+Y*sin(a);v=Z.cross(u)
    if i%5!=0:
        beam(u*894-v*17-Z*192,u*894+v*17-Z*192,2,'Rescue' if i%5==1 else 'Pearl',4)
    else:
        beam(u*895-v*19-Z*193,u*895+v*19-Z*193,3,'Ice' if i%10 else 'Lamp',4)
        beam(u*911-Z*192,u*2120-Z*192,1,'Rubber',4)
# Distant wall, recessed strip practicals aligned to hero sightline
group('Dusk','Hangar  /  rear wall')
u=V((.84,.543,0));v=Z.cross(u)
def wall(y,z,w,h,dist,m):
    p=-dist*u+y*v+z*Z
    loft([[p+v*q+Z*t+u*i for q,t in [(-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2)]] for i in (-8,8)],m,0)
wall(0,400,9000,1280,1960,'Cerakote')
for j in (-1,1):
    for k in range(9):
        y=j*(150+k*300)
        wall(y,363,293,1100,1936,'Cerakote')
        wall(y+j*122,364,27,1100,1914,'Titanium')
        if k in (2,3,5):
            wall(y,374,15,1000,1908,'Ice' if j<0 else 'Amber')
            wall(y+j*42,365,4,1000,1908,'Ice' if j<0 else 'Amber')
        wall(y,-95,266,7,1904,'Ice' if j<0 else 'Amber')
    light('Wall wash',-1210*u+j*850*v+Z*130,-1900*u+j*850*v+Z*260,750,8,(1,.16,.028) if j>0 else (.03,.24,1),'Dusk')
flush()
group('Softboxes','Camera')
cam=obj('Viewfinder',bpy.data.cameras.new('Cinema'))
cam.data.clip_end=50000;cam.data.clip_start=1;S.camera=cam
S.render.engine='CYCLES';S.cycles.samples=36;S.cycles.use_denoising=True
S.cycles.max_bounces=5;S.cycles.diffuse_bounces=2;S.cycles.glossy_bounces=3
S.cycles.sample_clamp_indirect=3
S.render.resolution_x=1920;S.render.resolution_y=1080;S.render.resolution_percentage=100
S.render.image_settings.file_format='PNG';S.render.image_settings.color_mode='RGB'
S.view_settings.view_transform='AgX'
S.view_settings.look='AgX - Medium High Contrast'
S.view_settings.exposure=-.38
bg.inputs[0].default_value=(.1,.145,.23,1)
cam.location=(2090,1370,314)
cam.rotation_euler=(V((0,-34,18))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.lens=44
cam.data.dof.use_dof=True;cam.data.dof.focus_distance=2190;cam.data.dof.aperture_fstop=.46
# Blender units are cm. Adjust lens aperture for the physical scene scale.
cam.data.dof.aperture_fstop=.026
for a in bpy.context.screen.areas:
    if a.type=='VIEW_3D':
        a.spaces.active.clip_end=50000
        a.spaces.active.region_3d.view_distance=2120
        a.spaces.active.region_3d.view_perspective='CAMERA'
        a.spaces.active.shading.color_type='MATERIAL'
