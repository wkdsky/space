# Each polygon carries its material and per-corner normals across every cut.
def triangles(me,tf=T()):
    normal=tf.to_3x3()
    pts=[tf@v.co for v in me.vertices]
    ns=[normal@n.vector for n in me.corner_normals]
    return [(me.materials[t.material_index],[(pts[v],ns[i]) for v,i in zip(t.vertices,t.loops)]) for t in me.loop_triangles]
def bake(tris,name,slots):
    v=[];f=[];ids=[];norm=[];index={}
    for m,poly in tris:
        for j in range(1,len(poly)-1):
            tri=[poly[0],poly[j],poly[j+1]]
            a,b,c=[p for p,n in tri]
            if (b-a).cross(c-a).length<.00005:continue
            face=[]
            for p,n in tri:
                k=tuple(p)
                if k not in index:index[k]=len(v);v.append(p)
                face.append(index[k]);norm.append(n)
            f.append(face);ids.append(slots.index(m))
    me=bpy.data.meshes.new(name)
    me.from_pydata(v,[],f);me.update()
    for m in slots:me.materials.append(m)
    me.polygons.foreach_set('material_index',np.array(ids,dtype=np.int32))
    me.polygons.foreach_set('use_smooth',np.ones(len(ids),dtype=bool))
    me.normals_split_custom_set(norm)
    return me
def clip(tris,planes):
    inside=[];outside=[]
    for m,poly in tris:
        if any(all(p[i]*d>b for p,n in poly) for i,d,b in planes):
            outside.append((m,poly));continue
        for i,d,b in planes:
            keep=[];cut=[]
            for j,(p,n) in enumerate(poly):
                q,u=poly[j-1]
                a=p[i]*d-b;c=q[i]*d-b
                if (a<=0)!=(c<=0):
                    t=a/(a-c)
                    r=p.lerp(q,t);r[i]=b*d
                    point=(r,n.lerp(u,t).normalized())
                    keep.append(point);cut.append(point)
                (keep if a<=0 else cut).append((p,n))
            if len(cut)>=3:outside.append((m,cut))
            poly=keep
            if len(poly)<3:break
        if len(poly)>=3:inside.append((m,poly))
    return outside,inside
def quad(a,b,c,d,m):
    n=(b-a).cross(c-a).normalized()
    return M[m],[(p,n) for p in (a,b,c,d)]
def edges(poly,planes):
    for j,(p,n) in enumerate(poly):
        q=poly[j-1][0]
        if any(abs(p[i]*d-b)<.0001 and abs(q[i]*d-b)<.0001 for i,d,b in planes):yield p,q
def cutBays(mesh):
    skin43=triangles(mesh)
    slots=list(mesh.materials)
    # Line all four gear wells from the actual lower skin to the internal crossmember.
    for x in [250,-470]:
        for y in [-555,555]:
            planes=[(0,1,x+129),(0,-1,39-x),(1,1,y+34),(1,-1,34-y),(2,1,-32)]
            skin43,well=clip(skin43,planes)
            for m,poly in well:
                if m not in (M['silk'],M['carbon'],M['graphite']):continue
                cap=lambda p:V((p.x,p.y,-32))
                skin43.append((M['graphite'],[(cap(p),-Z) for p,n in poly]))
                for p,q in edges(poly,planes[:-1]):skin43.append(quad(q,p,cap(p),cap(q),'graphite'))
    lib42[hull('ForkArmor')]=bake(skin43,'Stock',slots)
    for kind,root in stations42.items():
        L=75 if kind=='Weapon' else 66
        x,y,z=root.translation;sign=1 if y>0 else -1
        def boundary(gap):
            return [(0,1,x+L-gap),(0,-1,L-x-gap),(2,1,z+59-gap),(2,-1,59-z-gap),(1,-sign,-580)]
        skin43,aperture=clip(skin43,boundary(0))
        _,slab=clip(aperture,boundary(.53))
        pivot=T(0,-6,61)
        into=(root@pivot).inverted()
        key=dock(kind,'UpperDoor')
        frame=lib42[key]
        panel=[]
        for m,poly in slab:
            front=[(into@p,into.to_3x3()@n) for p,n in poly]
            panel.append((m,front))
            if m==M['silk']:
                panel.append((M['magnesium'],[(p-Y*2.4,-n) for p,n in reversed(front)]))
                for p,q in edges(poly,boundary(.53)[:-1]):
                    a,b=into@p,into@q
                    panel.append(quad(a,b,b-Y*2.4,a-Y*2.4,'foil'))
        # Project inscriptions onto the exact surface for every LOD.
        face=tree(data(mesh))
        for m,poly in triangles(frame):
            row=[]
            for p,n in poly:
                if p.y>1:
                    h=face.ray_cast(root@pivot@V((p.x,40,p.z)),Y*(-sign),100)[0]
                    p=(into@h)+Y*(.32+p.y-2)
                row.append((p,n))
            panel.append((m,row))
        lib42[key]=bake(panel,key,list(dict.fromkeys([*frame.materials,*slots,M['magnesium']])))
    return bake(skin43,'Equipped',slots)
surface=source('surface').replace('[72,44,26]','[144,76,48]').replace('[39,25,18]','[59,37,24]')
run43(surface)
reduce=source('reduce')
run43(reduce[reduce.index('def budget'):reduce.index('def cutBays')].replace('mod.segments=2','mod.segments=3'))
base_budget=budget
def budget(o,n,l):
    if n.startswith('SM_Mech_Gear') or o.name.startswith('Bezel') or n=='SM_Ship_CentralTerminal':
        return max(24,int(basecount[o]*[1,.50,.24][l]))
    if n.startswith('SM_Dock') and n.endswith(('Door','Mount')):return max(24,int(basecount[o]*[1,.55,.31][l]))
    return base_budget(o,n,l)
run43(reduce[reduce.index('lods=[]'):])
