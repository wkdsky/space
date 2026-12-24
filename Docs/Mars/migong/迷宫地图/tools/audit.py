"""Geometry regression checks. Standard library, XZ planar coordinates in metres."""
from pathlib import Path
import json,math,csv,itertools
BASE=Path(__file__).resolve().parents[1]
def v(p):return (p[0],p[2])
def sub(a,b):return (a[0]-b[0],a[1]-b[1])
def dot(a,b):return a[0]*b[0]+a[1]*b[1]
def seg(a,b,p):
    d=sub(b,a); u=sub(p,a); t=max(0,min(1,dot(d,u)/max(1e-12,dot(d,d))))
    return math.hypot(u[0]-d[0]*t,u[1]-d[1]*t)
def pairs(poly):return zip(poly,poly[1:]+poly[:1])
def dist(a,b):
    return min(min(seg(c,d,p) for c,d in zip(q,q[1:]) for p in r) for q,r in [(a,b),(b,a)])
def overlap(P,Q):
    """Strict interior depth using a separating axis on every hull edge."""
    best=math.inf
    for hull in P,Q:
        for a,b in pairs(hull):
            d=sub(b,a);l=math.hypot(*d)
            if l<1e-7:continue
            n=(d[1]/l,-d[0]/l)
            aa=[dot(x,n) for x in P];bb=[dot(x,n) for x in Q]
            best=min(best,min(max(aa),max(bb))-max(min(aa),min(bb)))
            if best<-1e-7:return best
    return best
def audit(plan,dest):
    decks={p['id']:p for p in plan['surfaces']}; links=plan['sockets']
    bad=[]; mouths={}; report=[];gaps=[]; check=0;no=0
    def fail(*msg):bad.append(' '.join(map(str,msg)))
    footprints=[]
    for name,o in decks.items():
        y=o['center'][1]
        footprints.append((name,[v(x) for x in o['polygon']],y,y))
    for link in links:
        name=link['id']; angle=link['angle']
        if angle>40.0001 or link['run']<.22 or abs(link['riser'])>.211: fail('grade',name)
        cover=[v(p) for p in link['outline']]
        low,high=sorted((link['lo'][1],link['hi'][1]))
        footprints.append((name,cover,low,high))
        for key,end,bound in [('from','edgeA','lo'),('to','edgeB','hi')]:
            deck=link[key];edge=[v(p) for p in link[end]];flush=depth=0
            if deck in decks:
                polygon=[v(p) for p in decks[deck]['polygon']]
                flush=max(min(seg(a,b,p) for a,b in pairs(polygon)) for p in edge+[((a[0]+b[0])/2,(a[1]+b[1])/2) for a,b in zip(edge,edge[1:])])
                depth=max(0,overlap(cover,polygon))
                if flush>1e-5 or depth>1e-5:fail('edge',name,deck,flush,depth)
                # Verify the transition plate touches the deck on its shared edge only.
                for a,b in zip(edge,edge[1:]):
                    l=v(link[bound]);s=v(link['normal'])
                    def target(p):
                        t=dot(sub(p,l),s)
                        return (l[0]+t*s[0],l[1]+t*s[1])
                    plate=[a,b,target(b),target(a)]
                    intrusion=overlap(plate,polygon)
                    if intrusion>1e-5:fail('apron',name,deck,intrusion)
                    footprints.append((name+'@'+deck,plate,link[bound][1],link[bound][1]))
                mouths.setdefault(deck,[]).append((name,edge))
            else:
                if link['role'] not in ('post_stairs','post_bridge'):fail('unbound',deck)
            report.append([name,link['role'],deck,key,link['steps'],round(link['width'],4),round(angle,4),round(flush,7),round(depth,7),json.dumps(link[end],separators=(',',':'))])
    # Include both sides of every platform. A factory turning seam is a continuous span.
    for deck,entries in mouths.items():
        for (i,a),(j,b) in itertools.combinations(entries,2):
            d=dist(a,b)
            if d<.25:fail('adjacent',deck,i,j,d)
            gaps.append((d,deck,i,j))
    for (i,P,lo,hi),(j,Q,lo2,hi2) in itertools.combinations(footprints,2):
        if i.split('@')[0]==j.split('@')[0]:continue
        if max(lo,lo2)-min(hi,hi2)>=3.5:continue
        if max(x for x,z in P)<min(x for x,z in Q) or max(x for x,z in Q)<min(x for x,z in P):continue
        check+=1
        k=overlap(P,Q)
        if k>1e-5: fail('overlap',i,j,round(k,4))
    # The central geometry must match by reflecting about x=0. Colours and decoration are free.
    ids=[(1,15),(2,16),(3,17),(4,18),(5,19),(55,63),(56,64),(57,65),(60,68),(61,69),(62,70),(89,90),(91,93),(92,94)]
    errors=[]
    for l,r in ids:
        a,b=links[l-1],links[r-1]
        for t in ['a','b','lo','hi','edgeA','edgeB','outline']:
            dst={'a':'b','b':'a','lo':'hi','hi':'lo','edgeA':'edgeB','edgeB':'edgeA'}.get(t,t) if l==89 else t
            x=a[t];y=b[dst]
            if t not in ('edgeA','edgeB','outline'):x,y=[x],[y]
            for m in x:
                err=min(math.dist((-m[0],m[1],m[2]),n) for n in y);errors.append(err)
                if err>1e-5:fail('mirror',l,r,t,err)
    for name in ['H','J049','J050','LIFT','KEY','CROSS']:
        if abs(decks[name]['center'][0])>1e-6:fail('axis',name)
    assert len(links)==102 and len(report)==204
    dest.mkdir(exist_ok=True)
    with open(dest/'joints.csv','w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f);w.writerow(['segment','role','node','end','steps','width_m','angle_deg','max_gap_m','intrusion_m','seam_xyz_m']);w.writerows(report)
    out=dict(schema='noctis.joints.1',surfaces=len(decks),links=len(links),inclined=sum(bool(e['steps']) for e in links),ends=len(report),ends_on_polygon=sum(len(vv) for vv in mouths.values()),max_angle_deg=max(e['angle'] for e in links),mirror_pairs=ids,mirror_max_m=max(errors),comparisons=len(gaps),min_mouth_separation_m=min(gaps),max_riser_m=max(abs(e['riser']) for e in links),footprint_comparisons=check,errors=bad)
    (dest/'joints.json').write_text(json.dumps(out,ensure_ascii=False,indent=2),encoding='utf8')
    print({k:v for k,v in out.items() if k!='mirror_pairs'})
    if bad:raise ValueError('joint inspection failed')
if __name__=='__main__':
    import sys
    plan=json.loads(Path(sys.argv[1] if len(sys.argv)>1 else BASE/'data/terrain.json').read_text(encoding='utf-8'))
    audit(plan,BASE/'reports')
