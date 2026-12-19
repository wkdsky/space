"""Re-fit the original Noctis FBX panels to the mine route, preserving the UVs and material slots.
Run in Blender after build_noctis_mine.py creates layout.json.
"""
from pathlib import Path
import bpy, json, numpy as np
root=Path(__file__).resolve().parents[2]
art=root/'SourceArt/MarsSystem/Mars/Underground'
out=root/'Saved/Noctis'
cfg=json.loads((out/'layout.json').read_text())
bpy.ops.wm.read_factory_settings(use_empty=True)
cache={}
groups={}
def template(name):
    if name not in cache:
        f=next(art.glob('*/SM_'+name+'.fbx'))
        bpy.ops.import_scene.fbx(filepath=str(f))
        o=next(o for o in bpy.context.selected_objects if o.type=='MESH' and not o.name.startswith(('UCX','UBX')))
        mesh=o.data
        mesh.calc_loop_triangles()
        v=np.array([(o.matrix_world@p.co)[:] for p in mesh.vertices])*[1,-1,1]
        faces=np.array([t.vertices[:] for t in mesh.loop_triangles])
        index=np.array([t.material_index for t in mesh.loop_triangles])
        loops=np.array([t.loops[:] for t in mesh.loop_triangles])
        uv=np.array([p.uv[:] for p in mesh.uv_layers.active.data])[loops]
        cache[name]=v,faces,index,uv
        for obj in list(bpy.context.selected_objects):bpy.data.objects.remove(obj,do_unlink=True)
    return cache[name]

# Interpolate the local gravity frames along the bowed entrance and side drift.
pose=np.array([cfg['poses'][str(k)] for k in range(-322,-155)])
def world(x,y,z):
    t=np.clip(x+322,0,166)
    j=np.minimum(t.astype(int),165)
    a,b,c=(pose[j]+(pose[j+1]-pose[j])*(t-j)[:,None,None]).transpose(1,0,2)
    q=a+np.cross(c,b)*y[:,None]+c*z[:,None]
    flat=x>=-156
    q[flat]=np.column_stack([x,y,z])[flat]
    return q

shot=['Shotcrete','Alloy','Emitter']
def piece(group,source,mats,warp,keep=None,flip=False):
    v,f,idx,uv=template(source)
    q=warp(*v.T)
    if keep:
        take=keep(v[f],q[f],idx)
        f,idx,uv=f[take],idx[take],uv[take]
    if flip:f,uv=f[:,::-1],uv[:,::-1]
    mat=np.array(mats)[idx]
    groups.setdefault(group,[]).append((world(*q.T),f,uv,mat))
def xyz(*parts):return np.column_stack(parts)
def lerp(x,keys,values):return np.interp(x,keys,values)
def smooth(t):
    t=np.clip(t,0,1)
    return t*t*(3-2*t)
def breach(x,y,z):
    # Unbend the rock sleeve in the existing portal frame, keeping the entrance seal flush.
    p=np.array([x+7.26975,y-5.31896,z-.84357]).T
    a,b,c=(p@np.array([[.44118,-.88838,.12707],[.80468,.45429,.38225],[-.39731,-.06640,.91528]]).T).T
    w=smooth((a-.45)/5.9)
    s=(a*(1-w)+(x+9.3)*w)
    lat=b*(1-w)+(y-lerp(x,[-8,-5,-3,0,3,8], [5.2,1.9,.65,0,.3,1.86]))*w
    h=c*(1-w)+(z-lerp(x,[-7,-4,-1,2,6,9],[.77,.38,.05,-.1,-.12,-.07]))*w
    h=np.where(h<.66,h*(1-.96*smooth((s-14)/2)),h)
    return xyz(-322+np.clip(s/17.5,0,1)*12.3,lat,h)
piece('Breach','NT_01_Breach_BMApproach',['Rock','Alloy','Beacon'],breach)
def conveyor(x,y,z):
    h=z+.003*x*x
    return xyz(-302.05-x*1.05,-y*1.065,np.where((h>0)&(h<.44),h*.22,h))
def opening(v,q,i):
    a=q.mean(1)
    bulk=(a[:,1]<-2.38)&(a[:,0]>-307.38)&(a[:,0]<-298.62)&(a[:,2]>.04)&(a[:,2]<3.68)
    # Leave the lever and worm handling positions clear of the original raised belt.
    belt=(i==1)&(a[:,1]>.5)&(a[:,1]<2.68)&(a[:,2]<1.75)
    return ~(bulk|belt)
piece('Conveyor','NT_08_Conveyor',shot,conveyor,opening)
# Original cross junction remains intact. A short lining links its north end to the A corridor.
def throat(x,y,z):
    h=z+.003*x*x
    return xyz(-303-y*1.41,-5.39+x*.341,np.where((h>0)&(h<.44),h*.22,h))
def strip(v,q,i):
    a=v.mean(1)
    return ~((i==1)&(a[:,1]<-.45)&(a[:,1]>-2.63)&(a[:,2]<1.7))
piece('Conveyor','NT_08_Conveyor',shot,throat,strip)
def capped_end(x,y,z):
    # The original junction has an oblique open end. Sink the rock into both jambs.
    return xyz(-303+x*.99,-15.53+x*.14-(y+2.5)*.22,z*1.29-.32)
piece('Conveyor','NT_14_Graben',['Rock'],capped_end,lambda v,q,i:v[:,:,1].mean(1)<-.05,True)
# Shorten the 61 m branch by retaining the original first 17 metres, including the rocky lips.
def soil(x,y,z):
    s=x/17.5
    t=smooth(s)
    lat=-11.84+4.5*s-8.4*t
    return xyz(-299.40+x*.972,lat+y+.0032*x*x,z+.00415*x*x-.02)
piece('Soil','Worm_SoilTunnel',['Earth'],soil,lambda v,q,i:v[:,:,0].mean(1)<17.8)

# Cart bays widen on the loading side. The old steel service walk stays on the opposite side.
for j in range(5):
    def track(x,y,z):
        xx=-294+15.6*j+(7.68-x)*(15.6/15.36)
        w=smooth((-xx-282)/5)+smooth((xx+230)/5)
        yy=-y*(5.35/3)+.35+np.maximum(-y/3,0)*w*8.65
        h=z+.003*x*x
        h=np.where((h>0)&(h<1.68),h*.075,h)
        return xyz(xx,yy,h)
    piece('Conveyor','NT_08_Conveyor',shot,track)
def collapse(x,y,z):return xyz(-212+x*.99,4.1-y*1.72,z*1.1)
piece('Collapse','NT_10_CaveIn',['Rock','Alloy'],collapse,lambda v,q,i:(q[:,:,1].mean(1)>.1)&(q[:,:,0].mean(1)>-216.25),True)
# Use quarried end walls from the old graben at the two expanded rail stops.
for x0,sign in [(-294,-1),(-216,1)]:
    def side(x,y,z):return xyz(x0+sign*(y+2.2)*.33,8.69+x*.82,z*1.24)
    piece('Collapse','NT_14_Graben',['Rock'],side,lambda v,q,i:v[:,:,1].mean(1)<0,sign==1)
def back(x,y,z):return xyz(-209+(y+2)*.45,6.7+x*1.12,z*1.38)
piece('Collapse','NT_14_Graben',['Rock'],back,lambda v,q,i:v[:,:,1].mean(1)<.1,True)


line=np.array(cfg['bypass'])
lengths=np.r_[0,np.linalg.norm(np.diff(line,axis=0),axis=1).cumsum()]
direction=np.gradient(line,axis=0)
direction[:,:2]/=np.linalg.norm(direction[:,:2],axis=1)[:,None]
direction[0,:2]=[1,0]
def drift(start,end,source,width,height,pitch,span,materials):
    def fit(x,y,z):
        d=start+(end-start)*(.5+x/span)
        q=xyz(*[lerp(d,lengths,p) for p in line.T])
        side=xyz(-lerp(d,lengths,direction[:,1]),lerp(d,lengths,direction[:,0]),np.zeros_like(x))
        side/=np.linalg.norm(side,axis=1)[:,None]
        aperture=2.78+.8*smooth(d/6)+2.62*np.exp(-((d-lengths[36])/11)**2)
        q+=side*(aperture*y/width)[:,None]
        q[:,2]+=(z-x*pitch+.0028*x*x)*height
        return q
    piece('Bypass',source,materials,fit)
d=lengths[36]
for a,b in [(0,(d-7)/2),((d-7)/2,d-7)]:
    drift(a,b,'NT_14_Graben',2.23,1,0,14.0,['Rock'])
drift(d-7,d+7,'NT_12_PassingBay',5.2,1,0,13.4,['Rock','Alloy','Fault'])
breaks=np.linspace(d+7,lengths[-1],6)
for j,(a,b) in enumerate(zip(breaks,breaks[1:])):
    if j<2:drift(a,b,'NT_14_Graben',2.23,1,0,14.0,['Rock'])
    else:drift(a,b,'NT_21_LavaTube',6.29,.66,.045,14.45,['FlowBasalt','Alloy'])

bindings={}
for key,items in groups.items():
    name='SM_NR_'+key
    points=[];indices=[];coords=[];slots=[];offset=0
    for v,f,uv,mat in items:
        points.append(v)
        indices.append(f+offset)
        offset+=len(v)
        coords.append(uv)
        slots.extend(mat)
    p=np.concatenate(points)
    f=np.concatenate(indices)
    uv=np.concatenate(coords)
    ids,idx=np.unique(f.ravel(),return_inverse=True)
    p=p[ids];f=idx.reshape(-1,3)
    valid=np.linalg.norm(np.cross(p[f[:,1]]-p[f[:,0]],p[f[:,2]]-p[f[:,0]]),axis=1)>1e-7
    f=f[valid];uv=uv[valid];slots=np.array(slots)[valid].tolist()
    np.savez(out/(name+'.npz'),v=p,f=f)
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata((p*[1,-1,1]).tolist(),[],f.tolist())
    mats=list(dict.fromkeys(slots))
    for k in mats:mesh.materials.append(bpy.data.materials.get('NR_'+k) or bpy.data.materials.new('NR_'+k))
    mesh.polygons.foreach_set('material_index',np.array([mats.index(k) for k in slots],dtype=np.int32))
    layer=mesh.uv_layers.new(name='UVMap')
    layer.data.foreach_set('uv',np.ascontiguousarray(uv,dtype=np.float32).ravel())
    mesh.update()
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE')
    bpy.data.objects.remove(obj,do_unlink=True)
    bindings[name]=mats
    print(name,len(f),mats)
(out/'nr_slots.json').write_text(json.dumps(bindings))

