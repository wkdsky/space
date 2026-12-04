"""Blender 4.3+ background scene import and Cycles stills from sealed glTF."""
import os, sys, json, hashlib, math
from pathlib import Path
from mathutils import Vector, Matrix
import bpy
args=sys.argv[sys.argv.index('--')+1:]
out=Path(args[0]).resolve()
selected=set(os.getenv('CAMERAS','').split(','))-{''}
quick=bool(int(os.getenv('PREVIEW','0')))
variant=os.getenv('VARIANT','')
rig=json.loads((out/'Europa_camera_rig.json').read_text())
sha=hashlib.sha256((out/'SM_Europa.glb').read_bytes()).hexdigest()
assert sha==rig['sha256']
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
bpy.ops.import_scene.gltf(filepath=str(out/'SM_Europa.glb'),import_shading='NORMALS',merge_vertices=False)
assert len([o for o in scene.objects if o.type=='MESH'])==1
scene.render.engine='CYCLES'
scene.cycles.device='CPU'
scene.cycles.samples=6 if quick else 48
scene.cycles.use_denoising=False
scene.cycles.denoising_input_passes='RGB_ALBEDO_NORMAL'
scene.cycles.max_bounces=2
scene.cycles.diffuse_bounces=1
scene.cycles.glossy_bounces=0
scene.cycles.transparent_max_bounces=0
scene.render.image_settings.file_format='PNG'
scene.render.image_settings.color_mode='RGB'
scene.render.image_settings.compression=32
scene.render.film_transparent=False
scene.view_settings.view_transform='Standard'
scene.view_settings.look='None'
scene.view_settings.exposure=0
world=bpy.data.worlds.new('Europa inspection world')
scene.world=world
world.use_nodes=True
nt=world.node_tree
bg=nt.nodes.get('Background')
bg.inputs[0].default_value=(.92,.97,1,1)
bg.inputs[1].default_value=rig['render']['ambient_strength']
sky=nt.nodes.new('ShaderNodeBackground')
sky.inputs[0].default_value=(.006,.012,.020,1)
sky.inputs[1].default_value=1.
ray=nt.nodes.new('ShaderNodeLightPath')
mix=nt.nodes.new('ShaderNodeMixShader')
nt.links.new(ray.outputs['Is Camera Ray'],mix.inputs[0]);nt.links.new(bg.outputs[0],mix.inputs[1]);nt.links.new(sky.outputs[0],mix.inputs[2]);nt.links.new(mix.outputs[0],nt.nodes.get('World Output').inputs[0])
sun_data=bpy.data.lights.new('Sun','SUN')
sun_data.energy=rig['render']['sun_strength']
sun_data.angle=math.radians(rig['render']['sun_angle_deg'])
sun=bpy.data.objects.new('Sun',sun_data);scene.collection.objects.link(sun)
cd=bpy.data.cameras.new('Inspection camera'); camera=bpy.data.objects.new('Inspection camera',cd);scene.collection.objects.link(camera);scene.camera=camera
cd.clip_start=.05;cd.clip_end=4000
cd.sensor_fit='HORIZONTAL';cd.sensor_width=36
dest=out.parent/'work'/('preview'+variant if quick else 'raw'+variant)
dest.mkdir(exist_ok=True,parents=True)
for c in rig['cameras']:
    if selected and c['id'] not in selected:continue
    eye=Vector(c['eye_m']); look=(Vector(c['target_m'])-eye).normalized(); up=Vector(c['up']);right=look.cross(up).normalized(); up=right.cross(look).normalized()
    camera.matrix_world=Matrix((right,up,-look)).transposed().to_4x4()
    camera.location=eye
    sun.rotation_euler=(-Vector(c['sun_from'])).to_track_quat('-Z','Y').to_euler()
    cd.type='ORTHO' if c['ortho_width_m'] else 'PERSP'
    if cd.type=='ORTHO':cd.ortho_scale=c['ortho_width_m']
    else:cd.lens=cd.sensor_width/(2*math.tan(math.radians(c['horizontal_fov_deg']/2)))
    scene.render.resolution_x=960 if c['group']=='orbit' else 1280
    scene.render.resolution_y=960 if c['group']=='orbit' else 800
    scene.render.resolution_percentage=45 if quick else 100
    scene.render.filepath=str(dest/(c['id']+'.png'))
    bpy.ops.render.render(write_still=True)
    rec=dict(source_glb_sha256=sha,camera=c,render_file_sha256=hashlib.sha256(Path(scene.render.filepath).read_bytes()).hexdigest(),resolution=[scene.render.resolution_x,scene.render.resolution_y],percentage=scene.render.resolution_percentage,samples=scene.cycles.samples,engine='CYCLES',Blender=bpy.app.version_string)
    (dest/(c['id']+'.json')).write_text(json.dumps(rec,ensure_ascii=False))
    print('EUROPA_RENDER',c['id'],flush=True)
