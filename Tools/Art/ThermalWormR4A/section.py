"""Project the evaluated quads and intersect evaluated triangles with the sagittal plane."""
from plates import *
import plates as page
d=json.loads((D/'section.json').read_text())
stats=json.loads((D/'build.json').read_text())
cold=np.array(d['cold']);hot=np.array(d['hot']);ids={v:k for k,r in d['groups'].items() for v in r}
bones={k:np.array(v) for k,v in d['raised'].items()}
begin(6,2890,'成虫  /  拓扑、铰链与纵剖','ADULT     /     MESH AND RIG')
def circle(x,y,r,c,outline=ink):
 page.draw.ellipse((x-r,y-r,x+r,y+r),c,outline,width=3)
def wire(x,y,w,h):
 # Orthographic view aligned to the head. Retain quads, cull hidden faces.
 a=np.array([.42,.9,.21]);a/=np.linalg.norm(a)
 b=np.cross([0,0,1],a);b/=np.linalg.norm(b);c=np.cross(a,b)
 basis=np.array([b,-c,a]).T
 q=hot@basis
 fac=.93*min(w/np.ptp(q[:,0]),h/np.ptp(q[:,1]))
 shift=[x+w*.5,y+h*.5]-(q[:,:2].min(0)+q[:,:2].max(0))*fac*.5
 def pos(p):return tuple((p@basis)[:2]*fac+shift)
 xy=q[:,:2]*fac+shift
 for f in sorted(d['faces'],key=lambda f:q[f,2].mean()):
  pts=[tuple(xy[j]) for j in f]
  tag=ids[f[0]]
  page.draw.polygon(pts,'#152934' if tag not in ('Muzzle','Belly') else '#2e302f')
  page.draw.line(pts+pts[:1],('#8fcddd' if tag not in ('Muzzle','Belly','Enamel') else '#c8ab8a'),2)
 nodes=[pos(bones['Spine_%02d'%i]) for i in range(1,12)]
 page.draw.line(nodes,ink,17);page.draw.line(nodes,fire,7)
 for j,(a,b) in enumerate(nodes):
  circle(a,b,12,fire)
  if j in (1,5,10):txt(a+20,b-38,'%02d'%(j+1),29,fire,'mm',True)
 x0,y0=nodes[0]
 circle(x0,y0,21,ice);circle(x0,y0,10,ink)
 line(x0,y0,x0-105,y0+164,ice,3);line(x0-105,y0+164,126,y0+164,ice,3)
 txt(124,y0+206,'Neck_Collar_Sheath',33,ice,bold=True)
def hinges():
 # Front projection of valves only, without the core.
 x,y,scale=3003,836,776
 def pos(p):return x+p[1]*scale,y-(p[2]-bones['Neck_Collar_Sheath'][2])*scale
 for f in sorted(d['faces'],key=lambda f:hot[f,0].mean()):
  if ids[f[0]] not in ['Valve','Scute']:continue
  pts=[pos(hot[j]) for j in f]
  page.draw.polygon(pts,'#233746');page.draw.line(pts+pts[:1],'#668597',2)
 for j,(name,axis) in enumerate(d['axes'].items()):
  p=bones[name];v=np.array(axis)*.126
  a,b=pos(p);page.draw.line([pos(p-v),pos(p+v)],fire,7)
  circle(a,b,17,fire)
  label=['UL   /   29°','UR   /   36°','LL   /   38°','LR   /   38°'][j]
  u,t=[(0,-381),(0,386),(462,0),(-462,0)][j]
  txt(x+u,y+t,label,32,fg,'mm',True)
 txt(x,y-18,'PETAL',28,muted,'mm');txt(x,y+22,'4 AXES',34,ice,'mm',True)
def slice_plane(x,y,w,h,verts,key):
 origin=np.array(d[key]['Neck_Collar_Sheath'])
 fac=min(w/2.52,h/3.19)/.26
 # Slight offset avoids on-axis vertices and coplanar triangles.
 plane=origin[1]+.00008
 def pos(p):return (x+w*.515-(p[0]-origin[0]-.20)*fac,y+h*.50-(p[2]-origin[2])*fac)
 col={'Muzzle':('#a47c60','#ffd7aa'),'Gullet':('#8c3433','#ff8164'),'Enamel':('#ffe6bc','#fff3d1'),'Valve':('#36536a','#86bfd6'),'Scute':('#507289','#a1d5e7'),'Nape':('#465e71','#8bb4c6')}
 loops={}
 for face in d['triangles']:
  tag=ids[face[0]]
  if any(ids[j]!=tag for j in face):continue
  if tag not in col:continue
  points=verts[face]
  if points[:,1].min()>=plane or points[:,1].max()<=plane:continue
  cuts=[]
  for i in range(3):
   a,b=points[i-1],points[i]
   if (a[1]>plane)!=(b[1]>plane):
    pt=a+(b-a)*((plane-a[1])/(b[1]-a[1]))
    cuts.append((tuple(sorted((face[i-1],face[i]))),pos(pt)))
  if len(cuts)!=2:continue
  graph=loops.setdefault(tag,{})
  for i in [0,1]:
   p,xy=cuts[i];graph.setdefault(p,[xy,[]])[1].append(cuts[1-i][0])
 for tag in ['Nape','Muzzle','Valve','Scute','Gullet','Enamel']:
  graph=loops.get(tag,{})
  while graph:
   start=next((v for v,(_,adj) in graph.items() if len(adj)==1),next(iter(graph)));j=start;pts=[]
   while j in graph:
    pt,edges=graph.pop(j);pts.append(pt)
    j=next((e for e in edges if e in graph),start)
   fill,stroke=col[tag]
   page.draw.polygon(pts,fill);page.draw.line(pts+pts[:1],stroke,4)
 # Axial scale in the same world coordinates as the section.
 a,b=pos(origin)
 circle(a,b,15,ice);circle(a,b,7,ink)
 line(a,b,a+74,b-82,ice,2)
 txt(a+88,b-87,'COL',25,ice)
 if key=='bones':
  tooth=verts[d['groups']['Enamel']]
  lip=verts[d['groups']['Muzzle']]
  l=pos(lip[lip[:,0].argmax()])[0];r=pos(tooth[tooth[:,0].argmax()])[0]
  yy=b+466
  line(l,yy,r,yy,fg,3)
  for xx in [l,r]:line(xx,yy-20,xx,yy+20,fg,4)
  txt((l+r)/2,yy+49,'227.4 mm',34,fg,'mm',True)
 line(x+w-314,y+h-50,x+w-314+.10*fac,y+h-50,muted,6);txt(x+w-314,y+h-84,'100 mm',26,muted)
for x,w,label in [(56,2200,'01     抬身态线框  /  Spine_01 → Spine_11'),(2272,1384,'02     四瓣铰链轴  /  正投影')]:
 page.im.paste(field(w,1060),(x,224));txt(x+46,288,label,38,fg,bold=True)
wire(85,366,2110,892);hinges()
for x,title,arr,key in [(56,'03     张口纵剖  /  齿冠外翻',hot,'raised'),(1864,'04     闭口纵剖  /  齿列收回颈鞘',cold,'bones')]:
 page.im.paste(field(1792,1210),(x,1300));txt(x+46,1368,title,38,fg,bold=True)
 slice_plane(x,1438,1792,1050,arr,key)
for x,t,c in [(56,'矿甲','#86bfd6'),(318,'吻垫','#ffd7aa'),(590,'喉鞘','#ff8164'),(864,'牙釉','#fff3d1'),(1128,'颈部挂点',ice)]:
 circle(x+17,2580,15,c);txt(x+52,2580,t,34,fg)
txt(3656,2580,'闭口时，齿列最前端与吻垫最前端的轴向距离为 227.4 mm。',34,fg,'rm')
txt(56,2696,'18 832 TRIS     /     69 BONES     /     4 MORPHS',36,ice,bold=True)
txt(3656,2696,'闭口齿列与外层相交  0     /     闭口喉鞘与外层相交  0     /     非流形边  0',35,fg,'rm')
end('纵剖取自变形后的网格，沿头部中面偏移 0.08 mm。为显示内腔，省略躯干及离开切面的组织。','SAGITTAL SECTION     /     0.00 s     +     1.20 s')
