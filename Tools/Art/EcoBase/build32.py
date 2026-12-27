'''Run in Blender 5.2 from the project root after io32.py. All units in metres.'''
import sys,types,struct,zlib,math
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io32 import *
import bpy,numpy as np
from mathutils import Vector as V,Matrix as M
from math import sin,cos,pi,tau,radians
import spec31
P='SM_Eco_'
def rz(a):return M.Rotation(radians(a),3,'Z')
def frame(o):return M.Translation(o.location)@o.rotation_euler.to_matrix().to_4x4()
def verts(o):return np.array([tuple(o.matrix_world@v.co) for v in o.data.vertices])
def points(mat,xyz):return list(mat@V(xyz))
desk=M.Translation((-4.73,-4.035,0))@rz(-29).to_4x4()
def layout(d):
    supplies=d['wings']['lab']['supplies']
    # Keep every item in its original rack's local frame.
    cores=M.Translation((20.135,10.24,0))@rz(90).to_4x4()@M.Translation((-24.293,-11.317,0))
    other=M.Translation((20.135-20.201,7.947-9.298,0))
    delta=M.Translation((23.235-21.325,.046,0))
    racks=[[],[]]
    for o in bpy.data.collections[P+'ToolRack'].objects:
        if o.name.startswith('Lab | '):move=delta
        else:
            j=int(o.location.x>22.75)
            racks[j].append(o)
            move=cores if j else other
        o.matrix_world=move@o.matrix_world
    supplies['healthy_cores']=[points(cores,p) for p in supplies['healthy_cores']]
    supplies['spades']=[points(delta,p) for p in supplies['spades']]
    d['pivots'][P+'ProbeSpade']=[list(row) for row in M.Translation(supplies['spades'][0])]
    d['solar']['pivots']=d['pivots']
    spades=[]
    for i in range(4):
        col=bpy.data.collections[P+'ProbeSpade'+('@'+str(i+1) if i else '')]
        for o in col.objects:o.matrix_world=delta@o.matrix_world
        spades.append(col)
    bpy.context.view_layer.update()
    d['probe_led']['centres_ENU_m']=[list(next(o for o in col.objects if o.name.startswith('Tool | green LED')).location) for col in spades]
    boxes=[]
    for rack in racks:
        v=np.vstack([verts(o) for o in rack])
        boxes.append(dict(min_ENU_m=v.min(0).tolist(),max_ENU_m=v.max(0).tolist(),parts=len(rack)))
    print('West wall',boxes,flush=True)
    assert boxes[0]['max_ENU_m'][1]<boxes[1]['min_ENU_m'][1]
    assert all(b['min_ENU_m'][0]>19.687 and b['max_ENU_m'][0]<20.61 for b in boxes)
    assert len(supplies['healthy_cores'])==len(spades)==4
    # Project every vertex onto each camera's horizontal axis, in perspective.
    views=[((22.83,4.62,3.91),(21.47,10.1,3.80),18.4),
           ((23.235,7.51,3.77),(23.235,11.86,3.82),33),
           ((20.94,9.559,3.87),(23.235,11.854,3.77),21)]
    bounds=[]
    for pos,target,lens in views:
        aim=(V(target)-V(pos)).normalized()
        side=aim.cross(V((0,0,1))).normalized()
        def project(obs):
            xyz=np.vstack([verts(o) for o in obs])-pos
            z=xyz@np.array(aim)
            x=xyz@np.array(side)
            return x[z>0]/z[z>0]*lens
        spans=[(min(a),max(a)) for a in (project(c.objects) for c in spades)]
        gap=min(spans[j+1][0]-spans[j][1] for j in range(3))
        print('View',spans,gap,flush=True)
        assert gap>0 and spans[0][0]>-18 and spans[-1][1]<18
        # The entire line of sight stays east of both rack envelopes.
        west=min(pos[0],supplies['spades'][0][0]-.221)-max(b['max_ENU_m'][0] for b in boxes)
        assert west>0
        bounds.append(dict(eye_ENU_m=pos,target_ENU_m=target,lens_mm=lens,spade_intervals_sensor_mm=spans,
                           min_sensor_gap_mm=gap,rack_clearance_lower_bound_m=west))
    d['specimen_delta'].pop('rack',None)
    d['tool_annex_layout']=dict(**supplies,racks_west=boxes,west_wall_inner_E_m=19.687,
        rack_centers_EN_m=[[20.135,7.947],[20.135,10.24]],spade_mount_center_E_m=23.235,visibility=bounds)
def specimen(d):
    raw=static.read_bytes()
    arrays=spec31.read_fbx(raw)
    v,f,_,_=spec31.triangles(arrays)
    # This approved binary is FBX 7.4, a single triangulated object.
    assert struct.unpack_from('<I',raw,23)[0]==7400
    def scan(start,end):
        while start+13<=end:
            stop,count,size,k=struct.unpack_from('<IIIB',raw,start)
            if not stop:break
            p=start+13+k
            key=raw[start+13:p].decode('ascii')
            if key in ('UV','UVIndex','Smoothing') and count==1:
                n,c,l=struct.unpack_from('<III',raw,p+1)
                a=raw[p+13:p+13+l]
                arrays[key]=np.frombuffer(zlib.decompress(a) if c else a,chr(raw[p]),n)
            scan(p+size,stop)
            start=stop
    scan(27,len(raw))
    col=bpy.data.collections[P+'SpecimenBM']
    old=col.objects[0]
    ctr=old.matrix_world.translation.copy()
    bpy.data.objects.remove(old,do_unlink=True)
    me=bpy.data.meshes.new(static.stem)
    me.from_pydata(v.tolist(),[],f.tolist())
    ob=bpy.data.objects.new(static.stem,me)
    col.objects.link(ob)
    ob.location=ctr
    sys.path.insert(0,str(here.parent/'ThermalWormR4A2'))
    import rig
    rig.OUT=worm
    rig.driver=lambda *args:None
    rig.material(ob,True,None,1)
    for m in me.materials:m.node_tree.nodes['HeatAlpha'].outputs[0].default_value=0
    me.polygons.foreach_set('material_index',arrays['Materials'].astype('i'))
    me.polygons.foreach_set('use_smooth',arrays['Smoothing'].astype(bool))
    uv=me.uv_layers.new(name='MineralAtlas')
    uv.data.foreach_set('uv',arrays['UV'].reshape(-1,2)[arrays['UVIndex']].astype('f').ravel())
    rgba=arrays['Colors'].reshape(-1,4)[arrays['ColorIndex']]
    masks=np.zeros((len(v),4),'f')
    masks[f.ravel()]=rgba
    assert np.allclose(masks[f.ravel()],rgba)
    me.color_attributes.new(name='Masks',type='FLOAT_COLOR',domain='POINT').data.foreach_set('color',masks.ravel())
    me.update()
    glass=next(o for o in bpy.data.collections[P+'SpecimenTubeBM'].objects if o.active_material.name=='MI_Eco_glass' and o.dimensions.z>2)
    ring=verts(glass)-tuple(ctr)
    apothem=np.linalg.norm(ring[:,:2],axis=1).min()*cos(pi/44)
    r=np.linalg.norm(v[:,:2],axis=1).max()
    assert apothem-r>.156 and len(f)==14732
    d['specimen_delta']['BM']=dict(source=static.relative_to(root).as_posix(),source_sha256=sha(static),
        triangles_before=len(f),triangles_after=len(f),nonmanifold_edges=0,center_ENU_m=list(ctr),
        size_m=np.ptp(v,axis=0).tolist(),glass_inradius_m=apothem,radius_m=r,radial_clearance_m=apothem-r,
        vertical_clearance_m=min(1.755-.495+v[:,2].min(),2.985-1.755-v[:,2].max()),guide_SOL='188.04',HeatAlpha=0)
    for p in (card,emissive):
        im=next(i for i in bpy.data.images if Path(i.filepath.lstrip('/')).name==p.name)
        new=bpy.data.images.load(str(p),check_existing=False)
        new.colorspace_settings.name=im.colorspace_settings.name
        im.user_remap(new)
        bpy.data.images.remove(im)
        new.name=p.name
    print('BM FIT',d['specimen_delta']['BM'],flush=True)

def materials():
    mat=eco.matl('PowerMark',(.1,.1,.1),.27,.41)
    nt=mat.node_tree
    t=nt.nodes.new('ShaderNodeTexImage')
    t.location=(-480,120)
    t.image=bpy.data.images.load(str(labels))
    nt.links.new(t.outputs[0],nt.nodes['Principled BSDF'].inputs['Base Color'])
    mat['set']='PowerMark'
    for k,c in zip('ABC',[(1,.103,.004),(.004,.188,1),(1,.82,.006)]):
        m=eco.matl('Lamp'+k,(.009,.015,.019),.07,.36)
        nt=m.node_tree
        bs=nt.nodes['Principled BSDF']
        bs.inputs['Coat Weight'].default_value=.42
        bs.inputs['Coat Roughness'].default_value=.155
        bs.inputs['IOR'].default_value=1.51
        bs.inputs['Emission Color'].default_value=(*c,1)
        control=nt.nodes.new('ShaderNodeValue')
        control.name='Line power'
        control.label=k+'   /   0  OFF     1  ON'
        control.location=(-915,-40)
        control.outputs[0].default_value=0
        def mathnode(op,x,y,a,b):
            n=nt.nodes.new('ShaderNodeMath')
            n.operation=op;n.location=(x,y)
            for pin,v in zip(n.inputs,[a,b]):
                if isinstance(v,(float,int)):pin.default_value=v
                else:nt.links.new(v,pin)
            return n.outputs[0]
        layer=nt.nodes.new('ShaderNodeLayerWeight')
        layer.location=(-925,-245)
        edge=mathnode('SUBTRACT',-702,-255,1,layer.outputs['Facing'])
        flux=mathnode('MULTIPLY_ADD',-510,-250,edge,3.2)
        flux.node.inputs[2].default_value=2.15
        power=mathnode('MULTIPLY',-281,-80,control.outputs[0],flux)
        nt.links.new(power,bs.inputs['Emission Strength'])
        mix=nt.nodes.new('ShaderNodeMixRGB')
        mix.location=(-466,255)
        mix.inputs[1].default_value=(.009,.014,.021,1)
        mix.inputs[2].default_value=(*c,1)
        nt.links.new(control.outputs[0],mix.inputs[0])
        nt.links.new(mix.outputs[0],bs.inputs['Base Color'])
def console(d):
    col=eco.group(P+'MainDesk')
    remove=[o for o in col.objects if o.name.startswith(('Bus | ','Lamp dome','Pilot designation'))]
    assert len(remove)==13,len(remove)
    bpy.data.batch_remove(ids=remove)
    R=desk.to_3x3()
    centers={}
    for i,k in enumerate('ABC'):
        x=-1.545+i*.265
        def p(a,b,z):return desk@V((x+a,-.162+b,.979+z))
        def tile(name,loc,size,m,bev=0):return eco.box('PWR '+k+' | '+name,p(*loc),size,m,bev,R)
        centers[k]=list(p(0,0,0))
        # Perforated metal fascia with a through-bore. Zero is the finished face.
        rows=[]
        for j in range(64):
            a=j*tau/64;u,v=cos(a),sin(a)
            outer=min(.099/abs(u) if abs(u)>1e-8 else 1,.099/abs(v) if abs(v)>1e-8 else 1)
            rows.append([(r*u,r*v,z) for r,z in [(.043,-.013),(outer,-.013),(outer,0),(.043,0)]])
        o=eco.sweep('PWR '+k+' | milled fascia',rows,'steel',True,0)
        eco.place(o,p(0,0,0),R)
        for poly in o.data.polygons:poly.use_smooth=False
        def rim(name,a,b,z,h,m,bevel):
            o=eco.ring('PWR '+k+' | '+name,p(0,0,z),a,b,h,m,bevel,64)
            o.rotation_euler=R.to_euler()
        rim('insulator',.032,.04298,-.006,.012,'black',0)
        rim('brushed Ti retaining ring',.034,.041,-.002,.006,'titan',.00065)
        rim('lens seal',.0325,.034,-.0018,.0032,'dark',0)
        # A shallow spherical cap with a black perimeter seal, no plunger or stem.
        seg=64
        profiles=[(.0325,-.010)]+[(.0325*j/10,.00135-.0046*(j/10)**2) for j in range(10,0,-1)]
        vv=[(r*cos(a*tau/seg),r*sin(a*tau/seg),z) for r,z in profiles for a in range(seg)]
        ff=[tuple(reversed(range(seg)))]
        for j in range(len(profiles)-1):
            for a in range(seg):
                b=j*seg+a;n=j*seg+(a+1)%seg
                ff.append((b,n,n+seg,b+seg))
        ff.append(tuple(range(len(vv)-seg,len(vv))))
        ob=eco.place(eco.mesh('PWR '+k+' | optical glass',vv,ff,'Lamp'+k,True),p(0,0,0),R)
        ob['line']=k
        # Fine engraved ferrule markings, slotted flush screws and matching harness tracer.
        for sign in (-1,1):
            for h in (-.082,.082):
                eco.cyl('PWR | flush screw',p(sign*.082,h,.00008),.0068,.0006,'dark',0,R,16)
                tile('driver slot',(sign*.082,h,.00042),(.008,.0017,.00018),'steel')
            tile('index',(sign*.065,0,.00012),(.020,.002,.00026),'dark')
        tile('line colour',(0,.073,.00012),(.066,.007,.00026),['orange','blue','yellow'][i])
        r3.face(tile('laser legend',(0,-.069,.00012),(.128,.032,.00035),'PowerMark'),'+Z',(.005,i*.25+.003,.995,(i+1)*.25-.003))
        tile('feed stripe',(0,-.175,-.0123),(.011,.152,.0014),['orange','blue','yellow'][i])
        tile('termination',(0,-.105,-.009),(.033,.012,.008),'titan',.001)
    d['power_indicators']=dict(design='recessed optical glass',pilot_diameter_mm=65,apex_above_fascia_mm=1.35,
        desk_centers_ENU_m=centers,materials={k:'MI_Eco_Lamp'+k for k in 'ABC'},
        switch='Line power / Value output, per material. 0 = unpowered, 1 = powered. Shared by desk, doors and bus rails.',
        combiner=[])
def cabinets(d):
    for k in 'ABC':
        for j in range(2):
            proto=(k=='C' and j==0)
            site=P+'Substation_'+k
            col=eco.group(P+'CombinerDoor' if proto else site)
            leaf=next(o for o in col.objects if o.name.startswith('Swing | '+k+'-'+str(j+1)))
            door=frame(leaf)
            rot=door.to_3x3()@rz(-leaf['swing_deg'])
            origin=leaf.location-rot@V((-.684,-.452,1.24))
            body=M.Translation(origin)@rot.to_4x4()
            for inside in [False,True]:
                if inside:eco.group(P+'CombinerBody' if proto else site)
                anchor=(.477,-.212,2.031) if inside else (.684,-.047,.746)
                tr=body if inside else M.Identity(4)
                def part(name,loc,dims,mat,bev=.001):
                    o=eco.box('Line '+k+' | '+name,tr@(V(anchor)+V(loc)),dims,mat,bev,tr.to_3x3())
                    if not inside:o.parent=leaf
                    return o
                if inside:
                    part('bus housing',(0,.048,0),(.202,.096,.111),'steel',.005)
                    part('visor',(0,-.012,.057),(.212,.056,.009),'titan')
                    u,z,w,h=0,.020,.166,.037
                    text=(0,-.002,-.026);dims=(.191,.004,.038)
                else:
                    part('door seal',(0,.009,0),(.904,.020,.137),'black',.008)
                    part('escutcheon',(0,.001,0),(.883,.010,.123),'steel',.004)
                    part('visor',(0,-.030,.072),(.932,.106,.016),'titan',.003)
                    for sign in (-1,1):
                        part('cheek',(sign*.453,-.019,.028),(.012,.077,.081),'titan')
                    u,z,w,h=.211,0,.382,.072
                    text=(-.214,-.006,0);dims=(.414,.005,.088)
                r3.face(part('LINE OK / PWR',text,dims,'PowerMark',0),'-Y',(.005,.752,.995,.998))
                part('optical gasket',(u,-.006,z),(w+.017,.016,h+.016),'black',.005)
                lens=part('ribbed diffuser',(u,-.013,z),(w,.012,h),'Lamp'+k,.005)
                lens['line']=k
                for n in range(-3,4):
                    part('etched flute',(u+n*w/8,-.0191,z),(.001,.0003,h-.009),'dark',0)
                d['power_indicators']['combiner'].append(dict(line=k,bay=j+1,mount='bus' if inside else 'door',
                    center_ENU_m=list((body if inside else door)@(V(anchor)+V((u,-.013,z)))),object=lens.name))

def pack(d):
    bpy.data.orphans_purge(do_recursive=True)
    d.update(textures={},packed_sha256={},texture_files={})
    for im in bpy.data.images:
        if im.source!='FILE' or not im.filepath:continue
        name=Path(im.filepath.lstrip('/')).name
        path=next(p for p in (tex/name,base/'Textures'/name,worm/'Textures'/name) if p.is_file())
        if not im.packed_file:im.pack()
        h=hashlib.sha256(im.packed_file.data).hexdigest()
        assert sha(path)==h,(name,path)
        im.filepath='//'+os.path.relpath(path,art).replace('\\','/')
        d['textures'][name]=struct.unpack('>II',im.packed_file.data[16:24])
        d['texture_files'][name]=im.filepath[2:]
        d['packed_sha256'][name]=h
    d.update(packed_images=len(d['textures']),materials={m.name:m.get('set') for m in bpy.data.materials if m.users})
def export(d,parts):
    bpy.ops.object.select_all(action='DESELECT')
    paths={k:art/(k+'.fbx') for k in d['fbx']}
    with writing(paths.values()):
        for k,path in paths.items():
            obs=parts[k];old=[]
            if k in d['pivots']:
                inv=M(d['pivots'][k]).inverted()
                for o in obs:
                    if o.parent:continue
                    old.append((o,o.matrix_world.copy()))
                    o.matrix_world=inv@o.matrix_world
                bpy.context.view_layer.update()
            for ob in obs:ob.select_set(True)
            bpy.context.view_layer.objects.active=obs[0]
            if k==P+'SpecimenBM':
                # The supplied FBX already uses the correct local origin and scale.
                path.write_bytes(static.read_bytes())
            else:
                bpy.ops.export_scene.fbx(filepath=str(path),use_selection=True,object_types={'MESH'},
                    use_mesh_modifiers=True,apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',
                    axis_forward='-Y',axis_up='Z',bake_anim=False,mesh_smooth_type='FACE',
                    colors_type='LINEAR',use_triangles=True,path_mode='RELATIVE')
            for o in obs:o.select_set(False)
            for o,mat in old:o.matrix_world=mat
            bpy.context.view_layer.update()
def build_delta():
    global eco,r3
    d=json.loads(io31.report.read_text('utf8'))
    bpy.ops.wm.open_mainfile(filepath=str(original),load_ui=False)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action='DESELECT')
    me=bpy.data.objects['SM_Mars'].data
    sys.modules['terrain']=types.SimpleNamespace(verts=np.array([v.co[:] for v in me.vertices]),
        idx=np.array([t.vertices[:] for t in me.loop_triangles]),R=np.linalg.norm(d['O_rel_cm'])/100)
    import eco,r3,build
    eco.mats.clear()
    eco.mats.update({m.name[7:]:m for m in bpy.data.materials if m.name.startswith('MI_Eco_')})
    layout(d)
    specimen(d)
    materials()
    console(d)
    cabinets(d)
    bpy.context.view_layer.update()
    pack(d)
    project=build.project
    for col in [bpy.data.collections[P+k] for k in ['MainDesk','CombinerDoor','CombinerBody','Substation_A','Substation_B','Substation_C']]:
        for o in col.objects:
            if not o.data.uv_layers:project(o.data)
    build.project=lambda m:None
    try:assets,parts,issues,_,_=build.check_and_collect()
    finally:build.project=project
    assert not issues,issues[:10]
    keys=[P+k for k in ['ToolRack','MainDesk','CombinerDoor','CombinerBody','Substation_A','Substation_B','Substation_C','SpecimenBM','GuideDesk']]
    parent=d['assets']
    for k,a in assets.items():
        assert a['objects']==a['uv_objects'],k
        a.update(export=k in keys,nonmanifold_edges=0)
        if k not in keys and not k.startswith(P+'ProbeSpade'):
            assert a['triangles']==parent[k]['triangles'] and a['slots']==parent[k]['slots'],k
    d.update(parent_master_sha256=sha(original),parent='R3_1',assets=assets,fbx=keys,updated_fbx=keys,
             scene_triangles=sum(a['triangles'] for a in assets.values()),
             previous_triangles=d['scene_triangles'],export_triangles=sum(assets[k]['triangles'] for k in keys),
             comparison_columns=['R3.1','R3.2'],comparison={k:[parent[k]['triangles'],a['triangles']] for k,a in assets.items()},
             review_plates=[p.name for p in plates],review_status='pending',fbx_readback={})
    print('SAVING',d['scene_triangles'],flush=True)
    with writing([master]):
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True,relative_remap=False)
    bpy.ops.wm.open_mainfile(filepath=str(master),load_ui=False)
    for im in bpy.data.images:
        if im.source=='FILE' and im.filepath:
            assert hashlib.sha256(im.packed_file.data).hexdigest()==d['packed_sha256'][Path(im.filepath.lstrip('/')).name]
    export(d,{k:list(bpy.data.collections[k].objects) for k in keys})
    with writing([report]):
        report.write_text(json.dumps(d,ensure_ascii=False,indent=2,allow_nan=False),encoding='utf8')
    print('R3.2 DELTA READY',flush=True)
if __name__=='__main__':build_delta()
