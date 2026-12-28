"""V7. Run with Blender -b -P sculpt.py -- preview (then -- deliver)."""
from pathlib import Path
import bpy,bmesh,sys,struct,json,hashlib
from math import *
from mathutils import Vector as Vec, Matrix,Quaternion
from mathutils.bvhtree import BVHTree
import numpy as np
V=Path(__file__).resolve().parent
root=V.parents[2]
R8=V.parent/'V6_ConceptA'
hero='SK_JTS_ExoSurveyor_UAL1'
fp='SK_JTS_ExoSurveyor_FirstPersonArms'
preview=root/'Saved/MarsEcoBaseRedo/R82_Work/Fit'
bpy.ops.wm.open_mainfile(filepath=str(R8/(hero+'.blend')))
bpy.context.preferences.filepaths.save_version=0
S=bpy.context.scene
arm=S.objects['Armature']
old=S.objects[hero]
mats=list(old.data.materials)
bpy.data.objects.remove(S.objects[fp],do_unlink=True)
def active(o):
 bpy.ops.object.select_all(action='DESELECT')
 o.select_set(True);bpy.context.view_layer.objects.active=o
def apply(o,typ,**kw):
 active(o);m=o.modifiers.new(typ,typ)
 for k,v in kw.items():setattr(m,k,v)
 bpy.ops.object.modifier_apply(modifier=m.name)
def make(name,pts,polys):
 d=bpy.data.meshes.new(name);d.from_pydata(pts,[],polys);d.update()
 o=bpy.data.objects.new(name,d);S.collection.objects.link(o)
 return o
def clean(o,largest=False):
 bm=bmesh.new();bm.from_mesh(o.data)
 if largest:
  rest=set(bm.verts);groups=[]
  while rest:
   q=[rest.pop()]
   for v in q:
    for e in v.link_edges:
     w=e.other_vert(v)
     if w in rest:q.append(w);rest.remove(w)
   groups.append(q)
  bmesh.ops.delete(bm,geom=[v for g in sorted(groups,key=len)[:-1] for v in g],context='VERTS')
 bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
 bm.to_mesh(o.data);bm.free();o.data.update()
# Real rest mesh, baked to centimetres. Exclude the animation library's preview ball.
existing=set(S.objects)
bpy.ops.import_scene.gltf(filepath=str(root/'SourceAssets/Role/Universal Animation Library[Standard]/Unreal-Godot/UAL1_Standard.glb'))
src=S.objects['Mannequin']
pts=[src.matrix_world@v.co*100 for v in src.data.vertices]
assert len(pts)==8546
skin=make('UAL1 • anatomical tailoring block',pts,[tuple(f.vertices) for f in src.data.polygons])
for o in list(set(S.objects)-existing-{skin}):bpy.data.objects.remove(o,do_unlink=True)
for a in list(bpy.data.actions):
 if not a.users:bpy.data.actions.remove(a)
def sat(t):return min(1,max(0,t))
def sm(t):t=sat(t);return t*t*(3-2*t)
def g(x,r):return exp(-(x/r)**2)
# Lattice-like falloffs preserve the scanned silhouette through the hips and armpits.
for v,n in zip(skin.data.vertices,[q.normal.copy() for q in skin.data.vertices]):
 x,y,z=v.co;a=abs(x);s=copysign(1,x)
 if a>18 and z>127:
  k=sm((a-18)/10)
  y=6.6+(y-6.6)*(1+.06*k)-1.05*k*g(a-35,7)
  z=144+(z-144)*(1+.05*k)
 elif z<99:
  k=sm((99-z)/17)
  a+=(a-8.9)*k*(.11+.08*g(z-74,10)+.08*g(z-36,8))+.72*k*g(z-76,14)
  y+=k*(.66*g(z-35,12)-.51*g(z-70,11))
  if z<12:
   a=8.9+(a-8.9)*1.09
   z=1.3+z*.93
 elif z<153:
  a*=1+.057*g(z-136,11)+.045*g(z-104,6)
  y*=1-.085*g(z-137,15)
 v.co=(s*a,y,z)
active(skin)
skin.data.remesh_voxel_size=1.42
skin.data.use_remesh_preserve_volume=True
bpy.ops.object.voxel_remesh()
clean(skin,True)
apply(skin,'SMOOTH',factor=.78,iterations=6)
apply(skin,'SUBSURF',levels=1,render_levels=1)
print('BODY',len(skin.data.vertices),skin.dimensions,flush=True)
# Brush strokes over subdivided anatomy. Build out the sealed undersuit at the joint gaps.
for v,n in zip(skin.data.vertices,[q.normal.copy() for q in skin.data.vertices]):
 x,y,z=v.co;a=abs(x);s=copysign(1,x);d=.58
 if a>17 and z>126:
  d+=.73*g(a-25,6)+.62*g(a-35,8)+.64*g(a-47,3.7)+.56*g(a-56,7)
  d+=.55*g(a-34,6)*max(0,-n.y)+.4*g(a-39,6)*max(0,n.y)
  d+=.39*g(a-56,5)*max(0,n.z)
  # Pressure sleeve ease across the biceps and the inside of the elbow.
  d+=.88*g(a-36,11)+1.04*g(a-46,6)+.3*g(a-61,6)
  z-=1.35*g(a-20,7)
 elif z<98:
  d+=.61*g(z-73,10)+.64*g(z-53,6)+.87*g(z-35,7)+.61*g(z-12,6)
  d+=.58*g(z-52,3)*max(0,-n.y)+.88*g(z-36+s*(x-s*9)*.5,5.8)*max(0,n.y)
  d+=.74*g(z-72+s*(x-s*9)*.83,9)*max(0,-n.y)
  d+=.46*g(z-89,7)*max(0,n.y)
  # Extra ease above the boot, at the seat and along the side seam.
  ease=.88*g(z-22,9)+1.12*g(z-47,8)+.81*g(z-60,10)+.72*g(z-83,9)
  d+=ease*(.32+.68*sm((a-2)/6))
  if z<8:d+=.58
 elif z<152:
  d+=.54*g(z-133,9)+.5*g(z-101,5)
  # Jacket bridges the rib-to-waist hollow. Keep the tool belt fitted.
  a+=2.18*g(z-111,9)*sm((a-4)/8)+1.0*g(z-120,7)*sm((a-7)/9)
  d+=.83*g(z-111,8)+.46*g(z-121,6)
  if z>141 and a>5:
   z+=(151.9-.45*(a-6)-z)*sm((z-141)/8)*sm((a-5)/3)*.77
  if y<-3 and z>110:
   y+=.41*g(a,3)*g(z-145,3)-.48*g(z-134,6)
 v.co=Vec((s*a,y,z))+n*d
skin.data.update()
apply(skin,'SMOOTH',factor=.68,iterations=5)
for v,n in zip(skin.data.vertices,[q.normal.copy() for q in skin.data.vertices]):
 x,y,z=v.co;a=abs(x);s=copysign(1,x)
 if 125<z and a>27 and a<77:
  # Flexor and extensor taper; retain elbow and wrist landmarks.
  t=atan2(z-144,y-6.6)
  delta=.36*sin(t+.25)*g(a-55,6)-.39*g(a-47,3)
  v.co+=n*delta
 if z<11:
  v.co.z=max(1.12,z)
  if y<-8:v.co.z+=1.05*g(y+16,6)*sm((z-2)/3)
skin.data.update()
# Reshape the trapezius across the joined neck, clavicle and deltoid borders.
for v in skin.data.vertices:
 x,y,z=v.co;a=abs(x)
 if z>142 and a<28:
  k=sm((z-142)/7)*sm((a-5.5)/3)*sm((28-a)/7)
  v.co.z+=(152.3-.463*(a-6)-z)*k*.93
  if z>149 and a<13:v.co.x*=1-.34*sm((z-149)/4)
  if z>149 and a<13:v.co.y*=1-.44*sm((z-149)/4)
 if z<9:
  v.co.z=max(1.74,z)
 if 63<z<82:
  v.co.y+=1.25*g(z-73,7)*sm(-y/6)
skin.data.update()
apply(skin,'SMOOTH',factor=.66,iterations=3)
# Balanced expedition cut. Adjust the anatomical block before taking any shell impressions.
# The sampled shin axes bridge the knee and boot, retaining a modest posterior calf.
for v in skin.data.vertices:
 x,y,z=v.co;a=abs(x);s=copysign(1,x)
 if z>126 and 28<a<73:
  upper=sm((a-28)/8)
  fore=sm((a-43)/10)
  taper=sm((72.5-a)/10)
  center=5.66+1.86*sm((a-37)/12)-1.65*sm((a-55)/15)
  v.co.y=center+(y-center)*(1-(.066*upper+.096*fore)*taper)
  v.co.z=143.5+(z-143.5)*(1-(.046*upper+.117*fore)*taper)
 elif 10<z<66:
  t=sm((z-10)/10)*sm((66-z)/12)
  line=float(np.interp(z,[10,16,22,29,35,41,46,53,59,66],[3.55,4.85,5.25,5.85,5.85,4.5,2.35,-.85,-2,-2]))
  axis=4.42-.116*(z-16)+.78*g(z-34,8)
  v.co.y+=t*(axis-line-.071*(y-line)*g(z-36,9))
  v.co.x-=s*t*(.68*g(z-43,8)+.78*g(z-36,6)*(a-9.35)/8)
 elif 66<z<125:
  # Straight side seams and modest volume through the seat and front gusset.
  v.co.x+=s*sm((a-6)/11)*(.55*g(z-111,7)-.85*g(z-81,10))
  v.co.y-=.72*g(z-91,9)*sm((y-2)/7)
skin.data.update()
def tree(o):return BVHTree.FromPolygons([v.co for v in o.data.vertices],[tuple(f.vertices) for f in o.data.polygons])
bvh=tree(skin)
def front(x,z,back=False):
 return bvh.ray_cast(Vec((x,35 if back else -35,z)),Vec((0,-1 if back else 1,0)))[0]
for z in (12,20,35,46,53,64,74,84,91,100,110,122,130,140,146):
 print('profile',z,front(9,z),front(9,z,True))
for x in (6,10,15,20,25,30,37,46,54,65,72):
 print('shoulder',x,bvh.ray_cast(Vec((x,5,190)),Vec((0,0,-1)))[0],front(x,144))

# Captured surface samples retain the reference face's position. No analytic limb geometry.
parts=[]
def keep(o,k,region='body'):
 parts.append((o,k,region))
 return o
def emboss(name,rows,k,region,h=.62,lift=.14,target=skin,reverse=False,wing=False):
 n=len(rows[0])
 fs=[(a,a+1,a+1+n,a+n) for j in range(len(rows)-1) for i in range(n-1) for a in (j*n+i,)]
 pts=[p for r in rows for p in r]
 if None in pts:raise ValueError((name,pts.index(None)))
 o=make(name,pts,fs)
 face=o.data.polygons[len(fs)//2]
 if face.normal.dot(bvh.find_nearest(face.center)[1])<0:o.data.flip_normals()
 apply(o,'SHRINKWRAP',target=target,wrap_method='NEAREST_SURFACEPOINT',wrap_mode='ABOVE_SURFACE',offset=lift)
 if wing:
  for i,v in enumerate(o.data.vertices):
   u=(i%n)/(n-1);t=(i//n)/(len(rows)-1)
   v.co.x+=9.2*u**1.6-1.7*(2*t-1)**2+2.72*(1-u)**4*(2*t-1)**4
   v.co.z+=(144.4+.48*sin(pi*t)-v.co.z)*u**2.3-2.21*(1-u)*(2*t-1)**2+.38*sin(pi*t)
   v.co.y+=(5.3-v.co.y)*u**2*.93
 apply(o,'SOLIDIFY',thickness=h,offset=1.,use_even_offset=True)
 apply(o,'BEVEL',width=min(h*.32,.19),segments=2,angle_limit=.7)
 clean(o)
 return keep(o,k,region)
def thread(path,r,k,region='body'):
 c=bpy.data.curves.new('Seam','CURVE');c.dimensions='3D';c.bevel_depth=r;c.bevel_resolution=1;c.use_fill_caps=True
 sp=c.splines.new('POLY');sp.points.add(len(path)-1)
 for q,p in zip(sp.points,path):q.co=(*p,1)
 o=bpy.data.objects.new('Seam',c);S.collection.objects.link(o);active(o);bpy.ops.object.convert(target='MESH')
 keep(o,k,region)
def press(p,h=.12):
 return p+bvh.find_nearest(p)[1]*h
def run(points,back=False,h=.1):
 return [press(front(x,z,back),h) for (a,b),(c,d) in zip(points,points[1:]) for i in range(9) for x,z in [(a+(c-a)*i/9,b+(d-b)*i/9)]]+[press(front(*points[-1],back),h)]
def seq(n):return [j/n for j in range(n+1)]
def lerp(t,keys):
 return float(np.interp(t,*zip(*keys)))
def panel(x,t):
 a=abs(x)
 low=lerp(a,[(0,120.4),(7,120.4),(11,121.2),(15,125.4)])
 high=lerp(a,[(0,145.2),(4,145.2),(7,147.4),(12,145),(16,139)])
 z=low+(high-low)*t
 return front(x,z) or bvh.find_nearest(Vec((x,-3,z)))[0]
bib=[[panel((2*u-1)*(13.6+2.67*sin(pi*t)-1.85*t),t) for u in seq(48)] for t in seq(26)]
chest=emboss('Sternum • one continuous shell',bib,5,'body',.68,.21)
for v in chest.data.vertices:
 x,y,z=v.co
 # Shallow pressed break along the lower rib cage, continuous across the sternum.
 line=125.2+.12*abs(x)+.67*max(0,abs(x)-10)
 v.co.y+=.18*sm((line-z)/1.3)
thread([press(p,.85) for p in bib[0]],.19,3)
thread([press(p,.85) for p in bib[-1]],.18,3)
# Curved field jacket placket, yoke and zipper. The chest is one uninterrupted plate.
for j in [-1,1]:
 thread(run([(j*.48,102),(j*.48,118),(j*.48,120)],False,.22),.24,7)
thread(run([(0,102),(0,119)],False,.24),.13,3)
thread(run([(0,115),(0,117.2)],False,.57),.29,13)
thread(run([(-13,128),(-9,125.6),(0,125),(9,125.6),(13,128)],False,.91),.11,3)
thread(run([(-5,142.6),(-3.5,141.4),(3.5,141.4),(5,142.6)],False,.93),.16,4)
for s in [-1,1]:
 side='L' if s>0 else 'R'
 def trace(coords,r,k,h=.14,back=False):thread(run([(s*a,z) for a,z in coords],back,h),r,k)
 for j in [0,1]:
  trace([(10.9,122),(8,115),(7.3,104),(7.9,96),(11.6,89)],.245 if not j else .081,4 if not j else 2,.06+j*.205)
 # Side gussets and a welt with an exposed zip pull.
 for z in (106.2,108.5,110.8):
  trace([(8.9,z),(11.7,z+.4),(13.1,z+2.2)],.19,7,.26)
 trace([(3.3,111.6),(6.2,114),(7.5,117)],.32,4,.15)
 trace([(3.3,111.6),(6.2,114),(7.5,117)],.12,3,.44)
 trace([(6.3,114),(7.1,115.6)],.23,13,.54)
 trace([(4.6,122.2),(8.4,122.4),(11,123.7)],.42,4,1.01)
 trace([(4.8,122.2),(6.1,122.3)],.21,13,1.41)
 if s<0:
  for z in (132.5,133.6):
   trace([(4.2,z),(8.2,z+.23)],.26,3,.99)
  trace([(8.9,132.8),(10.3,132.9)],.27,13,.99)
 trace([(6.1,92),(10.2,97),(10,102)],.15,7,.11,True)
 trace([(9,143),(11.8,140),(13.55,136)],.075,3,.93)
 trace([(10,144),(10.7,143)],.14,2,.96)
 def limb(l,t,arm=False):
  if arm:
   p=Vec((s*l,6.6,144));d=Vec((0,-cos(t),sin(t)))
  else:
   p=Vec((s*8.9,3.5*sm((50-l)/30),l));d=Vec((s*sin(t),-cos(t),0))
  # Intersect outwards from the interior to avoid picking the other leg or torso.
  hit=bvh.ray_cast(p,d)[0]
  if hit is None:raise ValueError((side,l,t,arm,p))
  return hit
 def patch(name,k,fn,region='body',h=.61,offset=.13,nu=24,nv=16,wing=False):
  rows=[[limb(*fn(2*u-1,t),region!='body') for u in seq(nu)] for t in seq(nv)]
  emboss(side+name,rows,k,region,h,offset,wing=wing)
  return rows
 # Compact overlapping panels with open flex zones and sewn cargo pockets.
 thigh=patch(' • hip guard',8,lambda u,t:(63+2*abs(u)+t*(21-3.6*abs(u)**4),1.51+.13*t+1.09*u))
 knee=patch(' • reinforced knee',8,lambda u,t:(47.5+2.15*abs(u)**3+t*(11.7-3.6*abs(u)**3),u*(.74+.16*sin(pi*t))),h=.7)
 calf=patch(' • gaiter',8,lambda u,t:(16.8+2.4*abs(u)+t*(25+1.6*abs(u)),.22+u*(1.34+.2*sin(pi*t))),nv=23)
 pouch=patch(' • sample pocket',7,lambda u,t:(65.6+1.16*abs(u)**5+t*(15-2*abs(u)**5),.83+.62*u),h=.83,offset=.91,nu=14,nv=12)
 flap=patch(' • snap flap',9,lambda u,t:(75.5+1.4*abs(u)+t*(5.4-1.4*abs(u)),.83+.63*u),h=.45,offset=1.8,nu=14,nv=5)
 for line in [pouch[0],[q[0] for q in pouch],[q[-1] for q in pouch]]:
  thread([press(p,1.7) for p in line],.14,4)
 thread([press(p,2.21) for p in flap[0]],.12,3)
 thread([press(limb(z,.79),2.43) for z in (75.7,78.8)],.65,4)
 thread([press(limb(77,a),3.02) for a in (.74,.84)],.27,13)
 for a in (-.37,-.32):
  thread([press(limb(z,a+.23*(z-60)/25),.17) for z in range(60,84)],.105,7)
 for z in (44.2,59.7):
  patch(' • suspension strap',7,lambda u,t:(z+2.3*t+.5*u,pi*.997*u),h=.42,nu=30,nv=3)
 for r in [thigh,calf,knee]:
  for line in [r[0],r[-1],[a[0] for a in r],[a[-1] for a in r]]:thread([press(p,.69) for p in line],.138,3)
 for t1,t2 in ((-.57,-.31),(.51,.92)):
  thread([press(limb(z,t1+(t2-t1)*(z-16)/24),.75) for z in range(16,42)],.093,3)
 for a1,a2 in ((1.67,1.92),(1.84,2.08)):
  thread([press(limb(64+15*t,a1+(a2-a1)*t+.065*sin(pi*t)),.76) for t in seq(22)],.098,3)
 for h in (49.2,56.6):
  thread([press(limb(h+.54*abs(2*t-1),.76*(t-.5)),.932) for t in seq(14)],.123,3)
 thread([press(limb(54+11*t,.77+.36*t,True),.76) for t in seq(16)],.106,3,side)
 thread([press(limb(55+8*t,2.42-.17*t,True),.76) for t in seq(16)],.088,3,side)
 for z in (40,60):
  thread([press(limb(z+.26*u,-.28+.52*u),.88) for u in seq(10)],.18,13)
 thread([press(limb(z,3.04-.19*g(z-34,7))) for z in range(15,48)],.15,7)
 patch(' • thigh webbing',7,lambda u,t:(72.4+2.4*t+1.5*u,-1.61+u*2.21),h=.42,nu=34,nv=3)
 cuff=patch(' • bracer',5,lambda u,t:(51.5+3*abs(u)+t*(19-3*abs(u)),1.28+1.91*u),side,nv=19)
 for path in (cuff[0],cuff[-1],[r[0] for r in cuff]):thread([press(p,.7) for p in path],.152,3,side)
 patch(' • olecranon',5,lambda u,t:(42+abs(u)+t*(9-1.8*abs(u)),pi+u*(.63+.26*sin(pi*t))),side,h=.47)
 for a,k,width,offset in [(32,7,2.3,.13),(66,7,2.38,.87),(71,3,1.2,.1),(72.6,5,2,.16)]:
  patch(' • tension band',k,lambda u,t:(a+t*width,pi*.999*u),side,.43,offset,32,3)
 if s<0:
  for angle in (1.3,1.62):
   thread([press(limb(x,angle,True),.98) for x in range(59,71)],.34,13,side)
   thread([press(limb(x,angle,True),1.03) for x in (59,60)],.52,13,side)
 cap=patch(' • deltoid',0,lambda u,t:(19.1+2.1*abs(u)+t*(10.8-4*abs(u)**3),1.49+u*1.89),side,.54)
 thread([press(p,.65) for p in cap[-1]],.135,3,side)
 patch(' • sleeve flash',5,lambda u,t:(35+3.4*t+u*.75,pi*.996*u),side,.4,.11,28,3)
 thread([press(limb(a,.24,True),.74) for a in (35.5,37.8)],.39,13,side)
 for z in (24,26.3):
  patch(' • gaiter stay',7,lambda u,t:(z+1.62*t+.7*u,pi*.997*u),h=.4,offset=.86,nu=28,nv=3)
 if s>0:
  thread([Vec((19.55,-3.4,144.6)),Vec((19.55,1.5,144.6))],2.16,3,'wing')
  thread([Vec((19.55,-3.68,144.6)),Vec((19.55,-3.35,144.6))],1.83,0,'wing')
  thread([Vec((19.55,-3.79,144.6)),Vec((19.55,-3.54,144.6))],1.02,11,'wing')
  rows=[[limb(17.4+8*u,.12+2.86*t,True) for u in seq(18)] for t in seq(22)]
  emboss('Left • swept vane',rows,0,side,.71,.83,wing=True)
 else:
  p=limb(20,1.78,True)
  thread([p,p+Vec((-3,.5,2.3))],.78,3,"wing")
  thread([p+Vec((-2.9,.5,2.3)),p+Vec((-9,1.6,7.92))],.285,0,"wing")

 # Instep and boot seams draw directly from the foot.
 for y in (-10,-7):
  path=[]
  for u in seq(14):
   p=bvh.ray_cast(Vec((8.9*s+(u-.5)*9,y,16)),Vec((0,0,-1)))[0]
   if p:path.append(press(p,.22))
  if len(path)>2:thread(path,.48,7)
 # Separate cap patterns cut from the actual foot, with raked top edges.
 for end in (-1,1):
  shoe=bpy.data.objects.new('Toe' if end<0 else 'Counter',skin.data.copy())
  S.collection.objects.link(shoe)
  bm=bmesh.new();bm.from_mesh(shoe.data)
  bmesh.ops.delete(bm,geom=[v for v in bm.verts if s*v.co.x<0 or v.co.z>12],context='VERTS')
  for p,n in [((0,-13.7 if end<0 else 6,4),(0,end,-.51)),((0,0,1.97),(0,0,1)),((0,0,6.16),(0,0,-1))]:
   bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),dist=.001,plane_co=p,plane_no=n,clear_inner=True)
  bm.to_mesh(shoe.data);bm.free()
  apply(shoe,'SHRINKWRAP',target=skin,wrap_mode='ABOVE_SURFACE',offset=.09)
  apply(shoe,'SOLIDIFY',thickness=.42,offset=1)
  apply(shoe,'BEVEL',width=.12,segments=2)
  keep(shoe,0)
 patch(' • ankle strap',7,lambda u,t:(11.+2.9*t+.72*sin(pi*u),pi*.998*u),h=.4,nu=28,nv=4)
 # Clavicle harness, narrow locking clasps and amber witness marks.
 for sign in (s,):
  path=run([(s*11.8,141.1),(s*11.2,144.8),(s*10.7,146.9)],False,1.02)
  path.extend([Vec((s*10.72,-3,149.8)),Vec((s*10.71,2,151.1)),Vec((s*10.7,9,149.7)),Vec((s*11.4,15,146.3))])
  for j in range(-2,3):thread([p+Vec((j*.58,0,0)) for p in path],.48,7)
  for z in (141.4,143.6):
   trace([(10,z),(13.6,z-.75)],.285,3,1.92)
  trace([(10.5,141.7),(13.2,141.15)],.19,2,2.17)
# Sculpt compression folds along flexion lines. Reduce their height beneath hard surfaces.
for v,n in zip(skin.data.vertices,[q.normal.copy() for q in skin.data.vertices]):
 x,y,z=v.co;a=abs(x);s=copysign(1,x)
 def ridge(t,w):return g(t,w)-.59*g(t-1.25*w,w*.83)
 d=0
 if a>17 and z>124:
  t=atan2(z-144,y-6.6)
  for j,c in enumerate((40.3,43.7,46.1,49.8,52.3)):
   d+=(.25+.6*sm((7-y)/6))*ridge(a-c-1.2*cos(t+j*.76)-.7*sin(2*t-j),.89)*g(a-46,6)
  d+=.28*sin((a-20)*1.87+1.46*t)*g(a-26,4)*sat((145-z)/5)
 elif z<89:
  t=atan2(s*x-9,y)
  for j,c in enumerate((46,49.8,52.3,55.6,59)):
   d+=(.13+.51*sm(y/4))*ridge(z-c-1.11*sin(t+j)-.55*cos(2*t-j),.91)
  d+=.39*ridge(z-62+sin(t)*1.4+.22*y,1.32)*sm(-y/5)
  d+=.34*ridge(z-81+.34*(a-7)+sin(t),1.24)*sm(-y/5)
  d+=.4*ridge(z-88-.36*(a-6),1.21)*sm(-y/6)
  d+=.26*ridge(z-85+.48*(a-4)+y*.15,1.2)*sm(-y/6)
 elif z<125:
  d+=.26*ridge(z-92+.61*a,1.2)*sm(-y/6)
  d+=.28*sin(1.68*z+.47*x+.54*cos(y*.6))*g(z-109,4)*sm((a-4)/7)
  d+=.18*ridge(z-113+.32*a,1.05)*sm(-y/6)
 elif z<146:
  d+=.37*sin(z*1.55-a*.76+y*.26)*g(z-131,5)*sm((a-12)/4)
 # Ease out the centre front of the trouser gusset, leave side tension folds.
 if 79<z<96 and y<0:
  d*=.1+.9*sm((a-1)/5)
  v.co.y+=(-9.95-v.co.y)*sm(-y/6)*sm((7-a)/5)*sm((z-79)/8)*sm((96-z)/4)*.87
 v.co+=n*d
skin.data.update()
keep(skin,1)
def blend(a,b,t):
 t=sm(t);return {a:1-t,b:t}
def weight(p,region='body'):
 x,y,z=p;a=abs(x);suffix='_l' if x>0 else '_r'
 if region=='wing':return {'clavicle_l' if x>0 else 'clavicle_r':1}
 if region!='body' or z>123 and a>12 and z>140-1.4*(a-12):
  b,c,e,h=[n+suffix for n in ('clavicle','upperarm','lowerarm','hand')]
  if a<18:return blend('spine_03',b,(a-12)/6)
  if a<39:return blend(b,c,(a-18)/9)
  if a<60:return blend(c,e,(a-40.5)/12)
  return blend(e,h,(a-70)/7)
 if z<98:
  b,c,e,h=[n+suffix for n in ('thigh','calf','foot','ball')]
  if z<8:return blend(e,h,(-y-8)/8)
  if z<38:return blend(e,c,(z-8)/9)
  if z<65:return blend(c,b,(z-46)/14)
  return blend(b,'pelvis',max((z-83)/15,sm((6-a)/6)*sm((z-77)/10)))
 if z<111:return blend('pelvis','spine_01',(z-98)/13)
 if z<124:return blend('spine_01','spine_02',(z-111)/13)
 if z>145:return blend('spine_03','neck_01',(z-145)/6)
 return blend('spine_02','spine_03',(z-124)/10)
vertices=[];weights=[];faces=[];uvs=[];slots=[];sleeve=set()
def add(p,w):
 vertices.append(tuple(p*.01));weights.append(w)
 return len(vertices)-1
def face(ids,k,uv,arms=False,smooth=True):
 if arms:sleeve.update(ids)
 faces.append(ids);slots.append((max(0,-k),smooth))
 if k>=0 and k!=100:uv=[((k%4+.05+.9*u)/4,1-(k//4+.95-.9*v)/4) for u,v in uv]
 uvs.append(uv)
# Refit the existing equipment, without copying the old undersuit or any limb armour.
mesh=old.data
adj=[set() for v in mesh.vertices]
for e in mesh.edges:
 i,j=e.vertices;adj[i].add(j);adj[j].add(i)
used=set();mapping={}
for v in mesh.vertices:
 if v.index in used:continue
 ids=[v.index];used.add(v.index)
 for i in ids:
  for j in adj[i]:
   if j not in used:ids.append(j);used.add(j)
 pts=[mesh.vertices[i].co*100 for i in ids]
 lo,hi=np.min(pts,axis=0),np.max(pts,axis=0)
 x,y,z=(lo+hi)/2;a=abs(x)
 glove=min(abs(lo[0]),abs(hi[0]))>73.4 and z>130
 helm=lo[2]>150.75 and a<17
 neck=145<z<155 and a<.1 and hi[0]<11 and hi[1]<11 and lo[1]>-11
 pack=lo[1]>7 and hi[1]>18 and z>105
 waist=97<lo[2] and 104.6>hi[2] and 98<z<104
 sole=hi[2]<5.2
 if not any([glove,helm,neck,pack,waist,sole]):continue
 for i,p in zip(ids,pts):
  if helm:
   p.y-=1.17+.045*(p.z-164)
   if p.y>2:p.y=2+.85*(p.y-2)
   p.x*=.92+.045*sm((p.z-155)/6)
   p.z=153+(p.z-153)*.951
  elif neck:p.x*=.83;p.y*=.82
  elif waist:p.y*=1.045
  elif sole:
   center=copysign(8.9,x)
   p.x=center+(p.x-center)*(.91-.22*sm((p.y+8)/13))
   p.y=-5+(p.y+5)*.936;p.z*=.48
  elif glove:
   p.z=144+(p.z-144)*.94
  elif pack and hi[2]<111.5 and lo[2]<106.2:
   p.z+=.57*sm((110-p.z)/3)
  mapping[i]=add(p,{old.vertex_groups[l.group].name:l.weight for l in mesh.vertices[i].groups})
for f in mesh.polygons:
 if f.vertices[0] not in mapping:continue
 face([mapping[i] for i in f.vertices],(-f.material_index or 100),[tuple(mesh.uv_layers.active.data[j].uv) for j in f.loop_indices],abs(f.center.x)>.735,f.use_smooth)
# Magnetic patch docks. Project both keyed UV islands on the chest and shoulder.
for j in range(2):
 def stamp(u,t,h):
  if j:return Vec((-20.4-5.22*(u-.5),-3.5-h,144.15+5.22*(t-.5)))
  p=front(7.1+5.5*(u-.5),135.1+5.5*(t-.5))
  
  return press(p,h+.99)
 region='wing' if j else 'body'
 outline=[(.5+.75*cos((i+.5)*pi/4),.5+.75*sin((i+.5)*pi/4)) for i in range(8)]
 if j:thread([Vec((-20.4,-3.58,144.15)),Vec((-20.4,1,144.15))],3.38,3,'wing')
 rim=[stamp(x,y,.16) for x,y in outline]
 if j:thread(rim+[rim[0]],.135,3,region)
 for back in [True,False]:
  grid=[]
  for t in seq(8):
   row=[]
   for u in seq(8):
    k=(1.26 if j else 1.13) if back else 1
    fac=min(1,.88/(abs(u-.5)+abs(t-.5)+.001)) if back else 1
    p=stamp(.5+(-1 if j else 1)*fac*k*(u-.5),.5+fac*k*(t-.5),.15 if back else .25)
    row.append(add(p,weight(p,region)))
   grid.append(row)
  for y in range(8):
   for x in range(8):
    ix=[(x,y),(x+1,y),(x+1,y+1),(x,y+1)]
    face([grid[b][a] for a,b in ix],4 if back else -4,[(.02+.46*j+.44*a/8,.02+.96*b/8) for a,b in ix],bool(j))
for o,k,region in parts:
 d=o.data;off=len(vertices)
 for v in d.vertices:add(v.co,{'clavicle_l':1} if 'swept' in o.name else weight(v.co,region))
 for f in d.polygons:
  x,y,z=f.center;a=abs(x);tile=k
  if o==skin:
   if z>154 or a>76 and z>120:continue
   if z<12:tile=6 if z>2.1 else 4
   elif z<16:tile=7
   elif 62<z<94 or 102<z<120 or 29<a<40 and z>127:tile=9
  # Object-space texel density, seams at projection changes, generous atlas gutter.
  axis=max(range(3),key=lambda i:abs(f.normal[i]))
  i,l=[(1,2),(0,2),(0,1)][axis]
  b,c=floor(f.center[i]/32),floor(f.center[l]/32)
  face([off+t for t in f.vertices],tile,[(.12+.76*(d.vertices[t].co[i]/32-b),.12+.76*(d.vertices[t].co[l]/32-c)) for t in f.vertices],region!='body' or o==skin and a>18.5 and z>122)
 o.hide_render=True;o.hide_set(True)
old.name='R8 • comparison'
def finish(name,arms=False):
 fl=[i for i,f in enumerate(faces) if not arms or all(k in sleeve for k in f)]
 vs=sorted(set(k for i in fl for k in faces[i]))
 lookup={k:j for j,k in enumerate(vs)}
 ob=make(name,[vertices[k] for k in vs],[[lookup[k] for k in faces[i]] for i in fl])
 ob.parent=arm;ob.modifiers.new('UAL1','ARMATURE').object=arm
 groups={b.name:ob.vertex_groups.new(name=b.name) for b in arm.data.bones}
 for i,j in lookup.items():
  for b,w in weights[i].items():
   if w>1e-5:groups[b].add([j],w,'REPLACE')
 for m in mats:ob.data.materials.append(m)
 uv=ob.data.uv_layers.new(name='UVMap')
 for f,i in zip(ob.data.polygons,fl):
  f.material_index,f.use_smooth=slots[i]
  for j,p in zip(f.loop_indices,uvs[i]):uv.data[j].uv=p
 ob.data.update()
 print('Ready',name,len(vs),sum(len(f.vertices)-2 for f in ob.data.polygons),flush=True)
 return ob
full=finish(hero);arms=finish(fp,True)
arms.hide_render=True;arms.hide_set(True)
old.hide_render=True;old.hide_set(True)

# Binary compatibility with the production UAL1 skin, independent of exporter joint order.
def read_glb(path):
 raw=path.read_bytes();size=struct.unpack_from('<I',raw,12)[0]
 return json.loads(raw[20:20+size]),bytearray(raw[28+size:])
def block(j,idx,stride):
 acc=j['accessors'][idx];view=j['bufferViews'][acc['bufferView']]
 start=view.get('byteOffset',0)+acc.get('byteOffset',0)
 assert view.get('byteStride',stride)==stride
 return slice(start,start+stride*acc['count'])
def export(ob):
 ob.hide_set(False);active(ob);arm.select_set(True)
 path=V/(ob.name+'.glb')
 bpy.ops.export_scene.gltf(filepath=str(path),use_selection=True,export_animations=False,export_materials='PLACEHOLDER',export_yup=True,export_skins=True,export_extras=False)
 ref,original=read_glb(R8/path.name)
 scene,buf=read_glb(path)
 def bones(j):return [j['nodes'][n]['name'] for n in j['skins'][0]['joints']]
 desired,found=bones(ref),bones(scene)
 assert len(desired)==65 and sorted(desired)==sorted(found)
 mapping=bytes([desired.index(k) for k in found]+list(range(65,256)))
 prim=scene['meshes'][0]['primitives']
 for idx in set(p['attributes']['JOINTS_0'] for p in prim):
  assert scene['accessors'][idx]['componentType']==5121
  span=block(scene,idx,4)
  buf[span]=buf[span].translate(mapping);assert max(buf[span])<65
 for idx in set(p['attributes']['WEIGHTS_0'] for p in prim):
  ar=np.frombuffer(buf[block(scene,idx,16)],dtype='<f4').reshape(-1,4)
  assert np.allclose(ar.sum(axis=1),1,atol=.0001)
 skin=scene['skins'][0]
 scene['nodes']=ref['nodes'];scene['scenes']=ref['scenes'];skin['joints']=ref['skins'][0]['joints']
 mat=original[block(ref,ref['skins'][0]['inverseBindMatrices'],64)]
 assert hashlib.sha256(mat).hexdigest()=='d493a7a9ff6c3dee5134c3578c90e8fe4feb2c3d09f56526b42fbf8ff01348d9'
 buf[block(scene,skin['inverseBindMatrices'],64)]=mat
 scene['materials']=ref['materials']
 for p,i in zip(prim,sorted(set(f.material_index for f in ob.data.polygons)),strict=True):p['material']=i
 js=json.dumps(scene,separators=(',',':')).encode()
 js+=b' '*(-len(js)%4)
 path.write_bytes(struct.pack('<4sIII4s',b'glTF',2,len(js)+len(buf)+28,len(js),b'JSON')+js+struct.pack('<I4s',len(buf),b'BIN\0')+buf)
 print(ob.name,len(mat),[p['material'] for p in prim])

old.data.materials[0]=mats[0].copy()
colors=[n for n in mats[0].node_tree.nodes if n.type=='MIX_RGB']
for i,rgb in [(1,(164,173,182)),(2,(126,138,149))]:
 colors[i].inputs[2].default_value=tuple((c/255)**2.2 for c in rgb)+(1,)
for m in [mats[0],mats[4]]:
 for node in m.node_tree.nodes:
  if node.type=='TEX_IMAGE':
   f=V/'Textures'/Path(node.image.filepath).name
   if f.exists():
    im=node.image.copy();im.filepath=str(f);node.image=im;im.reload()
if sys.argv[-1]=='deliver':
 for o,k,r in parts:o.scale=(.01,)*3
 active(full)
 bpy.ops.wm.save_as_mainfile(filepath=str(V/(hero+'.blend')),relative_remap=False)
 export(full);export(arms)
else:
 S.render.engine='CYCLES';S.cycles.samples=3;S.cycles.use_denoising=True;S.cycles.max_bounces=2
 S.render.resolution_percentage=100
 S.world=bpy.data.worlds.new('Softbox');S.world.color=(.53,.52,.49)
 S.view_settings.view_transform='AgX'
 def aim(o,p,t):
  o.location=p;o.rotation_euler=(Vec(t)-Vec(p)).to_track_quat('-Z','Y').to_euler()
 for loc,pwr,size in [((-2,-3,3.65),230,2.6),((2.5,-1,1.8),80,1.5),((1,2,3),245,1.7),((-2,2,.8),58,1.4)]:
  bpy.ops.object.light_add(type='AREA');a=bpy.context.object;aim(a,loc,(0,0,1.25));a.data.energy=pwr;a.data.shape='RECTANGLE';a.data.size=size;a.data.size_y=.46*size
 bpy.ops.object.camera_add();cam=S.camera=bpy.context.object;cam.data.type='ORTHO'
 def rotate(name,axis,angle):
  b=arm.pose.bones[name];m=b.bone.matrix_local.to_quaternion()
  b.rotation_mode='QUATERNION';b.rotation_quaternion=m.inverted()@Quaternion(axis,radians(angle))@m
 for s,suf in [(1,'_l'),(-1,'_r')]:
  rotate('upperarm'+suf,(0,1,0),s*77)
  rotate('lowerarm'+suf,(0,0,1),-s*9)
  rotate('thigh'+suf,(0,1,0),-s*2.8)
  for f in ('index','middle','pinky','ring'):
   for j in (1,2,3):rotate(f+'_0'+str(j)+suf,(0,1,0),s*15)
 old.hide_set(False);bpy.context.view_layer.update()
 pair=[]
 for ob in [old,full]:
  data=bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
  o=bpy.data.objects.new('Fitting',data);S.collection.objects.link(o);pair.append(o)
 full.hide_render=True
 # Release the export arrays before allocating the Cycles denoiser.
 del parts,vertices,weights,faces,uvs,slots,sleeve,adj,mapping,used,bvh
 import gc
 gc.collect()
 for name,yaw,z,width,w,h in [('front',0,.89,2.04,1200,1140),('side',-90,.89,2.05,1100,1050),('back',180,.89,2.04,1200,1140),('sternum',-12,1.383,1.56,1680,800),('legs',-72,.49,1.22,1200,1020)]:
  if sys.argv[-1]=='quick' and name not in ['front','side']:continue
  for i,o in enumerate(pair):o.location.x=(i-.5)*width*.5;o.rotation_euler.z=radians(yaw)
  aim(cam,(0,-5,z),(0,0,z))
  cam.data.ortho_scale=width;S.render.resolution_x,S.render.resolution_y=w,h
  S.render.filepath=str(preview/(name+'.png'))
  bpy.ops.render.render(write_still=True)
