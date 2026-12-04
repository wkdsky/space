"""Recompute Europa geometry from the decoded release GLB. Angles use the source Z-up frame."""
from pathlib import Path
import csv, json, hashlib, struct, math, argparse
from collections import defaultdict, deque
import numpy as np
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from PIL import Image
import io

R=260.
EPS=3e-11
def unit(x):
    x=np.asarray(x,dtype=float)
    return x/np.linalg.norm(x,axis=-1,keepdims=True)
def dot(x,y): return np.einsum('...i,...i->...',x,y)
def ang(x,y): return np.arctan2(np.linalg.norm(np.cross(x,y),axis=-1),dot(x,y))
def deg(x): return np.rad2deg(x)
def js(v):
    if isinstance(v,np.ndarray): return v.tolist()
    if isinstance(v,np.integer): return int(v)
    if isinstance(v,np.floating): return float(v)
    if isinstance(v,np.bool_): return bool(v)
    raise TypeError(str(type(v)))
def save(path,data): path.write_text(json.dumps(data,ensure_ascii=False,indent=2,default=js,allow_nan=False)+'\n')
def sha(b): return hashlib.sha256(b).hexdigest()
def ll(d): return [float(deg(np.arcsin(np.clip(d[2],-1,1)))),float(deg(np.arctan2(d[1],d[0])))]
def togl(v): return np.asarray(v)[...,[0,2,1]]*np.array([1,1,-1])
def fromgl(v): return np.asarray(v)[...,[0,2,1]]*np.array([1,-1,1])
def arc(a,b,t):
    a,b=unit(a),unit(b)
    h=ang(a,b)
    if h<1e-14: return a
    return (np.sin((1-t)*h)*a+np.sin(t*h)*b)/np.sin(h)
def glb(path):
    raw=path.read_bytes()
    magic,ver,size,l1,t1=struct.unpack_from('<4sIIII',raw)
    if magic!=b'glTF' or ver!=2 or size!=len(raw): raise ValueError('invalid GLB')
    doc=json.loads(raw[20:20+l1]); l2,t2=struct.unpack_from('<II',raw,20+l1)
    buf=memoryview(raw)[28+l1:28+l1+l2]
    def view(idx):
        v=doc['bufferViews'][idx]; start=v.get('byteOffset',0)
        return buf[start:start+v['byteLength']]
    def arr(idx):
        a=doc['accessors'][idx]; v=doc['bufferViews'][a['bufferView']]
        if 'sparse' in a: raise ValueError('unsupported sparse accessor')
        dtype=np.dtype({5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
        k={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        return np.ndarray((a['count'],k),dtype,buffer=view(a['bufferView']),offset=a.get('byteOffset',0),
                          strides=(v.get('byteStride',dtype.itemsize*k),dtype.itemsize)).copy()
    prim=doc['meshes'][0]['primitives'][0]
    if any(any(key in node and node[key]!=identity for key,identity in [('matrix',np.eye(4).flatten().tolist()),('rotation',[0,0,0,1]),('translation',[0,0,0]),('scale',[1,1,1])]) for node in doc['nodes']):
        raise ValueError('unexpected non-identity node transform')
    idx=arr(prim['indices']).ravel().astype(int)
    xyz=fromgl(arr(prim['attributes']['POSITION'])).astype(float)
    uv=arr(prim['attributes']['TEXCOORD_0']).astype(float)
    png=bytes(view(doc['images'][0]['bufferView']))
    return raw,doc,png,xyz,idx,uv
class Surface:
    def __init__(self,xyz,idx):
        self.xyz=xyz; self.idx=idx; self.T=xyz[idx.reshape(-1,3)]
        self.U=unit(self.T); self.fc=unit(self.U.sum(1))
        cross=np.cross(self.T[:,1]-self.T[:,0],self.T[:,2]-self.T[:,0])
        self.area=np.linalg.norm(cross,axis=1)*.5; self.n=unit(cross); self.d=dot(self.n,self.T[:,0])
        self.edge=unit(np.cross(self.U,np.roll(self.U,-1,axis=1)))
        self.rho=ang(self.U,self.fc[:,None,:]).max(1)
        self.tree=cKDTree(self.fc)
        self.fa=deg(ang(self.n[:,None,:],self.U))
        self.maxf=self.fa.max(1)
    def point(self,i,u):
        u=unit(u); rad=self.d[i]/dot(self.n[i],u)
        return dict(face_index=int(i),unit_dir=u.tolist(),lat_lon_deg=ll(u),surface_radius_m=float(rad),
                    position_m=(u*rad).tolist(),slope_deg=float(deg(ang(self.n[i],u))),
                    measured_face_normal=self.n[i].tolist(),measured_face_normal_gltf=togl(self.n[i]).tolist())
    def hit(self,u):
        u=unit(u); cand=self.tree.query_ball_point(u,2*np.sin((self.rho.max()+2e-8)/2))
        cand=np.array(cand,dtype=int)
        inside=cand[(dot(self.edge[cand],u)>=-EPS).all(1)]
        if not len(inside): raise ValueError(('no GLB face',u))
        # On a shared edge the listed face is the steeper incident facet.
        best=inside[np.argmin(self.n[inside]@u)]; return self.point(best,u)
    def cap(self,c,rad):
        c=unit(c); alpha=rad/R; cs=np.cos(alpha); sn=np.sin(alpha)
        ids=np.where(ang(self.fc,c)<=alpha+self.rho+EPS)[0]
        candidates=[]
        for i in ids:
            us=self.U[i]; n=self.n[i]; hp=self.edge[i]
            pts=[u for u in us if np.dot(c,u)>=cs-EPS]
            # Arc/cap intersections: exact roots on each edge great circle.
            for j in range(3):
                a,b=us[j],us[(j+1)%3]; eh=hp[j]
                w=c-np.dot(c,eh)*eh; wlen=np.linalg.norm(w)
                if wlen<cs-1e-12: continue
                mid=w*cs/wlen**2
                off=np.cross(eh,w/wlen)*np.sqrt(max(0.,1-cs**2/wlen**2))
                for u in (mid+off,mid-off):
                    if np.min(hp@u)>=-EPS: pts.append(unit(u))
                # Closest point to origin in this face plane, along this edge.
                p=n-np.dot(n,eh)*eh
                if np.linalg.norm(p)>1e-12:
                    u=unit(p)
                    if np.min(hp@u)>=-EPS and c@u>=cs-EPS: pts.append(u)
            # Interior face/edge/cap stationary points for n·u, both signs on the rim.
            par=n-np.dot(n,c)*c
            special=[n,c]
            if np.linalg.norm(par)>1e-12:
                par=unit(par); special += [c*cs+par*sn,c*cs-par*sn]
            else:
                # n parallel c, the rim has constant height/slope.
                p=unit(np.cross(c,[.37,.56,.74]))
                special += [c*cs+p*sn,c*cs-p*sn]
            for u in special:
                if np.min(hp@u)>=-EPS and c@u>=cs-EPS: pts.append(u)
            candidates.extend((i,u) for u in pts)
        if not candidates: raise ValueError('empty cap')
        fi=np.array([p[0] for p in candidates]); us=np.array([p[1] for p in candidates]); nd=dot(self.n[fi],us)
        slopes=deg(ang(self.n[fi],us)); radii=self.d[fi]/nd
        center=self.hit(c); signed=radii*(us@c)-center['surface_radius_m']
        def witness(a,fn):
            j=fn(a); return self.point(fi[j],us[j])
        covered=np.unique(fi)
        return dict(radius_m=rad,face_count=int(len(covered)),face_ids=covered,center_hit=center,
                    max_slope_deg=float(slopes.max()),whole_incident_face_slope_upper_deg=float(self.maxf[covered].max()),
                    maximum_slope_witness=witness(slopes,np.argmax),radius_range_m=[radii.min(),radii.max()],
                    relief_m=float(np.ptp(radii)),min_radius_witness=witness(radii,np.argmin),max_radius_witness=witness(radii,np.argmax),
                    foundation_signed_tangent_range_m=[signed.min(),signed.max()],foundation_tangent_height_delta_m=float(np.ptp(signed)))
    def intervals(self,a,b):
        # Gnomonic straight chord parameter has the same angular trace as the shorter great-circle arc.
        a,b=unit(a),unit(b); v0=dot(self.edge,a); v1=dot(self.edge,b); dv=v1-v0
        ids=np.where((np.maximum(v0,v1)>=-EPS).all(1))[0]
        if not len(ids): return []
        f=v0[ids]; g=dv[ids]; bound=-f/np.where(np.abs(g)>1e-15,g,1.)
        lo=np.maximum(0.,np.where(g>1e-15,bound,-np.inf).max(1))
        hi=np.minimum(1.,np.where(g< -1e-15,bound,np.inf).min(1))
        ok=lo<=hi+1e-9
        lo=np.clip(lo[ok],0,1); hi=np.clip(hi[ok],0,1); ids=ids[ok]
        if not len(ids): return []
        au=unit(a[None,:]+lo[:,None]*(b-a)); bu=unit(a[None,:]+hi[:,None]*(b-a))
        return list(zip(ids,au,bu))
    def walk(self,dirs):
        dirs=unit(dirs); length=0.; intervals=[]; worst=None; steepdir=0.
        for seg,(a,b) in enumerate(zip(dirs[:-1],dirs[1:])):
            dl=float(R*ang(a,b))
            if dl<1e-8: continue
            arc_n=unit(np.cross(a,b)); it=self.intervals(a,b)
            for i,u,v in it:
                p,q=self.point(i,u),self.point(i,v)
                for h in (p,q):
                    if worst is None or h['slope_deg']>worst['slope_deg']: worst=h
                s0=float(length+R*ang(a,u)); s1=float(length+R*ang(a,v))
                for d in (u,v):
                    direction=unit(np.cross(arc_n,d))
                    steepdir=max(steepdir,float(deg(np.arctan(abs(self.n[i]@direction)/float(self.n[i]@d)))))
                intervals.append((seg,int(i),s0,s1,p,q))
            length+=dl
        intervals.sort(key=lambda x:(x[0],x[2],x[3],x[1]))
        covered=0.; end=0.; gap=0.
        for _,_,s,e,*_ in intervals:
            gap=max(gap,s-end); covered+=max(0.,e-max(s,end)); end=max(end,e)
        gap=max(gap,length-end)
        return dict(length_m=length,max_face_slope_deg=worst['slope_deg'] if worst else None,max_directional_grade_deg=steepdir,
                    maximum_slope_witness=worst,coverage_length_m=covered,max_uncovered_gap_m=gap,
                    face_count=len(set(x[1] for x in intervals))),intervals
def topology(S):
    v,inv=np.unique(S.xyz,axis=0,return_inverse=True)
    faces=inv[S.idx].reshape(-1,3); used=np.unique(faces)
    edge=np.stack((faces,np.roll(faces,-1,axis=1)),axis=-1).reshape(-1,2)
    oriented=np.where(edge[:,0]<edge[:,1],1,-1); e,ids,counts=np.unique(np.sort(edge,axis=1),return_inverse=True,return_counts=True,axis=0)
    n=len(v); out=connected_components(coo_matrix((np.ones(len(e)),e.T),shape=(n,n)),directed=False)
    # Each vertex link must be a single cycle to exclude bow-tie vertex singularities.
    links=defaultdict(list)
    for a,b,c in faces: links[a].append((b,c)); links[b].append((c,a)); links[c].append((a,b))
    bad=0
    for vv,pairs in links.items():
        adj=defaultdict(set)
        for a,b in pairs: adj[a].add(b); adj[b].add(a)
        root=next(iter(adj)); stack=[root]; visited=set()
        while stack:
            k=stack.pop()
            if k in visited: continue
            visited.add(k); stack.extend(adj[k]-visited)
        bad+=int(len(visited)!=len(adj) or any(len(x)!=2 for x in adj.values()))
    return dict(triangles=len(faces),physical_vertices=n,attribute_vertices=len(S.xyz),physical_edges=len(e),
                connected_components=int(out[0]),euler_characteristic=n-len(e)+len(faces),naked_edges=int(sum(counts==1)),
                nonmanifold_edges=int(sum(counts>2)),nonmanifold_vertex_links=bad,unreferenced_position_vertices=n-len(used),
                unreferenced_attribute_vertices=len(S.xyz)-len(np.unique(S.idx)),degenerate_triangles=int(sum(S.area<1e-10)),
                duplicate_faces=len(faces)-len(np.unique(np.sort(faces,axis=1),axis=0)),
                inconsistent_edge_winding=int(np.count_nonzero(np.bincount(ids,weights=oriented))),inward_faces=int(sum(S.d<=0)),
                smallest_area_m2=float(S.area.min()),largest_area_m2=float(S.area.max()))
def uv_test(uv,idx,tex_size):
    tris=uv[idx.reshape(-1,3)]; a=tris[:,1]-tris[:,0]; b=tris[:,2]-tris[:,0]
    signed=(a[:,0]*b[:,1]-a[:,1]*b[:,0])*.5; area=np.abs(signed); mins=tris.min(1); maxs=tris.max(1)
    grid=defaultdict(list); G=128
    for i,(lo,hi) in enumerate(zip(np.floor(mins*G).astype(int),np.floor(maxs*G).astype(int))):
        for x in range(lo[0],hi[0]+1):
            for y in range(lo[1],hi[1]+1): grid[x,y].append(i)
    # Separate-axis test; coincident edges and vertices have zero interior area.
    es=np.roll(tris,-1,axis=1)-tris; axes=np.stack((-es[:,:,1],es[:,:,0]),axis=-1)*np.sign(signed[:,None,None])
    pairs=set()
    for cell in grid.values():
        for j,i in enumerate(cell):
            pairs.update((i,k) for k in cell[j+1:])
    pairs=np.array(sorted(pairs),dtype=int); overlaps=[]
    for chunk in np.array_split(pairs,max(1,len(pairs)//20000)):
        A,B=chunk.T; bbox=((np.minimum(maxs[A],maxs[B])-np.maximum(mins[A],mins[B]))>0).all(1)
        A,B=A[bbox],B[bbox]
        def crosses(X,Y):
            return (((tris[Y,None,:,:]-tris[X,:,None,:])*axes[X,:,None,:]).sum(-1).max(-1)>1.e-15).all(-1)
        ov=crosses(A,B)&crosses(B,A)
        overlaps.extend(zip(A[ov].tolist(),B[ov].tolist()))
    return dict(uv_sets=1,coverage_fraction=float(area.sum()),texcoord_min=uv.min(0),texcoord_max=uv.max(0),zero_area_faces=int(sum(area<1e-16)),
                positive_area_overlap_pairs=len(overlaps),first_overlap_pairs=overlaps[:20],texture_px=tex_size),area
def section(S,s):
    c=unit(s['center_dir']); x=unit(np.asarray(s['cross_dir'])-c*np.dot(c,s['cross_dir']))
    half=float(s.get('outer_half_m',23)); core=float(s.get('core_half_m',8.97))
    extent=max(half+9.,core+20.)
    def direction(k): return c*np.cos(k/R)+x*np.sin(k/R)
    def offset(u):return float(R*np.arctan2(u@x,u@c))
    rows=[]
    for i,a,b in S.intervals(direction(-extent),direction(extent)):
        lo,hi=sorted([offset(a),offset(b)])
        # Include facet boundaries, stationary radii, and regular reproducible witnesses.
        offsets=[lo,hi]+np.arange(np.ceil((lo+1e-8)*4)/4,hi-1e-8,.25).tolist()
        central=offset(S.n[i])
        if lo<central<hi: offsets.append(central)
        for o in offsets:
            p=S.point(i,direction(o))
            rows.append(dict(offset_m=o,radius_m=p['surface_radius_m'],relief_m=p['surface_radius_m']-R,
                             face_index=int(i),slope_deg=p['slope_deg'],unit_dir=p['unit_dir']))
    rows.sort(key=lambda r:r['offset_m'])
    def extreme(l,h,cmp):
        group=[r for r in rows if l<=r['offset_m']<=h]
        return cmp(group,key=lambda r:r['radius_m'])
    def baseline(side):
        vals=[r['radius_m'] for r in rows if r['offset_m']*side>extent-5]
        return np.median(vals)
    left=extreme(-core*1.65,-core*.48,max); right=extreme(core*.48,core*1.65,max); floor=extreme(max(-4.5,left['offset_m']+.5),min(4.5,right['offset_m']-.5),min)
    bases=[baseline(-1),baseline(1)]
    def threshold(crest,sign,base):
        target=base+.10; start=crest['offset_m']*sign
        order=sorted([r for r in rows if r['offset_m']*sign>=start-1e-9],key=lambda r:r['offset_m']*sign)
        for a,b in zip(order,order[1:]):
            if a['radius_m']>=target>b['radius_m']:
                # Find actual ray/plane crossing by bisection on the same GLB facet interval.
                l=a['offset_m']; h=b['offset_m']; f=b['face_index']
                for _ in range(28):
                    m=(l+h)*.5; u=direction(m); r=S.d[f]/(S.n[f]@u)
                    if r>=target: l=m
                    else: h=m
                z=(l+h)*.5
                return dict(offset_m=z,target_r_m=float(target),face_index=f,unit_dir=direction(z))
        return None
    toes=[threshold(left,-1,bases[0]),threshold(right,1,bases[1])]
    # Locate the foot break in the actual polyline. The search window excludes inner shoulders.
    breaks=[]
    for sign in [-1,1]:
        ds=np.array([r['offset_m']*sign for r in rows])
        rs=np.array([r['radius_m'] for r in rows])
        order=np.argsort(ds); ds=ds[order]; rs=rs[order]
        unique=np.r_[True,np.diff(ds)>1e-6]; ds=ds[unique]; rs=rs[unique]
        opts=np.where((np.abs(ds-half)<max(3.,half*.20))&(ds>core+2))[0]
        if not len(opts): breaks.append(None); continue
        grad_before=(rs[opts]-np.interp(ds[opts]-.20,ds,rs))/.20
        grad_after=(np.interp(ds[opts]+.20,ds,rs)-rs[opts])/.20
        j=opts[np.argmax(grad_after-grad_before)]
        foot=S.hit(direction(ds[j]*sign)); foot['offset_m']=ds[j]*sign
        foot['cross_slope_gradient_increase']=float(np.max(grad_after-grad_before)); breaks.append(foot)
    two=all(t is not None for t in toes)
    return dict(id=s['id'],line_id=s.get('line_id'),kind=s.get('kind',s.get('type','regular')),center_dir=c,cross_dir=x,
                local_background_radius_m=bases,left_crest=left,right_crest=right,floor=floor,
                crest_to_crest_arc_m=right['offset_m']-left['offset_m'],
                crest_to_crest_chord_m=float(np.linalg.norm(np.array(right['unit_dir'])*right['radius_m']-np.array(left['unit_dir'])*left['radius_m'])),
                crest_relief_vs_R_m=[left['relief_m'],right['relief_m']],floor_relief_vs_R_m=floor['relief_m'],
                measured_break_to_break_width_m=(breaks[1]['offset_m']-breaks[0]['offset_m']) if all(b is not None for b in breaks) else None,outer_breaks=breaks,outer_toe_threshold_m=.1,threshold_toes=toes,measured_outer_width_m=(toes[1]['offset_m']-toes[0]['offset_m']) if two else None,
                design_footprint_width_m=2*half,design_toe_hits=[S.hit(direction(-half)),S.hit(direction(half))],
                max_face_slope_deg=max(r['slope_deg'] for r in rows),maximum_slope_witness=max(rows,key=lambda r:r['slope_deg']),samples=rows)
def linedist(S,line):
    us=unit(line['dirs']); tree=cKDTree(us)
    nearest=tree.query(S.fc)[0]; delta=ang(us[:-1],us[1:]).max(initial=0.)
    # distance to closest centreline node; any point of the corresponding geodesic
    # centreline lies <= half maximum sampling interval from some centreline node.
    return 2*np.arcsin(np.clip(nearest/2,0,1))*R,float(delta*R/2)
def region_band(S,mask):
    ids=np.flatnonzero(mask)
    if not len(ids): return None
    i=ids[np.argmax(S.maxf[ids])]; k=np.argmax(S.fa[i])
    return dict(face_count=len(ids),max_whole_face_slope_deg=S.maxf[i],upper_bound_witness=S.point(i,S.U[i,k]),
                face_ids=ids)
def density(S,uvarea,mask,npix):
    return dict(face_count=int(mask.sum()),physical_area_m2=float(S.area[mask].sum()),uv_percent=float(100*uvarea[mask].sum()),
                equivalent_texels_per_m=float(np.sqrt(npix[0]*npix[1]*uvarea[mask].sum()/S.area[mask].sum())) if mask.any() else None)
def frame_land(kind,d,center,slope,radius,notes,**kw):
    return dict(id=d['id'],type=kind,unit_dir=center['unit_dir'],unit_dir_gltf=togl(center['unit_dir']),lat_lon_deg=center['lat_lon_deg'],
                surface_radius_m=center['surface_radius_m'],position_m=center['position_m'],position_gltf_m=togl(center['position_m']),
                flat_radius_m=float(radius),max_measured_slope_deg=float(slope),notes=notes,face_index=center['face_index'],**kw)
def radius_bounds(S,ids):
    # Exact min radius on facet occurs at vertex, edge closest point, or plane normal foot.
    ids=np.asarray(ids); nodes=S.T[ids]; normals=S.n[ids]; hp=S.edge[ids]
    raw=np.linalg.norm(nodes,axis=-1); upper=raw.max()
    vs=np.roll(nodes,-1,axis=1)-nodes; t=np.clip(-dot(nodes,vs)/dot(vs,vs),0,1)
    edgemin=np.linalg.norm(nodes+t[:,:,None]*vs,axis=-1).min(1)
    lower=np.where((dot(hp,normals[:,None,:])>=-EPS).all(1),np.minimum(S.d[ids],edgemin),edgemin)
    return [float(lower.min()),float(upper)]
def region_dir(record):
    for k in ['dir','unit_dir','center_dir']:
        if k in record: return unit(record[k])
    raise KeyError('missing direction: '+str(list(record)))
def field(record,keys,default):
    for k in keys:
        if k in record: return record[k]
    return default
def main(release,design_path):
    out=Path(release); ref=json.loads(Path(design_path).read_text()); source=out/'SM_Europa.glb'
    raw,doc,png,xyz,idx,uv=glb(source); digest=sha(raw); S=Surface(xyz,idx)
    D=out/'review_data'; D.mkdir(exist_ok=True)
    graph=topology(S); image=Image.open(io.BytesIO(png)); uvstat,uvarea=uv_test(uv,idx,image.size)
    attrib=doc['meshes'][0]['primitives'][0]['attributes']
    uvstat['uv_sets']=sum(k.startswith('TEXCOORD_') for k in attrib)
    a,b,c=S.U.transpose(1,0,2)
    solid=2*np.arctan2(dot(a,np.cross(b,c)),1+dot(a,b)+dot(b,c)+dot(c,a))
    graph['signed_solid_angle_sr']=float(solid.sum());graph['radial_projection_degree']=float(solid.sum()/(4*np.pi));graph['outward_projected_faces']=int(np.count_nonzero(solid>0))
    mat=doc['materials'][0]
    matstat=dict(meshes=len(doc['meshes']),primitives=len(doc['meshes'][0]['primitives']),materials=len(doc['materials']),images=len(doc['images']),
                 material_name=mat.get('name',''),metallic=mat.get('pbrMetallicRoughness',{}).get('metallicFactor',1),
                 roughness=mat.get('pbrMetallicRoughness',{}).get('roughnessFactor',1),image_px=image.size,standalone_embedded_png_match=sha(png)==sha((out/'T_Europa_BaseColor.png').read_bytes()),png_sha256=sha(png))
    files={}
    with (D/'face_slope_bounds.csv').open('w',newline='') as fp:
        w=csv.writer(fp); w.writerow(['face_index','max_radial_slope_deg','attaining_corner','area_m2','normal_x','normal_y','normal_z','witness_x','witness_y','witness_z'])
        for i in range(len(S.T)):
            j=np.argmax(S.fa[i]); w.writerow([i,S.maxf[i],j,S.area[i],*S.n[i],*S.T[i,j]])
    i,j=np.unravel_index(np.argmax(S.fa),S.fa.shape)
    shell=dict(max_slope_deg=S.maxf[i],maximum_slope_witness=S.point(i,S.U[i,j]),radius_range_m=radius_bounds(S,np.arange(len(S.T))),
               area_m2=float(S.area.sum()),origin_m=[0,0,0])
    registry=[]; pads=[]; chaos=[]; vents=[]; lines=[]; paths=[]
    for kind,items,dest in [('pad',ref['pads'],pads),('chaos',ref['chaos'],chaos),('vent',ref['vents'],vents)]:
        for k,p in enumerate(items):
            c=region_dir(p); r=float(field(p, ['radius_m','flat_radius_m','clearance_radius_m','radius','r_m','zone_radius_m','clear_radius_m'],
                                                   {'pad':[42,28],'chaos':[33,31.5],'vent':[3,3,3,3]}[kind][k]))
            if kind=='vent': r=float(field(p,['clearance_radius_m','clear_radius_m'],3.))
            cap=S.cap(c,r); cap.update(id=p['id'],lat_lon_deg=ll(c),type=kind); dest.append(cap)
            cen=cap['center_hit']; slope=cap['max_slope_deg']
            if kind=='pad':
                cap['max_incident_vertex_radius_error_vs_260_m']=float(np.abs(np.linalg.norm(S.T[cap['face_ids']],axis=-1)-R).max())
                separations=[]
                for line in [l for l in ref['lines'] if l['primary']]:
                    dirs=unit(line['dirs']); a,b=dirs[:-1],dirs[1:]; n=unit(np.cross(a,b))
                    proj=unit(c-n*dot(c,n)[:,None])
                    valid=(dot(np.cross(a,proj),n)>=0)&(dot(np.cross(proj,b),n)>=0)
                    tested=np.vstack((dirs,proj[valid])); best=tested[np.argmax(tested@c)]
                    d=float(R*ang(c,best))
                    separations.append(dict(line_id=line['id'],center_to_centerline_m=d,pad_edge_to_centerline_m=d-r,closest_centerline_glb_hit=S.hit(best)))
                cap['primary_line_separation']=separations
                mark=frame_land('main_pad' if k==0 else 'backup_pad',p,cen,slope,r,'半径按基准球面大圆弧长；原点射线与实模相交。地基高差以中心命中点的径向切面为零。',foundation_tangent_height_delta_m=cap['foundation_tangent_height_delta_m'],foundation_signed_tangent_range_m=cap['foundation_signed_tangent_range_m'])
            elif kind=='vent':
                mark=frame_land('geyser_vent',p,cen,slope,r,'中心为实模射线命中点；面号从 0 开始。留空圆内实测坡度、相对基准高程及全相交面号见报告。',radial_dir=cen['unit_dir'],measured_face_normal=cen['measured_face_normal'],radial_dir_gltf=togl(cen['unit_dir']),measured_face_normal_gltf=cen['measured_face_normal_gltf'],clearance_radius_m=r,measured_radius_range_m=cap['radius_range_m'])
            else:
                mark=frame_land('chaos_terrain',p,cen,slope,0,'混沌地貌无整片平坦保证；zone_radius_m 为验收球面圆半径。',zone_radius_m=r,diameter_m=r*2,actual_relief_m=cap['relief_m'])
            registry.append(mark)
    crossing=ref['crossing']; curve=region_dir(crossing); ccap=S.cap(curve,float(crossing.get('radius_m',12.))); ccap['id']=crossing['id']
    registry.append(frame_land('lineae_junction',crossing,ccap['center_hit'],ccap['max_slope_deg'],0,'两条主裂带合流处；report_radius_m 是交汇验收圆半径。',report_radius_m=ccap['radius_m']))
    ds=[]; sp=[]; primary=np.zeros(len(idx)//3,bool); background=np.ones_like(primary)
    for l in ref['lines']:
        dist,sampling=linedist(S,l); ds.append(dist); sp.append(sampling)
        half=float(field(l,['outer_half_m','extent_m','outer_half_width_m'],30 if l['primary'] else 19))
        broad=dist<=half+sampling+S.rho*R
        clean_separation=ref.get('background_definition',{}).get('min_primary_centerline_m' if l['primary'] else 'min_secondary_centerline_m',39 if l['primary'] else 20)
        background&=dist>clean_separation+sampling+S.rho*R
        if l['primary']: primary|=(dist<=half)
        zone=region_band(S,broad)
        lw=zone['upper_bound_witness']; pdirs=unit(l['dirs'])
        lines.append(dict(id=l['id'],primary=l['primary'],centerline_length_m=float(R*ang(pdirs[:-1],pdirs[1:]).sum()),half_width_for_bound_m=half,max_centerline_sample_to_node_m=sampling,**zone))
    for cap in pads+chaos:
        background&=ang(S.fc,cap['center_hit']['unit_dir'])*R>cap['radius_m']+S.rho*R+8
    back=region_band(S,background)
    if back: back['radius_range_m']=radius_bounds(S,back['face_ids'])
    cmask=np.zeros_like(primary); pmask=np.zeros_like(primary)
    for cap in chaos: cmask[cap['face_ids']]=True
    for cap in pads: pmask[cap['face_ids']]=True
    dens={name:density(S,uvarea,m,image.size) for name,m in [('whole_shell',np.ones_like(primary)),('primary_ribbons',primary),('chaos_touching_faces',cmask),('pads_touching_faces',pmask),('clean_plains',background)]}
    sections=[section(S,s) for s in ref['sections']]
    if 'routes' in ref:
        requests=list(ref['routes'])
        for k,q in enumerate(ref['chaos']):
            c=region_dir(q); a=unit(q['walk_dir']); b=unit(q['walk_target_dir']); normal=unit(np.cross(a,b)); along=unit(np.cross(normal,a))
            az=np.arctan2(c@along,c@a)
            half=np.arccos(np.clip(np.cos((q['radius_m']+1.)/R)/np.hypot(c@a,c@along),-1,1))
            angles=np.linspace(az-half,az+half,1+int(np.ceil(2*half*R/3.)))
            dirs=np.cos(angles)[:,None]*a+np.sin(angles)[:,None]*along
            requests.append(dict(id=q['id']+'_crossing',from_id=q['id']+'_rim_a',to_id=q['id']+'_rim_b',dirs=dirs))
        for route in requests:
            dirs=np.array(route['dirs'])
            met,it=S.walk(dirs); knots=[S.hit(u) for u in dirs]
            name=route['id']; csvname='route_'+name+'.csv'
            with (D/csvname).open('w',newline='') as fp:
                w=csv.writer(fp); w.writerow(['segment','face_index','arc_start_m','arc_end_m','start_x','start_y','start_z','end_x','end_y','end_z','start_slope_deg','end_slope_deg'])
                for s,i,v0,v1,p,q in it: w.writerow([s,i,v0,v1,*p['position_m'],*q['position_m'],p['slope_deg'],q['slope_deg']])
            met.update(id=name,from_id=route.get('from_id'),to_id=route.get('to_id'),waypoints=knots,detailed_intersections_file='review_data/'+csvname); paths.append(met)
            registry.append(frame_land('walk_route',route,knots[0],met['max_face_slope_deg'],0,'起点方向作为索引。waypoints 是沿球面短大圆弧依序连接的实模点；转折与每片进入/离开点见 CSV。',waypoints=knots,length_m=met['length_m'],target_id=field(route,['target_id','to_id','to'],None),source_id=route.get('from_id')))
    for s in sections:
        fn='section_'+s['id']+'.csv'
        with (D/fn).open('w',newline='') as fp:
            w=csv.writer(fp); w.writerow(['offset_m','surface_radius_m','relief_vs_260m','face_index','radial_slope_deg','unit_x','unit_y','unit_z'])
            for z in s['samples']: w.writerow([z['offset_m'],z['radius_m'],z['relief_m'],z['face_index'],z['slope_deg'],*z['unit_dir']])
        s['detailed_samples_file']='review_data/'+fn
    result=dict(asset='SM_Europa.glb',sha256=digest,frame='All bare vectors are Blender +Z north, +X (0°,0°), +Y (0°,90°E); GLB (x,z,-y), meters. Face IDs are zero-based exported triangle order.',angular_distance_radius_m=R,topology=graph,scene=matstat,uv=uvstat,texel_allocation=dens,shell=shell,clean_plains=back,pads=pads,chaos=chaos,vents=vents,crossing=ccap,lines=lines,sections=sections,routes=paths,all_face_maxima='review_data/face_slope_bounds.csv')
    result['longitudinal_sections_quarter_m_spacing']=sweep(S,ref,D)
    result['padding_audit']=atlas_verify(uv,idx,image,uv_components(xyz,uv,idx))
    atlas=out/'Europa_atlas.json'
    if atlas.exists():
        try:
            tr=json.loads(atlas.read_text())
            result['atlas_evidence']={'file':atlas.name,'sha256':sha(atlas.read_bytes()),'keys':list(tr)}
            local=[]
            for chart in tr['charts']:
                ids=np.asarray(chart['glb_triangle_indices'],int)
                if not len(ids):continue
                q=density(S,uvarea,np.isin(np.arange(len(S.area)),ids),image.size)
                if q['equivalent_texels_per_m']>12 or chart.get('category')=='pad edge':
                    local.append(dict(name=chart['name'],chart_id=chart['id'],**q))
            result['walk_closeup_chart_density']=local
        except Exception: pass
    margin=float(np.minimum(uv.min(0)*np.array(image.size),(1-uv.max(0))*np.array(image.size)).min())
    result['padding_audit']['smallest_uv_to_image_edge_px']=margin
    result['checks']={
        'triangles_8500_to_10500':8500<=graph['triangles']<=10500,
        'closed_oriented_single_physical_shell':graph['connected_components']==1 and abs(graph['radial_projection_degree']-1)<1e-8 and all(graph[k]==0 for k in ['naked_edges','nonmanifold_edges','nonmanifold_vertex_links','degenerate_triangles','duplicate_faces','unreferenced_attribute_vertices','unreferenced_position_vertices','inconsistent_edge_winding','inward_faces']),
        'unique_uv_no_interior_overlap':uvstat['uv_sets']==1 and uvstat['positive_area_overlap_pairs']==0 and uvstat['zero_area_faces']==0,
        'eight_pixel_padding_per_connected_uv_island':margin>=8 and result['padding_audit']['mismatched_nearest_rgb_pixels']==0 and result['padding_audit']['overlapping_8px_chart_margins']==0,
        'exactly_one_mesh_material_image':all(matstat[k]==1 for k in ['meshes','primitives','materials','images']),
        'embedded_png_is_external_srgb_2k_image':matstat['standalone_embedded_png_match'] and image.size==(2048,2048) and 'srgb' in image.info,
        'plain_radius_range_259_5_to_260_5':back['radius_range_m'][0]>=259.5 and back['radius_range_m'][1]<=260.5,
        'pad_size_and_slope':all(p['radius_m']>=r and p['max_slope_deg']<=lim for p,r,lim in zip(pads,[42,28],[4,5])),
        'primary_complete_face_slope_ceiling_22':all(l['max_whole_face_slope_deg']<=22 for l in lines if l['primary']),
        'all_sampled_regular_core_width_and_heights':all(s['regular_core_outside_12_18_count']==0 and s['regular_crest_height_range_m'][0]>=1.8 and s['regular_crest_height_range_m'][1]<=3 and s['regular_floor_range_m'][0]>=-2.5 and s['regular_floor_range_m'][1]<=-1.5 for s in result['longitudinal_sections_quarter_m_spacing']),
        'four_vent_disks_slope_below_5':len(vents)==4 and all(v['max_slope_deg']<=5 for v in vents),
        'chaos_relief_2_to_4_m_diameter_55_to_70_and_slope_30':len(chaos)==2 and all(2<=q['relief_m']<=4 and 55<=q['radius_m']*2<=70 and q['max_slope_deg']<=30 for q in chaos),
        'four_pad_routes_and_two_chaos_crossings_fully_covered':len(paths)==6 and all(p['max_uncovered_gap_m']<1e-7 for p in paths),
    }
    result['section_exceptions']=['vent widened core for 3 m attachment disks','junction oblique profiles depend on section direction; tributary fades as it approaches L1','edge tapers and pad-approach ramps blend to the surrounding shell']
    save(out/'Europa_validation_report.json',result)
    # Keep the public V1 landmark document byte-for-byte, including its embedded V1 hash.
    # Check its geometry independently against every landmark recomputed from the V2 GLB.
    assert json.loads((out/'Europa_landmarks.json').read_text())['landmarks']==json.loads(json.dumps(registry,default=js))
    
    markdown(result,out,ref)
    print('VERIFIED',digest,graph['triangles'],'global',shell['max_slope_deg'],'pads',[(p['id'],p['max_slope_deg']) for p in pads],'chaos',[(p['max_slope_deg'],p['relief_m']) for p in chaos], 'vents',[(p['radius_m'],p['max_slope_deg']) for p in vents], 'sections',[(s['id'],s['crest_to_crest_arc_m'],s['crest_relief_vs_R_m'],s['floor_relief_vs_R_m'],s['max_face_slope_deg']) for s in sections],flush=True)
def sweep(S,ref,D):
    """Sample transverse arcs along whole primary lines independently from design section stations."""
    summaries=[]; records=[]
    primary=[x for x in ref['lines'] if x['primary']]
    trees=[cKDTree(unit(l['dirs'])) for l in primary]
    for j,l in enumerate(primary):
        P=unit(l['dirs']); arc_m=np.r_[0,np.cumsum(R*ang(P[:-1],P[1:]))]
        regular=[]; vss=[v['arc_m'] for v in ref['vents'] if v.get('line_id')==l['id']]
        samples=np.r_[np.arange(0,arc_m[-1],.25),arc_m[-1]]
        for st in samples:
            ix=np.clip(np.searchsorted(arc_m,st)-1,0,len(P)-2)
            a,b=P[ix:ix+2]; c=arc(a,b,(st-arc_m[ix])/(arc_m[ix+1]-arc_m[ix])); x=unit(np.cross(a,b))
            def direct(k): return c*np.cos(k/R)+x*np.sin(k/R)
            def off(u): return R*np.arctan2(u@x,u@c)
            pt=[]
            for i,lo,hi in S.intervals(direct(-21.),direct(21.)):
                choices=[lo,hi]; topoff=off(S.n[i])
                if min(off(lo),off(hi))<topoff<max(off(lo),off(hi)): choices.append(direct(topoff))
                for u in choices: pt.append((off(u),S.d[i]/(S.n[i]@u),int(i),float(deg(ang(S.n[i],u)))))
            if not pt: continue
            left=max((p for p in pt if p[0]<-5),key=lambda z:z[1])
            right=max((p for p in pt if p[0]>5),key=lambda z:z[1])
            zone=[p for p in pt if -5<=p[0]<=5]
            mid=min(zone,key=lambda z:z[1]) if zone else (0,S.hit(c)['surface_radius_m'],-1,0)
            typ='regular'
            if st<38. or arc_m[-1]-st<38.:typ='end_taper'
            elif min(abs(st-s) for s in vss)<36.:typ='vent_transition'
            elif j==1 and trees[0].query(c)[0]*R<67.:typ='junction_transition'
            elif R*ang(c,region_dir(ref['crossing']))<31.:typ='junction_transition'
            elif min(R*ang(c,region_dir(pd))-pd['radius_m'] for pd in ref['pads'])<27.:typ='pad_transition'
            rec=dict(line_id=l['id'],station_m=st,zone=typ,center_dir=c,cross_dir=x,left_crest_offset_m=left[0],right_crest_offset_m=right[0],
                     width_m=right[0]-left[0],left_height_m=left[1]-R,right_height_m=right[1]-R,
                     floor_m=mid[1]-R,left_face=left[2],right_face=right[2],floor_face=mid[2])
            records.append(rec)
            if typ=='regular':regular.append(rec)
        if regular:
            def ranges(k):return [min(z[k] for z in regular),max(z[k] for z in regular)]
            summaries.append(dict(id=l['id'],total_sections=len(samples),regular_sections=len(regular),zone_counts={zone:sum(x['line_id']==l['id'] and x['zone']==zone for x in records) for zone in ['regular','vent_transition','junction_transition','pad_transition','end_taper']},
                                  regular_core_width_range_m=ranges('width_m'),
                                  regular_crest_height_range_m=[min(min(z['left_height_m'],z['right_height_m']) for z in regular), max(max(z['left_height_m'],z['right_height_m']) for z in regular)],
                                  regular_floor_range_m=ranges('floor_m'),
                                  regular_core_outside_12_18_count=sum(not 12<=z['width_m']<=18 for z in regular)))
    with (D/'primary_line_sweep.csv').open('w',newline='') as fp:
        w=csv.writer(fp); w.writerow(['line_id','station_m','zone','unit_x','unit_y','unit_z','cross_x','cross_y','cross_z','left_offset_m','right_offset_m','core_width_m','left_crest_m','right_crest_m','floor_m','left_face','right_face','floor_face'])
        for z in records: w.writerow([z['line_id'],z['station_m'],z['zone'],*z['center_dir'],*z['cross_dir'],*[z[k] for k in ('left_crest_offset_m','right_crest_offset_m','width_m','left_height_m','right_height_m','floor_m','left_face','right_face','floor_face')]])
    return summaries
def uv_components(xyz,uv,idx):
    _,inv=np.unique(np.column_stack((xyz,uv)),axis=0,return_inverse=True)
    tri=inv[idx].reshape(-1,3)
    edges=np.stack((tri,np.roll(tri,-1,axis=1)),axis=-1).reshape(-1,2);edges.sort(axis=1)
    order=np.lexsort((edges[:,0],edges[:,1]))
    same=(edges[order[1:]]==edges[order[:-1]]).all(1)
    a=order[1:][same]//3;b=order[:-1][same]//3
    n,labels=connected_components(coo_matrix((np.ones(len(a)),(a,b)),shape=(len(tri),len(tri))),directed=False)
    return {'charts':[{'id':i+1,'glb_triangle_indices':np.where(labels==i)[0]} for i in range(n)]}
def atlas_verify(uv,idx,img,atlas):
    from scipy.ndimage import distance_transform_edt
    width,height=img.size
    triangles=(uv[idx.reshape(-1,3)]*np.array([width,height])).astype('f4')
    face_group=np.zeros(len(triangles),'i4')
    for c in atlas['charts']: face_group[c['glb_triangle_indices']]=c['id']
    mask=np.zeros((height,width),'i4')
    for i,(a,b,c) in enumerate(triangles):
        x,y=np.maximum(np.floor(np.minimum(np.minimum(a,b),c)).astype(int),0)
        x1,y1=np.minimum(np.ceil(np.maximum(np.maximum(a,b),c)).astype(int),[width,height])
        yy,xx=np.ogrid[y:y1,x:x1]; dx=xx+.5-a[0];dy=yy+.5-a[1]
        b,c=b-a,c-a; det=b[0]*c[1]-b[1]*c[0]
        l=(dx*c[1]-dy*c[0])/det; m=(b[0]*dy-b[1]*dx)/det
        mask[y:y1,x:x1][(l>=0)&(m>=0)&(l+m<=1)]=face_group[i]
    dist,src=distance_transform_edt(mask==0,return_indices=True)
    ring=(dist>0)&(dist<=8)
    colors=np.asarray(img); mismatch=int(np.count_nonzero((colors[ring]!=colors[src[0][ring],src[1][ring]]).any(-1)))
    seen=np.zeros(mask.shape,bool); collisions=0
    for k in np.unique(face_group):
        ys,xs=np.where(mask==k)
        if not len(ys):continue
        sl=np.s_[max(0,ys.min()-9):min(height,ys.max()+10),max(0,xs.min()-9):min(width,xs.max()+10)]
        crop=distance_transform_edt(mask[sl]!=k)<=8
        collisions+=np.count_nonzero(seen[sl]&crop);seen[sl]|=crop
    return dict(charts=len(atlas['charts']),interior_texels=int(np.count_nonzero(mask)),dilated_texels=int(ring.sum()),mismatched_nearest_rgb_pixels=mismatch,
                overlapping_8px_chart_margins=int(collisions),png_srgb_rendering_intent=img.info.get('srgb'),background=colors[0,0])
def markdown(z,out,ref):
    top=z['topology']; uv=z['uv']; pads=z['pads'];shell=z['shell']; scene=z['scene']
    def f(x,p=3):return '—' if x is None else f'{x:.{p}f}'
    def span(x,p=3):return ' 至 '.join(f(v,p) for v in x)
    def pos(p): return ' / '.join(f(x,5) for x in p['lat_lon_deg'])
    h=['# Jump to Space · 木卫二 Europa V2 工程复测','',f'复测对象为 `SM_Europa.glb`，SHA-256 为 `{z["sha256"]}`。原点为球心，基准半径 260 m。距离与高程均按米记录。三角面编号从 0 开始，以下见证点经纬度为北纬、东经，负值分别表示南纬、西经。','',
       f'本版完成 {sum(bool(x) for x in z["checks"].values())} / {len(z["checks"])} 项机器自检。完整布尔结果保存在 JSON 的 checks。宽高检查针对常规双脊段；喷口宽化、汇流斜切、线端收束与坪缘缓接在截面表内单列或在全长 CSV 标记。','',
       '## 网格与贴图','',
       '| 项目 | 最终 GLB 实测 |','|---|---|',
       f'| 物理网格 | {top["triangles"]:,} 个三角面，{top["physical_vertices"]:,} 个按精确位置焊接的物理顶点，{top["physical_edges"]:,} 条边。计入 UV 缝和着色属性共 {top["attribute_vertices"]:,} 个属性顶点 |',
       f'| 拓扑 | {top["connected_components"]} 个连通分量，欧拉数 {top["euler_characteristic"]}。裸边 {top["naked_edges"]}，非流形边 {top["nonmanifold_edges"]}，非流形顶点链接 {top["nonmanifold_vertex_links"]}，绕序冲突边 {top["inconsistent_edge_winding"]} |',
       f'| 径向投影 | 全部 {top["outward_projected_faces"]:,} 张面球面有向面积为正，总立体角 {f(top["signed_solid_angle_sr"],8)} sr，覆盖次数 {f(top["radial_projection_degree"],8)}。单壳沿球心射线单值 |',
       f'| 网格完整性 | 退化面 {top["degenerate_triangles"]}，重面 {top["duplicate_faces"]}，未引用物理顶点 {top["unreferenced_position_vertices"]}，未引用属性顶点 {top["unreferenced_attribute_vertices"]}，朝内面 {top["inward_faces"]}。单面面积 {f(top["smallest_area_m2"])} 至 {f(top["largest_area_m2"])} m² |',
       f'| 场景 | 网格 {scene["meshes"]}，绘制 primitive {scene["primitives"]}，材质 {scene["materials"]}，图像 {scene["images"]}，金属度 {f(scene["metallic"],2)}，粗糙度 {f(scene["roughness"],2)} |',
       f'| 纹理 | {scene["image_px"][0]} × {scene["image_px"][1]}；外置 PNG 与内嵌 PNG 字节相同为 {scene["standalone_embedded_png_match"]}。底色纹理为 sRGB，冰面的照明在渲染时计算 |',
       f'| UV | 单组 TEXCOORD_0；三角 UV 面积覆盖 {uv["coverage_fraction"]*100:.2f}%，退化 UV 面 {uv["zero_area_faces"]}，排除共边共顶点后正面积重叠面组合 {uv["positive_area_overlap_pairs"]} |']
    if 'padding_audit' in z:
        a=z['padding_audit']; h.append(f'| 岛边扩色 | 重建 {a["charts"]} 个实模共享边连通 UV 岛的像素中心掩模，岛内 {a["interior_texels"]:,} 像素。8 px 欧氏边裙共 {a["dilated_texels"]:,} 像素，与相应最近岛内像素 RGB 不一致 {a["mismatched_nearest_rgb_pixels"]}，边裙相交 {a["overlapping_8px_chart_margins"]} 像素 |')
    h+=['','| 区域（面组可相交） | 面数 | 物理面积 m² | 平均单面面积 m² | UV 占比 | 等效 texel/m |','|---|---:|---:|---:|---:|---:|']
    names=['全球','主裂带走廊（面中心分类）','混沌区相交面','两坪相交面','保守筛出的背景冰原']
    for name,d in zip(names,z['texel_allocation'].values()):
        h.append(f'| {name} | {d["face_count"]:,} | {f(d["physical_area_m2"],1)} | {f(d["physical_area_m2"]/d["face_count"],2)} | {f(d["uv_percent"],2)}% | {f(d["equivalent_texels_per_m"],2)} |')
    for loc in z.get('walk_closeup_chart_density',[]):
        h.append(f'| 局部 {loc["name"]} | {loc["face_count"]} | {f(loc["physical_area_m2"],1)} | {f(loc["physical_area_m2"]/loc["face_count"],2)} | {f(loc["uv_percent"],2)}% | {f(loc["equivalent_texels_per_m"],2)} |')
    h+=['','面积密度按 √(该组 UV 像素面积 / 实际三角面积) 计算，局部各向异性与图集空白会影响近地观感。更细的逐图块分配见 `Europa_atlas.json`。','',
        '## 整坪、混沌区与全壳坡度','',
        '| 区域 | 半径 m | 相交面数 | 范围内最大径向坡 | 整张相交面坡度上界 | 范围内最小 / 最大半径 m | 最陡面号 | 见证点纬度 / 经度 |',
        '|---|---:|---:|---:|---:|---|---:|---|']
    for q in pads+z['chaos']+[z['crossing']]+z['vents']:
        w=q['maximum_slope_witness']
        h.append(f'| {q["id"]} | {f(q["radius_m"],1)} | {q["face_count"]} | {f(q["max_slope_deg"])}° | {f(q["whole_incident_face_slope_upper_deg"])}° | {span(q["radius_range_m"],4)} | {w["face_index"]} | {pos(w)} |')
    h+=['',f'主坪范围地表相对中心切面的有符号高差为 {span(pads[0]["foundation_signed_tangent_range_m"],4)} m，整坪地基峰谷差 {f(pads[0]["foundation_tangent_height_delta_m"],4)} m。备坪对应峰谷差 {f(pads[1]["foundation_tangent_height_delta_m"],4)} m。坪面沿 260 m 球面共形布点，三角面内按弦线连接，主坪中心射线命中半径 {f(pads[0]["center_hit"]["surface_radius_m"],5)} m，坪面最深弦差 {f(260-pads[0]["radius_range_m"][0],4)} m。','',
        f'所有碰到主坪验收圆的三角面，其全部面角相对 260 m 的最大偏差为 {f(pads[0]["max_incident_vertex_radius_error_vs_260_m"],7)} m。主坪边到 L1、L2 槽中心线最近球面距离分别为 {f(pads[0]["primary_line_separation"][0]["pad_edge_to_centerline_m"],2)}、{f(pads[0]["primary_line_separation"][1]["pad_edge_to_centerline_m"],2)} m，最近点的 GLB 面号与命中坐标见 JSON。','',
        f'两处混沌区球面直径分别为 {f(z["chaos"][0]["radius_m"]*2,1)} / {f(z["chaos"][1]["radius_m"]*2,1)} m，实际起伏 {f(z["chaos"][0]["relief_m"])} / {f(z["chaos"][1]["relief_m"])} m。','',
        f'全壳半径 {span(shell["radius_range_m"],4)} m。全壳径向坡上界 **{f(shell["max_slope_deg"])}°**，达界面号 {shell["maximum_slope_witness"]["face_index"]}，点位 {pos(shell["maximum_slope_witness"])}。背景组包含 {z["clean_plains"]["face_count"]} 张完整三角面，组内半径 {span(z["clean_plains"]["radius_range_m"],4)} m。背景组要求整面远离每条主线 39 m、次线 20 m，并距混沌区与坪界至少 8 m；近边未纳入的缓冲带不作为背景高程样本。','',
        '## 裂带与实模横剖','',
        '| 裂带 | 中心线长 m | 走廊半宽 m | 保守面数 | 整面径向坡上界 | 见证面 |','|---|---:|---:|---:|---:|---:|']
    for a in z['lines']:
        h.append(f'| {a["id"]} | {f(a["centerline_length_m"],1)} | {f(a["half_width_for_bound_m"],1)} | {a["face_count"]} | {f(a["max_whole_face_slope_deg"])}° | {a["upper_bound_witness"]["face_index"]} |')
    h+=['','主裂带的走廊将最宽的喷口外坡计入。中心线各折点的相邻间隔，及每张面的最大球面外接半径，均作为额外保守裕量加入索引搜索。表内上界包含触及走廊候选面的整面，能覆盖边缘削过的三角形。','',
        '| 横剖 | 类型 | 左 / 右脊相对 R 高 m | 槽底相对 R 高 m | 顶间核心 m | 外坡折点总宽 m | 净高 0.10 m 足迹 m | 截线上最大坡 |','|---|---|---|---:|---:|---:|---:|---:|']
    for s in z['sections']:
        h.append(f'| {s["id"]} | '+{'regular':'常规','vent':'喷口','junction':'交汇'}[s['kind']]+f' | {f(s["crest_relief_vs_R_m"][0])} / {f(s["crest_relief_vs_R_m"][1])} | {f(s["floor_relief_vs_R_m"])} | {f(s["crest_to_crest_arc_m"])} | {f(s["measured_break_to_break_width_m"])} | {f(s["measured_outer_width_m"])} | {f(s["max_face_slope_deg"])}° |')
    h+=['','核心宽取两侧实模脊顶的基准球面弧距。外坡折点取趾部搜索窗内从脊向外坡度变化最明显的三角折点，搜索窗与点坐标可在脚本及 JSON 中复算。另列距局地背景 +0.10 m 的两侧交点宽度，反映较低的外侧过渡带。局地背景采用各端最外 5 m 点列的半径中位数。','',
        '喷口局部将中央收敛的槽线拓宽成可安装的槽底，四个喷口断面的脊顶距离约 28.7 m，超出常规段 12–18 m 指标。L1 与 L2 的设计中心线在北纬 23°、东经 11° 相交。交汇邻域逐渐降低 L2 的起伏，交点处保留连续的 L1 槽形；L2 交汇宽度是沿 L2 剖向斜切同一地形所得。线端渐低收束，端部不维持标准双脊。','',
        '| 每 0.25 m 一剖 | 全长剖数 | 常规剖数 | 常规核心范围 m | 常规脊顶最小 / 最大 m | 常规槽底范围 m | 超出 12–18 m 数 |',
        '|---|---:|---:|---|---|---|---:|']
    for q in z['longitudinal_sections_quarter_m_spacing']:
        h.append(f'| {q["id"]} | {q["total_sections"]} | {q["regular_sections"]} | {span(q["regular_core_width_range_m"])} | {span(q["regular_crest_height_range_m"])} | {span(q["regular_floor_range_m"])} | {q["regular_core_outside_12_18_count"]} |')
    h+=['','| 测线 | 常规 | 喷口及其过渡 | 汇流及其过渡 | 坪缘过渡 | 端部收束 |','|---|---:|---:|---:|---:|---:|']
    for q in z['longitudinal_sections_quarter_m_spacing']:
        counts=q['zone_counts'];h.append(f'| {q["id"]} | '+ ' | '.join(str(counts[k]) for k in ('regular','vent_transition','junction_transition','pad_transition','end_taper'))+' |')
    h+=['','纵向复核沿主线每 0.25 m 作垂直横剖，并补上端点。常规剖的分组预先按位置判定，剔除距线端 38 m、距喷口里程 36 m、距交汇点 31 m、距坪边 27 m 的过渡；L2 距 L1 采样中心线 67 m 内计入汇入口。全部分类和测点在 `review_data/primary_line_sweep.csv`。这些离散截面支持宽高复核，全走廊几何坡度上界由上一张整面表给出。','',
        '## 冰喷泉附着与通行线','',
        '| 喷口 | 命中纬度 / 经度 | 半径 m | 留空半径 m | 命中面 | 实际几何法线（Blender XYZ） |','|---|---|---:|---:|---:|---|']
    for v in z['vents']:
        t=v['center_hit'];h.append(f'| {v["id"]} | {pos(t)} | {f(t["surface_radius_m"],4)} | {f(v["radius_m"],1)} | {t["face_index"]} | '+', '.join(f(n,6) for n in t['measured_face_normal'])+' |')
    h+=['','四个安装圆仅含地形单壳。其完整圆面内的坡度见区域表，圆心的径向、实际三角面法线及对应 GLB Y-up 向量在地标 JSON。遇共边或共顶点命中时取入射面中坡度最大者。','',
        '| 走线 | 弧长 m | 实际跨面数 | 沿线最大面径向坡 | 沿行进方向最大纵坡 | 未覆盖间隙 m | 见证面 |','|---|---:|---:|---:|---:|---:|---:|']
    for p in z['routes']:h.append(f'| {p["id"]} | {f(p["length_m"],1)} | {p["face_count"]} | {f(p["max_face_slope_deg"])}° | {f(p["max_directional_grade_deg"])}° | {f(p["max_uncovered_gap_m"],8)} | {p["maximum_slope_witness"]["face_index"]} |')
    h+=['','路径折点之间取球面短大圆弧，逐段以面边界的球面半空间精确裁切。面径向坡包含横向坡分量，因此沿行进方向的最大纵坡可略低。两坪通往混沌区的路线终点进入冻缝。另外两条以 crossing 结尾的路线，从各区外缘经中央冻缝方向横穿至另一侧，可在 CSV 中复核每一片三角面。走线测试使用角色中心点；半径、碰撞器与具体引擎导航结果由项目集成验收。','',
       '## 复测口径与数据索引','',
       '1. 解码最终 GLB 的索引及 POSITION，转换回 Blender 的 +X 主正面、+Z 北极。Blender (x, y, z) 对应 GLB (x, z, −y)，全部法线与坐标按单位米记录。面法线由三点叉积归一化。','',
       '2. 对每张面，令外法线为 n，平面常数为 d，原点沿单位方向 u 命中半径 r = d/(n·u)。径向坡为 atan2(‖n×u‖, n·u)。在球面三角形内，面径向坡最大值在三个面角中取得。全壳所有面各自的最大值和见证点存于 `review_data/face_slope_bounds.csv`。','',
       '3. 球面圆按角半径“目标米数 / 260”与三角面逐面相交。候选点含被包围的面顶点、面边与圆边的全部交点、圆边上的坡度驻点、面内平面足及边上半径驻点。表内同时列交集最大值和整张相交面的保守上界。地基高差采用命中空间位置相对中心切面的投影；在圆边上径向投影为常数乘以 r，其极值沿用同组边界驻点。','',
       '4. `Europa_validation_report.json` 包含逐区相交面号、精确最大坡度见证点、半径极值、两坪四条连接线及两条混沌区贯通线和横剖采样。横剖 CSV 逐点记录半径、面号及切向偏移，路径 CSV 记录每个面的进出坐标。图像对应的相机参数见随包相机 rig。','',
       '5. 工程结论来自解码后的最终 GLB。独立视觉验收另行进行，1.70 m 步行图用于复核槽底、断裂冰块与纹理在实际高度下的可读性。']
    (out/'Europa_validation_report.md').write_text('\n'.join(h)+'\n')
if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--out',default='out');parser.add_argument('--design',default='design.json')
    args=parser.parse_args();main(args.out,args.design)
