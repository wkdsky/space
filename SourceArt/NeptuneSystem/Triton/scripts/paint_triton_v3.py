"""Apply a strictly local, intrinsic base-colour revision to the released V2 atlas.
Run: python paint_triton_v3.py V2_Asset_Directory New_V3_Asset_Directory
"""
from pathlib import Path
import argparse, ctypes, hashlib, json, subprocess, sys, tempfile
import numpy as np
from PIL import Image,PngImagePlugin
from scipy.ndimage import distance_transform_edt, maximum_filter, gaussian_filter
from scipy.spatial import cKDTree

BASE='4c42be6a2d4e74bd1c61a6c5d78149601861d8bc0c12bf4d49b99db1aa5ddb6f'
HERE=Path(__file__).resolve().parent

def axes_on_passes(triangles,design,latlon,unit):
    # Orient each pass along the line between the two hollows that it joins.
    # For a partition adjoining an unlisted outer hollow, find the pass direction
    # by a radius fit to actual physical vertices (negative Hessian eigendirection).
    pts=np.unique(triangles.reshape(-1,3),axis=0)
    dirs=unit(pts); heights=np.linalg.norm(pts,axis=1)-420
    tree=cKDTree(dirs*420.)
    floors={r['id']:latlon(r['lat_lon_deg']) for r in design['maze']['floor_centers']}
    rows=[]
    for s in design['maze']['saddle_points']:
        ctr=latlon(s['lat_lon_deg']);prefix,ij=s['id'].split('_saddle_')
        ids=[prefix+'_floor_'+k for k in ij.split('_')]
        if all(i in floors for i in ids):
            axis=floors[ids[0]]-floors[ids[1]]
        else:
            east=unit(np.cross([0.,0.,1.],ctr));north=np.cross(ctr,east)
            distance,idx=tree.query(420*ctr,k=32)
            delta=420*(dirs[idx]-ctr)
            p,q=delta@east,delta@north
            A=np.column_stack((p*p/2,p*q,q*q/2,p,q,np.ones_like(p)))
            weight=np.exp(-.5*(distance/max(5.,distance[-1]*.6))**2)
            coef=np.linalg.lstsq(A*weight[:,None],heights[idx]*weight,rcond=None)[0]
            H=np.array([[coef[0],coef[1]],[coef[1],coef[2]]])
            _,vec=np.linalg.eigh(H);axis=east*vec[0,0]+north*vec[1,0]
        axis=unit(axis-ctr*(axis@ctr))
        rows.append(np.r_[ctr,axis])
    return np.ascontiguousarray(rows)

def original_midscale_luma(base_srgb,corner_uv,regions):
    # Recover 0.6–8 m V2 mineral variation directly from its real 2K albedo.
    # Each continuous projection is filtered independently so chart seams and
    # the colours of adjacent packed islands cannot generate new dark contacts.
    from uv_retest import pixel_chart_labels
    chart=pixel_chart_labels(corner_uv,regions)
    chart=chart[tuple(distance_transform_edt(chart<0,return_distances=False,return_indices=True))]
    lum=base_srgb.astype('f4') @ np.asarray([.2126,.7152,.0722],dtype='f4')
    band=np.zeros_like(lum)
    for k in np.unique(chart):
        ys,xs=np.nonzero(chart==k)
        box=np.s_[ys.min():ys.max()+1,xs.min():xs.max()+1]
        owner=(chart[box]==k).astype('f4')
        field=lum[box]*owner
        def filtered(sigma):
            norm=gaussian_filter(owner,sigma,mode='constant',truncate=3.)
            return gaussian_filter(field,sigma,mode='constant',truncate=3.)/np.maximum(norm,1e-5)
        residual=filtered(1.7)-filtered(21.)
        view=band[box];on=owner>0
        view[on]=np.clip(residual[on],-23.,23.)
    return band

def save_png(path,array,srgb=False):
    info=PngImagePlugin.PngInfo()
    if srgb:info.add(b'sRGB',b'\0')
    tmp=path.with_suffix('.new.png')
    Image.fromarray(array).save(tmp,pnginfo=info,compress_level=6)
    tmp.replace(path)

def run(base,out):
    v2scripts=base/'scripts'
    sys.path.insert(0,str(v2scripts))
    from delta_glb import load
    from bake_triton_v2 import geom_channels,latlon,unit
    j,xyz,_,uv,faces,embedded,sha=load(base/'SM_Triton.glb')
    assert sha==BASE
    basepng=base/'T_Triton_BaseColor.png'
    assert basepng.read_bytes()==embedded
    orig=np.asarray(Image.open(basepng).convert('RGB'))
    assert orig.shape==(2048,2048,3)
    xyz=(xyz.astype(float)[:,[0,2,1]]*np.array([1.,-1.,1.]))[faces]
    triuv=np.ascontiguousarray(uv[faces],dtype='<f8')
    des=json.loads((v2scripts/'design.json').read_text())
    feats=geom_channels(xyz,des)
    passes=axes_on_passes(xyz,des,latlon,unit)
    line=next(r for r in des['routes'] if r['id']=='entrance_to_main')['waypoints']
    line=np.ascontiguousarray([latlon(row) for row in line])
    color=np.zeros_like(orig,dtype='f4');weight=np.zeros(orig.shape[:2],'f4')
    cov=np.zeros(orig.shape[:2],'u1');locked=np.zeros_like(cov)
    d64=np.ctypeslib.ndpointer(dtype='float64',flags='C_CONTIGUOUS')
    f32=np.ctypeslib.ndpointer(dtype='float32',flags='C_CONTIGUOUS')
    b8=np.ctypeslib.ndpointer(dtype='uint8',flags='C_CONTIGUOUS')
    with tempfile.TemporaryDirectory() as temp:
        so=Path(temp)/'v3.so'
        subprocess.run(['c++','-O3','-std=c++17','-fPIC','-shared','-iquote',str(v2scripts),str(HERE/'paint_triton_local.cpp'),'-o',str(so)],check=True)
        lib=ctypes.CDLL(str(so));fn=lib.paint_local
        fn.argtypes=[ctypes.c_int,ctypes.c_int,d64,d64,d64,ctypes.c_int,d64,ctypes.c_int,d64,f32,f32,b8,b8];fn.restype=None
        fn(len(faces),2048,triuv,np.ascontiguousarray(xyz),feats,len(passes),passes,len(line),line,color,weight,cov,locked)
    covered=cov>0;cap=locked.astype(bool)
    numer=color-weight[...,None]*orig
    delta=numer/np.maximum(cov[...,None].astype(float),1.)
    allocation=np.load(v2scripts/'uv_v2.npz')
    assert np.array_equal(allocation['uv'],triuv)
    mid=original_midscale_luma(orig,triuv,allocation['face_chart'])
    delta+=((weight/np.maximum(cov,1))*mid)[...,None]*np.array([.88,.85,.76])
    delta[cap]=0
    allowed=(weight>0)&covered&~cap
    # V2 uses the same subsamples and nearest occupied-texel ownership. Extend local
    # changes only to the nearest actual island, with a fade beyond its 8-px collar.
    dd,idx=distance_transform_edt(~covered,return_indices=True)
    home=tuple(idx)
    # Freeze the adjoining texel so a bilinear footprint along the old coast remains identical.
    protected=maximum_filter(cap[home].astype('u1'),size=3,mode='nearest').astype(bool)
    factor=np.clip((14.-dd)/6.,0.,1.)
    factor=factor**2*(3.-2.*factor)
    mask=allowed[home] & (dd<14.) & ~protected
    result=orig.copy()
    result[mask]=np.rint(np.clip(orig[mask].astype(float)+delta[home][mask]*factor[mask,None],0,255)).astype('u1')
    changed=np.any(result!=orig,axis=2)
    assert not np.any(changed&~mask) and not np.any(changed&protected)
    qa=out/'qa';qa.mkdir(exist_ok=True,parents=True)
    save_png(out/'T_Triton_BaseColor.png',result,True)
    save_png(qa/'Texture_Update_Mask.png',mask.astype('u1')*255)
    save_png(qa/'V2_Cap_Protection.png',protected.astype('u1')*255)
    save_png(qa/'Texture_Changed_Pixels.png',changed.astype('u1')*255)
    report={'v2_glb_sha256':BASE,'v2_png_sha256':hashlib.sha256(embedded).hexdigest(),
        'v3_png_sha256':hashlib.sha256((out/'T_Triton_BaseColor.png').read_bytes()).hexdigest(),
        'method':'Each V2 triangle carries the frozen POSITION and TEXCOORD_0. Four subtexel world-space samples determine local weights; no camera, lighting or shadow inputs. Original RGB values are copied exactly outside the prescribed physical domains. The approved V2 local mineral luminance band (Gaussian 1.7-to-21 texels, normalized within each projection chart) is carried into the new coloured beds. The mask is generated from continuous physical weights before rounding or comparing the RGB images.',
        'thermal_domains':'Entrance geodesic disc up to 53m with falloff from 43m; main pad chromatic contact centred near its 35m footprint, winding softly across its 31.5–40m rim. External V2 host rock is preserved except in the approach corridor toward the basin, up to 25m from the actual route with falloff from 13m. Distances use local sphere chords in metres.',
        'maze_domains':'East and west design clusters, 79m and 48m radii; weight eases to zero from 68m and 40m. Radial relief and curvature distinguish broad deposits and still-exposed divides. Registered saddle passages follow their two actual adjacent hollows, with local negative Hessian recovery on incomplete outer pairs.',
        'cap_protection':'Hard-protect every texel containing a subsample at latitude <= -18 degrees or V2 original analytic ice mixture >=0.15; this includes the 20-80 percent transition. Protect all padding that belongs to these texels and their immediate one-pixel bilinear neighbours. On northern rock with residual ice between 2.5 and 15 percent, reduce the revision weight continuously to zero. At the intersecting south edge of the thermal basin the ice protection overrides the four host units.',
        'padding':'Nearest occupied texel ownership following original V2 2x2 bake. Full extension to 8 pixels, smooth decay to the V2 value at 14 pixels. No modifications to other geographic owners. Alpha is absent from the final RGB PNG.',
        'total_pixels':int(mask.size),'allowed_pixels':int(mask.sum()),'changed_pixels':int(changed.sum()),
        'changed_on_surface':int((changed&covered).sum()),'changed_in_padding':int((changed&~covered).sum()),
        'protected_cap_pixels_including_padding':int(protected.sum()),'protected_cap_changed':int((changed&protected).sum()),
        'outside_allowed_mask_changed':int((changed&~mask).sum()),'outside_mask_max_channel_delta':int(np.abs(result.astype('i2')-orig)[~mask].max()),
        'masks':{n:hashlib.sha256((qa/n).read_bytes()).hexdigest() for n in ['Texture_Update_Mask.png','Texture_Changed_Pixels.png','V2_Cap_Protection.png']}}
    (qa/'Texture_Edit_Scope.json').write_text(json.dumps(report,indent=2))
    print(json.dumps(report,indent=2),flush=True)
if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('baseline',type=Path);ap.add_argument('output',type=Path);args=ap.parse_args();run(args.baseline.resolve(),args.output.resolve())
