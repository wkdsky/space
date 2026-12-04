"""Attach surveyed 3 m clearance borders to full-resolution, original-camera Cycles frames.

Usage: python vent_clearance_plates.py RELEASE_DIRECTORY RAW_CYCLES_DIRECTORY
"""
import hashlib
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont, PngImagePlugin
from glb_io import read_glb
from validate_mesh import Surface, unit


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def projection(camera, size, points):
    eye = np.array(camera['eye_m'])
    target = np.array(camera['target_m'])
    forward = unit(target-eye)
    right = unit(np.cross(forward, camera['up']))
    up = unit(np.cross(right, forward))
    w,h = size
    pixels_per_m = w / camera['ortho_width_m']
    offsets = np.asarray(points)-target
    return np.stack([w/2+(offsets@right)*pixels_per_m,
                     h/2-(offsets@up)*pixels_per_m], axis=1)


def surface_boundary(surface, landmark, samples=360):
    c = unit(np.array(landmark['unit_dir']))
    east = unit(np.cross([0.,0.,1.], c))
    north = np.cross(c, east)
    az = np.linspace(0,2*np.pi,samples+1)
    angular_radius = landmark['clearance_radius_m']/260.
    directions = c*np.cos(angular_radius)+np.sin(angular_radius)*(
        np.cos(az)[:,None]*east+np.sin(az)[:,None]*north)
    return [surface.hit(direction)['position_m'] for direction in directions]


def dashed_ring(full_frame, xy):
    # Supersample only the annotation. The underlying Cycles pixels are copied 1:1.
    aa=4
    w,h=full_frame.size
    overlay=Image.new('RGBA',(w*aa,h*aa),(0,0,0,0))
    draw=ImageDraw.Draw(overlay)
    dist=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(xy,axis=0),axis=1))]
    count=round(dist[-1]/17)
    period=dist[-1]/count
    for j in range(count):
        s=np.linspace((j+.17)*period,(j+.78)*period,9)
        xx=np.interp(s,dist,xy[:,0])*aa
        yy=np.interp(s,dist,xy[:,1])*aa
        path=list(map(tuple,np.column_stack([xx,yy])))
        draw.line(path,fill=(39,57,64,209),width=aa*3,joint='curve')
        draw.line(path,fill=(228,243,242,242),width=aa,joint='curve')
    overlay=overlay.resize((w,h),Image.Resampling.LANCZOS)
    return Image.alpha_composite(full_frame.convert('RGBA'),overlay).convert('RGB')


def font(size, bold=False):
    name='Bold' if bold else 'Regular'
    return ImageFont.truetype('/usr/share/fonts/opentype/noto/NotoSansCJK-'+name+'.ttc',size,index=2)


def main():
    out,raw = map(Path,sys.argv[1:])
    expected=sha(out/'SM_Europa.glb')
    rig=json.loads((out/'Europa_camera_rig.json').read_text())
    assert rig['sha256']==expected
    cams={camera['id']:camera for camera in rig['cameras']}
    p,ind,*_=read_glb(out/'SM_Europa.glb')
    surface=Surface(p,ind)
    dest=out/'renders'
    dest.mkdir(exist_ok=True)
    landmarks=json.loads((out/'Europa_landmarks.json').read_text())['landmarks']
    for mark in (l for l in landmarks if l['id'].startswith('vent_')):
        key=mark['id']
        record=json.loads((raw/(key+'.json')).read_text())
        camera=cams[key]
        raw_sha=sha(raw/(key+'.png'))
        assert record['source_glb_sha256']==expected and record['camera']==camera
        assert record['render_file_sha256']==raw_sha and record['percentage']==100
        assert record['engine']=='CYCLES' and record['samples']==48
        frame=Image.open(raw/(key+'.png')).convert('RGB')
        assert list(frame.size)==record['resolution']==[1280,800]
        xy=projection(camera,frame.size,surface_boundary(surface,mark))
        assert np.all(xy.min(axis=0)>0) and np.all(xy.max(axis=0)<frame.size)
        plate=Image.new('RGB',(1280,886),(16,25,33))
        plate.paste(dashed_ring(frame,xy))
        draw=ImageDraw.Draw(plate)
        draw.line((0,800,1280,800),fill=(64,89,98),width=1)
        draw.text((23,808),camera['title'],font=font(24,True),fill=(231,240,242))
        lat,lon=mark['lat_lon_deg']
        location=f"{abs(lat):.3f}°{'N' if lat>=0 else 'S'}   {abs(lon):.3f}°{'E' if lon>=0 else 'W'}"
        draw.text((24,848),f"{location}     /     实模面 {mark['face_index']}",font=font(16),fill=(170,193,202))
        draw.text((1255,823),'虚线为槽底留空边界    R = 3.00 m',anchor='rm',font=font(19),fill=(218,232,234))
        draw.text((1255,859),'JUMP TO SPACE   /   EUROPA V2   ·   '+key.upper().replace('_',' '),anchor='rm',font=font(14),fill=(169,190,199))
        info=PngImagePlugin.PngInfo()
        metadata=dict(SourceAsset='SM_Europa.glb',SHA256=expected,Camera=key,
            CameraRig=json.dumps(camera,ensure_ascii=False),RenderSourceSHA256=raw_sha,
            Engine='Blender Cycles CPU, 48 samples',SurfaceRing='3.00 m arc radius on 260 m reference sphere, 360 boundary radial ray hits on the final GLB, orthographic camera from frozen rig',
            SourcePixels='Uncropped 1280x800; ring only overlaid, label outside frame.')
        for k,v in metadata.items():info.add_itxt(k,v)
        path=dest/f'Europa_{key}_clearance.png'
        plate.save(path,pnginfo=info,compress_level=6)
        changed=np.any(np.array(plate)[:800]!=np.array(frame),axis=2)
        print(key,path.name,xy.min(axis=0).round(2),xy.max(axis=0).round(2),'changed_scene_pixels',int(changed.sum()),'of',1280*800,flush=True)


if __name__=='__main__':
    main()
