"""Seal a release only after verifying public identity, 28 camera records and all deliverables."""
from pathlib import Path
import json,hashlib,shutil,zipfile,sys,re,base64
from frozen_accessors import compare
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def seal(base,out,dest):
    out=out.resolve();dest.mkdir(parents=True,exist_ok=True)
    req=['Europa.blend','SM_Europa.fbx','SM_Europa.glb','T_Europa_BaseColor.png','Europa_landmarks.json','Europa_validation_report.md','Europa_validation_report.json','Europa_viewer.html','Europa_camera_rig.json','Europa_atlas.json','README.md']
    assert all((out/r).is_file() for r in req)
    fixed=compare(base,out)
    rev=out/'review_data'
    j=json.loads((out/'Europa_validation_report.json').read_text())
    assert fixed==j['frozen_against_v1'] and all(j['checks'].values())
    assert json.loads((rev/'viewer_qa.json').read_text())==j['viewer_qa']
    html=(out/'Europa_viewer.html').read_text()
    candidates=re.findall(r'[A-Za-z0-9+/=]{100000,}',html)
    assert any(base64.b64decode(s)==(out/'SM_Europa.glb').read_bytes() for s in candidates)
    assert len(list((out/'renders').glob('*.png')))==45
    assert len(list(rev.glob('route_*.csv')))==6
    assert j['render_audit']['full_frames']==28
    files=[f for f in sorted(out.rglob('*')) if f.is_file() and f.name!='SHA256SUMS.txt']
    assert not any(f.suffix in ('.pyc','.blend1') for f in files)
    manifest=out/'SHA256SUMS.txt';entries={f.relative_to(out).as_posix():sha(f) for f in files}
    manifest.write_text(''.join(f'{h}  {name}\n' for name,h in entries.items()))
    archive=dest/'Europa_V2_AssetPack.zip';tmp=dest/'Europa_V2_AssetPack.assembling'
    with zipfile.ZipFile(tmp,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6,allowZip64=True) as z:
        for f in files+[manifest]:z.write(f,arcname=f.relative_to(out))
    with zipfile.ZipFile(tmp) as z:
        assert z.testzip() is None and set(z.namelist())==set(entries)|{'SHA256SUMS.txt'}
        for n,v in entries.items():assert hashlib.sha256(z.read(n)).hexdigest()==v
    tmp.replace(archive)
    links={req[7]:'Europa_V2_viewer.html',req[5]:'Europa_V2_validation_report.md',req[6]:'Europa_V2_validation_report.json','SHA256SUMS.txt':'Europa_V2_SHA256SUMS.txt'}
    for n in ['Europa_Orbit_V1_V2','Europa_Surface_Overview','Europa_Orbit_Overview','Europa_Lineae_1p70m_V1_V2','Europa_Chaos_1p70m_V1_V2','Europa_New_Walk_Stations','Europa_Chaos_V1_V2','Europa_Lineae_V1_V2','Europa_Pads','Europa_Three_Measured_Sections','Europa_Vents','Europa_Walk_V1_V2']:
        links['renders/'+n+'.png']=n+'.png' if 'V1_V2' in n else n.replace('Europa_','Europa_V2_')+'.png'
    for src,dst in links.items():shutil.copyfile(out/src,dest/dst)
    print('ZIP',archive.stat().st_size,sha(archive),'files',len(files)+1,'manifest rows',len(files))
if __name__=='__main__':seal(*map(Path,sys.argv[1:4]))
