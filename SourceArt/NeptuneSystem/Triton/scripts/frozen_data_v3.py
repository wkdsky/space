"""Publish V2 witness records unaltered, with a current hash binding and an exact V2 reference."""
from pathlib import Path
import argparse,json
from patch_glb_v3 import digest,V2
CSVS=('qa/cross_sections.csv','qa/region_face_coverage.csv','qa/route_waypoints.csv','qa/route_face_crossings.csv')
CAMS=('previews/Cameras.json','previews/Holdout_Cameras.json')
FROZEN=('Triton_landmarks.json',*CSVS,*CAMS)
def stage(base,out):
    assert digest((base/'SM_Triton.glb').read_bytes())==V2
    signature=digest((out/'SM_Triton.glb').read_bytes())
    for name in (*FROZEN,'Engineering.json'):
        o=(base/name).read_bytes()
        assert V2.encode() in o
        reference=out/'qa/v2_reference'/name
        reference.parent.mkdir(exist_ok=True,parents=True)
        reference.write_bytes(o)
        if name!='Engineering.json':
            destination=out/name
            destination.parent.mkdir(exist_ok=True,parents=True)
            destination.write_bytes(o.replace(V2.encode(),signature.encode()))
    eng=json.loads((base/'Engineering.json').read_bytes())
    eng.pop('v2_uv_and_albedo_audit')
    eng['glb_sha256']=signature
    eng['material_uv']['texture_sha256']=digest((out/'T_Triton_BaseColor.png').read_bytes())
    eng['v3_local_basecolor_revision']={
        'v2_glb_sha256':V2,'v3_glb_sha256':signature,'v2_engineering_reference':'qa/v2_reference/Engineering.json',
        'allowed_asset_change':'One local repaint of the existing 2048² sRGB baseColorTexture',
        'geometry_proof':'qa/FreezeDiff_V2_V3.json','regional_color_distributions':'qa/Material_Zones_V2_V3.json',
        'paint_mask':'qa/Texture_Update_Mask.png','report':'Engineering.md',
        'changed_areas':['thermal basin / connecting corridor / main landing pad','east and west playable labyrinth cores'],
        'camera_count':29,'paired_render_mode':'Previously released V2 receiver-plane corrected shadows, plus unlit albedo'}
    (out/'Engineering.json').write_text(json.dumps(eng,indent=2,ensure_ascii=False)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('v2',type=Path);p.add_argument('v3',type=Path)
    a=p.parse_args();stage(a.v2,a.v3)
