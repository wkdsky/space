"""Generate continuous road ribbons and junction markings (system Python, Shapely 2.1+)."""
import json
from math import atan2, cos, sin
from shapely import (LineString, Point, box, constrained_delaunay_triangles, get_parts,
                     orient_polygons, set_precision, union_all)

def route(*pts):
    # Quadratic fillets share a tangent with both straight runs.
    out=[pts[0]]
    for a,b,c in zip(pts,pts[1:],pts[2:]):
        def tangent(p,t):
            return tuple(q+t*(r-q) for q,r in zip(b,p))
        u=tangent(a,min(.43,28/Point(a).distance(Point(b))))
        v=tangent(c,min(.43,28/Point(c).distance(Point(b))))
        for j in range(13):
            t=j/12
            out.append(tuple((1-t)**2*x+2*(1-t)*t*y+t*t*z for x,y,z in zip(u,b,v)))
    return LineString(out+[pts[-1]])

loop=box(-96,-103,96,75).buffer(30,quad_segs=12).exterior
paths=[LineString(loop),
       route((0,-133),(0,-262),(81,-343),(81,-1050)),
       route((-126,-15),(-48,-15)),
       route((126,-15),(48,-15)),
       route((58,-133),(58,-53),(40,-53)),
       route((58,-90),(106,-90),(96,-133)),
       route((-72,105),(-72,54),(-49,54),(-49,32)),
       route((49,105),(49,32)),
       route((-15,105),(-15,282),(-56,363),(-202,509),(-289,703),(-289,965)),
       route((14,105),(14,303),(70,352),(272,352),(372,452),(1080,452)),
       route((-126,72),(-262,72),(-302,120),(-302,352),(-52,352)),
       route((126,-30),(368,-30),(405,-95),(405,-296))]
for s in (-1,1):
    paths.append(route((s*126,0),(s*372,0),(s*493,-38),(s*1352,-38)))
    paths.append(route((s*63,105),(s*63,162),(s*221,162)))

def merge(items):
    return union_all(items,grid_size=.01)

pavement=merge([l.buffer(4.7,quad_segs=7) for l in paths])
assert pavement.geom_type=='Polygon'
pavement=pavement.buffer(2.7,quad_segs=4).buffer(-2.7,quad_segs=4).simplify(.055)
# The south-east lot and the service yard have wide, unmarked driveways.
lots=merge([box(64,-98,102,-78),box(-109,-24,-73,-3)])
curb=pavement.buffer(.73).difference(pavement).difference(lots)
paint=pavement.buffer(-.38).difference(pavement.buffer(-.54)).difference(lots)
yellow=pavement.buffer(.16).difference(pavement).difference(lots)
surfaces=[]
def sheet(m,z,shape):
    # Keep even the thin edge markings tessellated along long straightaways.
    tris=constrained_delaunay_triangles(set_precision(shape,.026).segmentize(30.))
    for t in get_parts(tris):
        if t.area<.001:continue
        p=list(orient_polygons(t).exterior.coords)[:3]
        surfaces.append((m,z,p))

sheet('Asphalt',-.138,pavement)
sheet('Alloy',-.128,curb)
sheet('Ivory',-.105,paint)
sheet('Paint',-.102,yellow)
sheet('Paving',-.183,lots.difference(pavement))
dashes=[]
lamps=[]
for i,line in enumerate(paths):
    others=merge([p.buffer(7.65,quad_segs=3) for p in paths if p is not line])
    def sample(d):
        p=line.interpolate(d)
        a=line.interpolate(max(0,d-.4))
        b=line.interpolate(d+.4)
        return p,atan2(b.y-a.y,b.x-a.x)
    count=max(1,round(line.length/9))
    for j in range(count):
        p,a=sample((j+.5)*line.length/count)
        if not others.contains(p) and not lots.contains(p):
            dashes.append((p.x,p.y,a))
    count=max(1,round(line.length/28))
    for j in range(count):
        p,a=sample((j+.5)*line.length/count)
        if others.contains(p) or max(abs(p.x),abs(p.y))>690:continue
        for side in (1,-1):
            q=Point(p.x+side*5.16*sin(a),p.y-side*5.16*cos(a))
            if lots.contains(q) or others.contains(q):continue
            if any(q.distance(Point(x,y))<16 for x,y,_ in lamps):continue
            if abs(q.y-139)<8 or (q.y>88 and q.x>108 and q.x<205):continue
            lamps.append((q.x,q.y,a if side>0 else a+3.14159265))
            break
assert not pavement.intersects(box(66,-84.5,100,-78.25))
assert not pavement.intersects(box(-109,-9.75,-73,-3.5))
print(json.dumps([surfaces,dashes,lamps]))
