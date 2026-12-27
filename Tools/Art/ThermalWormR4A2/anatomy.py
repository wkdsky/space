"""R4A.2. Radii in head units, +X rostral, +Z dorsal."""
from math import *
from mathutils import Vector as V, Matrix as M
import bpy, bmesh
X,Y,Z=map(V,((1,0,0),(0,1,0),(0,0,1)))
COL='Neck_Collar_Sheath'
HEAD='Head_Root_Tuck'
MAW='InnerMaw_Retract'
SP=['Spine_%02d'%(i+1) for i in range(11)]
def radial(a):return V((0,sin(a),cos(a)))
def ring(n,fn):return [fn(tau*j/n) for j in range(n)]
def interp(a,b,t):return a*(1-t)+b*t
def clamp(t):return min(1,max(0,t))
def plate(i,j):return 'Seg_%02d_Plate_%d'%(i+1,j+3)
# Standard five material indices, with sub-regions for enamel and corneal glints
regions=[(0,.5,1,1),(.5,0,.75,.25),(0,.25,1,.5),(0,0,.25,.25),(.75,0,1,.25),(.25,0,.5,.25),(.75,0,1,.25)]
class Form:
 def __init__(self,young):
  self.young=young
  self.scale=.203 if young else .256
  self.n=7 if young else 10
  self.length=3.48 if young else 5.05
  self.step=self.length/10
  self.v=[];self.w=[];self.f=[];self.data=[];self.rgb=[];self.morph={};self.groups={}
  self.body()
  self.skull()
  self.gullet()
 def loft(self,tag,rows,bone,mat,value=.8,smooth=True,loop=False,keys=None):
  start=len(self.v);n=len(rows[0]);m=len(rows)
  for i,row in enumerate(rows):
   for j,p in enumerate(row):
    idx=len(self.v)
    self.v.append(p*self.scale)
    self.w.append(bone(i) if callable(bone) else {bone:1})
    self.rgb.append(value(i,j) if callable(value) else value)
    for k,target in (keys or {}).items():
     self.morph.setdefault(k,{})[idx]=target[i][j]*self.scale
  self.groups.setdefault(tag,[]).extend(range(start,len(self.v)))
  def add(f,t,uv,flat=False):
   self.f.append(f)
   self.data.append((mat(t) if callable(mat) else mat,smooth and not flat,dict(zip(f,uv))))
  for i in range(m if loop else m-1):
   a=start+n*i;b=start+n*((i+1)%m)
   for j in range(n):
    k=(j+1)%n
    add((a+j,a+k,b+k,b+j),i,[(u/(m if loop else m-1),v/n) for u,v in [(i,j),(i,j+1),(i+1,j+1),(i+1,j)]])
  if not loop:
   for i in (0,m-1):
    add(tuple(range(start+i*n,start+(i+1)*n)),max(0,i-1),[(.5+.48*cos(tau*j/n),.5+.48*sin(tau*j/n)) for j in range(n)],not (self.young and tag=="Dorsal"))
 def body(self):
  baby=self.young;L=self.length;N=self.n
  def weight(t):
   t=clamp(t/N)*10;k=min(9,int(t));q=t-k
   return {SP[k]:1-q,SP[k+1]:q}
  def radius(t):
   u=clamp(t/N)
   return (.79+.078*sin(5*u)-.43*u**3 if baby else .765+.047*sin(5*u)-.50*u**2.55)
  def pos(t,a,h):
   r=radius(t)+h
   return V((-L*t/N,r*sin(a),r*cos(a)*(1 if cos(a)>0 else .93+.22*sin(a)**2)))
  cuts=4 if baby else 6
  rows=[ring(20 if baby else 24,lambda a:pos(k/cuts,a,-.026*cos(tau*k/cuts))) for k in range(N*cuts+1)]
  self.loft('Belly',rows,lambda k:weight(k/cuts),2,lambda i,j:.62-.26*cos(tau*i/cuts))
  # The anterior belly loop is stitched to the base of the throat.
  self.f.pop(-2);self.data.pop(-2)
  for i in range(N):
   for j in range(-2,3):
    # Polygonal shingle, pinched trailing keel and undercut incandescent lip.
    angle=j*.845
    t0=i+.45+.105*abs(j)
    outline=[(-.58,-.28),(-.30,-.52),(.23,-.51),(.60,-.30),(.94,0),(.62,.28),(.16,.50),(-.33,.52),(-.59,.26),(-.69,0)]
    def tile(u,v,h):
     u=u*(.95 if baby else 1)
     t=t0+u-.11*abs(v)-.10*abs(j)*v*(1 if j>0 else -1)
     peak=(1-min(1,abs(v)*2))*(.018 if baby else .129 if j==0 else .069)
     return pos(t,angle+v*.84,(h+peak+.085*u+.011*sin(7*v+i+2*j))*(.53+.60*radius(t)))
    bands=[(.81,-.063),(.984,.037),(.992,.104),(.92,.129),(.67,.164),(.32,.187)]
    if baby:
     outline=[(u*.668,v*.54) for u,v in zip([cos(a*tau/12) for a in range(12)],[sin(a*tau/12) for a in range(12)])]
     bands=[(.75,-.066),(.967,.045),(1,.091),(.94,.112),(.69,.154),(.24,.185)]
    rows=[[tile(u*f,v*f,h) for u,v in outline] for f,h in bands]
    self.loft('Dorsal',rows,plate(min(9,round(i*10/N)),j),lambda k:1 if k==1 else 0,lambda k,l:[.22,.51,.38,.94,.73,.66,.67][k]+.055*cos(l+i),baby)
  tip=[(0,.29),(.13,.32),(.31,.26),(.45,.15),(.49,.045)] if baby else [(0,.235),(.15,.26),(.31,.184),(.46,.088),(.55,.013)]
  self.loft('Tail',[ring(16,lambda a:-X*(L+d)+radial(a)*r-Z*d*.28) for d,r in tip],SP[10],0,.68,baby)
 def skull(self):
  baby=self.young
  L=1.31 if baby else 1.44
  R=1.026 if baby else .996
  # Hollow collar. Outer bevel terminates directly under the hinge seats.
  profile=[(-.15,.759),(.04,.91),(.14,.964),(.165,.98),(.275,1.016),(.33,1.006),(.39,.951),(.41,.85),(.38,.807),(.32,.775),(.18,.763),(.0,.707)]
  # Four flexible hinge beds extend during eversion. The outer band stays
  # seated against each pivot while the inner shoulder follows the valve.
  def sleeve(opened):
   def point(a,i,x,r):
    flex=opened*sin(2*a)**2
    reach={4:.018,5:.083,6:.195,7:.156,8:.080,9:.032}.get(i,0.)
    return X*(x+flex*reach)+radial(a)*(r+.012*cos(8*a)+(.032*flex if i==6 else 0))
   return [ring(32 if baby else 40,lambda a:point(a,i,x,r)) for i,(x,r) in enumerate(profile)]
  self.loft('Collar',sleeve(0),COL,lambda i:1 if i==2 else 0,lambda i,j:[.2,.4,.4,.76,.78,.9,.57,.34,.12,.11,.17,.19][i],loop=True,keys={'RollSheath':sleeve(1)})
  self.hinges={}
  self.boundary=[]
  # Both lips meet on an identical meridian. Vary the bevel independently
  # of the structural edge. The inner shell returns at the hinge.
  for k,name in enumerate(['Petal_UL','Petal_LL','Petal_LR','Petal_UR']):
   mid=(k+.5)*pi/2;D=radial(mid)
   self.hinges[name]=(X*.32+D*1.01,X.cross(D),41 if baby else 47)
   n=12 if baby else 16
   m=15 if baby else 18
   def skin(t,v,inside=False):
    a=(k+v)*pi/2
    q=t*pi/2
    # Wider equator behind the lens, narrow rolled lip along the meridian.
    b=sin(q)
    distance=b*min(v,1-v)*pi/2
    cut=(.014 if baby else .022)*max(0,1-distance/.048)**2
    ridge=sin(pi*v)**2*b**2*(.014 if baby else .047)
    h=-.145 if inside else ridge-cut
    x=.37+(L+h)*cos(q)
    r=(R+h)*b*(1+.095*sin(pi*t)**2)
    p=V((x,r*sin(a),r*cos(a)))
    p.z-=.059*p.y*p.y*sin(q*2)
    return p
   def vertex(p,val):
    idx=len(self.v);self.v.append(p*self.scale);self.rgb.append(val)
    self.w.append({name:1});self.groups.setdefault(name,[]).append(idx)
    return idx
   def face(f,mat,uv,sm=True):
    self.f.append(f);self.data.append((mat,sm,dict(zip(f,uv))))
   grids=[]
   for inner in [False,True]:
    tip=vertex(skin(0,0,inner),.17 if inner else .54)
    grid=[[tip]*(n+1)]
    for i in range(1,m+1):
     row=[]
     for j in range(n+1):
      v=[0,.007,.027][j] if j<3 else 1-[0,.007,.027][n-j] if j>n-3 else (j-2)/(n-4)
      val=(.16+.14*sin(i*.63)**6 if inner else [.22,.49,.91][min(j,n-j)] if min(j,n-j)<3 else .66+.12*sin(pi*v)**2+.072*cos(i*.48))
      row.append(vertex(skin(i/m,v,inner),val))
     grid.append(row)
    for i in range(m):
     for j in range(n):
      ij=[(i,j),(i+1,j),(i+1,j+1)]+([(i,j+1)] if i else [])
      mat=1 if (j in (0,n-1) and not inner) or (inner and i==m-3) else 0
      face(tuple(grid[u][v] for u,v in ij),mat,[(u/m,v/n) for u,v in ij])
    grids.append(grid)
   self.boundary.append([[grid[i][j] for grid in grids for i in range(m+1)] for j in [0,n]])
   for side in [0,n,None]:
    N=n if side==None else m
    for i in range(N):
     def ix(a,b):return grids[a][m][b] if side==None else grids[a][b][side]
     face((ix(0,i),ix(0,i+1),ix(1,i+1),ix(1,i)),0,[(i/N,0),((i+1)/N,0),((i+1)/N,1),(i/N,1)],False)
   if k not in (0,3):continue
   # Optical axis inclines toward the feeding axis more than the local normal.
   side=1 if k==0 else -1
   pos=skin(.372,.655 if k==0 else .345)
   A=(X+.43*side*Y+.18*Z).normalized()
   B=Z.cross(A).normalized();C=A.cross(B)
   radius=.236 if baby else .188
   def optic(tag,mat,profile,N=24,offset=X*0):
    rows=[ring(N,lambda a:pos+radius*(offset+A*d+r*(B*cos(a)+C*sin(a)))) for d,r,col in profile]
    self.loft(tag,rows,name,mat,lambda i,j:profile[i][2])
   optic('Orbit',0,[(-.64,.43,.32),(-.35,1.10,.28),(-.19,1.29,.55),(-.07,1.26,.86),(.065,1.151,.97),(.142,1.06,.52),(.165,.94,.16),(.11,.83,.11),(.02,.69,.11)])
   optic('Eye',4,[(.006,.66,0),(.128,.93,.02),(.213,.953,.01),(.3,.932,.05),(.438,.86,.35),(.571,.73,.93),(.685,.57,.96),(.76,.41,.34),(.809,.23,.084),(.827,.073,.06)])
   for u,v,r in [(-.30,.405,.124),(.06,.555,.052)]:
    optic('Glint',6,[(-.067,r*.55,1),(0,r,1),(.052,r*.71,1),(.071,r*.16,1)],9,B*u+C*v+A*.705)
 def gullet(self):
  baby=self.young
  # Evaginating tube, backwards-rolling root. Axial travel by MAW, fold by morph.
  hot=[(-.62,.027),(-.53,.19),(-.33,.25),(-.30,.31),(-.145,.36),(-.106,.392),(.04,.43),(.09,.49),(.218,.512),(.243,.546),(.233,.602),(.18,.641),(.10,.648),(-.14,.647),(-.35,.57),(-.64,.24),(-.68,.025)]
  cold=[(.01,.019),(.026,.11),(.157,.166),(.20,.19),(.29,.198),(.358,.22),(.465,.247),(.52,.272),(.685,.29),(.707,.32),(.68,.36),(.607,.389),(.47,.392),(.32,.334),(.20,.306),(.014,.17),(-.012,.013)]
  def tube(profile):
   return [ring(36 if baby else 48,lambda a:X*(x+(.112 if profile==cold else 0))+radial(a)*(r+.009*cos(12*a))*(1.058 if profile==hot and not baby else 1)-Z*.075) for x,r in profile]
  def anchored(profile):
   rows=tube(profile)[:-1]
   for j in range(1,7):
    t=j/6
    rows.append(ring(len(rows[0]),lambda a:X*((-.64 if profile==hot else .126)*(1-t))+radial(a)*(.176+(.064*(1-t)+.014*sin(j*2.51) if profile==hot else .005*sin(j*2.51)))-Z*.075))
   return rows
  def tether(i):
   w=clamp((21-i)/6)
   return {MAW:w,COL:1-w}
  self.loft('Gullet',anchored(cold),tether,3,lambda i,j:.012+.84*min(i/10,1)**2*(1 if i<=10 else .48+.23*cos(i*3))+.009*cos(j*pi/2),keys={'RollSheath':anchored(hot)})
  self.f.pop();self.data.pop()
  # Stitch the smaller ventral loop to the denser pharyngeal loop.
  n,m=(20,36) if baby else (24,48)
  i=j=0
  while i<n or j<m:
   a=(i+1)*m;b=(j+1)*n
   f=[i%n]
   if a<=b:i+=1;f.append(i%n)
   if b<=a:f.append(len(self.v)-m+(j+1)%m)
   f.append(len(self.v)-m+j%m)
   if b<=a:j+=1
   self.f.append(tuple(f))
   self.data.append((2,False,{k:(.5+.5*self.v[k].y/self.scale,.5+.5*self.v[k].z/self.scale) for k in f}))
  for tier,num in enumerate(([12,10] if baby else [16,14,12])):
   for j in range(num):
    a=(j+.5*tier)*tau/num;R=radial(a);T=X.cross(R)
    def fang(h):
     x,r,l=([( .178,.55,.229),(.04,.441,.163),(-.14,.37,.114)] if h else [(.646,.316,.143),(.46,.262,.095),(.285,.210,.075)])[tier]
     if h and not baby:r*=1.058
     if not h:x+=.112
     l*=(.82 if baby else 1)*(.88+.13*cos(j*pi)+.07*sin(j*5))
     return [ring(6 if baby else 7,lambda q:X*(x+l*(.64*t-.75*t*t))+R*(r-l*t)+l*w*(X*cos(q)+T*sin(q))-Z*.075) for t,w in [(0,.26),(.26,.283),(.62,.162),(1,.015)]]
    self.loft('Enamel',fang(0),MAW,5,lambda i,j:[.36,.88,1,.97][i],keys={'RollSheath':fang(1)})
