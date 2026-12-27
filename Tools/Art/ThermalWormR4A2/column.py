"""Freeze BM at the end of Closing, fit the R3.1 tube and draw plate 05.

Run with the project writer holding the locks on the static FBX, plate and
column_fit.json. Only the current in-memory lab scene receives the replacement.
"""
from pathlib import Path
import hashlib
import io
import json
from math import cos, pi, radians
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
import numpy as np

here = Path(__file__).resolve()
root = here.parents[3]
art = root / 'SourceArt/MarsSystem/Mars/EcoBase/R4A_2_Worm'
lab = art.parent / 'R3_1'
source = art / 'ThermalWorm_R4A2_Master.blend'
rig_mesh = 'SK_JTS_ThermalWorm_Juvenile_R4A2'
tank = 'SM_Eco_SpecimenBM'
static = art / (tank + '_R4A2.fbx')
plate = root / 'Saved/MarsEcoBaseRedo/R4A_2_Worm_Renders/05_bm_cryo_column_preview.png'
report = here.with_name('column_fit.json')


def frozen_specimen():
    import bpy
    from mathutils import Euler

    bpy.ops.wm.open_mainfile(filepath=str(source), load_ui=False)
    s = bpy.context.scene
    obj = bpy.data.objects[rig_mesh]
    s.frame_set(36)
    bpy.context.view_layer.update()
    graph = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(obj.evaluated_get(graph),
        preserve_all_data_layers=True, depsgraph=graph)
    assert me.uv_layers and not me.shape_keys
    # No armature, active shape or time dependency survives in the sample.
    heat = []
    for mat in me.materials:
        tree = mat.node_tree
        tree.animation_data_clear()
        for n in tree.nodes:
            if n.label=='Resting bioluminescence':n.outputs[0].default_value=0
        if 'HeatAlpha' in tree.nodes:
            tree.nodes['HeatAlpha'].outputs[0].default_value = 0
            heat.append(mat.name)
    assert heat
    specimen = bpy.data.objects.new(static.stem, me)
    s.collection.objects.link(specimen)
    specimen.vertex_groups.clear()
    pose = (-16, -17, -132)
    rotation = Euler(tuple(map(radians, pose)), 'XYZ').to_matrix().to_4x4()
    me.transform(rotation)
    xyz = np.array([v.co[:] for v in me.vertices])
    xyz -= (xyz.max(0)+xyz.min(0))/2
    zoom = min(.592 / np.linalg.norm(xyz[:, :2], axis=1).max(), 2.1 / np.ptp(xyz[:, 2]))
    me.vertices.foreach_set('co', (xyz*zoom).astype('f').ravel())
    me.update()
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    bpy.context.view_layer.objects.active = specimen
    specimen.select_set(True)
    s.unit_settings.system = 'METRIC'
    s.unit_settings.scale_length = 1.
    bpy.ops.export_scene.fbx(filepath=str(static), use_selection=True, object_types={'MESH'},
        apply_unit_scale=True, apply_scale_options='FBX_SCALE_NONE', axis_forward='-Y', axis_up='Z',
        use_triangles=True, colors_type='LINEAR', mesh_smooth_type='FACE', bake_anim=False,
        path_mode='RELATIVE')
    sys.path.insert(0, str(here.parent.parent/'EcoBase'))
    from spec31 import read_fbx, triangles
    raw = static.read_bytes()
    points, faces, _, _ = triangles(read_fbx(raw))
    assert len(faces) == len(me.loop_triangles) and b'LayerElementUV' in raw
    assert np.allclose(points, xyz*zoom, atol=2e-6)
    pairs = np.sort(faces[:, [[0, 1], [1, 2], [2, 0]]].reshape(-1, 2), axis=1)
    bad = int(np.count_nonzero(np.unique(pairs, axis=0, return_counts=True)[1] != 2))
    assert bad == 0
    # R3.1 uses a 44-sided glass cylinder, plus an innermost illuminated
    # retaining ring on each end. Check in local specimen coordinates.
    lab_report = json.loads((lab/'R3_1_Build_Report.json').read_text('utf8'))
    old = lab_report['specimen_delta']['BM']
    radius = float(np.linalg.norm(points[:, :2], axis=1).max())
    apothem = .75*cos(pi/44)
    axial = min(1.755-.495+points[:, 2].min(), 2.985-1.755-points[:, 2].max())
    assert apothem-radius >= .15 and axial > .17
    info = dict(source=rig_mesh, frame=36, frozen_HeatAlpha=0, frozen_nodes=heat,
        static_sha256=hashlib.sha256(raw).hexdigest(), triangles=len(faces),
        nonmanifold_edges=bad, uv_layers=len(me.uv_layers), center_ENU_m=old['center_ENU_m'],
        xyz_euler_deg=pose, display_scale=float(zoom), radius_m=radius, glass_inradius_m=apothem,
        radial_clearance_m=apothem-radius, vertical_clearance_m=float(axial),
        size_m=np.ptp(points, axis=0).tolist(), prior_size_m=old['size_m'])
    print('BM FIT', info, flush=True)
    return specimen, info, points[faces]


def lab_views(specimen, info):
    import bpy
    from mathutils import Vector

    # Transfer only the frozen mesh across file loads. Images are resolved
    # from R4A, leaving all R3.1 scene data in the master untouched.
    sys.path.insert(0,str(here.parent))
    import rig
    mesh = specimen.data
    xyz = [tuple(v.co) for v in mesh.vertices]
    faces = [tuple(f.vertices) for f in mesh.polygons]
    slots = [(p.material_index,p.use_smooth) for p in mesh.polygons]
    uv = [tuple(i.uv) for i in mesh.uv_layers.active.data]
    rgba = [tuple(i.color) for i in mesh.color_attributes['Masks'].data]
    print('Loading R3.1',flush=True)
    bpy.ops.wm.open_mainfile(filepath=str(lab/'EcoBase_R3_1_Master.blend'),load_ui=False)
    s=bpy.context.scene
    mesh=bpy.data.meshes.new(static.stem)
    mesh.from_pydata(xyz,[],faces)
    specimen=bpy.data.objects.new(static.stem,mesh)
    rig.driver=lambda *args:None
    rig.material(specimen,True,None,1)
    for m in mesh.materials:m.node_tree.nodes['HeatAlpha'].outputs[0].default_value=0
    for p,(idx,sm) in zip(mesh.polygons,slots):p.material_index=idx;p.use_smooth=sm
    layer=mesh.uv_layers.new(name='MineralAtlas')
    for i,p in zip(layer.data,uv):i.uv=p
    color=mesh.color_attributes.new(name='Masks',type='FLOAT_COLOR',domain='POINT')
    for c,v in zip(color.data,rgba):c.color=v
    center = Vector(info['center_ENU_m'])
    col = bpy.data.collections[tank]
    assert len(col.objects) == 1 and (col.objects[0].matrix_world.translation-center).length < 1e-4
    col.objects[0].hide_render = True
    col.objects.link(specimen)
    specimen.location = center
    for name in ['SpecimenB1', 'SpecimenB2', 'SpecimenB3', 'SpecimenTubeBM']:
        assert bpy.data.collections['SM_Eco_'+name].objects
    # Match render31.py's gallery cut, sight line and ambient conditions.
    hidden = {'RelayDesk', 'Handset', 'LabChair', 'LabChair@2', 'Island',
              'GloveBox', 'Microscope', 'SampleStand', 'DrillSamples'}
    for o in s.objects:
        if o.type == 'MESH':
            name = o.users_collection[0].name
            if name.startswith('Scale') or name[7:] in hidden or o.get('cut') == 'lab':
                o.hide_render = True
        elif o.type == 'LIGHT' and o.data.type == 'SUN':
            o.rotation_euler = Vector((-11, 46, -83)).to_track_quat('-Z', 'Y').to_euler()
    s.world.node_tree.nodes['Horizon angle'].inputs[1].default_value = 0
    haze = bpy.data.materials['MI_Eco_mars'].node_tree.nodes['Exterior haze']
    haze.inputs[1].default_value, haze.inputs[2].default_value = 77, 178
    bounce = bpy.data.lights.new('Gallery fill', 'AREA')
    bounce.shape, bounce.size, bounce.energy, bounce.color = 'DISK', 4.3, 288, (.7,.93,1)
    lamp = bpy.data.objects.new('Gallery fill', bounce)
    s.collection.objects.link(lamp)
    lamp.location = (30.8, 2.53, 5.8)
    prefs = bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type = 'OPTIX'
    prefs.refresh_devices()
    for d in prefs.devices:
        d.use = d.type == 'OPTIX'
    info['optix'] = [d.name for d in prefs.devices if d.use]
    assert info['optix']
    s.render.engine = 'CYCLES'
    s.cycles.device = 'GPU'
    s.cycles.samples = 36
    s.cycles.use_denoising = True
    s.cycles.denoiser = 'OPENIMAGEDENOISE'
    s.cycles.max_bounces = 5
    s.cycles.adaptive_threshold = .04
    s.cycles.sample_clamp_indirect = 5
    s.render.use_persistent_data = True
    s.render.film_transparent = False
    s.render.resolution_percentage = 100
    s.render.image_settings.file_format = 'PNG'
    s.render.image_settings.color_mode = 'RGB'
    cam = s.camera
    cam.data.type = 'PERSP'
    cam.data.clip_start = .009
    cam.data.sensor_width = 36
    cam.data.sensor_fit = 'HORIZONTAL'
    plate.parent.mkdir(parents=True, exist_ok=True)
    s.render.filepath = str(plate)
    frames = []
    for i, (pos, aim, lens, width, height) in enumerate([
        ((30.76,-2.5,4.19), (30.76,4.25,3.94), 29., 3600,1684),
        (center+Vector((-1.16,-2.42,.37)), center, None, 1184,1184),
        (center+Vector((.96,-2.40,.72)), center, None, 1184,1184)
    ]):
        cam.location = pos
        q = (Vector(aim)-Vector(pos)).to_track_quat('-Z','Y')
        cam.rotation_euler = q.to_euler()
        if lens is None:
            # Fit the actual perspective silhouette, including the tail.
            p = np.array([tuple(q.inverted() @ (v.co+center-Vector(pos)))
                          for v in specimen.data.vertices])
            extent = np.max(np.abs(p[:,:2] / p[:,2:]))
            lens = 18*.86 / extent
        cam.data.lens = lens
        s.view_settings.exposure = -.08 if i == 0 else -.34
        s.render.resolution_x, s.render.resolution_y = width, height
        bpy.context.view_layer.update()
        print('BM OPTIX', i, lens, flush=True)
        bpy.ops.render.render(write_still=True)
        blob = plate.read_bytes()
        frames.append(struct.pack('<I', len(blob)) + blob)
    return b''.join(frames)


def guide(tris):
    # Regenerate the R3.1 guide graphics from the exact FBX triangle projection.
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new('RGB', (1024, 1024), '#061722')
    d = ImageDraw.Draw(im)
    def label(x, y, title, size, color='#d9f4f3', anchor='lm', font='consolab.ttf'):
        d.text((x,y), title, color, font=ImageFont.truetype('C:/Windows/Fonts/'+font, size), anchor=anchor)
    accent = '#ff804d'
    for a in range(32, 1000, 40):
        d.line((a,146,a,884),'#102f40',2)
    for a in range(164,884,40):
        d.line((27,a,993,a),'#102f40',2)
    for r in [120,236,329]:
        d.ellipse((512-r,521-r,512+r,521+r), outline='#255268', width=2)
    for i in range(120):
        u = np.array([np.cos(i*pi/60), np.sin(i*pi/60)])
        p = np.array([512,521])
        d.line([tuple(p+u*(309 if i%5 == 0 else 322)), tuple(p+u*333)], '#58899c', 3)
    d.rectangle((30,34,211,133), accent)
    label(120,81,'BM',89,'#091823','mm')
    label(240,84,'THERMAL WORM',58,accent,font='bahnschrift.ttf')
    label(980,83,'04 / 04',35,anchor='rm')
    label(36,195,'JUVENILE',32,accent)
    label(988,844,'THERMAL SEAMS',32,anchor='rm')
    xy = tris[:,:,[0,2]] * [1,-1]
    xy = (xy-(xy.min((0,1))+xy.max((0,1)))*.5) * (600/np.ptp(xy, axis=(0,1)).max())+[512,521]
    normals = np.cross(tris[:,1]-tris[:,0], tris[:,2]-tris[:,0])
    normals /= np.maximum(1e-12, np.linalg.norm(normals, axis=1)[:,None])
    tint = np.array([101,207,255])
    for i in np.argsort(-tris[:,:,1].mean(1)):
        light = max(0, normals[i] @ [-.5,-.6,.62])
        rim = (1-abs(normals[i,1]))**3
        c = tuple(map(int,np.clip(tint*(.25+.7*light+rim*.27)+[0,16,18],0,255)))
        d.polygon([tuple(q) for q in xy[i]],c)
    for x in [45,957]:
        for y in range(302,755,37):
            d.line((x,y,x+18,y),'#58899c',4)
    d.line((31,895,992,895),accent,4)
    label(35,955,'ARES 07   /   CRYOBANK',37)
    label(985,955,'SOL 188.04',39,accent,'rm')
    return im


def assemble():
    from PIL import Image, ImageDraw, ImageFont
    data = sys.stdin.buffer
    def frame():
        n, = struct.unpack('<I', data.read(4))
        return Image.open(io.BytesIO(data.read(n))).convert('RGB')
    row, face, side = frame(), frame(), frame()
    card = guide(np.frombuffer(data.read(), dtype='<f8').reshape(-1,3,3))
    im = Image.new('RGB', (3712,3230), '#101c25')
    draw = ImageDraw.Draw(im)
    white, ice, orange = '#f1f1e9', '#8adadd', '#ffb060'
    def txt(x, y, text, size, color, font='consolab.ttf', anchor='lm'):
        draw.text((x,y), text, color, font=ImageFont.truetype('C:/Windows/Fonts/'+font,size), anchor=anchor)
    txt(56,54,'MARS   /   ECOLOGY',30,ice)
    txt(3656,54,'BM    •    R4A.2',30,ice,anchor='rm')
    txt(56,126,'科研区  /  冰冻静滞柱',54,white,'msyhbd.ttc')
    txt(656,130,'RESEARCH LAB     /     CRYOBANK',34,ice)
    txt(3656,126,'05 / 06',46,orange,anchor='rm')
    draw.line((56,184,3656,184),'#40505a',3)
    im.paste(row, (56,212))
    txt(56,1940,'01   /   R3.1   •   B1     B2     B3     BM',32,white)
    txt(3656,1940,'Ø 1.50 m   /   H 3.40 m',30,ice,anchor='rm')
    for j,(img,name,desc) in enumerate([
        (face,'02   /   幼虫正面','BM    •    CLOSED'),
        (side,'03   /   侧前视角','BM    •    IN SITU'),
        (card,'04   /   图鉴剪影','BM    •    FIELD GUIDE')]):
        x = 56 + 1208*j
        im.paste(img.resize((1184,1184),Image.Resampling.LANCZOS), (x,1984))
        txt(x,3200,name,30,white,'msyhbd.ttc')
        txt(x+1184,3200,desc,28,ice,anchor='rm')
    im.save(plate, compress_level=4)


if __name__ == '__main__':
    if '--plate' in sys.argv:
        assemble()
    else:
        specimen, info, tris = frozen_specimen()
        images = lab_views(specimen, info)
        subprocess.run(['python','-B','-X','utf8',str(here),'--plate'],
            input=images + tris.astype('<f8').tobytes(), check=True)
        report.write_text(json.dumps(info, indent=2, ensure_ascii=False),encoding='utf8')
        print('BM OUTPUT', plate, static, flush=True)
