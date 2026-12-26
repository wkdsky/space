"""Validate the packed master, refresh revised PNGs and export all 9 distinct engraved collars."""
import sys,hashlib
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from build3 import export
from io3 import *
import bpy,math
from mathutils.bvhtree import BVHTree
from mathutils import Matrix
def refresh():
    bpy.ops.wm.open_mainfile(filepath=str(master))
    bpy.context.preferences.filepaths.save_version=0
    data=json.loads(report.read_text('utf8'))
    assert not [o for o in list(bpy.data.collections)+list(bpy.data.objects) if o.name.startswith(('SM_Eco_LandingReference','SM_Eco_LandingPad'))]
    assert all((art/(k+'.fbx')).exists() for k in data['fbx'])
    maps={};modified=[]
    for im in bpy.data.images:
        if im.source!='FILE' or not im.filepath:continue
        name=Path(im.filepath.lstrip('/')).name
        content=(tex/name).read_bytes()
        if not im.packed_file or im.packed_file.data!=content:
            im.pack(data=content,data_len=len(content));modified.append(name)
        assert im.packed_file.data==content
        maps[name]=hashlib.sha256(content).hexdigest()
    assert maps.keys()==data['textures'].keys()
    data['packed_sha256']=maps
    print('Packed',len(maps),'Revised',modified,flush=True)
    data['blackout']=dict(material='MI_Eco_ScreenOff',switchable=[o.name for o in bpy.context.scene.objects if o.get('power_screen')],recipe='render3.py -- 4')
    data['instance_policy']='Repeated chairs, spades, tube bodies, light cones and sliders share an FBX. Each of the 9 unique etch patterns has a separate lens assembly.'
    survey=bpy.data.objects['SM_Mars']
    tree=BVHTree.FromObject(survey,bpy.context.evaluated_depsgraph_get())
    point=(36.04770023,-6.0)
    z=tree.ray_cast((*point,30),(0,0,-1),100)[0].z
    assert abs(z-.23)<.001
    data['terrain']['south_edge_R21']={'EN':point,'survey_z':3.00827474,'new_z':z,'deck_z':2.20,'new_headroom':2.20-z}
    parts={}
    # Polygonal bores are sized on the inscribed circle, never on the vertices.
    clearance={};counts={}
    for ob in bpy.context.scene.objects:
        base=ob.name.split('.')[0]
        if base not in ['Trunnion clamp','Trunnion bearing','DC | tie']:continue
        radius,limit,slack=(.049,.054,.00065) if base=='DC | tie' else (.09,.11,.00060)
        seg=ob['segments'];factor=math.cos(math.pi/seg)
        target=(radius+slack)/factor;me=ob.data
        changed=False
        for v in me.vertices:
            r=math.hypot(v.co.x,v.co.y)
            if r<limit and abs(r-target)>1e-7:
                v.co.x*=target/r;v.co.y*=target/r;changed=True
        if changed:
            me.update();name=ob.users_collection[0].name
            parts[name]=list(ob.users_collection[0].objects)
        margin=min(math.hypot(v.co.x,v.co.y) for v in me.vertices)*factor-radius
        assert margin>.00059
        clearance[base]=min(clearance.get(base,100),margin*1000)
        counts[base]=counts.get(base,0)+1
    data['solar']['bore_checks']={'counts':counts,'minimum_radial_gap_mm':clearance}
    print('PV checks',counts,clearance,flush=True)
    for k in 'ABC':
        b=data['solar'][k]
        from mathutils import Vector
        rows=[]
        for r in range(3):
            a=[Vector(v['axis_origin']) for v in b['panels'] if v['row']==r]
            direction=(a[-1]-a[0]).normalized()
            rows.append(max((p-a[0]).cross(direction).length for p in a))
        assert max(rows)<.00005
        b['row_deviation_m']=rows
    for tube in (2,3):
        for ring in (1,2,3):
            stem='SM_Eco_LensRing_'+str(ring)
            old=stem+'@'+str(tube);name=stem+'_Tube%02d'%tube
            if old in data['assets']:
                c=bpy.data.collections[old];c.name=name
                data['assets'][name]=data['assets'].pop(old)
                data['assets'][name]['export']=True
                data['comparison'][name]=data['comparison'].pop(old)
                data['fbx'].append(name)
                parts[name]=list(c.objects)
                lens=next(o for o in c.objects if o.name.startswith('Mask |'))
                data['solar']['pivots'][name]=[list(row) for row in Matrix.Translation(lens.matrix_world.translation)]
    data['export_triangles']=sum(data['assets'][k]['triangles'] for k in data['fbx'])
    data['comparison_columns']=['R2_1 triangles','R3 evaluated triangles']
    data['pivots']=data['solar']['pivots']
    if parts:export(data,parts)
    with writing([master,report]):
        bpy.ops.wm.save_as_mainfile(filepath=str(master),compress=True)
        report.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf8')
    bpy.ops.wm.open_mainfile(filepath=str(master))
    for im in bpy.data.images:
        if im.source=='FILE' and im.filepath:assert hashlib.sha256(im.packed_file.data).hexdigest()==maps[Path(im.filepath.lstrip('/')).name]
    print('Round trip',len(data['fbx']),data['export_triangles'],len(data['blackout']['switchable']),flush=True)
if __name__=='__main__':refresh()
