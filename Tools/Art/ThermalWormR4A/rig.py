from anatomy import *
import numpy as np
from mathutils.bvhtree import BVHTree
from pathlib import Path
import json
b=bpy
OUT=Path('SourceArt/MarsSystem/Mars/EcoBase/R4A_Worm').resolve()
TOOLS=Path(__file__).parent
MASTER=OUT/'ThermalWorm_R4A_Master.blend'
def heat(a):return 1-1.95*a if a<1/3 else .525*(1-a)
def driver(sock,rig,distance,expression,prop='default_value'):
 d=sock.driver_add(prop).driver
 v=d.variables.new();v.name='x';v.type='TRANSFORMS'
 t=v.targets[0];t.id=rig;t.bone_target=MAW;t.transform_type='LOC_X';t.transform_space='LOCAL_SPACE'
 d.expression=expression.replace('@','(x/%.9f)'%distance)
def material(obj,young,rig,d):
 age='Juvenile' if young else 'Adult'
 images={}
 for key in ('BaseColor','Roughness','Normal','Metallic','HeatMask'):
  im=b.data.images.load(str(OUT/'Textures'/('T_'+age+'_'+key+'.png')))
  if key!='BaseColor':im.colorspace_settings.name='Non-Color'
  images[key]=im
 for i,label in enumerate(['MineralArmor','ThermalSeams','CuteFace_Skin','Maw_Teeth','CuteEyes']):
  mat=b.data.materials.new('M_Worm_'+label+('_Young' if young else ''));mat.use_nodes=True
  obj.data.materials.append(mat)
  nt=mat.node_tree;bs=nt.nodes['Principled BSDF']
  def feed(pin,x):
   if isinstance(x,b.types.NodeSocket):nt.links.new(x,pin)
   else:pin.default_value=x
  def node(kind,x,y):
   n=nt.nodes.new('ShaderNode'+kind);n.location=(x,y);return n
  def mix(x,y,f,a,c,mode='MIX'):
   n=node('MixRGB',x,y);n.blend_type=mode
   for pin,val in zip(n.inputs,(f,a,c)):feed(pin,val)
   return n.outputs[0]
  def mathop(x,y,op,a,c):
   n=node('Math',x,y);n.operation=op;feed(n.inputs[0],a);feed(n.inputs[1],c);return n.outputs[0]
  def mono(v):return (v,v,v,1)
  bs.location=(380,210);nt.nodes['Material Output'].location=(710,210)
  inputs={}
  for j,(key,im) in enumerate(images.items()):
   n=node('TexImage',-1480,500-j*330);n.image=im;inputs[key]=n.outputs[0]
  for k in ('Roughness','Metallic'):feed(bs.inputs[k],inputs[k])
  normal=node('NormalMap',-740,-420);feed(normal.inputs['Color'],inputs['Normal']);normal.inputs['Strength'].default_value=.48
  feed(bs.inputs['Normal'],normal.outputs[0])
  heatnode=node('Value',-1130,650);heatnode.name=heatnode.label='HeatAlpha';h=heatnode.outputs[0]
  driver(h,rig,d,'max(0,1.95*@-0.95,0.525*@)')
  vc=node('VertexColor',-1120,190);vc.layer_name='Masks'
  sep=node('SeparateXYZ',-920,190);feed(sep.inputs[0],vc.outputs[0]);r,g,blue=sep.outputs
  shade=mix(-730,280,r,mono(.24),mono(1.34))
  base=mix(-520,260,1,inputs['BaseColor'],shade,'MULTIPLY')
  if i==0:
   base=mix(-270,360,h,base,mix(-480,530,1,base,(1.24,.14,.086,1),'MULTIPLY'))
  if i==4:
   base=mix(-150,310,r,inputs['BaseColor'],mono(1))
   feed(bs.inputs['Specular IOR Level'],.18);feed(bs.inputs['Coat Weight'],.235);feed(bs.inputs['Roughness'],.118)
   feed(bs.inputs['Emission Color'],r);feed(bs.inputs['Emission Strength'],3)
  elif i==2:
   # The blue-grey dorsal epidermis blends into warm ventral skin.
   pigment=mix(-250,550,h,(.20,.33,.49,1),(.38,.062,.037,1))
   base=mix(10,240,g,base,pigment,'MULTIPLY')
   feed(bs.inputs['Subsurface Weight'],.065);feed(bs.inputs['Subsurface Scale'],.002)
  else:
   temp=mathop(-986,-81,'POWER',h,.28)
   glow=mix(-730,-120,temp,(.014,.85,.97,1) if i!=3 else (.4,.015,.01,1),(1,.046 if not young else .152,.003,1))
   power=mathop(-520,-90,'MULTIPLY',h,[8.4,14,0,1.8][i]*(.39 if young else 1))
   power=mathop(-310,-120,'ADD',power,[.085,.73,0,.025][i])
   mask=inputs['HeatMask']
   if i==0:
    # Incandescence grows from the undercut to the bevel.
    rim=mathop(-750,-715,'SUBTRACT',1,r)
    rim=mathop(-530,-715,'POWER',rim,3.8)
    rim=mathop(-305,-695,'MULTIPLY',rim,.48)
    mask=mathop(-133,-526,'ADD',rim,mask)
   if i==3:mask=mathop(-300,-350,'MULTIPLY',mask,mathop(-620,-320,'MULTIPLY',r,r))
   feed(bs.inputs['Emission Color'],glow);feed(bs.inputs['Emission Strength'],mathop(30,-140,'MULTIPLY',power,mask))
  feed(bs.inputs['Base Color'],base)
def make(young):
 F=Form(young);scale=F.scale
 name='SK_JTS_ThermalWorm'+('_Juvenile' if young else '')+'_R4A'
 mesh=b.data.meshes.new(name);mesh.from_pydata(F.v,[],F.f)
 s=b.context.scene;obj=b.data.objects.new(name,mesh);s.collection.objects.link(obj)
 bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
 bad=sum(not e.is_manifold or not e.is_contiguous for e in bm.edges)
 bm.to_mesh(mesh);bm.free()
 uv=mesh.uv_layers.new(name='MineralAtlas')
 for p,(m,sm,coords) in zip(mesh.polygons,F.data):
  p.material_index=[0,1,2,3,4,3,4][m];p.use_smooth=sm
  a,c,e,f=regions[m]
  for li in p.loop_indices:
   u,v=coords[mesh.loops[li].vertex_index]
   uv.data[li].uv=(a+.012+u*(e-a-.024),c+.012+v*(f-c-.024))
 rgb=mesh.color_attributes.new(name='Masks',type='FLOAT_COLOR',domain='POINT')
 for i,val in enumerate(F.rgb):rgb.data[i].color=(val,0,0,1)
 for i in F.groups['Muzzle']+F.groups['Belly']:
  p=F.v[i]/scale
  shade=clamp((p.z+.275+abs(p.y)*.16)*3.6) if i in F.morph['LipAperture'] else clamp((p.z+.31)*4)
  rgb.data[i].color=(F.rgb[i],shade,0,1)
 for tag,ids in F.groups.items():
  if tag in ('Enamel','Glint','Eye'):
   for i in ids:rgb.data[i].color=(F.rgb[i],float(tag=='Enamel'),0,1)
 for i,weights in enumerate(F.w):
  for k,w in weights.items():
   if w:(obj.vertex_groups.get(k) or obj.vertex_groups.new(name=k)).add([i],w,'REPLACE')
 arm=b.data.armatures.new(name+'_Skeleton');rig=b.data.objects.new('Rig_'+('Juvenile' if young else 'Adult'),arm);s.collection.objects.link(rig)
 b.context.view_layer.objects.active=rig;rig.select_set(True);rig.show_in_front=False
 obj.modifiers.new('Skin','ARMATURE').object=rig
 b.ops.object.mode_set(mode='EDIT')
 def joint(key,p,parent=None):
  e=arm.edit_bones.new(key);e.head=p*scale;e.tail=e.head+Y*(.17*scale)
  if parent:e.parent=arm.edit_bones[parent]
 joint('Root',X*0);parent='Root'
 for i in reversed(range(11)):
  joint(SP[i],-X*F.step*i,parent);parent=SP[i]
 joint(COL,X*0,parent);joint(HEAD,X*.76,COL);joint(MAW,X*.38,HEAD)
 for k,(p,_,_) in F.hinges.items():joint(k,p,HEAD)
 for i in range(10):
  for j in range(-2,3):joint(plate(i,j),-X*F.step*(i+.5),SP[i])
 b.ops.object.mode_set(mode='OBJECT')
 # Local translation of the retract bone controls all morph targets, including
 # during reversed playback and NLA take baking. Distance in model metres.
 d=1.56*scale
 obj.shape_key_add(name='Basis')
 for k,delta in F.morph.items():
  key=obj.shape_key_add(name=k,from_mix=False)
  for i,p in delta.items():key.data[i].co=p
  driver(key,rig,d,{'LipAperture':'min(1,max(0,(@-0.28)*2.56))','BrowFocus':'min(1,max(0,(@-0.255)*2.25))','RollSheath':'min(1,max(0,(@-0.36)/0.64))','InvertThroat':'max(0,1.56*(@-max(0,(@-0.36)/0.64)))'}[k],'value')
 material(obj,young,rig,d)
 def animate(reverse):
  rig.animation_data_clear()
  for frame in range(37):
   u=frame/36;o=1-u;v=o*o*(3-2*o);t=36-frame if reverse else frame
   # The tail rolls to the left as the forebody loses height.
   points=[X*0];rots=[]
   for i in range(11):
    yaw=interp([0,4,13,25,42,62,85,108,131,154,176][i],[0,0,0,0,0,0,2,6,16,34,57][i],v)
    pitch=[0,22,47,66,68,48,22,5,0,0,0][i]*v*(.73 if young else 1)
    pitch+=[0,17,14,5,2,2,2,4,7,10,9][i]*(1-v)*(.98 if not young else 1.16)
    rot=M.Rotation(radians(-yaw),3,'Z')@M.Rotation(-radians(pitch),3,'Y')
    rots.append(rot)
    if i<10:points.append(points[-1]-rot@X*F.step)
   base=M.Translation(Z*scale*max((1.13 if i==0 else .74-.41*(i/10)**3)-p.z for i,p in enumerate(points)))
   targets={}
   def pose(k,mat):
    pb=rig.pose.bones[k];prev=pb.rotation_quaternion.copy();rest=pb.bone.matrix_local
    par=pb.parent.bone.matrix_local
    pb.matrix_basis=rest.inverted()@par@targets.get(pb.parent.name,M.Identity(4)).inverted()@mat
    targets[k]=mat
    if prev.dot(pb.rotation_quaternion)<0:pb.rotation_quaternion.negate()
    for attr in ['location','rotation_quaternion']:pb.keyframe_insert(attr,frame=t)
   for i in reversed(range(11)):
    pose(SP[i],base@M.Translation(points[i]*scale)@rots[i].to_4x4())
   for k,(p,axis,angle) in F.hinges.items():
    pb=rig.pose.bones[k];pb.rotation_quaternion=M.Rotation(radians(angle*v),3,axis).to_quaternion()
    pb.keyframe_insert('rotation_quaternion',frame=t)
   pb=rig.pose.bones[MAW];pb.location=X*(o*d);pb.keyframe_insert('location',frame=t)
   pb=rig.pose.bones[HEAD];pb.location=X*(-.062*scale*(1-v));pb.keyframe_insert('location',frame=t)
  act=rig.animation_data.action
  act.name=('Juvenile_' if young else '')+('TamedToUntamed' if reverse else 'UntamedToTamed')
  act.use_fake_user=True
  for fc in act.layers[0].strips[0].channelbag(act.slots[0]).fcurves:
   for p in fc.keyframe_points:p.interpolation='LINEAR'
  return act
 rev=animate(True);act=animate(False)
 bones={p.name:p.parent.name if p.parent else None for p in arm.bones}
 stats=dict(name=name,vertices=len(mesh.vertices),tris=len(mesh.loop_triangles),non_manifold=bad,rest_length_m=max(p.x for p in F.v)-min(p.x for p in F.v),bones=bones,segments=F.n,groups={k:len(ids) for k,ids in F.groups.items()},material_slots=[m.name for m in mesh.materials])
 print(name,stats['tris'],bad,stats['rest_length_m'],flush=True)
 return obj,rig,act,rev,F,stats
