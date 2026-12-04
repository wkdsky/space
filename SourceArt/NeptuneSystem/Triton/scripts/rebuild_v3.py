"""Rebuild Triton V3 from the original, unpacked Triton V2 and the delivered V3 scripts."""
import argparse,os,shutil,subprocess,sys,tempfile
from pathlib import Path
from patch_glb_v3 import digest,V2

def run(base,out,archive):
    base=base.resolve();out=out.resolve();archive=archive.resolve();here=Path(__file__).resolve().parent
    assert digest((base/'SM_Triton.glb').read_bytes())==V2
    if base==out or out in base.parents or base in out.parents or (out.exists() and any(out.iterdir())):
        raise ValueError('Use an empty, separate output directory to protect the input files.')
    out.mkdir(parents=True,exist_ok=True);qa=out/'qa';qa.mkdir()
    shutil.copytree(here,out/'scripts',ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
    scr=out/'scripts';glb=out/'SM_Triton.glb';viewer=out/'Triton_Viewer.html'
    env={**os.environ,'PYTHONDONTWRITEBYTECODE':'1','OPENBLAS_NUM_THREADS':'1','OMP_NUM_THREADS':'2'}
    def cmd(*args):
        subprocess.run(list(map(str,args)),env=env,check=True)
    def py(file,*args):
        cmd(sys.executable,scr/file,*args)
    def blender(file,*args):
        cmd('blender','-b','-t','2','--python-exit-code','1','-P',scr/file,'--',*args)
    py('paint_triton_v3.py',base,out)
    py('patch_glb_v3.py',base/'SM_Triton.glb',out/'T_Triton_BaseColor.png',glb)
    py('frozen_data_v3.py',base,out)
    blender('native_v3.py',base,out)
    blender('verify_native_v3.py',base,out)
    blender('interchange_check.py',out)
    py('freeze_v3.py',base,out)
    py('material_zones_v3.py',base,out,qa)
    py('pixel_scope_v3.py',base,out,qa)
    py('surface_coverage_v3.py',base,out)
    py('material_transects_v3.py',base,out,qa)
    py('color_transect_v3.py',base,out)
    py('pad_contact_v3.py',base,out)
    py('render_v3.py','--baseline',base,'--assets',out)
    with tempfile.TemporaryDirectory() as cache:
        py('screen_zone_review.py','--baseline',base,'--assets',out,'--cache',cache)
    cmd('node',scr/'verify_viewer.mjs',viewer)
    py('verify_viewer_gpu.py',viewer)
    py('webkit_virtual_display.py',viewer)
    py('report_v3.py',out)
    py('package_v3.py',out,archive)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for field in ('v2','output','archive'):p.add_argument(field,type=Path)
    v=p.parse_args();run(v.v2,v.output,v.archive)
