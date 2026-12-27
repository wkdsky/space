"""R4A. Radii in head units, +X rostral, +Z dorsal."""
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
  self.scale=.205 if young else .26
  self.n=7 if young else 10
  self.length=3.48 if young else 5.05
  self.step=self.length/10
  self.hinges={'Petal_UL':(V((.35,0,.80)),-Y,29),
               'Petal_UR':(V((.35,0,-.78)),Y,36),
               'Petal_LL':(V((.37,.86,0)),Z,38),
               'Petal_LR':(V((.37,-.86,0)),-Z,38)}
  self.v=[];self.w=[];self.f=[];self.data=[];self.rgb=[];self.morph={};self.groups={}
  self.body()
  self.skull()
  self.gullet()
  self.morph['InvertThroat']={i:self.v[i]-X*self.scale*self.w[i].get(MAW,0) for i in self.groups['Gullet']+self.groups['Enamel']}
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
    add(tuple(range(start+i*n,start+(i+1)*n)),max(0,i-1),[(.5+.48*cos(tau*j/n),.5+.48*sin(tau*j/n)) for j in range(n)],True)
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
  cuts=5 if baby else 6
  rows=[ring(20 if baby else 24,lambda a:pos(k/cuts,a,-.026*cos(tau*k/cuts))) for k in range(N*cuts+1)]
  self.loft('Belly',rows,lambda k:weight(k/cuts),2,lambda i,j:.62-.26*cos(tau*i/cuts))
  # The anterior belly loop is stitched to the base of the throat.
  self.f.pop(-2);self.data.pop(-2)
  for i in range(N):
   for j in range(-2,3):
    # Polygonal shingle, pinched trailing keel and undercut incandescent lip.
    angle=j*.845
    t0=i+.45+.105*abs(j)
    outline=[(-.58,-.28),(-.30,-.52),(.23,-.51),(.60,-.30),(.84,0),(.62,.28),(.16,.50),(-.33,.52),(-.59,.26),(-.69,0)]
    def tile(u,v,h):
     u=u*(.95 if baby else 1)
     t=t0+u-.11*abs(v)-.10*abs(j)*v*(1 if j>0 else -1)
     peak=(1-min(1,abs(v)*2))*(.096 if j==0 and not baby else .034)
     return pos(t,angle+v*.84,(h+peak+.055*u+.011*sin(7*v+i+2*j))*(.53+.60*radius(t)))
    bands=[(.81,-.063),(.984,.029),(.992,.095),(.92,.129),(.67,.164),(.32,.187)]
    rows=[[tile(u*f,v*f,h) for u,v in outline] for f,h in bands]
    self.loft('Dorsal',rows,plate(min(9,round(i*10/N)),j),lambda k:1 if k==1 else 0,lambda k,l:[.24,.62,.37,.93,.72,.58][k]+.055*cos(l+i),baby)
  tip=[(0,.29),(.13,.32),(.31,.26),(.45,.15),(.49,.045)] if baby else [(0,.235),(.15,.26),(.31,.184),(.46,.088),(.55,.013)]
  self.loft('Tail',[ring(16,lambda a:-X*(L+d)+radial(a)*r-Z*d*.28) for d,r in tip],SP[10],0,.68,baby)
 def skull(self):
  baby=self.young
  # The lip is the continuous return edge of a hollow neck. Outer & inner
  # bands are paired so that even the tightly pinched slit has real depth.
  def pad(hot):
   def profile(a):
    c=cos(a);s=sin(a)
    smile=-.336+.068*s*s+.009*cos(2*pi*s)
    zlip=smile+.014*c
    cols=[(.005,.744,0),(.18,.815,.02),(.50,.89,.02),(.85,.918,.01),(1.09,.881,0),
          (1.27,.801,-.025),(1.408,.692,-.072),(1.518,.590,-.106)]
    row=[V((x,r*s,r*c+z)) for x,r,z in cols]
    if hot:
     row[4:]=[V((x,r*s,r*c+z)) for x,r,z in [(1.09,.89,0),(1.25,.86,-.02),(1.39,.816,-.055),(1.48,.78,-.08)]]
     row+=[V((x,r*s,r*c-.09)) for x,r in [(1.52,.749),(1.49,.708),(1.40,.713),(1.22,.707),(1.02,.683)]]
    else:
     p=V((1.694-.066*s*s,.325*s,zlip))
     row+=[p+V((-.046,.133*s,.187*c)),p+V((0,.012*s,.042*c)),p,p-X*.109+Z*.019*c,V((1.115,.49*s,.265*c-.154+.05*s*s))]
    row+=[V((x,r*s,r*c-.052)) for x,r in [(.962,.622),(.69,.59),(.31,.56),(.02,.52)]]
    return row
   return list(zip(*ring(36 if baby else 44,profile)))
  self.loft('Muzzle',pad(False),HEAD,lambda i:3 if 10<=i<=15 else 2,lambda i,j:[.45,.56,.68,.65,.68,.77,.82,.95,.98,.91,.22,.1,.15,.27,.27,.25,.28][i],loop=True,keys={'LipAperture':pad(True)})
  # Four primary valves. The arched leading edges wrap around the temples.
  for k,(name,(pivot,axis,degrees)) in enumerate(self.hinges.items()):
   mid=[0,pi,pi/2,-pi/2][k];width=[.94,.82,.81,.81][k]
   def shield(u,v,h):
    t=(u+1)/2
    ang=mid+v*width*(1-.13*t)
    end=[1.70-.286*v*v,1.65-.26*v*v,1.50-.21*v*v+.17*v,1.50-.21*v*v-.17*v][k]
    x=.08+t*(end-.08)
    r=.81+.176*sin(pi*t)-(.453 if k==0 else .254)*t**5+h
    if k==0:r+=.090*(1-abs(v))*(1-t)
    return X*x+radial(ang)*r+Z*(.047-.079*t)
   edge=[(-1,-.5),(-.75,-.89),(-.05,-1),(.56,-.94),(.91,-.69),(1,-.36),(1,0),(1,.36),(.91,.69),(.56,.94),(-.05,1),(-.75,.89),(-1,.5),(-1,0)]
   rings=[(.26,-.095),(.68,-.083),(.92,-.065),(1,.012),(.997,.056),(.94,.089),(.76,.128),(.39,.15),(.15,.158)]
   # Dorsal and cheek scutes: the same beveled, swept scales as the back.
   if k!=1:
    edge2=[(-1,0),(-.72,-.63),(-.17,-.96),(.56,-.86),(.98,-.39),(1,0),(.98,.39),(.56,.86),(-.17,.96),(-.72,.63)]
    def scute(u,v,h):
     if k==0:return shield(-.11+u*.72,v*.46,h+.155-.063*(u*u+v*v))
     return shield(-.09+u*.68,v*.67,h+.153-.046*(u*u+v*v))
    self.loft('Scute',[[scute(u*f,v*f,h) for u,v in edge2] for f,h in [(.87,-.14),(1,-.022),(1,.009),(.92,.046),(.72,.081),(.25,.102)]],name,lambda i:1 if i==1 else 0,lambda i,j:[.22,.63,.42,.94,.69,.61][i],baby)
   self.loft('Valve',[[shield(u*f,v*f,h) for u,v in edge] for f,h in rings],name,lambda i:1 if i==3 else 0,lambda i,j:[.31,.38,.49,.68,.57,.98,.82,.67,.6][i],True)
  # Nuchal row and dorsal overlapping crown scale.
  for j in range(-2,3):
   def mantle(u,v,h):
    t=(u+1)*.5
    a=j*.84+v*.457
    x=-.17+(.78 if j==0 else .71)*t
    return X*x+radial(a)*(.815+.17*t+h+.048*(1-abs(v))*(j==0))+Z*.024
   edge=[(-1,0),(-.61,-.73),(.03,-1),(.69,-.83),(1,-.35),(1,.35),(.69,.83),(.03,1),(-.61,.73)]
   self.loft('Nape',[[mantle(u*f,v*f,h) for u,v in edge] for f,h in [(.85,-.11),(1,.004),(.99,.042),(.91,.087),(.65,.121),(.23,.14)]],COL,lambda i:1 if i==1 else 0,lambda i,j:[.26,.73,.48,.96,.71,.68][i],baby)
  for side in (-1,1):
   r=.217 if baby else .173
   def frame(h):
    return (V((1.432 if baby else 1.454,.465*side,.014)) if not h else V((1.346,.635*side,.443))),V((.941,.337*side,.026)).normalized()
   def orb(h,ratio,d,offset=V((0,0,0)),n=20,m=10):
    p,A=frame(h);B=Z.cross(A).normalized();C=A.cross(B)
    return [ring(n,lambda a:p+A*(r*(d+ratio*sin(t)))+r*ratio*cos(t)*(B*sin(a)+C*cos(a))+offset*r) for t in [-1.49+2.98*i/(m-1) for i in range(m)]]
   for tag,mat,val,args in [('Orbit',0,.69,(1.175,-.205)),('Eye',4,.015,(1,.14)),('Glint',6,1,(.152,.14,V((.84,-.25,.458)),8,5)),('Glint',6,1,(.062,.14,V((.942,.24,.231)),7,4))]:
    self.loft(tag,orb(0,*args),HEAD,mat,val,keys={'BrowFocus':orb(1,*args)})
   # Small amber mechanoreceptor pits on the same moving cheek.
   for j in range(3):
    def freckle(h):
     center=V((1.602-.040*j,side*(.364+.06*j),-.255+.019*j)) if not h else V((1.439,side*(.758+.01*j),.098-.041*j))
     return [ring(7,lambda a:center+X*dx+(.024-.004*j)*sz*(Y*cos(a)+Z*sin(a))) for dx,sz in [(-.04,.5),(.021,1),(.032,.59)]]
    self.loft('Pits',freckle(0),HEAD,1,.45,keys={'LipAperture':freckle(1)})
   def brow(h):
    p,A=frame(h)
    def b(u,v,w):
     y=u*r*1.77
     z=r*((.44+.51*u) if h else (1.88+.17*u-.13*u*u))
     return p+V((r*((.65-.39*u-.57*u*u+w) if h else (-1.18-.89*u-.20*u*u+w)),side*y,z+r*v))
    return [ring(10,lambda a:b(u,sz*sin(a)*(.61 if h else .89),sz*cos(a)*(.61 if h else .81))) for u,sz in [(-1,.12),(-.79,.62),(-.33,.96),(.23,1),(.79,.88),(1,.24)]]
   self.loft('Brow',brow(0),HEAD,0,.76,keys={'BrowFocus':brow(1)})
 def gullet(self):
  baby=self.young
  # Evaginating tube, backwards-rolling root. Axial travel by MAW, fold by morph.
  hot=[(-.62,.027),(-.53,.19),(-.33,.25),(-.30,.31),(-.145,.36),(-.106,.392),(.04,.43),(.09,.49),(.218,.512),(.243,.546),(.233,.602),(.18,.641),(.10,.648),(-.14,.586),(-.35,.51),(-.64,.24),(-.68,.025)]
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
  self.loft('Gullet',anchored(cold),tether,3,lambda i,j:.012+.87*min(i/10,1)**2+.009*cos(j*pi/2),keys={'RollSheath':anchored(hot)})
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
