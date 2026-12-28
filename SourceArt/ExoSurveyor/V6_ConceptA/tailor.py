"""Build V6 in Blender from the untouched UAL1 bind scene. Dimensions in cm."""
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
 w=w(Vector(p)) if callable(w) else w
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
# Section curves in the UAL1 bind frame. In this frame +X is anatomical left.
def shell(outline,y,k,w,depth=.85,back=False):
 # convex beveled perimeter with a planar or gently crowned face
 sign=1 if back else -1
 cx=sum(p[0] for p in outline)/len(outline);cz=sum(p[1] for p in outline)/len(outline)
 order=sum(x*z2-x2*z for (x,z),(x2,z2) in zip(outline,outline[1:]+outline[:1]))
 if (order>0)==back:outline=outline[::-1]
 rows=[]
 for inset,shift in [(.85,-depth),(1,-depth*.55),(.985,-depth*.27),(.89,0)]:
  row=[]
  for a,b in outline:
   x=cx+(a-cx)*inset;z=cz+(b-cz)*inset
   row.append(add((x,(y(x,z) if callable(y) else y)+sign*shift,z),w))
  rows.append(row)
 grid(rows,k)
 for row in (rows[0][::-1],rows[-1]):
  face(row,k,[(.5+.45*cos(tau*i/len(row)),.5+.45*sin(tau*i/len(row))) for i in range(len(row))])
def badge(x,y,z,sz,w,index):
 # Independent UV ranges select the shoulder and chest stamps on the same atlas.
 pad((x,y+.24,z),(sz*.88,sz*.88,.66),4,w,.5,12)
 face([add((x+(i-.5)*sz,y-.157,z+(j-.5)*sz),w) for i,j in [(0,0),(1,0),(1,1),(0,1)]],-4,[(.02+.46*index,.02),(.46+.46*index,.02),(.46+.46*index,.98),(.02+.46*index,.98)])
loft((0,0,0),[(84,9,7,0,2),(88,15,10,0,2),(94,17.3,11.8,0,2),(101,16,11),(108,14.8,10.7),(114,15.6,11.2),(122,16.6,11.35),(133,19,12),(140,19.7,11),(145,18,10),(148,11,9)],1,body,36,.87)
shell([(-9,125),(-5,113),(5,113),(9,125)],-11.36,10,body,1.9)
for s in (-1,1):
 for k,r,delta in [(4,.38,0),(2,.105,.31)]:
  pipe([(s*12,-6.8-delta,88),(s*8,-9.7-delta,97),(s*7.6,-10.3-delta,107),(s*8.8,-10.5-delta,117),(s*12,-9.5-delta,124)],r,k,body)
for z,a,b,h,k in [(99,16.8,12.4,.55,4),(101.45,17.1,12.65,5,12),(103.9,16.7,12.25,.55,4)]:
 pad((0,.44,z),(2*a,2*b,h),k,body,.85,32,'z')
for s in [-1,1]:
 for x,y in [(3.15,-12.25),(11.8,-9.05),(16.6,-2.4),(6.8,12.4)]:
  pad((s*x,y,101.5),(2.14,5.65,1.9),3,body)
  pad((s*x,y-1,101.5),(1.08,3.92,.56),7,body)
 pad((s*15.8,3.8,101),(7,5.8,3.3),7,body,.43,12,'x')
 pad((s*17.34,3.8,101.2),(6.1,3.3,1.1),12,body,.46,8,'x')
pad((0,-12.46,101.5),(5.8,4.6,1.86),3,body)
pad((0,-13.42,101.5),(3.65,3.6,.66),11,body,.64)
pad((0,-13.79,101.5),(2.72,2.44,.3),3,body,.68)
loft((0,0,0),[(119,12,9.8),(121,15,11),(128,17.7,12.7),(136,19,13.35),(142,18,12),(147,13,9)],4,body,32,.88)
for s in [-1,1]:
 def front(x,z):return -14.6+.027*max(0,abs(x)-9)**2+.04*max(0,z-138)**2
 def mirror(outline):return [(s*x,z) for x,z in outline]
 shell(mirror([(1.1,133),(.4,141),(3,142),(6,145),(13.5,144),(17.8,140),(18.4,133),(16.3,130),(12,127.8),(3,128.9),(1,131)]),front,5,ch,3.8)
 shell(mirror([(.15,126.6),(2.6,128),(13,126.9),(16.3,128.5),(16,122),(12,119),(8.3,122),(5,123),(.15,123)]),lambda x,z:-13.5+.018*x*x,5,body,2.85)
 pipe([(s*12,10,138),(s*12,6,146.7),(s*12,1,148.6),(s*12,-6,147.4),(s*12,-10.4,144)],1.82,7,ch,12)
 for x,y,z in [(12,-11.3,143.8),(13.5,-10.42,122.65)]:
  pad((s*x,y,z),(5.1,4.06,2.8),3,body)
  pad((s*x,y-1.34,z),(3.85,2.65,.75),7,body)
  pad((s*x,y-1.75,z),(3.3,.84,.46),2,body)
badge(7.8,-14.88,136,6.3,ch,0)
for z,a,b,h,k in [(147,10.1,9.78,2.6,4),(149,9.2,9.24,2.35,3),(150.65,8.3,8.4,2.5,4),(152.5,8.8,8.87,1.46,3),(154,8.75,8.7,2,4)]:
 pad((0,0,z),(2*a,2*b,h),k,'neck_01' if z>149 else ch,.95,24,'z')
# Forward-raked helmet and tapered dark titanium lens
loft((0,0,0),[(151.9,5,6,0,-4.1),(153,7,8.8,0,-3.2),(155,8.8,10.5,0,-1.7),(159,10.4,11.75),(164,11,12.65),(169,11,12.67),(172,10.55,12.2),(175.2,9.1,10.8),(177.3,7.2,8.5),(178.5,4.7,5.6),(178.95,1.8,2.5)],0,hd,40,.86)
for k,span,lo,hi,depth in [(3,1.375,153,169.6,0),(4,1.32,153.55,169.24,.27),(-2,1.26,154.1,168.81,.5)]:
 rows=[]
 for j in range(14 if k==-2 else 6):
  v=j/(13 if k==-2 else 5);row=[]
  for i in range(33):
   u=i/16-1;t=u*span
   z=lo+(hi-lo)*v+abs(u)**2.4*(6.8-7.72*v)
   x=(11.2+depth)*sin(t)*(.69+.31*sin(v*pi*.65)+.13*abs(u)**3)
   y=-(14.05+depth+1.37*sin(pi*v))*cos(t)-1.95*(1-v)
   row.append(add((x,y,z),hd))
  rows.append(row)
 grid(rows,k,False)
pipe([(11.25*sin(i*.08),-14.23*cos(i*.08),169.26-.8*(i/16)**4) for i in range(-16,17)],.64,0,hd,10)
pad((0,-15.74,154.45),(4.6,4.15,2.12),3,hd,.46,12)
for j in range(3):pad((0,-16.85,153.63+j*.76),(3.25,.32,.22),4,hd)
shell([(-3.55,174.3),(-4.1,169.6),(4.1,169.6),(3.55,174.3)],lambda x,z:-14.35+.29*(z-169.6)+x*x*.039,0,hd,2.7)
for s in (-1,1):
 pad((s*3.12,-13.44,171.91),(.3,1.39,.41),3,hd)
 pipe([(s*2,-15.32,153.76),(s*5.9,-12.6,155.8),(s*9.6,-8,158.7),(s*10.8,-3.8,161.5),(s*10.8,4,163.6)],.95,0,hd,10)
 pipe([(s*4.2,-12.72,169.6),(s*5.1,-10,174.8),(s*5.2,-6.2,177.35),(s*5.1,0,178.02),(s*4.5,7.8,176.95)],.135,3,hd,6)
 pad((s*10.41,.67,164.7),(12.8,9,2.23),3,hd,.82,20,'x')
 pad((s*11.18,.84,165.3),(12.86,8.35,2.24),0,hd,.81,20,'x')
for y in [-2,3]:pad((-12.34,y,165.1),(.73,.73,.22),14,hd,1,10,'x')
pad((12.57,-1.6,166.2),(4.9,5.3,3),3,hd,.83,16,'x')
pad((14.08,-1.6,166.2),(3.7,3.7,.56),11,hd,1,16,'x')
pipe([(13.6,-1.9,166.2),(14.65,-3.7,166.2),(14.65,-6.1,166.2)],1.02,3,hd)
pad((14.6,-7.25,166.3),(5,9.36,4.5),0,hd,.46,16)
for z in (164.16,168.46):
 for y,d,r,k in [(-9.58,.85,4,3),(-10.04,.5,3.41,11),(-10.37,.43,2.83,4),(-10.59,.32,2.28,-2)]:
  pad((14.6,y,z),(r,r,d),k,hd,1,18)
 pad((14.2,-10.79,z+.45),(.45,.45,.14),11,hd,1,8)
for z,a in [(155.3,11),(157.4,13),(159.3,14)]:pad((0,11.14,z),(a,1.5,2.2),4,hd)
# Faceted heat shield folds around two flush segmented diffusers
loft((0,15.5,0),[(108,9,3),(111,13,6),(115,15.5,7),(139,16.5,7.6),(145,15,6.5),(149,11.4,4.6)],4,ch,28,.56)
pack=[(-9,108),(-13,111),(-15,117),(-15.7,141),(-14.8,145),(-10,148.5),(-6,149),(6,149),(10,148.5),(14.8,145),(15.7,141),(15,117),(13,111),(9,108)]
shell(pack,24.4,0,ch,9,True)
shell([(-7,108),(-3.6,118),(3.6,118),(7,108)],25.14,4,ch,2.4,True)
pad((0,25.14,115.39),(5.89,2.25,1.1),3,ch)
for j in range(2):pad((0,25.68,115+j*.71),(4.66,.39,.37),4,ch)
shell([(-8,148.65),(-5,144.2),(5,144.2),(8,148.65)],24.73,3,ch,3.4,True)
shell([(-5.3,144.5),(-2.4,138),(2.4,138),(5.3,144.5)],24.84,0,ch,1.4,True)
for s in [-1,1]:
 # +X in the bind scene is on the viewer's left from behind
 pipe([(s*3.62,24.64,121.5),(s*4.05,24.65,123.76)],.18,3,ch,6)
 pad((s*12.12,23.4,144.2),(2.29,1.6,1.77),3,ch)
 pad((s*12.12,24.28,144.2),(1.28,.69,.4),11,ch)
 profile=[(118,8.45,.08),(121.5,8.7,2.29),(125,9.18,2.27),(128.5,9.76,2.17),(132,10.27,1.99),(135.5,10.76,1.74),(137.5,11,1.4),(139,11.02,.08)]
 for k,offset,y in [(3,1.1,24.81),(4,.64,25.12)]:
  shell([(s*(x-r-offset),z+(-offset if z==118 else offset if z==139 else 0)) for z,x,r in profile]+[(s*(x+r+offset),z+(-offset if z==118 else offset if z==139 else 0)) for z,x,r in profile[::-1]],y,k,ch,2.2,True)
 for i in range(6):
  rows=[]
  for j in range(3 if i<5 else 5):
   t=(j/(2 if i<5 else 4))*.934+.033
   f=max(0,(t-.57)/.43) if i==5 and t>.57 else t/.57 if i==5 else t
   b=i+int(i==5 and t>.57)
   z,x,r=[a*(1-f)+b*f for a,b in zip(profile[b],profile[b+1])]
   rows.append([add((s*(x+r*d),25.23+.16*(1-d*d),z),ch) for d in [1,.5,0,-.5,-1]])
  for a,b in zip(rows,rows[1:]):
   for j in range(4):
    ids=[a[j],a[j+1],b[j+1],b[j]]
    u0=.25 if s==1 else .75
    face(ids if s==1 else ids[::-1],-1,[(u0+.03*dx,(i+.5+dy*.15)/6) for dx,dy in [(0,-1),(1,-1),(1,1),(0,1)]])
 shell([(s*x,z) for x,z in [(8,112.4),(10,115),(13.3,112),(11,109)]],24.9,3,ch,3.3,True)
 pipe([(s*9,24,112),(s*8.5,25,110.4),(s*11.6,25,108),(s*12.8,24,110.7)],.52,11,ch,8)
# Closed carabiner links to tablet hinge
pipe([(-10,24.95,110),(-11.5,25.7,111.1),(-12.8,25.9,110),(-12.8,26,106.55),(-11.25,26,105.91),(-10,25.68,106.84),(-10,24.95,110)],.39,3,ch,10)
pad((-10,25.48,108.2),(1,2.32,1),11,ch,.72,8)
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
  return Vector((x+(p.x-x)*(.69 if p.z<45 else .85)+.13*cos(3*t+j),p.y*(.75 if p.z<45 else .89)+.14*sin(4*t-j),p.z+.51*sin(t*2+j*.54)))
 loft((x,0,0),[(8,5.4,6.3,0,3),(17,6.3,6.5,0,3),(24,6.3,7,0,2),(28,7,7.3,0,2),(31,6.85,7.5,0,2),(34,7.8,8,0,2),(40,7.9,8.9,0,2),(45,7.35,7.8,0,1),(49,6.65,7.3),(54,6.4,6.85),(59,6.7,7.7),(63,7.84,8.7),(68,8.55,9.55),(72,8.28,9.6),(77,8.8,10.2),(83,9,10.55),(89,9.2,10.4),(94,8,9.8),(98,6,7)],1,leg,20,.94,warp=wrinkle)
 loft((x,0,0),folds(46,60,6.48,7.18,6),10,leg,20,caps=False)
 pad((x,-6.44,53.5),(11.78,16.73,5.05),4,leg,.73,16)
 loft((x,-8,53.5),[(-1.4,5.6,7.6),(.6,5.33,7.13),(1.8,4.61,6.44),(2.57,3.44,5.38)],8,leg,20,.67,'f')
 pad((x,-10.54,49.3),(4.25,2.4,.78),6,leg)
 pipe([(x-2.3,-10.63,58),(x-1.45,-10.68,57.33),(x+1.45,-10.68,57.33),(x+2.3,-10.63,58)],.127,3,leg,6)
 pad((x,0,71),(15.28,18.21,3.24),7,leg,.96,24,'z')
 def guard(profile,theta,h):
  rows=[]
  for j,(z,a,b,y) in enumerate(profile):
   row=[]
   for i in range(21):
    t=i/20
    ang=theta[0]+t*(theta[1]-theta[0])
    lift=h*(1-t)**2*pow(j/(len(profile)-1),1.25) - (2.4*sin(t*pi) if j==0 else 0)
    row.append(add((x+s*(a+.14*sin(4*ang))*cos(ang),y+b*sin(ang),z+lift),leg))
   rows.append(row)
  grid(rows,8,False,s<0)
  for line in [rows[0],rows[-1],[r[0] for r in rows],[r[-1] for r in rows]]:
   pipe([Vector(verts[i])*100 for i in line],.27,3,leg,6)
 guard([(59,6.77,7.79,0),(62,7.39,8,0),(67,7.86,9,0),(74,8.32,10.1,0),(83,8.45,10.4,0),(90,8.69,10.52,0)],(-1.82,1.21),-10)
 guard([(14,5.1,6.3,2.5),(17,5.2,6.6,2.6),(23,5.4,6.97,2.28),(31,6.45,7.94,2),(37,7.24,8.53,2),(42,7.37,8.44,2),(47,6.56,7.74,1.57)],(-3.43,1.03),-.8)
 pipe([(x+s*5.82,-3.41,41),(x+s*4.27,-4.14,36),(x+s*3.9,-3.69,30),(x+s*3.4,-2.61,18)],.195,3,leg,6)
 pad((x,-6.55,43.17),(4.87,.47,.56),2,leg)
 pad((x+s*6.59,2,13.41),(5.61,5.61,1.92),3,foot,1,16,'x')
 loft((x,0,0),[(3,7.2,15.5,0,-5.1),(5,6.88,16,0,-5.3),(8,6.8,15.65,0,-5.24),(10,6.74,14.97,0,-4.8),(11.6,6.92,11,0,-1),(15,6.8,8,0,2.7),(18,6.6,7.42,0,3)],6,boot,24,.68)
 pad((x,-5,3.2),(14.35,33.15,3.85),4,boot,.53,20,'z')
 for j in range(8):
  pad((x,-19+j*4,1.1),(12.6 if j in (0,7) else 14.2,2.72,2.2),6,boot,.45,8,'z')
 loft((x,-15,0),[(4.5,7.51,7.15),(6,7.55,7.4),(8.2,7.31,7.11),(9.8,6.51,6.54)],8,boot,16,.62)
 for z,y in [(11.51,-9.07),(13.33,-5.42)]:pad((x,y,z),(13.6,3.2,2.43),7,boot,.53,12,'z')
 # Arm/hand surfaces use the same rings and interpolation for both meshes.
 start=len(verts)
 def sleeve(p):
  a=abs(p.x)
  if a<28:return blend(clav,upper,(a-12)/14)
  if a<60:return blend(upper,lower,(a-40.6)/12)
  return blend(lower,hand,(a-70.5)/7.4)
 def tube(profile,k,w=sleeve,n=14,e=1,wr=False):
  def bend(p,t,j):return Vector((p.x+.37*sin(t*2+j),6.6+(p.y-6.6)*.84+.17*cos(t*3+j),144+(p.z-144)*.84+.17*sin(t*4-j)))
  loft((0,6.6,144),[(s*a,*b) for a,*b in profile[::s]],k,w,n,e,'x',bend if wr else None)
 tube([(12,7,6),(16,9.6,8),(21,9.8,9),(26,8.6,8.6),(30,8,8.3),(34,7.6,7.4),(37,7.25,7.6),(41,6.35,6.5),(46,5.56,5.83),(51,5.89,5.5),(55,6.84,6.97),(60,6.15,6.45),(64,5.35,5.82),(69,5.09,5.08),(74,4.7,4.5),(77,4,3.25)],1,n=20,wr=True)
 # Layered shoulder caps, clavicular wing and right telemetry stub
 tube([(14,5.8,5.67),(17,8.73,7.2),(20,9.3,8.28),(23,9.24,8.31),(26,8.46,7.75),(29.4,7.12,7.02)],0,n=24)
 if s==1:
  loft((0,5.3,150.4),[(14,4,1.3,0,-1.45),(16,8,3.4),(18,10.84,4.22),(21,11.24,4.14),(24,10.83,3.78,0,.3),(27,9.4,3.16,0,.5),(30,7.33,2.37,0,.68),(33,5.1,1.61,0,.77),(36.41,2.5,.79,0,.76),(37.46,.69,.27,0,.62)],0,clav,24,.82,'x')
  pipe([(17,6.6,144),(17,6.6,149)],2.7,3,clav,10)
  for y,r,k in [(-5.64,4.54,3),(-6.05,3.7,0)]:pad((20.4,y,149.64),(r,r,.75),k,clav,1,18)
 else:
  pad((-20,-1.31,145.57),(6.39,6.39,4.38),3,clav,1,16)
  badge(-20,-3.86,145.57,5.6,clav,1)
  pipe([(-17.5,6.6,144),(-19.4,7.4,149),(-20,8,151),(-22.7,8,153.42),(-24.4,8,154.66)],.96,3,clav,10)
  pad((-19.84,7.97,150.42),(3.18,3.18,2.7),3,clav,.83,10,'z')
  pipe([(-24,8,154.48),(-26.1,8,155.51),(-31.4,8,161.39)],.49,11,clav,8)
  pipe([(-26.48,8,155.9),(-30.96,8,160.9)],.53,0,clav,8)
 tube(folds(40,52.5,6.2,6.2,6),10,n=18)
 pad((s*46.5,11.25,144),(12.51,8.84,4.54),4,sleeve,.74,12)
 pad((s*46.5,13.22,144),(10.8,7.55,2.77),5,sleeve,.71,12)
 for a,r,h,k in [(33,7.23,2.33,7),(67,5.78,2.45,7),(71,4.86,1.19,3),(73,4.98,2.14,5),(74.7,4.88,.95,4)]:
  pad((s*a,6.6,144),(r*2,r*2,h),k,sleeve,.96,16,'x')
 tube([(50.3,4.75,4.62),(52.2,5.6,6.1),(55.65,6.15,6.69),(59,5.93,6.49),(63,5.28,5.87),(68,4.89,5.35),(71,4.62,4.89)],5,n=20,e=.86)
 pipe([(s*50.6,5,148.45),(s*55,3,149.86),(s*62,3.53,149.12),(s*70,4.31,148.29)],.24,3,lower,6)
 if s==-1:
  for y in (4.55,6.6):
   pipe([(-59.4,y,150.83),(-62,y,150.29),(-67,y,149.65),(-71.61,y,149.21)],.44,13,lower,8)
   pad((-60.7,y,150.8),(1.54,1.27,1.18),13,lower,.52,8,'z')
  pad((-67,5.55,149.93),(2.2,5.56,1.31),7,lower,.56,8,'z')
 tube([(74,4,3),(77,4.5,3.3),(80,5.1,3.6),(84,5.43,3.27),(86.8,4.76,2.71),(88.1,4.25,1.78)],9,hand,16,.8)
 pad((s*81.4,6.65,146.65),(8.8,9.1,2.48),7,hand,.73,12,'z')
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
 print('V6',name,len(inds),sum(len(p.vertices)-2 for p in me.polygons))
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
preview=V.parents[2]/'Saved/MarsEcoBaseRedo/R8_Blender_Previews'
def srgb(c):return tuple((int(c[i:i+2],16)/255)**2.2 for i in (0,2,4))+(1,)
def shader(mat,color,metal,rough,glow=0):
 mat.use_nodes=True;tree=mat.node_tree;tree.nodes.clear()
 bs=tree.nodes.new('ShaderNodeBsdfPrincipled')
 bs.inputs['Base Color'].default_value=srgb(color)
 bs.inputs['Metallic'].default_value=metal;bs.inputs['Roughness'].default_value=rough
 bs.inputs['Emission Color'].default_value=srgb(color);bs.inputs['Emission Strength'].default_value=glow
 tree.links.new(bs.outputs[0],tree.nodes.new('ShaderNodeOutputMaterial').inputs[0])
 return tree,bs
palettes=[('ebeae5','41454c','393b3d','363a40'),('f4efd9','3386d1','97dae8','1f4b71'),('f0712f','edede5','f09b31','993e20'),('d7dbdc','59cbb3','495b6d','20706e')]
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
  n.image.alpha_mode='CHANNEL_PACKED'
  return n.outputs[0]
 color=sample('BaseColor')
 mask=node('SeparateColor',sample('ColorMask_RGB'))
 orm=node('SeparateColor',sample('ORM'))
 tint=(1,1,1,1)
 for i,c in enumerate(pal):tint=node('MixRGB',mask.outputs[i] if i<3 else mask.inputs[0].links[0].from_node.outputs[1],tint,srgb(c)).outputs[0]
 multiply=node('MixRGB',1.,color,tint);multiply.blend_type='MULTIPLY'
 for k,s in [('Base Color',multiply.outputs[0]),('Roughness',orm.outputs[1]),('Metallic',orm.outputs[2]),('Normal',node('NormalMap',.57,sample('Normal')).outputs[0])]:t.links.new(s,bs.inputs[k])
suit(mats[0],palettes[0])
bar,bs=shader(mats[1],'27211e',.35,.26,2.45)
coord=bar.nodes.new('ShaderNodeTexCoord');sep=bar.nodes.new('ShaderNodeSeparateXYZ')
bar.links.new(coord.outputs['UV'],sep.inputs[0])
ramp=bar.nodes.new('ShaderNodeValToRGB');ramp.color_ramp.interpolation='CONSTANT'
ramp.color_ramp.elements[0].color=srgb('ed992a');ramp.color_ramp.elements[1].position=.5;ramp.color_ramp.elements[1].color=srgb('52ced6')
bar.links.new(sep.outputs[0],ramp.inputs[0]);bar.links.new(ramp.outputs[0],bs.inputs['Emission Color'])
shader(mats[2],'2b2623',.84,.084)
t,pin=shader(mats[4],'aaaaaa',.44,.42)
coord=t.nodes.new('ShaderNodeTexCoord')
sep=t.nodes.new('ShaderNodeSeparateXYZ')
t.links.new(coord.outputs['UV'],sep.inputs[0])
def op(a,b,mode):
 n=t.nodes.new('ShaderNodeMath');n.operation=mode;t.links.new(a,n.inputs[0]);n.inputs[1].default_value=b
 return n.outputs[0]
i=t.nodes.new('ShaderNodeCombineXYZ')
t.links.new(op(op(op(sep.outputs[0],.46,'MODULO'),.25/.46,'MULTIPLY'),.25,'ADD'),i.inputs[0])
t.links.new(op(op(sep.outputs[1],.5,'MULTIPLY'),.5,'ADD'),i.inputs[1])
n=t.nodes.new('ShaderNodeTexImage');n.image=bpy.data.images.load(str(V/'Textures/T_JTS_Patches.png'))
t.links.new(i.outputs[0],n.inputs[0])
mix=t.nodes.new('ShaderNodeMixRGB');mix.inputs[2].default_value=srgb('292a2b')
t.links.new(op(sep.outputs[0],.46,'GREATER_THAN'),mix.inputs[0])
mix2=t.nodes.new('ShaderNodeMixRGB');mix2.inputs[1].default_value=srgb('292a2b')
t.links.new(n.outputs[1],mix2.inputs[0]);t.links.new(n.outputs[0],mix2.inputs[2])
t.links.new(mix2.outputs[0],mix.inputs[1]);t.links.new(mix.outputs[0],pin.inputs[0])
shader(mats[5],'daefec',.2,.28,1.2)
bpy.ops.wm.save_as_mainfile(filepath=str(V/(hero+'.blend')),relative_remap=False)
if sys.argv[-1]=='export':sys.exit(0)
S.render.engine='CYCLES';S.cycles.samples=5;S.cycles.use_denoising=True;S.cycles.max_bounces=3
S.render.resolution_percentage=100
S.world=bpy.data.worlds.new('Studio');S.world.color=(.55,.54,.51)
S.world.use_nodes=True;next(a for a in S.world.node_tree.nodes if a.type=='BACKGROUND').inputs[0].default_value=(.55,.54,.51,1)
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
shot('helmet',(0,-.01,1.624),(.46,-1,.09),.43,(960,840))
if sys.argv[-1]=='proof':sys.exit(0)
shot('left',(0,0,.89),(1,0,0),1.95,(640,1000))
shot('right',(0,0,.89),(-1,0,0),1.95,(640,1000))
shot('pack',(0,.18,1.29),(-.08,1,.06),.52)
shot('glove',(.805,.04,1.44),(.2,-.6,1),.42,(1040,740))
shot('knee',(.09,-.02,.52),(.9,-1,.15),.41)
shot('elbow',(.466,.06,1.44),(.1,1,.64),.33)
def rotate(b,axis,angle):
 bone=arm.pose.bones[b];m=bone.bone.matrix_local.to_quaternion()
 bone.rotation_mode='QUATERNION';bone.rotation_quaternion=m.inverted()@Quaternion(axis,radians(angle))@m
def pose(i):
 for b in arm.pose.bones:b.matrix_basis=Matrix.Identity(4)
 for s,side in [(1,'_l'),(-1,'_r')]:
  rotate('upperarm'+side,(0,1,0),s*[78,65,60,49,21,-38][i])
  rotate('lowerarm'+side,(0,0,1),-s*[8,26,60,91,105,55][i])
  rotate('thigh'+side,(1,0,0),[0,-28*s,-49*s,-57,-83,0][i])
  rotate('calf'+side,(1,0,0),[0,27+19*s,50+33*s,78,103,0][i])
  for f in ('index','middle','pinky','ring'):
   for j in (1,2,3):rotate(f+'_0'+str(j)+side,(0,1,0),s*[16,18,32,55,62,33][i])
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
lineup('colors',4)
full.hide_render=False;pose(0)
for label,vec in [('duty_front',(0,-1,0)),('duty_side',(-1,0,0)),('duty_back',(0,1,0))]:
 shot(label,(0,0,.895),vec,1.94,(570,1100))
