"""Blender background, patch only selected collections on a read-only R3 master."""
import sys,types,struct,hashlib,json,subprocess
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io31 import *
import bpy,numpy as np
from mathutils import Vector,Matrix
from math import pi
P='SM_Eco_'
data=json.loads((base/'R3_Build_Report.json').read_text('utf8'))
original=base/'EcoBase_R3_Master.blend'
resume='repack' in sys.argv
if resume:data=json.loads(report.read_text('utf8'))
bpy.ops.wm.open_mainfile(filepath=str(master if resume else original))
bpy.context.preferences.filepaths.save_version=0
# Reuse the approved offline survey. No uasset or gameplay dependency.
me=bpy.data.objects['SM_Mars'].data
sys.modules['terrain']=types.SimpleNamespace(verts=np.array([v.co[:] for v in me.vertices]),
    idx=np.array([t.vertices[:] for t in me.loop_triangles]),R=np.linalg.norm(data['O_rel_cm'])/100)
import eco,r3,build,build3,hub3,hab3,lab3,solar3,hab31,finish31,spec31
from eco import mats,group,rod,box
mats.update({m.name[7:]:m for m in bpy.data.materials if m.name.startswith('MI_Eco_')})
scope=('Pod','SnappedBolt','EmployeeID','ToolRack','ProbeSpade','Specimen','CoreBurnt','CoreModule','Cartridges_','Substation_','Combiner','EDS')
def refit():
    bpy.ops.object.select_all(action='DESELECT')
    victims=[ob for c in bpy.data.collections if c.name.startswith(P) and c.name[7:].startswith(scope) for ob in c.objects]
    bpy.data.batch_remove(ids=victims)
    build3.reduce()
    lab3.install()
    finish31.install()
    hab31.install()
    spec31.install()
    hub3.badge()
    for i in range(1,9):hab3.pod(i)
    data['hub3']['card_center']=hab31.stats['employee_id_ENU_m']
    data['employee_id_ENU_m']=data['hub3']['card_center']
    data['habitat_delta']=hab31.stats
    data['wings']['lab']['supplies']=lab3.stores()
    for k in 'ABC':solar3.combiner(k,Vector(data['solar'][k]['cabinet']))
    data['solar']['cameras'].update(solar3.cameras)
    lab3.specimen_wall()
    data['specimen_delta']=spec31.stats
    data['pivots'].update(solar3.pivots)
    data['pivots'].update(r3.pivots)
    data['solar']['pivots']=data['pivots']
    bpy.context.view_layer.update()
    print('HAB',hab31.stats,'LAB',spec31.stats,flush=True)
def cards():
    outlines={}
    for code in lab3.keys:
        outlines[code]=[]
        for ob in bpy.data.collections[P+'Specimen'+code].objects:
            pts=[tuple(ob.matrix_world@v.co) for v in ob.data.vertices]
            outlines[code].extend([[pts[i] for i in t.vertices] for t in ob.data.loop_triangles])
    subprocess.run(['python','-B',str(Path(__file__).with_name('maps31.py')),'atlas'],
                   input=json.dumps(outlines).encode(),check=True)
    r3.skin('LabGuideBM',emit=1.64)
    # Three casings. Split the centre scan into two continuous, independently addressed panels.
    for ob in bpy.data.collections[P+'GuideDesk'].objects:
        if not ob.name.startswith('Lab | atlas scan'):continue
        m=ob.data
        key=m.materials[0]['set']
        if key=='LabGuideB3':m.materials[0]=mats['LabGuideB1']
        elif key=='LabGuideB1':m.materials[0]=mats['LabGuideBM']
        else:
            slot=len(m.materials)
            m.materials.append(mats['LabGuideB3'])
            uv=m.uv_layers.active.data
            for f in m.polygons:
                side=int(sum(uv[l].uv.x for l in f.loop_indices)/len(f.loop_indices)>.5)
                f.material_index=slot if side else 0
                for l in f.loop_indices:uv[l].uv.x=uv[l].uv.x*2-side
        ob['power_screen']=True
    data['lab3']['guide_L_to_R']=['B1',['B2','B3'],'BM']
def detail():
    group(P+'SealedPort')
    for ob in list(eco.current.objects):
        if not ob.name.startswith('Feed | '):continue
        name=ob.name.split(' | ')[1].split('.')[0]
        me=ob.data
        ob.data.materials[0]=r3.skin('Braid_'+name)
        pts=np.array([tuple(v.co) for v in me.vertices]).reshape((-1,12,3)).mean(1)
        arc=np.r_[0,np.cumsum(np.linalg.norm(np.diff(pts,axis=0),axis=1))]
        uv=me.uv_layers.active.data
        for f in me.polygons:
            seam=any(v%12==11 for v in f.vertices)
            for l,i in zip(f.loop_indices,f.vertices):
                u=i%12
                uv[l].uv=((12 if not u and seam else u)/12,arc[i//12]/.509)
        for dist in np.arange(.39,arc[-1]-.25,.51):
            j=np.searchsorted(arc,dist)
            a,b=Vector(pts[j-1]),Vector(pts[j])
            axis=(b-a).normalized()
            mid=a+axis*(dist-arc[j-1])
            rod('Harness | band',mid-axis*.017,mid+axis*.017,.086,'dark',16)
            rod('Harness | keeper',mid-axis*.005,mid+axis*.005,.087,'titan',16)
    for ob in bpy.data.collections[P+'LabDeck'].objects:
        kind=next((v for s,v in [('contour skirt','Skirt'),('anchor pad','Skirt'),('anchor flange','Flange'),('diagonal brace','Brace')] if ob.name.startswith('Lab | '+s)),None)
        if not kind:continue
        me=ob.data;me.materials[0]=r3.skin('Dust'+kind)
        uv=me.uv_layers.active.data
        pts=np.array([tuple(ob.matrix_world@v.co) for v in me.vertices])
        h=pts[:,2];lo=h.min() if kind!='Skirt' else .23
        for f in me.polygons:
            for l,i in zip(f.loop_indices,f.vertices):
                x,y,z=pts[i]
                uv[l].uv=((x*.611+y*.743),.006+.988*max(0,z-lo)/max(.065,h.max()-lo))
    for key,mat in mats.items():
        if mat.users and not mat.get('set') and key not in ('ScreenOff','glass'):
            r3.bind(mat,'Coating',tint=tuple(mat.diffuse_color[:3]))
    for ob in bpy.context.scene.objects:
        if ob.type!='MESH' or not ob.active_material:continue
        if ob.name.startswith('Lab | sterile backing'):ob.data.materials[0]=mats['dark']
        if ob.active_material.get('set','').startswith(('PodFrost','WipedBlood','POD03_Damage')):ob.visible_shadow=False
        if ob.get('pod') and (ob.active_material.get('set')=='HabKiosk' or ob.name.startswith(('COPDisplay','Bedside screen'))):
            ob['power_screen']=True
            if mats['ScreenOff'].name not in ob.data.materials:ob.data.materials.append(mats['ScreenOff'])
def pack():
    bpy.data.orphans_purge(do_recursive=True)
    data['textures']={};data['packed_sha256']={}
    for im in list(bpy.data.images):
        if im.source!='FILE' or not im.filepath:continue
        name=Path(im.filepath.lstrip('/')).name
        contents=(tex/name).read_bytes()
        if not im.packed_file or im.packed_file.data!=contents or len(im.packed_files)!=1:
            print('REPACK',name,len(im.packed_files),flush=True)
            fresh=bpy.data.images.load(str(tex/name),check_existing=False)
            fresh.colorspace_settings.name=im.colorspace_settings.name
            fresh.alpha_mode=im.alpha_mode
            fresh.pack()
            im.user_remap(fresh)
            bpy.data.images.remove(im)
            im=fresh
            im.name=name
        assert im.packed_file.data==contents,name
        im.filepath='//Textures/'+name
        data['textures'][name]=struct.unpack('>II',contents[16:24])
        data['packed_sha256'][name]=hashlib.sha256(contents).hexdigest()
    data['packed_images']=len(data['textures'])
    data['materials']={m.name:m.get('set') for m in bpy.data.materials if m.users}
    data['blackout']=dict(recipe='render31.py -- 4',material='MI_Eco_ScreenOff',
        switchable=[o.name for o in bpy.context.scene.objects if o.get('power_screen')])
    print('PACKED',data['packed_images'],'unused',set(p.name for p in tex.glob('*.png'))-data['textures'].keys(),flush=True)
def validate():
    build3.clean()
    build.project=lambda me:None
    assets,parts,issues,pieces,sweep=build.check_and_collect()
    old=data['assets']
    assert not issues,issues[:20]
    for k,a in assets.items():
        a.update(export='@' not in k,nonmanifold_edges=0)
        assert a['objects']==a['uv_objects'],k
    assert not set(old)-assets.keys(),set(old)-assets.keys()
    assert not any(k.startswith(('SM_Eco_LandingReference','SM_Eco_LandingPad')) for k in assets)
    assert all(2500<=assets[P+'Specimen'+k]['triangles']<=8000 for k in lab3.keys)
    assert len(hab31.stats['latches'])==8 and not any(ob.name.startswith(('Hatch | handwheel','Hatch | spoke','Hatch | lock')) for ob in bpy.context.scene.objects)
    assert all(ob.get('pod')==3 for ob in parts[P+'EmployeeID'])
    data.update(previous_triangles=data['export_triangles'],scene_triangles=sum(a['triangles'] for a in assets.values()),
        export_triangles=sum(a['triangles'] for a in assets.values() if a['export']),assets=assets,topology_issues=issues,sweep=sweep,
        nonmanifold_edges=0,fbx=sorted(k for k in parts if '@' not in k),comparison_columns=['R3','R3.1'],
        comparison={k:[old.get(k,{}).get('triangles',0),a['triangles']] for k,a in assets.items()},
        parent_master_sha256=hashlib.sha256(original.read_bytes()).hexdigest())
    data['updated_fbx']=[k for k in data['fbx'] if k[7:].startswith(scope+('SealedPort','GuideDesk','LabDeck')) or old.get(k)!=assets[k]]
    print('EXPORT',data['updated_fbx'],flush=True)
    return parts
def save():
    if not resume:
        refit()
        cards()
        detail()
        validate()
    if 'led' in sys.argv:
        assert resume
        # Targeted update of the three concentric parts on each spade. No UV or topology edits.
        for i,(x,y,z) in enumerate(data['wings']['lab']['supplies']['spades']):
            col=bpy.data.collections[P+'ProbeSpade'+('@'+str(i+1) if i else '')]
            fixture=[o for o in col.objects if o.name.startswith(('Tool | green LED','Tool | lens gasket','Tool | lens ferrule'))]
            assert len(fixture)==3
            for o in fixture:
                o.location.x=x+.130*(361/1024/.455-.5)
                o.location.z=lab3.L+2.21+.157*((1-875/1024)/.468-.5)
    data['probe_led']={'seat_px':[361,875],'lens_count_per_spade':1,
        'centres_ENU_m':[list(o.location) for o in bpy.context.scene.objects if o.name.startswith('Tool | green LED')]}
    assert len(data['probe_led']['centres_ENU_m'])==4
    pack()
    payload=json.dumps(data,ensure_ascii=False,indent=2,default=lambda x:x.item() if isinstance(x,np.generic) else list(x),allow_nan=False)
    with writing([master,report]):
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True,relative_remap=False)
        report.write_text(payload,encoding='utf8')
    bpy.ops.wm.open_mainfile(filepath=str(master))
    for im in bpy.data.images:
        if im.source=='FILE' and im.filepath:
            assert hashlib.sha256(im.packed_file.data).hexdigest()==data['packed_sha256'][Path(im.filepath.lstrip('/')).name],im.filepath
    build3.export(data,{k:list(bpy.data.collections[k].objects) for k in ([P+'ProbeSpade'] if 'led' in sys.argv else data['fbx'])})
    print('ROUND TRIP',data['packed_images'],data['export_triangles'],flush=True)
save()
