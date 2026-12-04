"""Build a self-contained offline asset viewer from the exact validated GLB and Cycles still."""
from pathlib import Path
import sys, json, hashlib, base64, io
from PIL import Image
root = Path(__file__).resolve().parent
out = Path(sys.argv[1]).resolve()
poster = Path(sys.argv[2]).resolve()
rig = json.loads((out / 'Europa_camera_rig.json').read_text())
raw = (out / 'SM_Europa.glb').read_bytes()
sha = hashlib.sha256(raw).hexdigest()
assert sha == rig['sha256']
preview = Image.open(poster).convert('RGB')
preview.thumbnail((960,960), Image.Resampling.LANCZOS)
encoded = io.BytesIO()
preview.save(encoded,format='JPEG',quality=88,optimize=True)
page = (root/'viewer_v2.html.in').read_text()
page = page.replace('VIEWER_SCRIPT_HERE',(root/'viewer_v2.js').read_text()).replace('POSTER_URL_HERE','data:image/jpeg;base64,'+base64.b64encode(encoded.getvalue()).decode()).replace('HASH_HERE',sha).replace('RIG_JSON_HERE',json.dumps(rig,ensure_ascii=False)).replace('GLB_BASE64_HERE',base64.b64encode(raw).decode())
(out/'Europa_viewer.html').write_text(page)
print('Viewer',sha,len(rig['cameras']),'cameras',len(page),'characters')
