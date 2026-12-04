"""Bind the frozen V1 inspection rig and six additional offset ground stations to the release GLB."""
from pathlib import Path
import sys, json, hashlib
import numpy as np
from validate_mesh import glb, Surface, arc, ang, unit
R=260.
def load(path): return json.loads(path.read_text())
def at(stations,ds,s):
    j=np.clip(np.searchsorted(stations,s)-1,0,len(ds)-2)
    a,b=ds[j:j+2];p=arc(a,b,(s-stations[j])/(stations[j+1]-stations[j]))
    h=unit(b-p*(p@b))
    return p,h
def bind(base,out,design):
    raw,doc,png,p,indices,uv=glb(out/'SM_Europa.glb')
    surf=Surface(p,indices)
    rig=load(base/'Europa_camera_rig.json');frozen=len(rig['cameras'])
    main_hash=hashlib.sha256(raw).hexdigest()
    rig['baseline_sha256']=rig['sha256'];rig['sha256']=main_hash
    dr=load(design)
    lm={k['id']:k for k in load(base/'Europa_landmarks.json')['landmarks']}
    old=np.array([unit(c['details']['ground_hit_m']) for c in rig['cameras'] if c['group']=='walk'])
    def append(key,title,reference,dirs,fraction,cross,pitch,yaw):
        ds=unit(np.asarray(dirs))
        st=np.r_[0,np.cumsum(ang(ds[:-1],ds[1:])*R)]
        p,t=at(st,ds,st[-1]*fraction);side=unit(np.cross(p,t))
        d=unit(p*np.cos(cross/R)+side*np.sin(cross/R));t=unit(t-d*(t@d));side=unit(np.cross(d,t))
        forward=unit(t*np.cos(np.deg2rad(yaw))+side*np.sin(np.deg2rad(yaw)))
        ground=surf.hit(d);eye=d*(ground['surface_radius_m']+1.70)
        look=unit(forward*np.cos(np.deg2rad(pitch))+d*np.sin(np.deg2rad(pitch)))
        nearest=float(np.min(ang(old,d))*R)
        rig['cameras'].append(dict(id=key,title=title,group='walk',eye_m=eye.tolist(),target_m=(eye+look*24).tolist(),up=d.tolist(),sun_from=unit(d*.53-side*.8+t*.16).tolist(),ortho_width_m=None,horizontal_fov_deg=72,details=dict(ground_hit_m=ground['position_m'],eye_height_radial_m=1.70,look_pitch_deg=pitch,reference=reference,reference_fraction=fraction,reference_station_m=st[-1]*fraction,lateral_offset_m=cross,ground_face_index=ground['face_index'],ground_lat_lon_deg=ground['lat_lon_deg'],nearest_V1_walk_station_m=nearest)))
    defs=[('walk_new_L1','L1 西段 · 外肩','L1',.145,10.0,-7,-18),('walk_new_L2','L2 南段 · 内坡','L2',.365,-4.6,-9,13),('walk_new_main_trough','主坪至槽底 · 坪内过渡','main_pad_to_trough',.29,0,-5,4),('walk_new_main_chaos','主坪至混沌区 · 路线中段','main_pad_to_chaos',.56,0,-6,0),('walk_new_backup','备坪至槽底 · 路线中段','backup_pad_to_trough',.49,0,-6,0),('walk_new_chaosB','混沌区 B · 冻缝对侧','chaos_B_crossing',.56,0,-10,15)]
    for k,title,ref,fraction,offset,pitch,yaw in defs:
        if ref in ('L1','L2'):
            dirs=next(l['dirs'] for l in dr['lines'] if l['id']==ref)
        else:dirs=[w['unit_dir'] for w in lm[ref]['waypoints']]
        append(k,title+' · 1.70 m',ref,dirs,fraction,offset,pitch,yaw)
    assert rig['cameras'][:frozen]==load(base/'Europa_camera_rig.json')['cameras']
    (out/'Europa_camera_rig.json').write_text(json.dumps(rig,ensure_ascii=False,indent=2))
    return rig
if __name__=='__main__':bind(Path(sys.argv[1]),Path(sys.argv[2]),Path(sys.argv[3]))
