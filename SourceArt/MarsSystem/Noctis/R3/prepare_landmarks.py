import numpy as np
from pathlib import Path
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
def components(v,f):
 _,inv=np.unique(v.round(4),axis=0,return_inverse=True)
 a,b,c=inv.ravel()[f].T
 x,y=np.r_[a,b],np.r_[b,c]
 mat=coo_matrix((np.ones(len(x)),(x,y)),shape=(inv.max()+1,)*2)
 _,labels=connected_components(mat,directed=False)
 tag=labels[a]
 for ix in np.split(tag.argsort(),np.cumsum(np.bincount(tag)[np.unique(tag)])[:-1]):
  q=v[f[ix]].reshape(-1,3)
  yield ix,(q.max(0)+q.min(0))/2,np.ptp(q,0)
def show(p,b,n):
 print(' '.join('%g'%i for i in np.r_[p,b].round(2)),n)

out=Path(__file__).resolve().parents[4]/'Saved/Noctis/R3'
out.mkdir(parents=True,exist_ok=True)
for k in ['DistrictA','DistrictB','DistrictC','DistrictD','Concourse']:
 d=np.load(out.parent/('SM_NM_'+k+'.npz'));v,f,c=[d[i] for i in 'vfc']
 keep=np.ones(len(f),bool)
 for ix,p,b in components(v,f):
  x,y,z=p;w,l,h=b
  if k=='Concourse':
   r=np.hypot(x-40.5664,abs(y)-56.5664)
   cut=(abs(x-28)<.01 and abs(y)<.01 and 12<z<15.1 and w<6.1) or (r<9.51 and 20.19<z<27.74 and max(b)<19) or (abs(x-25.4)<.15 and abs(y)<4 and 11<z<15)
  else:
   X,Y,Z={'A':(103,-124,40),'B':(103,105,26),'C':(-16,175,-22),'D':(-21,-167,-19)}[k[-1]]
   cut=abs(x-X)<2.75 and abs(y-Y)<11.6 and Z+.1<z<Z+10 and max(b)<20
   if k=='DistrictA':
    cut|=any(abs(x-a)<10.1 and abs(y-b)<10.1 and 40.22<z<76 and max(w,l)<22.2 and (z>42 or len(ix)>12 or h>2) for a,b in [(165,-156),(157,-122)])
    cut|=abs(x-133.5)<5.2 and min(abs(y+138),abs(y+105))<5.43 and 42.6<z<52.61 and max(w,l)<13
   if k=='DistrictB':
    cut|=126<=x<144 and abs(y-105)<9.35 and 28.3<z<46 and max(w,l)<18
    cut|=any(np.hypot(x-a,y-b)<4.25 and 26.2<z<41.3 and max(w,l)<8.1 for a,b in [(147,86),(147,124),(152,78),(152,132)])
    cut|=len(ix)==96 and 142.95<x<144.1 and l>15 and z>38
   if k=='DistrictC':
    cut|=any(np.hypot(x-35,y-a)<8.23 and -21.95<z<5 and max(w,l)<14 and (h>3 or w>3 or z>-19) for a in (175,192))
    cut|=min(abs(x-17),abs(x-42.46))<1 and abs(y-165)<6.2 and -19.98<z<-12 and max(b)<12.5
   if k=='DistrictD':
    cut|=abs(x-5)<2.29 and -191<y<-143 and -17.92<z<-16.53 and w<.56 and l>8
  if cut:keep[ix]=False
 ids,inv=np.unique(f[keep],return_inverse=True)
 print(k,len(f),int(keep.sum()))
 np.savez(out/('Retain'+k+'.npz'),v=v[ids],f=inv.reshape(-1,3),c=c[ids])
# Use the same clipped ceiling triangles as the R2 cavern, offset up inside the rock lips.
import shapely as sh, json, math, struct
root=out.parents[2]
s=(root/'Tools/Art/build_noctis_mine.py').read_text()
exec(s[s.index('src=next'):s.index('parts={}')])
d=np.load(out.parent/'SM_NM_Cavern.npz')
v,f,c=[d[k] for k in 'vfc']
faces=f[(np.abs(c[f[:,0],:3]-np.array([104,35,14])/255)<.0001).all(1)]
edges=v[faces[::6,:2]].reshape(-1,3)
_,v,f,c=next(q for q in read('CavernClosure.glb') if q[0]=='Roof' and len(q[2])>500)
v=fit_cavern(v)
tri=v[f]
over=(tri[:,:,0].max(1)>139)&(tri[:,:,0].min(1)<185)&(tri[:,:,1].max(1)>-174)&(tri[:,:,1].min(1)<-102)
high=np.unique(f[over])
high=np.isin(np.ascontiguousarray(v).view(np.dtype((np.void,v.dtype.itemsize*3))).ravel(),v[high].view(np.dtype((np.void,v.dtype.itemsize*3))).ravel())
v[high,2]=np.maximum(v[high,2],85.2+.85*np.sin(v[high,1]*.17))
tri=v[f]
polys=sh.polygons(tri[:,:,:2])
sky=json.loads((out.parent/'maze_checks.json').read_text())['sky']
outdata=[]
for x,y,w,h,angle in sky:
 a=np.deg2rad(angle)
 rot=np.array([[np.cos(a),-np.sin(a)],[np.sin(a),np.cos(a)]])
 q=(edges[:,:2]-[x,y])@rot/[w,h]
 pts=np.unique(edges[np.linalg.norm(q,axis=1)<1.3,:2].round(4),axis=0)
 q=pts-[x,y]
 hole=sh.Polygon(pts[np.argsort(np.arctan2(q[:,1],q[:,0]))]).simplify(.035).buffer(.13,join_style='mitre')
 rows=[]
 for ix in np.where(sh.intersects(polys,hole))[0]:
  if polys[ix].area<1.e-6:continue
  eq=np.linalg.solve(np.c_[tri[ix,:,:2],np.ones(3)],tri[ix,:,2])
  for part in sh.get_parts(sh.constrained_delaunay_triangles(polys[ix].intersection(hole))):
   if part.area<.00015:continue
   p=np.array(part.exterior.coords[:3])
   z=p@eq[:2]+eq[2]+10.3*(1+.12*np.sin(.42*p[:,1]+.36*p[:,0]))
   for q0 in ([np.array([p[j-1],p[j],p.mean(0)]) for j in range(3)] if part.area>20 else [p]):
    h0=q0@eq[:2]+eq[2]+10.3*(1+.12*np.sin(.42*q0[:,1]+.36*q0[:,0]))
    r=np.linalg.norm((q0-[x,y])@rot/[w,h],axis=1)
    rows.append(np.c_[q0-[x,y],h0,np.maximum(.06,1.-.81*r*r)].tolist())
 print('sky',x,y,len(rows))
 outdata.append(rows)
(out/'lips.json').write_text(json.dumps(outdata))
