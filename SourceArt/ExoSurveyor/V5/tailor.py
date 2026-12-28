"""Build V5 in Blender from the untouched UAL1 bind scene. Dimensions in cm."""
import bpy, json, struct, hashlib, sys
from math import *
from mathutils import Vector, Matrix, Quaternion
from pathlib import Path
V=Path(__file__).resolve().parent
S=bpy.context.scene
arm=bpy.data.objects['Armature']
old=next(o for o in S.objects if o.type=='MESH')
mats=list(old.data.materials)
hero=old.name
fp='SK_JTS_ExoSurveyor_FirstPersonArms'
bpy.data.objects.remove(old,do_unlink=True)
verts=[];weights=[];faces=[];tiles=[];uvs=[];armset=set()
def blend(a,b,t):
 t=max(0,min(1,t));t=t*t*(3-2*t)
 return {a:1-t,b:t}
def add(p,w):
 verts.append(tuple(v*.01 for v in p))
 w=w(p) if callable(w) else w
 weights.append({w:1} if isinstance(w,str) else w)
 return len(verts)-1
def face(ids,k,uv=None):
 faces.append(ids);tiles.append(k)
 if uv is None:uv=[(0,0),(1,0),(1,1),(0,1)]
 if k>=0:uv=[((k%4+.045+.91*u)/4,1-(k//4+.955-.91*v)/4) for u,v in uv]
 uvs.append(uv)
def sp(a,t):return copysign(abs(a)**t,a)
def grid(rows,k,wrap=True,flip=False):
 n=len(rows[0]);m=len(rows)
 for j in range(m-1):
  for i in range(n if wrap else n-1):
   r=(i+1)%n
   ids=[rows[j][i],rows[j][r],rows[j+1][r],rows[j+1][i]]
   uv=[(a/(n if wrap else n-1),b/(m-1)) for a,b in [(i,j),(i+1,j),(i+1,j+1),(i,j+1)]]
   face(ids[::-1] if flip else ids,k,uv[::-1] if flip else uv)
def loft(c,profile,k,w,n=20,e=1,axis='z',warp=None,caps=True):
 # local section basis X,Y about Z, or Y,Z about X, or X,Z about -Y
 rows=[]
 for j,r in enumerate(profile):
  z,a,b,*offset=r;dx,dy=(offset+[0,0])[:2]
  row=[]
  for i in range(n):
   t=tau*i/n-pi*1.5
   x=dx+a*sp(cos(t),e);y=dy+b*sp(sin(t),e)
   p=Vector(dict(z=(x,y,z),x=(z,x,y),f=(x,-z,y))[axis])+Vector(c)
   if warp:p=warp(p,t,j)
   row.append(add(p,w))
  rows.append(row)
 grid(rows,k)
 if caps:
  for ids in [rows[0][::-1],rows[-1]]:
   face(ids,k,[(.5+.46*cos(tau*i/n),.5+.46*sin(tau*i/n)) for i in range(n)])
def pad(c,d,k,w,e=.43,n=8,axis='f',bevel=.22):
 a,b,h=[v/2 for v in d];z=h*(1-bevel)
 loft(c,[(-h,a*.87,b*.87),(-z,a,b),(z,a,b),(h,a*.87,b*.87)],k,w,n,e,axis)
def pipe(pts,r,k,w,n=8):
 rows=[];p=list(map(Vector,pts));x=None
 for i,c in enumerate(p):
  z=(p[min(i+1,len(p)-1)]-p[max(0,i-1)]).normalized()
  x=(z.orthogonal() if x is None else x-z*x.dot(z)).normalized();y=z.cross(x)
  rows.append([add(c+r*(x*cos(tau*j/n)+y*sin(tau*j/n)),w) for j in range(n)])
 grid(rows,k)
def plate(c,a,b,k,w,back=False):
 x,y,z=c
 ids=[add((x+i*a*.5,y,z+j*b*.5),w) for i,j in [(-1,-1),(1,-1),(1,1),(-1,1)]]
 face([ids[j] for j in (1,0,3,2)] if back else ids,k)
def body(p):
 z=p.z
 if z<111:return blend('pelvis','spine_01',(z-98)/13)
 if z<124:return blend('spine_01','spine_02',(z-111)/13)
 return blend('spine_02','spine_03',(z-124)/10)
ch='spine_03';hd='Head';hip='pelvis'
loft((0,0,0),[(86,12,8,0,2),(89,16,10,0,2),(95,18,12,0,2),(102,16,11),(110,14,10),(116,15,11),(122,16,11),(133,19,12),(140,20,11),(145,18,10),(148,11,9)],1,body,32,.85)
for z,a,b,k,h in [(99,17.6,12,7,3),(102,17,12,3,3),(104,16.8,11.9,2,1),(106,16.5,11.6,11,2),(109,15.4,11,4,2),(113,15.6,11.3,10,2),(117,16,11.5,10,2)]:
 pad((0,.55,z),(2*a,2*b,h),k,body,.81,28,'z')
pad((0,-11.75,102),(8,5,2.3),3,hip)
pad((0,-13.1,102),(5,2.4,.9),11,hip)
loft((0,0,0),[(118,12,10),(120,15,12),(126,17.8,13.4),(134,19.1,14),(139,19.3,13.6),(143,18.5,12),(147,14,10),(149,10,9)],0,body,32,.79,warp=lambda p,t,j:p+Vector((0,-.6,abs(p.x)*.18 if j<3 else 0)))
# Life support instrumentation recessed within a stepped ceramic rim.
pad((0,-13.48,141.18),(6.3,3.86,1.42),3,ch)
plate((0,-14.22,141.18),5.85,3.5,12,ch)
pad((0,-14.3,132),(15.8,10.5,3.2),3,ch)
pad((0,-15.8,132),(14.9,9.4,2.1),0,ch)
pad((-2.2,-16.9,132.3),(8,5.5,.9),4,ch)
plate((-2.2,-17.37,132.3),7.35,4.9,13,ch)
for i in range(3):pad((4,-17,130+i*2.15),(3.8,1.35,.8),2 if i==2 else 3,ch,.52,8)
for s in [-1,1]:
 for x,z in [(11.3,126),(12.8,141)]:
  y=-12 if z==126 else -10.45
  pad((s*x,y,z),(4.6,6,3),7,body)
  pad((s*x,y-1.4,z),(4.4,3.6,1.3),11,body)
  pad((s*x,y-2,z),(3,1.45,.55),2,body)
 pipe([(s*12,8,142),(s*13,4,147),(s*13,-3,147),(s*12.8,-9,143),(s*12.8,-11,140)],1.43,7,ch)
 pipe([(s*15,11,120),(s*16,6,117),(s*16,-4,115),(s*14,-9,115),(s*10,-12,119),(s*9,-13,123)],.86,3,body)
 pad((s*9,-13,123),(3.8,4.2,2.4),11,body)
 pad((s*12,.4,95),(11.8,22,10),0,hip,.66,16,'z')
 pad((s*15,-7,96),(5.5,7.4,5.8),7,hip)
# Pressure dome and spindle
for z,a,b,h,k,w in [(148.7,13.7,12.2,2.8,3,ch),(150.3,13.4,12.3,1,2,ch),(151.5,13,12,1.8,11,'neck_01'),(153.8,12,11.5,4.3,4,'neck_01')]:
 pad((0,0,z),(a*2,b*2,h),k,w,1,32,'z')
loft((0,0,0),[(152.5,9,10),(154,11,12),(157,12.3,13),(161,13,13.5),(166,13.35,13.8),(170,12.76,13.2),(173,11.55,12.3),(175.6,9.55,10.25),(177.5,6.6,7.3),(178.5,3.3,3.7),(178.75,.8,.9)],0,hd,40,.95)
# Continuous compound-curvature visor with layered gasket and brow.
for k,span,lo,hi,depth in [(3,1.36,156,174.5,0),(11,1.295,156.55,173.85,.34),(4,1.265,156.9,173.51,.54),(-2,1.175,157.55,172.93,.73)]:
 rows=[]
 for j in range(13 if k==-2 else 5):
  row=[];v=j/(12 if k==-2 else 4)
  for i in range(29):
   u=i/14-1;t=u*span
   z=lo+(hi-lo)*v+(1-2*v)*abs(u)**5*2.55
   r=sqrt(1-((z-165)/15.6)**2)
   row.append(add(((14.4*r+depth)*sin(t),-(16.55*r+depth)*cos(t),z),hd))
  rows.append(row)
 grid(rows,k,False)
pipe([(14*sin(t*.09),-16.15*cos(t*.09),155.6+2.5*(t/15)**2) for t in range(-15,16)],1.18,0,hd,10)
pad((0,-16.91,155.6),(6.2,2.53,1.87),3,hd,.46,12)
for i in range(-2,3):pad((i*.91,-17.88,155.6),(.41,1.44,.33),4,hd,.74,6)
for s in [-1,1]:
 pipe([(s*4.85,-8.71,174.96),(s*5.21,-5.1,177),(s*5.2,0,178),(s*5.06,5,177),(s*4.51,10.14,174.1)],.26,3,hd,6)
 pad((s*5.4,12.04,166.8),(4,4,2.15),3,hd)
 pad((s*5.4,13.11,166.8),(2.3,1.3,.51),2,hd)
for s in [-1,1]:
 pad((s*13.25,.15,164),(9,10.8,3.4),3,hd,.69,16,'x')
 pad((s*14.4,.4,164),(7.8,9.3,2.4),0,hd,.65,16,'x')
 pad((s*15.6,.5,164),(5.3,5.3,.95),11,hd,1,16,'x')
 pad((s*16.12,.5,164),(3.6,3.6,.52),4,hd,1,16,'x')
 pad((s*13.3,-4.45,168),(3.7,3.1,4.4),3,hd)
 pad((s*13.3,-6.71,168),(2.75,1.85,.53),-5,hd)
 pad((s*13.45,-2.9,159.4),(3,1.9,4.2),2,hd)
# Backpack flanks, recessed thermal core, guards, short antenna
loft((0,16,0),[(106,9,4),(109,12,7),(116,14.5,8),(134,15.6,8.8),(144,14.7,7.8),(149,11.7,6.3),(150,9.4,5)],3,ch,24,.53)
loft((0,20,0),[(109,7,3),(111,10,5),(118,11.4,6),(140,12,6.65),(146,10,5),(148,8,3)],0,ch,24,.48)
pad((0,26,129),(14,29,2.7),4,ch)
for j in range(9):
 pad((0,27.48,118+j*2.03),(10.2,1,1.5),3,ch,.47,8)
pad((0,27.43,139.4),(10.6,6.1,1.46),3,ch)
plate((0,28.19,139.4),7,5.45,12,ch,True)
for s in [-1,1]:
 loft((s*13,17,0),[(111,1,1.5),(113,3,4.5),(118,3.7,5.4),(138,3.7,5.4),(142,3,4.8),(144,1,2)],0,ch,16)
 for z in (118,137):pad((s*13,17,z),(7.9,11.45,2.3),3,ch,.88,12,'z')
 pad((s*8.45,26.2,129),(2.81,24,2.55),3,ch)
 pad((s*8.45,27.46,129),(1.63,22,.39),4,ch)
 x=s*8.45;u0=.05 if s==1 else .55
 face([add((x+dx,27.68,z),ch) for dx,z in [(.61,118.6),(-.61,118.6),(-.61,139.4),(.61,139.4)]],-1,[(u0,0),(u0+.4,0),(u0+.4,1),(u0,1)])
 pad((s*9.4,24.5,114),(3.9,3,2.8),2,ch)
pipe([(-8,19,146),(-8,19,151),(-6,19,152.8),(6,19,152.8),(8,19,151),(8,19,146)],.97,3,ch)
pad((11,18,148),(2.4,3,10),4,ch,.85,10,'z')
pad((11,18,153),(2.2,2.7,1),2,ch,.85,10,'z')
def folds(lo,hi,a,b,count):
 return [(lo+(hi-lo)*i/(2*count),a*(1 if i%2 else .84),b*(1 if i%2 else .84)) for i in range(2*count+1)]
for s,side in [(1,'_l'),(-1,'_r')]:
 x=8.9*s
 thigh,shin,foot,toe,upper,lower,hand,clav=[k+side for k in ['thigh','calf','foot','ball','upperarm','lowerarm','hand','clavicle']]
 def leg(p):
  if p.z>84:return blend(thigh,hip,(p.z-84)/14)
  if p.z>39:return blend(shin,thigh,(p.z-46)/14)
  return blend(foot,shin,(p.z-6)/10)
 def boot(p):return blend(foot,toe,(-p.y-8)/8)
 def wrinkle(p,t,j):
  return p+Vector((.24*cos(3*t+j),.26*sin(4*t-j),.84*sin(t*2+j*.54)))
 loft((x,0,0),[(8,5.4,6.3,0,3),(17,6.3,6.5,0,3),(24,6.3,7,0,2),(28,7,7.3,0,2),(31,6.85,7.5,0,2),(34,7.8,8,0,2),(40,7.9,8.9,0,2),(45,7.35,7.8,0,1),(49,6.65,7.3),(54,6.4,6.85),(59,6.7,7.7),(63,7.84,8.7),(68,8.55,9.55),(72,8.28,9.6),(77,8.8,10.2),(83,9,10.55),(89,9.2,10.4),(94,8,9.8),(98,6,7)],1,leg,20,.94,warp=wrinkle)
 loft((x,0,0),folds(45,61,8.1,8.6,6),10,leg,16,caps=False)
 pad((x,-6.95,53.5),(14.5,18.3,6.6),4,leg,.73,16)
 loft((x,-8.6,53.5),[(-1.4,6.85,8.4),(.6,7,8.5),(2.2,5.65,7.4),(2.7,4.96,6.4)],8,leg,16,.67,'f')
 pad((x,-11.2,51),(8.1,3.25,.97),6,leg)
 for z,a,b,k,h,y in [(64,8.7,9.85,7,3,0),(80,9.54,11.2,7,3,0),(39,8.3,9.5,7,2,2),(26,7.68,8.6,3,3.4,2.1),(24,7.45,8.55,2,1.61,2.1),(14,7.4,8.32,11,2,2.5)]:
  pad((x,y,z),(a*2,b*2,h),k,leg,.93,18,'z')
 pad((x+s*7.6,-.45,72),(15.2,18.5,6.2),7,thigh,.55,16,'x')
 pad((x+s*10,0,77.5),(15.5,7,2.6),1,thigh,.49,12,'x')
 pad((x+s*11.2,0,74),(3,7,1.5),3,thigh,.47,8,'x')
 pad((x+s*12,0,74),(2.45,3.4,.55),2,thigh,.47,8,'x')
 pad((x,-9.55,80),(5.8,3.7,1.8),3,thigh)
 pad((x,-10.45,80),(3,1.45,.6),11,thigh)
 loft((x,2.8,0),folds(14.5,24,7.36,8.22,4),10,leg,16)
 pad((x,-5.9,33),(10.25,11,3.4),8,shin,.62,12)
 pipe([(x+s*6,-4,41),(x+s*6.5,-4,34),(x+s*5.7,-4,27)],.52,3,shin)
 loft((x,0,0),[(3,7.2,15.5,0,-5.1),(5,7.4,16,0,-5.3),(8,7.35,15.65,0,-5.24),(10,7.06,14.97,0,-4.8),(11.6,6.92,11,0,-1),(15,6.8,8,0,2.7),(18,6.6,7.42,0,3)],6,boot,24,.68)
 pad((x,-5,3.2),(15.6,33.7,3.85),4,boot,.53,20,'z')
 for j in range(8):
  pad((x,-19+j*4,1.1),(12.6 if j in (0,7) else 15,2.72,2.2),6,boot,.45,8,'z')
 loft((x,-13,0),[(4.5,7.52,8.75),(7,7.59,8.9),(9.9,7.01,8.33),(11.3,5.65,6.9)],8,boot,16,.62)
 for z,y in [(11,-8.6),(12.8,-6.4)]:pad((x,y,z),(13,3.2,2.2),7,boot,.53,12,'z')
 # Arm/hand surfaces use the same rings and interpolation for both meshes.
 start=len(verts)
 def sleeve(p):
  a=abs(p.x)
  if a<28:return blend(clav,upper,(a-12)/14)
  if a<60:return blend(upper,lower,(a-40.6)/12)
  return blend(lower,hand,(a-70.5)/7.4)
 def tube(profile,k,w=sleeve,n=14,e=1,wr=False):
  def bend(p,t,j):return p+Vector((.42*sin(t*2+j),.18*cos(t*3+j),.18*sin(t*4-j)))
  loft((0,6.6,144),[(s*a,*b) for a,*b in profile[::s]],k,w,n,e,'x',bend if wr else None)
 tube([(12,7,6),(16,9.6,8),(21,9.8,9),(26,8.6,8.6),(30,8,8.3),(34,7.6,7.4),(37,7.25,7.6),(41,6.35,6.5),(46,5.56,5.83),(51,5.89,5.5),(55,6.84,6.97),(60,6.15,6.45),(64,5.35,5.82),(69,5.09,5.08),(74,4.7,4.5),(77,4,3.25)],1,n=20,wr=True)
 tube([(13,6.75,6.1),(16,9.5,9),(20,10.6,10.58),(23,10.52,10.4),(26.4,9.76,9.86),(28,8.73,8.8)],0,n=24)
 tube([(26.1,9.1,9.2),(26.8,10,10),(28.6,9.5,9.6),(29,8.91,8.95)],3,n=20)
 tube([(28.6,8.6,8.6),(29.1,9.5,9.4),(31.5,9.11,9.16),(32,8,8)],0,n=20)
 tube(folds(39.6,52.9,7.5,7.36,6),10)
 pad((s*46.5,12.8,144),(13.6,10.8,4.6),4,sleeve,.74)
 pad((s*46.5,14.55,144),(11.3,9,3.3),8,sleeve,.71)
 for a,r,h,k in [(33,8.75,2.2,2),(37.8,8,2.85,7),(54.1,7.5,2.5,7),(65,6.35,2.25,3),(70.8,5.92,1.6,11),(72.4,6.18,1.75,2),(74.3,5.86,2.1,3),(75.65,5.45,1,11)]:
  pad((s*a,6.6,144),(r*2,r*2,h),k,sleeve,.96,16,'x')
 tube(folds(65.56,70.4,5.97,5.91,3),4)
 pad((s*59.3,6.6,149.7),(10.7,9.2,3.9),0,lower,.56,12,'z')
 pad((s*59.3,6.6,151.57),(8.7,6.5,.9),3,lower,.4,12,'z')
 for j in range(3):pad((s*59.3,5+j*1.6,152.11),(6.4,.76,.3),2 if j==0 else 4,lower,.45,8,'z')
 pad((s*59.4,.39,144),(8.5,6.81,2.48),3,lower)
 plate((s*59.4,-.89,144),7.33,5.85,12 if s==1 else 5,lower)
 tube([(74,4,3),(77,4.5,3.3),(80,5.1,3.6),(84,5.43,3.27),(86.8,4.76,2.71),(88.1,4.25,1.78)],9,hand,16,.8)
 pad((s*81.4,6.65,146.65),(8.8,9.1,2.48),8,hand,.73,12,'z')
 for j in range(4):pad((s*85,3.55+2.32*j,146.44),(3,1.99,1.75),3,hand,.79,8,'z')
 for finger in ['index','middle','ring','pinky','thumb']:
  names=[finger+'_%02d'%i+('_leaf' if i==4 else '')+side for i in range(1,5)]
  pts=[arm.data.bones[b].head_local*100 for b in names]
  direction=(pts[-1]-pts[0]).normalized()
  ax=direction.cross(Vector((0,0,1))).normalized();ay=direction.cross(ax)
  rows=[]
  for j in range(3):
   for f,r in [(-.17 if j==0 else 0,.92),(.18,1.06),(.67,1),(.89,.89)]+([(.99,.66),(1.06,.22)] if j==2 else []):
    rad=r*([1.27,1.21,1.14][j] if finger!='thumb' else [1.83,1.57,1.42][j])*(.9 if finger=='pinky' else 1)
    w=blend(names[j-1] if j else hand,names[j],(f+.23)/.46) if f<.25 else blend(names[j],names[j+1],(f-.77)/.46) if j<2 else names[j]
    center=pts[j].lerp(pts[j+1],f)
    rows.append([add(center+rad*(ax*cos(i*pi/4)+ay*1.16*sin(i*pi/4)),w) for i in range(8)])
  for j in range(len(rows)-1):
   grid(rows[j:j+2],9 if j%4 in (2,3) or j>=10 else 1)
  face(rows[-1],9,[(.5+.4*cos(i*pi/4),.5+.4*sin(i*pi/4)) for i in range(8)])
 armset.update(range(start,len(verts)))
def mesh(name,arms):
 inds=sorted(armset) if arms else range(len(verts))
 lookup={i:j for j,i in enumerate(inds)}
 sel=[i for i,f in enumerate(faces) if f[0] in lookup]
 me=bpy.data.meshes.new(name)
 me.from_pydata([verts[i] for i in inds],[],[[lookup[l] for l in faces[i]] for i in sel])
 ob=bpy.data.objects.new(name,me);S.collection.objects.link(ob)
 ob.parent=arm;ob.modifiers.new('UAL1','ARMATURE').object=arm
 groups={b.name:ob.vertex_groups.new(name=b.name) for b in arm.data.bones}
 for i,j in lookup.items():
  for b,w in weights[i].items():
   if w>.00001:groups[b].add([j],w,'REPLACE')
 for mat in mats:me.materials.append(mat)
 uv=me.uv_layers.new(name='UVMap')
 for p,i in zip(me.polygons,sel):
  p.use_smooth=len(p.vertices)==4 and tiles[i]!=-1
  p.material_index=max(0,-tiles[i])
  for idx,v in zip(p.loop_indices,uvs[i]):uv.data[idx].uv=v
 me.update()
 print('V5',name,len(inds),sum(len(p.vertices)-2 for p in me.polygons))
 return ob
def read(f):
 b=f.read_bytes();n=struct.unpack_from('<I',b,12)[0]
 return json.loads(b[20:20+n]),bytearray(b[28+n:])
def ibm(j):
 a=j['accessors'][j['skins'][0]['inverseBindMatrices']]
 v=j['bufferViews'][a['bufferView']];i=v.get('byteOffset',0)+a.get('byteOffset',0)
 return slice(i,i+a['count']*64)
oldj,oldb=read(V.parent/'V4'/(hero+'.glb'))
metrics=json.loads((V.parent/'V4/ual1_rig_metrics.json').read_text())['skeleton']
def export(ob):
 bpy.ops.object.select_all(action='DESELECT')
 ob.select_set(True);arm.select_set(True);bpy.context.view_layer.objects.active=arm
 f=V/(ob.name+'.glb')
 bpy.ops.export_scene.gltf(filepath=str(f),use_selection=True,export_animations=False,export_materials='PLACEHOLDER',export_yup=True,export_skins=True,export_extras=False)
 j,b=read(f);skin=j['skins'][0]
 names=[j['nodes'][i]['name'] for i in skin['joints']]
 assert sorted(names)==sorted(metrics['joint_order'])
 mapping=bytes([metrics['joint_order'].index(n) for n in names]+list(range(len(names),256)))
 done=set()
 for p in j['meshes'][0]['primitives']:
  idx=p['attributes']['JOINTS_0']
  if idx in done:continue
  done.add(idx)
  attr=j['accessors'][idx];assert attr['componentType']==5121
  view=j['bufferViews'][attr['bufferView']]
  start=view.get('byteOffset',0)+attr.get('byteOffset',0)
  end=start+4*attr['count']
  b[start:end]=b[start:end].translate(mapping)
 j['nodes']=oldj['nodes'][:65]+[dict(mesh=0,name=ob.name,skin=0),oldj['nodes'][-1]]
 j['scenes']=oldj['scenes']
 skin['joints']=oldj['skins'][0]['joints']
 b[ibm(j)]=oldb[ibm(oldj)]
 assert hashlib.sha256(b[ibm(j)]).hexdigest()==metrics['inverse_bind_matrices_sha256']
 j['materials']=[dict(name=m.name) for m in mats]
 for p,idx in zip(j['meshes'][0]['primitives'],sorted(set(p.material_index for p in ob.data.polygons)),strict=True):p['material']=idx
 js=json.dumps(j,separators=(',',':')).encode()
 js+=b' '*(-len(js)%4)
 f.write_bytes(struct.pack('<4sIII4s',b'glTF',2,len(js)+len(b)+28,len(js),b'JSON')+js+struct.pack('<I4s',len(b),b'BIN\0')+b)
full=mesh(hero,False)
arms=mesh(fp,True)
export(full);export(arms)
arms.hide_render=True;arms.hide_set(True)
bpy.context.preferences.filepaths.save_version=0
preview=V.parents[2]/'Saved/MarsEcoBaseRedo/R7_Blender_Previews'
def srgb(c):return tuple((int(c[i:i+2],16)/255)**2.2 for i in (0,2,4))+(1,)
def shader(mat,color,metal,rough,glow=0):
 mat.use_nodes=True;tree=mat.node_tree;tree.nodes.clear()
 bs=tree.nodes.new('ShaderNodeBsdfPrincipled')
 bs.inputs['Base Color'].default_value=srgb(color)
 bs.inputs['Metallic'].default_value=metal;bs.inputs['Roughness'].default_value=rough
 bs.inputs['Emission Color'].default_value=srgb(color);bs.inputs['Emission Strength'].default_value=glow
 tree.links.new(bs.outputs[0],tree.nodes.new('ShaderNodeOutputMaterial').inputs[0])
 return tree,bs
palettes=[('e4dfcf','353940','b95e2b'),('999fa4','202831','268f99'),('d4bf9e','494541','747743'),('393c40','222326','e49d2d')]
def suit(mat,pal):
 t,bs=shader(mat,'aaaaaa',0,.5)
 def node(typ,*inputs):
  a=t.nodes.new('ShaderNode'+typ)
  for i,v in enumerate(inputs):
   if isinstance(v,bpy.types.NodeSocket):t.links.new(v,a.inputs[i])
   elif v is not None:a.inputs[i].default_value=v
  return a
 def sample(name):
  n=node('TexImage')
  n.image=bpy.data.images.load(str(V/'Textures'/('T_JTS_Suit_'+name+'.png')),check_existing=True)
  if name!='BaseColor':n.image.colorspace_settings.name='Non-Color'
  return n.outputs[0]
 color=sample('BaseColor')
 mask=node('SeparateColor',sample('ColorMask_RGB'))
 orm=node('SeparateColor',sample('ORM'))
 tint=(1,1,1,1)
 for i,c in enumerate(pal):tint=node('MixRGB',mask.outputs[i],tint,srgb(c)).outputs[0]
 multiply=node('MixRGB',1.,color,tint);multiply.blend_type='MULTIPLY'
 for k,s in [('Base Color',multiply.outputs[0]),('Roughness',orm.outputs[1]),('Metallic',orm.outputs[2]),('Normal',node('NormalMap',.57,sample('Normal')).outputs[0])]:t.links.new(s,bs.inputs[k])
suit(mats[0],palettes[0])
bar,bs=shader(mats[1],'52ced6',.35,.26,1.45)
coord=bar.nodes.new('ShaderNodeTexCoord');sep=bar.nodes.new('ShaderNodeSeparateXYZ')
bar.links.new(coord.outputs['UV'],sep.inputs[0])
ramp=bar.nodes.new('ShaderNodeValToRGB');ramp.color_ramp.interpolation='CONSTANT'
ramp.color_ramp.elements[0].color=srgb('ed992a');ramp.color_ramp.elements[1].position=.5;ramp.color_ramp.elements[1].color=srgb('52ced6')
bar.links.new(sep.outputs[0],ramp.inputs[0]);bar.links.new(ramp.outputs[0],bs.inputs['Emission Color'])
shader(mats[2],'192431',.78,.115)
shader(mats[5],'daefec',.2,.28,1.2)
bpy.ops.wm.save_as_mainfile(filepath=str(V/(hero+'.blend')),relative_remap=False)
if sys.argv[-1]=='export':sys.exit(0)
S.render.engine='CYCLES';S.cycles.samples=3;S.cycles.use_denoising=True;S.cycles.max_bounces=3
S.render.resolution_percentage=100
S.world=bpy.data.worlds.new('Studio');S.world.color=(.125,.154,.19)
S.view_settings.view_transform='AgX'
def aim(o,pos,look):
 o.location=pos;o.rotation_euler=(Vector(look)-Vector(pos)).to_track_quat('-Z','Y').to_euler()
for loc,pwr,size in [((-2,-3,3.65),280,2.6),((2.5,-1,1.8),95,1.5),((1,2,3),310,1.7),((-2,2,.8),80,1.4)]:
 bpy.ops.object.light_add(type='AREA');a=bpy.context.object;aim(a,loc,(0,0,1.25));a.data.energy=pwr;a.data.shape='RECTANGLE';a.data.size=size;a.data.size_y=.46*size
bpy.ops.object.camera_add();cam=S.camera=bpy.context.object;cam.data.type='ORTHO'
def shot(name,look,vec,width,res=(960,960)):
 aim(cam,Vector(look)+Vector(vec)*4,look)
 cam.data.ortho_scale=width;S.render.resolution_x,S.render.resolution_y=res
 S.render.filepath=str(preview/(name+'.png'))
 bpy.ops.render.render(write_still=True)
shot('front',(0,0,.89),(0,-1,0),2.05)
shot('back',(0,0,.89),(0,1,0),2.05)
shot('helmet',(0,-.01,1.624),(.46,-1,.09),.46,(960,840))
if sys.argv[-1]=='proof':sys.exit(0)
shot('left',(0,0,.89),(1,0,0),1.95,(640,1000))
shot('right',(0,0,.89),(-1,0,0),1.95,(640,1000))
shot('pack',(0,.18,1.29),(-.56,1,.22),.62)
shot('glove',(.805,.04,1.44),(.2,-.6,1),.42,(1040,740))
shot('knee',(.09,-.02,.52),(.9,-1,.15),.41)
shot('elbow',(.466,.06,1.44),(.1,1,.64),.33)
def rotate(b,axis,angle):
 bone=arm.pose.bones[b];m=bone.bone.matrix_local.to_quaternion()
 bone.rotation_mode='QUATERNION';bone.rotation_quaternion=m.inverted()@Quaternion(axis,radians(angle))@m
def pose(i):
 for b in arm.pose.bones:b.matrix_basis=Matrix.Identity(4)
 for s,side in [(1,'_l'),(-1,'_r')]:
  rotate('upperarm'+side,(0,1,0),s*[71,65,60,49,21,-38][i])
  rotate('lowerarm'+side,(0,0,1),-s*[11,26,60,91,105,55][i])
  rotate('thigh'+side,(1,0,0),[0,-28*s,-49*s,-57,-83,0][i])
  rotate('calf'+side,(1,0,0),[0,27+19*s,50+33*s,78,103,0][i])
  for f in ('index','middle','pinky','ring'):
   for j in (1,2,3):rotate(f+'_0'+str(j)+side,(0,1,0),s*[7,18,32,55,62,33][i])
 bpy.context.view_layer.update()
def lineup(name,count):
 obs=[]
 for i in range(count):
  pose(i if name=='poses' else 0)
  data=bpy.data.meshes.new_from_object(full.evaluated_get(bpy.context.evaluated_depsgraph_get()))
  o=bpy.data.objects.new('sample',data);S.collection.objects.link(o);obs.append(o)
  if name=='colors':
   o.data.materials[0]=mats[0].copy();suit(o.data.materials[0],palettes[i])
  o.location.x=(i-(count-1)*.5)*(1.28 if name=='poses' else .935)
  o.rotation_euler.z=.83 if name=='poses' else .19
 full.hide_render=True
 shot(name,(0,0,1),(.0,-1,.04),count*(1.34 if name=='poses' else .96),(2520,756) if name=='poses' else (1810,966))
 for o in obs:o.hide_render=True
lineup('colors',4);lineup('poses',6)
