"""Render the two decoded releases with the frozen V2 cameras and shader pair.

Usage: python render_v3.py --baseline /path/to/V2 --assets /path/to/V3
The --stage baseline option can be run before the new release GLB is present.
All mattes and borders are confined to review sheets. Raw views have no overlays.
"""
import argparse
import base64
import hashlib
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, PngImagePlugin

from render_triton import Renderer, font, load_mesh

HERE = Path(__file__).resolve().parent
BASE_HASH = '4c42be6a2d4e74bd1c61a6c5d78149601861d8bc0c12bf4d49b99db1aa5ddb6f'
ENTRY = ['Walk_Entrance', 'Walk_Entrance_Rim', 'Walk_Entrance_Main', 'Walk_Main_Route']
MAZE = ['Walk_Maze_Floor', 'Walk_Maze_Saddle', 'Walk_Maze_Wall']
EXTRA = ['Holdout_Entrance', 'Holdout_Maze', 'Holdout_South']
ORBIT = ['Orbit_Front', 'Orbit_East', 'Orbit_Back', 'Orbit_West', 'Orbit_North', 'Orbit_South']
OVERVIEW = ['Thermal_Basin','Pad_Main','Maze_Oblique']
UNLIT = ENTRY + MAZE + EXTRA + ORBIT + OVERVIEW
RECORDS = ['Cameras.json', 'Holdout_Cameras.json']
BG, LINE, PAPER, MUTED, ICE = '#152027', '#35494e', '#f1f1ec', '#b4c2c2', '#dbc1c5'

def sha256(data):
    return hashlib.sha256(data).hexdigest()

def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + '\n')

def read_cameras(folder):
    base = folder / 'previews'
    cams = []
    for filename in RECORDS:
        rec = json.loads((base / filename).read_text())
        assert rec['glb_sha256'] == BASE_HASH
        cams.extend(rec['cameras'])
    assert len(cams) == 29 and len(set(c['id'] for c in cams)) == 29
    return cams

def out_png(root, version, mode, name):
    return root / 'previews' / version / mode / (name + '.png')

def make_tags(sha, **extra):
    tags = PngImagePlugin.PngInfo()
    for k,v in {'source_glb_sha256':sha, **extra}.items():
        tags.add_text(k,str(v))
    return tags

def frame(renderer, c):
    w,h = c['width'],c['height']
    rgba = renderer.draw(round(w*1.25), round(h*1.25),
                         c['VP_row_major'], c['light_VP_row_major'], c['eye'], c['light_dir'])
    return Image.fromarray(rgba).resize((w,h),Image.Resampling.LANCZOS)

def render_model(glb, root, cams, version, subset=None):
    xyz, normal, uv, faces, tex, rough, sha = load_mesh(glb)
    if version == 'V2':
        assert sha == BASE_HASH
    vert, frag = (HERE/'terrain.vert').read_text(), (HERE/'receiver_plane_diagnostic.frag').read_text()
    renderer = Renderer(xyz,normal,uv,faces,tex,rough,1800,1200)
    shader = renderer.compile(vert,frag)
    renderer.program=shader
    renderer.UseProgram(shader)
    for attr, value in [('baseMap',0),('depthMap',1)]:
        renderer.Uniform1i(renderer.loc(shader,attr),value)
    renderer.Uniform1f(renderer.loc(shader,'roughness'),rough)
    for mode in ['corrected','unlit']:
        renderer.UseProgram(shader)
        renderer.Uniform1f(renderer.loc(shader,'flatMode'),1 if mode=='unlit' else 0)
        for c in cams:
            name = c['id']
            if mode=='unlit' and name not in UNLIT:continue
            if subset and name not in subset:continue
            path=out_png(root,version,mode,name)
            path.parent.mkdir(parents=True,exist_ok=True)
            tags=make_tags(sha,camera_id=name, render_mode=mode, fragment_shader_sha256=sha256(frag.encode()))
            frame(renderer,c).save(path,pnginfo=tags)
    print(version, sha, renderer.device, 'done', flush=True)
    return sha

def match_image(path,sha,name):
    with Image.open(path) as src:
        assert src.info['source_glb_sha256']==sha
        assert src.info['camera_id']==name
        return src.convert('RGB')

def review_board(out_dir, name, title, cols, rows, by_id, sha, width):
    pad, gap, title_h, head_h, foot_h = 25,10,75,48,65
    ncols=len(cols)
    w=2*pad+ncols*width+(ncols-1)*gap
    row_sizes=[]
    for label, ids in rows:
        camera=by_id[ids[0]]
        row_sizes.append(round(width*camera['height']/camera['width']))
    height=title_h+head_h+foot_h+sum(h+52 for h in row_sizes)
    board=Image.new('RGB',(w,height),BG); draw=ImageDraw.Draw(board)
    draw.text((pad,14),title,font=font(31,True,True),fill=PAPER)
    draw.line((pad,65,w-pad,65),fill=LINE,width=2)
    for i,(version,mode,label) in enumerate(cols):
        draw.text((pad+i*(width+gap),title_h),label,font=font(20,True,True),fill=ICE if version=='V2' else PAPER)
    y=title_h+head_h
    bindings = []
    for (left,ids),h in zip(rows,row_sizes):
        draw.text((pad,y),left,font=font(17,cjk=True),fill=MUTED)
        y+=32
        for i,(version,mode,label) in enumerate(cols):
            key=ids[i];file=out_png(out_dir,version,mode,key)
            im=match_image(file,sha if version=='V3' else BASE_HASH,key)
            board.paste(im.resize((width,h),Image.Resampling.LANCZOS),(pad+i*(width+gap),y))
            bindings.append({'camera':key,'version':version,'mode':mode,'png':str(file.relative_to(out_dir))})
        y+=h+20
    draw.line((pad,y+1,w-pad,y+1),fill=LINE)
    draw.text((pad,y+9),'V2   '+BASE_HASH,font=font(12),fill=MUTED)
    draw.text((pad,y+29),'V3   '+sha,font=font(12),fill=MUTED)
    board.save(out_dir/'previews'/name,pnginfo=make_tags(sha,v2_glb_sha256=BASE_HASH,render_sources=json.dumps(bindings,ensure_ascii=False)))
    return bindings

def boards(root,cams,sha):
    lookup={c['id']:c for c in cams}
    cols=[('V2','corrected','V2   校正阴影'),('V3','corrected','V3   校正阴影'),
          ('V2','unlit','V2   无光照底色'),('V3','unlit','V3   无光照底色')]
    records={}
    for name,title,keys,width in [
        ('Entrance_Walk_V2_V3.png','热融入口至主坪  /  1.70 m 径向眼高',ENTRY,520),
        ('Maze_Walk_V2_V3.png','哈密瓜皮迷宫  /  1.70 m 径向眼高',MAZE,520),
        ('Holdout_V2_V3.png','热融西肩、西迷宫与南冠  /  三个冻结盲测机位',EXTRA,520),
        ('Orbit_Regression_V2_V3.png','海卫一六面轨道  /  同机位材质回归',ORBIT,350),
        ('Terrain_Overview_V2_V3.png','热融盆地、主坪与迷宫  /  原定斜视机位',OVERVIEW,520)
    ]:
        rows=[(lookup[k]['label'],[k]*4) for k in keys]
        records[name]=review_board(root,name,title,cols,rows,lookup,sha,width)
    keys=ENTRY + MAZE + EXTRA
    name='Unlit_Closeups_V3.png'
    # Put a label above each photograph rather than an ambiguous shared row label.
    pairs=[keys[i:i+2] for i in range(0,len(keys),2)]
    width=675; pad,gap=25,14; h=round(width*900/1440); w=2*pad+gap+2*width
    p=Image.new('RGB',(w,95+len(pairs)*(h+55)+48),BG); d=ImageDraw.Draw(p)
    d.text((pad,13),'步行实模  /  V3 无光照底色',font=font(32,True,True),fill=PAPER)
    d.text((pad,64),'10 个冻结机位   ·   1.70 m 径向眼高   ·   GLB 内嵌 sRGB BaseColor',font=font(15,cjk=True),fill=MUTED)
    y=95;bindings=[]
    for row in pairs:
        for i,key in enumerate(row):
            x=pad+i*(width+gap)
            d.text((x,y+3),lookup[key]['label'],font=font(17,cjk=True),fill=PAPER)
            path=out_png(root,'V3','unlit',key)
            p.paste(match_image(path,sha,key).resize((width,h),Image.Resampling.LANCZOS),(x,y+35))
            bindings.append({'camera':key,'version':'V3','mode':'unlit','png':str(path.relative_to(root))})
        y+=h+55
    d.text((pad,y+9),'V3   '+sha,font=font(12),fill=MUTED)
    p.save(root/'previews'/name,pnginfo=make_tags(sha,render_sources=json.dumps(bindings)))
    records[name]=bindings
    return records

def viewer(base,out,sha):
    view=(base/'Triton_Viewer.html').read_text()
    olds=base64.b64encode((base/'SM_Triton.glb').read_bytes()).decode()
    news=base64.b64encode((out/'SM_Triton.glb').read_bytes()).decode()
    assert view.count(olds)==1
    changed=view.replace(olds,news).replace(BASE_HASH,sha).replace('Triton V2','Triton V3')
    # The shader already has both paths. Use the reviewed receiver-plane path
    # on first open, then let the same V2 control toggle to its legacy mode.
    assert changed.count('flat=false,corrected=false,lp;')==1
    changed=changed.replace('flat=false,corrected=false,lp;', 'flat=false,corrected=true,lp;')
    old_button='id="shadowDiag" type="button" aria-pressed="false" title="按各阴影采样位置修正接收面深度">校正阴影采样</button>'
    new_button='id="shadowDiag" type="button" aria-pressed="true" title="按各阴影采样位置修正接收面深度">恢复原阴影采样</button>'
    assert changed.count(old_button)==1
    changed=changed.replace(old_button,new_button)
    (out/'Triton_Viewer.html').write_text(changed)
    tags=lambda h:dict(re.findall(r'<script[^>]*?id="(\w+)"[^>]*>(.*?)</script>',h,re.S))
    before,after=tags(view),tags(changed)
    for k in ['vs','fs']:assert before[k]==after[k]
    assert json.loads(after['cameras'])==json.loads(before['cameras'].replace(BASE_HASH,sha))
    return {'html_glb_sha256':sha256(base64.b64decode(after['mesh'])),
            'html_sha256':sha256(changed.encode()),'vertex_shader_sha256':sha256(after['vs'].encode()),
            'fragment_shader_sha256':sha256(after['fs'].encode()),'viewer_shader_text_byte_identical':True,
            'initial_mode':'Receiver-plane PCF correction active on first open, matching the V3 comparison boards. 恢复原阴影采样 switches to the legacy V2 mode, and 校正阴影采样 returns to the initial state.'}

def existing_v2_controls(base,root):
    references=[('Orbit_South','corrected','V2_Pole_corrected.png'),
                ('Orbit_South','unlit','V2_Pole_albedo.png')]
    references += [(k,'corrected','V2_Corrected_'+k+'.png') for k in ('South_Cap','Orbit_North','Maze_Oblique','Thermal_Basin')]
    references += [(k,'unlit','V2_Albedo_'+k+'.png') for k in ('Orbit_North','Walk_Maze_Saddle','Walk_Entrance_Main')]
    result=[]
    for key,mode,name in references:
        target=base/'previews/diagnostic'/name
        ref=np.asarray(Image.open(target).convert('RGB'),dtype=np.int16)
        recheck=np.asarray(Image.open(out_png(root,'V2',mode,key)).convert('RGB'),dtype=np.int16)
        delta=np.abs(ref-recheck)
        # The prior pole diagnostic renders both genuine correction and albedo
        # via separately compiled GLSL; 8-bit rounding can differ by one code.
        dr={'camera_id':key,'mode':mode,'V2_release_reference':name,
            'max_channel_code_error':int(delta.max()),'mean_channel_code_error':float(delta.mean()),
            'changed_pixels':int(np.any(delta,axis=-1).sum())}
        assert dr['max_channel_code_error']<=1 and dr['mean_channel_code_error']<.003,dr
        result.append(dr)
    return result

def metrics(root,cams,sha):
    ret=[]
    for c in cams:
        key=c['id']
        for mode in (['corrected','unlit'] if key in UNLIT else ['corrected']):
            src,dst=[out_png(root,v,mode,key) for v in ('V2','V3')]
            x=np.array(match_image(src,BASE_HASH,key),dtype=np.int16)
            y=np.array(match_image(dst,sha,key),dtype=np.int16)
            diff=np.abs(x-y);fg=np.linalg.norm(x-[12,17,21],axis=-1)>45
            changed=np.any(diff!=0,axis=-1)
            xx=x[fg]; yy=y[fg]
            a=xx@np.array([.2126,.7152,.0722]);b=yy@np.array([.2126,.7152,.0722])
            ret.append({'camera_id':key,'mode':mode,'size_px':[c['width'],c['height']],
                        'v2_png_sha256':sha256(src.read_bytes()),'v3_png_sha256':sha256(dst.read_bytes()),
                        'changed_pixels':int(changed.sum()),'foreground_pixels':int(fg.sum()),
                        'percent_changed_in_foreground':round(100*changed[fg].mean(),4),
                        'mean_abs_rgb_foreground_codes':float(diff[fg].mean()),
                        'max_abs_rgb_codes':int(diff.max()),
                        'encoded_srgb_luma_P10_P50_P90_V2':np.percentile(a,[10,50,90]).tolist(),
                        'encoded_srgb_luma_P10_P50_P90_V3':np.percentile(b,[10,50,90]).tolist()})
    return ret

def main():
    a=argparse.ArgumentParser(description=__doc__)
    a.add_argument('--baseline',type=Path,required=True)
    a.add_argument('--assets',type=Path,required=True)
    a.add_argument('--stage',choices=['baseline','revised','all'],default='all')
    a.add_argument('--only',nargs='+',help='Partial preview of listed camera IDs only')
    args=a.parse_args();base=args.baseline.resolve();root=args.assets.resolve()
    for p in [root/'previews',root/'qa']:p.mkdir(parents=True,exist_ok=True)
    assert sha256((base/'SM_Triton.glb').read_bytes())==BASE_HASH
    assert args.only is None or set(args.only)<=set(c['id'] for c in read_cameras(base))
    cams=read_cameras(base)
    if args.stage in ('all','baseline'):
        render_model(base/'SM_Triton.glb',root,cams,'V2',args.only)
    if args.stage=='baseline':return
    sha=render_model(root/'SM_Triton.glb',root,cams,'V3',args.only)
    if args.only:return
    for name in RECORDS:
        text=(base/'previews'/name).read_bytes()
        assert BASE_HASH.encode() in text
        (root/'previews'/name).write_bytes(text.replace(BASE_HASH.encode(),sha.encode()))
    compare=boards(root,cams,sha)
    data={'v2_glb_sha256':BASE_HASH,'v3_glb_sha256':sha,'source_glb_sha256':sha,
          'camera_parameters_changed':0,'original_cameras':26,'holdout_cameras':3,
          'supersampling':'V2 1.25x linear supersampling and Lanczos downsampling to each native film size.',
          'render_shader_vertex_sha256':sha256((HERE/'terrain.vert').read_bytes()),
          'render_shader_fragment_sha256':sha256((HERE/'receiver_plane_diagnostic.frag').read_bytes()),
          'render_modes':{'corrected':'Published V2 receiver-plane PCF shader; flatMode=0.',
                          'unlit':'Same shader; flatMode=1 returns the filtered GLB BaseColor directly.'},
          'image_comparison':'Native PNGs compared channel by channel. Changed pixel and max counts include all pixels. Foreground metrics condition on baseline RGB distance from [12,17,21] >45 to omit sky and antialiased silhouettes. Y-prime denotes encoded Rec.709 coefficients, not calibrated scene luminance.',
          'published_v2_control_comparisons':existing_v2_controls(base,root),
          'frames':metrics(root,cams,sha),'boards':compare,'viewer':viewer(base,root,sha)}
    write_json(root/'qa/Render_V2_V3.json',data)

if __name__=='__main__':
    main()
