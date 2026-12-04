"""Compare actual no-light PNG pixels within independently projected physical zones.

The diagnostic ID material renders the original triangle positions and camera at
native resolution. It is discarded after classifying pixels. Colours are read
from the unmodified V2/V3 unlit photographs and never from the ID pass.
"""
import argparse
import json
import hashlib
from pathlib import Path

import numpy as np
from scipy.ndimage import binary_erosion
from PIL import Image

from render_triton import Renderer, load_mesh, direction
from render_v3 import BASE_HASH, HERE, ENTRY, MAZE, EXTRA, OVERVIEW, read_cameras, out_png, write_json

LABELS = ('basin_floor','basin_slope','outer_shoulder','main_landing_pad',
          'maze_floor','maze_saddle','maze_divide')

def vexpr(latlon):
    return 'vec3('+','.join(f'{n:.10f}' for n in direction(latlon))+')'

def marking_shader(design,engineering):
    def per_points(points,lab):
        return ''.join('d=dot(q,'+vexpr(c)+');if(d>closest){group='+str(lab)+';closest=d;}\n' for c in points)
    mz=design['maze']
    floor=[o['lat_lon_deg'] for o in mz['floor_centers']]
    saddle=[o['lat_lon_deg'] for o in mz['saddle_points']]
    tops=[]
    for s in engineering['maze_sections']+engineering['maze_supplementary_sections']:
        tops.extend([[s[k]['lat_deg'],s[k]['lon_deg']] for k in ('left_ridge','right_ridge')])
    groups=per_points(floor,5)+per_points(saddle,6)+per_points(tops,7)
    waypoints=next(r['waypoints'] for r in design['routes'] if r['id']=='entrance_to_main')
    # Exact closest point on each short-arc segment via its gnomonic projection.
    route=''.join('channel=min(channel,segment(q,'+vexpr(a)+','+vexpr(b)+'));\n' for a,b in zip(waypoints,waypoints[1:]))

    return """#version 300 es
precision highp float;
in vec3 pos;
out vec4 color;
float arc(vec3 q, vec3 center) {
    return 420.0*atan(length(cross(q,center)),dot(q,center));
}
float segment(vec3 q,vec3 a,vec3 b){
    vec3 n=normalize(cross(a,b));
    vec3 foot=normalize(q-dot(q,n)*n);
    if(dot(cross(a,foot),n)>=0.0 && dot(cross(foot,b),n)>=0.0) return arc(q,foot);
    return min(arc(q,a),arc(q,b));
}
void main(){
  vec3 q=normalize(pos);
  float d=0.0;
  int group=0;
  float closest=cos(4.0/420.0);
  """ + groups + """
  float r=arc(q,"""+vexpr(design['entrance']['lat_lon_deg'])+""");
  float pad=arc(q,"""+vexpr(design['pads'][0]['lat_lon_deg'])+""");
  float channel=10000.;
  """+route+"""
  if(r>39.5 && pad>37.5 && channel<10.) group=3;
  if(pad>37.5 && pad<48.) group=3;
  if(r<16.0) group=1;
  else if(r>20.0 && r<35.5) group=2;
  else if(r>39.5 && r<51.0) group=3;
  if(pad<33.) group=4;
  color=vec4(float(group)/255.0,0.0,0.0,1.0);
}"""

def mark(root,baseline,cache):
    cache.mkdir(parents=True,exist_ok=True)
    design=json.loads((baseline/'scripts/design.json').read_text())
    eng=json.loads((baseline/'Engineering.json').read_text())
    glb=baseline/'SM_Triton.glb'
    xyz,nor,uv,idx,tex,rough,sha=load_mesh(glb)
    assert sha==BASE_HASH
    renderer=Renderer(xyz,nor,uv,idx,tex,rough,1800,1200)
    renderer.program=renderer.compile((HERE/'terrain.vert').read_text(),marking_shader(design,eng))
    for c in read_cameras(baseline):
        if c['id'] not in set(ENTRY+MAZE+EXTRA+OVERVIEW):continue
        rgb=renderer.draw(c['width'],c['height'],c['VP_row_major'],c['light_VP_row_major'],c['eye'],c['light_dir'])
        # Valid rendered surface masks have zero G and B; the default sky is [12,17,21].
        classes=np.where((rgb[...,1]==0)&(rgb[...,2]==0),rgb[...,0],0)
        Image.fromarray(classes).save(cache/(c['id']+'.png'))

def summarize(rgb):
    codes=rgb @ np.array([.2126,.7152,.0722])
    return {'RGB_sRGB_median':np.median(rgb,axis=0).tolist(),
            'Yprime_P10_P50_P90_sRGB_codes':np.percentile(codes,[10,50,90]).round(3).tolist(),
            'thermal_hue_R_minus_B_median':float(np.median(rgb[:,0]-rgb[:,2]))}

def measure(root,basename,cache):
    dest=root/'qa'
    revised=hashlib.sha256((root/'SM_Triton.glb').read_bytes()).hexdigest()
    report={'v2_glb_sha256':BASE_HASH,'v3_glb_sha256':revised,
            'method':'Frozen GLB and camera are used for a separate frontmost-surface GL ID pass. Each material uses the same triangle positions and depth testing. The exact class ID pixels are eroded by two native pixels to exclude antialias/filter boundaries. Colour statistics come from the unlit official release PNGs. All fully/mostly occluded or out-of-view zones (<30 interior pixels) are recorded with their support and no estimate.',
            'zones':'Basin floor r<16m, slope 20<r<35.5m, shoulder 39.5<r<51m and connecting bedrock within 10m of the entire frozen route outside the shoulder/pad transitions, including the 37.5–48m pad shoulder, pad interior r<33m. Maze samples are 4m spherical neighborhoods around 23 design floor sites, 62 registered saddles and the measured left/right ridge hits of all 23 frozen cross-sections; the closest marked site wins. All definitions independent of colour and camera.',
            'luma':'Encoded 8-bit Y-prime, Rec.709 coefficients in sRGB code space. R minus B refers to encoded warmth.',
            'cameras':[]}
    for key in ENTRY+MAZE+EXTRA+OVERVIEW:
        cls=np.asarray(Image.open(cache/(key+'.png')))
        ims={v:np.asarray(Image.open(out_png(root,v,'unlit',key)).convert('RGB'),dtype='int16') for v in ('V2','V3')}
        rows=[]
        labs=range(1,5) if key in ENTRY or key in ('Holdout_Entrance','Thermal_Basin','Pad_Main') else range(5,8) if key in MAZE or key in ('Holdout_Maze','Maze_Oblique') else []
        for label in labs:
            mask=binary_erosion(cls==label,iterations=2);n=int(mask.sum())
            row={'zone':LABELS[label-1],'interior_pixels':n}
            if n>=30:
                row.update({v:summarize(im[mask]) for v,im in ims.items()})
            rows.append(row)
        report['cameras'].append({'camera_id':key,'zones':rows})
    write_json(dest/'Closeup_Screen_Zones.json',report)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--baseline',type=Path,required=True);ap.add_argument('--assets',type=Path,required=True)
    ap.add_argument('--cache',type=Path,required=True)
    ap.add_argument('--stage',choices=['mark','measure','all'],default='all')
    a=ap.parse_args()
    if a.stage in ['mark','all']:mark(a.assets,a.baseline,a.cache)
    if a.stage in ['measure','all']:measure(a.assets,a.baseline,a.cache)
