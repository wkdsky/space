"""Generate the Noctis R3 kit in Blender, dimensions in mine-local metres."""
import bpy, math, numpy as np, sys, json
from math import sin,cos,tau,pi
from pathlib import Path
from mathutils import Vector as V, Matrix
base=Path(__file__).resolve().parent
root=base.parents[3]
out=root/'Saved/Noctis/R3'
sys.path.insert(0,str(root/'Tools/Art'))
import noctis_maze as nm
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
S,T,G,R='GunmetalSteel','TitaniumArmor','DeckGrate','MarsRock'
A,B,C,D,W,H='e99127','32c7f8','ff4618','36ebad','f9dfac','f73709'
X,Y,Z=map(V,[(1,0,0),(0,1,0),(0,0,1)])
I=Matrix.Identity(3)
def rz(a):return Matrix.Rotation(a,3,'Z')
def ry(a):return Matrix.Rotation(a,3,'Y')
def vec(a):return V(a)
def rot(a):return V(a).normalized().to_track_quat('Z','Y').to_matrix()
def light(m):return '+'+m
def start(name):
 global verts,faces,ids,tints,marks,asset
 asset=name
 verts,faces,ids,tints,marks=[],[],[],[],[]
def solid(rows,m,caps=True,loop=False):
 idx=len(verts);n=len(rows[0])
 vv=[tuple(v) for row in rows for v in row]
 verts.extend(vv)
 mat=m if m in nm.labels or m=='State' else 'AccentTrim'
 tint=[1.,1.,1.,1.] if mat!='AccentTrim' else [i/255 for i in bytes.fromhex(m.lstrip('+!'))]+[1.]
 tints.extend([tint]*len(vv))
 def face(*idx):
  faces.append(idx);ids.append(mat);marks.append(2 if m.startswith('+') else 1 if m.startswith('!') else 0)
 for i in range(len(rows)-1+int(loop)):
  j=idx+i*n;k=idx+((i+1)%len(rows))*n
  for a in range(n):
   b=(a+1)%n
   face(j+a,j+b,k+b);face(j+a,k+b,k+a)
 if caps:
  k=idx+len(vv)-n
  for a in range(1,n-1):
   face(idx,idx+a+1,idx+a);face(k,k+a,k+a+1)
def plate(p,size,m=S,cut=.1,r=I,bevel=0):
 x,y,h=(i*.5 for i in size)
 c=min(cut,x*.86,y*.86)
 def shape(w,l,z):
  a=min(c,w*.85,l*.85)
  q=[(-w+a,-l),(w-a,-l),(w,-l+a),(w,l-a),(w-a,l),(-w+a,l),(-w,l-a),(-w,-l+a)] if c else [(-w,-l),(w,-l),(w,l),(-w,l)]
  return [V(p)+r@V((i,j,z)) for i,j in q]
 b=min(bevel,h*.8,x*.6,y*.6)
 solid([shape(x-b,y-b,-h),shape(x,y,-h+b),shape(x,y,h-b),shape(x-b,y-b,h)] if b else [shape(x,y,-h),shape(x,y,h)],m)
def panel(p,w,h,d,m=S,c=.12,b=0,a=0):plate(p,(h,w,d),m,c,rz(a)@ry(pi/2),b)
def beam(a,b,w,d,m=S,c=0):
 a,b=V(a),V(b)
 plate((a+b)/2,(w,d,(a-b).length),m,c,rot(b-a))
def turn(p,profile,m=S,n=12,r=I,ring=False):
 solid([[V(p)+r@V((rad*cos((i+.5)*tau/n),rad*sin((i+.5)*tau/n),z)) for i in range(n)] for z,rad in profile],m,not ring,ring)
def cyl(p,rad,h,m=S,n=12,r=I):
 turn(p,[(-h/2,rad),(h/2,rad)],m,n,r)
def tube(a,b,r,m=S,n=10):
 a,b=V(a),V(b)
 cyl((a+b)/2,r,(a-b).length,m,n,rot(b-a))
def rim(p,r,t,h,m=S,n=16,o=I):
 turn(p,[(-h/2,r),(h/2,r),(h/2,r-t),(-h/2,r-t)],m,n,o,True)
def fan(n):
 for j in range(n):
  a=tau*j/n
  yield rz(a),V((cos(a),sin(a),0))
def flange(p,r,h,m=S,n=16):
 turn(p,[(-h/2,r*.93),(-h*.3,r),(h*.3,r),(h/2,r*.93)],m,n)
def console(p,col):
 p=V(p)
 panel(p,1.58,1.35,.49,S,.17,.06)
 panel(p-.25*X,1.33,1.13,.10,T,.16)
 panel(p-.31*X,1.18,1.0,.08,S,.1)
 for j in range(5):panel(p-.36*X+Z*(.32-.15*j),.84-.12*(j%3),.053,.06,light(col) if j==0 else col,0)
def slats(p,count,step,width,depth=.22):
 for j in range(count):plate(V(p)+Z*step*j,(depth,width,step*.48),S,0,ry(.38))
def finish(pos=(0,0,0),angle=0):
 # Small refractory recesses at the bases of equipment
 if asset in ['Headframe','Hopper','Cryo','Thermal','Equalizer','F4','Transfer']:
  anchor={'Headframe':(-7.9,-7.1,1.5),'Hopper':(-3.99,-3.56,.64),'Cryo':(-4.14,0,1.5),'Thermal':(-4.14,0,1.5),'Equalizer':(-8.62,0,.77),'F4':(-2.28,0,-2.12),'Transfer':(2.8,-187.5,-17.58)}[asset]
  panel(anchor,.71,.33,.19,R,.055)
 print('R3',asset,len(faces))
 if '--count' in sys.argv:return
 name='SM_N3_'+asset
 mesh=bpy.data.meshes.new(name)
 v=np.asarray(verts)*[1,-1,1];f=np.array(faces)[:,::-1]
 mesh.from_pydata(v.tolist(),[],f.tolist());mesh.update()
 tri=v[f];normal=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
 dim=abs(normal).argmax(1)
 uv=np.stack([np.where((dim==0)[:,None],tri[:,:,1],tri[:,:,0]),np.where((dim==2)[:,None],tri[:,:,1],tri[:,:,2])],2)
 uv/=np.array([{T:4,S:2,R:8}.get(i,2) for i in ids])[:,None,None]
 uv-=np.floor(uv.mean(1))[:,None,:]
 tr=np.array(ids)=='AccentTrim'
 vv=uv[tr,:,1]
 uv[tr,:,1]=1-(np.array(marks)[tr,None]+.5+.22*(vv-vv.mean(1)[:,None])/np.maximum(np.ptp(vv,axis=1)[:,None],1))/4
 assert np.min(np.linalg.norm(normal,axis=1))>1.e-8,asset
 names=[s for s in ['State',*nm.labels] if s in ids]
 for k in names:mesh.materials.append(bpy.data.materials.get('NM2_'+k) or bpy.data.materials.new('NM2_'+k))
 mesh.polygons.foreach_set('material_index',np.array([names.index(i) for i in ids],np.int32))
 mesh.uv_layers.new(name='UVMap').data.foreach_set('uv',np.array(uv,np.float32).ravel())
 export(mesh,tints,pos,angle)
def export(mesh,tint,pos,angle):
 mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT').data.foreach_set('color',np.asarray(tint,np.float32).ravel())
 obj=bpy.data.objects.new(mesh.name,mesh);scene.collection.objects.link(obj)
 obj.select_set(True);bpy.context.view_layer.objects.active=obj
 bpy.ops.export_scene.fbx(filepath=str(out/(mesh.name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR',use_tspace=True)
 obj.select_set(False);obj.location=(pos[0],-pos[1],pos[2]);obj.rotation_euler.z=-math.radians(angle)
 placements[mesh.name[6:]]=[pos,angle,len(mesh.polygons)]
placements={}
sides=(-1,1)

# Lift portal, car lining and moving leaf skins.
start('Lift')
for z,w,l,h,m in [(3.63,1.03,5.96,1,S),(4.24,6.28,6.38,.42,S),(4.62,5.96,6.16,.52,T),(4.99,5.1,5.43,.24,G)]:
 plate((2.85 if z>4 else -.14,0,z),(w,l,h),m,.62,I,.095)
panel((-.72,0,3.89),5.84,1.04,.44,T,.27,.075)
panel((-.96,0,3.85),3.45,.67,.12,S,.14)
for s in sides:
 y=2.12*s
 plate((.16,y,1.61),(.33,1.46,3.22),T,.19,I,.075)
 for dx in (-.63,-.29):plate((dx,1.445*s,1.63),(.095,.15,3.26),S,.035)
 plate((-.46,1.445*s,1.63),(.34,.12,3.25),S,0)
 for z in (.3,3.03):panel((-.66,y,z),1.32,.52,.27,S,.1)
 panel((-.105,s*1.89,1.83),.78,2.18,.095,S,.064)
 panel((-.165,s*1.75,2.37),.48,.72,.047,T,.071)
 panel((-.195,s*1.75,2.37),.43,.62,.033,S,.071)
 for z in (1.91,2.82):panel((-.188,s*1.8,z),.4,.054,.052,T,.012)
 panel((-.143,s*1.9,1.28),.65,.74,.12,T,.093)
 panel((-.68,s*2.57,1.65),.28,2.1,.16,S,.085)
 panel((-.78,s*2.57,1.91),.082,1.14,.06,light(W),.03)
 for j in range(3):panel((-.77,s*2.57,.87+.14*j),.20,.069,.07,A,.018)
 for x in (.48,2.75,5.17):
  plate((x,2.87*s,2.0),(.49,.43,4.22),S,.11)
  plate((x,2.91*s,.34),(.72,.71,.68),T,.13)
 for x in (.72,3.0):
  plate((x+.88,s*2.82,2),(1.83,.21,3.76),T,.15)
  beam((x,3*s,.5),(x+1.72,3*s,3.71),.21,.19,S,.07)
 for x in (1.4,4.5):
  plate((x,s*2.38,5.16),(1.95,.62,.65),S,.12)
  plate((x,s*2.38,5.53),(1.67,.64,.14),T,.09)
 panel((-.99,2.27*s,3.87),.85,.16,.09,light(A),.045)
# stencil lift chevrons
for j in (-1,1):
 for s in sides:beam((-1.045,.78*j+.34*s,3.85-.16*j),(-1.045,.78*j,3.85+.16*j),.084,.076,W)
finish((6.36,0,-5))
for s,n in zip(sides,['Port','Starboard']):
 start(n)
 # door components share the elevator's 180 degree yaw
 panel((0,0,0),1,1,1,S,.048)
 panel((.48,0,0),.88,.90,.19,T,.07)
 panel((.59,0,0),.72,.54,.12,G,.08)
 panel((.67,0,0),.61,.48,.09,S,.05)
 for j in sides:
  beam((.74,-s*.31,j*.23),(.74,s*.31,j*.055),.09,.065,T,0)
  panel((.58,0,j*.37),.64,.051,.08,'!'+A,0)
 panel((.625,-s*.45,0),.058,.91,.16,S,0)
 panel((.72,-s*.45,.21),.026,.26,.06,light(A),0)
 finish()
for n in ('Switch','Core','Terminal','Relay','Indicator','Cable','Lining'):
 start(n)
 if n=='Cable':
  cyl((0,0,0),.35,1,'State',8,ry(pi/2))
  for x in (-.36,.36):cyl((x,0,0),.5,.043,S,8,ry(pi/2))
 elif n=='Lining':
  plate((0,0,0),(1,1,1),S,.028)
  for s in sides:plate((0,0,s*.495),(.91,.91,.01),G,0)
 elif n=='Core':
  cyl((0,0,.31),.295,.30,'State',8)
  flange((0,0,-.14),.5,.72,S,8)
  for z in (.14,.47):cyl((0,0,z),.48,.06,T,8)
  for a,d in fan(4):plate(d*.39+.315*Z,(.18,.18,.31),S,.035,a)
 elif n=='Terminal':
  panel((.46,0,.16),.75,.41,.08,'State',.055)
  panel((-.06,0,0),1,1,.88,S,.12,.044)
  panel((.42,0,-.19),.74,.12,.12,G,.03)
  for j in range(4):panel((.475,.25-.165*j,-.34),.095,.035,.04,T,.01)
 else:
  cyl((0,0,.05),.265,1,'State',8,ry(pi/2))
  panel((0,0,0),1,1,.72,S,.16)
  for s in sides:
   cyl((.384*s,0,.05),.34,.08,T,8,ry(pi/2))
   panel((.385*s,0,-.355),.49,.064,.12,G,0)
 finish()
start('Key')
for z,w,h,m in [(4.4,7.45,.46,S),(4.79,7.63,.46,T),(5.08,6.89,.19,G),(4.13,5.6,.13,G)]:
 plate((0,0,z),(w,w,h),m,1.22,I,.058)
for a,d in fan(4):
 for x in [-1,1]:
  p=a@V((3.02,2.48*x,0))
  plate(p+2.16*Z,(.54,.57,4.32),S,.13,a)
  plate(p+Z,(.7,.72,2),T,.17,a,.075)
  beam(p+2.68*Z,p+4.15*Z-a@Y*x*1.12,.22,.27,S,.055)
  plate(p+2.43*Z,(.6,.61,.15),A,.06,a)
 plate(d*3.62+4.33*Z,(.27,3.93,.39),S,.08,a)
 plate(d*3.78+4.35*Z,(.08,3.12,.092),light(B),.034,a)
 plate(d*.85+.21*Z,(.33,.86,.42),S,.08,a)
for s in sides:
 for j in sides:
  plate((s*3.17,j*1.88,.83),(.36,1.65,1.65),T,.21,I,.095)
  for h in (.34,.77,1.2):plate((3.39*s,j*1.9,h),(.13,1.3,.145),S,.04)
flange((0,0,.15),1.27,.29,S)
cyl((0,0,.31),1,.07,G)
flange((0,0,.48),.65,.29,T)
rim((0,0,.66),.66,.084,.07,light(A))
for a,d in fan(8):cyl(d*1.1+.309*Z,.068,.08,T,6)
for s in sides:
 for j in (-1,1):
  beam((s*3.07,j*2.57,.44),(s*2.42,j*3.11,4.12),.25,.38,S,.082)
  plate((s*2.75,j*2.83,1.01),(.41,.59,1.73),T,.092,rz(-s*j*.78),.07)
  plate((s*2.75,j*2.83,1.87),(.43,.61,.12),A,.092,rz(-s*j*.78))
 for h in (4.31,4.62):plate((s*2.59,0,h),(.22,4.3,.23),S,.08)
finish((23,0,10))
for side,col,sign in [('L',B,-1),('R',A,1)]:
 start(side+'_PC')
 for z,w,l,h,m in [(5.98,12.4,13.75,.42,S),(6.48,13.6,14.34,.75,T),(6.98,12.12,13,.38,G),(5.59,11.6,12.4,.24,G)]:
  plate((0,0,z),(w,l,h),m,2,I,.13)
 for t in sides:
  y=t*6.1
  for z,w,h,m in [(1,1,1.98,T),(2.03,1.22,.26,S),(5.15,.9,1.18,S),(4.63,1.12,.2,T)]:
   plate((0,y,z),(9.8,w,h),m,.26,I,.085)
  for x in (-4.41,-1.45,1.45,4.41):
   beam((x,y,1.85),(x,y+.27*t,4.7),.21,.26,S,.05)
  for x in (-4.8,4.8):
   plate((x,t*5.27,3),(1.04,1.17,6),S,.26)
   beam((x*.87,t*6.24,.29),(x*1.14,t*5.35,5.73),.55,.48,T,.13)
  plate((0,6.7*t,1.52),(7.4,.13,.15),col,.055)
  panel((-5.57,t*3.46,2.94),3.91,5.88,.94,T,.46,.14)
  panel((-6.1,t*3.61,3.01),2.67,3.57,.3,S,.25)
  slats((-6.32,t*3.61,1.73),9,.31,2.25,.43)
  plate((-6.13,t*1.69,2.44),(.37,.4,4.88),S,.11)
  panel((-6.36,t*1.69,3.17),.11,2.24,.1,light(col),.04)
  plate((2.74,t*3.91,7.37),(3.62,1.89,.71),T,.24,I,.12)
  for j in range(4):tube((1.6,t*(3.3+.37*j),7.77),(-1.82,t*(3.3+.37*j),7.77),.132,S,8)
  for x in (.48,-1.9):plate((x,t*3.9,7.51),(.28,1.76,.72),S,.09)
  # wall display and banks
  panel((5.14,t*2.56,3.07),4.5,3.09,.4,S,.31)
  panel((4.91,t*2.56,3.07),4.14,2.78,.11,S,.24)
  for j in range(7):panel((4.84,t*2.56,2.04+.32*j),3.52-.29*(j%4),.08,.061,light(col) if j%3==0 else T,.02)
  plate((1.42,t*1.45,.66),(.91,1.56,1.1),S,.17)
  plate((1.16,t*1.45,1.31),(1.47,1.76,.32),T,.21,ry(-.32),.07)
  plate((1.13,t*1.45,1.53),(1.14,1.42,.09),S,.11,ry(-.32))
  for j in range(5):plate((.91,t*1.47+.215*(j-2),1.52),(.36,.11,.072),light(col) if j%2 else T,.025,ry(-.32))
  beam((1.58,1.43*t,1.44),(2.04,1.43*t,2.46),.22,.19)
  console((1.95,1.43*t,2.54),col)
 panel((5.62,0,2.97),10.87,5.92,.65,T,.52)
 panel((-5.8,0,5.31),4.2,1.16,.89,S,.21)
 panel((-6.31,0,5.27),3.55,.25,.21,light(col),.076)
 plate((1.19,0,.77),(1.15,1.32,1.38),S,.15,I,.09)
 plate((.47,0,.36),(.76,1.03,.51),T,.12)
 panel((1.49,0,2.68),1.74,2.74,.41,S,.21)
 panel((1.23,0,2.87),1.52,1.94,.14,S,.1)
 # channel meters, scale marks and two data bands
 for j in range(9):
  h=.17+.39*(.5+.5*sin(1.25*j))
  panel((1.147,(j-4)*.131,2.47+h*.5),.075,h,.038,light(col) if j%3 else T,0)
 for j in range(4):
  panel((1.14,-.24+j*.045,3.14+j*.055),.74-.084*j,.025,.042,col,0)
  panel((1.14,.48,3.14+j*.055),.22,.026,.042,light(col) if j==1 else T,0)
 plate((.14,sign*-.23,.57),(.57,.95,.84),S,.09)
 plate((.44,sign*-.23,.94),(.84,1.1,.25),T,.085,ry(-.22))
 beam((.34,sign*-.23,1.32),(1.21,0,1.56),.24,.19,S,.03)
 for h in (2.25,3.41):panel((1.12,0,h),1.29,.087,.12,light(col),.02)
 for z,r,h in [(7.52,.46,1),(8.52,.18,1.8),(9.72,.072,1.4),(10.45,.11,.17)]:cyl((3,1,z),r,h,light(col) if z>10 else S,8)
 for p,q in zip([(0,0,.19),(0,-3,.19),(4,-3,.19)],[(0,-3,.19),(4,-3,.19),(4,-3,2.43)]):beam(p,q,.17,.16,S,.035)
 finish((40.5664,sign*56.5664,20),45*sign)

# Factory portals, +X points into each hall. Stencil letters are solid geometry.
# Raised, segmented N-series numerals in the existing 2.72 m escutcheon.
letters={
 'A':[(.24,.61),(.66,1),(.66,-1),(.25,-1),(1.13,-1)],
 'B':[(.19,.7),(.42,1),(.96,1),(1.16,.79),(1.16,.3),(.19,-.66),(.19,-1),(1.16,-1)],
 'C':[(.19,1),(.96,1),(1.16,.8),(1.16,.19),(.94,0),(.48,0),(.94,0),(1.16,-.19),(1.16,-.8),(.96,-1),(.19,-1)],
 'D':[(.87,1),(.18,-.19),(.18,-.31),(1.22,-.31)]}
for k,color,pos in zip('ABCD',(A,B,C,D),[(103,-124,40),(103,105,26),(-16,175,-22),(-21,-167,-19)]):
 start('Gate'+k)
 panel((0,0,7.86),19.2,3.48,4.41,S,.86,.29)
 panel((-2.26,0,8.02),18.35,2.83,.62,T,.64,.11)
 plate((0,0,9.81),(4.65,18.01,.49),G,.75,I,.13)
 panel((-2.65,0,7.94),15.95,.99,.22,S,.24)
 panel((-2.78,0,8.01),14.06,.32,.14,color,.09)
 panel((-2.88,0,8),3.22,3.1,.61,S,.45,.13)
 panel((-3.21,0,8),2.72,2.7,.13,G,.36)
 for stroke in [[(-1.14,-1),(-1.14,1),(-.22,-1),(-.22,1)],letters[k]]+([[(1,1),(1,-1)]] if k=='D' else []):
  for (y,z),(u,v) in zip(stroke,stroke[1:]):
   if k=='C' and y==.48:continue
   beam((-3.34,y,8+z),(-3.34,u,8+v),.16,.14,light(color))
 for s in sides:
  y=7.46*s
  plate((0,s*7.96,.64),(4.42,3.73,1.28),S,.61,I,.21)
  plate((0,y,3.44),(3.21,2.59,6.83),S,.48)
  panel((-1.65,y,3.76),2.18,4.75,.79,T,.43,.14)
  panel((-2.11,y,3.65),1.53,3.73,.23,G,.24)
  panel((-2.25,y-s*.48,3.85),.15,2.73,.13,light(color),.054)
  panel((-2.22,y+s*.43,3.71),.31,3.34,.18,color,.076)
  for x in (-1.35,1.35):
   beam((x,9.39*s,.67),(x,7.75*s,6.78),.74,.88,S,.13)
   beam((x,9.61*s,1.38),(x,8.45*s,5.62),.81,.3,T,.077)
  panel((-2.47,4.14*s,6.76),4.12,.29,.58,S,.08)
  panel((-2.79,4.14*s,6.75),3.34,.092,.1,light(W),.036)
  for j in range(3):panel((-2.64,s*(6.87+.42*j),8.79),.19,.46,.16,color,.041)
  rim((0,y,10.49),.78,.34,.87,T,10,ry(pi/2))
  for x in (-1.85,1.85):
   for z in (10.61,11.18):tube((x,0,z),(x,y,z),.067,S,6)
   for j in (1,3,5,7):beam((x,j*s,9.97),(x,j*s,11.23),.13,.13)
  if k=='A':
   for z,r,h,m in [(10.32,.4,.6,S),(10.87,.27,.62,light(A)),(11.22,.32,.14,S)]:cyl((-1.26,6.31*s,z),r,h,m,8)
  if k=='B':
   tube((-2.34,2*s,8.94),(-2.34,6*s,8.94),.28,B if s<0 else H)
   for j in (2.45,4.21,5.67):cyl((-2.34,j*s,8.94),.34,.28,S,8,rot(Y))
  if k=='C':slats((-2.21,y,2.43),9,.32,1.18,.5)
  if k=='D':
   panel((-2.71,4*s,8.94),4.38,.55,.48,S)
   for j in range(7):panel((-2.99,(2.34+.54*j)*s,8.92),.32,.19,.13,light(D),.055)
  # Relay plinth, clear of the station's active area
 plate((-3,2,.22),(.78,.96,.44),S,.14,I,.08)
 plate((-3,2,.45),(.58,.82,.11),T,.13)
 plate((-2.76,2,.96),(.22,.61,1.1),S,.074)
 plate((-2.89,2,1.66),(.69,.84,.18),T,.14)
 finish(pos)
# Headframes. The tallest extent stays below z 75.30.
start('Headframe')
for z,r,h,m in [(.48,10.53,.92,S),(1.42,10.94,.91,T),(1.96,10.66,.17,A),(7.72,8.61,.57,G),(28.83,5.43,.68,G)]:
 rim((0,0,z),r,2.34,h,m,16)
for a,d in fan(4):
 v=a@V((1,1,0))
 plate(v*7.09+Z*1.64,(2.72,2.72,3.17),S,.35,I,.17)
 beam(v*7.14+Z*1.99,v*3.66+Z*29.49,1.27,1.41,S,.19)
 for j in range(4):
  z=1.95+6.76*j;b=7.14-.86*j;t=b-.86
  p=v*b+Z*z
  beam(p,a@V((b,-b,z)),.54,.49,S)
  beam(p,a@V((t,-t,z+6.76)),.52,.47,S)
  beam(a@V((b,-b,z)),v*t+Z*(z+6.76),.37,.39,T)
  plate(p,(1.92,1.92,1.6),T,.26)
  plate(p+.32*Z,(2,2,.26),A,.26)
 plate(v*3.67+Z*29.44,(2.34,2.34,1.93),S,.29)
for s in sides:
 y=s*2.61
 for z in (29.59,31.12):beam((-5.7,y,z),(5.7,y,z),.77,.62,S,.14)
 for j in (-5,-3,3,5):beam((j,y,29.55),(j,2.6*s,31.31),.67,.6,T)
 for h,r,w,m in [(0,2.84,1.77,S),(.9,3.31,.33,T),(-.9,3.31,.33,T),(1.09,2.47,.2,G),(1.25,1.24,.46,A)]:
  cyl((0,y+h*s,31.7),r,w,m,16,rot(Y))
 for j in (-1,1):tube((2.72*j,y,31.6),(2.72*j,y,1.33),.111,S,8)
 for a,d in fan(8):cyl((2.72*d.x,3.71*s,31.7+2.72*d.y),.14,.19,S,6,rot(Y))
cyl((0,0,31.7),.85,10.11,S,12,rot(Y))
flange((0,0,18.85),1.63,3.51,T)
for s in sides:tube((s*.89,0,20),(s*.89,0,31),.12,S,8)
finish((165,-156,40))
start('Hopper')
turn((0,0,0),[(3.9,1.52),(5,2.32),(11.61,5.56),(12.4,5.56),(12.4,5.16),(11.61,5.16),(5.3,1.91),(3.9,1.27)],T,12,I,True)
for h,r in [(5.51,2.95),(8.91,4.6),(11.66,5.95),(12.56,5.86)]:
 rim((0,0,h),r,.72,.33,S if h!=12.56 else A,12)
for a,d in fan(12):
 beam(d*2.12+Z*4.73,d*5.73+Z*12.32,.38,.51,S,.077)
 beam(d*4.36+Z*8.85,rz(pi/6)@d*5.67+Z*11.64,.23,.21,S)
 plate(d*5.43+Z*12.99,(.35,2.62,1.19),T,.1,a@ry(.17),.089)
 plate(d*5.72+Z*12.93,(.2,2.23,.24),'!'+A,.055,a)
for a,d in fan(4):
 p=a@V((3.56,3.56,0))
 plate(p+Z*4.9,(.86,.88,9.8),S,.16)
 plate(p+Z*.65,(1.42,1.42,1.3),T,.2)
 beam(p+Z*6.8,p+Z*10.55-3.23*(a@Y),.49,.52,S)
 beam(p+Z*9.79,p-7.12*(a@Y)+Z*9.79,.55,.85,S)
for s in sides:
 tube((-6.25,s*.57,.28),(-6.25,s*.57,13.32),.092,T,8)
 for j in (1,4,7,10):beam((-6.25,s*.57,j),(-3.84,s*.57,j),.14,.17,S)
for h in range(27):beam((-6.25,-.57,.41+h*.46),(-6.25,.57,.41+h*.46),.1,.12,G)
plate((-5.19,0,12.07),(2.01,2.67,.22),G,.18)
finish((133.5,-138,40))

start('Equalizer')
flange((0,0,6.68),7.92,12.96,S,20)
for z,r,m in [(.73,8.68,T),(2.21,8.26,G),(10.87,8.29,T),(12.81,8.74,S),(13.54,8.53,T)]:flange((0,0,z),r,.64,m,20)
for a,d in fan(16):
 plate(d*7.87+Z*6.39,(.8,.68,9.62),T,.16,a,.13)
 plate(d*8.31+Z*7.38,(.14,.32,4.41),B if d.y<0 else H,.05,a)
 cyl(d*7.91+Z*13.92,.21,.23,S,6)
for s in sides:
 console((-8.19,s*2.17,6.46),B if s<0 else C)
 panel((-7.92,s*2.17,5.24),2.03,3.73,.6,T,.28)
 slats((-8.37,s*2.17,4.5),4,.32,1.61)
cyl((0,0,13.91),6.84,.11,G,24)
rim((0,0,14.62),6.69,.34,1.59,S,24)
rim((0,0,15.53),6.84,.59,.32,T,24)
for a,d in fan(12):
 plate(d*3.84+Z*14.64,(4.63,1.04,.31),T,.22,a@rz(.32)@Matrix.Rotation(.52,3,'X'),.09)
 plate(d*6.79+Z*14.68,(.54,.64,1.49),S,.09,a)
for a,d in fan(4):beam(d*1.83+Z*15.66,d*6.48+Z*15.66,.27,.29,S,.038)
flange((0,0,15.1),2.08,2.33,S,16)
flange((0,0,16.31),1.72,.45,T,16)
cyl((0,0,16.63),.84,.28,A)
finish((135,105,26))
for n,m in [('Cryo',B),('Thermal',H)]:
 start(n)
 turn((0,0,0),[(0,3.2),(1.46,3.71),(12.37,3.71),(14.23,3.45),(15.19,2.42)],T,16)
 for z,r in [(1,3.84),(3.6,3.92),(11.1,3.9),(13.69,3.81),(15.26,2.62)]:flange((0,0,z),r,.48,S)
 for a,d in fan(8):
  plate(d*3.69+Z*7.4,(.23,1.2,6.97),S,.08,a)
  plate(d*3.85+Z*7.41,(.16,.71,6.55),m,.055,a)
  plate(d*3.66+Z*1.47,(1,1.11,2.91),S,.16,a,.14)
 cyl((0,0,15.56),1.91,.21,G,16)
 console((-3.92,0,6.47),m)
 for j in range(8):panel((-3.88,0,7.49+.34*j),.7,.11,.1,light(m) if j<5 else G,.02)
 finish((147,86 if m==B else 124,26))
 for j,(x,xx,y,z,h) in enumerate([(136,152,27,41.8,37.2),(139,147,19,43.8,38.9)]):
  start(n+'Line'+str(j+1))
  s=-1 if m==B else 1
  path=list(map(V,[(x,4*s,h),(x,y*s,z),(xx,y*s,z),(xx,y*s,40.2)]))
  for i,(p,q) in enumerate(zip(path,path[1:])):
   v=q-p;d=v.normalized();r=rot(d)
   tube(p,q,.835,S,12)
   count=[4,3,1][i]
   for k in range(count):
    mid=p+v*(k+.5)/count
    cyl(mid,.91,v.length/count*.79,T,12,r)
    cyl(mid-d*v.length/count*.24,.932,.39,m,12,r)
    for sign in sides:cyl(mid+sign*d*(v.length/count*.44),1.06,.18,S,12,r)
   cyl(q,1.17,1.93,S,12,r)
  for t in ((.16,.79) if not j else (.31,.73)):
   for a,d in fan(8):
    axis=(path[1]-path[0]).normalized()
    cyl(path[0].lerp(path[1],t)+rot(axis)@d*.98,.093,.31,R,6,rot(axis))
   cyl(path[0].lerp(path[1],t),1.15,.21,S,12,rot(axis))
   p=path[0].lerp(path[1],t)
   for side in sides:beam(p+X*1.22*side,p+X*1.22*side-Z*2.13,.24,.24,S)
   beam(p-X*1.42-Z*1.23,p+X*1.42-Z*1.23,.44,.38,G)
   beam(p-Z*1.27,(p.x,p.y,26),.42,.42,S,.076)
  finish((0,105,0))
start('Smelter')
turn((0,0,0),[(0,6.45),(3,6.66),(9,6.06),(11,6.58),(15.2,6.01),(17.41,3.62),(23.57,3.51)],S,20)
for z,r,h,m in [(1.06,7,.81,T),(9.5,6.73,.76,T),(10.34,6.76,.42,C),(14.95,6.54,1.21,S),(16.63,5.03,.43,T),(18.09,4.29,.72,G),(21.92,3.99,.56,T)]:
 flange((0,0,z),r,h,m)
for a,d in fan(10):
 p=d*6.51+Z*1.25
 beam(p-.45*(a@Y),d*6+Z*14.57+1.56*(a@Y),.81,.75,T,.14)
 plate(d*6.48+Z*2.03,(1.42,1.43,4.03),S,.23,a,.17)
 plate(d*6.36+Z*12.51,(.71,1.23,3.34),G,.14,a)
 tube(d*4+Z*17,d*4+Z*23.91,.39,S,8)
rim((0,0,24.6),4.96,1.42,2.31,S,20)
rim((0,0,25.82),5.09,1.57,.34,T,20)
rim((0,0,24.86),5,.31,.25,C,20)
cyl((0,0,23.62),3.49,.11,G,20)
# inspection throat: hot back plate, refractory reveal, projecting steel grate
panel((-6.61,0,6.21),5.34,4.42,1.12,S,.55,.15)
panel((-7.22,0,6.21),4.53,3.54,.23,S,.47)
panel((-7.36,0,6.21),3.96,2.81,.14,light(H),.34)
for s in sides:
 panel((-7.65,s*2.19,6.21),.53,3.66,1.02,T,.15)
 panel((-7.74,0,6.21+s*1.64),4.93,.57,1.51,S,.18)
 for j in range(4):cyl((-8.22,s*2.21,5.08+.76*j),.093,.17,S,6,ry(pi/2))
for i in range(9):
 panel((-7.98,(i-4)*.436,6.21),.14,2.89,.4,S,.045)
 panel((-7.45,(i-4)*.419,5.94),.22,1.41+.72*sin(i*8),.14,light('ff961c'),.078)
for z in [5.53,6.85]:panel((-8.15,0,z),4.26,.14,.23,S,.044)
finish((35,175,-22))
start('F4')
for i in range(6):
 z=-2.51-i*5
 cyl((0,0,z),2.26,4.68,T,16)
 for h,r,m in [(-1.93,2.34,C),(1.9,2.41,S),(2.27,2.57,G),(-2.3,2.57,S)]:cyl((0,0,z+h),r,.29,m,16)
 for a,d in fan(4):
  plate(d*2.26+Z*z,(.33,.34,3.75),S,.069,a)
 if i%2==0:
  for s in sides:
   beam((-3.4,s*2.59,z),(3.4,s*2.59,z),.62,.61,S)
   beam((3*s,2.52,z),(3*s,-2.52,z),.64,.73,S)
   beam((3*s,2.6,z),(3*s,2.6,z+5 if i else 0),.34,.34,T)
finish((40,165,-23))
start('Distributor')
for x,y,w,h in [(0,0,10,8),(25.46,0,7,6.4)]:
 for s in sides:
  p=V((x,s*w/2,0))
  plate(p+Z*h*.5,(1.51,1.39,h),S,.24)
  plate(p+Z*1.37,(1.93,1.68,2.72),T,.27,I,.13)
  beam(p+Z*(h-2.56),p+Z*h-Y*2.93*s,.57,.47,T,.14)
  panel(p-.79*X+Z*(h-.82),.53,2.74,.22,C,.076)
  for j in range(3):cyl(p-X*1.08+Z*(.83+j*.46),.13,.2,S,6,ry(pi/2))
 panel((x,0,h),w+2.21,1.92,2.01,T,.46,.17)
 panel((x-1.07,0,h),w-.88,1.16,.38,G,.27)
 panel((x-1.33,0,h),w-2.11,.21,.19,light(C),.06)
 for t in [-2,0,2]:plate((x,t,h+1.06),(1.91,.53,.51),S,.12)
 for j in (-2,0,2):
  cyl((x,j,h+1.87),.42,1.53,S,10)
  flange((x,j,h+2.47),.55,.53,T,10)
  cyl((x,j,h+2.81),.29,.21,R,10)
rim((-4,0,2.34),4.56,.78,.57,S)
rim((23,0,2.44),3.62,.58,.59,S)
finish((17,165,-22))

for j,(elbow,wrist,tip) in enumerate([((-1.46,0,5.9),(-5.87,.63,4.25),(-6.83,.79,2.01)),((.72,0,5.27),(-4.66,-.3,5.71),(-6.71,-.52,3.38)),((-2.12,0,4.87),(-6.34,.1,3.58),(-7.07,.24,1.29))]):
 start('Arm'+str(j+1))
 for z,r,h,m in [(.26,2.42,.52,S),(.65,2.18,.23,D),(.94,1.91,.42,G),(1.3,1.51,.34,T)]:flange((0,0,z),r,h,m,12)
 for a,d in fan(8):cyl(d*2.015+.56*Z,.142,.19,T,6)
 p,q,r,t=map(V,[(0,0,1.64),elbow,wrist,tip])
 for u,rad in [(p,1.04),(q,.92),(r,.64)]:
  cyl(u,rad,rad*2.91,S,12,rot(Y))
  for s in sides:
   cyl(u+Y*rad*1.42*s,rad*.83,.34,T,10,rot(Y))
   cyl(u+Y*(rad*1.42+.21)*s,rad*.54,.17,S,10,rot(Y))
   cyl(u+Y*(rad*1.42+.32)*s,rad*.25,.12,light(D),8,rot(Y))
 for i,(u,v,w) in enumerate([(p,q,1.46),(q,r,1.12),(r,t,.63)]):
  d=(v-u).normalized();n=d.cross(Y).normalized()
  basis=Matrix((Y,d.cross(Y),d)).transposed()
  plate((u+v)/2,(w*1.22,w,(u-v).length*.86),T,.23,basis,.149)
  plate((u+v)/2+n*w*.49,(w*.77,.15,(u-v).length*.56),D,.053,basis)
  if i<2:
   for sign in sides:
    a=u+Y*sign*w*.71+d*.57
    b=v+Y*sign*w*.69-d*.52
    tube(a,b,.137,T,8)
    tube(a,a.lerp(b,.55),.232,S,8)
    tube(a.lerp(b,.48),a.lerp(b,.57),.246,R,8)
 d=(t-r).normalized()
 cyl(t,.53,.61,S,10,rot(d))
 cyl(t+d*.29,.49,.13,A,10,rot(d))
 for s in sides:
  a=t+Y*s*.38;b=t+d*.63+Y*s*.59
  beam(a,b,.25,.27,S,.046)
  beam(b,t+d*1.18+Y*s*.24,.17,.19,T,.04)
 finish((12,-158-10*j,-15.285),[6,-9,4][j])
start('Transfer')
for s in sides:
 for j in range(8):
  y=-187.5+j*5.4
  panel((5+1.99*s,y,-17.21),5.25,1.22,.33,T,.23,.087)
  panel((5+2.19*s,y,-17.21),4.46,.53,.14,G,.15)
  panel((5+2.28*s,y,-17.21),2.31,.12,.09,D,.044)
  beam((5+1.88*s,y-1.71,-18.97),(5+2.26*s,y-1.71,-16.64),.33,.41,S,.079)
 for y in [-158,-168,-178]:
  plate((12+s*2.33,y,-17.7),(.49,2.41,2.49),T,.18)
  slats((12+2.62*s,y,-18.32),4,.34,2.13)
 for y in [-144,-190]:
  x=5+3.9*s
  panel((x,y,-8.69),10.22,1.98,1.95,T,.43,.14)
  panel((x-1.04,y,-8.71),9.22,.77,.32,G,.21)
  panel((x-1.22,y,-8.71),6.67,.17,.12,light(D),.06)
  for side in sides:
   beam((x,y+side*4,-11.64),(x,y+side*1.7,-8.64),.63,.67,S,.13)
   plate((x,y+side*4,-17.65),(1.89,1.76,2.75),T,.28,I,.12)
finish()
# Drape each scatter surface inside its own rough throat.
for j,rows in enumerate(json.loads((out/'lips.json').read_text())):
 start('Airglow'+(str(j) if j else ''))
 for row in rows:
  i=len(verts)
  for x,y,z,h in row:
   verts.append((x,y,z));tints.append([.42+.13*h,.188+.057*h,.081+.024*h,1])
  ids.append('AccentTrim');marks.append(2);faces.append((i,i+1,i+2))
 finish((*nm.sky[j][:2],0))
if '--count' not in sys.argv:
 for file in sorted(out.glob('Retain*.npz')):
  key=file.stem[6:]
  d=np.load(file);mesh=bpy.data.meshes.new('SM_N3_'+file.stem)
  mesh.from_pydata((d['v']*[1,-1,1]).tolist(),[],d['f'][:,::-1].tolist())
  mesh.update()
  export(mesh,nm.uv_materials(bpy,mesh,d,key),(0,0,0),0)
 (out/'placements.json').write_text(json.dumps(placements))
 bpy.context.preferences.filepaths.save_version=0
 bpy.ops.wm.save_as_mainfile(filepath=str(base/'Noctis_R3.blend'),compress=True)

