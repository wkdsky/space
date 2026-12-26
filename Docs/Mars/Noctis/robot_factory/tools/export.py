# Executed by tests/run.py after loading the offline app.
import runpy,struct
encode=runpy.run_path(str(r/'tools/mesh.py'))['encode']
snap=page.evaluate((r/'tools/snapshot.js').read_text(encoding='utf8'))
assert snap['ctr']>800
report=encode(snap,'ReclaimHub')
data=(r/'mesh/ReclaimHub.glb').read_bytes()
assert struct.unpack('<4sII',data[:12])==(b'glTF',2,len(data))
n=struct.unpack('<I',data[12:16])[0];g=json.loads(data[20:20+n])
names=[m['name'] for m in g['meshes']]
assert len([s for s in names if s.startswith("Trays.")])==15 and len([s for s in names if s.startswith("Hatches.")])==6
assert all(v.get('byteOffset',0)+v['byteLength']<=g['buffers'][0]['byteLength'] for v in g['bufferViews'])
report.update(names=names)
(r/'reports/mesh.json').write_text(json.dumps(report,indent=2),encoding='utf8')
print(report['groups'],report['triangles'])
mine=page.evaluate((r/'tools/mine.js').read_text(encoding='utf8'))
assert mine['ctr']>20000
base=encode(mine,'MineV4_Socket')
assert base['triangles']>100000
(r/'reports/mine.json').write_text(json.dumps(base,indent=2),encoding='utf8')
print(base)
