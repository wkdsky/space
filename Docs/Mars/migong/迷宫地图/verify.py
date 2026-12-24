"""Check original distribution or verify edited files with --working-tree."""
import json,hashlib,math,sys,struct
from pathlib import Path
ROOT=Path(__file__).resolve().parent
def get(path):
    return json.loads((ROOT/path).read_text(encoding='utf8'))
if '--working-tree' not in sys.argv:
    for line in (ROOT/'SHA256SUMS.txt').read_text(encoding='utf8').splitlines():
        h,name=line.split('  ',1)
        if hashlib.sha256((ROOT/name).read_bytes()).hexdigest()!=h:
            raise SystemExit('File hash mismatch: '+name)
    print('SHA-256 OK')
def check(ok,msg):
    if not ok: raise SystemExit(msg)
for record in get('reports/mesh.json'):
    path=ROOT/'mesh'/record['file']
    with path.open('rb') as f:
        marker,v,total,l,what=struct.unpack('<4sIIII',f.read(20))
        check(marker==b'glTF' and v==2 and total==path.stat().st_size and what==0x4e4f534a,str(path))
        obj=json.loads(f.read(l))
        bl,bt=struct.unpack('<II',f.read(8))
        check(bl+f.tell()==total and bt==0x004E4942,'bad binary chunk')
        for block in obj['bufferViews']:check(block.get('byteOffset',0)+block['byteLength']<=bl,'view bounds')
        count=sum(obj['accessors'][p['indices']]['count']//3 for m in obj['meshes'] for p in m['primitives'])
        check(count==record['triangles'],'triangle mismatch')
        print(path.name,count)
t=get('data/terrain.json');a=get('data/anchors.json');s=get('data/routes.json')
check(len({x['id'] for x in a})==len(a),'duplicate anchors')
for x in a:
    u,h,w=x['xyz'];check(math.dist(x['ue_cm'],[-100*w,100*u,100*h])<.0001,'frame conversion')
j=get('reports/joints.json');r=get('reports/regression.json');w=get('reports/walk.json')
check(len(t['sockets'])==j['links'] and j['ends']==len(t['sockets'])*2 and not j['errors'],'joints')
check(w['reachableGroups']==w['groups'] and w['nonManifoldEdges']==0,'walk surface')
check(all(len(l['waystations'])==6 for l in s['main']) and len(s['main'])==4,'stations')
check(len(s['reclaim'])==12 and len(s['patrol'])==2,'service')
check(r['status']=='passed' and not r['clearance']['hits'],'testing')
check(len(get('data/enemies.json')['spawns'])==147,'spawn table')
print('All records consistent')
