"""Export exactly the five-line work area, without camera, animated parts or UI."""
from pathlib import Path
import json, subprocess
from mesh import encode
root=Path(__file__).resolve().parents[1]
script="""
const THREE=require('./vendor/three.min.js'),fs=require('fs');
const sp=['flow','deck'].map(k=>fs.readFileSync('src/'+k+'.js','utf8')).join('\\n');
const data=Function("THREE",sp+';return makeDeck(null)(Flow.blue("five"))')(THREE);
process.stdout.write(JSON.stringify(data))
"""
raw=json.loads(subprocess.check_output(['node','-e',script],cwd=root))
report=encode(raw,'Workshop')
assert report['groups']==72,report
(root/'reports/workshop.json').write_text(json.dumps(report,indent=2))
print(report)
