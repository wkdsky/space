import sys,struct,json
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from eco import *
import eco,r3,grade3,build,studio21,build21
from io3 import *
import solar21,solar3,wings21,hub21

def reduce():
    # Preserve curve continuity. Use the normal map on small extrusions.
    ring0=eco.ring
    def ring3(name,center,ri,ro,h,mat,bev=.01,seg=96,start=0,end=tau):
        cap=112 if ro>=5 else 80 if ro>=2 else 48 if ro>.4 else 24 if ro>.08 else 14
        n=min(seg,max(10,round(cap*abs(end-start)/tau)))
        return ring0(name,center,ri,ro,h,mat,0,n,start,end)
    for mod in [hub21,wings21,solar21,solar3]:mod.ring=ring3
    rod0=eco.rod
    def rod3(name,a,b,r,mat,seg=48):return rod0(name,a,b,r,mat,min(seg,20 if r>.065 else 12 if r>.026 else 8))
    for mod in [hub21,wings21,solar21,solar3]:mod.rod=rod3
    pipe0=eco.pipe
    def pipe3(name,points,r,mat,closed=False,seg=16):return pipe0(name,points,r,mat,closed,min(seg,14 if r>.05 else 8))
    solar21.pipe=pipe3
    sweep0=eco.sweep
    def sweep3(name,rows,mat,closed,bev):
        if name.startswith('Shallow drift'):
            rows=[[pt for j,pt in enumerate(row) if j%2==0 and j<=36 or j in (37,73)] for row in rows[::2]+([rows[-1]] if len(rows)%2==0 else [])]
        return sweep0(name,rows,mat,closed,bev)
    solar21.sweep=sweep3
def clean():
    for o in bpy.context.scene.objects:
        if o.type=='FONT':o.data.resolution_u=2
        if o.type!='MESH':continue
        grp=o.users_collection[0].name
        for b in list(o.modifiers):
            if b.type!='BEVEL':continue
            if grp[7:].startswith(('WiringCloth','Core','ProbeSpade','Pod0','LabChair','Lounge','HabKiosk','OfficeDesk','GloveBox','Microscope','SpecimenTube','DrillSamples','HabDeck','HabShell','LabDeck','LabShell','HabPortal','LabPortal','Island','GalleyWall')) and len(o.data.vertices)<74:
                b.segments=3 if b.width>=.04 else 2 if b.width>=.011 else 1
                continue
            if b.width<.0055 or len(o.data.vertices)>80 or grp.startswith(('SM_Eco_PV','SM_Eco_PitExtension','SM_Eco_Substation')) and b.width<.026:
                o.modifiers.remove(b);continue
            b.segments=2 if b.width>=.044 else 1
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
    for o in bpy.context.scene.objects:
        if o.type=='MESH':r3.project(o.data)
def run():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    r3.palette3();studio21.glass();reduce()
    data=dict(blender=bpy.app.version_string,source_sha256=t.digest,units='metres ENU / FBX centimetres',O_rel_cm=t.O.tolist(),frame_ENU=[a.tolist() for a in (t.E,t.N,t.U)],mesh=[len(t.verts),len(t.idx)])
    original=eco.tree
    data['terrain']=grade3.grade();print('GRADE',data['terrain'],flush=True)
    mods=[]
    if 'base' not in sys.argv:
        import lab3,hab3,hub3
        mods=[hub3,hab3,lab3]
        lab3.install();solar3.core=solar21.core
    data['hub']=hub21.build()
    data['wings']=wings21.build()
    data['solar']=solar3.build()
    for k in 'ABC':
        bank=data['solar'][k];bank['cable']['cross_section']=14
        bank['minimum_to_grade_boundary']=min(float(grade3.distance(*v['toe'][:2])) for v in bank['panels'])
        bank['max_survey_delta_at_feet_m']=max(abs(original.ray_cast((x,y,30),(0,0,-1),170)[0].z-ground(x,y)) for x,y,z in [v['toe'] for v in bank['panels']])
        bank['min_clearance_m']=min(p['min_ground_gap'] for p in bank['panels'])
        bank['clamp_radial_clearance_mm']=.6
        bank['combiner_hinge_travel_deg']=55
        bank['fault']='RCD trip' if k=='C' else 'burnt cartridge'
        print(k,bank['center_ENU'],bank['cable']['length_m'],bank['minimum_to_grade_boundary'],flush=True)
    for mod in mods:
        print('ASSEMBLE',mod.__name__,flush=True)
        data[mod.__name__]=mod.build()
    build.surface()
    r3.finish()
    studio21.lighting()
    sun=bpy.data.objects['Sun'];sun.location=(11,-46,83);sun.rotation_euler=(-sun.location).to_track_quat('-Z','Y').to_euler()
    data['sun_vector']=tuple(sun.location.normalized())
    for k in 'ABC':
        bank=data['solar'][k]
        bank['solar_error_deg']=degrees(Vector(bank['normal_ENU']).angle(sun.location))
    scene=bpy.context.scene
    scene.camera.location=(22,-124,89)
    scene.camera.rotation_euler=(Vector((-4,5,0))-scene.camera.location).to_track_quat('-Z','Y').to_euler()
    scene.render.resolution_x=3200;scene.render.resolution_y=1860
    clean()
    build.project=lambda me:None
    assets,parts,issues,pieces,sweep=build.check_and_collect()
    old=json.loads((art.parent/'R2_1/R2_1_Build_Report.json').read_text(encoding='utf8'))['assets']
    data['scene_triangles']=sum(a['triangles'] for a in assets.values())
    parts={k:v for k,v in parts.items() if '@' not in k}
    data.update(assets=assets,topology_issues=issues,sweep=sweep,nonmanifold_edges=sum(row[1] for row in issues),fbx=list(parts))
    data['comparison']={k:[old.get(k,{}).get('triangles',0),assets.get(k,{}).get('triangles',0)] for k in sorted(old.keys()|assets.keys())}
    data['export_triangles']=sum(assets[k]['triangles'] for k in parts)
    data['previous_triangles']=sum(v['triangles'] for v in old.values())
    print('TRIS',data['scene_triangles'],data['export_triangles'],sorted([(v['triangles'],k) for k,v in assets.items()],reverse=True)[:20],flush=True)
    if 'base' in sys.argv:return
    for k,v in assets.items():
        v['nonmanifold_edges']=sum(row[1] for row in issues if pieces[row[0]]['asset']==k)
        v['export']=k in parts
    data['solar']['pivots'].update(r3.pivots)
    data['textures']={}
    for p in sorted(tex.glob('*.png')):
        with p.open('rb') as f:dim=struct.unpack('>II',f.read(24)[16:])
        data['textures'][p.name]=list(dim)
    data['materials']={m.name:m.get('set') for m in bpy.data.materials if m.users}
    for img in bpy.data.images:
        if img.source=='FILE':
            img.pack()
            img.filepath='//Textures/'+Path(img.filepath).name
    data['packed_images']=sum(bool(im.packed_file) for im in bpy.data.images)
    print('PACKED',data['packed_images'],len(data['textures']),flush=True)
    payload=json.dumps(data,ensure_ascii=False,indent=2,default=lambda x:x.item() if isinstance(x,np.generic) else list(x),allow_nan=False)
    with writing([master,report]):
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True)
        report.write_text(payload,encoding='utf8')
    if 'preview' not in sys.argv:export(data,parts)
def export(data,parts):
    build21.art=art;build21.writing=writing
    build21.export(data,parts)
if __name__=='__main__':
    if 'export' in sys.argv:
        bpy.ops.wm.open_mainfile(filepath=str(master))
        data=json.loads(report.read_text(encoding='utf8'))
        parts={k:list(bpy.data.collections[k].objects) for k in data['fbx']}
        export(data,{k:v for k,v in parts.items() if k in sys.argv} or parts)
    else:run()
