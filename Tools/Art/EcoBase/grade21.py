"""R5 feasibility overlay. No edits to survey topology or to the game landscape."""
from eco import *
def preview_ground(x,y):
    h=ground(x,y)
    return min(h,1.30+.385*max(0,-7.8-y)) if 26<=x<=44 and -16<=y<=0 else h

def clipped(x0,x1,y0,y1,bank=False):
    # Clip each original triangle, including boundary intersections, in ENU metres.
    bounds=np.array([[x0,y0,-45],[x1,y1,45]])
    triangles=t.verts[t.idx]
    valid=((triangles.max(1)>=bounds[0])&(triangles.min(1)<=bounds[1])).all(1)
    def crop(poly,ax,a,sg):
        out=[]
        for u,v in zip(poly,poly[1:]+poly[:1]):
            if (u[ax]<a)!=(v[ax]<a):out.append(u+(v-u)*((a-u[ax])/(v[ax]-u[ax])))
            if sg*(v[ax]-a)>=0:out.append(v)
        return out
    for tri in triangles[valid]:
        p=list(tri)
        for ax,s,a in [(0,1,x0),(0,-1,x1),(1,1,y0),(1,-1,y1)]:p=crop(p,ax,a,s)
        if p:
            shifted=[q+[0,0,.385*(q[1]+7.8)] for q in p] if bank else p
            yield p,crop(shifted,2,1.30,1)

def overlay():
    # R2 render dressing was scattered against the survey, before the pad and
    # the proposed retaining cut. Drop only whole clasts within these footprints.
    for rock in [o for o in bpy.data.objects if o.name.startswith('Clasts')]:
        me=rock.data
        bm=bmesh.new();bm.from_mesh(me)
        bm.verts.ensure_lookup_table()
        remove=[]
        for i in range(0,len(bm.verts),18):
            x,y,_=bm.verts[i].co
            if (24.8<x<45.2 and -17<y<1.2) or (-88<x<-44 and -53<y<-8):
                remove.extend(bm.verts[j] for j in range(i,i+18))
        bmesh.ops.delete(bm,geom=remove,context='VERTS')
        bm.to_mesh(me);bm.free()
    obj=bpy.data.objects['SM_Mars']
    mask=mats['mars'].copy();mask.name='Review only | R5 retaining cut'
    obj.data.materials[0]=mask
    nt=mask.node_tree
    link=nt.links.new
    def make(k,x,y):
        n=nt.nodes.new('ShaderNode'+k);n.location=(x,y);return n
    sep=make('SeparateXYZ',-1350,960);link(make('NewGeometry',-1550,960).outputs[0],sep.inputs[0])
    def scalar(op,x,b,r):
        item=make('Math',-1330+212*r,2730);item.operation=op
        link(x,item.inputs[0])
        if isinstance(b,float):item.inputs[1].default_value=b
        else:link(b,item.inputs[1])
        return item.outputs[0]
    bank=scalar('MINIMUM',scalar('ADD',sep.outputs[1],7.8,0),0.,1)
    local_z=scalar('ADD',sep.outputs[2],scalar('MULTIPLY',bank,.385,2),3)
    fac=None
    for j,(ax,fn,h) in enumerate([(0,'GREATER_THAN',26),(0,'LESS_THAN',44),(1,'GREATER_THAN',-16),(1,'LESS_THAN',0),(2,'GREATER_THAN',1.3)]):
        n=make('Math',-1050,1620-j*242);n.operation=fn
        link(local_z if ax==2 else sep.outputs[ax],n.inputs[0]);n.inputs[1].default_value=h
        if fac:
            a=make('Math',-900+205*j,1560-155*j);a.operation='MULTIPLY'
            link(fac,a.inputs[0]);link(n.outputs[0],a.inputs[1]);n=a
        fac=n.outputs[0]
    out=nt.nodes.get('Material Output').inputs[0]
    mix=make('MixShader',440,800);link(fac,mix.inputs[0]);link(out.links[0].from_socket,mix.inputs[1])
    link(make('BsdfTransparent',180,675).outputs[0],mix.inputs[2]);link(mix.outputs[0],out)
    group('Survey | R5 retaining cut preview')
    vs=[];fs=[];area=0
    for y0,y1,bank in [(-7.8,0,False),(-16,-7.8,True)]:
        for _,cut in clipped(26,44,y0,y1,bank):
            if len(cut)<3:continue
            fs.append(tuple(range(len(vs),len(vs)+len(cut))))
            vs.extend([(p[0],p[1],1.3+.385*max(0,-7.8-p[1])) for p in cut])
            area+=abs(sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(cut,cut[1:]+cut[:1]))*.5)
    me=bpy.data.meshes.new('R5 | clipped footprint');me.from_pydata(vs,[],fs)
    attach('R5 | apron',me,'mars')
    for x0,y0,x1,y1 in [(26,-16,26,0),(44,-16,44,0),(26,0,44,0)]:
        u=Vector((x0,y0,0));v=Vector((x1,y1,0));n=(v-u).normalized().cross(Vector((0,0,1)))
        rows=[]
        for f in np.linspace(0,1,round((v-u).length*10)+1):
            q=u.lerp(v,f)
            z=ground(q.x,q.y)
            cap=min(z,1.3+.385*max(0,-7.8-q.y))
            rows.append([q+n*o+Vector((0,0,h)) for o,h in [(-.08,cap-.15),(.08,cap-.15),(.08,z+.025),(-.08,z+.025)]])
        sweep('R5 | retaining curb',rows,'concrete',False,0)
    measurements={}
    for key,bounds in [('lab',(19.5,43.5,-6,6)),('hab',(-33.5,-19.5,-19,7))]:
        a=np.array([q for poly,_ in clipped(*bounds) for q in poly])
        measurements[key]=dict(bounds=bounds,minimum=a[a[:,2].argmin()].tolist(),maximum=a[a[:,2].argmax()].tolist())
    measurements['R5_preview']=dict(bounds=[26,44,-16,0],cap_m=1.30,south_grade_per_m=.385,grade_start=-7.8,affected_m2=area,method='Camera and light ray material cut with independent survey infill. Original SM_Mars mesh and game untouched. Not exported.')
    # Keep the tabletop diagram legible under direct sun.
    bpy.data.objects['Hab | waterproof diagram'].data.materials[0]=matl('cyanotype',(.006,.041,.224),.0,.81)
    return measurements
