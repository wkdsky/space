"""Europa V2. Gameplay-wide, independent-chart atlas on the frozen V1 glTF."""
from pathlib import Path
import hashlib, struct, json
import numpy as np
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix, csr_matrix, diags
from scipy.sparse.csgraph import connected_components
from scipy.sparse.linalg import spsolve
from scipy.ndimage import distance_transform_edt
from PIL import Image, PngImagePlugin

ROOT=Path(__file__).resolve().parent
SIZE=2048
R=260.
PAD=10
V1_SHA='87cc5afd81e1b4b87f6cf3f89feb51b089dcc19c5053037d4ba62aeaeb911c2b'
def unit(x):
    a=np.asarray(x,dtype=float)
    return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-15)
def cross2(a,b):
    return a[...,0]*b[...,1]-a[...,1]*b[...,0]
def read_input(base):
    data=(base/'SM_Europa.glb').read_bytes()
    assert hashlib.sha256(data).hexdigest()==V1_SHA
    n=struct.unpack_from('<I',data,12)[0];doc=json.loads(data[20:20+n]);raw=data[28+n:]
    def acc(k):
        a=doc['accessors'][k]; bv=doc['bufferViews'][a['bufferView']]
        dt={5126:'<f4',5123:'<u2',5125:'<u4'}[a['componentType']]
        dim={'SCALAR':1,'VEC3':3,'VEC2':2}[a['type']]
        return np.frombuffer(raw,dtype=dt,count=a['count']*dim,offset=bv.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,dim)
    pr=doc['meshes'][0]['primitives'][0]
    p=acc(pr['attributes']['POSITION'])[:,[0,2,1]].astype(float);p[:,1]*=-1
    inds=acc(pr['indices']).reshape(-1,3)
    v,remap=np.unique(p,axis=0,return_inverse=True)
    return data,doc,raw,v,remap[inds],inds

class Atlas:
    def __init__(self,v,f,d,land):
        self.v=v;self.f=f; self.u=unit(v);self.fc=unit(v[f].mean(1));self.d=d
        self.reach=np.max(np.linalg.norm(self.fc[:,None]-self.u[f],axis=-1),axis=1)*R
        self.wa=np.linalg.norm(np.cross(v[f[:,1]]-v[f[:,0]],v[f[:,2]]-v[f[:,0]]),axis=1)/2
        # All adjacency uses geometric vertex welding solely for mapping, never for GLB rewriting.
        edge=np.sort(np.concatenate([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]]),axis=1)
        t=np.tile(np.arange(len(f)),3)
        order=np.lexsort((edge[:,1],edge[:,0]));adj=t[order].reshape(-1,2);assert np.array_equal(edge[order][::2],edge[order][1::2])
        self.adj=coo_matrix((np.ones(len(adj)*2),(adj.ravel(),adj[:,::-1].ravel())),shape=(len(f),len(f))).tocsr()
        self.group=np.full(len(f),-1)
        self.pieces=[]
        for k in ['chaos','pads']:
            for rec in d[k]:
                c=unit(rec['dir']);r=rec['radius_m']
                dt=R*np.arccos(np.clip(self.fc@c,-1,1))
                self.region(rec['id'],'chaos' if k=='chaos' else 'pad',dt<=r+5+self.reach)
        lines=[l for l in d['lines'] if l['primary']]
        dist=[];progress=[]
        for l in lines:
            ds=unit(l['dirs']);ss=np.array(l['arc_m'])
            dst,ix=cKDTree(ds).query(self.fc);dist.append(dst*R);progress.append(ss[ix])
        owned=np.argmin(dist,axis=0)
        for j,l in enumerate(lines):
            length=l['arc_m'][-1];count=max(1,round(length/90))
            seg=np.minimum((progress[j]/length*count).astype(int),count-1)
            for k in range(count):
                self.region(l['id']+'_'+str(k+1),'linea',(owned==j)&(dist[j]<=30+self.reach)&(seg==k))
        for rec in land['landmarks']:
            if rec['type']!='walk_route':continue
            ds=unit([w['unit_dir'] for w in rec['waypoints']]);ss=np.r_[0,np.cumsum(R*np.arccos(np.clip(np.sum(ds[1:]*ds[:-1],axis=1),-1,1)))]
            interp=np.linspace(0,ss[-1],int(np.ceil(ss[-1]))+1)
            dense=unit(np.column_stack([np.interp(interp,ss,ds[:,j]) for j in range(3)]))
            dst,idx=cKDTree(dense).query(self.fc)
            count=max(1,round(ss[-1]/87))
            seg=np.minimum((interp[idx]/ss[-1]*count).astype(int),count-1)
            for k in range(count):
                self.region(rec['id']+'_'+str(k+1),'route',(R*dst<=8+.5+self.reach)&(seg==k))
        # Broad untreated ice uses spherical Voronoi chart seeds solely as a UV partition.
        # No region IDs enter the colour shader.
        nc=18
        z=1-2*(np.arange(nc)+.5)/nc
        phi=np.arange(nc)*np.pi*(3-np.sqrt(5))+.694
        ctr=np.column_stack([np.sqrt(1-z*z)*np.cos(phi),np.sqrt(1-z*z)*np.sin(phi),z])
        near=np.argmax(self.fc@ctr.T,axis=1)
        for k in range(nc): self.region('ice_'+str(k+1),'plains',near==k)
        assert (self.group>=0).all()
    def region(self,name,kind,mask):
        fi=np.where(mask&(self.group<0))[0]
        if not len(fi):return
        self.group[fi]=len(self.pieces)
        self.split(name,kind,fi)
    def split(self,name,kind,fi):
        n,lab=connected_components(self.adj[fi][:,fi],directed=False)
        if n>1:
            for i in range(n):self.split(name+'_'+str(i+1),kind,fi[lab==i])
            return
        verts,tri=np.unique(self.f[fi],return_inverse=True);tri=tri.reshape(-1,3)
        edges=np.concatenate([tri[:,[0,1]],tri[:,[1,2]],tri[:,[2,0]]])
        _,ix,ct=np.unique(np.sort(edges,axis=1),return_index=True,axis=0,return_counts=True)
        boundary=edges[ix[ct==1]]
        nextVert=dict(boundary.tolist())
        loop=[];lset=set()
        if len(boundary) and len(nextVert)==len(boundary) and len(verts)-len(ct)+len(tri)==1:
            j=boundary[0,0]
            while j not in lset and j in nextVert:
                loop.append(j);lset.add(j);j=nextVert[j]
        c=unit(self.fc[fi].mean(0));norm=self.u[verts]@c
        E=unit(np.cross([0,0,1],c));N=np.cross(c,E)
        xy=np.stack([self.u[verts]@E,self.u[verts]@N],axis=-1)/norm[:,None]*R
        axes=np.linalg.eigh(np.cov(xy.T))[1][:,::-1]
        if np.linalg.det(axes)<0:axes[:,1]*=-1
        xy=xy@axes
        if len(loop)!=len(boundary) or not len(loop) or norm.min()<.38:
            sc=xy[tri].mean(1)[:,0];si=np.argsort(sc);mid=len(si)//2
            assert mid and mid<len(fi),(name,len(fi))
            self.split(name+'a',kind,fi[si[:mid]]);self.split(name+'b',kind,fi[si[mid:]])
            return
        lo=xy.min(0);span=np.maximum(xy.max(0)-lo,1e-9)
        dens={'plains':.95,'linea':4.45,'route':4.45,'chaos':4.45,'pad':4.45}[kind]
        self.pieces.append(dict(name=name,kind=kind,fi=fi,vi=verts,it=tri,xyz=self.v[verts],loop=np.array(loop),xy=xy,span=span,
                target_area=self.wa[fi].sum()*dens**2,world=float(self.wa[fi].sum()),rate=dens))

def maxrect(rects):
    # MaxRects short-side fitting with 90-degree rotations; all tile borders reserved.
    free=[(0,0,SIZE,SIZE)]
    result={}
    for k,w,h in rects:
        opts=[]
        for i,(x,y,fw,fh) in enumerate(free):
            for rotate in (False,True):
                rw,rh=(h,w) if rotate else (w,h)
                if rw<=fw and rh<=fh:opts.append((min(fw-rw,fh-rh),max(fw-rw,fh-rh),y,x,rotate,rw,rh))
        if not opts:return None
        _,_,y,x,rot,rw,rh=min(opts)
        result[k]=(x,y,rw,rh,rot);lst=[]
        for a,b,ww,hh in free:
            if x>=a+ww or x+rw<=a or y>=b+hh or y+rh<=b:lst.append((a,b,ww,hh));continue
            if x>a:lst.append((a,b,x-a,hh))
            if x+rw<a+ww:lst.append((x+rw,b,a+ww-x-rw,hh))
            if y>b:lst.append((a,b,ww,y-b))
            if y+rh<b+hh:lst.append((a,y+rh,ww,b+hh-y-rh))
        free=[a for i,a in enumerate(lst) if not any(j!=i and a[0]>=b[0] and a[1]>=b[1] and a[0]+a[2]<=b[0]+b[2] and a[1]+a[3]<=b[1]+b[3] and (a!=b or i>j) for j,b in enumerate(lst))]
    return result

def pack(charts):
    def attempt(sc,mode):
        rects=[]
        for i,ch in enumerate(charts):
            asp=np.clip(ch['span'][0]/ch['span'][1],.47,4.4)
            scale=np.sqrt(ch['target_area'])*sc
            w=max(6,round(scale*np.sqrt(asp)));h=max(6,round(scale/np.sqrt(asp)))
            rects.append((i,w+2*PAD,h+2*PAD))
        if sum(w*h for _,w,h in rects)>SIZE**2:return None
        keys=[lambda a:-max(a[1:]),lambda a:-(a[1]*a[2]),lambda a:-min(a[1:]),lambda a:-sum(a[1:])]
        rects.sort(key=keys[mode]);return maxrect(rects)
    cand=[]
    for mode in range(4):
        lo=.5;hi=1.8
        for _ in range(12):
            mid=(lo+hi)/2;res=attempt(mid,mode)
            if res:lo=mid;cand.append((lo,res))
            else:hi=mid
    assert cand;return max(cand,key=lambda v:v[0])[1]

def distortion_relax(uv,xy,ch,W,H):
    """Unpin ear triangles while limiting area error and directional stretching.

    Positive Jacobians are required at every step. The actual triangular shell
    metric sets per-face reference scale, with no special handling for cameras.
    """
    from scipy.optimize import minimize
    t=ch['it'];pts=ch['xyz'][t]
    edge1=pts[:,1]-pts[:,0];edge2=pts[:,2]-pts[:,0]
    a=np.linalg.norm(edge1,axis=1);b=np.sum(edge1*edge2,1)/a
    c=np.sqrt(np.maximum(1e-15,np.sum(edge2*edge2,1)-b*b))
    wa=a*c*.5
    s0=np.sqrt(np.sum(cross2(uv[t[:,1]]-uv[t[:,0]],uv[t[:,2]]-uv[t[:,0]]))*.5/wa.sum())
    unit_scale=s0*1.065
    dims=np.array([W,H],float)/unit_scale
    gnomonic=(xy-xy.min(0))/(xy.max(0)-xy.min(0))*dims
    q=uv/unit_scale
    # Start with straight geographic detail retained at otherwise narrow ears.
    for mix in (.4,.23,.12,.05,0):
        z=q*(1-mix)+gnomonic*mix
        if cross2(z[t[:,1]]-z[t[:,0]],z[t[:,2]]-z[t[:,0]]).min()>1.e-10:break
    q=z
    normalizer=wa.mean()
    weight=(wa/normalizer)**.72
    def energy(var):
        u=var.reshape(-1,2);e=u[t[:,1]]-u[t[:,0]];g=u[t[:,2]]-u[t[:,0]]
        j1=e/a[:,None];j2=(g-b[:,None]*j1)/c[:,None]
        det=cross2(j1,j2)
        # Differentiable barrier extension when a trial line search flips a face.
        delta=.025
        den=np.maximum(delta,det); e2=(j1*j1+j2*j2).sum(1)
        ld=np.log(den); sd=e2/(2*den)
        val=1.5*ld*ld+1.4*(sd-1)
        dd=(3*ld-1.4*sd)/den
        dx=det-den
        val+=dd*dx+2300*dx*dx
        dd+=4600*dx
        norm=np.sqrt(np.maximum(e2,1e-14))
        strength=np.minimum(det/norm-.57,0)
        val+=60*strength**2
        dd+=120*strength/norm
        dircoef=1.4*(1-dx/den)/den - (120*strength*det/norm**3)
        q1=dircoef[:,None]*j1+dd[:,None]*np.stack([j2[:,1],-j2[:,0]],1)
        q2=dircoef[:,None]*j2+dd[:,None]*np.stack([-j1[:,1],j1[:,0]],1)
        g2=q2*(weight/c)[:,None];g1=(q1-(b/c)[:,None]*q2)*(weight/a)[:,None]
        grad=np.zeros_like(u)
        for idx,gradcorner in [(t[:,1],g1),(t[:,2],g2),(t[:,0],-g1-g2)]:
            np.add.at(grad,idx,gradcorner)
        return float(weight@val),grad.ravel()
    limits=np.tile(np.array([[0.,dims[0]],[0.,dims[1]]]),(len(uv),1))
    fit=minimize(energy,q.ravel(),jac=True,method='L-BFGS-B',bounds=limits,options={'maxiter':215,'ftol':1.e-8,'maxls':24,'maxcor':9})
    def simple(u):
        if np.any(cross2(u[t[:,1]]-u[t[:,0]],u[t[:,2]]-u[t[:,0]])<=1e-7):return False
        p=u[ch['loop']];p2=np.roll(p,-1,axis=0);vec=p2-p
        for i in range(len(p)):
            mask=np.arange(len(p))>i+1
            if i==0:mask[-1]=False
            j=np.flatnonzero(mask)
            test=cross2(vec[i],p[j]-p[i])*cross2(vec[i],p2[j]-p[i])
            oth=cross2(vec[j],p[i]-p[j])*cross2(vec[j],p2[i]-p[j])
            if np.any((test<=1e-12)&(oth<=1e-12)):
                # Collinear disjoint edges on box sides are fine.
                overlap=((np.minimum(p[i],p2[i])-1e-8 <= np.maximum(p[j],p2[j]))&
                         (np.minimum(p[j],p2[j])-1e-8 <= np.maximum(p[i],p2[i]))).all(1)
                if np.any((test<=1e-12)&(oth<=1e-12)&overlap):return False
        return True
    original=uv/unit_scale
    fitted=fit.x.reshape(-1,2)
    def lower(u):
        e=(u[t[:,1]]-u[t[:,0]])/a[:,None]
        g=((u[t[:,2]]-u[t[:,0]])-b[:,None]*e)/c[:,None]
        return (cross2(e,g)/np.maximum(np.sqrt((e*e+g*g).sum(1)),1e-8)).min()
    # Keep a simple boundary. Concave ears may compete for the same side of a
    # rectangle. Retract from the relaxed solution along two independent,
    # strictly surface-derived reference parameterizations and take the largest
    # legal surface area satisfying a minimum normalized singular-value bound.
    best=None
    for ref in (original,gnomonic):
        for factor in (1.,.985,.96,.92,.86,.78,.70,.60,.5,.40,.30,.20,.10,0.):
            trial=ref+factor*(fitted-ref)
            if lower(trial)>.305 and simple(trial):
                area=cross2(trial[t[:,1]]-trial[t[:,0]],trial[t[:,2]]-trial[t[:,0]]).sum()
                if best is None or area>best[0]:best=(area,trial)
                break
    return (best[1] if best is not None else gnomonic)*unit_scale

def map_tile(ch,tile):
    x0,y0,w,h,rot=tile
    W,H=(h-2*PAD,w-2*PAD) if rot else (w-2*PAD,h-2*PAD)
    xy=ch['xy'];t=ch['it'];loop=ch['loop']
    assert cross2(xy[t[:,1]]-xy[t[:,0]],xy[t[:,2]]-xy[t[:,0]]).min()>0
    if len(loop)==3:
        outline=np.array([[0.,0],[W,0],[0,H]])
        boundary=loop
    else:
        # Select successive corners by nearest normalized planar position with order kept.
        p=(xy-xy.min(0))/ch['span']*2-1
        corners=np.array([[-1,-1],[1,-1],[1,1],[-1,1]])
        best=None;n=len(loop)
        b=p[loop]
        for i in np.argsort(((b-corners[0])**2).sum(1))[:min(12,n)]:
            order=np.roll(np.arange(n),-int(i))
            dist=((b[order][None,:,:]-corners[:,None,:])**2).sum(2)
            dp=dist[0].copy();dp[1:]=1e20;prev=[]
            for j in [1,2,3]:
                par=np.zeros(n,dtype=int);minidx=0
                for k in range(1,n):
                    if dp[k-1]<dp[minidx]:minidx=k-1
                    par[k]=minidx
                nxt=dist[j]+dp[par];nxt[:j]=1e20;prev.append(par);dp=nxt
            last=int(np.argmin(dp));score=dp[last];ind=[last]
            for par in reversed(prev):last=par[last];ind.append(last)
            if best is None or score<best[0]:best=(score,order,np.array(ind[::-1]))
        order,ind=best[1:];boundary=loop[order];inds=list(ind)+[n];bb=xy[boundary]
        L=np.r_[0,np.cumsum(np.linalg.norm(np.roll(bb,-1,axis=0)-bb,axis=1))]
        outline=np.zeros((n,2))
        for c in range(4):
            a,b=inds[c:c+2];tt=(L[a:b]-L[a])/(L[b]-L[a])
            pos=corners[c]+tt[:,None]*(corners[(c+1)%4]-corners[c])
            # Convex arc keeps corner fans with consecutive boundary verts positive.
            angle=(-.75+c*.5+tt*.5)*np.pi
            sub=.88*pos+.12*np.column_stack([np.cos(angle),np.sin(angle)])
            outline[a:b]=(sub+1)*.5*[W,H]
    uv=np.zeros_like(xy);uv[boundary]=outline
    is_in=np.ones(len(xy),bool);is_in[boundary]=False
    if is_in.any():
        rr=[];cc=[];vv=[]
        for j in range(3):
            e1=xy[t[:,(j+1)%3]]-xy[t[:,j]];e2=xy[t[:,(j+2)%3]]-xy[t[:,j]]
            l1=np.linalg.norm(e1,axis=1);l2=np.linalg.norm(e2,axis=1)
            tan=cross2(e1,e2)/np.maximum(l1*l2+(e1*e2).sum(1),1e-12)
            rr.extend([t[:,j],t[:,j]]);cc.extend([t[:,(j+1)%3],t[:,(j+2)%3]]);vv.extend([tan/l1,tan/l2])
        weights=coo_matrix((np.concatenate(vv),(np.concatenate(rr),np.concatenate(cc))),shape=(len(xy),len(xy))).tocsr()
        lap=diags(np.asarray(weights.sum(1)).ravel())-weights
        uv[is_in]=spsolve(lap[is_in][:,is_in].tocsc(),weights[is_in][:,boundary]@outline)
    uv=distortion_relax(uv,xy,ch,W,H)
    if rot:uv=np.stack([H-uv[:,1],uv[:,0]],axis=1)
    uv+=(x0+PAD,y0+PAD)
    return uv
def rasterize(uv,xyz,face_chart):
    uvpx=uv.astype(float)*SIZE
    mask=np.zeros((SIZE,SIZE),dtype=np.uint16)
    face=np.full((SIZE,SIZE),-1,np.int32)
    points=np.zeros((SIZE,SIZE,3),np.float32)
    for i,t in enumerate(uvpx):
        lo=np.maximum(0,np.floor(t.min(0)).astype(int));hi=np.minimum(SIZE,np.ceil(t.max(0)).astype(int))
        x,y=lo;xx,yy=hi
        if x>=xx or y>=yy:continue
        gy,gx=np.ogrid[y:yy,x:xx]
        dx=gx+.5-t[0,0];dy=gy+.5-t[0,1];a,b=t[1]-t[0],t[2]-t[0]
        det=cross2(a,b)
        assert det>0,(i,det)
        u=(dx*b[1]-dy*b[0])/det;v=(a[0]*dy-a[1]*dx)/det
        ok=(u>=0)&(v>=0)&(u+v<=1)
        if not ok.any():continue
        sl=np.s_[y:yy,x:xx]
        mask[sl][ok]=face_chart[i];face[sl][ok]=i
        points[sl][ok]=xyz[i,0]+u[ok,None]*(xyz[i,1]-xyz[i,0])+v[ok,None]*(xyz[i,2]-xyz[i,0])
    return mask,face,points
def patch(doc,raw,inds,uv,png):
    # Reuse the input binary chunks, offsets and accessor descriptors through indices.
    pr=doc['meshes'][0]['primitives'][0]
    texacc=doc['accessors'][pr['attributes']['TEXCOORD_0']];tview=doc['bufferViews'][texacc['bufferView']]
    imgview=doc['bufferViews'][doc['images'][0]['bufferView']]
    assert np.unique(inds).size==inds.size==texacc['count']
    m=np.empty((texacc['count'],2),dtype='<f4');m[inds]=uv
    payload=bytearray(raw[:imgview['byteOffset']])
    assert tview['byteLength']==m.nbytes
    payload[tview['byteOffset']:tview['byteOffset']+m.nbytes]=m.tobytes()
    payload.extend(png);imgview['byteLength']=len(png)
    doc['buffers'][0]['byteLength']=len(payload);doc['materials'][0]['pbrMetallicRoughness']['roughnessFactor']=.8
    js=json.dumps(doc,separators=(',',':')).encode();js+=b' '*(-len(js)%4);payload+=b'\0'*(-len(payload)%4)
    return b'glTF'+struct.pack('<II',2,28+len(js)+len(payload))+struct.pack('<I4s',len(js),b'JSON')+js+struct.pack('<I4s',len(payload),b'BIN\0')+payload
def main():
    import argparse
    ap=argparse.ArgumentParser();ap.add_argument('--v1',type=Path,required=True);ap.add_argument('--design',type=Path,required=True);ap.add_argument('--out',type=Path,required=True);ap.add_argument('--layout-only',action='store_true')
    args=ap.parse_args();base=args.v1;out=args.out;out.mkdir(parents=True,exist_ok=True)
    binary,doc,raw,v,f,inds=read_input(base)
    design=json.loads(args.design.read_text());land=json.loads((base/'Europa_landmarks.json').read_text())
    atlas=Atlas(v,f,design,land);pieces=atlas.pieces
    print('Chart partition',len(pieces),flush=True);tiles=pack(pieces)
    uv=np.zeros((len(f),3,2),'f4');face_chart=np.zeros(len(f),dtype=int);chs=[]
    for i,ch in enumerate(pieces):
        uu=map_tile(ch,tiles[i])[ch['it']];face_chart[ch['fi']]=i+1;uv[ch['fi']]=uu/SIZE
        px=uv[ch['fi']].astype(float)*SIZE
        ar=cross2(px[:,1]-px[:,0],px[:,2]-px[:,0])/2
        assert ar.min()>0,(ch['name'],ar.min())
        chs.append(dict(id=i+1,name=ch['name'],category=ch['kind'],uv_pixel_area=float(ar.sum()),surface_area_m2=ch['world'],rms_linear_px_per_m=float(np.sqrt(ar.sum()/ch['world'])),glb_triangle_indices=ch['fi'].tolist(),tile_xywh_rot=tiles[i],min_face_texel_m=float(np.sqrt((ar/atlas.wa[ch['fi']]).min()))))
    summary=dict(uv_method='Edge-connected metric sectors on the frozen triangles; all primary ribbons, six physical routes, both complete chaos patches, full pads and rims receive identical target density. Chart-local convex boundary mapping, positive mean-value interior; rectangle packing with 10px borders. No camera inputs.',png_size=SIZE,padding_px=8,charts=chs,
        uv_area_fraction=sum(ch['uv_pixel_area'] for ch in chs)/SIZE**2)
    print('coverage',summary['uv_area_fraction'],'min face px/m',min(ch['min_face_texel_m'] for ch in chs),flush=True)
    for kind in ('linea','route','chaos','pad','plains'):
        ii=[ch for ch in chs if ch['category']==kind];print(kind,len(ii), round(np.sqrt(sum(ch['uv_pixel_area'] for ch in ii)/sum(ch['surface_area_m2'] for ch in ii)),3),flush=True)
    (out/'Europa_atlas.json').write_text(json.dumps(summary,indent=1))
    if args.layout_only:
        np.savez_compressed(out/'layout.npz',uv=uv,chart=face_chart,wa=atlas.wa)
        return
    from paint_v2 import EuropaPaint
    painter=EuropaPaint(v,f,design)
    mask,face,points=rasterize(uv,v[f],face_chart)
    Y,X=np.where(mask>0)
    pixels=np.full((SIZE,SIZE,3),[202,219,227],dtype=np.uint8)
    for j in range(0,len(Y),75000):
        iy,ix=Y[j:j+75000],X[j:j+75000]
        pixels[iy,ix]=painter.evaluate(points[iy,ix].astype(float),face[iy,ix])
    dist,src=distance_transform_edt(mask==0,return_indices=True)
    outer=(dist>0)&(dist<=8.)
    pixels[outer]=pixels[src[0][outer],src[1][outer]]
    info=PngImagePlugin.PngInfo();info.add(b'sRGB',b'\x00')
    path=out/'T_Europa_BaseColor.png';Image.fromarray(pixels).save(path,pnginfo=info,compress_level=6)
    glb=patch(doc,raw,inds,uv,path.read_bytes()); (out/'SM_Europa.glb').write_bytes(glb)
    summary.update(sha256_glb=hashlib.sha256(glb).hexdigest(),rasterized_interior_texels=len(Y),dilated_texels=int(outer.sum()))
    (out/'Europa_atlas.json').write_text(json.dumps(summary,indent=1))
    print('Baked',summary['sha256_glb'])
if __name__=='__main__':main()
