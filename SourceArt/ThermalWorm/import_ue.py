import unreal as u
from pathlib import Path
art=Path(__file__).parent
base='/Game/Space/Planets/MarsSystem/Mars'
dest=base+'/Creatures/ThermalWorm'
tools=u.AssetToolsHelpers.get_asset_tools()
lib=u.EditorAssetLibrary
def log(v):u.log_warning('WORM '+str(v))
def setp(o,**kw):
 for k,v in kw.items():o.set_editor_property(k,v)
def load(name):
 path=dest+'/'+name
 return u.load_asset(path) if lib.does_asset_exist(path) else None
def save(o):
 assert lib.save_loaded_asset(o,False),o
def fbx(name,file,sk=None,anim=False):
 if load(name):return load(name)
 task=u.AssetImportTask()
 opt=u.FbxImportUI()
 typ=u.FBXImportType.FBXIT_ANIMATION if anim else u.FBXImportType.FBXIT_SKELETAL_MESH
 setp(opt,automated_import_should_detect_type=False,original_import_type=typ,mesh_type_to_import=typ,import_as_skeletal=True,import_mesh=not anim,import_animations=anim,import_materials=False,import_textures=False,create_physics_asset=False)
 if sk:setp(opt,skeleton=sk)
 if not anim:
  setp(opt.skeletal_mesh_import_data,vertex_color_import_option=u.VertexColorImportOption.REPLACE,normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
 else:
  setp(opt.anim_sequence_import_data,use_default_sample_rate=True)
 setp(task,filename=str(art/(file+'.fbx')),destination_path=dest,destination_name=name,automated=True,replace_existing=False,options=opt,save=True,factory=u.FbxFactory())
 tools.import_asset_tasks([task])
 log(task.imported_object_paths)
 assert load(name),name
 return load(name)
name='SK_JTS_ThermalWorm'
adult=fbx(name,name)
sk=adult.skeleton
assert sk
save(sk)
young=fbx(name+'_Juvenile',name+'_Juvenile',sk)
for mesh in [adult,young]:
 log(mesh.get_bounds())
 log([str(m.material_slot_name) for m in mesh.materials])
for clip in ['Anim_UntamedToTamed','Anim_TamedToUntamed']:
 seq=fbx(clip,name+'_'+clip,sk,True)
 log(seq.get_play_length())
 assert abs(seq.get_play_length()-1.2)<.04
save(sk)
log('IMPORTED')
def texture(key,normal):
 name='T_Worm_Mineral_'+key
 if not load(name):
  t=u.AssetImportTask()
  setp(t,filename=str(art/(name+'.png')),destination_path=dest,destination_name=name,automated=True,save=True)
  tools.import_asset_tasks([t])
 a=load(name)
 setp(a,srgb=False,compression_settings=u.TextureCompressionSettings.TC_NORMALMAP if normal else u.TextureCompressionSettings.TC_MASKS)
 save(a)
 return a
normal=texture('N',True)
masks=texture('Masks',False)
E=u.MaterialEditingLibrary
P=u.MaterialProperty
def material(label):
 key='M_Worm_'+label
 mat=load(key) or tools.create_asset(key,dest,u.Material,u.MaterialFactoryNew())
 E.delete_all_material_expressions(mat)
 idx=0
 def node(kind,**kw):
  nonlocal idx
  idx+=1
  n=E.create_material_expression(mat,getattr(u,'MaterialExpression'+kind),-2100+240*(idx//5),220*(idx%5))
  setp(n,**kw)
  return n
 def val(x):
  if isinstance(x,str):
   return node('Constant3Vector',constant=u.LinearColor(*[(int(x[i:i+2],16)/255)**2.2 for i in (0,2,4)],1))
  if isinstance(x,(int,float)):return node('Constant',r=float(x))
  return x
 def wire(x,n,pin):
  v=val(x);src,port=v if isinstance(v,tuple) else (v,'')
  assert E.connect_material_expressions(src,port,n,pin),(src,port,pin)
 def op(kind,a,b,t=None):
  n=node(kind)
  wire(a,n,'A');wire(b,n,'B')
  if t is not None:wire(t,n,'Alpha')
  return n
 def mix(a,b,t):return op('LinearInterpolate',a,b,t)
 def mul(a,b):return op('Multiply',a,b)
 def prop(k,v):
  v=val(v);src,port=v if isinstance(v,tuple) else (v,'')
  assert E.connect_material_property(src,port,getattr(P,'MP_'+k)),k
 vc=node('VertexColor');r=(vc,'R');g=(vc,'G')
 if label in ['ThermalSeams','MineralArmor']:heat=node('ScalarParameter',parameter_name='HeatAlpha',default_value=1.)
 if label=='MineralArmor':
  color=mix('18191D',mix(mix('49423D','863027',heat),'685D4F',.31),r)
  grain=node('TextureSample',texture=masks,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
  prop('NORMAL',node('TextureSample',texture=normal,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL))
  color=mul(color,mix(.84,1.13,(grain,'B')))
  rough=mix(.72,.94,(grain,'G'));prop('METALLIC',0)
  prop('AMBIENT_OCCLUSION',mul((grain,'R'),mix(.54,1,r)))
 if label=='ThermalSeams':
  flow=node('Panner',speed_x=.013,speed_y=.022)
  grain=node('TextureSample',texture=masks,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
  wire(flow,grain,'UVs')
  color=mix(mix('705C48','95826B',g),mix('FF2200','F54B18',mix(r,(grain,'B'),.32)),heat)
  pulse=node('Sine',period=2.8)
  wire(node('Time'),pulse,'')
  prop('EMISSIVE_COLOR',mul(color,mul(mix(.025,3.6,heat),op('Add',1,mul(.08,pulse)))))
  rough=.8
 if label=='CuteFace_Skin':
  color=mix('383233',mix('756E68','9CA3A8',g),r);rough=mix(.78,.66,g)
  setp(mat,shading_model=u.MaterialShadingModel.MSM_SUBSURFACE)
  prop('SUBSURFACE_COLOR',mul(.12,color));prop('OPACITY',.88)
 if label=='Maw_Teeth':
  color=mix(mix('21060C','831D19',r),mix('281917','D6C5B3',r),g);rough=mix(.22,.35,g)
 if label=='CuteEyes':
  setp(mat,shading_model=u.MaterialShadingModel.MSM_CLEAR_COAT)
  color=mix('07080B','FFFFFF',r);rough=.04
  setp(mat,use_material_attributes=True)
  attrs=node('MakeMaterialAttributes')
  log(E.get_material_expression_input_names(attrs))
  def field(k,val):
   pin=next(str(p) for p in E.get_material_expression_input_names(attrs) if str(p).replace(' ','').lower()==k.lower())
   wire(val,attrs,pin)
  field('BaseColor',color);field('Roughness',rough);field('ClearCoat',1);field('ClearCoatRoughness',.04);field('EmissiveColor',mul(2,r))
  prop('MATERIAL_ATTRIBUTES',attrs)
 else:
  prop('BASE_COLOR',color);prop('ROUGHNESS',rough)
 E.set_material_usage(mat,u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
 E.layout_material_expressions(mat);E.recompile_material(mat);save(mat)
 return mat
materials=[material(key) for key in ['MineralArmor','ThermalSeams','CuteFace_Skin','Maw_Teeth','CuteEyes']]
for mesh in [adult,young]:
 slots=list(mesh.materials)
 for slot in slots:
  m=next(m for m in materials if m.get_name() in str(slot.material_slot_name))
  setp(slot,material_interface=m)
 assert len(slots)==5
 setp(mesh,materials=slots);save(mesh)
log('MATERIALS')
