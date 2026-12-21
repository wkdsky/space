import bpy as b
import bmesh
from pathlib import Path
from mathutils.bvhtree import BVHTree

for path in Path(__file__).parent.glob('SK_*.blend'):
    b.ops.wm.open_mainfile(filepath=str(path))
    obj=b.data.objects[path.stem]
    rig=b.data.objects['Armature']
    scene=b.context.scene
    mesh=obj.data
    bm=bmesh.new()
    bm.from_mesh(mesh)
    assert all(e.is_manifold and e.is_contiguous for e in bm.edges)
    assert all(v.is_manifold for v in bm.verts)
    todo=set(bm.faces)
    while todo:
        pending=[todo.pop()]
        volume=0.
        while pending:
            face=pending.pop()
            origin=face.verts[0].co
            for j in range(1,len(face.verts)-1):
                volume+=origin.dot(face.verts[j].co.cross(face.verts[j+1].co))
            for e in face.edges:
                for f in e.link_faces:
                    if f in todo:
                        todo.remove(f)
                        pending.append(f)
        assert volume>0.,volume
    bm.free()
    assert all(abs(sum(g.weight for g in v.groups)-1)<1e-5 for v in mesh.vertices)
    groups=[g.name for g in obj.vertex_groups]
    rigid={};armor={}
    for f in mesh.polygons:
        bones={groups[g.group] for i in f.vertices for g in mesh.vertices[i].groups if g.weight>0}
        if f.material_index in (0,4):assert len(bones)==1,bones
        if f.material_index==0:armor.setdefault(next(iter(bones)),[]).append(tuple(f.vertices))
        if len(bones)==1:rigid.setdefault(next(iter(bones)),[]).append(tuple(f.vertices))
    matrices=[]
    for frame in range(37):
        scene.frame_set(frame)
        matrices.append([p.matrix.copy() for p in rig.pose.bones])
        m=obj.evaluated_get(b.context.evaluated_depsgraph_get()).data
        pts=[v.co.copy() for v in m.vertices]
        trees={k:BVHTree.FromPolygons(pts,a) for k,a in rigid.items() if k.startswith(('Petal','Neck','Inner'))}
        for k,t in trees.items():
            for j,u in trees.items():
                if j>k and 'Petal' in k+j:
                    assert not t.overlap(u),(k,j,frame)
        shells={k:BVHTree.FromPolygons(pts,a) for k,a in armor.items()}
        for k,t in shells.items():
            for j,u in shells.items():
                if j>k:
                    assert not t.overlap(u),(k,j,frame)
        if frame in (0,12,24,30,36):
            dims=[round(max(v[i] for v in pts)-min(v[i] for v in pts),4) for i in range(3)]
            print(path.stem,frame,dims)
    rig.animation_data.action=b.data.actions['Anim_TamedToUntamed']
    for frame in range(37):
        scene.frame_set(frame)
        for p,m in zip(rig.pose.bones,matrices[36-frame]):
            assert max(abs(a-b) for row,col in zip(p.matrix,m) for a,b in zip(row,col))<1e-4,(frame,p.name)
    print('PASS',path.stem,len(mesh.loop_triangles),flush=True)
