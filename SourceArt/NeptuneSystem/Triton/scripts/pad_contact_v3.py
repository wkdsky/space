"""Sample the pad boundary at all azimuths to distinguish a natural contact from a dark annulus."""
import argparse,csv,json,sys
from pathlib import Path
import numpy as np

def run(base,out):
    sys.path.insert(0,str(base/'scripts'))
    from audit import Mesh,sample_glb_surface,llvec,azimuth
    from material_zones_v3 import fetch_image,color_spaces
    az=np.arange(0.,360.,3.)
    r=np.arange(18.,55.01,.5)
    ll=(-6.,12.);center=llvec(ll)
    tang=np.asarray([azimuth(ll,x) for x in az]);dirs=(np.cos(r[None,:,None]/420)*center[None,None,:]+np.sin(r[None,:,None]/420)*tang[:,None,:]).reshape(-1,3)
    sigs=[];data=[]
    for root in (base,out):
        m=Mesh(root/'SM_Triton.glb');px,_=fetch_image(m);_,rgb=sample_glb_surface(m,dirs,px)
        _,lab=color_spaces(rgb);data.append(lab[:,0].reshape(len(az),len(r)));sigs.append(m.sha)
    reason='Pad-centered geodesic rays at 120 azimuths, sampled every 0.5m. Define outer-shoulder dark depression as the mean of outer-rock L* at 49–53m minus the average at 38–42m. Positive is darker just outside the pad, negative is lighter. Measure actual base color, including the natural variability of other formations and the entrance route.'
    report={'v2_glb_sha256':sigs[0],'v3_glb_sha256':sigs[1],'definition':reason}
    with (out/'qa/Pad_Contact_V2_V3.csv').open('w',newline='') as f:
        w=csv.writer(f);w.writerow(['v2_glb_sha256','v3_glb_sha256','azimuth_deg','radius_m','v2_Lstar','v3_Lstar'])
        for i,x in enumerate(az):
            for j,y in enumerate(r):w.writerow([*sigs,x,y,*[round(a[i,j],4) for a in data]])
    for a,name in zip(data,['V2','V3']):
        inner=a[:,(r>=38)&(r<=42)].mean(axis=1); outer=a[:,(r>=49)&(r<=53)].mean(axis=1);delta=outer-inner
        report[name]={'surrounding_rock_minus_shoulder_Lstar_P10_P50_P90':np.quantile(delta,[.1,.5,.9]).tolist(),'directions_with_outer_shoulder_darker_by_over_6_Lstar':int((delta>6).sum()),'directions_tested':len(az)}
    (out/'qa/Pad_Contact_V2_V3.json').write_text(json.dumps(report,indent=2)+'\n');print(report['V3'])
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('base',type=Path);p.add_argument('out',type=Path);a=p.parse_args();run(a.base,a.out)
