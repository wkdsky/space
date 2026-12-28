"""Blender -b Twinfork_R4_1.blend -P render.py -- [draft] 1 2 3 4 5 6 7"""
import bpy,bmesh,sys,math
from mathutils import Vector as V,Matrix
from pathlib import Path
here=Path(__file__).resolve().parent
out=here.parents[2]/'Saved/MenuRedesign/Round1_8_ShipR4_1'
names=["01_hero_earth_menu","02_rear_bridge_clean_docked","03_seam_cutaway_docked","04_cabin_detached_three_quarter","05_cabin_rear_thruster_closeup","06_space_comms_front_closeup","07_docked_vs_detached_check"]
args=sys.argv[sys.argv.index('--')+1:]
draft='draft' in args
S=bpy.context.scene;cam=S.camera;C=bpy.data.collections
prefs=bpy.context.preferences.addons['cycles'].preferences
prefs.compute_device_type='OPTIX';prefs.get_devices()
for d in prefs.devices:d.use=d.type=='OPTIX'
assert any(d.use for d in prefs.devices)
print('OPTIX',[(d.name,d.type) for d in prefs.devices if d.use],flush=True)
S.cycles.device='GPU';S.cycles.samples=4 if draft else 32
S.cycles.adaptive_threshold=.12 if draft else .026
S.render.resolution_percentage=44 if draft else 100
bg=next(n for n in S.world.node_tree.nodes if n.type=='BACKGROUND')
E,P=S.view_layers
def switch(name,on):
    c=C[name];c.hide_render=not on;c.hide_viewport=not on
def setup(frame=1,mode='neutral'):
    play=shot==6
    E.use=not play;P.use=play
    bpy.context.window.view_layer=P if play else E
    S.frame_set(frame)
    switch('Cove',mode=='detail');switch('Dusk',mode=='menu')
    switch('Apron',mode not in ('plan','cut'));switch('Studio',True)
    bg.inputs[0].default_value={'menu':(.086,.119,.19,1),'cut':(.47,.55,.67,1),'plan':(.41,.51,.62,1)}.get(mode,(.25,.316,.418,1))
    S.view_settings.exposure={'menu':-.53,'plan':-.52,'cut':-.46}.get(mode,-.31)
    S.render.film_transparent=mode in ('plan','cut')
    S.render.image_settings.color_mode='RGBA' if S.render.film_transparent else 'RGB'
def view(p,t,l,w=1920,h=1080,key='',ortho=False,roll=False):
    cam.location=p;cam.rotation_euler=(V(t)-V(p)).to_track_quat('-Z','Y').to_euler()
    if roll:cam.rotation_euler=(0,0,-math.pi/2)
    cam.data.type='ORTHO' if ortho else 'PERSP'
    if ortho:cam.data.ortho_scale=l
    else:cam.data.lens=l
    S.render.resolution_x=w;S.render.resolution_y=h
    f=(here/'proofs' if draft or key else out)/(('draft_' if draft else '')+names[shot-1]+key+'.png')
    S.render.filepath=str(f);bpy.context.view_layer.update()
    print('CAMERA',f,flush=True);bpy.ops.render.render(write_still=True)
def cut():
    # Plan section through both exhaust centrelines, baked from evaluated modifiers in memory.
    def mat(name,color):
        m=bpy.data.materials.new(name);m.use_nodes=True
        shader=next(n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
        nt=m.node_tree
        emission=nt.nodes.new('ShaderNodeEmission');emission.inputs[0].default_value=(*color,1)
        nt.links.new(emission.outputs[0],next(n for n in nt.nodes if n.type=='OUTPUT_MATERIAL').inputs[0])
        return m
    cold=mat('Frame section',(.073,.30,.425));warm=mat('Cell section',(.87,.325,.09))
    inner=mat('Baffle section',(.42,.118,.04))
    steel=mat('Lock section',(.024,.108,.171))
    deps=bpy.context.evaluated_depsgraph_get()
    for c in S.collection.children:
        if not c.name.startswith(('04 ','06 ','10 ')):continue
        for o in list(c.objects):
            e=o.evaluated_get(deps)
            if o.type not in ('MESH','CURVE','FONT'):continue
            me=bpy.data.meshes.new_from_object(e)
            me.transform(o.matrix_world)
            o.hide_render=True
            if min(v.co.z for v in me.vertices)>56:continue
            bm=bmesh.new();bm.from_mesh(me)
            geo=list(bm.verts)+list(bm.edges)+list(bm.faces)
            res=bmesh.ops.bisect_plane(bm,geom=geo,dist=.0001,plane_co=(0,0,56),plane_no=(0,0,1),clear_outer=True)
            ed=[e for e in res['geom_cut'] if isinstance(e,bmesh.types.BMEdge) and e.is_valid and e.is_boundary]
            if ed:
                fixed=c.name.startswith('06')
                tint=(steel if o.name.startswith(('Cradle |','RearPiston','Axle','Rail carriage')) else cold) if fixed else (inner if o.name.startswith(('Accelerator','Split vane','Seal |','Expansion','Slip case','Emitter','Thrust deck')) else warm)
                me.materials.append(tint)
                for f in bmesh.ops.holes_fill(bm,edges=ed,sides=0)['faces']:
                    if isinstance(f,bmesh.types.BMFace) and f.is_valid:
                        f.material_index=len(me.materials)-1;f.smooth=False
                        f.normal_update()
                        if f.normal.z<0:f.normal_flip()
            bm.to_mesh(me);bm.free()
            me.update()
            if o.name.startswith(('Manta spar','Ventral diffuser')):me.transform(Matrix.Translation((0,0,-.15)))
            o2=bpy.data.objects.new('SECTION',me);S.collection.objects.link(o2)
for shot in sorted([int(i) for i in args if i.isdigit()] or range(1,8),key=lambda n:n==3):
    if shot==1:
        setup(1,'menu');view((2190,1270,327),(0,-20,14),44)
    if shot==2:
        setup();view((-2200,1120,794),(-110,0,14),45)
    if shot==4:
        setup(113);view((-1140,2580,2280),(175,0,-35),48,2304,1458,'_full')
    if shot==5:
        setup(113,'detail')
        lamp=bpy.data.lights.new('Interface softbox','AREA')
        lamp.energy=3.4e6;lamp.size=430
        key=bpy.data.objects.new('Service light',lamp);S.collection.objects.link(key)
        key.location=(88,-162,220)
        key.rotation_euler=(V((530,0,56))-key.location).to_track_quat('-Z','Y').to_euler()
        view((-165,248,252),(563,0,90),59,1680,1240,'_a')
        key.location=(130,202,146)
        key.rotation_euler=(V((-460,0,56))-key.location).to_track_quat('-Z','Y').to_euler()
        view((302,-280,335),(-445,0,49),63,1680,1240,'_b')
        bpy.data.objects.remove(key,do_unlink=True)
    if shot==6:
        setup(1,'detail');view((988,0,72),(302,0,42),56)
    if shot==7:
        for i,f in enumerate([1,63,113]):
            setup(f,'plan');view((309,0,3000),(309,0,0),1540,1120,1600,'_'+str(i),True,True)
    if shot==3:
        setup(1,'cut');cut()
        view((-452,0,1200),(-452,0,56),536,2144,1280,'_plan',True)
