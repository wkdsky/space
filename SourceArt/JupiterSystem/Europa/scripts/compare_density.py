"""Physical texel densities and ordered samples, measured from the two released GLBs."""
import sys,json,csv,io
from pathlib import Path
import numpy as np
from PIL import Image
from validate_mesh import Surface,glb,unit,ang,arc
R=260.
def read(path):return json.loads(path.read_text())
def metrics(path):
    raw,doc,png,xyz,ix,uv=glb(path)
    s=Surface(xyz,ix)
    t=s.T; U=uv[ix.reshape(-1,3)]*2048
    e1=t[:,1]-t[:,0]; e2=t[:,2]-t[:,0]; lu=np.linalg.norm(e1,axis=1)
    xu=np.einsum('ij,ij->i',e1/lu[:,None],e2); yu=2*s.area/lu
    dm=np.zeros((len(t),2,2));dm[:,0,0]=lu;dm[:,0,1]=xu;dm[:,1,1]=yu
    duv=(U[:,1:]-U[:,:1]).transpose(0,2,1)
    jj=duv@np.linalg.inv(dm)
    singular=np.linalg.svd(jj,compute_uv=False)
    density=np.sqrt(singular[:,0]*singular[:,1])
    return s,density,singular,uv,ix,np.asarray(Image.open(io.BytesIO(png)).convert('RGB'))
def group(a,idx,v):
    w=a[idx]; d=v[idx];return dict(face_count=len(w),area_m2=float(w.sum()),uv_percent=float(100*np.sum(w*d*d)/2048**2),equiv_px_per_m=float(np.sqrt(np.average(d*d,weights=w))))
def route_samples(ds,offsets):
    ds=unit(ds)
    st=np.r_[0.,np.cumsum(ang(ds[:-1],ds[1:])*R)]
    ts=np.r_[np.arange(0,st[-1],2),st[-1]]
    result=[]
    for t in ts:
        i=np.clip(np.searchsorted(st,t,side='right')-1,0,len(st)-2);a,b=ds[i:i+2]
        q=arc(a,b,(t-st[i])/(st[i+1]-st[i]));v=unit(np.cross(a,b))
        for m in offsets:result.append((t,m,unit(q*np.cos(m/R)+v*np.sin(m/R))))
    return result
def summarize(v):
    v=np.asarray(v,float)
    return dict(zip(('min','p10','median','p90','max'),map(float,np.percentile(v,[0,10,50,90,100]))))
def audit(base,out,design):
    m1=metrics(base/'SM_Europa.glb');m2=metrics(out/'SM_Europa.glb');surf=m2[0]
    D=read(design); old_cam=read(base/'Europa_camera_rig.json')
    originals=unit([c['details']['ground_hit_m'] for c in old_cam['cameras'] if c['group']=='walk'])
    r1=read(base/'Europa_validation_report.json');r2=read(out/'Europa_validation_report.json')
    groups={'whole_shell':np.arange(len(surf.T)),'clean_plains':np.array(r2['clean_plains']['face_ids'])}
    samples={}
    for line in D['lines'][:2]:
        ds=line['dirs'];name=line['id'];samples[name]=route_samples(ds,[-15,-9,0,9,15])
        q=next(l for l in r2['lines'] if l['id']==name);groups[name+'_conservative_30m_strip']=np.array(q['face_ids'],int)
    lm=read(base/'Europa_landmarks.json')
    for rt in r2['routes']:
        name=rt['id'];coords=[q['unit_dir'] for q in rt['waypoints']];samples[name]=route_samples(coords,[-3,0,3])
    for z in r2['pads']+r2['chaos']+r2['vents']:
        groups[z['id']]=np.asarray(z['face_ids'],int)
        if z['type']=='pad':
            big=surf.cap(z['center_hit']['unit_dir'],z['radius_m']+8)
            groups[z['id']+'_with_8m_rim']=np.asarray(big['face_ids'],int)
    # Deterministic geodesic station grid. 'Off original' is used only to partition
    # reported samples after export; all geometry hits themselves are camera-independent.
    sav=out/'review_data'/'walk_texel_density_samples.csv'
    stats={};off_all=[[],[]];ratio_all=[];smin=[[],[]]
    with sav.open('w',newline='') as fp:
        w=csv.writer(fp);w.writerow(['path','station_m','lateral_m','lat_deg','lon_deg','face_index','nearest_old_camera_m','V1_area_px_m','V2_area_px_m','V1_minor_px_m','V1_major_px_m','V2_minor_px_m','V2_major_px_m'])
        for name,ls in samples.items():
            values=[];off=[[],[]];minor2=[];faces=[]
            for t,lat,q in ls:
                rec=surf.hit(q);i=rec['face_index'];faces.append(i)
                near=R*np.min(ang(originals,q))
                d1,d2=m1[1][i],m2[1][i];lo1,hi1=sorted(m1[2][i]);lo2,hi2=sorted(m2[2][i])
                w.writerow([name,round(t,6),lat,*rec['lat_lon_deg'],i,round(near,6),d1,d2,lo1,hi1,lo2,hi2]);values.append([d1,d2])
                if near>=25.0:
                    off[0].append(d1);off[1].append(d2);minor2.append(lo2)
                    off_all[0].append(d1);off_all[1].append(d2);ratio_all.append(hi2/lo2);smin[0].append(lo1);smin[1].append(lo2)
            values=np.array(values)
            stats[name]=dict(total=len(ls),old_camera_exclusion_radius_m=25,off_camera_count=len(off[0]),all_v1=summarize(values[:,0]),all_v2=summarize(values[:,1]),off_v1=summarize(off[0]) if len(off[0]) else None,off_v2=summarize(off[1]) if len(off[1]) else None,v2_off_minor_axis_px_per_m=summarize(minor2) if minor2 else None)
            if name not in ('L1','L2'): groups[name+'_sampled_6m_corridor']=np.unique(faces)
    regions={k:dict(v1=group(surf.area,ii,m1[1]),v2=group(surf.area,ii,m2[1])) for k,ii in groups.items()}
    return dict(regions=regions,walk_paths=stats,off_camera_sample_count=len(off_all[0]),off_camera_v1=summarize(off_all[0]),off_camera_v2=summarize(off_all[1]),off_minor_axis_v1=summarize(smin[0]),off_minor_axis_v2=summarize(smin[1]),off_axis_ratio_v2=summarize(ratio_all),sampling='2 m longitudinal stations including endpoints; L1/L2 across -15,-9,0,9,15 m; six routes across -3,0,+3 m. Old station exclusion 25 m arc length. All hit triangles and singular value pairs are in the CSV.',sample_csv='review_data/'+sav.name)
if __name__=='__main__':
    base,out,design=map(Path,sys.argv[1:4]);result=audit(base,out,design);(out/'review_data'/'uv_allocation_comparison.json').write_text(json.dumps(result,ensure_ascii=False,indent=2))
