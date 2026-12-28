"""Run inside Twinfork_R4.blend. -- draft 1 4 5 or -- 1 2 ... 8. Multi-camera plates: see plates.py."""
import bpy,sys,math
from mathutils import Vector as V
from pathlib import Path
here=Path(__file__).resolve().parent
args=sys.argv[sys.argv.index('--')+1:]
draft='draft' in args
out=here.parents[2]/'Saved/MenuRedesign/Round1_5_ShipR4'
names=["01_hero_menu_angle","02_r2_r3_r4_comparison","03_ortho_front_side_top_rear","04_rear_three_quarter","05_closeup_cabin_terminal","06_closeup_wing_dock_surface","07_modules_and_weapons_fit","08_reflection_flow_check"]
S=bpy.context.scene;cam=S.camera;C=bpy.data.collections
for c in bpy.context.view_layer.layer_collection.children:c.exclude=False
prefs=bpy.context.preferences.addons['cycles'].preferences
prefs.compute_device_type='OPTIX';prefs.get_devices()
for d in prefs.devices:d.use=d.type=='OPTIX'
assert any(d.use for d in prefs.devices)
print('R4 OPTIX',[(d.name,d.type) for d in prefs.devices if d.use],flush=True)
S.cycles.device='GPU';S.cycles.samples=5 if draft else 36
S.cycles.adaptive_threshold=.095 if draft else .023
S.render.resolution_percentage=50 if draft else 100
bg=next(n for n in S.world.node_tree.nodes if n.type=='BACKGROUND')
def switch(name,on):
    c=C[name];c.hide_render=not on;c.hide_viewport=not on
def setup(mode='neutral',equip=False,old=4):
    for c in list(S.collection.children):
        if c.name.startswith('0'):switch(c.name,old==4 and not (equip and c.name.startswith(('01','09'))))
        if c.name.startswith('FIT'):switch(c.name,equip)
    for j in (2,3):
        if 'R'+str(j) in C:switch('R'+str(j),old==j)
    switch('Cove',shot in (5,6));switch('Studio',True);switch('Practical',old==4);switch('Dusk',mode=='menu');switch('Apron',mode not in ('ortho','zebra','under'))
    bg.inputs[0].default_value={'menu':(.086,.119,.19,1),'ortho':(.86,.89,.96,1),'under':(.42,.52,.68,1)}.get(mode,(.235,.29,.38,1))
    S.view_settings.exposure={'menu':-.56,'ortho':-.61,'under':-.24}.get(mode,-.36)
    S.render.film_transparent=mode in ('ortho','under');S.render.image_settings.color_mode='RGBA' if S.render.film_transparent else 'RGB'
def view(p,t,l,w=1920,h=1080,ortho=False,key=''):
    cam.location=p;cam.rotation_euler=(V(t)-V(p)).to_track_quat('-Z','Y').to_euler()
    cam.data.type='ORTHO' if ortho else 'PERSP'
    if ortho:cam.data.ortho_scale=l
    else:cam.data.lens=l
    S.render.resolution_x=w;S.render.resolution_y=h
    f=(here/'proofs' if draft or key else out)/(names[shot-1]+key+'.png')
    S.render.filepath=str(f);bpy.context.view_layer.update()
    print('R4 camera',f,flush=True);bpy.ops.render.render(write_still=True)
def comparisons():
    with bpy.data.libraries.load(str(here.parent/'TwinforkR3/Twinfork_R3.blend')) as (src,dst):
        dst.collections=['R2','Hull','Cabin','Bridge','Gear','Propulsion','Couplings','HardpointCaps']
    old=bpy.data.collections.new('R3');S.collection.children.link(old)
    for c in dst.collections:
        (S.collection if c.name=='R2' else old).children.link(c)
def zebra():
    # Reflection direction in world space drives a high-contrast inspection grating.
    m=bpy.data.materials.new('Horizontal grating');m.use_nodes=True
    nt=m.node_tree;node=nt.nodes.new;ln=nt.links.new
    coord=node('ShaderNodeTexCoord');sep=node('ShaderNodeSeparateXYZ');ln(coord.outputs['Reflection'],sep.inputs[0])
    mul=node('ShaderNodeMath');mul.operation='MULTIPLY';mul.inputs[1].default_value=31
    ln(sep.outputs[2],mul.inputs[0]);wave=node('ShaderNodeMath');wave.operation='SINE';ln(mul.outputs[0],wave.inputs[0])
    ramp=node('ShaderNodeValToRGB');ln(wave.outputs[0],ramp.inputs[0])
    for e,t,c in zip(ramp.color_ramp.elements,[.05,.25],[(.019,.035,.049,1),(.85,1,1,1)]):e.position=t;e.color=c
    em=node('ShaderNodeEmission');ln(ramp.outputs[0],em.inputs[0]);ln(em.outputs[0],next(n for n in nt.nodes if n.type=='OUTPUT_MATERIAL').inputs[0])
    for o in S.objects:
        if o.name.startswith(('Bicubic','One-piece','Panoramic','Manta','Ram air','Flying spine')):
            for i in range(len(o.data.materials)):o.data.materials[i]=m
    switch('09   /   Livery',False);switch('02   /   Aero',False);switch('03   /   Flush refuel',False)
    for o in C['04   /   Monocoque'].objects:
        if o.type=='CURVE':o.hide_render=True
for shot in sorted([int(i) for i in args if i.isdigit()] or range(1,9)):
    if shot==1:
        setup('menu');view((2190,1270,385),(0,-20,11),44)
    elif shot==2:
        comparisons()
        for i in [2,3,4]:
            setup(old=i);view((2120,1490,839),(0,0,16),44,1440,1000,key='_'+str(i))
    elif shot==3:
        setup('ortho')
        for i,p in enumerate([(3200,0,22),(0,3200,22),(-3200,0,22)]):view(p,(0,0,22),1530,1710,610,True,'_'+str(i))
        view((0,0,3200),(0,0,0),1520,1800,1830,True,'_3')
    elif shot==4:
        setup();view((-2200,1180,670),(-100,0,16),44)
    elif shot==5:
        setup();view((1070,254,239),(112,0,68),48)
    elif shot==6:
        setup();view((583,1640,152),(135,560,6),49)
    elif shot==7:
        setup(equip=True);view((1840,1520,1460),(30,0,5),44,1920,1320,key='_0')
        setup('under',True);view((1270,546,-473),(19,0,-58),49,1240,590,key='_1')
        setup(equip=True);view((416,1470,192),(138,658,-23),40,1240,590,key='_2')
        view((248,-1470,188),(-74,-658,-23),40,1240,590,key='_3')
    elif shot==8:
        setup('zebra');zebra();view((1580,1840,1050),(0,0,10),43,2400,1350)
