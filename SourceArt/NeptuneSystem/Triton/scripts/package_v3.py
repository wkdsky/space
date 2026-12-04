"""Verify the material-only release, write SHA256SUMS, and read every ZIP member back."""
from pathlib import Path
import argparse,base64,hashlib,json
from zipfile import ZipFile,ZIP_DEFLATED
from PIL import Image
from patch_glb_v3 import V2,digest,chunks

BOARDS=('Entrance_Walk_V2_V3.png','Maze_Walk_V2_V3.png','Holdout_V2_V3.png','Unlit_Closeups_V3.png','Orbit_Regression_V2_V3.png')
def pack(root,target):
    root=root.resolve();target=target.resolve()
    if root in target.parents:raise ValueError('Write the zip outside the release tree.')
    model=(root/'SM_Triton.glb').read_bytes();h=digest(model)
    load=lambda name:json.loads((root/name).read_bytes())
    proof=load('qa/FreezeDiff_V2_V3.json')
    assert proof['v3_glb_sha256']==h and proof['v2_glb_sha256']==V2
    assert proof['all_binary_data_before_png']['changed_bytes']==0
    payload=(root/'T_Triton_BaseColor.png').read_bytes()
    assert payload in model and digest(payload)==load('Engineering.json')['material_uv']['texture_sha256']
    assert all(not proof['accessors'][s]['changed_bytes'] for s in ('POSITION','NORMAL','TEXCOORD_0','indices'))
    assert load('qa/NativePairReadback_V2_V3.json')['v3_glb_sha256']==h
    assert len(load('previews/Cameras.json')['cameras'])==26 and len(load('previews/Holdout_Cameras.json')['cameras'])==3
    assert base64.b64encode(model) in (root/'Triton_Viewer.html').read_bytes()
    for n in ('Engineering.md','qa/Material_Zones_V2_V3.json','qa/viewer_browser_checks.json'):
        assert h in (root/n).read_text(),n
    renders=load('qa/Render_V2_V3.json')
    assert renders['v3_glb_sha256']==h and renders['viewer']['html_sha256']==digest((root/'Triton_Viewer.html').read_bytes())
    assert renders['viewer']['viewer_shader_text_byte_identical']
    for frame in renders['frames']:
        for ver in ('V2','V3'):
            image=root/'previews'/ver/frame['mode']/(frame['camera_id']+'.png')
            assert digest(image.read_bytes())==frame[ver.lower()+'_png_sha256'],str(image)
    mask_meta=load('qa/Texture_Edit_Scope.json')
    assert mask_meta['v3_glb_sha256']==h
    for n,expected in mask_meta['masks'].items():assert digest((root/'qa'/n).read_bytes())==expected,n
    for n in sorted((root/'qa').glob('*.json')):assert h in n.read_text(),str(n)
    for n in sorted((root/'qa').glob('*.csv')):
        with n.open() as f:
            f.readline()
            assert h in f.readline(),str(n)
    for n in BOARDS:
        with Image.open(root/'previews'/n) as im:
            assert h in str(im.info),n
            im.verify()
    for n in ('Triton.blend','SM_Triton.fbx','qa/Texture_Update_Mask.png','scripts/README.md','scripts/rebuild_v3.py'):
        assert (root/n).stat().st_size>0,n
    files={p.relative_to(root).as_posix():digest(p.read_bytes()) for p in sorted(root.rglob('*'))
           if p.is_file() and p.name!='SHA256SUMS.txt' and '__pycache__' not in p.parts and p.suffix not in ('.pyc','.blend1')}
    manifest=''.join(f'{hsh}  {name}\n' for name,hsh in files.items()).encode()
    (root/'SHA256SUMS.txt').write_bytes(manifest)
    files['SHA256SUMS.txt']=digest(manifest)
    target.parent.mkdir(exist_ok=True,parents=True)
    tmp=target.with_name(target.name+'.partial')
    with ZipFile(tmp,'w',compression=ZIP_DEFLATED,compresslevel=5) as z:
        for n in sorted(files):z.write(root/n,n)
    with ZipFile(tmp) as z:
        assert z.testzip() is None and len(z.infolist())==len(files) and set(z.namelist())==set(files)
        for n,sha in files.items():assert digest(z.read(n))==sha,n
    tmp.replace(target)
    print(f'{len(files)} files; {target.stat().st_size:,} bytes; SHA-256 {digest(target.read_bytes())}')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('release',type=Path);p.add_argument('archive',type=Path)
    a=p.parse_args();pack(a.release,a.archive)
