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
from csv import DictReader
assets={}
for record in get('reports/mesh.json'):
    path=ROOT/'mesh'/record['file']
    with path.open('rb') as f:
        marker,v,total,l,what=struct.unpack('<4sIIII',f.read(20))
        check(marker==b'glTF' and v==2 and total==path.stat().st_size and what==0x4e4f534a,str(path))
        obj=json.loads(f.read(l))
        assets[path.stem]=obj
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
e=get('reports/encounter.json')
check(e['status']=='passed' and len(e['runs'])==64,'chamber tests')
check({(r['n'],r['mask']) for r in e['runs']}=={(i,m) for i in range(1,5) for m in range(16)},'matrix')
check(e['linked']['stageDone'] and e['linked']['chip'] and e['linked']['qty']>0,'linked')
check(e['noFire120']==[30,5] and e['closed96']==[0,5],'caps')
for r in e['runs']:
    check(abs(r['ordinary']+r['emp']+r['crucible']-r['max'])<.001,'HP ledger')
    check(r['emp']==(r['max']/4 if r['mask']&1 else 0),'A')
    check(r['crucible']==(r['max']/4 if r['mask']&4 else 0),'C')
    check(('aim' if r['mask']&2 else 'flood') in r['trace'],'B')
    check(not r['groundPeak'] if r['mask']&8 else 0<r['groundPeak']<=30,'D')
o=(ROOT/'mesh/HallWalk.obj').read_text().splitlines()
check(len([s for s in o if s.startswith('f ')])==e['model']['triangles'],'chamber floor')
print('64 runs and 4 factory links OK')
# Check the high-risk integration points directly in the released data, not just in logs.
k=get('data/encounter.json');graph=get('data/skill_graph.json')
check(k['version']==3 and 'pads' not in k and 'safeR' not in k,'unexpected safe floor')
check(k['threshold']==[r['atOrBelow'] for r in graph['forms'][1:]],'phase thresholds')
check([r['form'] for r in graph['forms']]==[r['form'] for r in k['phases']]==e['linked']['forms'],'form identifiers')
check(graph['scope']['lobbySnapshot']==['dry','furnace','sealed'] and e['linked']['owners']==[7,1,0,0],'inventory ownership')
check(k['ground']['cap']==30 and k['air']['cap']==5 and k['emp']==.025 and k['meltdown']==.25,'hard limits')
check(all(a in graph['actions'] for r in e['runs'] for a in r['trace']),'missing state definition')
check({(t['n'],t['mask']) for t in e['timelines']}=={(1,0),(1,15),(4,0),(4,15)},'timelines')
check(e['waves']==dict(feet=54,oneJump=77,twoJumps=100,dash=54),'waves')
check(e['current']==dict(pool=74,slope=74,rim=74,anvil=74,jumpOnTime=100,late=74,early=74,dash=74),'wet field')
for v in o:
    if not v.startswith('v '):continue
    x,y,z=map(float,v.split()[1:])
    check(abs(y-2.8*min(1,max(0,(math.hypot(x,z)-27)/7)))<.00001,'raised floor island')
with open(ROOT/'data/chamber_ue_cm.csv',encoding='utf-8-sig') as csvfile:
    pts={r['Name']:r for r in DictReader(csvfile)}
check(len(pts)==e['model']['anchors']==26 and not any(p.startswith('pads') for p in pts),'sockets')
def parts(scene,name):
    model=assets[scene]
    nodes=[n for n in model['nodes'] if n['name']==name]
    check(len(nodes)==1,'missing or duplicate '+name)
    return model['meshes'][nodes[0]['mesh']]['primitives']
def box(scene,name):
    ps=parts(scene,name)
    v=[assets[scene]['accessors'][p['attributes']['POSITION']] for p in ps]
    return [(min(a['min'][i] for a in v),max(a['max'][i] for a in v)) for i in range(3)]
check(sum(assets['ChamberActors']['accessors'][p['indices']]['count'] for p in parts('ChamberActors','Mantis.Cube'))==36,'cube triangles')
check(all(abs(b-a-1.8)<1e-5 for a,b in box('ChamberActors','Mantis.Cube')),'cube dimensions')
gate=next(f['gate'] for f in get('data/factories.json')['sites'] if f['id']=='A')
check(len(set(o['id'] for o in k['looseItems']))==len(k['looseItems'])==10,'items')
for item in k['looseItems']:
    key=item['id'];x,y,z=[a+b+c for a,b,c in zip(gate,k['mineInserts']['A'],item['offset'])]
    m=box('Mine','Pickup.'+key)
    check(math.dist([x,y,z],[(m[0][0]+m[0][1])/2,m[1][0],(m[2][0]+m[2][1])/2])<.0001,key+' GLB')
    check(math.dist([-100*z,100*x,100*y],[float(pts[key]['UE_'+a]) for a in 'XYZ'])<.0001,key+' UE')
check('g Pickup_A' in (ROOT/'mesh/WalkSurface.obj').read_text(),'A pickup aisle')
print('A pickups, cube, floor, skills and phase events OK')
