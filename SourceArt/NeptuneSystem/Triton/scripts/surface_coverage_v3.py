"""Estimate the physical area of the local repaint by area-weighted barycentric samples of each real GLB triangle."""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from io import BytesIO
from freeze_v3 import read_model,sha
from patch_glb_v3 import V2

def measure(v2,v3):
    _,aa,old,_,oldhash=read_model(v2/'SM_Triton.glb')
    _,a,new,_,h=read_model(v3/'SM_Triton.glb');assert oldhash==V2
    rgba=lambda b:np.asarray(Image.open(BytesIO(b)).convert('RGB'),dtype=np.int16)
    diff=rgba(new)-rgba(old)
    i=a['indices'][0].reshape(-1,3)
    tr=a['POSITION'][0][i].astype('f8')
    areas=np.linalg.norm(np.cross(tr[:,1]-tr[:,0],tr[:,2]-tr[:,0]),axis=1)/2
    uv=a['TEXCOORD_0'][0][i].astype('f8')
    # A regular equal-area quadrature on every triangle, mapped by the square-root transform.
    measure={}
    for n in (8,16):
        u,v=np.meshgrid((np.arange(n)+.5)/n,(np.arange(n)+.5)/n)
        r=np.sqrt(u.ravel());b=np.stack((1-r,r*(1-v.ravel()),r*v.ravel()),axis=1)
        totals=np.zeros(4)
        s_count=0;s_diff=0
        for k in range(0,len(areas),120):
            m=slice(k,k+120)
            tc=np.einsum('fcj,sc->fsj',uv[m],b)*2048-.5
            ip=np.floor(tc).astype('i4');x=ip[...,0];y=ip[...,1];fx=tc[...,0]-x;fy=tc[...,1]-y
            d=(diff[y,x]*((1-fx)*(1-fy))[...,None]+diff[y,x+1]*(fx*(1-fy))[...,None]+
               diff[y+1,x]*((1-fx)*fy)[...,None]+diff[y+1,x+1]*(fx*fy)[...,None])
            maxch=np.abs(d).max(axis=-1);par=areas[m]
            totals+=np.array([np.sum((maxch>t).mean(1)*par) for t in (.00001,1.,5.,12.)])
            p=np.einsum('fcj,sc->fsj',tr[m],b)
            south=p[...,1]/np.linalg.norm(p,axis=-1)<=np.sin(np.deg2rad(-18.))
            s_count+=int(south.sum());s_diff+=int(((maxch>1e-5)&south).sum())
        measure[n*n]={'total_samples':int(n*n*len(areas)),'surface_area_m2':float(areas.sum()),
            'area_m2_above_max_channel_abs_delta':dict(zip(['0.00001','1','5','12'],totals.tolist())),
            'area_percent_above_max_channel_abs_delta':dict(zip(['0.00001','1','5','12'],(100*totals/areas.sum()).tolist())),
            'lat_le_minus18_samples':s_count,'lat_le_minus18_changed_samples':s_diff}
        assert s_diff==0
    output={'v2_glb_sha256':oldhash,'v3_glb_sha256':h,'method':'Bilinear RGB code differences on actual matching triangle UV. 64 and 256 equal-area barycentric quadrature samples per triangle. Compute within-face affected fraction and weight by true 3D area. The estimate excludes atlas gutters. Thresholds are max absolute 8-bit sRGB channel differences before rounding.','measurements':measure}
    (v3/'qa/Surface_Area_V2_V3.json').write_text(json.dumps(output,indent=2)+'\n')
    print(measure[256])
if __name__=='__main__':
    a=argparse.ArgumentParser();a.add_argument('v2',type=Path);a.add_argument('v3',type=Path);p=a.parse_args();measure(p.v2,p.v3)
