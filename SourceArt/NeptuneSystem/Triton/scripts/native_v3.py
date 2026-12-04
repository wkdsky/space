"""Change only the packed albedo of the existing V2 Blender material, then export FBX."""
from pathlib import Path
import hashlib, sys
import bpy
sys.path.insert(0,str(Path(__file__).resolve().parent))
from patch_glb_v3 import V2,chunks,digest
base,out=map(lambda p:Path(p).resolve(),sys.argv[sys.argv.index('--')+1:])
assert digest((base/'SM_Triton.glb').read_bytes())==V2
bpy.ops.wm.open_mainfile(filepath=str(base/'Triton.blend'))
mesh,=[o for o in bpy.context.scene.objects if o.type=='MESH']
mat,=mesh.data.materials[:]
image_node,=[n for n in mat.node_tree.nodes if n.type=='TEX_IMAGE']
old=image_node.image
assert bytes(old.packed_file.data)==(base/'T_Triton_BaseColor.png').read_bytes()
png=(out/'T_Triton_BaseColor.png').read_bytes()
hd,bd=chunks((out/'SM_Triton.glb').read_bytes())
view=hd['bufferViews'][hd['images'][0]['bufferView']]
i=view['byteOffset']
assert bd[i:i+view['byteLength']]==png
name,path,colorspace=old.name,old.filepath,old.colorspace_settings.name
im=bpy.data.images.load(str(out/'T_Triton_BaseColor.png'),check_existing=False)
im.colorspace_settings.name=colorspace
im.pack()
image_node.image=im
bpy.data.images.remove(old)
im.name=name
im.filepath='//T_Triton_BaseColor.png'
assert bytes(im.packed_file.data)==png
bpy.context.preferences.filepaths.save_version=0
bpy.context.view_layer.objects.active=mesh
mesh.select_set(True)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Triton.blend'),compress=True)
bpy.ops.export_scene.fbx(filepath=str(out/'SM_Triton.fbx'),use_selection=True,object_types={'MESH'},axis_forward='-Z',axis_up='Y',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',bake_space_transform=False,mesh_smooth_type='OFF',path_mode='COPY',embed_textures=True,bake_anim=False,add_leaf_bones=False)
