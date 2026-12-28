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
st=geom(objects(stock));stats('Stock',st)
hull=tree(st)
for n in stock:stats(n,geom(objects([n])))
for n in ['01   /   Pressure skins','02   /   Aero','07   /   Vector drives','08   /   Gear']:
    print('R4',n,'span',min(abs(v.y) for v in geom(objects([n]))[0])*2)
for o in objects([W]):
    if o.name.startswith('SM_'):
        hits=hull.overlap(tree(geom([o])))
        if hits:print('R4 WEAPON CONTACT',o.name,o.location,len(hits))
glass=tree(geom([o for o in objects(stock) if 'Panoramic' in o.name]))
for o in objects(['05   /   Interior']):
    if glass.overlap(tree(geom([o]))):print('R4 GLASS CONTACT',o.name,o.location,tuple(o.data.vertices[0].co) if o.type=='MESH' else '')
for y in (-295,295):
    print('R4 aisle',hull.ray_cast((200,y,-35),X,550)[0])
for x in [250,-470]:
    for s in [-1,1]:print('R4 sole',x,s,hull.ray_cast((x,s*555,-210),Z,50)[0])
for k,obs in docksets.items():
    stats(k,geom(obs))
    other=tree(geom(objects(['08   /   Gear',W,'03   /   Flush refuel'])))
    print('R4',k,'gear / weapons / fuel hits',len(other.overlap(tree(geom(obs)))))
fitted=objects(stock[1:-1]+[D,W,F]);stats('Equipped',geom(fitted))
skinBV=tree(geom(objects(stock[:1])))
for side in [-1,1]:
    pts=[skinBV.ray_cast((x,side*750,z),-Y*side,200)[0] for x in range(-150,206,5) for z in range(-65,56,5)]
    print('R4 belt',side,len(pts),sum(p is None for p in pts),min(abs(p.y) for p in pts if p),max(abs(p.y) for p in pts if p))
for kind,x,s,width in mods:
    aperture=tree(geom([o for o in objects([F]) if kind in o.name]))
    for ob in docksets[kind]:
        if ob.name.startswith('SM_') or ob.name.startswith('Axle'):
            count=len(aperture.overlap(tree(geom([ob]))))
            if count:print('R4 aperture',ob.name,count)
    # Stowed travel and hinge envelope in the dock's own frame.
    def phase(a,b):
        t=max(0,min(1,(alpha-a)/(b-a)));return t*t*(3-2*t)
    lo=np.full(3,1e4);hi=-lo
    corners={}
    for n in ['Body','Screen','Tray']:
        corners[n]=np.array([v.co for v in lib['SM_Dock_'+kind+'_'+n].vertices])
    breach=0
    for alpha in np.linspace(0,1,201):
        f=phase(.70,1);d=phase(.46,.70)
        cy=(-150+215*phase(.10,.50))*(1-d)+35*d;cz=15-125*d
        for n,h,y,z in [('Body',0,0,0),('Screen',-180+188*f,65-35*f,20),('Tray',90-90*f,46-16*f,-20)]:
            v=corners[n]@np.array(Mat.Rotation(radians(h),3,'X')).T+[0,cy+y,cz+z]
            lo=np.minimum(lo,v.min(0));hi=np.maximum(hi,v.max(0))
            # Points within the fork depth must remain inside the service aperture.
            if np.any((v[:,1]<=0)&((np.abs(v[:,2])>57.25)|(np.abs(v[:,0])>(width+1)/2)|(v[:,1]<-179))):breach+=1
    print('R4 carriage sweep',kind,lo.round(3),hi.round(3),'breach',breach)
    print('R4 same-side bounds',kind,x-width/2,x+width/2)
main=bpy.context.view_layer;main.name='01 | Stock'
fitting=S.view_layers.new('02 | Equipped');fitting.use=False
for name in (W,D,F):
    C[name].hide_render=False
    main.layer_collection.children[name].exclude=True
for name in (stock[0],stock[-1]):fitting.layer_collection.children[name].exclude=True
C['Datum   /   Collision'].hide_viewport=True
S['Loadout']='Switch View Layer: 01 Stock / 02 Equipped. Arms and docks use independent saddles.'
S['Datum']='Terminal X302, centre (308,0,5). Dock X -65 and +125, abs(Y)646. Fuel (228,646,16).'
S.cycles.device='GPU'
