import bpy as b,bmesh,sys,random
from math import *
from mathutils import Vector as V,Matrix as M
from pathlib import Path
out=Path(__file__).parent
tau=2*pi
X=V((1,0,0))
def radial(a):return V((0,sin(a),cos(a)))
def ring(n,fn):return [fn(i*tau/n) for i in range(n)]
def build(baby):
 b.ops.wm.read_factory_settings(use_empty=True)
 b.context.preferences.filepaths.save_version=0
 random.seed(12)
 s=b.context.scene
 s.render.fps=30;s.frame_start=0;s.frame_end=36
 name='SK_JTS_ThermalWorm'+('_Juvenile' if baby else '')
 verts=[];faces=[];mats=[];weights=[];colors=[]
 def loft(rows,bone,mat,col,smooth=True,loop=False):
  start=len(verts);n=len(rows[0])
  def face(f,i):
   faces.append(f);mats.append((mat(i) if callable(mat) else mat,smooth))
  for i,row in enumerate(rows):
   k=len(verts)
   for j,p in enumerate(row):
    verts.append(p);weights.append(bone(i) if callable(bone) else {bone:1})
    colors.append(col(i,j) if callable(col) else col)
   if i or loop:
    l=k-n if i else start+n*(len(rows)-1)
    for j in range(n):
     u=(j+1)%n;face((l+j,l+u,k+u,k+j),i)
  if not loop:
   face(tuple(range(start,start+n)),0);face(tuple(range(k,k+n)),len(rows))
 spine=['Spine_%02d'%(i+1) for i in range(11)]
 collar='Neck_Collar_Sheath';head='Head_Root_Tuck';maw='InnerMaw_Retract'
 step=.1314
 def rad(t):return (.164+.04*sin(pi*t/10)-.115*(t/10)**4)*(.85 if baby else 1)
 def blend(t):
  t=min(10,max(0,t-.5));i=int(t)
  return {spine[i]:1-(t-i),spine[i+1]:t-i} if i<10 else {spine[10]:1}
 def body(t,a,r):
  return V((-step*t,r*sin(a),r*(cos(a) if cos(a)>0 else .86*cos(a)*(1+.23*sin(a)**2))))
 plates=[];blocks=[]
 N=12 if baby else 8
 loft([ring(32,lambda a:body(t,a,rad(t)+.016*cos(t*tau-pi))) for t in [i/N for i in range(10*N+1)]],lambda i:blend(i/N),2,lambda i,j:(.65+.19*cos(i*tau/N-pi),0,0))
 for i in range(10):
  for j in range(-2,3):
   a=j*.967+random.uniform(-.023,.023)
   r=rad(i+.5)
   key='Seg_%02d_Plate_%d'%(i+1,j+3)
   plates.append((key,spine[i],a,i))
   if baby:
    loft([[body(i+.5+.014*cos(q),a+.39*sin(q),r+.0165+h) for q in [k*tau/16 for k in range(16)]] for h in [-.006,.002]],spine[i],1,(.32,int(j!=0),0))
    continue
   outline=[(-.46,-.25),(-.30,-.46),(.17,-.45),(.56,-.19),(.45,.17),(.23,.445),(-.34,.44),(-.47,.14)]
   outline=[(u+random.uniform(-.044,.044),v+random.uniform(-.022,.022)) for u,v in outline]
   tilt=random.uniform(-.12,.12)
   def plate(u,v,h):
    t=i+.5+.91*u+tilt*v
    return body(t,a+v*.91,rad(t)+h+.021*u+.006*sin(8*v+i+j))
   blocks.append((key,len(verts),48))
   loft([[plate(u*f,v*f,h) for u,v in outline] for f,h in [(.89,.007),(1,.012),(1,.029),(.974,.035),(.88,.039),(.42,.044)]],key,0,lambda k,l:([.17,.28,.38,.98,.77,.58][k]+.08*cos(l*3+i),0,0),False)
   if j<2:
    loft([[body(i+u,a+.484+v,rad(i+u)+h) for u,v in [(.03,-.023),(.52,-.041),(.95,-.02),(.95,.024),(.52,.031),(.03,.024)]] for h in [-.009,.018]],spine[i],1,(.18,int(j not in (-1,0)),0))
   loft([[body(i+.005+u+.068*cos(v*8),a+v,rad(i+.018)+h) for u,v in [(-.052,-.49),(.052,-.49),(.048,0),(.048,.49),(-.052,.49),(-.052,0)]] for h in [-.018,.014]],spine[i],1,lambda k,l:(.13+.35*(l in (2,5)),int(j!=0),0))
 blocks.append((spine[-1],len(verts),96))
 loft([ring(24,lambda a:radial(a)*r+X*x+V((0,0,.16*(x+1.31)))) for x,r in [(-1.309,rad(10)),(-1.36,.056),(-1.433,.025),(-1.444,.01)]],spine[-1],2 if baby else 0,(.6,0,0),baby)
 for j in range(9):
  a=j*tau/9
  blocks.append((collar,len(verts),40))
  loft([[radial(a+v*f)*r+X*(.055+u*f+.007*cos(v*8)) for u,v in [(-.079,-.2),(-.043,-.34),(.052,-.34),(.077,-.18),(.069,.22),(.043,.34),(-.048,.34),(-.079,.15)]] for f,r in [(.91,.202),(1,.208),(1,.22),(.96,.227),(.83,.23)]],collar,2 if baby else 0,lambda i,j:(.85 if i==3 else .51,0,0),baby)
 loft([ring(32,lambda a:X*(.004+min(i,40)*.0053)+radial(a)*(.155+.01*cos(i*pi/4))) for i in range(41)]+[ring(32,lambda a:X*x+radial(a)*r) for x,r in [(.224,.19),(.234,.186),(.229,.135),(.04,.112)]],lambda i:{collar:1-min(i,40)/40,head:min(i,40)/40} if i!=44 else {collar:1},lambda i:3 if i==44 else (0 if i in (41,42) and not baby else 2),lambda i,j:(.55+.25*cos(i*pi/4),0,0),True,True)
 petals={}
 def oval(c,axis,r,d,bone,mat,col,n=18):
  side=V((0,1,0));up=axis.cross(side).normalized();side=up.cross(axis)
  loft([ring(n,lambda q:c+axis*d*sin(t)+(side*cos(q)+up*sin(q))*r*cos(t)) for t in [-1.53+i*3.06/14 for i in range(15)]],bone,mat,col)
 def tooth(c,a,L,bone):
  R=radial(a);T=X.cross(R)
  loft([ring(7,lambda q:c-R*L*t+X*L*(.66*t-.62*t*t)+(T*sin(q)+X*cos(q))*L*w) for t,w in [(0,.23),(.22,.255),(.6,.16),(.98,.012)]],bone,3,lambda i,j:([.42,1,.73,.03][i],1,0))
 for z in (1,-1):
  for y in (1,-1):
   bone='Petal_'+('U' if z>0 else 'L')+('L' if y>0 else 'R')
   direction=V((0,y,z)).normalized()
   petals[bone]=direction
   # A flexible commissure spans the soft neck and the inside of each rigid valve.
   tangent=X.cross(direction)
   def web(u,q):
    return X*(.196+.084*u+.016*cos(q)) + direction*(.125+.012*u+.014*sin(q)) + tangent*(.042*cos(q))
   loft([ring(12,lambda q:web(k/4,q)) for k in range(5)],lambda k:{head:1-k/4,bone:k/4},3,lambda k,j:(.41+.22*sin(j*2),0,0))
   def shell(i,j,h=0):
    t=.0005+1.5695*i/14;a=j*pi/28
    taper=max(0,(i-10)/4)**2
    w=sin(t)*sin(a)*(1-h/.194-.127*taper)
    return V((.245+(.211-h)*cos(t),y*(.0015+.194*w),z*(.0015+(.17-h-.017*taper)*sin(t)*cos(a))-.025*(1-w*w)*(1-taper*.72)-.016*sin(w*pi*2)+.014*w**4))
   # Closed two-sided shell, built from cross sections around each quadrant.
   rows=[]
   for i in range(15):
    rows.append([shell(i,j) for j in range(15)]+[shell(i,j,.042) for j in reversed(range(15))])
   loft(rows,bone,lambda i:0 if i>=12 and not baby else 2,(1,1,0))
   for k in range(len(faces)-422,len(faces)-2):
    if 15<=(k-(len(faces)-422))%30<29:mats[k]=(3,True)
   for c in range(len(colors)-450,len(colors)):
    if (c-len(colors))%30>=15:colors[c]=(.48+.22*cos(c*2.1),0,0)
   for start in (0,7):
    def rim(u,v,h):
     t=1.184+u*.109
     a=(start+3.42+v*2.98)*pi/28
     return V((.245+.211*cos(t),y*(.002+(.194+h)*sin(t)*sin(a)),z*(.002+(.17+h)*sin(t)*cos(a))-.025*(1-(sin(t)*sin(a))**2)-.012*sin(sin(t)*sin(a)*tau)))
    loft([[rim(u*f,v*f,h) for u,v in [(-.85,-.85),(-.58,-1),(.63,-1),(1,-.48),(.93,.84),(.48,1),(-.58,1),(-1,.36)]] for f,h in [(1,-.013),(1,.009),(.95,.015),(.79,.02)]],bone,0,lambda i,j:([.32,.53,.89,.62][i],0,0),baby)
   for j in [3,6,9,12]:
    p=shell(10,j,.041);a=atan2(p.y,p.z+.025)
    tooth(p,a,.019,bone)
   if z>0:
    p=shell(5.7,10.15);axis=V((.84,.52*y,.16)).normalized()
    rr=.031 if baby else .027
    oval(p-axis*.003,axis,rr*1.21,.015,bone,2,(.61,1,0))
    oval(p+axis*.006,axis,rr,rr,bone,4,(0,0,0),24)
    oval(p+axis*.006+V((.86,.25*y,.43))*rr,axis,.004,.003,bone,4,(1,0,0),8)
 loft([ring(48,lambda a:X*x+radial(a)*(r+.003*cos(16*a))) for x,r in [(-.107,.014),(-.09,.045),(-.05,.06),(-.04,.057),(.005,.078),(.02,.075),(.05,.102),(.075,.104),(.099,.126),(.121,.12),(.139,.132),(.153,.147),(.15,.16),(.126,.169),(.08,.127),(-.08,.078),(-.117,.012)]],maw,3,lambda i,j:(.13+.58*i/15+.14*cos(j*pi*2/3),0,0))
 for k,(n,x,r,l) in enumerate([(12,.14,.138,.055),(16,.075,.105,.036),(20,.005,.079,.022)]):
  for j in range(n):
   a=(j+.47*k)*tau/n;tooth(X*x+radial(a)*r,a,l,maw)
 mesh=b.data.meshes.new(name);mesh.from_pydata(verts,[],faces)
 obj=b.data.objects.new(name,mesh);s.collection.objects.link(obj)
 for f,(m,sm) in zip(mesh.polygons,mats):f.material_index=m;f.use_smooth=sm
 bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
 assert all(e.is_manifold and e.is_contiguous for e in bm.edges)
 bm.to_mesh(mesh);bm.free()
 b.context.view_layer.objects.active=obj;obj.select_set(True)
 b.ops.object.mode_set(mode='EDIT');b.ops.mesh.select_all(action='SELECT')
 b.ops.uv.smart_project(angle_limit=radians(63),island_margin=.0018,scale_to_bounds=True)
 b.ops.object.mode_set(mode='OBJECT')
 attr=mesh.color_attributes.new(name='Masks',type='FLOAT_COLOR',domain='POINT')
 for c,rgb in zip(attr.data,colors):c.color=(*rgb,1)
 print(name,len(verts),sum(len(f)-2 for f in faces),flush=True)
 for i,d in enumerate(weights):
  assert abs(sum(d.values())-1)<.0001
  for key,w in d.items():
   if w:(obj.vertex_groups.get(key) or obj.vertex_groups.new(name=key)).add([i],w,'REPLACE')
 arm=b.data.armatures.new('Skeleton');rig=b.data.objects.new('Armature',arm);s.collection.objects.link(rig)
 b.context.view_layer.objects.active=rig;rig.select_set(True)
 obj.modifiers.new('Skin','ARMATURE').object=rig
 b.ops.object.mode_set(mode='EDIT')
 def joint(key,p,parent=None):
  e=arm.edit_bones.new(key);e.head=p;e.tail=p+V((0,.04,0))
  if parent:e.parent=arm.edit_bones[parent]
 joint('Root',X*0)
 parent='Root'
 for i in reversed(range(11)):
  joint(spine[i],-X*step*i,parent);parent=spine[i]
 joint(collar,X*0,parent);joint(head,X*.245,collar);joint(maw,X*.1,head)
 for key,v in petals.items():joint(key,X*.208+v*.188,head)
 for key,parent,a,i in plates:joint(key,X*(-step*(i+.5)),parent)
 b.ops.object.mode_set(mode='OBJECT')
 def pose(f,key,mat):
  pb=rig.pose.bones[key];previous=pb.rotation_quaternion.copy();pb.matrix=mat
  if previous.dot(pb.rotation_quaternion)<0:pb.rotation_quaternion.negate()
  for prop in ['location','rotation_quaternion','scale']:pb.keyframe_insert(prop,frame=f)
  b.context.view_layer.update()
 def animate(reverse):
  rig.animation_data_clear()
  for f,h,yaw,angle,tuck,scale,forward in [(0,1,0,80,0,1,.18),(12,.59,.25,40,0,.25,.025),(24,.14,.64,0,0,.15,0),(30,.04,.85,0,1,.15,0),(36,0,1,0,1,.15,0)]:
   if reverse:f=36-f
   pos=V((0,0,.18))
   T=M.Translation
   def rot(i):return M.Rotation(radians(yaw*[0,6,26,54,81,110,139,164,185,201,219][i]),4,'Z')@M.Rotation(-radians(h*[0,28,65,88,91,72,33,7,0,0,0][i]),4,'Y')
   pts=[pos]
   for i in range(10):pts.append(pts[-1]-rot(i)@X*step+V((0,0,(1-h)*((.86*(rad(i+1)-rad(i))-.005*(i==8)+.005*(i==9))-((.04 if baby else .034) if i in (0,1) else 0)))))
   shift=V((0,0,max([.231-pts[0].z]+[.86*rad(i)-p.z+.014 for i,p in enumerate(pts)])))
   pose(f,'Root',M.Identity(4))
   for i in reversed(range(11)):pose(f,spine[i],T(pts[i]+shift)@rot(i))
   base=T(pts[0]+shift)@rot(0)
   pose(f,collar,base@T(X*.06*tuck))
   H=base@T(X*(.245-.1*tuck))
   pose(f,head,H)
   pose(f,maw,H@T(X*(forward-.145))@M.Scale(scale,4))
   for key,v in petals.items():pose(f,key,H@T(v*.188-X*.037)@M.Rotation(radians(angle),4,X.cross(v)))
  act=rig.animation_data.action
  for fc in act.layers[0].strips[0].channelbag(act.slots[0]).fcurves:
   for k in fc.keyframe_points:k.interpolation='LINEAR'
  act.name='Anim_'+('TamedToUntamed' if reverse else 'UntamedToTamed');act.use_fake_user=True
  return act
 rev=animate(True);act=animate(False)
 if not baby:
  sys.path.insert(0,str(out))
  import numpy as np
  from plates import resolve
  xyz=np.array(verts)
  points=[];rotations=[]
  for f in range(37):
   s.frame_set(f)
   transforms={p.name:np.array(p.matrix@p.bone.matrix_local.inverted()) for p in rig.pose.bones}
   rows=[]
   for key,k,n in blocks:
    tr=transforms[key]
    pts=xyz[k:k+n]@tr[:3,:3].T+tr[:3,3]
    rows.append(pts[(np.arange(48)*max(1,n//48))%n])
   points.append(rows)
   rotations.append([transforms[key][:3,:3] for key,_,_,_ in plates])
  offsets=resolve(np.array(points),len(plates))
  for clip in (rev,act):
   rig.animation_data.action=clip
   for f in range(37):
    for j,(key,_,_,_) in enumerate(plates):
     p=rig.pose.bones[key]
     p.location=rotations[f][j].T@offsets[f,j]
     p.keyframe_insert('location',frame=f if clip==act else 36-f)
   for fc in clip.layers[0].strips[0].channelbag(clip.slots[0]).fcurves:
    for k in fc.keyframe_points:k.interpolation='LINEAR'
 hot=[]
 for i,label in enumerate(['MineralArmor','ThermalSeams','CuteFace_Skin','Maw_Teeth','CuteEyes']):
  mat=b.data.materials.new('M_Worm_'+label);mesh.materials.append(mat);mat.use_nodes=True
  nt=mat.node_tree;bs=nt.nodes.get('Principled BSDF')
  def node(kind):return nt.nodes.new('ShaderNode'+kind)
  def feed(sock,val):
   if isinstance(val,b.types.NodeSocket):nt.links.new(val,sock)
   else:sock.default_value=val
  def mix(f,a,d,mode='MIX'):
   m=node('MixRGB');m.blend_type=mode
   for sock,val in zip(m.inputs,[f,a,d]):feed(sock,val)
   return m.outputs[0]
  vc=node('VertexColor');vc.layer_name='Masks';sep=node('SeparateXYZ');feed(sep.inputs[0],vc.outputs[0])
  r,g=sep.outputs[:2];heat=node('Value');heat.name='HeatAlpha';hot.append(heat)
  def rgb(h):return tuple((int(h[k:k+2],16)/255)**2.2 for k in (0,2,4))+(1,)
  if i==0:
   color=mix(heat.outputs[0],rgb('4D555F'),rgb('5C3B32'))
   color=mix(r,rgb('161721'),mix(.20,color,rgb('929BA7')))
   noise=node('TexNoise');noise.inputs['Scale'].default_value=170
   bump=node('Bump');feed(bump.inputs['Height'],noise.outputs[0]);feed(bump.inputs['Strength'],.19);feed(bump.inputs['Distance'],.002);feed(bs.inputs['Normal'],bump.outputs[0])
   color=mix(.48,color,noise.outputs[0],'MULTIPLY')
  if i==1:
   color=mix(heat.outputs[0],mix(g,rgb('4CE0FF'),rgb('FFB85C')),mix(r,rgb('FF2200'),rgb('FFAA22')))
   feed(bs.inputs['Emission Color'],color)
   feed(bs.inputs['Emission Strength'],mix(heat.outputs[0],(2,2,2,1),(14,14,14,1)))
  if i==2:color=mix(r,rgb('383233'),mix(g,rgb('AC9580' if baby else '897E75'),rgb('BCC2C7')))
  if i==3:color=mix(g,mix(r,rgb('27060C'),rgb('A33529')),mix(r,rgb('281917'),rgb('D6C5B3')))
  if i==4:
   color=mix(r,rgb('07080B'),rgb('FFFFFF'));feed(bs.inputs['Coat Weight'],1);feed(bs.inputs['Emission Color'],r);feed(bs.inputs['Emission Strength'],2)
  feed(bs.inputs['Base Color'],color);feed(bs.inputs['Roughness'],[.8,.48,.66,.22,.04][i])
  if i==0:feed(bs.inputs['Metallic'],.05)
  if i==2:feed(bs.inputs['Subsurface Weight'],.12);feed(bs.inputs['Subsurface Scale'],.003)
  for j,n in enumerate(nt.nodes):
   if n!=bs and n.type!='OUTPUT_MATERIAL':n.location=(-180*(j//3+1),280*(j%3))
 for n in hot:
  for f,v in [(0,1),(12,.35),(24,.1),(36,0)]:
   n.outputs[0].default_value=v;n.outputs[0].keyframe_insert('default_value',frame=f)
 s.render.engine='CYCLES';s.cycles.samples=10;s.cycles.use_denoising=True
 s.render.resolution_x=960;s.render.resolution_y=800;s.render.resolution_percentage=100
 s.world=b.data.worlds.new('Studio');s.world.color=(.19,.21,.24)
 b.ops.mesh.primitive_plane_add(size=200)
 for p,energy,size in [((2,-3,4),290,3),((-2,2,3),420,2),((3,2,1),95,2)]:
  b.ops.object.light_add(type='AREA',location=p);l=b.context.object;l.data.energy=energy;l.data.shape='DISK';l.data.size=size;l.rotation_euler=(-V(p)).to_track_quat('-Z','Y').to_euler()
 b.ops.object.camera_add();cam=s.camera=b.context.object;cam.data.type='ORTHO'
 for f,view,width in [(0,(1,-1.23,.32),1.9),(36,(1,-1.45,.65),1.55),(36,(1,0,.03),.66),(12,(1,-.65,.2),1.1),(30,(.55,-1,.21),1.13)]:
  s.frame_set(f);b.context.view_layer.update()
  center=rig.pose.bones[head].head.copy()
  if width>1.2:center+=V((-.16,-.24 if f else 0,-.32 if not f else 0))
  cam.location=center+V(view)*3;cam.rotation_euler=(-V(view)).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=width
  s.render.filepath=str(out/(name+'_%d_%d.png'%(f,width*100)))
  if 'export' not in sys.argv and 'probe' not in sys.argv:b.ops.render.render(write_still=True)
 s.frame_set(36)
 b.ops.object.select_all(action='DESELECT');obj.select_set(True);rig.select_set(True);b.context.view_layer.objects.active=rig
 b.ops.wm.save_as_mainfile(filepath=str(out/(name+'.blend')))
 if 'export' in sys.argv:
  # Bake centimetres into data rather than leaving a 100x FBX armature node.
  s.unit_settings.system='METRIC';s.unit_settings.scale_length=.01
  mesh.transform(M.Scale(100,4));arm.transform(M.Scale(100,4))
  for clip in [act,rev]:
   for fc in clip.layers[0].strips[0].channelbag(clip.slots[0]).fcurves:
    if fc.data_path.endswith('.location'):
     for pt in fc.keyframe_points:pt.co.y*=100
     fc.update()
  for clip in [None,act,rev]:
   rig.animation_data.action=clip
   if not clip:
    for p in rig.pose.bones:p.matrix_basis=M.Identity(4)
   s.frame_set(0)
   b.ops.export_scene.fbx(filepath=str(out/((name if not clip else name+'_'+clip.name)+'.fbx')),use_selection=True,mesh_smooth_type='FACE',add_leaf_bones=False,bake_anim=bool(clip),bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,bake_anim_simplify_factor=0,colors_type='LINEAR',axis_forward='-Y',axis_up='Z')
for juvenile in [False,True]:build(juvenile)
