"""Noctis foundry bulkhead and pier clamps. Model in mine-local metres (+X toward the arena)."""
from math import cos, sin, pi, tau
from pathlib import Path


steel, ivory = 'GunmetalSteel', 'TitaniumArmor'
ochre, lens = 'c55b0f', '+d74b08'
verts, colors, faces, materials = [], [], [], []


def solid(rows, material, loop=False, edge=None):
    """Join cross-sections, preserving the cut edge as a distinct metal finish."""
    start = len(verts)
    n = len(rows[0])
    for ring in rows:
        verts.extend(ring)
        colors.extend([material] * n)

    def face(i, j, k, mat):
        faces.append((i, j, k))
        materials.append(mat)

    for index in range(len(rows) if loop else len(rows) - 1):
        a = start + index*n
        b = start + ((index + 1) % len(rows))*n
        mat = edge if edge and index == len(rows)-2 else material
        for j in range(n):
            k = (j+1) % n
            face(a+j, a+k, b+k, mat)
            face(a+j, b+k, b+j, mat)
    if not loop:
        a, b = start, len(verts)-n
        for j in range(1, n-1):
            face(a, a+j+1, a+j, material)
            face(b, b+j, b+j+1, material)


def relief(x, depth, yz, mat=steel, bevel=0, edge=None):
    """Convex cut plates extruded toward +X, with an optional chamfered lip."""
    points = list(yz)
    if sum(y*z2-y2*z for (y,z),(y2,z2) in zip(points, points[1:]+points[:1])) < 0:
        points.reverse()
    cy, cz = [sum(q)/len(q) for q in zip(*points)]
    rows = [[(a,y,z) for y,z in points] for a in (x-depth, x-bevel)]
    if bevel:
        sy, sz = [1-2*bevel/(max(q)-min(q)) for q in zip(*points)]
        rows.append([(x, cy+sy*(y-cy), cz+sz*(z-cz)) for y,z in points])
    solid(rows, mat, edge=edge)


def panel(x,y,z,w,h,d,mat=steel,cut=0,bevel=0):
    u,v=w/2,h/2
    c = cut
    path = [(-u+c,-v),(u-c,-v),(u,-v+c),(u,v-c),(u-c,v),(-u+c,v),(-u,v-c),(-u,-v+c)]
    relief(x,d,[(y+i,z+j) for i,j in (path if c else path[::2])],mat,bevel)


def shaft(x,y,profile,mat=steel,count=8,axis=2):
    def point(d,r,a):
        p,q=r*cos(a),r*sin(a)
        if axis==0:
            return d, x+p, y+q
        if axis==1:
            return x+q,d,y+p
        return x+p,y+q,d
    solid([[point(d,r,tau*(i+.5)/count) for i in range(count)] for d,r in profile],mat)


def gate():
    # A continuous black gasket covers the original 4.85 x 4.10 m collision plug.
    panel(.014,0,2.07,4.96,4.18,.08)
    panel(.207,0,4.35,6.49,.76,.46,steel,.21,.048)
    panel(.244,0,4.37,5.65,.48,.12,ivory,.12,.034)
    panel(.263,0,4.37,3.02,.40,.07,steel,.13)
    panel(.278,0,4.34,2.46,.058,.035,lens)
    panel(.199,0,4.008,4.48,.066,.09)
    for side in (-1,1):
        def leaf(x,outline,material=ivory,depth=.05,chamfer=.014):
            relief(x,depth,[(side*y,z) for y,z in outline],material,chamfer,
                   steel if material==ivory and chamfer else None)
        # Recessed pressure door, split seam and keyed trapezoidal face plates.
        panel(.054,side*1.085,2,2.148,3.98,.068,steel,.085,.021)
        leaf(.092,[(.104,2.54),(.61,2.126),(1.63,2.126),(1.99,2.49),
                   (1.99,3.59),(1.74,3.85),(.104,3.85)])
        leaf(.092,[(.104,.18),(1.74,.18),(1.99,.44),(1.99,1.51),
                   (1.63,1.874),(.61,1.874),(.104,1.46)])
        for h in (0,1):
            def height(z):
                return 4-z if h else z
            leaf(.104,[(.102,height(.53)),(1.925,height(.53)),(1.73,height(.31)),(.102,height(.31))],ochre,.019,0)
            leaf(.110,[(1.26,height(.165)),(1.45,height(.165)),(1.995,height(.728)),(1.995,height(.932))],steel,.035,.007)
            panel(.113,side*.232,height(.99),.108,.75,.044,steel,.036)
            panel(.122,side*.232,height(.99),.043,.57,.027,lens)
            for a in (.55,.83):
                shaft(side*a,height(1.10),[(.082,.046),(.118,.046)],steel,6,0)
        panel(.118,side*.056,2,.064,3.91,.106,steel)
        for z in (.115,3.895):
            panel(.14,side*.93,z,1.61,.135,.127,steel,.046)
        # Dual-action horizontal hydraulic dogs meet at the split coupling.
        panel(.109,side*1.388,2,1.62,.46,.095,steel,.115)
        shaft(.136,2,[(side*v,.108) for v in (.418,2.191)[::side]],ivory,8,1)
        profile=[(1.048,.14),(1.095,.186),(1.638,.186),(1.68,.146)]
        shaft(.142,2,[(side*v,r) for v,r in profile[::side]],steel,10,1)
        for y in (1.166,1.556):
            panel(.329,side*y,2,.073,.36,.124,ochre)
        for y in (.86,1.87):
            panel(.304,side*y,2,.15,.557,.25,steel,.062,.022)
            for z in (1.803,2.197):
                shaft(side*y,z,[(.296,.045),(.326,.045)],ivory,6,0)

        # Split lock. Each half has a keyed arc, recessed amber index and a hub.
        arc=[(-pi/2+.035)+(pi-.07)*i/10 for i in range(11)][::-side]
        solid([[(x,side*r*cos(a),2+r*sin(a)) for x,r in
               ((.065,.347),(.065,.656),(.22,.656),(.283,.582),(.283,.347))]
               for a in arc],steel)
        for i in (1,4,7):
            for j in (i,i+1):
                a,b=arc[j:j+2]
                leaf(.296,[(r*cos(t),2+r*sin(t)) for t,r in
                      ((a,.442),(a,.507),(b,.507),(b,.442))],
                      lens if i==4 else ivory,.028,0)
        leaf(.244,[(.023,1.664),(.139,1.664),(.307,1.862),(.307,2.138),
                   (.139,2.336),(.023,2.336)],ivory,.181,.027)
        panel(.258,side*.085,2,.073,.414,.027,steel,.031)
        panel(.267,side*.085,2,.035,.291,.023,lens)

        # Recessed armored jambs with a visible piston and protected amber pilot.
        panel(.212,side*2.647,2.06,1.145,4.22,.418,steel,.146,.045)
        panel(.255,side*2.697,2.063,.694,3.78,.133,steel,.117)
        shaft(.278,side*2.704,[(.596,.096),(3.59,.096)],ivory)
        for h in (0,1):
            z=.525 if h==0 else 3.52
            panel(.362,side*2.626,z,.956,.999,.264,steel,.139,.053)
            panel(.398,side*2.626,z,.587,.606,.111,ivory,.096,.024)
            panel(.417,side*2.626,z,.492,.128,.08,steel)
            z=1.215 if h==0 else 2.834
            shaft(.278,side*2.704,[(z-.334,.148),(z+.334,.148)],steel)
            shaft(.278,side*2.704,[(z-.063,.16),(z+.063,.16)],ochre)
        panel(.38,side*2.285,2,.255,2.434,.26,steel,.054,.024)
        panel(.397,side*2.285,2,.093,1.812,.065,lens,.034)
        panel(.359,side*3.016,2,.207,2.731,.194,ivory,.051,.028)
        panel(.312,side*2.35,4.38,.52,.184,.134,steel,.053)
        for i in (-1,0,1):
            panel(.329,side*(2.35+i*.134),4.38,.067,.101,.04,lens)


def collars():
    # The same eight-flat profile and axial stations as SM_Noctis_CathedralPillar.
    for index,h in enumerate((3.28,8.50,13.65,18.81)):
        r=1.22-(h-3.18)*.12/15.6
        def hoop(profile,mat):
            solid([[(rad*cos(tau*(j+.5)/8),rad*sin(tau*(j+.5)/8),h+z) for j in range(8)]
                   for z,rad in profile],mat,loop=True)
        d=.285 if index==0 else .182
        hoop([(-d,r+.056),(-d+.048,r+.127),(d-.048,r+.127),(d,r+.056),
              (d,r-.047),(-d,r-.047)],steel)
        hoop([(-.044,r+.143),(.044,r+.143),(.044,r+.077),(-.044,r+.077)],ochre)
        for i in range(0 if index==0 else 1,8,1 if index==0 else 2):
            a=tau*i/8
            k=len(verts)
            panel(r+.137,0,h,.198,d*2+.092,.182,steel,.052,.021)
            for dz in ((-.176,.176) if index==0 else (0,)):
                shaft(0,h+dz,[(r+.132,.057),(r+.165,.057)],ivory,6,0)
            if not index:
                # Tapered load-transfer brackets fit inside the plinth footprint.
                solid([[(x+p,y,z) for p,y in ((-.19,-w),(.03,-w),(.03,w),(-.19,w))]
                       for z,x,w in ((1.12,1.53,.24),(1.34,1.545,.24),(2.91,1.357,.117),(3.08,1.322,.117))],steel)
                panel(1.575,0,1.558,.249,.442,.171,ivory,.049,.022)
            verts[k:]=[(x*cos(a)-y*sin(a),x*sin(a)+y*cos(a),z) for x,y,z in verts[k:]]


def export(name,minimum):
    assert minimum <= len(faces) <= 3500, (name,len(faces))
    print(name,len(faces),'triangles',[(round(min(v),4),round(max(v),4)) for v in zip(*verts)])
    if __name__=='__main__':
        import bpy
        import numpy as np
        mesh=bpy.data.meshes.new(name)
        xyz=np.asarray(verts)*[1,-1,1]
        tris=np.array(faces)[:,::-1]
        mesh.from_pydata(xyz.tolist(),[],tris.tolist())
        mesh.update()
        tri=xyz[tris]
        normals=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
        assert np.linalg.norm(normals,axis=1).min()>1.e-7
        dim=np.abs(normals).argmax(axis=1)[:,None]
        uv=np.stack([np.where(dim==0,tri[:,:,1],tri[:,:,0]),np.where(dim==2,tri[:,:,1],tri[:,:,2])],axis=2)
        slots=[steel,ivory,'AccentTrim']
        ids=np.array([slots.index(m) if m in slots else 2 for m in materials])
        uv/=np.array([2.,4.,2.])[ids,None,None]
        uv-=np.floor(uv.mean(1))[:,None,:]
        track=np.array([2 if m==lens else 0 for m in materials])
        v=uv[:,:,1]
        v[ids==2]=(1-(track[:,None]+.5+.2*(v-v.mean(1)[:,None]))/4)[ids==2]
        mesh.uv_layers.new(name='UVMap').data.foreach_set('uv',np.float32(uv).ravel())
        for slot in slots:
            key='NM2_'+slot
            mesh.materials.append(bpy.data.materials.get(key) or bpy.data.materials.new(key))
        mesh.polygons.foreach_set('material_index',np.int32(ids))
        tint=[[*bytes.fromhex(c.lstrip('+')),255] if c in (lens,ochre) else [255]*4 for c in colors]
        mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT').data.foreach_set('color',(np.float32(tint)/255).ravel())
        obj=bpy.data.objects.new(name,mesh)
        bpy.context.scene.collection.objects.link(obj)
        obj.select_set(True)
        bpy.context.view_layer.objects.active=obj
        path=Path(__file__).with_name(name+'.fbx')
        result=bpy.ops.export_scene.fbx(filepath=str(path),use_selection=True,axis_forward='-Y',
                 axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR',use_tspace=True,bake_anim=False)
        assert 'FINISHED' in result
        obj.select_set(False)
    verts.clear()
    colors.clear()
    faces.clear()
    materials.clear()


if __name__=='__main__':
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    gate()
    export('SM_N4_BlastGate',2000)
    collars()
    export('SM_N4_PierCollar',200)
