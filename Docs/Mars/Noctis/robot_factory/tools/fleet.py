# Run through tests/run.py.
import runpy
encode=runpy.run_path(str(r/'tools/mesh.py'))['encode']
fleet=page.evaluate((r/'tools/fleet.js').read_text(encoding='utf8'))
report=encode(fleet,'Fleet')
assert report['groups']==3
(r/'reports/fleet.json').write_text(json.dumps(report,indent=2))
print(report)
