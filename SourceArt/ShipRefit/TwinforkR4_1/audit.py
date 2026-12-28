bpy.context.view_layer.update()
deps=bpy.context.evaluated_depsgraph_get()
def objects(names):
    return [o for n in names for o in C[n].objects if o.type in ('MESH','FONT','CURVE') and o.name!='Bay volume' and not o.name.startswith('Bay volume.')]
def geom(obs):
    vs=[];fs=[];faces=0
    for o in obs:
        e=o.evaluated_get(deps);me=e.to_mesh()
        k=len(vs);vs.extend(e.matrix_world@v.co for v in me.vertices)
        fs.extend(tuple(k+j for j in t.vertices) for t in me.loop_triangles)
        faces+=len(me.polygons);e.to_mesh_clear()
    return vs,fs,faces
def tree(data):return BVHTree.FromPolygons(data[0],data[1],all_triangles=True)
def stats(name,data):
    vs,ts,n=data
    pts=np.array(vs);a=pts.min(0);b=pts.max(0)
    print('R4',name,'min',a.round(3),'max',b.round(3),'size',(b-a).round(3),'faces',n,'triangles',len(ts))

def combine(*parts):
    v=[];t=[]
    for pts,tr,_ in parts:
        k=len(v);v.extend(pts);t.extend((i+k,j+k,l+k) for i,j,l in tr)
    return (v,t,len(t))
def check(label,a,b,required=True):
    ta,tb=tree(a),tree(b)
    hits=len(ta.overlap(tb))
    def closest(pts,t,limit):
        best=limit
        for v in pts:
            dist=t.find_nearest(v,best)[3]
            if dist is not None and dist<best:best=dist
        return best
    dist=0 if hits else closest(b[0],ta,closest(a[0],tb,10000))
    print('INSPECT',label,hits,round(dist,4),flush=True)
    if required:assert not hits,label
    return round(dist,3)
moving=['04   /   Monocoque','05   /   Interior',TAIL,SHOE,G,COM]
wings=['01   /   Pressure skins','02   /   Aero','03   /   Flush refuel','07   /   Vector drives','08   /   Gear','09   /   Livery']
bpy.context.window.view_layer=space
deps=bpy.context.evaluated_depsgraph_get()
def frame(n):
    global deps
    S.frame_set(n);space.update();deps=bpy.context.evaluated_depsgraph_get()
frame(1)
cell=geom(objects(moving[:1]))
gun=geom([o for o in objects([G]) if 'Cannon' in o.name])
support=geom([o for o in objects([G]) if 'crosshead' in o.name])
com=geom([o for o in objects([COM]) if 'SM_Comms' in o.name])
check('Gun',cell,gun)
check('Support',cell,support)
check('Comms to skin',cell,com)
check('Plinth to skin',cell,geom([o for o in objects([COM]) if 'plinth' in o.name]))
check('Comms to gun',gun,com)
check('Comms to screen',geom([o for o in objects(moving[:1]) if 'Terminal' in o.name]),com)
for i in range(4):
    check('Seat '+str(i),*[geom([bpy.data.objects['SM_Comms'+n+'.%02d'%i]]) for n in ('Terminal','Cradle')])
check('Shoe to skin',cell,geom(objects([SHOE])))
check('Comms pairs',geom([o for o in objects([COM]) if o.parent and o.parent.name.startswith(('Slot 01','Slot 02'))]),geom([o for o in objects([COM]) if o.parent and o.parent.name.startswith(('Slot 03','Slot 04'))]))
fixed=geom(objects([BR]))
for n in wings[:5]:
    data=geom(objects([n]))
    print('SPAN',n,2*min(abs(v.y) for v in data[0]),flush=True)
    if 'Gear' in n:
        for x in (250,-470):
            for s in [-1,1]:
                print('SOLE',tree(data).ray_cast((x,555*s,-210),Z,40)[0])
for f in (1,63,113):
    frame(f)
    cab=geom(objects(moving))
    print('FRAME',f,pod.location[:],flush=True)
    check('Bridge',cab,fixed)
    check('Coupler',cab,geom(objects([ARM])))
    if f==1:
        check('Thrust end',geom(objects([TAIL])),fixed)
        check('Skin to bridge',cell,fixed)
        check('Socket',geom(objects([SHOE])),geom(objects([ARM])))
    assert max(abs(v.y) for v in cab[0])<211
frame(1)
bpy.context.window.view_layer=earth
