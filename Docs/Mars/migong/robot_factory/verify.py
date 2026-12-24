"""Verify the unmodified V7 handoff using only the Python standard library."""
from pathlib import Path
from hashlib import sha256
import json,struct
root=Path(__file__).resolve().parent
lines=(root/'SHA256SUMS.txt').read_text(encoding='utf8').splitlines()
for line in lines:
 h,name=line.split('  ',1)
 p=root/name
 assert p.is_file() and sha256(p.read_bytes()).hexdigest()==h, name
for p in (root/'mesh').glob('*.glb'):
 with p.open('rb') as f:
  assert struct.unpack('<4sII',f.read(12))==(b'glTF',2,p.stat().st_size)
  length,kind=struct.unpack('<I4s',f.read(8))
  assert kind==b'JSON'
  assert json.loads(f.read(length))['meshes']
for p in root.rglob('*.json'):json.loads(p.read_text(encoding='utf8'))
assert len(list((root/'layouts').glob('*.json')))==10
assert 'All 13 groups passed.' in (root/'reports/engine.txt').read_text(encoding='utf8')
assert 'PASS dispatch' in (root/'reports/ui.txt').read_text(encoding='utf8')
assert 'PASS host' in (root/'reports/panel.txt').read_text(encoding='utf8')
assert 'no shader errors' in (root/'reports/deck.txt').read_text(encoding='utf8')
assert json.loads((root/'reports/workshop.json').read_text())['groups']==72
assert json.loads((root/'data/flow.json').read_text(encoding='utf8'))['dimensions']==[56,34]
assert json.loads((root/'data/host_example.json').read_text(encoding='utf8'))['shop']['line']['v']==7
print('Verified',len(lines),'files, 10 layouts, application assets and test reports.')
