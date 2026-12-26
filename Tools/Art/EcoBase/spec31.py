'''R3.1 laboratory. Decode the four original meshes in memory, leaving their source trees untouched.'''
from math import *
from pathlib import Path
import ctypes as ct, io, struct, zlib, json, hashlib
import numpy as np
import io31 as io3
root=io3.root
sources=dict(B1='SourceArt/MarsSystem/Mars/Station/Refined/SM_MP_Woodlouse.fbx',
             B2='SourceArt/MarsSystem/Mars/B2/Assembly/SM_B2_Mantis_Nymph_Clean.glb',
             B3='SourceArt/MarsSystem/Mars/B3/Tripo/SK_B3_IceGill_Juvenile.glb',
             BM='SourceArt/ThermalWorm/SK_JTS_ThermalWorm_Juvenile.fbx')
stats={}

def glb(data):
    n=struct.unpack_from('<I',data,12)[0]
    doc=json.loads(data[20:20+n])
    buf=data[28+n:]
    views=doc['bufferViews']
    return doc,views,buf

def read_glb(data):
    # Both GLBs store the geometry in EXT_meshopt_compression views.
    dll=ct.CDLL('D:/Software/blender/blender.shared/meshoptimizer.dll')
    doc,views,buf=glb(data)
    def decode(i,dtype):
        spec=views[doc['accessors'][i]['bufferView']]['extensions']['EXT_meshopt_compression']
        n,s=spec['count'],spec['byteStride']
        a=np.empty((n,s//np.dtype(dtype).itemsize),dtype)
        ptr=ct.c_void_p(a.ctypes.data)
        decoder=dll.meshopt_decodeVertexBuffer if spec['mode']=='ATTRIBUTES' else dll.meshopt_decodeIndexBuffer
        start=spec['byteOffset'];length=spec['byteLength']
        assert decoder(ptr,ct.c_size_t(n),ct.c_size_t(s),buf[start:start+length],ct.c_size_t(length))==0
        if spec.get('filter')=='EXPONENTIAL':
            dll.meshopt_decodeFilterExp(ptr,ct.c_size_t(n),ct.c_size_t(s))
        return a
    v=decode(0,'f')
    uv=decode(2,'f')
    f=decode(3,'<u2').astype(int).reshape(-1,3)
    uv[:,1]=1-uv[:,1]
    v,remap=np.unique(v,axis=0,return_inverse=True)
    return v,remap.ravel()[f],uv[f]

def read_fbx(data):
    # Single geometry per FBX, rest pose, +X forward and +Z up, Blender exporter.
    wide=struct.unpack_from('<I',data,23)[0]>=7500
    head=struct.Struct('<QQQB' if wide else '<IIIB')
    chunks={}
    def scan(start,limit):
        while start+head.size<=limit:
            end,count,plen,k=head.unpack_from(data,start)
            if not end:break
            a=start+head.size
            name=data[a:a+k]
            pos=a+k
            if name in (b'Vertices',b'PolygonVertexIndex',b'Materials',b'Colors',b'ColorIndex') and count==1:
                c=chr(data[pos])
                if c in 'ifd':
                    n,compressed,size=struct.unpack_from('<III',data,pos+1)
                    payload=data[pos+13:pos+13+size]
                    chunks[name.decode()]=np.frombuffer(zlib.decompress(payload) if compressed else payload,dtype=c,count=n)
            scan(pos+plen,end)
            start=end
    scan(27,len(data))
    return chunks


def triangles(chunks):
    poly=chunks['PolygonVertexIndex']
    end=np.flatnonzero(poly<0)
    poly=np.where(poly<0,~poly,poly)
    first=np.r_[0,end[:-1]+1]
    i=np.repeat(np.arange(len(end)),end-first-1)
    j=np.arange(len(i))+2*i+1
    loops=np.stack((first[i],j,j+1),axis=1)
    return chunks['Vertices'].reshape(-1,3),poly[loops],loops,i

def simplify(v,f,target):
    dll=ct.CDLL('D:/Software/blender/blender.shared/meshoptimizer.dll')
    v=np.ascontiguousarray(v,dtype='f')
    f=np.ascontiguousarray(f,dtype=np.uint32)
    out=np.empty_like(f)
    ptr=lambda a:ct.c_void_p(a.ctypes.data)
    sz=ct.c_size_t
    count=dll.meshopt_simplify(ptr(out),ptr(f),sz(f.size),ptr(v),sz(len(v)),sz(12),sz(target*3),ct.c_float(1.),ct.c_uint(0),None)
    return out[:count//3].astype(int)

def repair(v,f,uv):
    # A fan per boundary loop. Split pinched vertices so each link is one cycle.
    a,b,c=v[f].transpose(1,0,2)
    area=np.linalg.norm(np.cross(b-a,c-a),axis=1)
    edges={}
    keep=[]
    for i in np.argsort(-area,kind='stable'):
        if area[i]<2e-10:continue
        a,b,c=map(int,f[i])
        if (a,b) in edges or (b,c) in edges or (c,a) in edges:continue
        keep.append(i)
        for j,ab in enumerate(((a,b),(b,c),(c,a))):edges[ab]=(len(keep)-1)*3+j
    faces=f[keep]
    tex=uv[keep]
    starts=np.arange(faces.size)
    def find(i):
        while starts[i]!=i:
            starts[i]=starts[starts[i]]
            i=starts[i]
        return i
    def nxt(i):return i+1 if i%3!=2 else i-2
    for (a,b),j in edges.items():
        k=edges.get((b,a))
        if k is not None:starts[find(j)]=find(nxt(k))
    ids,remap=np.unique([find(i) for i in range(faces.size)],return_inverse=True)
    remap=remap.ravel()
    vertices=v[faces.ravel()[ids]].tolist()
    out=remap.reshape(-1,3).tolist()
    skin=tex.tolist()
    boundary={remap[j]:j for (a,b),j in edges.items() if (b,a) not in edges}
    tf=tex.reshape(-1,2)
    while boundary:
        begin=cur=next(iter(boundary))
        loop=[]
        while True:
            j=boundary.pop(cur)
            loop.append(j)
            cur=remap[nxt(j)]
            if cur==begin:break
        if len(loop)<3:raise ValueError('Self-adjacent border')
        ring=np.asarray([vertices[remap[j]] for j in loop])
        center=ring.mean(0)
        idc=len(vertices)
        # Avoid zero-area caps on nearly straight splits along thin gill tips.
        center+=np.array([.000041,-.000063,.000081])
        vertices.append(center.tolist())
        for j in loop:
            out.append([remap[nxt(j)],remap[j],idc])
            skin.append([tf[nxt(j)],tf[j],(tf[nxt(j)]+tf[j])*.5])
    return np.array(vertices),np.array(out),np.array(skin)


def louse(chunks):
    # The adult FBX is a joined set of ellipsoids and struts. Retain its belly,
    # dorsal plates, head and sockets. Replace seven pairs of struts with the
    # three pairs of long articulated legs and hooked claws in the six juvenile views.
    original,faces,_,_=triangles(chunks)
    points=[];indices=[];charts=[]
    def add(xyz,tri,uv,zone):
        indices.extend(tri+len(points))
        points.extend(xyz)
        uv=uv.copy()
        uv[:,:,0]=.004+uv[:,:,0]*.992
        uv[:,:,1]=1-(zone+.03+uv[:,:,1]*.94)/4
        charts.extend(uv)
    def sphere(start,center,scale,zone,kind=''):
        t=faces[(faces>=start).all(1)&(faces<start+62).all(1)]-start
        a=original[start:start+62]
        a=(a-a.mean(0))*2/np.ptp(a,axis=0)
        x,y,z=a.T
        uv=np.stack([np.arctan2(y,z)/tau+.5,(1+x)*.5],axis=1)[t]
        uv[np.ptp(uv[:,:,0],axis=1)>.5,:,0]%=1
        for r in uv:
            if np.ptp(r[:,0])>.5:r[r[:,0]<.5,0]+=1
        if kind=='plate':
            uv=np.stack([(x+1)*.5,(y+1)*.5],axis=1)[t]
            x+=.28*y*y-.36*np.exp(-(y*5)**2)
            z+=.15*np.exp(-(y*6)**2)
            z[z<0]*=.52
        elif kind=='head':
            y*=1-.44*x
            z-=.57*x+.22*x*x
        elif kind=='sac':
            z+=x*.19
            x-=.16*np.maximum(-x,0)**12
        add(center+a*scale,t,uv,zone)
    def tube(path,zone=0,n=7):
        path=np.array(path,float)
        xyz=path[:,:3];r=path[:,3]
        t=np.linspace(0,tau,n,endpoint=False)
        tang=np.gradient(xyz,axis=0)
        tang/=np.linalg.norm(tang,axis=1,keepdims=True)
        side=np.eye(3)[np.argmin(abs(tang[0]))];rows=[]
        for center,axis,radius in zip(xyz,tang,r):
            side=side-np.dot(side,axis)*axis
            side/=np.linalg.norm(side)
            rows.extend(center+radius*(np.cos(t)[:,None]*side+np.sin(t)[:,None]*np.cross(axis,side)))
        tri=[]
        for i in range(len(path)-1):
            for j in range(n):
                a=i*n+j;b=i*n+(j+1)%n
                tri.extend(((a,b,b+n),(a,b+n,a+n)))
        k=len(rows)-n
        for j in range(1,n-1):tri.extend(((0,j+1,j),(k,k+j,k+j+1)))
        tri=np.array(tri)
        add(rows,tri,np.stack([tri//n/(len(path)-1),tri%n/(n-1)],axis=2),zone)
    sphere(0,(-161,0,313),(138,112,107),2,'sac')
    sphere(0,(27,0,317),(106,67,62),1)
    for i in range(7):
        x=-124+35*i
        scale=.48+.52*sin((i+.8)*pi/8.8)
        h=430-81*((i-1)/6)**2
        sphere(62+i*126,(x,0,h),(39,90*scale,50*scale),0,'plate')
        tube([(x,0,h+34*scale,15*scale),(x-9,0,h+55*scale,10*scale),(x-17,0,h+65*scale,3.5*scale)],0,7)
    sphere(944,(151,0,329),(65,59,57),0,'head')
    for s in (-1,1):
        sphere(1006 if s<0 else 1084,(191,s*28,301),(14,14,13),1)
        tube([(137,s*29,313,11),(177,s*17,272,11),(213,s*7,255,1.3)],3)
        for j in range(5):
            x=127+j*8
            tube([(x,56*s,332-3*j,2.6),(x+6,56*s,344-3*j,1)],3,5)
        for a in range(2):
            tip=np.array([343-54*a,s*(182-51*a),315-20*a])
            mid=np.array([271-14*a,s*(74-10*a),337-32*a])
            tube([(191,s*28,301,7),(226,s*46,308-5*a,4),(*mid,3),(*tip,.8)],0,6)
            for j in range(9):
                w=(j+.2)/10
                start=(1-w)*mid+w*tip
                tube([(*start,1.25),(*(start+[17,-5*s,14*(1-w)-6*a]),.36)],0,4)
        tube([(143,s*37,293,10),(162,s*57,241,7),(177,s*49,201,5)],0)
        tube([(175,s*50,207,6),(165,s*40,190,4),(151,s*29,182,.8)],3)
        for j,(mx,my,h,fx,fy) in enumerate(((104,162,271,280,233),(18,215,302,0,350),(-163,168,323,-300,244))):
            path=np.array([[74-j*50,s*55,292],[72-j*54,89*s,246-j*4],[mx,s*my,h],
                            [(fx+mx)*.5,s*(my+fy)*.505,158],[fx*.938,s*fy*.956,44],[fx,s*fy,18]],float)
            for k,(p,q) in enumerate(zip(path,path[1:])):
                r=[19,16,14,11,8][k]
                tube([(*(p+(q-p)*t),r*f) for t,f in ((-.03,.66),(.08,1),(.26,.96),(.8,.73),(.94,.85),(1.02,.58))],0)
                tube([(*(p+(q-p)*t),r*f) for t,f in ((-.077,.48),(.005,.95),(.062,.7))],1)
            sphere(0,(fx,s*fy,10),(17,17,6),1)
            for u in (-1,1):
                a=(1-j)*26
                tube([(fx,s*fy,18,5),(fx+a*.6+10*u,s*(fy+15),18,4),(fx+a+u*12,s*(fy+24),4,.8)],3,6)
    return np.asarray(points)/700,np.asarray(indices),np.asarray(charts)


def worm(chunks):
    v,f,loops,src=triangles(chunks)
    v=v*.01
    mats=chunks['Materials'][src]
    mask=chunks['Colors'].reshape(-1,4)[chunks['ColorIndex'][loops]]
    # Read the source heat and skin masks. Keep the tiny eyelights and heat slits
    # as independent shells. Remove hidden inner teeth from the closed juvenile face.
    r=np.zeros(len(v));r[f]=mask[:,:,0]
    ids=np.zeros(len(v),int)
    for category in [3,2,1,0,4]:
        sel=mats==category
        ids[f[sel]]=2*category+(mask[sel,:,1]>.5).astype(int)
    groups=[]
    # Limit reduction on facial features. Split the material groups by island.
    for selector,budget in [(mats==0,340),(mats==1,1000),(mats==2,4900),(mats==4,1060)]:
        groups.append(simplify(v,f[selector],budget))
    g=np.concatenate(groups)
    mat=ids[g[:,0]]
    u=.04+r[g]*.92
    w=(mat[:,None]+.5+.3*np.sin(v[g,1]*16+v[g,0]*5))*.1
    # The head panels use the original skin slot. Teeth and webbing
    # share a slot with interior facets. Close the four panels at their rims.
    uv=np.stack((u,1-w),axis=2)
    v,g,uv=repair(v,g,uv)
    x,y,z=v.T.copy()
    # Arc-length parameterization of a resting juvenile pose, no rig data exported.
    t=np.maximum(-x,0)
    a=1.58*np.clip(t/.44,0,1)
    a+=.64*np.maximum(0,(t-.80)/.65)**2
    a-=.33*np.sin(np.maximum(t-.44,0)*3.4)
    path=np.linspace(0,1.46,513)
    tilt=np.interp(path,t[np.argsort(t)],a[np.argsort(t)])
    h=path[1]
    X=-np.interp(t,path,np.cumsum(np.cos(tilt))*h)+np.maximum(x,0)
    Z=-np.interp(t,path,np.cumsum(np.sin(tilt))*h)
    v[:,0]=X-z*np.sin(a)
    v[:,2]=Z+z*np.cos(a)
    v[:,1]=y+.16*np.sin(t*4)
    return v,g,uv

def atlas(f):
    ids=np.arange(len(f))
    side=23
    xy=np.stack((ids%88,ids//88),axis=1)
    uv=(xy[:,None,:]*side+np.array([[2.5,2.5],[20.5,2.5],[11.5,20.5]]))/2048
    uv[:,:,1]=1-uv[:,:,1]
    return uv

def mesh_data(k,data):
    if k in ('B1','BM'):
        chunks=read_fbx(data)
        poly=chunks['PolygonVertexIndex']
        before=int(len(poly)-2*np.sum(poly<0))
        v,f,uv=(louse if k=='B1' else worm)(chunks)
    else:
        v,f,uv=read_glb(data)
        before=len(f)
        if k=='B2':
            f=simplify(v,f,7580)
            v,f,uv=repair(v,f,uv)
            uv=atlas(f)
        else:
            v,f,uv=repair(v,f,uv)
        v=v[:,[0,2,1]]*[1,-1,1]
    # Set each specimen in a slightly different suspended attitude.
    yaw,tilt,roll=dict(B1=(-137,-28,-22),B2=(-76,-7,0),B3=(-113,-57,7),BM=(-72,5,0))[k]
    v-=(v.min(0)+v.max(0))*.5
    for angle,a,b in [(roll,1,2),(tilt,2,0),(yaw,0,1)]:
        ang=radians(angle)
        v[:,[a,b]]=v[:,[a,b]]@np.array([[cos(ang),sin(ang)],[-sin(ang),cos(ang)]])
    v-=(v.min(0)+v.max(0))*.5
    radius=np.linalg.norm(v[:,:2],axis=1).max()
    v*=min(.592/radius,2.10/np.ptp(v[:,2]))
    # Small closure patches on pinched borders inherit collinear UVs.
    # Give each a tiny local chart in the same mask strip for valid tangents.
    uv=np.array(uv,dtype='f')
    flat=abs(np.linalg.det(uv[:,1:]-uv[:,:1]))<1e-9
    uv[flat]=uv[flat].mean(axis=1,keepdims=True)+np.array([[-.001,-.001],[.001,-.001],[0,.001]])
    return v,f,uv,before


def unit_vec(v):
    return v/np.maximum(1e-16,np.linalg.norm(v,axis=-1,keepdims=True))

def maps_glb(k,data):
    from PIL import Image
    doc,views,buf=glb(data)
    def source(i):
        t=views[i]
        return Image.open(io.BytesIO(buf[t['byteOffset']:][:t['byteLength']])).convert('RGB')
    if k=='B3':
        maps=[np.asarray(source(i).resize((2048,2048),Image.Resampling.LANCZOS)) for i in range(3)]
        n,base,rm=maps
        return (base,rm[:,:,1],rm[:,:,2],n,base//3)
    from scipy.spatial import cKDTree
    # Reproject the original nymph albedo across collapsed UV seams. A new
    # independent UV tile with 2px bleed per triangle keeps the six eyes sharp.
    v,f,uv=read_glb(data)
    w,g,_=repair(v,simplify(v,f,7580),uv)
    b=np.asarray(source(1).resize((2048,2048),Image.Resampling.LANCZOS))
    rm=np.asarray(source(2).resize((2048,2048),Image.Resampling.LANCZOS))
    def weights(x,y):
        a=np.stack((1-x-y,x,y),axis=-1).clip(0,1)
        return a/a.sum(axis=-1,keepdims=True)
    step=8
    y,x=np.indices((step,step),dtype='f')/(step-1)
    weights0=weights(x,y)[x+y<=1.0001]
    points=(weights0@v[f]).reshape(-1,3)
    coords=(weights0@uv).reshape(-1,2)
    tx=(coords*2048).astype(int)
    tree=cKDTree(points)
    y,x=np.indices((23,23),dtype='f')
    a=(y-2)/18
    local=weights((x-2)/18-.5*a,a)
    result=np.zeros((2048,2048,5),np.uint8)
    pixels=np.concatenate((b,rm[:,:,1:]),axis=2)[-1-tx[:,1]%2048,tx[:,0]%2048]
    for start in range(0,len(g),256):
        ids=np.arange(start,min(start+256,len(g)))
        pos=local.reshape(1,-1,3)@w[g[ids]]
        dist,near=tree.query(pos,k=3,workers=3)
        factors=1/(.000025+dist)
        sampled=np.sum(pixels[near]*factors[:,:,:,None],axis=2)/factors.sum(axis=2)[:,:,None]
        result[(ids//88)[:,None,None]*23+y.astype(int),(ids%88)[:,None,None]*23+x.astype(int)]=sampled.reshape(-1,23,23,5)
    base=result[:,:,:3]
    return (base,result[:,:,3],result[:,:,4],fine_normal(base.mean(2)*.002),base//4)

def fine_normal(height):
    y,x=np.gradient(height)
    return 127.5+127.5*unit_vec(np.stack((-x,y,np.ones_like(y)),axis=2))

def organic(key):
    from scipy.ndimage import gaussian_filter
    n=1024
    rng=np.random.default_rng(2026)
    y,x=np.indices((n,n),dtype='f')/n
    grain=rng.standard_normal((n,n),dtype='f')
    tissue=gaussian_filter(grain,1)*3+gaussian_filter(grain,8)*23
    glow=np.zeros((n,n,3),dtype='f')
    if key=='B1':
        from scipy.spatial import cKDTree
        # Bands for ivory cuticle, warm sockets, capillary sac and hooks.
        j=(y*4).astype(int)
        t=y*4-j
        cap=np.array([[222,210,183],[126,88,71],[233,164,120],[80,46,37]],dtype='f')[j]
        cap+=(6*tissue+grain*3)[:,:,None]
        edge=np.minimum(x,1-x)
        cap-=np.exp(-edge*23)[:,:,None]*55
        sac=(j==2)
        points=rng.random((27,2))*[2,1]
        q=np.column_stack((x[sac]*2+.03*np.sin(15*t[sac]),t[sac]+.023*np.sin(19*x[sac])))
        dist=cKDTree(points).query(q,k=2)[0]
        delta=dist[:,1]-dist[:,0]
        vein=np.exp(-delta*88)
        cap[sac]-=vein[:,None]*[80,90,66]
        glow[sac]=np.array([202,85,30])*(1-vein[:,None])*(.6+.4*np.sin(t[sac]*pi))[:,None]
        rough=np.array([119,113,64,102])[j]+6*grain+5*tissue
        height=grain*.033+tissue*.073
        height[sac]+=1.8*vein
    else:
        j=(y*10).astype(int)
        a=np.array([[28,32,44],[45,43,44],[78,223,255],[255,172,78],[76,59,52],[77,77,79],[67,19,18],[88,67,51],[6,7,10],[8,9,12]])
        b=np.array([[126,139,150],[126,139,150],[91,227,253],[255,182,91],[205,166,134],[209,216,221],[147,39,31],[224,211,191],[255,255,255],[255,255,255]])
        t=((x-.04)/.92).clip(0,1)[:,:,None]
        cap=a[j]*(1-t)+b[j]*t+(3*tissue+3*grain)[:,:,None]
        rough=np.array([172,164,119,116,140,114,63,85,11,12])[j]+grain*4
        hot=(j==2)|(j==3)|(j==8)
        glow[hot]=cap[hot]
        height=(grain*.023+tissue*.036)*(j<8)
    return (cap,rough,np.full((n,n),6),fine_normal(height),glow)

def textures():
    from PIL import Image
    assert io3.tex.parent.name=='R3_1'
    suffixes=('', '_Roughness','_Metallic','_Normal','_Emissive')
    def files(k):
        return [io3.tex/('T_Eco_Specimen'+k+s+'.png') for s in suffixes]
    with io3.writing([p for k in sources for p in files(k)]):
        for key,path in sources.items():
            maps=maps_glb(key,(root/path).read_bytes()) if key in ('B2','B3') else organic(key)
            for dest,arr in zip(files(key),maps):
                stream=io.BytesIO()
                Image.fromarray(np.clip(arr,0,255).astype('uint8')).save(stream,'PNG',compress_level=3)
                if not dest.exists() or dest.read_bytes()!=stream.getvalue():
                    dest.write_bytes(stream.getvalue())
            print('Species maps',key,flush=True)


def organism(i,x,y):
    import eco,lab3
    k=lab3.keys[i]
    tag='Specimen'+k
    center=lab3.p(x,y,1.755)
    lab3.unit(tag,0,center)
    data=(root/sources[k]).read_bytes()
    v,f,uv,before=mesh_data(k,data)
    edges=np.sort(f[:,[[0,1],[1,2],[2,0]]].reshape(-1,2),axis=1)
    bad=np.sum(np.unique(edges,axis=0,return_counts=True)[1]!=2)
    radius=float(np.linalg.norm(v[:,:2],axis=1).max())
    margin=.75*cos(pi/44)-radius
    assert not bad and margin>=.15 and 2500<=len(f)<=8000
    o=eco.mesh(k+' | banked juvenile',v.tolist(),f.tolist(),tag,True)
    o.location=center
    me=o.data
    loops=np.empty(len(me.loops),np.int32)
    me.loops.foreach_get('vertex_index',loops)
    indices=loops.reshape(-1,3)
    assert np.all(np.sort(indices,axis=1)==np.sort(f,axis=1))
    order=(indices[:,:,None]==f[:,None,:]).argmax(axis=-1)
    layer=me.uv_layers.new(name='UV0')
    layer.data.foreach_set('uv',uv[np.arange(len(f))[:,None],order].astype('f').ravel())
    for e in me.edges:e.use_edge_sharp=False
    o['source']=sources[k]
    stats[k]=dict(source=sources[k],source_sha256=hashlib.sha256(data).hexdigest(),
                  triangles_before=before,triangles_after=len(f),nonmanifold_edges=int(bad),
                  center_ENU_m=list(center),size_m=np.ptp(v,axis=0).tolist(),radius_m=radius,
                  glass_inradius_m=.75*cos(pi/44),radial_clearance_m=margin,
                  vertical_clearance_m=min(1.755-.495,2.985-1.755)-np.ptp(v[:,2])*.5)
    if k=='B1':
        photos=root/'Docs/Mars/b1/B1_Assets/02_BioLouse_Juvenile'
        stats[k]['references']=[p.relative_to(root).as_posix() for p in sorted(photos.glob('*.jpg'))]

def install():
    import lab3,eco,bpy
    from mathutils import Vector
    import r3
    for k,energy in zip(lab3.keys,(.51,.32,.26,1.65)):
        bs=eco.mats['Specimen'+k].node_tree.nodes['Principled BSDF']
        bs.inputs['Alpha'].default_value=1
        bs.inputs['Emission Strength'].default_value=energy
        bs.inputs['Coat Weight'].default_value=.13
    stores0=lab3.stores
    wall0=lab3.specimen_wall

    def stores():
        # The chamfer limits the shelf end. Re-space the four bays to keep
        # standard cassettes at full size and set the rack further east.
        report=stores0()
        shift=Vector((-.21,-.04,0))
        def slide(a):return tuple(Vector(a)+shift)
        report['spades']=[slide(a) for a in report['spades']]
        for i in range(4):
            for ob in bpy.data.collections['SM_Eco_ProbeSpade'+('@'+str(i+1) if i else '')].objects:
                ob.location+=shift
        r3.pivot('SM_Eco_ProbeSpade',report['spades'][0])
        def move_core(pos):
            return Vector(pos)+Vector((.327-.109*copysign(1,pos[0]-23.966),-.1,0))
        for ob in bpy.data.collections['SM_Eco_ToolRack'].objects:
            if ob.name.startswith('Lab | '):
                ob.location+=shift
            elif ob.name.startswith('Core | '):
                ob.location=move_core(ob.location)
            elif ob.name.startswith('Rack | guide'):
                ob.location=move_core(ob.location)
            elif ob.location.x>22.75:
                ob.location.x=24.293+.765*(ob.location.x-23.966)
                ob.location.y-=.1
                if not ob.name.startswith(('Rack | tie','Rack | stanchion')):
                    ob.scale.x*=.765
            elif ob.name.startswith('Rack | '):
                ob.location.x+=.063
        report['healthy_cores']=[tuple(move_core(q)) for q in report['healthy_cores']]
        edge=24.293-2.289*.765/2
        blade=20.488+3*.558+.221
        # Worst-case diagonal support intervals bound the full approach fan.
        front=11.317-.4565
        clearance=(edge+front-blade-11.808-.017)/sqrt(2)
        assert clearance>0
        stats['rack']=dict(old_center_EN_m=[23.966,11.417],center_EN_m=[24.293,11.317],
                         shelf_left_edge_shift_m=edge-(23.966-2.289/2),
                         spade_shift_EN_m=list(shift)[:2],lateral_gap_increase_m=edge-(23.966-2.289/2)+.21,
                         frontal_blade_gap_m=edge-blade,right_45deg_gap_lower_bound_m=clearance,
                         spare_cores=len(report['healthy_cores']))
        return report

    def wall():
        wall0()
        # The legacy shell had a 663 mm radius. Size the glass and retainers
        # to the required 1500 mm diameter, within the original 1.921 m pitch.
        for i,k in enumerate(lab3.keys):
            x=27.863+i*1.921
            for o in bpy.data.collections['SM_Eco_SpecimenTube'+k].objects:
                if o.name.startswith('Lab | '+k):
                    radius=max(hypot(v.co.x,v.co.y) for v in o.data.vertices)
                    s=max(1,.75/radius)
                    o.scale.x=o.scale.y=s
                elif o.name.startswith('Lab | medium'):
                    o.scale.x=o.scale.y=.736/.645
                elif o.name.startswith(('Lab | coupling','Lab | clamp')):
                    o.location.x=x+copysign(.784,o.location.x-x)
                elif o.name.startswith('Lab | sterile backing'):
                    o.location.y+=.035
    lab3.organism=organism
    lab3.stores=stores
    lab3.specimen_wall=wall
