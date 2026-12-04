"""Open both files in fresh Blender scenes; verify welds, loop order, normals and material image."""
from pathlib import Path
import sys,hashlib,json
import numpy as np
import bpy
sys.path.insert(0,str(Path(__file__).resolve().parent))
from patch_glb_v3 import V2
base,out=map(lambda x:Path(x).resolve(),sys.argv[sys.argv.index('--')+1:])
H=lambda b:hashlib.sha256(b).hexdigest()
def a(obj,name,n,dtype):
    val=np.empty(len(obj)*n,dtype=dtype);obj.foreach_get(name,val);return val.reshape(-1,n)
def get(root,fmt):
    src=root/('SM_Triton.fbx' if fmt=='fbx' else 'Triton.blend')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if fmt=='fbx':bpy.ops.import_scene.fbx(filepath=str(src))
    else:bpy.ops.wm.open_mainfile(filepath=str(src))
    o,=[ob for ob in bpy.context.scene.objects if ob.type=='MESH'];m=o.data
    pos=a(m.vertices,'co',3,'f4');idx=a(m.loops,'vertex_index',1,'i4').reshape(-1,3)
    n=a(m.corner_normals,'vector',3,'f4');uv=a(m.uv_layers.active.uv,'vector',2,'f4')
    mat=m.materials[0];im=next(t.image for t in mat.node_tree.nodes if t.type=='TEX_IMAGE')
    assert im.packed_file and bytes(im.packed_file.data)==(root/'T_Triton_BaseColor.png').read_bytes()
    matrix=np.asarray(o.matrix_world)
    return pos,idx,n,uv,matrix
result={'v2_glb_sha256':H((base/'SM_Triton.glb').read_bytes()),'v3_glb_sha256':H((out/'SM_Triton.glb').read_bytes())}
assert result['v2_glb_sha256']==V2
all_reopened={}
for fmt in ['blend','fbx']:
    a1=get(base,fmt);a2=get(out,fmt)
    result[fmt]={}
    for key,x,y in zip(['native_position','native_loop_indices','native_corner_normals','native_uv','node_world_matrix'],a1,a2):
        err=float(np.max(np.abs(x.astype('f8')-y.astype('f8'))))
        result[fmt][key]={'max_abs_error':err,'identical':x.tobytes()==y.tobytes(),'count':len(x)}
        assert x.tobytes()==y.tobytes(),(fmt,key,err)
    result[fmt]['packed_png_sha256']=H((out/'T_Triton_BaseColor.png').read_bytes());all_reopened[fmt]=a2
p1,f1,n1,uv1,M1=all_reopened['blend'];p2,f2,n2,uv2,M2=all_reopened['fbx']
# FBX V2/V3 import preserves source loop sequence in this pipeline.
np.testing.assert_array_equal(f1,f2)
result['v3_blend_to_fbx_uv_max_abs_error']=float(np.max(np.abs(uv1-uv2)))
assert result['v3_blend_to_fbx_uv_max_abs_error']<1.1e-6
(out/'qa'/'NativePairReadback_V2_V3.json').write_text(json.dumps(result,indent=2));print('Native readback done',result['v3_blend_to_fbx_uv_max_abs_error'])
