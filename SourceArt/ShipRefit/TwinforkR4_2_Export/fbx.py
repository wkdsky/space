"""Separate FBXs use the same axis settings as build_ship_mechanics.py. Verify serialized numbers."""
from io_scene_fbx import parse_fbx
import hashlib
def scale_for(n):
    if n.startswith(('SM_Laser_','SM_Nose_')):return (-1,1,1)
    if n=='SM_Ship_CentralTerminal' or (n.startswith('SM_Dock_') and not n.endswith(('Mount','Strut'))):return (-1,-1,1)
    return (1,1,1)
def old_asset(n):
    key=n.replace('ForkArmorBays','ForkArmor').replace('MountRoof','Mount').replace('MountAft','Mount').replace('SocketOpposite','Socket').removesuffix('Rear')
    if key.startswith('SM_CommsTerminal'):key='SM_CommsTerminal'
    if key=='SM_CommsSaddles':return None
    if key.startswith('SM_Dock_') and key.endswith('Mount'):key='SM_Mech_Dock'+key.split('_')[2]+'Mount'
    folder='Docks/Meshes/' if key.startswith(('SM_Dock','SM_Ship')) else 'Communicator/' if key.startswith('SM_Comms') else 'Refit/Meshes/'
    asset='Space/Ships/'+folder+key
    assert (dst.parents[2]/'Content'/(asset+'.uasset')).exists(),asset
    return '/Game/'+asset
def matrix42(w):return [[round(v,6) for v in row] for row in w]
def pbr(m):
    bs=next(n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
    def scalar(k):return round(bs.inputs[k].default_value,5)
    def rgb(k):return [round(v,6) for v in bs.inputs[k].default_value[:3]]
    a=dict(BaseColor_linear=rgb('Base Color'),Metallic=scalar('Metallic'),Roughness=scalar('Roughness'),ClearCoat=scalar('Coat Weight'),ClearCoatRoughness=scalar('Coat Roughness'),Emission_linear=rgb('Emission Color'),EmissionStrength=scalar('Emission Strength'),Alpha=1,blend='Opaque')
    if m==M['carbon']:a.update(procedural='LocalPosition cm rotated about Y by 0.785 rad, checker at 2.1/cm',checker_linear=[[.022,.029,.041],[.035,.047,.057]])
    if m==M['canopy']:a.update(Alpha=.193,blend='Translucent / two-sided',IOR=1.55,Opacity='saturate(0.193 + Fresnel(IOR))',transmission_tint=[.66,.88,.94])
    return a
def child(a,k):return next(x for x in a.elems if x.id==k)
def readback(path,me,scale):
    root,ver=parse_fbx.parse(str(path))
    settings={e.props[0]:e.props[-1] for e in child(child(root,b'GlobalSettings'),b'Properties70').elems}
    assert abs(settings[b'UnitScaleFactor']-1)<.0001 and settings[b'UpAxis']==2
    obj=child(root,b'Objects');geo=child(obj,b'Geometry')
    positions=np.array(child(geo,b'Vertices').props[0]).reshape(-1,3)
    expected=np.array([v.co[:] for v in me.vertices])
    delta=np.abs(positions*np.array(scale)-expected).max()
    indices=np.array(child(geo,b'PolygonVertexIndex').props[0]).reshape(-1,3)
    normals=np.array(child(child(geo,b'LayerElementNormal'),b'Normals').props[0]).reshape(-1,3)
    assert np.isfinite(normals).all() and len(normals)>0
    assert (indices[:,2]<0).all() and len(indices)==len(me.polygons) and delta<.001,(path,delta)
    return dict(file=path.relative_to(dst).as_posix(),triangles=len(indices),max_local_error_cm=round(float(delta),7),sha256=hashlib.sha256(path.read_bytes()).hexdigest())
def emit(n,me,folder,scale):
    # Normal and triangle order must both follow any reflection baked into the asset.
    path=dst/folder/(n+'.fbx')
    path.parent.mkdir(parents=True,exist_ok=True)
    tf=Mat.Diagonal((*scale,1));mir=tf.determinant()<0
    vv,ff=data(me,tf)
    cp=bpy.data.meshes.new(n)
    cp.from_pydata(vv,[],[(c,b,a) for a,b,c in ff] if mir else ff);cp.update()
    normals=[]
    for p in me.polygons:
        normals.extend(tf.to_3x3()@me.corner_normals[i].vector for i in (reversed(p.loop_indices) if mir else p.loop_indices))
    for m in me.materials:cp.materials.append(m)
    for src,f in zip(me.polygons,cp.polygons):f.material_index=src.material_index;f.use_smooth=True
    cp.normals_split_custom_set(normals)
    ob=bpy.data.objects.new('ExportMesh',cp);S.collection.objects.link(ob)
    ob.name=n
    for o in bpy.context.selected_objects:o.select_set(False)
    ob.select_set(True);bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.fbx(filepath=str(path),use_selection=True,object_types={'MESH'},axis_forward='-Y',axis_up='Z',apply_unit_scale=True,bake_anim=False,add_leaf_bones=False,mesh_smooth_type='OFF',use_mesh_modifiers=False)
    bpy.data.objects.remove(ob,do_unlink=True);bpy.data.meshes.remove(cp)
    return readback(path,me,scale)
def collision(n,pts):
    bm=bmesh.new()
    for v in pts:bm.verts.new(v)
    result=bmesh.ops.convex_hull(bm,input=list(bm.verts))
    bmesh.ops.delete(bm,geom=[v for v in bm.verts if not v.link_faces],context='VERTS')
    bmesh.ops.triangulate(bm,faces=list(bm.faces));bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges) and bm.calc_volume()>0
    me=bpy.data.meshes.new(n);bm.to_mesh(me);bm.free();me.update()
    return me
def proxy(n,pts):
    # Support directions, sampled on two latitude circles plus the principal axes.
    directions=np.array([(cos(t),sin(t),z) for z in [-1,0,1] for t in angles(12)]+[(0,0,1),(0,0,-1)])
    v=np.array(pts)
    return collision(n,v[np.unique((v@directions.T).argmax(axis=0))])
def output():
    files={};materials={};co={}
    for o in list(bpy.data.objects):
        if o.name.startswith('SM_'):o.name='Rig | '+o.name
    for n,me in lods[0].items():
        key=hull('ForkArmor') if n==hull('ForkArmorBays') else n
        instances=[dict(root=r,origin_UE_cm=[round(f,5) for f in w.translation],matrix_UE=matrix42(w)) for a,w,r in placements if a==key]
        rel=scale_for(n);pre=(-rel[0],rel[1],rel[2])
        slots=[m.name for m in me.materials]
        for m in me.materials:materials[m.name]=pbr(m)
        assert all(slots==[m.name for m in lib[n].materials] for lib in lods)
        files[n]=dict(original=old_asset(n),category=meta[key]['group'],pivot_local_cm=[0,0,0],installed=instances,component_scale=rel,FBX_pre_scale=pre,slots=slots,LODs=[emit(n,lib[n],'LOD%d'%i,pre) for i,lib in enumerate(lods)])
    for key in ['Cabin','Left','Right','Bridge']:
        n='SM_Refit_Col_'+key
        if key=='Cabin':pts=data(lods[0][hull('CabinArmor')])[0]
        elif key=='Bridge':pts=[p for p in data(lods[0][hull('ForkFrame')])[0] if abs(p.y)<433 and p.x<-410]
        else:pts=[p for p in data(lods[0][hull('ForkArmor')])[0] if (p.y<0)==(key=='Left')]
        me=proxy(n,pts)
        co[n]=dict(**emit(n,me,'Collision',(-1,1,1)),original=old_asset(n),root='cabin' if key=='Cabin' else 'ship',closed_convex=True)
    for k in stations42:
        for a in ['Body','Screen','Tray']:
            ident=dock(k,a);n='UCX_'+ident+'_00'
            me=proxy(n,data(lods[0][ident])[0])
            co[n]=dict(**emit(n,me,'Collision',files[ident]['FBX_pre_scale']),original=old_asset(ident),attach=ident,closed_convex=True)
    def totals(keys):return [sum(len(lib[n].polygons) for n in keys) for lib in lods]
    bare=[n for n,w,r in placements if meta[n]['group']=='stock']
    full=[hull('ForkArmorBays') if n==hull('ForkArmor') else n for n,w,r in placements]
    counts=dict(unique_files=totals(files),bare=totals(bare),stock_with_console=totals(bare+['SM_Ship_CentralTerminal']),equipment=totals([n for n,w,r in placements if meta[n]['group']=='equipment']),equipped=totals(full),collision=sum(x['triangles'] for x in co.values()))
    print('BUDGET',counts,flush=True)
    package=dict(version='Twinfork R4.2 / 2A',units='cm',axes='UE +X bow, +Y right, +Z up. Studio mirrors UE Y. FBX -Y forward +Z up. UE project importer reflects X. UE local = FBX vertices * (-1,1,1) * component_scale. Scale struts additionally by length / 100 along Z. Use supplied normals.',workflow='Import LOD0 then attach corresponding LOD1/LOD2 FBX. Component scale is separate from hardpoint and placement transforms. Map slots by name. Stock ForkArmor and ForkArmorBays are mutually exclusive. Use bays for both docks. 4 closed ship proxies are separate meshes. Include UCX meshes with their matching render mesh for Unreal collision import.',textures=[],shading='Linear RGB, procedural object space. No external bitmap dependencies. Use two-sided surfaces for graphics and open trim. Apply parameters by slot in UE.',counts=counts,assets=files,collision=co,materials=materials,BVH=report42)
    package['rig']=dict(gear='Hip + (0,0,-70) knee + (0,0,-40) ankle. Y rotation. Four contact surfaces -192.',coupling='Pins ride slides, lift Z32. Slide outward 158 cm, rear plate +120 X, cabin +1000 X. Captive slideways fixed.',dock='Material (-65,646,-5) yaw 0, Weapon (125,-646,-5) yaw 180. Local +Y face. See pose.py. ScreenTarget anchor (0,9,31 / 29.5), extent (48,5,28).',terminal='(308,0,5) yaw -90. Back X302, anchor (0,10,0). Coplanar test uses 0.002 cm outward bias.',comms='2+2, only in gameplay. Terminals +6.4 along local X relative to seats.',turret='Yaw Z, Pitch about local Y at z48, muzzle +119 X (socket -119 under inherited negative X).',nose='Pitch pivot X32, muzzle +30 X (socket -30).',main='Fixed +X, muzzle (282,0,-37).',Bvh_scope='Surface triangle overlaps between independent groups. Cabin versus fully equipped frame at 0/120/500/1000. 201 samples per dock per LOD, moving parts versus cut skin and each other incl mount. Turret pitch -8..80 step 4, roof yaw step 15 at -8/0/40/80, wing/nose +/-6 and neutral, recoil endpoints. Empty arrays/dicts mean no collisions. Static joins and captive telescoping pairs are not swept solids.')
    (dst/'export_manifest.json').write_text(json.dumps(package,indent=2,ensure_ascii=False),encoding='utf8')
output()
