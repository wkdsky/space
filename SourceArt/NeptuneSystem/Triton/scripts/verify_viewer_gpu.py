"""Pixel-test the actual shader text, GLB and camera records embedded in the HTML.

This exercises the payload and GPU independent of a window system. The Node
contract separately covers the viewer's DOM events and JavaScript draw calls.
"""
import argparse
import base64
import hashlib
import json
import re
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

from render_triton import load_mesh, Renderer


def program_settings(render, program, roughness, *, flat, correction):
    render.UseProgram(program)
    for name, value in [('baseMap', 0), ('depthMap', 1)]:
        render.Uniform1i(render.loc(program, name), value)
    for name, value in [('flatMode', flat), ('correctReceiver', correction), ('roughness', roughness)]:
        render.Uniform1f(render.loc(program, name), value)


def main():
    p=argparse.ArgumentParser()
    p.add_argument('viewer', type=Path)
    a=p.parse_args()
    asset=a.viewer.parent
    html=a.viewer.read_text()
    snippets=dict(re.findall(r'<script[^>]*?id="(\w+)"[^>]*>(.*?)</script>',html,re.S))
    binary=base64.b64decode(snippets['mesh'])
    assert binary==(asset/'SM_Triton.glb').read_bytes()
    with tempfile.TemporaryDirectory() as tmp:
        f=Path(tmp)/'from_html.glb'
        f.write_bytes(binary)
        xyz,norm,uv,idx,im,rough,sha=load_mesh(f)
    cams={c['id']:c for c in json.loads(snippets['cameras'])}
    r=Renderer(xyz,norm,uv,idx,im,rough,1800,1200)
    prog=r.compile(snippets['vs'],snippets['fs'])
    r.program=prog
    checks=[]
    samples=[
        ('Orbit_South',0,1,'V3/corrected/Orbit_South.png'),
        ('Orbit_South',1,1,'V3/unlit/Orbit_South.png'),
        ('Walk_Maze_Saddle',0,1,'V3/corrected/Walk_Maze_Saddle.png'),
        ('Walk_Entrance_Main',1,1,'V3/unlit/Walk_Entrance_Main.png'),
        ('Holdout_Entrance',1,1,'V3/unlit/Holdout_Entrance.png'),
        ('Holdout_Maze',0,1,'V3/corrected/Holdout_Maze.png'),
    ]
    for key,albedo,correct,filename in samples:
        c=cams[key]
        program_settings(r,prog,rough,flat=albedo,correction=correct)
        w,h=c['width'],c['height']
        pix=r.draw(round(w*1.25),round(h*1.25),np.array(c['VP_row_major']),np.array(c['light_VP_row_major']),c['eye'],c['light_dir'])
        rgb=np.asarray(Image.fromarray(pix).resize((w,h),Image.Resampling.LANCZOS),dtype=np.int16)
        if filename is None:
            filename=f'holdouts/{key}.png'
        ref=np.asarray(Image.open(asset/'previews'/filename).convert('RGB'),dtype=np.int16)
        delta=np.abs(rgb-ref)
        checks.append({'camera':key,'albedo':bool(albedo),'correct_receiver':bool(correct),'reference':filename,
                       'max_abs_rgb':int(delta.max()),'mean_abs_rgb':float(delta.mean()),'changed_pixel_count':int(np.any(delta,axis=-1).sum())})
        assert int(delta.max())<=2 and float(delta.mean())<.002,checks[-1]
    record={'glb_sha256':sha,'viewer_sha256':hashlib.sha256(a.viewer.read_bytes()).hexdigest(),'renderer':r.device,'payload':'Compiled the exact vertex and fragment shader source embedded in the HTML. Triangles, normals, UV, image and camera matrices were decoded from the HTML. EGL/GLES3 framebuffer readbacks are compared at native resolution to formal/diagnostic PNGs.','scope':'GPU and embedded payload only. Refer to viewer_checks.json for independent JavaScript and DOM event contracts.','checks':checks}
    (asset/'qa/viewer_gpu_checks.json').write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps(checks))

if __name__=='__main__':
    main()
