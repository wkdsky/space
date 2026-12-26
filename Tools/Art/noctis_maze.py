"""Noctis exterior. Python builds the deck and closed rail runs, Blender assigns PBR UVs."""
import json
import math
import numpy as np

apron = ['Reclaim','Detail','Signal']
parts = 'Cavern DistrictA DistrictB DistrictC DistrictD Drift Walk Trim Concourse Roads Rails Barriers BreachRock Trusses'.split()+apron
labels = 'MarsRock TitaniumArmor GunmetalSteel DeckGrate AccentTrim'.split()
sky = [(145,-136,12,38,12),(123,101,10,32,-19),(13,164,11,34,24),
       (0,-168,11,31,-30),(2,8,11,38,58)]
steel, deck, paint, lamp = '263643','596672','d68830','ffc472'

def xyz(p):
    return np.array([-p[2],p[0],p[1]],float)

def uv_materials(bpy,mesh,d,key):
    tri = (d['v']*[1,-1,1])[d['f'][:,::-1]]
    normal = np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
    dim = np.argmax(abs(normal),axis=1)
    # Keep bedding horizontal on both vertical projections. Shift by integer
    # tiles per face to retain precision on 16-bit UE texture coordinates.
    uv = np.stack([np.where((dim==0)[:,None],tri[:,:,1],tri[:,:,0]),
                   np.where((dim==2)[:,None],tri[:,:,1],tri[:,:,2])],axis=2)
    rgb = d['c'][d['f'][:,0],:3]
    r,g,b = rgb.T
    code = np.rint(rgb*255).astype(int)@np.array([65536,256,1])
    ids = np.full(len(tri),2)
    bright = np.max(rgb,axis=1)
    ids[(bright>.30)&(bright<.84)&(np.ptp(rgb,axis=1)<.24)] = 1
    ids[(r>g*1.85)&(b<r*.82)&(r<.57)] = 0
    ids[(bright>.48)&(np.ptp(rgb,axis=1)>.30)] = 4
    if key in ('Cavern','BreachRock'):ids[:]=0
    elif key in ('Walk','Barriers'):ids[:]=2
    elif key in ('Drift','Trim','Roads','Concourse') or key.startswith('District'):
        ids[(dim==2)&(ids==2)&(np.ptp(tri[:,:,2],axis=1)<.025)] = 3
        ids[code==0x596672]=3
    if key=='Roads':ids[code==0x263643]=2
    # The refractory shell and cooling drum share a red hue with ore,
    # but both need the brushed-steel response under the furnace lights.
    if key=='DistrictC':ids[np.isin(code,[0x510f08,0x480f09])]=2
    if key=='Drift':ids[np.isin(code,[0x332320,0x39241b])]=0
    uv /= np.array([8.,4.,2.,2.,2.])[ids,None,None]
    uv -= np.floor(uv.mean(1))[:,None,:]
    trim = ids==4
    # UV tracks 0 and 1 carry solid livery / chevrons. Only narrow
    # geometry tagged as guide optics samples the luminous track.
    tracks = np.where(code==int(lamp,16),2,np.where(code==int(paint,16),1,0))
    uv[trim,:,1] = 1-(tracks[trim,None]+.5+.12*(uv[trim,:,1]-uv[trim,:,1].mean(1)[:,None]))/4
    # No triangle may bleed into the next trim row, even on large tanks.
    for i in np.flatnonzero(trim):
        v=uv[i,:,1]
        uv[i,:,1]=v.mean()+(v-v.mean())/max(1,np.ptp(v)*10)
    area=(uv[:,1,0]-uv[:,0,0])*(uv[:,2,1]-uv[:,0,1])-(uv[:,1,1]-uv[:,0,1])*(uv[:,2,0]-uv[:,0,0])
    uv[abs(area)<1.e-5]=[[0,0],[.01,0],[0,.01]]
    if key in ('Walk','Barriers'):uv[:]=[[0,0],[1,0],[0,1]]
    names,local=np.unique(ids,return_inverse=True)
    for i in names:
        name='NM2_'+labels[i]
        mesh.materials.append(bpy.data.materials.get(name) or bpy.data.materials.new(name))
    mesh.polygons.foreach_set('material_index',np.ascontiguousarray(local,dtype=np.int32))
    layer=mesh.uv_layers.new(name='UVMap')
    layer.data.foreach_set('uv',np.ascontiguousarray(uv,dtype=np.float32).ravel())
    tint=d['c'].copy()
    # Preserve the original paint zones and compress saturated pigments.
    for code0,val in [('ff7410',[.89,.39,.075]),('ff7610',[.89,.39,.075]),('ce4e09',[.72,.29,.055]),('ffc472',[1,.55,.22])]:
        sel=(abs(tint[:,:3]-np.array(list(bytes.fromhex(code0)))/255)<.001).all(1)
        tint[sel,:3]=val
    if key.startswith('District'):
        hue={'A':[.84,.43,.085],'B':[.10,.54,.68],'C':[.82,.18,.065],'D':[.09,.62,.43]}[key[-1]]
        ix=np.unique(d['f'][trim])
        tint[ix,:3]=np.where(((tint[ix,0]>.65)&(tint[ix,1]<.21)&(key=='DistrictB'))[:,None],
                             [.82,.14,.06],hue)
    return tint

class Network:
    def __init__(self,t,f,stair,add,box,sweep):
        self.t,self.s,self.add,self.box,self.sweep=t,stair,add,box,sweep
        self.sites=f['sites']
        self.runs={}
        self.pads={}
        self.edges=[]
        self.paths=[]
        self.rng=np.random.default_rng(4069)

    def beam(self,key,a,b,w,h,c):
        d=b-a
        self.box(key,(a+b)/2,(np.linalg.norm(d)+.012,w,h),c,
                 math.degrees(math.atan2(d[1],d[0])),math.atan2(d[2],np.linalg.norm(d[:2])))

    def railing(self,key,a,b):
        L=np.linalg.norm((b-a)[:2])
        if L<.002:return
        self.edges.append((key,a,b))
        for z,w,h,c in [(.105,.15,.23,steel),(.59,.075,.072,steel),(1.12,.112,.105,steel)]:
            self.beam('Rails',a+[0,0,z],b+[0,0,z],w,h,c)
        # Vertical end cuts close corners and changes of gradient exactly.
        n=np.cross([0,0,1],b-a)/L*.076
        self.sweep('Barriers',[[p-n+[0,0,1.38],p+n+[0,0,1.38]] for p in [a,b]],1.53,steel)
        count=math.ceil(L/2.15)
        for i,p in enumerate(np.linspace(a,b,count+1)):
            self.box('Rails',p+[0,0,.55],(.134,.134,1.22),steel)
            self.box('Rails',p+[0,0,.115],(.19,.19,.24),steel)
            self.box('Rails',p+[0,0,.9],(.144,.144,.096),paint)
            if i<count and L/count>.55:
                start=p+[0,0,1.158]+.12*(b-a)/count
                self.beam('Rails',start,start+.4*(b-a)/count,.118,.032,lamp)

    def generate(self):
        import shapely as sh
        pads=self.pads
        for s in self.t['surfaces']:
            p=xyz(s['center'])
            poly=np.array([xyz(q) for q in s['polygon']])
            pads[s['id']]=(sh.Polygon(poly[:,:2]),p[2])
            if s['id'] in ['LIFT','H']:continue
            for i,a in enumerate(poly):
                b=poly[(i+1)%len(poly)]
                if np.cross(a-p,b-p)[2]<0:a,b=b,a
                self.add('Walk',[p,a,b],[[0,1,2]],steel)
                self.add('Roads',[p,a,b],[[0,1,2]],deck)
                self.add('Roads',[a,b,b-[0,0,.5],a-[0,0,.5]],[[0,2,1],[0,3,2]],steel)
        for s in self.sites:
            x,y,z=xyz(s['deckCenter'])
            w,l=np.array(s['walkable'])/2
            pads['Hall_'+s['id']]=(sh.box(x-l,y-w,x+l,y+w),z)
        # Landings extend beyond the sloping core, to the actual polygon rims.
        for e in self.t['sockets']:
            a,b,lo,hi=[xyz(e[k]) for k in ('a','b','lo','hi')]
            width=6.8 if e['role']=='main' else 4.25
            if e['role'] in ('post_stairs','post_bridge'):width=3.9
            if e['id'] in ('R029','R040'):
                # Offset outboard of the existing switchback wing.
                a[0]+=1.65
                b[0]+=1.65
                lo[0]+=1.65
                hi[0]+=1.65
            self.road(e['id'],e['from'],e['to'],a,b,lo,hi,width)
        a,b=[np.array(self.s[k]) for k in ('start_m','end_m')]
        self.road('Stair','D1','Exit',a,b,a,b,self.s['width_m'])
        # The bypass rock reveal and the return to the exterior landing are open.
        self.gaps={'D1':sh.box(-121,-39.45,-116,-32.55),
                   'H':sh.box(-116,-12,-105.25,12)}
        for name,(poly,z) in pads.items():
            boundary=poly.boundary
            if name in self.gaps:boundary=boundary.difference(self.gaps[name])
            for other,(p,h) in pads.items():
                if name!=other and abs(h-z)<.1:boundary=boundary.difference(p.buffer(.001))
            for k,(p,start,end,_,_,_,_) in self.runs.items():
                if name in (start,end):boundary=boundary.difference(p.buffer(.001))
            for line in sh.get_parts(boundary):
                for a,b in zip(line.coords,list(line.coords)[1:]):
                    self.railing(name,np.r_[a,z],np.r_[b,z])
        for key,(poly,start,end,a,b,n,w) in self.runs.items():
            for side in (-1,1):
                u=n*side*w*.5
                edge=sh.LineString([(a+u)[:2],(b+u)[:2]])
                for pad in [start,end]:
                    if pad in pads:edge=edge.difference(pads[pad][0])
                # Trim only the overlap at a shared junction, never a crossing
                # on another level (including elevated sentry approaches).
                for k,(p,s,t,aa,bb,nn,ww) in self.runs.items():
                    if k!=key and {s,t}&{start,end}:edge=edge.difference(p)
                for line in sh.get_parts(edge):
                    if line.length<.002:continue
                    p,q=[np.array(i) for i in [line.coords[0],line.coords[-1]]]
                    path=self.paths[list(self.runs).index(key)]
                    d=path[1]-path[0]
                    d[2]=0
                    d/=np.linalg.norm(d)
                    ts=sorted([p@d[:2],q@d[:2]])
                    ts=[ts[0]]+[v@d for v in path[1:-1] if ts[0]<v@d<ts[1]]+[ts[1]]
                    points=[path[0]+u+d*(t-path[0]@d)+[0,0,np.interp(t,path@d,path[:,2])-path[0,2]] for t in ts]
                    for p,q in zip(points,points[1:]):self.railing(key,p,q)
        # Return to the retained exterior rail posts beside both landings.
        for sign in [-1,1]:
            self.railing('H',np.array([-105.25,sign*10.43,0]),np.array([-105.76,sign*10.83,0]))
        for p,q in [((-112.55,-12.94,0),(-112.3,-12.35,0)),
                    ((-117.45,-14.66,0),(-117.5,-14.5,0))]:
            self.railing('Stair',np.array(p),np.array(q))
        self.breach()

    def road(self,k,start,end,a,b,lo,hi,w):
        import shapely as sh
        d=b-a
        d[2]=0
        d/=np.linalg.norm(d)
        n=np.cross([0,0,1],d)
        u=n*w/2
        path=[lo,hi]
        for i,pad,sign in [(0,start,-1),(-1,end,1)]:
            if pad not in self.pads:continue
            poly,z=self.pads[pad]
            # Extend each shoulder into the pad, without extending a collision
            # surface into the lift shaft or the interior of a reader room.
            p=path[i]
            spans=[]
            for j in np.linspace(-1,1,17):
                q=p+u*j
                hit=poly.intersection(sh.LineString([(q-20*d)[:2],(q+20*d)[:2]]))
                if not hit.is_empty:
                    spans.append(min(sign*((np.array(pt)-q[:2])@d[:2]) for pt in hit.coords))
            delta=max([.04,*spans])+.035
            if i==0:path.insert(0,p-d*delta)
            else:path.append(p+d*delta)
        if k=='Stair':path=[a-d*.65,a,b]
        self.paths.append(np.asarray(path))
        P,Q=path[0],path[-1]
        poly=sh.Polygon(np.array([P-u,Q-u,Q+u,P+u])[:,:2])
        self.runs[k]=(poly,start,end,P,Q,n,w)
        if k!='Stair':
            rows=[[p-u,p+u] for p in path]
            self.sweep('Walk',rows,.39,steel)
            self.sweep('Roads',np.array(rows)-[0,0,.006],.43,deck)
            for p,q in zip(path,path[1:]):
                if np.linalg.norm(q-p)<.16:continue
                for sign in [-1,1]:
                    for h,v,r,c in [(-.45,.16,.32,steel),(.002,.28,.09,paint)]:
                        off=n*sign*(w/2-v)+[0,0,h]
                        self.beam('Roads',p+off,q+off,r,.018 if h>0 else .28,c)
        else:
            self.sweep('Walk',[[p-u,p+u] for p in path[:2]],.36,steel)
            self.sweep('Roads',[[p-u,p+u] for p in path[:2]],.38,deck)

    def legacy(self,name,v,f,c):
        # Keep deep supports, quarry outcrops, service tunnels and factory
        # equipment. Retire the old narrow stair, rail and deck skins.
        # Lower isolated quarry tips on R023 and the two shortcut shoulders.
        x,y,z=v.T
        if name=='Route.B':
            top=(x>68)&(x<75)&(y>107)&(y<120)&(z>24)&(z<27)
            top&=np.isin(np.arange(len(v)),f[np.ptp(v[f,2],axis=1)>40])
            v[top,2]-=1.35
        if name=='Walkways':
            v[(abs(x+75)<1)&(abs(abs(y)-52)<1)&(abs(z+4.55)<.18),2]-=.72
        tri=v[f]
        q=tri.mean(1)
        cut=np.zeros(len(q),bool)
        for k,(_,s,t,a,b,n,w),path in zip(self.runs,self.runs.values(),self.paths):
            if k=='Stair':continue
            if name.startswith('Plant.') and '_bend_' not in s+t:continue
            sel=(np.abs(q[:,:2]-(a+b)[:2]*.5)<(abs(a-b)[:2]*.5+6)).all(1)
            ix=np.where(sel)[0]
            if not len(ix):continue
            d=np.cross(n,[0,0,1])
            x=(q[ix]-a)@d
            z=q[ix,2]-np.interp(x,(path-a)@d,path[:,2])
            cross=(q[ix]-a)@n
            bias=1.59 if k in ('R029','R040') else 0
            if k=='R040':bias=-bias
            # Test the height relative to the ramp. Long inclined handrails
            # span up to 16.5 vertical metres but are only centimetres thick.
            pts=tri[ix]
            rel=pts[:,:,2]-np.interp((pts-a)@d,(path-a)@d,path[:,2])
            cut[ix]|=(x>-1.8)&(x<(b-a)@d+1.8)&(abs(cross+bias)<w*.5+.38)&(z>-1.12)&(z<1.46)&(np.ptp(rel,axis=1)<3.5)
        if not name.startswith('Plant.'):
            for s in self.t['surfaces']:
                x,y,z=xyz(s['center'])
                cut|=((q[:,0]-x)**2+(q[:,1]-y)**2<(s['radius']+.65)**2)&(q[:,2]>z-.49)&(q[:,2]<z+1.27)&(np.ptp(tri[:,:,2],axis=1)<1.85)
        # Retired service crossbars at the A1/B1 forks and two apron lamps.
        if name in ('Route.A','Route.B'):
            cut|=(abs(q[:,0]+72.3)<.18)&(abs(abs(q[:,1])-35.93)<5.1)&(q[:,2]>.3)&(q[:,2]<1.2)
        if name=='Walkways':
            for px,py,pz in [(-26.8,-155.5,-17.53),(-21.8,163.5,-20.53)]:
                cut|=(abs(q[:,0]-px)<2)&(abs(q[:,1]-py)<.6)&(abs(q[:,2]-pz)<.14)
        return cut

    def breach(self):
        # A continuous chipped soffit overlaps the cut end of the lava tube.
        # The inner polyline is open below and joins the existing flat sill.
        add=self.add
        rand=self.rng.uniform
        profile=[(-3.1,-1),(-3.12,1),(-2.7,2.4),(-2.08,3.55),(-.94,4.29),
                 (.32,4.48),(1.32,4.14),(2.44,3.22),(2.88,2.06),(2.98,.88),(3.14,-1)]
        rows=[]
        for x,scale,scatter in [(-122,1.02,.12),(-119.5,.97,.19),(-117.67,.95,.29),
                                 (-116.58,1.13,.43),(-117.2,1.65,.63),(-120,2.45,1.4),(-127,2.67,1.6)]:
            row=[]
            for y,z in profile:
                row.append((x+rand(-scatter,scatter)-abs(y)*.13,-36+y*scale+rand(-.13,.13),
                            -5+z*scale+rand(-.17,.17)))
            rows.append(row)
        for a,b in zip(rows,rows[1:]):
            for j in range(len(a)-1):
                add('BreachRock',[a[j],a[j+1],b[j+1],b[j]],[(0,1,2),(2,3,0)],'762e19')
        def block(x,y,z,w,l,h):
            theta=rand(0,.8)
            rings=[]
            for t,r in [(-.55,.77),(-.2,1),(.27,.88),(.53,.64)]:
                rings.append([(x+w*r*math.cos(a)*rand(.81,1.08),y+l*r*math.sin(a)*rand(.84,1.1),
                               z+h*(t+rand(-.08,.08))) for a in np.arange(7)*math.tau/7+theta])
            for row,other in zip(rings,rings[1:]):
                for j in range(7):add('BreachRock',[row[j-1],row[j],other[j],other[j-1]],[(0,1,2),(0,2,3)],'602513')
            add('BreachRock',rings[-1],[(0,i,i+1) for i in range(1,6)],'632712')
        for side in (-1,1):
            for i in range(6):
                block(-119.7-.58*i,-36+side*(5.65+.4*i),-6+i*1.68,4.5,2.9,3.3)
            for i in range(15):
                r=rand(.07,.48)
                block(rand(-116.9,-114.1),-36+side*rand(3.05,4.48),-5+r*.25,r*1.35,r,r)
        for i in range(8):
            block(-121+rand(-2,1),-43+i*2,4.1+rand(-.3,1.2),4.5,2.7,3.7)

    def roof(self,v,f,c):
        import shapely as sh
        if len(f)<500:
            # Retire the old suspended strips where they cross skylights.
            self.add('Trusses',v,f[np.abs(v[f].mean(1)[:,0])>32],steel)
            return
        tri=v[f]
        over=(tri[:,:,0].max(1)>139)&(tri[:,:,0].min(1)<185)&(tri[:,:,1].max(1)>-174)&(tri[:,:,1].min(1)<-102)
        # Several very long roof triangles cross the footprint without a
        # single corner inside it. Raise all coincident seam vertices too.
        high=np.unique(f[over])
        high=np.isin(np.ascontiguousarray(v).view(np.dtype((np.void,v.dtype.itemsize*3))).ravel(),
                     v[high].view(np.dtype((np.void,v.dtype.itemsize*3))).ravel())
        v[high,2]=np.maximum(v[high,2],85.2+.85*np.sin(v[high,1]*.17))
        holes=[]
        for x,y,w,h,angle in sky:
            a=math.radians(angle)
            d=np.array([math.cos(a),math.sin(a)])
            n=np.array([-d[1],d[0]])
            verts=[]
            for t in np.arange(26)*math.tau/26:
                verts.append([x,y]+d*w*math.cos(t)*self.rng.uniform(.68,1.16)+n*h*math.sin(t)*self.rng.uniform(.91,1.07))
            hole=sh.Polygon(verts).buffer(0)
            holes.append(hole)
            # One lattice span over the narrow end, well above the rig heads.
            z=101 if x==145 else 111
            p=np.array([x,y])+n*h*.55
            for side in [-1,1]:
                a,b=[np.r_[p+d*w*j+n*side*.63,z] for j in (-1.6,1.6)]
                for lift in (0,1.25):self.beam('Trusses',a+[0,0,lift],b+[0,0,lift],.23,.25,steel)
                for j in range(14):
                    self.beam('Trusses',a+(b-a)*j/14+[0,0,j%2*1.25],a+(b-a)*(j+1)/14+[0,0,(1-j%2)*1.25],.14,.14,steel)
        holes=sh.union_all(holes)
        keep=[]
        for face in f:
            tri=v[face]
            poly=sh.Polygon(tri[:,:2])
            if not holes.intersects(poly):
                keep.append(face)
                continue
            if poly.area<1e-7:continue
            plane=np.linalg.solve(np.c_[tri[:,:2],np.ones(3)],tri[:,2])
            def lift(p):
                return np.r_[p,p@plane[:2]+plane[2]]
            for piece in sh.get_parts(sh.constrained_delaunay_triangles(poly.difference(holes))):
                points=[lift(np.array(p)) for p in list(piece.exterior.coords)[:3]]
                if sh.is_ccw(poly.exterior)!=sh.is_ccw(piece.exterior):points.reverse()
                self.add('Cavern',points,[(0,1,2)],'712419')
            for line in sh.get_parts(poly.intersection(holes.boundary)):
                if line.length<.01:continue
                for p,q in zip(line.coords,list(line.coords)[1:]):
                    a,b=lift(np.array(p)),lift(np.array(q))
                    for dz,D in ((0,2.6),(2.6,6.4),(6.4,14)):
                        def lip(p,t):
                            return p+[0,0,t*(1+.12*math.sin(.42*p[1]+.36*p[0]))]
                        self.add('Cavern',[lip(a,dz),lip(b,dz),lip(b,D),lip(a,D)],[(0,1,2),(0,2,3)],'68230e')
        self.add('Cavern',v,keep,c)

    def inspect(self,parts,out):
        # Vertical ray tests include the entire footprint, not just the two axes.
        tris=np.concatenate([v[f] for v,f,c in parts['Cavern']])
        clear=[]
        for x,y in [(165,-156),(157,-122)]:
            t=tris[(tris[:,:,2].max(1)>55)&(tris[:,:,0].min(1)<x+8)&(tris[:,:,0].max(1)>x-8)&
                   (tris[:,:,1].min(1)<y+8)&(tris[:,:,1].max(1)>y-8)]
            a,b,c=t.transpose(1,0,2)
            mat=np.stack([b-a,c-a],axis=2)[:,:2]
            valid=abs(np.linalg.det(mat))>1e-9
            inv=np.linalg.inv(mat[valid])
            hits=[]
            for i in np.arange(-7,7.1,.5):
                for j in np.arange(-7,7.1,.5):
                    u,v=(inv@((np.array([x+i,y+j])-a[valid,:2])[:,:,None]))[:,:,0].T
                    z=(a[valid,2]+u*(b-a)[valid,2]+v*(c-a)[valid,2])[(u>=0)&(v>=0)&(u+v<=1)]
                    hits.extend(z[z>55])
            clear.append(round(min(hits)-75.3,3) if hits else None)
        print('Rigs clearance',clear)
        assert all(v is None or v>=8 for v in clear)
        from collections import Counter
        sizes=Counter(k for k,a,b in self.edges)
        print('Missing rails',set(self.runs)-sizes.keys(),set(self.pads)-sizes.keys())
        print('Edges',len(self.edges),'Barriers',len(parts['Barriers']))
        (out/'maze_checks.json').write_text(json.dumps(dict(clearance=clear,rails=[(k,a.tolist(),b.tolist()) for k,a,b in self.edges],
            paths={k:[p.tolist(),self.runs[k][-1]] for k,p in zip(self.runs,self.paths)},sky=sky)))

