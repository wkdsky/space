"""Reopen the source and the interchange files in fresh Blender scenes."""
from pathlib import Path
import sys,json,bpy,struct,numpy as np,hashlib
from mathutils import Vector
out=Path(sys.argv[sys.argv.index('--')+1]).resolve()
sig=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def measure():
    obj,=[o for o in bpy.context.scene.objects if o.type=='MESH']
    M=np.array(obj.matrix_world);me=obj.data
    v=np.array([list(q.co) for q in me.vertices]);pts=v@M[:3,:3].T+M[:3,3]
    me.calc_loop_triangles();tri=np.array([list(t.vertices) for t in me.loop_triangles])
    im=[dict(name=i.name,packed=bool(i.packed_file),resolution=list(i.size)) for i in bpy.data.images if i.name not in ('Render Result','Viewer Node')]
    # Sorting welded coordinates makes the comparison independent of seam splits.
    physical=np.unique(np.round(pts,3),axis=0)
    return dict(vertex_count=len(pts),physical_vertices_at_mm=len(physical),triangles=len(tri),bounds_m=[pts.min(0).tolist(),pts.max(0).tolist()],uv_layers=len(me.uv_layers),mesh_objects=1,material_slots=len(me.materials),object_matrix=M.tolist(),images=im),physical
data={};ref=None
for ext,filename in [('blend','Triton.blend'),('fbx','SM_Triton.fbx'),('glb','SM_Triton.glb')]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if ext=='blend':bpy.ops.wm.open_mainfile(filepath=str(out/filename))
    elif ext=='fbx':bpy.ops.import_scene.fbx(filepath=str(out/filename))
    else:bpy.ops.import_scene.gltf(filepath=str(out/filename))
    report,points=measure()
    if ref is None:ref=points
    else:
        # Vectorized closest-point verification with Blender's stock mathutils KDTree.
        from mathutils.kdtree import KDTree
        tree=KDTree(len(ref))
        for i,p in enumerate(ref):tree.insert(p,i)
        tree.balance()
        report['max_distance_to_source_welded_mm_grid_m']=float(max(tree.find(p)[2] for p in points))
    data[ext]={'sha256':sig(out/filename),**report}
data['glb_sha256']=data['glb']['sha256']
(out/'qa'/'Interchange.json').write_text(json.dumps(data,indent=2))
