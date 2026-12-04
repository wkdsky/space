"""Independent V2/V3 GLB colour and camera witness measurements; no V3 paint code is used."""
import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import sys
import numpy as np
from scipy.spatial import cKDTree
from PIL import Image

REF = 420.
WEIGHTS = np.array([.2126,.7152,.0722])
XYZ = np.array([[.4124564,.3575761,.1804375],[.2126729,.7151522,.072175],[.0193339,.119192,.9503041]])
WHITE=np.array([.95047,1.,1.08883])

def unit(q):
    return q/np.linalg.norm(q,axis=-1,keepdims=True)
def direction(ll):
    lat,lon=np.radians(np.asarray(ll,dtype=float)).T
    return np.stack([np.cos(lat)*np.cos(lon),np.cos(lat)*np.sin(lon),np.sin(lat)],axis=-1)
def latlon(q):
    q=unit(q)
    return np.rad2deg(np.stack([np.arcsin(q[...,2]),np.arctan2(q[...,1],q[...,0])],-1))
def geodist(u,v):
    return 2*REF*np.arcsin(np.minimum(1,np.linalg.norm(u-v,axis=-1)/2))
def around(ll,r0,r1,step=1,sector=None):
    d=direction(ll);lat,lon=np.deg2rad(ll)
    e=np.array([-np.sin(lon),np.cos(lon),0]);n=np.cross(d,e)
    a=np.arange(-r1,r1+step,step)
    x,y=np.meshgrid(a+.173*step,a+.291*step);r=np.hypot(x,y)
    keep=(r>=r0)&(r<=r1)
    if sector is not None:
        center,half=sector
        keep &= abs((np.degrees(np.arctan2(x,y))-center+180)%360-180)<=half
    r=r[keep]; tangent=x[keep,None]*e+y[keep,None]*n
    return np.cos(r/REF)[:,None]*d+np.sinc(r/(np.pi*REF))[:,None]*tangent/REF
def fetch_image(m):
    material=m.j['materials'][m.p['material']]['pbrMetallicRoughness']
    index=m.j['textures'][material['baseColorTexture']['index']]['source']
    view=m.j['bufferViews'][m.j['images'][index]['bufferView']]
    off=view.get('byteOffset',0);raw=m.bin[off:off+view['byteLength']]
    return np.asarray(Image.open(io.BytesIO(raw)).convert('RGB')),hashlib.sha256(raw).hexdigest()
def bilinear(image,uv):
    xy=uv*np.array(image.shape[1::-1])-.5
    xy0=np.floor(xy).astype(int); frac=xy-xy0
    result=np.zeros((len(xy),3),float)
    for dy in (0,1):
        for dx in (0,1):
            w=(frac[:,0] if dx else 1-frac[:,0])*(frac[:,1] if dy else 1-frac[:,1])
            result+=image[(xy0[:,1]+dy)%image.shape[0],(xy0[:,0]+dx)%image.shape[1]]*w[:,None]
    return result
def color_spaces(rgb):
    a=rgb/255
    linear=np.where(a<=.04045,a/12.92,((a+.055)/1.055)**2.4)
    xyz=(linear@XYZ.T)/WHITE
    d=6/29
    f=np.where(xyz>d**3,np.cbrt(xyz),xyz/(3*d*d)+4/29)
    lab=np.array([116*f[:,1]-16,500*(f[:,0]-f[:,1]),200*(f[:,1]-f[:,2])]).T
    return linear@WEIGHTS,lab
def camera_surface(m,c,w=192,h=120):
    # Z clip and perspective-correct triangle attributes at pixel centres. Keep nearest visible face.
    eye=np.asarray(c['eye']);vp=np.asarray(c['VP_row_major'])
    xyz=m.v[:,[0,2,1]]*np.array([1,1,-1]); clip=np.c_[xyz,np.ones(len(xyz))]@vp.T
    ctri=clip[m.f]
    inside=np.stack([ctri[:,:,3]+ctri[:,:,j]*sign for j in range(3) for sign in (-1,1)],axis=2)
    valid=np.all(inside.max(axis=1)>=0,axis=-1)
    pix=np.mgrid[:h,:w].reshape(2,-1)
    zbuf=np.full(h*w,np.inf);hits=np.full(h*w,-1);weights=np.zeros((h*w,3))
    def project(q,bc,fi):
        ndc=q[:,:2]/q[:,3,None]
        s=np.stack([(ndc[:,0]+1)*w/2-.5,(1-ndc[:,1])*h/2-.5],axis=-1)
        mn=np.maximum(np.ceil(s.min(0)).astype(int),0);mx=np.minimum(np.floor(s.max(0)).astype(int),[w-1,h-1])
        if np.any(mx<mn):return
        yy,xx=np.mgrid[mn[1]:mx[1]+1,mn[0]:mx[0]+1];x=xx.ravel()-s[0,0];y=yy.ravel()-s[0,1]
        e1=s[1]-s[0];e2=s[2]-s[0];den=e1[0]*e2[1]-e2[0]*e1[1]
        if abs(den)<1.e-12:return
        b=(x*e2[1]-y*e2[0])/den;c0=(y*e1[0]-x*e1[1])/den
        wb=np.array([1-b-c0,b,c0]).T
        relevant=wb.min(1)>=-1e-10
        if not relevant.any():return
        k=(yy*w+xx).ravel()[relevant];wb=wb[relevant]/q[:,3]
        depth=1/wb.sum(1);closer=depth<zbuf[k]
        k=k[closer];dst=depth[closer];zbuf[k]=dst;hits[k]=fi;weights[k]=(wb[closer]@bc)*dst[:,None]
    for fi in np.flatnonzero(valid):
        q=ctri[fi];side=q[:,3]+q[:,2]
        if side.min()>0:project(q,np.eye(3),fi);continue
        poly=[]
        for b in range(3):
            a=(b-1)%3;pa=np.r_[q[a],np.eye(3)[a]];pb=np.r_[q[b],np.eye(3)[b]]
            if (side[a]<0)!=(side[b]<0):
                t=side[a]/(side[a]-side[b]);poly.append(pa+t*(pb-pa))
            if side[b]>=0:poly.append(pb)
        for j in range(1,len(poly)-1):
            v=np.array([poly[0],poly[j],poly[j+1]]);project(v[:,:4],v[:,4:],fi)
    use=hits>=0;faces=hits[use]
    wp=np.einsum('ni,nij->nj',weights[use],m.tr[faces])
    uv=np.einsum('ni,nij->nj',weights[use],m.uv[m.f[faces]])
    return wp,uv,pix[:,use].T,faces
def measure(before,after,out):
    sys.path.insert(0,str(before/'scripts'))
    from audit import Mesh,sample_glb_surface
    d=json.loads((before/'scripts/design.json').read_text())
    eng=json.loads((before/'Engineering.json').read_text())
    old,new=[Mesh(b/'SM_Triton.glb') for b in (before,after)]
    assert np.array_equal(old.tr,new.tr) and np.array_equal(old.uv,new.uv)
    png2,sha2=fetch_image(old);png3,sha3=fetch_image(new)
    assert np.all(np.array(png2.shape)==[2048,2048,3])
    ent=d['entrance']['lat_lon_deg'];pad=d['pads'][0]['lat_lon_deg']
    roots={c['id']:c for c in d['maze']['clusters']};names=list(roots)
    zone_points={}
    for name,v in roots.items():
        reg={}
        for role,source in [('floor','floor_centers'),('saddle','saddle_points')]:
            reg[role]=[s['lat_lon_deg'] for s in d['maze'][source] if s['cluster']==name]
        reg['ridge']=[[s[side]['lat_deg'],s[side]['lon_deg']] for s in eng['maze_sections'] if s['id'].startswith(name) for side in ('left_ridge','right_ridge')]
        zone_points[name]=reg
    summary={};examples=[];rows=[];med={};contrasts=[]
    def save(group,zone,ll,c2,c3,px=None,face=None):
        key=group+'/'+zone;n=len(ll)
        if not n:return
        info={'samples':n};med[key]={}
        for version,col,sha in [('V2',c2,old.sha),('V3',c3,new.sha)]:
            y,lab=color_spaces(col);p=[.1,.5,.9];rgb=np.quantile(col,p,axis=0).round(3)
            yl=np.quantile(y,p).round(7);light=np.quantile(lab[:,0],p).round(4);center=np.median(lab,axis=0)
            med[key][version]=center;info[version]=dict(encoded_RGB_p10_p50_p90=rgb.tolist(),linear_relative_Y_p10_p50_p90=yl.tolist(),CIELAB_Lstar_p10_p50_p90=light.tolist(),CIELAB_median=center.round(4).tolist())
            rows.append(dict(v2_glb_sha256=old.sha,v3_glb_sha256=new.sha,group=group,zone=zone,version=version,n=n,R_p50=rgb[1,0],G_p50=rgb[1,1],B_p50=rgb[1,2],Y_p10=yl[0],Y_p50=yl[1],Y_p90=yl[2],Lstar_p10=light[0],Lstar_p50=light[1],Lstar_p90=light[2],a_star_p50=center[1],b_star_p50=center[2]))
            for k,q0 in enumerate(light):
                j=int(abs(lab[:,0]-q0).argmin())
                ex=dict(v2_glb_sha256=old.sha,v3_glb_sha256=new.sha,group=group,zone=zone,version=version,Lstar_percentile=[10,50,90][k],lat_deg=float(ll[j,0]),lon_deg=float(ll[j,1]),R=float(col[j,0]),G=float(col[j,1]),B=float(col[j,2]),Y=float(y[j]),Lstar=float(lab[j,0]),face_id=(int(face[j]) if face is not None else int(old.ray(direction(ll[j]))[0])),sample_row_120=(int(px[j,0]) if px is not None else ''),sample_col_192=(int(px[j,1]) if px is not None else ''))
                examples.append(ex)
        summary[key]=info
    def pair(group,a,b):
        if group+'/'+a not in med or group+'/'+b not in med:return
        cs={};rec={'group':group,'a':a,'b':b}
        for version in ('V2','V3'):
            v=med[group+'/'+b][version]-med[group+'/'+a][version]
            cs[version]=dict(Lstar_b_minus_a=round(float(v[0]),3),deltaE76_of_median_Lab=round(float(np.linalg.norm(v)),3))
        rec.update(cs);contrasts.append(rec)
    def phys(group,zone,dirs):
        _,a=sample_glb_surface(old,dirs,png2);_,b=sample_glb_surface(new,dirs,png3)
        save(group,zone,latlon(dirs),a,b)
    for group,sector in [('basin_whole',None),('basin_west_shoulder',(299,37))]:
        for zone,(r0,r1) in [('floor',(0,16)),('annulus',(21,34)),('shoulder',(40,48))]:
            phys(group,zone,around(ent,r0,r1,.82,sector))
        # Keep the fourth layer in the global group; the west shoulder is physically distinct from the pad.
        if sector is None:phys(group,'pad',around(pad,0,31,.90))
        for a,b in [('floor','annulus'),('annulus','shoulder'),('shoulder','pad')]:pair(group,a,b)
    pd=direction(pad);e=np.array([-np.sin(np.deg2rad(pad[1])),np.cos(np.deg2rad(pad[1])),0]);n=np.cross(pd,e)
    az=np.degrees(np.arctan2(np.dot(direction(ent),e),np.dot(direction(ent),n)))%360
    for name,r0,r1 in [('pad',24,32),('outside',39,46)]:phys('pad_entry_facing_basin',name,around(pad,r0,r1,.6,(az,36)))
    pair('pad_entry_facing_basin','outside','pad')
    for name,reg in zone_points.items():
        for role in ('floor','saddle','ridge'):
            ds=np.concatenate([around(ll,0,2.4,.70) for ll in reg[role]])
            phys(name,role,ds)
        for a,b in [('floor','saddle'),('saddle','ridge'),('floor','ridge')]:pair(name,a,b)
    cameras=[]
    for manifest in ('Cameras.json','Holdout_Cameras.json'):
        cameras+=json.loads((before/'previews'/manifest).read_text())['cameras']
    camera_summary={}
    for c in cameras:
        key=c['id']
        if not ('Entrance' in key or 'Main_Route' in key or 'Maze' in key or key=='Holdout_South') or 'eye_height_m' not in c:continue
        wp,uv,px,faces=camera_surface(old,c);u=unit(wp);ll=latlon(u)
        rgb2=bilinear(png2,uv);rgb3=bilinear(png3,uv);rad=np.linalg.norm(wp,axis=1)
        cam_eye=np.asarray(c['eye'])[[0,2,1]]*[1,-1,1]
        distance=np.linalg.norm(wp-cam_eye,axis=1)
        obj={'visible_terrain_samples':len(px),'total_sample_pixels':192*120,'focus_visible_within_80m':int(np.sum(distance<=80)),'foot_lat_lon_deg':c['foot_lat_lon_deg'],'bearing_deg':c['bearing_deg']}
        camera_summary[key]=obj
        close=distance<=80
        save(key,'all_visible_terrain',ll,rgb2,rgb3,px,faces)
        if 'South' in key:
            obj['max_abs_encoded_RGB_delta_all_visible']=float(abs(rgb3-rgb2).max())
            continue
        if 'Maze' in key:
            cluster='west_labyrinth' if key=='Holdout_Maze' else 'east_labyrinth'
            pts=zone_points[cluster]; inside=geodist(u,direction(roots[cluster]['lat_lon_deg']))<=roots[cluster]['radius_m']
            # Per-pixel radius relative to the nearest measured floor & paired crest in its datum frame.
            secs=[x for x in eng['maze_sections'] if x['id'].startswith(cluster)]
            floor_tree=cKDTree(direction([[x['floor']['lat_deg'],x['floor']['lon_deg']] for x in secs]))
            _,ix=floor_tree.query(u);floor_r=np.array([x['floor']['surface_radius_m'] for x in secs])[ix]
            crest_r=np.array([.5*(x['left_ridge']['surface_radius_m']+x['right_ridge']['surface_radius_m']) for x in secs])[ix]
            grade=(rad-floor_r)/(crest_r-floor_r)
            sd_chord=cKDTree(direction(pts['saddle'])).query(u)[0]
            sd=2*REF*np.arcsin(np.minimum(1,sd_chord/2))
            label={'saddle':(sd<=5.5),'floor':(grade<=.32)&(sd>5.5),'ridge':(grade>=.77)&(sd>5.5)}
            label={k:v & inside for k,v in label.items()}
        else:
            radius=geodist(u,direction(ent));dist_pad=geodist(u,pd)
            obj['visible_geodesic_radius_from_entrance_m_min_max']=[float(radius.min()),float(radius.max())]
            obj['visible_geodesic_radius_from_pad_m_min_max']=[float(dist_pad.min()),float(dist_pad.max())]
            obj['all_terrain_distance_from_eye_m_min_max']=[float(distance.min()),float(distance.max())]
            route=np.concatenate([around(point,0,.01,.003) for point in d['routes'][0]['waypoints']])
            near_route=2*REF*np.arcsin(np.minimum(1,cKDTree(route).query(u)[0]/2))<=16
            label={'floor':radius<=16,'annulus':(radius>=21)&(radius<=34),'shoulder':((radius>=40)&(radius<=50)|((radius>=40)&near_route))&(dist_pad>=39),'pad':dist_pad<=32}
        for role,mask in label.items():
            mask=mask&close
            if np.sum(mask)>=12:save(key,role,ll[mask],rgb2[mask],rgb3[mask],px[mask],faces[mask])
            obj['visible_'+role+'_samples_within_80m']=int(np.sum(mask))
        for a,b in [('floor','annulus'),('annulus','shoulder'),('shoulder','pad'),('floor','saddle'),('saddle','ridge'),('floor','ridge')]:pair(key,a,b)
        if key=='Holdout_Maze':
            tight={'saddle':sd<=3.,'floor':(grade<=.23)&(sd>7.5),'ridge':(grade>=.90)&(sd>7.5)}
            for role,mask in tight.items():
                take=mask&inside&close
                if take.sum()>=12:save(key+'_narrow',role,ll[take],rgb2[take],rgb3[take],px[take],faces[take])
                obj['narrow_visible_'+role+'_samples_within_80m']=int(np.sum(take))
            for a,b in [('floor','saddle'),('saddle','ridge'),('floor','ridge')]:pair(key+'_narrow',a,b)

    out.mkdir(parents=True,exist_ok=True)
    data={'v2_glb_sha256':old.sha,'v3_glb_sha256':new.sha,'v2_embedded_png_sha256':sha2,'v3_embedded_png_sha256':sha3,
      'methods':{'samples':'Identical UV via both GLBs. Bilinear interpolation of 8-bit encoded RGB at measured coordinates, converted to linear sRGB IEC 61966-2-1. Linear relative luminance Y = .2126R+.7152G+.0722B, CIELAB uses D65. Quantiles per zone and equal projected area for world grid. DeltaE76 is Euclidean distance of median Lab triples. No lighting or tone mapping.',
      'basin':'Entire azimuth, including pre-existing ice where basin overlaps southern cap. Separate west-facing azimuth 299 ± 37 deg, north clockwise east. Whole cap or sector r0–16m floor; 21–34m transition; 40–48m outer shoulder. The pad hemisphere facing the basin is sampled independently inside 24–32m vs outside 39–46m within 36° either side of bearing toward entrance.',
      'maze':'Each frozen registered hollow centre and saddle site receives a disk of radius 2.4m. Crests use the measured left and right ridge maxima of the original deposited 11 transverse sections. East and west reported separately. Zones are fixed before reading V3 colour.',
      'cameras':'Nearest visible triangle at pixel centre from original frozen view-projection matrices, using homogeneous near clipping and perspective-correct barycentric interpolation at 192×120. Whole terrain includes every visible hit. Each hit samples the embedded base mip bilinearly, without screen-derivative mip or lighting; these values describe visible-surface reflectance and are not pixel values extracted from lit renders. Region metrics require >=12 samples within 80m; zero or fewer are recorded individually. Crops are never selected from texture colour.',
      'camera_maze':'Radial relief (true hit radius minus nearest measured section floor) divided by that section crest-to-floor height. Registered saddles within 5.5m take priority. Floor fraction <=.32, ridge >=.77; intermediate wall unclassified. Within original core disks. Camera result is a geometry classification independent of new paint. West holdout additionally reports a tighter aperture with saddle distance <=3m, floor relative height <=.23 or crest >=.90, excluding the first 7.5m around a saddle from floor and crest.',
      'camera_entrance':'Same zone trim as physical tests. Shoulder extends to 50m or within 16m of a registered route waypoint; near the pad a 39m inner exclusion keeps pad distinct. Unclassified transitions omitted only in zone-specific summaries.'},
      'world_witness_centres':zone_points,'zones':summary,'median_contrasts':contrasts,'camera_visibility':camera_summary}
    (out/'Material_Zones_V2_V3.json').write_text(json.dumps(data,ensure_ascii=False,indent=2))
    for name,data0 in [('Material_Zones_V2_V3.csv',rows),('Material_Sample_Witnesses.csv',examples)]:
        with (out/name).open('w',newline='') as ff:
            w=csv.DictWriter(ff,fieldnames=list(data0[0]));w.writeheader();w.writerows(data0)
    for item in contrasts:
        if item['group'] in ('basin_whole','basin_west_shoulder','east_labyrinth','west_labyrinth','pad_entry_facing_basin'):
            print(item['group'],item['a'],item['b'],item['V2'],item['V3'])
if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('baseline',type=Path);ap.add_argument('release',type=Path);ap.add_argument('out',type=Path)
    a=ap.parse_args();measure(a.baseline,a.release,a.out)
