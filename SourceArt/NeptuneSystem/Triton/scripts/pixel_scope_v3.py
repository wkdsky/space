"""Audit actual decoded GLB pixel deltas, physical edit reach and V2 ice preservation."""
import argparse,ctypes,hashlib,json,subprocess,sys,tempfile
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFont,PngImagePlugin
from material_zones_v3 import fetch_image,unit,direction,geodist,REF

def surface_texels(mesh,N=2048):
    pos=np.full((N,N,3),np.nan,dtype=np.float32);fid=np.full((N,N),-1,dtype=np.int32)
    for i,face in enumerate(mesh.f):
        a,b,c=mesh.uv[face]*N-.5
        lo=np.maximum(0,np.ceil(np.minimum(np.minimum(a,b),c)).astype(int))
        hi=np.minimum(N-1,np.floor(np.maximum(np.maximum(a,b),c)).astype(int))
        if np.any(hi<lo):continue
        y,x=np.mgrid[lo[1]:hi[1]+1,lo[0]:hi[0]+1];u,v=b-a,c-a;den=u[0]*v[1]-u[1]*v[0]
        x0=x-a[0];y0=y-a[1];b1=(x0*v[1]-y0*v[0])/den;b2=(u[0]*y0-u[1]*x0)/den
        b0=1-b1-b2;inside=(b0>=-1e-10)&(b1>=-1e-10)&(b2>=-1e-10)
        if np.any(inside):
            yy,xx=y[inside],x[inside]
            pos[yy,xx]=np.stack([b0[inside],b1[inside],b2[inside]],axis=1)@mesh.v[face]
            fid[yy,xx]=i
    return pos,fid

def original_ice(base,world):
    # Evaluate source analytic ice only where coastline could occur; solid interior and far rock are trivial.
    d=unit(world.astype(float));lat=np.degrees(np.arcsin(d[:,2]))
    val=np.zeros(len(d));val[lat<=-34.]=1
    band=(lat>-34)&(lat<-4)
    with tempfile.TemporaryDirectory() as td:
        dest=Path(td)/'v2ice.so';src=Path(__file__).resolve().parent/'v2_ice_probe.cpp'
        subprocess.run(['c++','-std=c++17','-O2','-shared','-fPIC','-I',str(base/'scripts'),str(src),'-o',str(dest)],check=True)
        lib=ctypes.CDLL(str(dest));ptr=np.ctypeslib.ndpointer(dtype='float64',flags='C_CONTIGUOUS')
        lib.frozenIce.argtypes=[ptr,ctypes.c_int,ptr];lib.frozenIce.restype=None
        xyz=np.ascontiguousarray(world[band],dtype=np.float64);res=np.empty(len(xyz));lib.frozenIce(xyz,len(xyz),res);val[band]=res
    return val
def get_separation(d,route):
    min2=np.full(len(d),np.inf)
    for a,b in zip(route,route[1:]):
        e=b-a;t=np.clip((d-a)@e/np.dot(e,e),0,1);dist2=np.sum((d-(a+t[:,None]*e))**2,axis=1)
        np.minimum(dist2,min2,out=min2)
    return REF*np.sqrt(min2)
def num(img):return int(img.sum())
def mk_board(out,png,delta,permit,ice,v2,v3):
    im=Image.new('RGB',(1508,685),'#192328');dr=ImageDraw.Draw(im)
    try:
        font=ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc',22)
        title=ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc',33)
    except OSError:
        font=ImageFont.truetype('DejaVuSans.ttf',22);title=ImageFont.truetype('DejaVuSans.ttf',33)
    dr.text((28,13),'Triton V3  /  地表反照率修订范围',fill='#f5f4ef',font=title)
    gray=np.stack([delta]*3,2).astype(float)/100
    g=np.clip(gray,0,1)
    diff=np.uint8((1-g)*np.array([26,37,43])+g*np.array([247,160,94]))
    marks=np.empty(png.shape,dtype=np.uint8);marks[:]=(26,37,43);marks[permit]=(224,170,116);marks[ice]=(162,209,205)
    for i,(im0,lab) in enumerate([(png,'V3 图集底色'),(marks,'浅棕 · 允许区  /  青色 · 锁定冰冠'),(diff,'实际最大 RGB 通道差  /  0–100')]):
        a=Image.fromarray(im0).resize((469,469),Image.Resampling.LANCZOS);x=28+i*493;im.paste(a,(x,73))
        dr.text((x,552),lab,font=font,fill='#f2f4ee')
    dr.text((28,608),'三个面板使用相同的 UV 比例。右图最深处为逐通道相等，亮处为局部材质变化。',font=font,fill='#bbc8c6')
    dr.text((29,653),v3,fill='#c5d0ce')
    meta=PngImagePlugin.PngInfo();meta.add_text('v2_glb_sha256',v2);meta.add_text('v3_glb_sha256',v3)
    im.save(out/'Texture_Difference_Overview.png',pnginfo=meta)

def main(base,release,out):
    sys.path.insert(0,str(base/'scripts'));from audit import Mesh
    a,b=[Mesh(p/'SM_Triton.glb') for p in (base,release)];p2,s2=fetch_image(a);p3,s3=fetch_image(b)
    assert np.array_equal(a.f,b.f) and np.array_equal(a.tr,b.tr) and np.array_equal(a.uv,b.uv)
    delta=np.abs(p2.astype(np.int16)-p3.astype(np.int16)).max(axis=2);changed=delta>0
    cap=np.asarray(Image.open(out/'V2_Cap_Protection.png'))>0;allow=np.asarray(Image.open(out/'Texture_Update_Mask.png'))>0
    assert not np.any(changed&~allow) and not np.any(changed&cap)
    provided=np.asarray(Image.open(out/'Texture_Changed_Pixels.png'))>0;assert np.array_equal(provided,changed)
    world,ids=surface_texels(a);coverage=ids>=0
    uvworld=world[coverage];rdir=unit(uvworld.astype(float));lat=np.degrees(np.arcsin(rdir[:,2]));ice=original_ice(base,uvworld)
    maxd=delta[coverage];ch=changed[coverage]
    design=json.loads((base/'scripts/design.json').read_text())
    def describe(mask):return dict(sample_count=int(mask.sum()),changed_count=int(np.sum(ch[mask])),max_RGB_channel_difference=int(maxd[mask].max(initial=0)))
    fids=ids[coverage]
    face_counts=np.bincount(fids,minlength=len(a.f))
    face_changed=np.bincount(fids[ch],minlength=len(a.f))
    area=a.double_area*.5;valid_faces=face_counts>0
    changed_surface_m2=float(np.sum(area[valid_faces]*face_changed[valid_faces]/face_counts[valid_faces]))
    physical_area={'estimated_changed_m2':round(changed_surface_m2,2),'estimated_changed_percent_of_total_surface':round(100*changed_surface_m2/area.sum(),5),'total_surface_m2':round(float(area.sum()),2),'unestimated_no_texel_centres_m2':round(float(area[~valid_faces].sum()),5),'method':'For each UV triangle take changed_fraction at actual covered texel centres, multiply by true 3D triangle area, and sum. An area estimate; centreless faces reported separately.'}
    ph={'lat_le_minus18':describe(lat<=-18),'V2_analytic_ice_ge_15pct':describe(ice>=.15),'V2_wave_contact_20_to_80pct':describe((ice>=.20)&(ice<=.8))}
    for h in design['mounds']:
        d=direction(h['lat_lon_deg']);a0=rdir@d
        ph[h['id']+'_17m']=describe(a0>=np.cos(17/REF))
        wind=unit(np.array(h['wind_dir']));wind=unit(wind-d*np.dot(d,wind));cross=unit(np.cross(d,wind))
        down=np.arctan2(rdir@wind,a0)*REF;across=np.arcsin(np.clip(rdir@cross,-1,1))*REF
        ph[h['id']+'_projected_wind_corridor']=describe((down>=-7)&(down<=h['wind_length_m']+9)&(abs(across)<=h['wind_width_m']*.5+6))
    ci=rdir[ch];ed=design['entrance'];pad=design['pads'][0];maze=design['maze']['clusters']
    regionlist=[(ed['lat_lon_deg'],53.),(pad['lat_lon_deg'],48.),*((x['lat_lon_deg'],x['radius_m']) for x in maze)]
    # Positional error up to 1m accommodates discrete sub-texel stochastic boundary occupancy and float projection.
    distances=[REF*np.linalg.norm(ci-direction(ll),axis=1)-lim for ll,lim in regionlist]
    route=direction(next(s['waypoints'] for s in design['routes'] if s['id']=='entrance_to_main'))
    distances.append(get_separation(ci,route)-25.)
    residual=np.min(distances,axis=0)
    scope_report={'covered_changed_texel_centres':len(ci),'changed_centres_beyond_domains_plus_1m':int((residual>1.).sum()),'max_signed_distance_to_union_boundary_m':round(float(residual.max()),5),'envelopes':'V2 geocentric surface position for every covered texel centre. Union of 53m inlet, 48m pad, 79m and 48m east and west terrain clusters and a 25m belt around complete surveyed route. Distances use V2 positions projected to reference sphere, chord metres. Delta is maximum RGB code difference per atlas texel.'}
    metrics={'v2_glb_sha256':a.sha,'v3_glb_sha256':b.sha,'v2_png_sha256':s2,'v3_png_sha256':s3,
        'texture_total_texels':int(delta.size),'permitted_mask_texels':num(allow),'actual_changed_texels':num(changed),'actual_changed_percent':round(100*num(changed)/delta.size,4),
        'outside_update_mask_texels':num(~allow),'outside_update_mask_changed':num(changed&~allow),'outside_update_mask_max_RGB_delta':int(delta[~allow].max(initial=0)),
        'v2_cap_guard_texels_including_padding':num(cap),'changed_in_v2_cap_guard':num(changed&cap),'cap_guard_max_RGB_delta':int(delta[cap].max(initial=0)),
        'exact_changed_bitmap_agrees_with_delivered_mask':True,'surface_centre_texel_count':num(coverage),'physical_domain_check':scope_report,'physical_area_estimate':physical_area,'world_space_frozen_sites':ph,
        'method':'Re-decode each embedded GLB PNG; compare every atlas RGB byte. Rasterize every frozen GLB UV triangle independently at texel centres, reconstruct true physical point from barycentrics. Re-evaluate V2 original continuous ice function directly from V2 frozen source. Test latitudes, ice/contact subsets, each hill disk and historical wind corridor as separate sets. Full atlas masking test includes gutters. Surface-centre counts differ from paint 2x2 coverage and do not include gutter texels.'}
    assert all(r['changed_count']==0 for r in ph.values()),ph
    assert scope_report['changed_centres_beyond_domains_plus_1m']==0,scope_report
    print(json.dumps(metrics)[:2400]);(out/'Texture_Scope_Independent.json').write_text(json.dumps(metrics,ensure_ascii=False,indent=2))
    mk_board(out,p3,delta,allow,cap,a.sha,b.sha)
if __name__=='__main__':
    a=argparse.ArgumentParser();a.add_argument('baseline',type=Path);a.add_argument('release',type=Path);a.add_argument('out',type=Path);o=a.parse_args();main(o.baseline,o.release,o.out)
