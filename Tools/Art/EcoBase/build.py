"""blender -b --factory-startup --python-exit-code 1 -P Tools/Art/EcoBase/build.py"""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from eco import *
from io_r2 import *
import random,collections

def surface():
    group('Survey | SM_Mars')
    me=bpy.data.meshes.new('SM_Mars | MeshDescription')
    me.from_pydata(t.verts.tolist(),[],t.idx.tolist())
    attach('SM_Mars',me,'mars')
    # Scattered surface detail is render dressing. The measured planetary mesh stays intact.
    rng=random.Random(8923)
    for i in range(3):
        matl('basalt'+str(i),[(.23,.079,.036),(.134,.049,.023),(.34,.126,.058)][i],0,.86)
        verts=[];faces=[]
        for j in range(430):
            a=rng.random()*tau;d=rng.uniform(14,118)
            x,y=d*cos(a),d*sin(a)
            if (-41<x<41 and 2<y<25) or (abs(x)<5 and -27<y<0):continue
            for k in range(5):
                X=x+rng.gauss(0,.66);Y=y+rng.gauss(0,.39);z=ground(X,Y)
                if z is None:continue
                r=(.065+.92*rng.random()**3)/(1+k)
                if d<56:r*=.45
                h=r*rng.uniform(.46,1.11)
                b=len(verts);angle=rng.random()*tau
                for zz,rr in [(-h,.72),(0,1),(h*.75,.67)]:
                    for l in range(6):
                        az=angle+l*tau/6+(.25 if zz>0 else 0)
                        rr1=rr*r*rng.uniform(.8,1.16)
                        verts.append((X+cos(az)*rr1+zz*.19,Y+sin(az)*rr1*.75,z+zz*rng.uniform(.71,1.28)))
                for l in range(12):faces.append((b+l,b+l-l%6+(l+1)%6,b+l-l%6+(l+1)%6+6,b+l+6))
                faces.extend([tuple(range(b+5,b-1,-1)),tuple(range(b+12,b+18))])
        me=bpy.data.meshes.new('Clasts');me.from_pydata(verts,[],faces);attach('Clasts',me,'basalt'+str(i))
def datums(data):
    coll=group('Survey | ENU registration')
    def marker(name,p,dimensions=None,basis=None):
        ob=bpy.data.objects.new(name,None)
        coll.objects.link(ob);ob.location=p
        ob.empty_display_type='CUBE' if dimensions else 'ARROWS'
        ob.empty_display_size=1
        if dimensions:ob.scale=tuple(d/2 for d in dimensions)
        if basis is not None:ob.rotation_euler=basis.to_euler()
        ob.hide_render=True
        return ob
    marker('O | MC_CSL_SurfaceCollar',(0,0,0))
    if 'hub' in data:
        lift=data['hub']['lift']
        for floor,z in [('M3',0.),('B0',-lift['travel_m'])]:
            marker('Station | '+floor,(0,0,z))
            marker('Threshold | '+floor,(0,-2.60,z+1.525),[1.56,.96,3.05])
            marker('Call | '+floor,lift['call_M3' if floor=='M3' else 'call_B0_existing'])
            marker('Cabin extent | '+floor,(0,0,z+1.90),[3.42,4.18,3.8])
        data['hub']['arcade_plan_lengths_m']={'west_chord':7.49943,'east_chord':7.49964,'west_centerline':18.016+7.46-12*(cos(pi/8)+sin(pi/8))+2.36*(pi/2-2)}
    if 'solar' in data:
        from solar import basis
        site=data['solar']['landing'];center=site['MC_Station_Landing']
        B=basis(Vector(center))
        marker('MC_Station_Landing',center,site['size'],B)
        marker('Mars_LandingAnchor',site['Mars_LandingAnchor'],basis=B)
        for i,pt in enumerate(site['approach']):marker('Approach | %02d'%i,pt,basis=B)
        for bank in 'ABC':
            a=data['solar'][bank]
            marker('Array | '+bank,a['center_ENU'],basis=basis(Vector(a['center_ENU'])))
            marker('Repair | '+bank,a['cable']['break_ENU'])
    coll.hide_viewport=True

def lighting():
    s=bpy.context.scene
    s.render.engine='CYCLES';s.cycles.max_bounces=6;s.cycles.transparent_max_bounces=24
    s.cycles.samples=24;s.cycles.use_denoising=True
    s.view_settings.view_transform='AgX';s.view_settings.look='AgX - Medium High Contrast'
    s.view_settings.exposure=-.47
    s.render.resolution_x=1920;s.render.resolution_y=1080
    s.render.resolution_percentage=100
    w=s.world=bpy.data.worlds.new('Dust | sol 47')
    w.use_nodes=True;nt=w.node_tree
    bg=nt.nodes.get('Background');bg.inputs[1].default_value=.60
    coords=nt.nodes.new('ShaderNodeTexCoord');sep=nt.nodes.new('ShaderNodeSeparateXYZ')
    nt.links.new(coords.outputs['Normal'],sep.inputs[0])
    m=nt.nodes.new('ShaderNodeMapRange');m.inputs[1].default_value=-.65;m.inputs[2].default_value=.45
    nt.links.new(sep.outputs[2],m.inputs[0])
    ramp=nt.nodes.new('ShaderNodeValToRGB');cr=ramp.color_ramp
    cr.elements[0].color=(.53,.69,.95,1);cr.elements[1].color=(1.08,.623,.354,1)
    cr.elements.new(.61).color=(1.88,1.27,.79,1)
    nt.links.new(m.outputs[0],ramp.inputs[0]);nt.links.new(ramp.outputs[0],bg.inputs[0])
    coll=group('Sol 47 | photography')
    def lamp(name,pt,aim,energy,col,size,typ='AREA'):
        data=bpy.data.lights.new(name,typ);data.energy=energy;data.color=col
        if typ=='SUN':data.angle=size
        else:data.shape='DISK';data.size=size
        o=bpy.data.objects.new(name,data);coll.objects.link(o);o.location=pt
        o.rotation_euler=(Vector(aim)-Vector(pt)).to_track_quat('-Z','Y').to_euler()
    lamp('Sun',(48,-21,42),(0,0,0),7.5,(1,.881,.745),.043,'SUN')
    lamp('Hub key',(-3.8,-4,8.6),(0,-2,0),910,(.76,.89,1),5.4)
    lamp('Hub bounce',(4,1,7),(0,0,2),630,(1,.89,.7),4.8)
    lamp('Cabin',(0,0,3.61),(0,0,0),175,(.86,.93,1),3.45)
    lamp('Portal',(0,-6,3.2),(0,-1,1.5),190,(.64,.84,1),3)
    cam=bpy.data.objects.new('Survey camera',bpy.data.cameras.new('M3'));coll.objects.link(cam);s.camera=cam
    cam.location=(-38,-115,68)
    cam.rotation_euler=(Vector((0,13,0))-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.lens=33
    for a in bpy.context.screen.areas:
        if a.type=='VIEW_3D':
            v=a.spaces.active;v.clip_end=1400;v.region_3d.view_distance=65;v.region_3d.view_location=(0,5,2)
            v.shading.color_type='MATERIAL';v.overlay.show_overlays=False

def project(me):
    # Metric box projection, 1 repeat/metre. Preserve scale on bevels and oblique panels.
    layer=me.uv_layers.active or me.uv_layers.new(name='UV0')
    co=np.empty(len(me.vertices)*3,np.float32);me.vertices.foreach_get('co',co)
    normals=np.empty(len(me.polygons)*3,np.float32);me.polygons.foreach_get('normal',normals)
    n=normals.reshape(-1,3)
    count=np.empty(len(n),np.int32);me.polygons.foreach_get('loop_total',count)
    vi=np.empty(len(me.loops),np.int32);me.loops.foreach_get('vertex_index',vi)
    xyz=co.reshape(-1,3)[vi]
    axis=np.abs(n).argmax(1);i=np.repeat(axis,count)
    sign=np.repeat(np.sign(n[np.arange(len(axis)),axis]),count)
    uv=xyz[np.arange(len(i))[:,None],(i[:,None]+[1,2])%3]
    uv[:,0]*=sign
    layer.data.foreach_set('uv',uv.astype(np.float32).ravel())
def check_and_collect():
    issues=[];assets={};parts={};pieces={};cab=[];fixed=[];rail=[]
    scene=bpy.context.scene
    bpy.context.view_layer.update()
    for ob in scene.objects:
        if ob.type=='MESH' and not ob.users_collection[0].name.startswith('Survey'):project(ob.data)
    dg=bpy.context.evaluated_depsgraph_get()
    for col in bpy.data.collections:
        if not col.name.startswith('SM_Eco_'):continue
        counts=collections.Counter()
        lo=np.full(3,np.inf);hi=-lo;slots=set();segments=set()
        for ob in col.objects:
            if ob.type not in ('MESH','FONT','CURVE'):continue
            ev=ob.evaluated_get(dg);me=ev.to_mesh()
            if not me.vertices:ev.to_mesh_clear();continue
            co=np.empty(len(me.vertices)*3,np.float32);me.vertices.foreach_get('co',co)
            M=np.array(ob.matrix_world)
            xyz=co.reshape(-1,3)@M[:3,:3].T+M[:3,3]
            lo=np.minimum(lo,xyz.min(0));hi=np.maximum(hi,xyz.max(0))
            counts.update(objects=1,vertices=len(me.vertices),faces=len(me.polygons),triangles=len(me.loop_triangles),uv_objects=int(bool(me.uv_layers)))
            slots.update(m.name for m in me.materials if m)
            if 'segments' in ob:segments.add(ob['segments'])
            pieces[ob.name]=dict(asset=col.name,dimensions_m=np.ptp(xyz,axis=0).round(5).tolist(),vertices=len(me.vertices),faces=len(me.polygons),uv=len(me.uv_layers),materials=[m.name for m in me.materials if m],segments=ob.get('segments',0))
            if 'LiftCab_' in col.name:cab.append(xyz)
            if ob.name.startswith('CabRail'):rail.append(xyz)
            if 'LiftShaft_Ext' in col.name:fixed.append(xyz)
            if ob.type=='MESH':
                bm=bmesh.new();bm.from_mesh(me)
                bad=sum(not e.is_manifold for e in bm.edges)
                deg=sum(f.calc_area()<1e-11 for f in bm.faces)
                orientation=sum(not e.is_contiguous for e in bm.edges)
                if bad or deg or orientation or bm.calc_volume(signed=True)<=0:issues.append((ob.name,bad,deg,orientation))
                bm.free()
            ev.to_mesh_clear()
        if counts:
            assets[col.name]=dict(**counts,dimensions_m=(hi-lo).round(5).tolist(),min_ENU=lo.round(5).tolist(),max_ENU=hi.round(5).tolist(),slots=sorted(slots),segments=sorted(segments))
            parts[col.name]=list(col.objects)
    print('TOPOLOGY',len(issues),issues[:32],flush=True)
    moving=np.vstack(cab);fix=np.vstack(fixed);rail=np.vstack(rail)
    # A conservative cylindrical bound for every car position. Portal and sill
    # use the tighter southern support plane instead of the bounding cylinder.
    radius=float(np.linalg.norm(moving[:,:2],axis=1).max())
    fix=fix[fix[:,2]<moving[:,2].max()]
    fixed_r=np.linalg.norm(fix[:,:2],axis=1)
    gap=np.maximum(fixed_r-radius,moving[:,1].min()-fix[:,1])
    clearance=np.maximum(np.abs(rail[:,:2])-[1.71,2.09],0)
    checks=dict(car_bounds_ENU_m=np.ptp(moving,axis=0).round(6).tolist(),max_radius_m=radius,travel_interval_m=[-41.2,0],
        upper_fixed_vertex_margin_m=float(gap.min()),rail_to_extent_m=float(np.linalg.norm(clearance,axis=1).min()),
        legacy_guard_nominal_margin_m=3.07-radius,scope='Evaluated vertices, axis sweep against M3 fixed shaft. Underground uses R1 nominal guard only.')
    print('SWEEP',checks,flush=True)
    return assets,parts,issues,pieces,checks

def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    palette()
    data=dict(blender=bpy.app.version_string,source_sha256=t.digest,units='metres ENU / FBX centimetres',O_rel_cm=t.O.tolist(),frame_ENU=[a.tolist() for a in (t.E,t.N,t.U)],mesh=[len(t.verts),len(t.idx)],samples={str(p):radial(*p) for p in [(0,0),(0,-20),(-35.355,35.355),(26.202,56.191),(43.503,-20.286)]})
    for name in ['hub','wings','solar']:
        if '--partial' in sys.argv and not (Path(__file__).parent/(name+'.py')).exists():continue
        print('ASSEMBLE',name,flush=True)
        data[name]=__import__(name).build()
    surface();lighting();datums(data)
    bpy.ops.object.select_all(action='DESELECT')
    fonts=[o for o in bpy.context.scene.objects if o.type=='FONT']
    if fonts:
        for o in fonts:o.select_set(True)
        bpy.context.view_layer.objects.active=fonts[0]
        bpy.ops.object.convert(target='MESH')
        for o in fonts:
            bm=bmesh.new();bm.from_mesh(o.data)
            bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00001)
            bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
            bm.to_mesh(o.data);bm.free()
    bpy.ops.object.select_all(action='DESELECT')
    data['assets'],parts,data['edge_area_checks'],data['pieces'],data['sweep']=check_and_collect()
    payload=json.dumps(data,ensure_ascii=False,indent=2,default=lambda x:x.item() if isinstance(x,np.generic) else list(x),allow_nan=False)
    print('ASSETS',list(parts),flush=True)
    if '--check' in sys.argv:return
    with writing([master,report]):
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True)
        report.write_text(payload,encoding='utf8')
    if '--preview' in sys.argv:return
    paths={k:art/(k+'.fbx') for k in parts if '--lift' not in sys.argv or 'Lift' in k}
    with writing(paths.values()):
        for k,obs in parts.items():
            if k not in paths:continue
            for ob in obs:ob.select_set(True)
            bpy.context.view_layer.objects.active=obs[0]
            bpy.ops.export_scene.fbx(filepath=str(paths[k]),use_selection=True,object_types={'MESH'},use_mesh_modifiers=True,apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',axis_forward='-Y',axis_up='Z',bake_anim=False,mesh_smooth_type='FACE',use_triangles=True)
            for ob in obs:ob.select_set(False)
    print('COMPLETE',len(paths))
if __name__=='__main__':main()
