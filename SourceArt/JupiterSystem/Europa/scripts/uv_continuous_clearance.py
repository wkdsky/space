"""Exact segment-to-segment atlas separation in final GLB texel coordinates."""
from pathlib import Path
import argparse, json, hashlib
import numpy as np
from validate_mesh import glb,uv_components

def cross(a,b):return a[...,0]*b[...,1]-a[...,1]*b[...,0]
def minimum_projection(P,A,B):
    segment=B-A
    t=np.clip(((P-A)*segment).sum(-1)/np.sum(segment*segment,axis=-1),0,1)
    Q=A+t[...,None]*segment
    return np.sum((P-Q)**2,axis=-1),Q

def measure(out):
    raw,doc,_,xyz,idx,uv=glb(out/'SM_Europa.glb')
    atlas=json.loads((out/'Europa_atlas.json').read_text())
    image_size=int(atlas['png_size'])
    tri=idx.reshape(-1,3);xy=uv[tri]*image_size
    # Use physical vertex and UV together to reconstruct the true topological islands.
    comp=uv_components(xyz,uv,idx)
    groups={tuple(sorted(c['glb_triangle_indices'])) for c in comp['charts']}
    physical=xyz[tri];a=physical[:,1]-physical[:,0];b=physical[:,2]-physical[:,0]
    l=np.linalg.norm(a,axis=1);p=(a*b).sum(1)/l;h=np.sqrt(np.sum(b*b,1)-p*p)
    e1=(xy[:,1]-xy[:,0])/l[:,None];e2=(xy[:,2]-xy[:,0]-p[:,None]*e1)/h[:,None]
    singular=np.linalg.svd(np.stack([e1,e2],1),compute_uv=False)
    items=[]
    for ch in atlas['charts']:
        tis=np.array(ch['glb_triangle_indices']);assert tuple(sorted(tis)) in groups
        corners=xy[tis];edge=np.stack([corners,np.roll(corners,-1,axis=1)],axis=2).reshape(-1,2,2)
        _,local=np.unique(corners.reshape(-1,2),axis=0,return_inverse=True)
        local=local.reshape(-1,3);ev=np.sort(np.stack([local,np.roll(local,-1,axis=1)],axis=2).reshape(-1,2),axis=1)
        _,first,counts=np.unique(ev,axis=0,return_index=True,return_counts=True);boundary=first[counts==1]
        endpoints=edge[boundary];lo=endpoints.min(axis=(0,1));hi=endpoints.max(axis=(0,1))
        items.append(dict(name=ch['name'],id=ch['id'],edges=endpoints,lo=lo,hi=hi,face=tis[boundary//3],corner=boundary%3))
    def info(item,i):
        return dict(chart=item['name'],chart_id=item['id'],face_index=int(item['face'][i]),local_edge_start_corner=int(item['corner'][i]),segment_endpoints_px=item['edges'][i].tolist())
    pairs=[]
    for i,x in enumerate(items):
        for j in range(i+1,len(items)):
            y=items[j];gap=np.maximum(0,np.maximum(x['lo']-y['hi'],y['lo']-x['hi']))
            pairs.append((float(np.linalg.norm(gap)),i,j))
    best=np.inf;witness=None;examined=0
    for bound,i,j in sorted(pairs):
        if bound>best+1e-10:break
        x,y=items[i],items[j]; A=x['edges'][:,None,0];B=x['edges'][:,None,1];C=y['edges'][None,:,0];D=y['edges'][None,:,1]
        # In a plane disjoint finite segments attain minimum at an endpoint projected onto its opposite segment.
        # Handle proper interior crossings separately; collinear overlaps are covered by endpoint projections.
        t1=cross(B-A,C-A);t2=cross(B-A,D-A);t3=cross(D-C,A-C);t4=cross(D-C,B-C)
        assert not np.any((t1*t2<0)&(t3*t4<0)),'island boundaries intersect'
        examined+=1
        for xoff,point,start,end in [(0,A,C,D),(0,B,C,D),(1,C,A,B),(1,D,A,B)]:
            sq,Q=minimum_projection(point,start,end)
            ii,jj=np.unravel_index(np.argmin(sq),sq.shape);v=np.sqrt(sq[ii,jj])
            if v<best:
                best=float(v)
                if xoff:xpt=Q[ii,jj];ypt=point[0,jj]
                else:xpt=point[ii,0];ypt=Q[ii,jj]
                witness=dict(chart_a=info(x,ii),chart_b=info(y,jj),point_a_px=xpt.tolist(),point_b_px=ypt.tolist())
    mins=np.column_stack([xy[...,0].ravel(),xy[...,1].ravel(),image_size-xy[...,0].ravel(),image_size-xy[...,1].ravel()])
    corner,axis=np.unravel_index(np.argmin(mins),mins.shape);m=float(mins[corner,axis]);f=int(corner//3);sface=int(np.argmin(singular[:,1]))
    outdata=dict(source_sha256=hashlib.sha256(raw).hexdigest(),image_extent_px=[0,image_size],
        method='Enumerate every pair of independently reconstructed edge-connected GLB UV islands. Use lower bound from axis-aligned island bounding boxes. For all pairs whose bound can beat current best, test all true boundary segment pairs for crossing and minimize four clamped point-to-segment distances. GLB float32 TEXCOORD_0 is decoded without quantization, calculations use float64.',
        island_count=len(items),island_pair_count=len(pairs),island_pairs_requiring_exact_segment_tests=examined,total_boundary_edges=sum(len(x['edges']) for x in items),
        minimum_island_boundary_distance_px=best,nearest_islands=witness,euclidean_skirt_radius_px=8.,full_skirts_touch_or_overlap=bool(best<=16.),
        unoccupied_gap_after_two_8px_skirts_px=best-16,minimum_chart_to_image_edge_px=m,image_edge_witness=dict(face_index=f,local_corner=int(corner%3),point_px=xy.reshape(-1,2)[corner].tolist(),image_side=['left','top','right','bottom'][axis]),
        image_edge_margin_beyond_skirt_px=m-8,all_continuous_skirts_legal=bool(best>16 and m>=8),
        lowest_face_minor_singular_texel_per_m=float(singular[sface,1]),lowest_face_index=sface,lowest_face_chart=next(ch['name'] for ch in atlas['charts'] if sface in ch['glb_triangle_indices']),
        functional_charts_minor_min_texel_per_m={kind:float(min(singular[ch['glb_triangle_indices'],1].min() for ch in atlas['charts'] if ch['category']==kind)) for kind in ['linea','route','pad','chaos','plains']})
    dest=out/'review_data'/'uv_continuous_clearance.json';dest.parent.mkdir(exist_ok=True);dest.write_text(json.dumps(outdata,indent=2)+'\n')
    print(json.dumps(outdata,indent=2))
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--out',type=Path,default=Path('out'));measure(parser.parse_args().out)
