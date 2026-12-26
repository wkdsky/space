"""Open top-surface navigation reference, in the viewer's Y-up metre coordinates."""
from pathlib import Path
from collections import defaultdict,Counter
import json,math
root=Path(__file__).resolve().parents[1]
def generate():
    t=json.loads((root/'data/terrain.json').read_text(encoding='utf-8'))
    plants=json.loads((root/'data/factories.json').read_text(encoding='utf-8'))['sites']
    addPts=defaultdict(list);vertices={};faces=defaultdict(list)
    def vert(p):
        return vertices.setdefault(tuple(round(z,6) for z in p),len(vertices)+1)
    def tri(name,p,q,r):
        n=(q[2]-p[2])*(r[0]-p[0])-(q[0]-p[0])*(r[2]-p[2])
        if abs(n)<1e-7:return
        if n<0:q,r=r,q
        faces[name].append((vert(p),vert(q),vert(r)))
    def quad(name,p,q,r,s):
        tri(name,p,q,r);tri(name,p,r,s)
    def plus(a,b,t):
        return [a[i]+b[i]*t for i in range(3)]
    def lerp(a,b,t):
        return [(1-t)*a[i]+t*b[i] for i in range(3)]
    for e in t['sockets']:
        a=e['lo'];b=e['hi'];s=e['normal']
        def col(p):
            return round(sum((p[i]-a[i])*s[i] for i in range(3)),7)
        cuts=sorted({col(p) for p in e['edgeA']+e['edgeB']})
        def seam(edge,x):
            for u,v in zip(edge,edge[1:]):
                l,r=col(u),col(v)
                if abs(x-l)<1e-6:return u
                if abs(x-r)<1e-6:return v
                if l<x<r:return lerp(u,v,(x-l)/(r-l))
            raise ValueError(e['id'])
        for x,y in zip(cuts,cuts[1:]):
            ring=[plus(a,s,x),plus(b,s,x),plus(b,s,y),plus(a,s,y)]
            if e['role']=='post_stairs':
                door=next(factory for factory in plants if e['from'].startswith(factory['id']+'_'))
                H=12*math.cos(math.pi/8)
                for corner in (-H*math.sqrt(2)+6,6-H*math.sqrt(2),-H*(math.sqrt(2)-1),H*(math.sqrt(2)-1)):
                    vx=door['gate'][0]+corner
                    if min(ring[0][0],ring[3][0])+1e-6<vx<max(ring[0][0],ring[3][0])-1e-6:
                        ring.append([vx,a[1],a[2]])
            center=lerp(ring[0],ring[2],.5)
            for p,q in zip(ring,ring[1:]+ring[:1]):tri(e['id'],center,p,q)
            for key,c,edge in [('from',a,e['edgeA']),('to',b,e['edgeB'])]:
                l,r=seam(edge,x),seam(edge,y)
                quad(e['id'],l,r,plus(c,s,y),plus(c,s,x))
                addPts[e[key]].extend([l,r])
    for plant in plants:
        # Join the front aisle and two side aisles to the back of the octagonal gate.
        name=plant['id'];x,h,z=plant['gate'];w,d=plant['walkable'];side=w/2-16
        bounds=[-side-3.6,-side+3.6,side-3.6,side+3.6]
        H=12*math.cos(math.pi/8)
        breaks=bounds+[-H*math.sqrt(2)+6,6-H*math.sqrt(2),-H*(math.sqrt(2)-1),H*(math.sqrt(2)-1)]
        for e in t['sockets']:
            if e['role']=='post_stairs' and e['from'].startswith(name+'_'):
                breaks.extend(p[0]-x for p in e['edgeA'])
        def front(i):
            u=min(H,H*math.sqrt(2)-abs(i));p=[x+i,h,z-max(6,u)]
            if u>5.9999:addPts[name].append(p)
            return p
        def pt(i,r=14):return [x+i,h,z-r]
        X=sorted(set(breaks))
        for i,j in zip(X,X[1:]):
            quad('Hall_'+name,front(i),front(j),pt(j),pt(i))
        if name=='A':
            # The pocket meets the full west edge of the front aisle.
            quad('Pickup_A',front(-71.5),front(bounds[0]),pt(bounds[0]),pt(-71.5))
        for i,j in (bounds[:2],bounds[2:]):
            quad('Hall_'+name,pt(i),pt(j),pt(j,d-7),pt(i,d-7))
    for surface in t['surfaces']:
        center=surface['center'];name=surface['id']
        unique={vert(p):p for p in surface['polygon']+addPts[name]}
        ring=sorted(unique.values(),key=lambda p:math.atan2(p[2]-center[2],p[0]-center[0]))
        for l,r in zip(ring,ring[1:]+ring[:1]):tri('Deck_'+name,center,l,r)
    edges=Counter();links=defaultdict(set);incidents=defaultdict(set)
    lines=['# Noctis | conceptual walk surface | Y up, metres | faces point up']
    lines.extend('v %.6f %.6f %.6f'%v for v in vertices)
    for k,seq in faces.items():
        lines.append('g '+k.replace('.','p'))
        for f in seq:
            lines.append('f %d %d %d'%f)
            for a,b in zip(f,f[1:]+f[:1]):
                key=tuple(sorted([a,b]));edges[key]+=1;incidents[key].add(k)
    for adj in incidents.values():
        for k in adj:links[k].update(adj)
    todo=['Deck_H'];seen=set()
    while todo:
        k=todo.pop();seen.add(k);todo.extend(links[k]-seen)
    missing=set(faces)-seen
    for e in t['sockets']:
        adj=links[e['id']]
        for key in ['from','to']:
            d=e[key]
            neighbor='Hall_'+d[0] if '_floor_' in d else 'Deck_'+d if '_bend_' not in d else next(i['id'] for i in t['sockets'] if i['id']!=e['id'] and d in [i['from'],i['to']])
            if neighbor not in adj: print('Failed joint',e['id'],neighbor);missing.add(e['id'])
    report={'groups':len(faces),'triangles':sum(map(len,faces.values())),'vertices':len(vertices),'reachableGroups':len(seen),'nonManifoldEdges':sum(n>2 for n in edges.values()),'openBoundaryEdges':sum(n==1 for n in edges.values()),'disconnected':sorted(missing)}
    print(report)
    assert not missing and not report['nonManifoldEdges']
    (root/'mesh/WalkSurface.obj').write_bytes(('\n'.join(lines)+'\n').encode())
    (root/'reports/walk.json').write_text(json.dumps(report,indent=2),encoding='utf8')
if __name__=='__main__':generate()
