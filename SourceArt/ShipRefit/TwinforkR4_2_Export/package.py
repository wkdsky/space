# Keep the procedural sources in the scripts. The saved scene displays the actual triangulated game meshes.
for c in list(bpy.data.collections):
    if c.name not in ['Studio','Practical','Cameras','Cove','Dusk','Apron']:
        bpy.data.collections.remove(c)
S.frame_start=1;S.frame_end=113
def display(n,w,r,variant=False):
    backup=variant or n==hull('ForkArmor')
    key='Stock skin' if backup else 'Flight cell' if r=='cabin' else 'Running gear' if 'Gear' in n else 'Docking' if r in ('eject','pin','slide') else 'Systems' if 'Dock' in n else 'Airframe'
    group(key)
    o=obj(n,lods[0][n]);o.matrix_world=flipY@w;o['id']=n;o['root']=r
    if backup:layer.hide_render=layer.hide_viewport=True
    if r in ['cabin','eject','slide','pin']:
        sign=1 if o.location.y>0 else -1
        for f,t,a,z,b in [(1,0,0,0,0),(5,0,0,32,0),(13,0,158,32,0),(25,120,158,32,120),(63,500,158,32,50),(113,1000,158,32,0)]:
            o.location=flipY@w.translation+V((t if r=='cabin' else b if r=='eject' else 0,sign*a if r in ('slide','pin') else 0,z if r=='pin' else 0))
            o.keyframe_insert('location',frame=f)
    return o
for n,w,r in placements:display(n,w,r)
display(hull('ForkArmorBays'),T(),'ship')
for f,k in [(1,'Locked'),(13,'Clear'),(25,'Ejection'),(63,'Half'),(113,'Detached')]:S.timeline_markers.new(k,frame=f)
S.frame_set(1)
C['Dusk'].hide_render=C['Dusk'].hide_viewport=True
S.cycles.device='GPU'
S.camera.location=(2260,1290,700);S.camera.rotation_euler=(-S.camera.location).to_track_quat('-Z','Y').to_euler()
update()
if 'export' in sys.argv:execute(dst/'fbx.py')
S.name='02 | Space'
earth=bpy.data.scenes.new('01 | Earth')
earth.world=S.world;earth.unit_settings.system='METRIC';earth.unit_settings.scale_length=.01
for name in ('Apron','Studio','Practical','Cameras'):earth.collection.children.link(C[name])
for ob in S.objects:
    ident=ob.get('id','')
    if ident=='SM_Ship_CentralTerminal' or (ident.startswith('SM_Mech_') and not ident.endswith(('Bays','MainCannon'))):
        earth.collection.objects.link(ob)
earth.camera=S.camera;earth.render.engine='CYCLES';earth.cycles.samples=32;earth.cycles.device='GPU'
earth.view_settings.view_transform=S.view_settings.view_transform;earth.view_settings.look=S.view_settings.look;earth.view_settings.exposure=S.view_settings.exposure
assert len([o for o in S.objects if o.get('id','').startswith('SM_CommsTerminal')])==4
assert not any(o.get('id','').startswith('SM_Comms') for o in earth.objects)
bpy.ops.outliner.orphans_purge(do_recursive=True)
bpy.ops.wm.save_as_mainfile(filepath=str(dst/'Twinfork_R4_2.blend'),compress=True)
