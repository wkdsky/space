"""Verify every full captured frame against the render record and the paired V1 camera."""
import json,hashlib,sys
from pathlib import Path
from PIL import Image,ImageChops

def read(p):return json.loads(p.read_text())
def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
def audit(base,out):
    rig=read(out/'Europa_camera_rig.json');ref=read(base/'Europa_camera_rig.json')
    old=read(base/'review_data/render_provenance.json')
    raw=out.parent/'work/raw'
    h1=sha(base/'SM_Europa.glb');h2=sha(out/'SM_Europa.glb')
    assert rig['sha256']==h2 and ref['sha256']==h1 and old['glb_sha256']==h1
    assert rig['render']==ref['render'] and rig['cameras'][:len(ref['cameras'])]==ref['cameras']
    assert len(ref['cameras'])==22 and len(rig['cameras'])==28
    results={}; images={}
    for i,cam in enumerate(rig['cameras']):
        k=cam['id'];rec=read(raw/(k+'.json'));fi=out/'renders'/(k+'.png');orig=raw/(k+'.png')
        assert rec['source_glb_sha256']==h2 and cam==rec['camera'] and rec['render_file_sha256']==sha(orig)
        assert rec['engine']=='CYCLES' and rec['samples']==48 and rec['percentage']==100
        with Image.open(fi) as ann, Image.open(orig) as fr:
            assert ann.info['SHA256']==h2 and (ann.width,ann.height-60)==fr.size
            assert ImageChops.difference(ann.convert('RGB').crop((0,0,fr.width,fr.height)),fr.convert('RGB')).getbbox() is None
            assert list(fr.size)==rec['resolution']
        rec.update(annotated_png='renders/'+fi.name,annotated_sha256=sha(fi),bottom_caption_height_px=60)
        if k in old['views']:
            a=old['views'][k]
            assert cam==a['camera'] and all(rec[g]==a[g] for g in ('resolution','percentage','samples','engine','Blender'))
            assert sha(base/a['annotated_png'])==a['annotated_sha256']
            rec.update(same_V1_camera_lighting_and_frame=True,V1_reference_file_sha256=a['annotated_sha256'])
        results[k]=rec
    for file in sorted((out/'renders').glob('*.png')):
        with Image.open(file) as im:
            assert im.info['SHA256']==h2
            if 'V1_V2' in file.name:assert im.info['BaselineSHA256']==h1
            images[file.name]=dict(size=list(im.size),sha256=sha(file),camera=im.info.get('Camera'),paired_v1=('V1_V2' in file.name))
    save=dict(glb_sha256=h2,baseline_sha256=h1,rig='Europa_camera_rig.json',rig_sha256=sha(out/'Europa_camera_rig.json'),original_rig_sha256=sha(base/'Europa_camera_rig.json'),render_script_byte_identical_to_V1=sha(Path(__file__).with_name('render_glb.py'))==sha(base/'scripts/render_glb.py'),render_settings=rig['render'],views=results,plates=images)
    assert save['render_script_byte_identical_to_V1']
    (out/'review_data/render_provenance.json').write_text(json.dumps(save,ensure_ascii=False,indent=2)+'\n')
    return save
if __name__=='__main__':audit(*map(Path,sys.argv[1:3]))
