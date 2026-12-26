"""Static interface checks on the evaluated R2.1 geometry."""
from eco import *
from itertools import combinations
def tests(data):
    dg=bpy.context.evaluated_depsgraph_get()
    c=bpy.data.collections
    def group(n):return list(c['SM_Eco_'+n].objects)
    def objects(n,prefix):return [o for o in group(n) if o.name.startswith(prefix)]
    def surface(obs,relative=None):
        # Keep split meshes within the same BVH without welding mating faces.
        verts=[];faces=[]
        for o in obs:
            ev=o.evaluated_get(dg);me=ev.to_mesh()
            m=ev.matrix_world
            if relative is not None:m=relative@m
            base=len(verts)
            verts.extend(m@v.co for v in me.vertices)
            faces.extend([base+i for i in tri.vertices] for tri in me.loop_triangles)
            ev.to_mesh_clear()
        assert faces
        return BVHTree.FromPolygons(verts,faces,all_triangles=True),verts,faces
    result={}
    def overlap(name,a,b):
        v=surface(a);w=surface(b)
        result[name]=len(v[0].overlap(w[0]))
    overlap('guard_call',group('PitRail'),objects('GlassBridge','Call'))
    overlap('guard_console',group('PitRail'),group('MainDesk')+group('DeskLink'))
    overlap('guard_decoder',group('PitRail'),group('Decoder'))
    overlap('decoder_tubes',group('Decoder'),group('TubeShell'))
    overlap('portal_piers',group('Arcade'),objects('HabShell',('Hab | tapered','Hab | sculpted','Hab | buttress')))
    overlap('gallery_duct',group('CableDuct'),group('FittedPlinth')+objects('Arcade','Gallery'))
    overlap('apron_yellow',group('EntryApron'),group('HVCable_C'))
    overlap('duct_cables',group('CableDuct'),objects('HVCable_A','SPL_')+objects('HVCable_B','SPL_'))
    for k in 'ABC':
        posts=group('PVSupports_'+k);panels=group('PVStrings_'+k)
        if k=='A':posts+=group('PVFoot');panels+=group('PVPanel')
        overlap('post_panel_'+k,posts,panels)
        overlap('post_beam_'+k,posts,objects('PVRow_'+k,('Continuous','Armoured')))
    doors=group('CombinerDoor')
    fixed=group('CombinerBody')+group('CoreModule')
    pivot=Matrix(data['solar']['pivots']['SM_Eco_CombinerDoor'])
    body=surface(fixed,pivot.inverted())[0]
    _,v,f=surface(doors,pivot.inverted())
    for degree in range(0,56,5):
        angle=Matrix.Rotation(radians(degree),3,'Z')
        tree=BVHTree.FromPolygons([angle@p for p in v],f,all_triangles=True)
        result['swing_'+str(55-degree)]=len(body.overlap(tree))
    combo=group('Substation_C')
    right=[o for o in combo if o.parent or o.name.startswith('Swing')]
    fixed=[o for o in combo if o not in right]+group('CoreBurnt')+group('HVCable_C')+group('EDS')+group('CombinerBody')
    pivot=next(o for o in right if not o.parent).matrix_world.copy()
    body=surface(fixed,pivot.inverted())[0]
    _,v,f=surface(right,pivot.inverted())
    for degree in range(0,56,5):
        angle=Matrix.Rotation(radians(degree),3,'Z')
        tree=BVHTree.FromPolygons([angle@p for p in v],f,all_triangles=True)
        result['right_swing_'+str(55-degree)]=len(body.overlap(tree))
    # Coplanarity of the support axes and cell centre lines relative to the row frame.
    rows={}
    for key in 'ABC':
        vals=data['solar'][key]['panels']
        for j in range(3):
            items=[it for it in vals if it['row']==j]
            pts=np.array([it['center'] for it in items]);u=pts[-1]-pts[0];u/=np.linalg.norm(u)
            axis=np.array([it['axis_origin'] for it in items])
            rows[key+str(j+1)]={'line_error_m':float(np.linalg.norm(np.cross(pts-pts[0],u),axis=1).max()),
                'normal_spread_m':float(np.ptp(pts-axis,axis=0).max()),'min_clearance_sampled':min(it['min_ground_gap'] for it in items)}
    print('INTERFACES',result,flush=True)
    print('ROWS',rows,flush=True)
    return dict(surface_triangle_pairs=result,pv=rows,scope='BVH triangle crossings for named pairs only. Door tests use both banks of C, from 55 degrees to shut in 5 degree increments.')
