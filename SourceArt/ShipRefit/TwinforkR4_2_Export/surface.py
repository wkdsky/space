# Resample regular bicubic patches by parameter, preserving every longitudinal paint break.
def resurface(o,l):
    cabin=o.name.startswith('One-piece')
    fork=o.name.startswith('Bicubic')
    arch=o.name.startswith('Panoramic')
    k=96 if cabin else 64 if fork else 49 if arch else 36
    rows=np.array([v.co[:] for v in o.data.vertices]).reshape(-1,k,3)
    nr=len(rows)
    def basis(n,tt,wrap=False):
        b=np.zeros((len(tt),n))
        for a,u in enumerate(tt):
            i=int(u);t=u-i
            for j,w in enumerate([(1-t)**3,4-6*t*t+3*t**3,1+3*t+3*t*t-3*t**3,t**3]):
                col=(i+j-1)%n if wrap else min(n-1,max(0,i+j-1))
                b[a,col]+=w/6
        return b
    if fork:
        r=np.linspace(0,nr-1,[44,30,21][l]);markers=[0,39,40,56,57,k]
    elif cabin:
        r=np.linspace(0,nr-1,[39,25,18][l]);markers=[0,51,52,92,93,k]
    elif arch:
        r=np.linspace(0,nr-1,[32,22,15][l]);markers=[0,1,5,43,47,48]
    else:
        r=np.linspace(0,nr-1,[49,31,22][l]);markers=[0,18,36]
    if arch or cabin:r=np.unique([*r,*([5,6] if arch else [1,2,12,14,15])])
    resolution=([72,44,26] if cabin else [64,40,25] if fork else [48,28,17] if arch else [24,16,12])[l]
    t=[x for a,b in zip(markers,markers[1:]) for x in np.linspace(a,b,max(1,round(resolution*(b-a)/k)),endpoint=False)]
    if arch:t.append(48)
    nt=len(t);ns=nt-int(arch)
    coords=np.einsum('ij,kl,jlh->ikh',basis(nr,r),basis(k,t,not arch),rows,optimize=True)
    verts=coords.reshape(-1,3).tolist()
    faces=[];indices=[]
    for i in range(len(r)-1):
        for j in range(ns):
            a=i*nt+j;b=i*nt+(j+1)%nt
            faces.append((a,b,b+nt,a+nt))
            indices.append(o.data.polygons[int((r[i]+r[i+1])/2)*(k-int(arch))+int(t[j])].material_index)
    if not arch:
        faces.extend([tuple(range(nt)),tuple(range((len(r)-1)*nt,len(r)*nt))])
    me=bpy.data.meshes.new('Limit surface')
    me.from_pydata(verts,[],faces);me.update()
    for m in o.data.materials:me.materials.append(m)
    bm=bmesh.new();bm.from_mesh(me);bm.faces.ensure_lookup_table()
    for f,m in zip(bm.faces,indices):f.material_index=m;f.smooth=True
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if arch and bm.faces[len(indices)//2+nt//2].normal.z<0:bmesh.ops.reverse_faces(bm,faces=list(bm.faces))
    bm.to_mesh(me);bm.free();me.update()
    return me
def seat42(lib):
    # Follow the *final* LOD surface including shoulder trim. One mount must clear both handed skins.
    wings=tree(data(lib[hull('ForkArmorBays')]))
    cell=tree(data(lib[hull('CabinArmor')]))
    for i,(x,y,z,k) in enumerate(mounts):
        me=lib[laser(['Mount','MountAft','MountRoof'][i])]
        for v in me.vertices:
            a,b,h=v.co
            if h>3.9:continue
            surf=cell if i==2 else wings
            heights=[(surf.ray_cast((x+k*a,s*y+k*b,z+70),-Z,155)[0].z-z)/k for s in (-1,1)]
            v.co.z=max(h,max(heights)+(1.1 if i==2 else .65))
        me.update()
    me=lib[nose('Housing')]
    for v in me.vertices:
        x,y,z=v.co
        if x>5:continue
        limits=[wings.ray_cast((738,520*s+y,z+6),-X,300)[0].x-648 for s in (-1,1)]
        v.co.x=max(x,max(limits)+1.15)
    me.update()

    # Correct isolated chord intersections at coarse LODs without globally lifting the contact rim.
    for n,poses,tf,step in [
        ('SM_CommsSaddles',[T()],cell,.14*X),
        (nose('Housing'),[T(648,s*520,6) for s in (-1,1)],wings,.32*X),
        (laser('Mount'),[T(130,s*520,130) for s in (-1,1)],wings,.22*Z),
        (laser('MountAft'),[T(-320,s*520,135) for s in (-1,1)],wings,.22*Z)]:
        me=lib[n]
        for _ in range(22):
            moved=set()
            for w in poses:
                for a,b in tree(data(me,w)).overlap(tf):moved.update(me.loop_triangles[a].vertices)
            if not moved:break
            for i in moved:me.vertices[i].co+=step
        me.update()
