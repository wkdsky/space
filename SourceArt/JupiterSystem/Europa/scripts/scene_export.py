"""blender -b -t 3 --python scene_export.py -- /absolute/path/to/output_directory"""
import sys, os, hashlib, json
from pathlib import Path
import bpy, numpy as np
src_dir = Path(__file__).resolve().parent
sys.path.insert(0,str(src_dir))
from glb_io import read_glb
out = Path(sys.argv[sys.argv.index('--')+1]).resolve()
glb = out/'SM_Europa.glb'
p, f, n, uv, doc = read_glb(glb)
baseline = Path(sys.argv[sys.argv.index('--')+2]).resolve()
bpy.ops.wm.open_mainfile(filepath=str(baseline/'Europa.blend'))
scene=bpy.context.scene
obj=next(o for o in scene.objects if o.type=='MESH')
mesh=obj.data
physical,remap=np.unique(p,axis=0,return_inverse=True)
assert len(mesh.vertices)==len(physical)
assert np.array_equal(np.array([v.co[:] for v in mesh.vertices],np.float32),physical.astype(np.float32))
assert np.array_equal(np.array([poly.vertices[:] for poly in mesh.polygons]),remap[f])
def local_corners(m):
    v=np.empty(len(m.loops)*3,np.float32)
    m.corner_normals.foreach_get('vector',v)
    return v
baseline_local=local_corners(mesh)
lay=mesh.uv_layers.active
buv=uv[f.ravel()].copy();buv[:,1]=1-buv[:,1]
lay.data.foreach_set('uv',buv.astype('f4').ravel())
mat=mesh.materials[0]
bs=mat.node_tree.nodes.get('Principled BSDF')
bs.inputs['Roughness'].default_value=0.80
assert bs.inputs['Metallic'].default_value==0
tex=next(n for n in mat.node_tree.nodes if n.type=='TEX_IMAGE')
oldimg=tex.image;oldname=oldimg.name
im=bpy.data.images.load(str(out/'T_Europa_BaseColor.png'),check_existing=False)
im.colorspace_settings.name=oldimg.colorspace_settings.name
im.pack();tex.image=im
bpy.data.images.remove(oldimg)
im.name=oldname;im.filepath='//T_Europa_BaseColor.png'
assert np.array_equal(baseline_local,local_corners(mesh))
bpy.context.view_layer.objects.active=obj
obj.select_set(True)
obj['source_glb_sha256']=hashlib.sha256(glb.read_bytes()).hexdigest()
obj['coordinate_system']='Blender +X front, +Z north, 1 unit = 1 metre'
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Europa.blend'),compress=True)
bpy.ops.export_scene.fbx(filepath=str(out/'SM_Europa.fbx'),use_selection=True,object_types={'MESH'},path_mode='COPY',embed_textures=True,axis_up='Y',axis_forward='-Z',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',use_triangles=True,mesh_smooth_type='EDGE',add_leaf_bones=False)
# Fresh reads, independent of in-memory mesh. Check FBX scaled world coordinates & topology.
from mathutils import Vector
readback_records=[]
source_png_sha=hashlib.sha256((out/'T_Europa_BaseColor.png').read_bytes()).hexdigest()
def readback(label):
    from collections import Counter
    objs=[o for o in bpy.context.scene.objects if o.type=='MESH']
    assert len(objs)==1
    o=objs[0]; m=o.data
    pp=np.array([tuple(o.matrix_world@v.co) for v in m.vertices])
    from mathutils.kdtree import KDTree
    kd=KDTree(len(physical))
    for vi,point in enumerate(physical):kd.insert(Vector(point),vi)
    kd.balance()
    near=[kd.find(tuple(x)) for x in pp]
    ix=np.asarray([k for _,k,_ in near])
    d=max(t[2] for t in near)
    orig=Counter(tuple(sorted(row)) for row in remap[f].tolist())
    reload=Counter(tuple(sorted(ix[v] for v in poly.vertices)) for poly in m.polygons)
    assert d<.002 and orig==reload and len(m.uv_layers)==1 and len(m.materials)==1,(label,d,len(reload),len(orig))
    topology_map={tuple(sorted(t)):i for i,t in enumerate(remap[f])}
    max_uv=0.;max_angle=0.
    from mathutils import Matrix
    normalmat=o.matrix_world.to_3x3().inverted().transposed()
    for poly in m.polygons:
        indices=[int(ix[k]) for k in poly.vertices]
        ii=topology_map[tuple(sorted(indices))]
        physicalrow=list(remap[f[ii]])
        roti=physicalrow.index(indices[0])
        assert indices==physicalrow[roti:]+physicalrow[:roti]
        for j,loop_i in enumerate(poly.loop_indices):
            raw_id=f[ii,(roti+j)%3]
            raw_uv=uv[raw_id]
            delta=np.linalg.norm(np.array(m.uv_layers.active.data[loop_i].uv)-np.array([raw_uv[0],1.-raw_uv[1]]))
            max_uv=max(max_uv,float(delta))
            vn=np.asarray((normalmat@m.corner_normals[loop_i].vector).normalized()); ng=n[raw_id]
            angle=np.rad2deg(np.arctan2(np.linalg.norm(np.cross(vn,ng)),np.dot(vn,ng)))
            max_angle=max(max_angle,float(angle))
    assert max_uv<.0001 and max_angle<.25,(label,max_uv,max_angle)
    packed=None
    imgs=[node.image for node in m.materials[0].node_tree.nodes if node.type=='TEX_IMAGE' and node.image]
    assert len(imgs)==1 and list(imgs[0].size)==list((2048,2048))
    if imgs[0].packed_file:packed=hashlib.sha256(imgs[0].packed_file.data).hexdigest()
    principled=next(node for node in m.materials[0].node_tree.nodes if node.type=='BSDF_PRINCIPLED')
    rough=principled.inputs['Roughness'].default_value;metal=principled.inputs['Metallic'].default_value
    assert abs(rough-.8)<.0001 and metal==0,(rough,metal)
    if label=='blend':assert np.array_equal(baseline_local,local_corners(m))
    readback_records.append(dict(roughness=rough,metallic=metal,format=label,triangles=len(m.polygons),physical_vertices=len(m.vertices),
            max_vertex_error_m=d,max_loop_uv_error=max_uv,max_corner_shading_normal_error_deg=max_angle,
            winding_preserved=True,image_dimensions=list(imgs[0].size),packed_png_sha256=packed))
    print(label,readback_records[-1],flush=True)
for label in ('blend','fbx'):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if label=='blend':bpy.ops.wm.open_mainfile(filepath=str(out/'Europa.blend'))
    else:bpy.ops.import_scene.fbx(filepath=str(out/'SM_Europa.fbx'),use_image_search=False)
    readback(label)
    # Re-export each freshly reopened format to temporary GLB and measure the faces
    # independently; transient format remapping here is distinct from the frozen release.
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        tgt=Path(tmp)/(label+'.glb')
        bpy.ops.export_scene.gltf(filepath=str(tgt),export_format='GLB',export_texcoords=True,export_normals=True,export_materials='EXPORT',export_extras=False)
        p2,f2,n2,uv2,doc2=read_glb(tgt)
        from mathutils.kdtree import KDTree
        kd=KDTree(len(physical))
        for vi,point in enumerate(physical): kd.insert(Vector(point),vi)
        kd.balance()
        near2=[kd.find(Vector(v)) for v in p2]
        fmap={tuple(sorted(row)):i for i,row in enumerate(remap[f])}
        ix2=np.array([rec[1] for rec in near2])[f2]
        refidx=[]
        for tri in ix2:
            ii=fmap[tuple(sorted(tri))]
            a=list(remap[f[ii]]);start=a.index(tri[0])
            assert list(tri)==a[start:]+a[:start]
            refidx.append(np.roll(f[ii],-start))
        assert len(f2)==len(f) and len(set(tuple(sorted(q)) for q in ix2))==len(f)
        refidx=np.array(refidx)
        uverr=float(np.max(np.linalg.norm(uv[refidx]-uv2[f2],axis=2)))
        rr=n[refidx];rs=n2[f2]
        angle=np.rad2deg(np.arctan2(np.linalg.norm(np.cross(rr,rs),axis=2),np.sum(rr*rs,axis=2)))
        err=max(x[2] for x in near2);assert err<.002 and uverr<.0001 and angle.max()<.26
        pbr=doc2['materials'][0]['pbrMetallicRoughness']
        from struct import unpack_from
        data=tgt.read_bytes();offset=28+unpack_from('<I',data,12)[0];view=doc2['bufferViews'][doc2['images'][0]['bufferView']]
        ss=offset+view.get('byteOffset',0);imgh=hashlib.sha256(data[ss:ss+view['byteLength']]).hexdigest()
        readback_records[-1]['reexport_to_glb']=dict(triangles=len(f2),winding_preserved=True,max_vertex_error_m=err,max_corner_normal_error_deg=float(angle.max()),max_uv_error=uverr,metallic=pbr.get('metallicFactor',1),roughness=pbr.get('roughnessFactor',1),embedded_image_sha256=imgh)
        assert imgh==source_png_sha and abs(pbr.get('roughnessFactor',1)-.8)<.0001 and pbr.get('metallicFactor',1)==0

assert (out/'T_Europa_BaseColor.png').read_bytes() in (out/'SM_Europa.fbx').read_bytes()
assert readback_records[0]['packed_png_sha256']==source_png_sha
(out/'review_data').mkdir(exist_ok=True)
(out/'review_data'/'source_and_fbx_roundtrip.json').write_text(json.dumps(dict(glb_sha256=hashlib.sha256(glb.read_bytes()).hexdigest(),source_v1_blend_corner_normals_unchanged=True,v1_blend_corner_normal_sha256=hashlib.sha256(baseline_local.tobytes()).hexdigest(),embedded_fbx_matches_png=True,formats=readback_records),indent=2))
