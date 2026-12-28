execute(dst/'surface.py')
# Independent LODs from the same Catmull-Clark limit geometry, with split normals retained per corner.
def budget(o,n,l):
    name=o.name.split('.')[0]
    if l==2 and name.startswith(('RearCradle','RearPiston','Slip case','Heat break','Magnetic plinth','Aero socket','Swept nacelle')):l=1
    if n.startswith('SM_Comms') and name.startswith('SM_'):return [2200,980,480][l]
    if o.type=='FONT':return [3000,3000,3000][l]
    if name.startswith('Ink'):return 2500
    special={'One-piece':4400,'Panoramic':3750,'Bicubic':5300,'Manta':2400,'Ventral':1600,
      'RearCradle':3400,'Slip case':1500,'RearPiston':800,'CabinSocket':1250,
      'Nozzle |':550,'Annulus':94,'Ram air':600,'Iris petal':96,'Inducer':24,'Core':140,
      'Bead':95,'Sill':168,'Hoop':172,'A-pillar':160,'Flush split':260,'Bleed':36,
      'Inlay':119,'Slash':20,'Flying spine':360,'Carbon glare':240,'Detail':30,'Axle':44,
      'Coxa':190,'Shoe':230,'Tibia':126,'Magnetic plinth':410,'Heat break':335,
      'Vector cowl':410,'Nozzle lip':222,'Expansion':205,'Field loop':168,'Socket |':430}
    val=next((v for k,v in special.items() if name.startswith(k)),100)
    if name=='Detail' and o.data.materials[0]==M['tread'] and center(o).z<-180:return [57,28,14][l]
    if n=='SM_Ship_CentralTerminal' and center(o).y<0:return 400
    if name=='Inlay' and max(o.dimensions)>700:val=238
    if meta[n]['group']=='equipment':
        val=270 if max(o.dimensions)>35 else 106
        if name.startswith(('Swept','Belly','Power','Keel','Aero','Sculpt','Fairing')):val=720
        if name=='Detail':val=12
        if n==nose('Barrel') and name in ('Emitter face','Precision race'):val=260
    return max(10,int(val*[1,.43,.22][l]))
def tri(o,me):
    return sum(len(p.vertices)-2 for p in me.polygons)
# Use natural edge sharpness on capped, non-subdivided rings.
unique={o:n for n,(a,_) in parts.items() for o in a}
for o in unique:
    if o.type=='MESH':
        if not o.modifiers and not o.name.startswith('SM_'):o.data.set_sharp_from_angle(angle=1.04)
        for mod in o.modifiers:
            if mod.type=='BEVEL':mod.segments=2
dg=update()
basecount={o:tri(o,o.evaluated_get(dg).data) for o in unique if o.type=='MESH'}
mods={}
for o,count in basecount.items():
    if count>10 and not o.name.startswith('Ink'):
        m=mods[o]=o.modifiers.new('Screen budget','DECIMATE')
        m.use_collapse_triangulate=True
        if o.name.startswith(('Bicubic','One-piece','Panoramic','Manta','Ventral')):m.use_symmetry=True;m.symmetry_axis='Y'
# Bake unambiguous triangle winding, including mirrored UE local bases.
def name42(o):return o.name.split(".")[0]
def join(n,objects,mat,dg):
    verts=[];tris=[];ids=[];norms=[];slots=[]
    patch=None
    for o in objects:
        if o.name.startswith('Flush split'):
            if l==2:continue
            if patch is None:
                patch=tree((verts[:fork_end],tris[:fork_tri]))
            path42=[]
            for pt in list(o.data.splines[0].points)[::1+l]:
                h,nor,_,_=patch.find_nearest(mat@V(pt.co[:3]))
                path42.append((h,nor))
            base=len(verts);npts=len(path42);ma=slots.index(M['graphite'])
            for j,(h,nor) in enumerate(path42):
                across=(path42[(j+1)%npts][0]-path42[j-1][0]).cross(nor).normalized()
                verts.extend([h+nor*.215+across*.69,h+nor*.215-across*.69])
            for j,(h,nor) in enumerate(path42):
                i=base+j*2;q=base+(j+1)%npts*2
                for tri42 in [(i,i+1,q),(q,i+1,q+1)]:
                    if (verts[tri42[1]]-verts[tri42[0]]).cross(verts[tri42[2]]-verts[tri42[0]]).dot(nor)<0:tri42=tri42[::-1]
                    tris.append(tri42);ids.append(ma);norms.extend([nor]*3)
            continue
        e=o.evaluated_get(dg);me=resurface(o,l) if o.name.startswith(("Bicubic","One-piece","Manta","Ventral","Panoramic")) else e.to_mesh()
        tf=mat@o.matrix_world;rot=tf.to_3x3().inverted().transposed()
        idx=[]
        for m in me.materials:
            m=m.original
            if m not in slots:slots.append(m)
            idx.append(slots.index(m))
        if (l and (o.type=='FONT' or name42(o).startswith('Ink'))) or (l==2 and (name42(o).startswith(('Inducer','Bleed','Slash','Inspection tab','Latch seat','Flush split')) or (o.type=='CURVE' and not o.name.startswith(('Sill','Hoop','A-pillar'))) or (n==hull('CabinFrame') and max(o.dimensions)<27) or (n.startswith('SM_Mech_Gear') and o.name.startswith(('Annulus','Bead'))))):
            e.to_mesh_clear()
            continue
        cv=[(rot@v.vector).normalized() for v in me.corner_normals]
        k=len(verts)
        verts.extend(tf@v.co for v in me.vertices)
        mirror=tf.determinant()<0
        for t in me.loop_triangles:
            if t.area<.00002:continue
            tris.append(tuple(k+j for j in (t.vertices[::-1] if mirror else t.vertices)))
            ids.append(idx[t.material_index])
            norms.extend(cv[j] for j in (t.loops[::-1] if mirror else t.loops))
        if o.name.startswith('Bicubic'):fork_end=len(verts);fork_tri=len(tris)
        e.to_mesh_clear()
    assert tris,n
    me=bpy.data.meshes.new(n)
    me.from_pydata(verts,[],tris);me.update()
    for m in slots:me.materials.append(m)
    me.polygons.foreach_set('material_index',np.array(ids,dtype=np.int32))
    me.polygons.foreach_set('use_smooth',np.ones(len(ids),dtype=bool))
    me.normals_split_custom_set(norms)
    return me
def data(me,tf=None):
    return ([tf@v.co if tf is not None else v.co.copy() for v in me.vertices],[tuple(t.vertices) for t in me.loop_triangles])
def cutBays(mesh):
    # Split the pressure skin and all crossing pinstripes. No blind polygon caps in the deployment path.
    m=mesh.copy();bm=bmesh.new();bm.from_mesh(m)
    for k,tf in stations42.items():
        w=75.1 if k=='Weapon' else 66.1
        bm.transform(tf.inverted())
        for a,b,z in [(w,-173,58),(w,-17,111)]:
            def near(f):return any(abs(v.co.x)<a+130 and v.co.y>b-85 for v in f.verts)
            for i,val in [(0,-a),(0,a),(1,b),(2,-z),(2,z)]:
                faces=[f for f in bm.faces if near(f) and min(v.co[i] for v in f.verts)<val<max(v.co[i] for v in f.verts)]
                geo=set(faces)
                for f in faces:geo.update(f.edges);geo.update(f.verts)
                bmesh.ops.bisect_plane(bm,geom=list(geo),plane_co=V((X,Y,Z)[i])*val,plane_no=(X,Y,Z)[i],dist=.00001)
            bmesh.ops.delete(bm,geom=[f for f in bm.faces if abs((p:=f.calc_center_median()).x)<a and p.y>b and abs(p.z)<z],context='FACES')
        bm.transform(tf)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bm.to_mesh(m);bm.free();m.update()
    return m
lods=[]
for l in range(3 if 'quick' not in sys.argv else 1):
    if l==1:
        for o in unique:
            if o.type=='CURVE':o.data.bevel_resolution=0
    for o,mod in mods.items():
        mod.ratio=min(1,budget(o,unique[o],l)/basecount[o])
    dg=update()
    lib42={n:join(n,a,mat,dg) for n,(a,mat) in parts.items()}
    lib42[hull('ForkArmorBays')]=cutBays(lib42[hull('ForkArmor')])
    for n,mesh42 in lib42.items():
        if 'GearFoot' in n:
            low=min(v.co.z for v in mesh42.vertices)
            for v in mesh42.vertices:
                if v.co.z<low+.05:v.co.z=-20
    seat42(lib42)
    lods.append(lib42)
    for key in ('stock','equipment'):
        print('TOTAL',l,key,sum(len(lib42[n].polygons) for n,_,_ in placements if meta[n]['group']==key),flush=True)
for n in lods[0]:print(n,[len(lib[n].polygons) for lib in lods],flush=True)
