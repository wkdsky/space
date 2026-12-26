"""Blender background from the repository root, -- preview omits FBX."""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from eco import *
from io21 import *
from build import surface,check_and_collect
import studio21
Z=0.0

def register(data):
    c=group('Survey | ENU registration')
    def mark(name,p,d=None,rotation=None):
        o=bpy.data.objects.new(name,None);c.objects.link(o);o.location=p
        o.empty_display_type='CUBE' if d else 'ARROWS'
        if d:o.scale=tuple(x/2 for x in d)
        if rotation:o.rotation_euler=rotation.to_euler()
    mark('O | MC_CSL_SurfaceCollar',(0,0,0))
    lift=data['hub']['lift']
    for name,z in [('M3',Z),('B0',-41.2)]:
        mark('Station | '+name,(0,0,z))
        mark('Threshold | '+name,(0,-2.60,z+1.525),[1.56,.96,3.05])
        mark('Call | '+name,Vector(lift['call_M3' if name=='M3' else 'call_B0_existing'])+Vector((0,0,Z)))
    from solar21 import basis
    site=data['solar']['landing'];center=site['MC_Station_Landing']
    B=basis(Vector(center))
    mark('MC_Station_Landing',center,site['size'],B)
    mark('Mars_LandingAnchor',site['Mars_LandingAnchor'],rotation=B)
    for i,pt in enumerate(site['approach']):mark('Approach | %02d'%i,pt,rotation=B)
    for k in 'ABC':
        a=data['solar'][k]
        mark('Array | '+k,a['center_ENU'],rotation=basis(Vector(a['center_ENU'])))
        mark('Repair | '+k,a['cable']['break_ENU'])
    c.hide_viewport=True

def verify(data,parts):
    dg=bpy.context.evaluated_depsgraph_get()
    # Each evaluated mesh against closed access volumes, including the door throats.
    boxes=[]
    for sign in [-1,1]:
        for i in range(15):
            u=12+i*.5
            boxes.append(('gallery'+str(sign)+'/'+str(i),np.array(((u+.25)*sign,0,1.16+1.3*(u-11.5)/7.5)),np.array((.25,1.39,1.12))))
        for i in range(5 if sign<0 else 10):
            u=19.5+i*.5
            boxes.append(('arrival'+str(sign)+'/'+str(i),np.array(((u+.25)*sign,0,1.16+1.30+(u+.5-19.74)*.175)),np.array((.25,1.39,1.12))))
    for sign in [-1,1]:
        boxes.append(('aisle'+str(sign),np.array((-26.5+sign*5.9,-12.55,1.69+1.16)),np.array((1.025,6.28,1.12))))
    data['clearance_boxes']=[(k,c.tolist(),r.tolist()) for k,c,r in boxes]
    hits={}
    for name,objects in parts.items():
        a=data['assets'][name]
        local=[(k,c,r) for k,c,r in boxes if np.all(a['max_ENU']>c-r) and np.all(a['min_ENU']<c+r)]
        bad=[entry for entry in data['edge_area_checks'] if data['pieces'][entry[0]]['asset']==name]
        a.update(nonmanifold=sum(row[1] for row in bad),access_hits=[],invalid=bad)
        if not local:continue
        for obj in objects:
            ev=obj.evaluated_get(dg)
            bb=np.array([tuple(ev.matrix_world@Vector(v)) for v in ev.bound_box])
            bblo=bb.min(0);bbhi=bb.max(0)
            for k,c,r in local:
                if (bbhi<c-r).any() or (bblo>c+r).any():continue
                me=ev.to_mesh()
                xyz=np.array([tuple(ev.matrix_world@v.co) for v in me.vertices])-c
                # Triangle-box separating axes, including fully contained triangles.
                tri=xyz[np.array([f.vertices[:] for f in me.loop_triangles])]
                tri=tri[((tri.max(1)>=-r)&(tri.min(1)<=r)).all(1)]
                if len(tri):
                    edges=tri-np.roll(tri,1,axis=1)
                    axes=[np.cross(edges[:,0],edges[:,1])]+[np.cross(e,axis) for e in edges.transpose(1,0,2) for axis in np.eye(3)]
                    ok=np.ones(len(tri),bool)
                    for axis in axes:
                        pr=(tri*axis[:,None]).sum(2);lim=abs(axis)@r
                        ok&=(pr.min(1)<=lim)&(pr.max(1)>=-lim)
                    if ok.any():
                        a['access_hits'].append([k,obj.name])
                        hits.setdefault(name,[]).append([k,obj.name])
                ev.to_mesh_clear()
    print('ACCESS',hits,flush=True)
    data['access_hits']=hits

def export(data,parts):
    pivots=data['solar'].get('pivots',{})
    paths={k:art/(k+'.fbx') for k in parts}
    with writing(paths.values()):
        for k,obs in parts.items():
            old=[]
            if k in pivots:
                inv=Matrix(pivots[k]).inverted()
                for ob in obs:
                    if ob.parent:continue
                    old.append((ob,ob.matrix_world.copy()))
                    ob.matrix_world=inv@ob.matrix_world
                bpy.context.view_layer.update()
            for ob in obs:ob.select_set(True)
            bpy.context.view_layer.objects.active=obs[0]
            bpy.ops.export_scene.fbx(filepath=str(paths[k]),use_selection=True,object_types={'MESH'},use_mesh_modifiers=True,apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',axis_forward='-Y',axis_up='Z',bake_anim=False,mesh_smooth_type='FACE',use_triangles=True)
            for ob in obs:ob.select_set(False)
            for ob,M in old:ob.matrix_world=M
            if old:bpy.context.view_layer.update()
    print('COMPLETE',len(paths))

def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    palette();studio21.glass()
    data=dict(blender=bpy.app.version_string,source_sha256=t.digest,units='metres ENU / FBX centimetres',O_rel_cm=t.O.tolist(),frame_ENU=[a.tolist() for a in (t.E,t.N,t.U)],mesh=[len(t.verts),len(t.idx)],deck_z=Z)
    for name in ['hub','wings','solar']:
        print('ASSEMBLE',name,flush=True)
        data[name]=__import__(name+'21').build()
        if name=='hub':
            for ob in bpy.context.scene.objects:
                if not ob.parent:ob.location.z+=Z
    import landing21
    data['solar']['landing']=landing21.landing(data['solar'])
    surface();studio21.lighting();register(data)
    import grade21
    data['terrain']=grade21.overlay()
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
    data['sweep']['travel_interval_m']=[-41.2,Z]
    verify(data,parts)
    from checks21 import tests
    data["interfaces"]=tests(data)
    payload=json.dumps(data,ensure_ascii=False,indent=2,default=lambda x:x.item() if isinstance(x,np.generic) else list(x),allow_nan=False)
    if 'check' in sys.argv:return
    with writing([master,report]):
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True)
        report.write_text(payload,encoding='utf8')
    if 'preview' not in sys.argv:
        selected={k:obs for k,obs in parts.items() if k in sys.argv}
        export(data,selected or parts)
if __name__=='__main__':main()
