from mathutils.bvhtree import BVHTree
for leg,(p,x,y) in legs.items():
    tag=leg+' upper';hip=pivot(p+'/Hip '+leg,(x,y,-62))
    tag=leg+' lower';shin=pivot(p+'/Ram '+leg,(x,y,-132))
    tag=leg+' ankle';foot=pivot(p+'/Sole '+leg,(x,y,-172))
    shin.parent=hip;shin.location=(0,0,-70)
    foot.parent=shin;foot.location=(0,0,-40)
def read(path,prefixes):
    with bpy.data.libraries.load(str(BASE/path),link=False) as (src,dst):
        dst.objects=[n for n in src.objects if n.startswith(prefixes) and '.' not in n]
    return {o.name:o for o in dst.objects if o}
mech=read('Mechanics/ShipMechanics.blend',('SM_Mech_',))
refit=read('ShipRefit.blend',('SM_Refit_Col_','SM_Laser_'))
nose=read('ScannerNose/ScannerNose.blend',('SM_Nose_',))
def part(collection,key,pos=(0,0,0),scale=1,yaw=0):
    src={**mech,**refit,**nose}[key]
    o=bpy.data.objects.new(key,src.data.copy());col(collection).objects.link(o)
    o.location=pos;o.scale=(scale,)*3
    o.rotation_euler.z=yaw
    # Undo X baking in the mechanics file. Change handedness of all three libraries.
    o.data.transform(Mat.Diagonal((-1 if key in mech else 1,-1,1,1)))
    if key not in mech:o.data.flip_normals()
    if collection not in ('R2','Collision'):
        for i,material in enumerate(o.data.materials):
            if material:
                name=material.name.split('.')[0].replace('Refit_','')
                o.data.materials[i]=M.get(dict(Ceramic='Alumina',Metal='Titanium',Panel='Soot',Frame='Basalt',Glow='Ice',Teal='Petrol',Screen='Rubber',Orange='Rescue',White='Chalk').get(name,name),M['Titanium'])
    return o
for n in refit:
    if 'Col_' in n:part('Collision',n)
for n in ['ForkArmor','ForkFrame','CabinFrame','CabinArmor']:part('R2','SM_Mech_'+n)
for p,x,y in legs.values():
    for n,z in [('GearUpper',-62),('GearShin',-132),('GearFoot',-172)]:part('R2','SM_Mech_'+n,(x,y,z))
for s in [-1,1]:
    for n,y,z in [('CabinSocket',191,32),('CouplerHousing',402,32),('CouplerSlide',402,32),('CouplerPins',209,64)]:
        part('Couplings','SM_Mech_'+n,(0,s*y,z),1,pi if s>0 else 0)
for n,x in [('RearCradle',-510),('RearPiston',-560)]:part('Couplings','SM_Mech_'+n,(x,0,35))
W='Comparison_Weapons'
for x,y,z,k in [(x,y,z,1) for y in [-520,520] for x,z in [(130,130),(-320,135)]]+[(-120,0,238,1.2)]:
    for n in ['Mount','Cradle','Gun']:
        part(W,'SM_Laser_'+n,(x,y,z+(48*k if n=='Gun' else 0)),k)
for y in (-520,520):
    part(W,'SM_Nose_RecessHousing',(648,y,6))
    part(W,'SM_Nose_RecessBarrel',(678,y,6))
part(W,'SM_Mech_MainCannon',(0,0,-65))
bpy.context.view_layer.update()
for n in [W,'Collision','R2']:col(n).hide_render=col(n).hide_viewport=True
bpy.context.view_layer.update()
def audit():
    def vecs(objs):
        return [o.matrix_world@v.co for o in objs if o.type=='MESH' for v in o.data.vertices]
    def report(n,obs):
        v=vecs(obs)
        lo=[min(p[i] for p in v) for i in range(3)]
        hi=[max(p[i] for p in v) for i in range(3)]
        print('TF03',n,'bounds',tuple(round(q,2) for q in lo+hi),'size',tuple(round(b-a,2) for a,b in zip(lo,hi)))
    def objs(*names):
        return [o for n in names for o in col(n).all_objects if o.type=='MESH']
    hull=objs('Hull','Cabin','Bridge','Propulsion','HardpointCaps')
    allparts=hull+objs('Gear','Couplings')
    report('Col',objs('Collision'));report('R2',objs('R2'))
    for n in ['Hull','Cabin','Bridge','Propulsion']:report(n,objs(n))
    report('R3 unarmed',allparts)
    report('R3 w/o gear',hull+objs('Couplings'))
    print('TF03 normal check (pane normals / solid signed volumes)',[tuple(round(t,2) for t in o.data.polygons[0].normal) for o in hull if 'Laminated' in o.name])
    for o in allparts:
        if 'Laminated' in o.name or 'SM_Mech' in o.name:continue
        bm=bmesh.new();bm.from_mesh(o.data)
        if bm.calc_volume(signed=True)<=0 or any(not e.is_manifold for e in bm.edges):print('TF03 inspect normals',o.name)
        bm.free()
    for c in ['Collision','Hull']:
        a=[o for o in objs(c) if c=='Hull' or o.name.split('.')[0].endswith(('Left','Right'))]
        print('TF03 fork gap',c,min(abs(v.y) for v in vecs(a))*2)
    for leg,(p,x,y) in legs.items():
        z=min(v.z for v in vecs(objs(p)))
        print('TF03 sole',leg,z);assert abs(z+192)<.05
    print('TF03 materials',sorted({m.name for o in allparts for m in o.data.materials if m}))
    print('TF03 mesh faces',sum(len(o.data.polygons) for o in allparts),'triangles',sum(len(o.data.loop_triangles) for o in allparts))
    def tree(obs):
        vs=[];fs=[]
        for o in obs:
            k=len(vs);vs.extend(o.matrix_world@v.co for v in o.data.vertices)
            fs.extend(tuple(k+j for j in t.vertices) for t in o.data.loop_triangles)
        return BVHTree.FromPolygons(vs,fs,all_triangles=True)
    # Surface connectivity: broad-phase islands, exact surface overlap, and
    # an allowance for tangent joints and the inset of painted stencils.
    def islands(obs):
        # Each island is tested without the original imported coupler meshes.
        shells=[]
        for ob in obs:
            if 'SM_Mech_' in ob.name:continue
            data=ob.data
            pts=[ob.matrix_world@v.co for v in data.vertices]
            neighbors=[[] for v in pts]
            for e in data.edges:
                a,b=e.vertices;neighbors[a].append(b);neighbors[b].append(a)
            owner=[-1]*len(pts);sets=[]
            for i in range(len(pts)):
                if owner[i]!=-1:continue
                queue=[i];owner[i]=len(sets)
                for v in queue:
                    for j in neighbors[v]:
                        if owner[j]==-1:owner[j]=len(sets);queue.append(j)
                sets.append((queue,[]))
            for t in data.loop_triangles:sets[owner[t.vertices[0]]][1].append(t.vertices[:])
            for vs,fs in sets:
                if not fs:continue
                vsmap={v:i for i,v in enumerate(vs)}
                pp=[pts[i] for i in vs]
                lo=V(tuple(min(axis) for axis in zip(*pp)));hi=V(tuple(max(axis) for axis in zip(*pp)))
                bv=BVHTree.FromPolygons(pp,[tuple(vsmap[k] for k in f) for f in fs],all_triangles=True,epsilon=.25)
                shells.append((lo,hi,bv,ob.name))
        shells.sort(key=lambda a:a[0].x)
        count=len(shells);parents=list(range(count))
        def root(i):
            while i!=parents[i]:
                parents[i]=parents[parents[i]];i=parents[i]
            return i
        for i,(a,b,bv,n) in enumerate(shells):
            for j in range(i+1,count):
                c,d,other,_=shells[j]
                if c.x>b.x+.5:break
                if a.y>d.y+.5 or a.z>d.z+.5 or c.y>b.y+.5 or c.z>b.z+.5 or root(i)==root(j):continue
                if bv.overlap(other):parents[root(i)]=root(j)
        groups={}
        for k,(a,b,_,n) in enumerate(shells):groups.setdefault(root(k),[]).append((n,tuple(round(t,1) for t in (a+b)/2),round((b-a).length,1)))
        print('TF03 connectivity',count,len(groups))
        for items in groups.values():
            item=max(items,key=lambda x:x[2])
            if len(groups)>1:print('island',len(items),item)
    islands(allparts)
    labels=[o for n in ['Hull','Cabin','Gear','Bridge','Propulsion','HardpointCaps','Couplings'] for o in col(n).all_objects if o.type=='FONT']
    glyphs=0
    for o in labels:
        ev=o.evaluated_get(bpy.context.evaluated_depsgraph_get())
        glyphs+=len(ev.to_mesh().loop_triangles);ev.to_mesh_clear()
    print('TF03 label tris',glyphs)
    glass=tree([o for o in objs('Cabin') if 'Laminated' in o.name])
    for o in objs('Cabin'):
        if 'Flight deck' in o.name:
            hits=glass.overlap(tree([o]))
            print('TF03 canopy vs flight deck',len(hits),[tuple(round(x,2) for x in o.data.vertices[o.data.loop_triangles[k].vertices[0]].co) for _,k in hits[:12]])
    fixed=tree(objs('Hull','Cabin','Bridge','Propulsion'))
    for y in [-295,295]:
        h=fixed.ray_cast((180,y,-30),X,250)
        print('TF03 aisle',y,h[0]);assert h[0] is None
    for o in objs(W):
        test=tree([o]);hits=fixed.overlap(test)
        print('TF03 weapon',o.name,tuple(o.location),'surface hits',len(hits))
    for leg,(p,x,y) in legs.items():
        upper=tree(objs(p+'/Hip '+leg));shin=tree(objs(p+'/Ram '+leg));foot=tree(objs(p+'/Sole '+leg))
        print('TF03 joints',leg,[bool(a.overlap(b)) for a,b in [(fixed,upper),(upper,shin),(shin,foot)]])
