from eco import *
import eco,grade21
# Signed union distance in metres. Interpolate the two raised wings along the galleries.
rects=[(-26.5,-6,8.35,13.5),(31.5,0,12.1,7.85),(22.5,8.5,3.2,4.3),(0,0,20,2.83)]
def distance(x,y):
    d=np.hypot(x,y)-12.78
    for a,b,w,h in rects:
        dx=np.abs(x-a)-w;dy=np.abs(y-b)-h
        d=np.minimum(d,np.hypot(np.maximum(0,dx),np.maximum(0,dy))+np.minimum(0,np.maximum(dx,dy)))
    return d
def smooth(t):
    u=t.clip(0,1)
    return u*u*(3-2*u)
def grade():
    bm=bmesh.new()
    me=bpy.data.meshes.new('R3 tessellation')
    me.from_pydata(t.verts.tolist(),[],t.idx.tolist());bm.from_mesh(me)
    # Split only long edges in the transition strip. Each shared edge is split once.
    for iteration in range(5):
        bm.verts.index_update();bm.edges.index_update()
        xyz=np.array([tuple(v.co) for v in bm.verts])
        edges=np.array([[e.verts[0].index,e.verts[1].index] for e in bm.edges])
        a,b=xyz[edges].transpose(1,0,2);mid=.5*(a+b)
        length=np.linalg.norm(a-b,axis=1)
        d=distance(*mid.T[:2])
        ids=np.flatnonzero((mid[:,2]>-20)&(abs(d-3)<4+length*.5)&(length>.68))
        if not len(ids):break
        bm.edges.ensure_lookup_table()
        bmesh.ops.subdivide_edges(bm,edges=[bm.edges[i] for i in ids],cuts=1,use_grid_fill=True)
        ngons=[f for f in bm.faces if len(f.verts)>3]
        if ngons:bmesh.ops.triangulate(bm,faces=ngons)
    bm.to_mesh(me);bm.free()
    pts=np.array([tuple(v.co) for v in me.vertices])
    t.idx=np.array([p.vertices[:] for p in me.loop_triangles])
    bpy.data.meshes.remove(me)
    x,y,z=pts.T;d=distance(x,y)
    target=-.55+smooth((np.abs(x)-12.8)/6.6)*np.where(x>0,.78,.57)
    fac=(1-smooth(d/6))*(z>-20)
    # Preserve the SE collector, including its row overhang and a survey buffer.
    q=radians(5);u=(x-43.66915)*cos(q)+(y+20.36326)*sin(q)
    v=-(x-43.66915)*sin(q)+(y+20.36326)*cos(q)
    fac*=smooth(np.maximum(abs(u)-9.6,abs(v)-8.25)/1.5)
    keep=(x>=26)&(x<=44)&(y>=-7.8)&(y<=0)&(z>-20)
    old=z[keep].max()
    z+=fac*(target-z)
    t.verts=pts
    eco.tree=BVHTree.FromPolygons(pts.tolist(),t.idx.tolist(),all_triangles=True)
    grade21.preview_ground=ground
    return dict(frame='ENU m',circle=[0,0,12.78],rectangles_center_xy_half_extents=rects,feather_m=6,
        targets_m=dict(dome=-.55,hab=.02,lab=.23),formula='union signed distance d, z=mix(raw,target,1-smoothstep(0,6,d)), target=mix(-0.55, x>0?0.23:0.02, smoothstep(12.8,19.4,abs(x))), surface z>-20',
        south_peak_before_m=float(old),south_peak_after_m=float(z[keep].max()),pv_exclusion_C=dict(center=[43.66915,-20.36326],yaw=5,half_extents=[9.6,8.25],fade_outside_m=1.5,metric='max'),modified_vertices=int(np.count_nonzero(fac)),preview_only=True)
